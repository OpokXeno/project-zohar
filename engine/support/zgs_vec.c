/* The routines of the coprocessor's resident program, as plain functions.
 *
 * The console kept one small program in the instruction memory of its vector coprocessor for
 * the whole run of the game: a sine and a cosine, the matrix routines of the matrix stack, a
 * projection to the screen and the set-up of the light matrices. Each function here performs
 * the same single-precision operations in the same order as the routine it replaces, with
 * explicit operands in place of the registers the routine used.
 */
#include "engine/zgs_vec.h"

/* The constants of the sine, as the single-precision values the program loaded. The first
 * three are 1 / pi, pi and pi / 2. The last four are the coefficients of the odd powers 3, 5,
 * 7 and 9 of the polynomial. They are close to the series coefficients -1/6, 1/120, -1/5040
 * and 1/362880 and are fitted to the range from -pi / 2 to pi / 2. */
static const float sine_reciprocal_pi = 0.3183098862f;
static const float sine_pi = 3.1415926536f;
static const float sine_half_pi = 1.5707963268f;
static const float sine_power3 = -0.16666657f;
static const float sine_power5 = 0.0083330255f;
static const float sine_power7 = -0.00019807414f;
static const float sine_power9 = 0.00000260188f;

/*
 * The angle is reduced to r = angle - n * pi with n = the angle / pi rounded to the nearest
 * integer, so r lies between -pi / 2 and pi / 2. The rounding is a truncation of
 * angle / pi + 0.5 for an angle that is not negative and of angle / pi - 0.5 for a negative
 * one, the sign being that of angle + 0. The sine of r is r + c3 r^3 + c5 r^5 + c7 r^7 +
 * c9 r^9, summed in that order. An odd n negates the result.
 */
float zgs_vec_sin(float angle) {
    int negative = (zgs_vec_float_bits(angle + 0.0f) >> 31) != 0;
    float rounded_up = 0.5f + angle * sine_reciprocal_pi;
    float rounded_down = -0.5f + angle * sine_reciprocal_pi;
    float reduced_from = angle + 0.0f;
    int32_t whole = zgs_vec_to_fixed(negative ? rounded_down : rounded_up, 0);
    float r = reduced_from - zgs_vec_from_fixed(whole, 0) * sine_pi;
    float r2 = r * r;
    float r3 = r * r2;
    float r5 = r3 * r2;
    float r7 = r5 * r2;
    float r9 = r7 * r2;
    float sum = r * 1.0f;
    float result;

    sum = sum + r3 * sine_power3;
    sum = sum + r5 * sine_power5;
    sum = sum + r7 * sine_power7;
    result = sum + r9 * sine_power9;
    if (((uint32_t)whole & 1u) != 0)
        result = 0.0f - result;
    return result;
}

float zgs_vec_cos(float angle) {
    return zgs_vec_sin(angle + sine_half_pi);
}

void zgs_vec_matrix_identity(Matrix4 m) {
    zgs_vec_identity(m);
}

/* Row i becomes m applied to row i of a. */
void zgs_vec_matrix_compose(Matrix4 m, const Matrix4 a) {
    zgs_vec_mul_matrix(m, m, a);
}

/*
 * The transpose of all four rows and columns, so the translation becomes the last column.
 * The program moved the sixteen values one lane at a time: some through a sum with zero,
 * which turns -0 into +0, some through a product with one and the others unchanged.
 */
void zgs_vec_matrix_transpose(Matrix4 m) {
    Matrix4 t;

    t[0][0] = m[0][0];
    t[0][1] = 0.0f + m[1][0];
    t[0][2] = 0.0f + m[2][0];
    t[0][3] = m[3][0];
    t[1][0] = m[0][1];
    t[1][1] = m[1][1];
    t[1][2] = 0.0f + m[2][1];
    t[1][3] = 1.0f * m[3][1];
    t[2][0] = 0.0f + m[0][2];
    t[2][1] = m[1][2];
    t[2][2] = m[2][2];
    t[2][3] = 1.0f * m[3][2];
    t[3][0] = 0.0f + m[0][3];
    t[3][1] = 0.0f + m[1][3];
    t[3][2] = m[2][3];
    t[3][3] = m[3][3];
    zgs_vec_copy_matrix(m, t);
}

/*
 * The inverse of the 3x3 part with a translation. Three cross products of permuted rows give
 * the cofactor rows c0, c1 and c2. The determinant is the dot product of row 0 with their
 * first lanes and its reciprocal scales them. The new translation is minus the scaled rows
 * applied to the old one, and lane w of the rows becomes (0, 0, 0, 1). A determinant of zero
 * gives the largest finite value as the reciprocal.
 */
void zgs_vec_matrix_invert(Matrix4 m) {
    Vector4 r0 = zgs_vec_row(m, 0);
    Vector4 r1 = zgs_vec_row(m, 1);
    Vector4 r2 = zgs_vec_row(m, 2);
    Vector4 t = zgs_vec_row(m, 3);
    /* The permuted copies of the 3x3 part. */
    Vector4 a = zgs_vec_make(r1.y, r2.y, 0.0f + r0.y, 0.0f);
    Vector4 b = zgs_vec_make(0.0f + r1.z, r2.z, r0.z, 0.0f);
    Vector4 c = zgs_vec_make(r1.x, 0.0f + r2.x, 0.0f + r0.x, 0.0f);
    Vector4 d = zgs_vec_make(0.0f + r2.z, r0.z, r1.z, 0.0f);
    Vector4 e = zgs_vec_make(r2.x, 0.0f + r0.x, 0.0f + r1.x, 0.0f);
    Vector4 f = zgs_vec_make(r2.y, r0.y, 0.0f + r1.y, 0.0f);
    Vector4 c0;
    Vector4 c1;
    Vector4 c2;
    Vector4 moved;
    float determinant;
    float reciprocal;

    c0.x = a.x * d.x - b.x * f.x;
    c0.y = a.y * d.y - b.y * f.y;
    c0.z = a.z * d.z - b.z * f.z;
    c1.x = b.x * e.x - c.x * d.x;
    c1.y = b.y * e.y - c.y * d.y;
    c1.z = b.z * e.z - c.z * d.z;
    c2.x = c.x * f.x - a.x * e.x;
    c2.y = c.y * f.y - a.y * e.y;
    c2.z = c.z * f.z - a.z * e.z;
    determinant = c0.x * r0.x + c1.x * r0.y + c2.x * r0.z;
    reciprocal = zgs_vec_quotient(1.0f, determinant);
    moved.x = c0.x * t.x + c1.x * t.y + c2.x * t.z;
    moved.y = c0.y * t.x + c1.y * t.y + c2.y * t.z;
    moved.z = c0.z * t.x + c1.z * t.y + c2.z * t.z;
    m[0][0] = c0.x * reciprocal;
    m[0][1] = c0.y * reciprocal;
    m[0][2] = c0.z * reciprocal;
    m[0][3] = 0.0f;
    m[1][0] = c1.x * reciprocal;
    m[1][1] = c1.y * reciprocal;
    m[1][2] = c1.z * reciprocal;
    m[1][3] = 0.0f;
    m[2][0] = c2.x * reciprocal;
    m[2][1] = c2.y * reciprocal;
    m[2][2] = c2.z * reciprocal;
    m[2][3] = 0.0f;
    m[3][0] = 0.0f - moved.x * reciprocal;
    m[3][1] = 0.0f - moved.y * reciprocal;
    m[3][2] = 0.0f - moved.z * reciprocal;
    m[3][3] = 1.0f;
}

void zgs_vec_matrix_scale(Matrix4 m, Vector4 scale) {
    zgs_vec_set_row(m, 0, zgs_vec_scale(zgs_vec_row(m, 0), scale.x));
    zgs_vec_set_row(m, 1, zgs_vec_scale(zgs_vec_row(m, 1), scale.y));
    zgs_vec_set_row(m, 2, zgs_vec_scale(zgs_vec_row(m, 2), scale.z));
    zgs_vec_set_row(m, 3, zgs_vec_scale(zgs_vec_row(m, 3), scale.w));
}

void zgs_vec_matrix_translate(Matrix4 m, Vector4 position) {
    zgs_vec_set_row(m, 3, zgs_vec_apply(m, position));
}

/*
 * m = m applied to the rows of R, the rotation by angle about the unit vector axis. With s
 * and c the sine and the cosine, k = 1 - c and p = axis * s (all four lanes):
 *
 *   row 0 = (k ax ax + c,     k ay ax + p.z, k az ax - p.y, 0)
 *   row 1 = (k ax ay - p.z,   k ay ay + c,   k az ay + p.x, 0)
 *   row 2 = (k ax az + p.y,   k ay az - p.x, k az az + c,   0)
 *   row 3 = (0, 0, 0, 1)
 *
 * where each k a? a? is (axis * k) times one lane of the axis.
 */
void zgs_vec_matrix_rotate_axis(Matrix4 m, Vector4 axis, float angle) {
    float sine = zgs_vec_sin(angle);
    Vector4 p = zgs_vec_scale(axis, sine);
    float cosine = zgs_vec_cos(angle);
    float k = 1.0f - cosine;
    Vector4 axis_k = zgs_vec_make(axis.x * k, axis.y * k, axis.z * k, 0.0f);
    Vector4 column_x = zgs_vec_scale(axis_k, axis.x);
    Vector4 column_y = zgs_vec_scale(axis_k, axis.y);
    Vector4 column_z = zgs_vec_scale(axis_k, axis.z);
    Matrix4 rotation;

    rotation[0][0] = column_x.x + cosine;
    rotation[0][1] = column_x.y + p.z;
    rotation[0][2] = column_x.z - p.y;
    rotation[0][3] = 0.0f;
    rotation[1][0] = column_y.x - p.z;
    rotation[1][1] = column_y.y + cosine;
    rotation[1][2] = column_y.z + p.x;
    rotation[1][3] = 0.0f;
    rotation[2][0] = column_z.x + p.y;
    rotation[2][1] = column_z.y - p.x;
    rotation[2][2] = column_z.z + cosine;
    rotation[2][3] = 0.0f;
    rotation[3][0] = 0.0f;
    rotation[3][1] = 0.0f;
    rotation[3][2] = 0.0f;
    rotation[3][3] = 1.0f;
    zgs_vec_matrix_compose(m, rotation);
}

/* The rotations about one axis replace two rows, with c the cosine and s = 0 + the sine:
 *
 *   about X  row 1 = row 1 * c + row 2 * s,  row 2 = row 2 * c - row 1 * s
 *   about Y  row 0 = row 0 * c - row 2 * s,  row 2 = row 2 * c + row 0 * s
 *   about Z  row 0 = row 0 * c + row 1 * s,  row 1 = row 1 * c - row 0 * s
 */
static void rotate_rows(Matrix4 m, float angle, int first, int second, int first_subtracts) {
    float sine = 0.0f + zgs_vec_sin(angle);
    float cosine = zgs_vec_cos(angle);
    Vector4 a = zgs_vec_row(m, first);
    Vector4 b = zgs_vec_row(m, second);
    Vector4 new_a;
    Vector4 new_b;

    if (first_subtracts) {
        new_a = zgs_vec_sub(zgs_vec_scale(a, cosine), zgs_vec_scale(b, sine));
        new_b = zgs_vec_add(zgs_vec_scale(b, cosine), zgs_vec_scale(a, sine));
    } else {
        new_a = zgs_vec_add(zgs_vec_scale(a, cosine), zgs_vec_scale(b, sine));
        new_b = zgs_vec_sub(zgs_vec_scale(b, cosine), zgs_vec_scale(a, sine));
    }
    zgs_vec_set_row(m, first, new_a);
    zgs_vec_set_row(m, second, new_b);
}

void zgs_vec_matrix_rotate_x(Matrix4 m, float angle) {
    rotate_rows(m, angle, 1, 2, 0);
}

void zgs_vec_matrix_rotate_y(Matrix4 m, float angle) {
    rotate_rows(m, angle, 0, 2, 1);
}

void zgs_vec_matrix_rotate_z(Matrix4 m, float angle) {
    rotate_rows(m, angle, 0, 1, 0);
}

/*
 * m = m applied to the rows of P, the perspective projection of the frustum:
 *
 *   row 0  (2n / (r - l), 0, 0, 0)
 *   row 1  (0, 2n / (t - b), 0, 0)
 *   row 2  ((r + l) / (r - l), (t + b) / (t - b), -(f + n) / (f - n), -1)
 *   row 3  (0, 0, -2fn / (f - n), 0)
 *
 * Each quotient is a product with a reciprocal 0 + 1 / x, 2n is n + n and the negations are
 * subtractions from zero.
 */
void zgs_vec_matrix_frustum(Matrix4 m, Vector4 low, Vector4 high) {
    Vector4 width = zgs_vec_sub(high, low);
    Vector4 sum = zgs_vec_add(low, high);
    float twice_near = (0.0f + low.z) + (0.0f + low.z);
    float reciprocal_x = 0.0f + zgs_vec_quotient(1.0f, width.x);
    float reciprocal_y = 0.0f + zgs_vec_quotient(1.0f, width.y);
    float reciprocal_z = 0.0f + zgs_vec_quotient(1.0f, width.z);
    float twice_far_near = twice_near * high.z;
    Matrix4 projection;

    projection[0][0] = twice_near * reciprocal_x;
    projection[0][1] = 0.0f;
    projection[0][2] = 0.0f;
    projection[0][3] = 0.0f;
    projection[1][0] = 0.0f;
    projection[1][1] = twice_near * reciprocal_y;
    projection[1][2] = 0.0f;
    projection[1][3] = 0.0f;
    projection[2][0] = sum.x * reciprocal_x;
    projection[2][1] = sum.y * reciprocal_y;
    projection[2][2] = 0.0f - sum.z * reciprocal_z;
    projection[2][3] = 0.0f - 1.0f;
    projection[3][0] = 0.0f;
    projection[3][1] = 0.0f;
    projection[3][2] = 0.0f - twice_far_near * reciprocal_z;
    projection[3][3] = 0.0f;
    zgs_vec_matrix_compose(m, projection);
}

/* p = m applied to point, then p times 1 / p.w on all four lanes, times the scale plus the
 * offset on x, y and z. A w of zero gives the largest finite value as the reciprocal. */
ZgsVecScreenPoint zgs_vec_matrix_project(const Matrix4 m, Vector4 point, Vector4 scale, Vector4 offset) {
    Vector4 p = zgs_vec_apply(m, point);
    float reciprocal = zgs_vec_quotient(1.0f, p.w);
    Vector4 divided = zgs_vec_scale(p, reciprocal);
    Vector4 screen = zgs_vec_add(zgs_vec_mul(divided, scale), offset);
    ZgsVecScreenPoint result;

    result.x = zgs_vec_to_fixed(screen.x, 4);
    result.y = zgs_vec_to_fixed(screen.y, 4);
    result.z = zgs_vec_to_fixed(screen.z, 0);
    result.w = 1.0f * reciprocal;
    return result;
}

int zgs_vec_project_clip(int32_t out[4], const Matrix4 m, Vector4 scale, Vector4 offset, Vector4 v) {
    Vector4 p = zgs_vec_apply_point(m, v);
    uint32_t judgement = zgs_vec_clip_judgement(p, p.w);
    float reciprocal = zgs_vec_quotient(1.0f, p.w);
    Vector4 divided = zgs_vec_scale(p, reciprocal);
    Vector4 screen = zgs_vec_add(offset, zgs_vec_mul(divided, scale));

    out[0] = zgs_vec_to_fixed(screen.x, 4);
    out[1] = zgs_vec_to_fixed(screen.y, 4);
    out[2] = zgs_vec_to_fixed(screen.z, 0);
    out[3] = 0;
    return (int)(judgement & 0x3Fu);
}

/* The colours pass through a sum with zero, which turns -0 into +0. The directions are
 * transposed, three of the lanes through a sum with zero as well. */
void zgs_vec_light_matrices(Matrix4 normal, Matrix4 color, Vector4 ambient, const Vector4 colors[3],
                           const Vector4 directions[3]) {
    for (int i = 0; i < 3; i++) {
        color[i][0] = colors[i].x + 0.0f;
        color[i][1] = colors[i].y + 0.0f;
        color[i][2] = colors[i].z + 0.0f;
        color[i][3] = 0.0f;
    }
    color[3][0] = ambient.x + 0.0f;
    color[3][1] = ambient.y + 0.0f;
    color[3][2] = ambient.z + 0.0f;
    color[3][3] = 1.0f;
    normal[0][0] = directions[0].x;
    normal[0][1] = 0.0f + directions[1].x;
    normal[0][2] = 0.0f + directions[2].x;
    normal[0][3] = 0.0f;
    normal[1][0] = directions[0].y;
    normal[1][1] = directions[1].y;
    normal[1][2] = 0.0f + directions[2].y;
    normal[1][3] = 0.0f;
    normal[2][0] = 0.0f + directions[0].z;
    normal[2][1] = directions[1].z;
    normal[2][2] = directions[2].z;
    normal[2][3] = 0.0f;
    normal[3][0] = 0.0f;
    normal[3][1] = 0.0f;
    normal[3][2] = 0.0f;
    normal[3][3] = 1.0f;
}

/* The feedback taps have not been checked against the console yet. */
static uint32_t random_register = 0;

float zgs_vec_random_next(void) {
    uint32_t feedback = ((random_register >> 4) ^ (random_register >> 22)) & 1u;

    random_register = ((random_register << 1) | feedback) & 0x7fffffu;
    return zgs_vec_bits_float(0x3f800000u | random_register);
}

void zgs_vec_random_seed(float seed) {
    random_register = zgs_vec_float_bits(seed) & 0x7fffffu;
}
