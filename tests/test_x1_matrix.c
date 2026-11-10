/* The matrix and quaternion library of the game (matrix_print.c): the plain matrix functions,
 * the quaternion functions and the current matrix that lives in the vector unit.
 *
 * Every result is compared with a reference that is computed here in double precision from
 * the meaning of the operation, or bit for bit where the operation only moves values. The
 * program runs in the float mode of the game threads. A standalone program: it returns
 * non-zero when a check fails.
 *
 * Conventions that the references state and the checks confirm:
 *   - a matrix in memory is four rows of four floats. Row 0, 1 and 2 are the images of the
 *     X, Y and Z axes and row 3 is the translation, so a point p maps to
 *     p.x * row0 + p.y * row1 + p.z * row2 + row3.
 *   - the scaled form (the functions named 4s and the current matrix) keeps a rotation in
 *     lanes x, y and z of rows 0 to 2 and the scale of each row in its lane w.
 *   - a positive angle turns counterclockwise seen from the tip of the axis in a right
 *     handed frame: about Z it takes the X axis toward the Y axis. Angles are radians.
 *   - a new rotation goes before the ones a matrix already holds.
 *   - quaternions are x, y, z, w with w the cosine of the half angle.
 *
 * Built by hand with the flags of the game code:
 *   tests/test_x1_matrix.c games/x1/src/main/matrix_print.c games/x1/src/main/xgl_2.c
 *   games/x1/port/x1_vecmath.c games/x1/port/x1_random.c games/x1/port/x1_compat.c
 * and the base libraries. */
#include <float.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "common.h"
#include "shared.h"
#include "main/matrix_print.h"
#include "main/xgl_studio.h"
#include "vu0_macro.h"
#include "zohar/zrt.h"

#undef printf

#define PI 3.14159265358979323846

static int checks;
static int failures;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        checks++;                                                                                                      \
        if (!(condition)) {                                                                                            \
            failures++;                                                                                                \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition);                                                \
        }                                                                                                              \
    } while (0)

/* ---- Stand-ins for the parts of the game that the vector math file refers to ----
 * They are weak, so that a build that links the real definitions uses those. */
#define STAND_IN __attribute__((weak))

static StudioCamera test_camera;
STAND_IN StudioCamera *x1_xglStudioGetActiveCamera(void) {
    return &test_camera;
}
STAND_IN StudioCamera *x1_xglStudioSelectGetActiveCamera(int index) {
    (void)index;
    return &test_camera;
}
STAND_IN StudioCamera *x1_xglStudioGetCamera2(int index) {
    (void)index;
    return &test_camera;
}
STAND_IN struct {
    unsigned char unmodeled_00[4];
    short width;
    short height;
    unsigned char unmodeled_08[0x54];
} x1_sRender;

/* ---- Comparison ---- */

/* The tolerance fits single precision with rounding toward zero over a few dozen operations,
 * and the polynomial sine and cosine of the vector unit. */
#define TOLERANCE 2e-5

static int near(double value, double expected) {
    double scale = fabs(expected) > 1.0 ? fabs(expected) : 1.0;
    return fabs(value - expected) <= TOLERANCE * scale;
}

static int near_matrix(const Matrix4 value, const double expected[4][4], const char *what) {
    int equal = 1;
    for (int row = 0; row < 4; row++) {
        for (int column = 0; column < 4; column++) {
            if (!near(value[row][column], expected[row][column])) {
                printf("  %s [%d][%d]: %.9g, expected %.9g\n", what, row, column, (double)value[row][column],
                       expected[row][column]);
                equal = 0;
            }
        }
    }
    return equal;
}

static int near_vector(const float *value, const double *expected, int count, const char *what) {
    int equal = 1;
    for (int index = 0; index < count; index++) {
        if (!near(value[index], expected[index])) {
            printf("  %s [%d]: %.9g, expected %.9g\n", what, index, (double)value[index], expected[index]);
            equal = 0;
        }
    }
    return equal;
}

static int same_bits(const void *first, const void *second, size_t size) {
    return memcmp(first, second, size) == 0;
}

/* ---- References in double precision ---- */

static void to_double(double destination[4][4], const Matrix4 source) {
    for (int row = 0; row < 4; row++)
        for (int column = 0; column < 4; column++)
            destination[row][column] = source[row][column];
}

/* product row i = the sum over j of first[i][j] times row j of second. With the row
 * convention of the game this applies first and then second to a point. */
static void ref_mul(double product[4][4], const double first[4][4], const double second[4][4]) {
    double result[4][4];
    for (int row = 0; row < 4; row++) {
        for (int column = 0; column < 4; column++) {
            result[row][column] = 0.0;
            for (int inner = 0; inner < 4; inner++)
                result[row][column] += first[row][inner] * second[inner][column];
        }
    }
    memcpy(product, result, sizeof(result));
}

static void ref_identity(double matrix[4][4]) {
    for (int row = 0; row < 4; row++)
        for (int column = 0; column < 4; column++)
            matrix[row][column] = row == column ? 1.0 : 0.0;
}

/* The rotation by angle about a unit axis, counterclockwise seen from the tip of the axis
 * in a right handed frame, in the row convention: the image of basis vector i is row i.
 * Rodrigues' formula: e' = e cos + (n x e) sin + n (n . e)(1 - cos). */
static void ref_rotation(double matrix[4][4], double angle, double x, double y, double z) {
    double length = sqrt(x * x + y * y + z * z);
    double axis[3] = {x / length, y / length, z / length};
    double cosine = cos(angle);
    double sine = sin(angle);

    ref_identity(matrix);
    for (int basis = 0; basis < 3; basis++) {
        double vector[3] = {0.0, 0.0, 0.0};
        double cross[3];
        double along;
        vector[basis] = 1.0;
        cross[0] = axis[1] * vector[2] - axis[2] * vector[1];
        cross[1] = axis[2] * vector[0] - axis[0] * vector[2];
        cross[2] = axis[0] * vector[1] - axis[1] * vector[0];
        along = axis[basis];
        for (int lane = 0; lane < 3; lane++)
            matrix[basis][lane] = vector[lane] * cosine + cross[lane] * sine + axis[lane] * along * (1.0 - cosine);
    }
}

/* The plain matrix of a matrix in the scaled form. */
static void ref_plain(double plain[4][4], const double scaled[4][4]) {
    for (int row = 0; row < 3; row++) {
        for (int lane = 0; lane < 3; lane++)
            plain[row][lane] = scaled[row][lane] * scaled[row][3];
        plain[row][3] = 0.0;
    }
    for (int lane = 0; lane < 4; lane++)
        plain[3][lane] = scaled[3][lane];
}

/* The scaled form after a rotation is put before it: the rotation rows are replaced, the
 * scales and the translation stay. */
static void ref_rotate_scaled(double scaled[4][4], const double rotation[4][4]) {
    double result[3][3];
    for (int row = 0; row < 3; row++)
        for (int lane = 0; lane < 3; lane++)
            result[row][lane] = rotation[row][0] * scaled[0][lane] + rotation[row][1] * scaled[1][lane] +
                                rotation[row][2] * scaled[2][lane];
    for (int row = 0; row < 3; row++)
        for (int lane = 0; lane < 3; lane++)
            scaled[row][lane] = result[row][lane];
}

/* The unit quaternion of a rotation by angle about an axis. */
static void ref_quaternion(double quaternion[4], double angle, double x, double y, double z) {
    double length = sqrt(x * x + y * y + z * z);
    double sine = sin(angle * 0.5);
    quaternion[0] = x / length * sine;
    quaternion[1] = y / length * sine;
    quaternion[2] = z / length * sine;
    quaternion[3] = cos(angle * 0.5);
}

/* ---- Test data ---- */

/* A matrix in the scaled form: a rotation, three scales and a translation. */
static void make_scaled(Matrix4 matrix, double angle, double x, double y, double z) {
    double rotation[4][4];
    ref_rotation(rotation, angle, x, y, z);
    for (int row = 0; row < 3; row++)
        for (int lane = 0; lane < 3; lane++)
            matrix[row][lane] = (float)rotation[row][lane];
    matrix[0][3] = 1.5f;
    matrix[1][3] = 0.75f;
    matrix[2][3] = 2.25f;
    matrix[3][0] = 3.0f;
    matrix[3][1] = -4.5f;
    matrix[3][2] = 7.25f;
    matrix[3][3] = 1.0f;
}

static const Matrix4 general_matrix = {
    {0.5f, -1.25f, 2.0f, 0.75f},
    {1.5f, 0.25f, -0.5f, -2.0f},
    {-3.0f, 1.0f, 0.125f, 1.25f},
    {4.0f, -2.5f, 6.0f, 0.5f},
};

static const Matrix4 other_matrix = {
    {-0.75f, 2.0f, 0.5f, 1.0f},
    {0.25f, -1.5f, 3.0f, -0.5f},
    {2.5f, 0.5f, -1.0f, 2.0f},
    {-1.0f, 3.5f, 0.75f, 1.5f},
};

static int angle_bits(float angle) {
    int bits;
    memcpy(&bits, &angle, 4);
    return bits;
}

/* ---- The plain matrix functions ---- */

static void test_identity_and_copies(void) {
    Matrix4 matrix;
    Matrix4 result;
    double expected[4][4];
    double source[4][4];

    memset(matrix, 0xAA, sizeof(matrix));
    x1_MATRIX_identity(matrix);
    ref_identity(expected);
    CHECK(near_matrix(matrix, expected, "identity"));

    memset(matrix, 0xAA, sizeof(matrix));
    x1_MATRIX_identity4s(matrix);
    expected[0][3] = expected[1][3] = expected[2][3] = 1.0;
    CHECK(near_matrix(matrix, expected, "identity4s"));

    /* The scaled form to the plain form. */
    memcpy(matrix, general_matrix, sizeof(matrix));
    to_double(source, general_matrix);
    ref_plain(expected, source);
    x1_MATRIX_convert4(result, matrix);
    CHECK(near_matrix(result, expected, "convert4"));
    CHECK(same_bits(matrix, general_matrix, sizeof(matrix)));
    /* In place, as the hair code calls it. */
    x1_MATRIX_convert4(matrix, matrix);
    CHECK(near_matrix(matrix, expected, "convert4 in place"));

    /* The plain form to the scaled form: the rows stay and lane w receives their length.
     * Converting back multiplies each row by its length. */
    to_double(expected, general_matrix);
    for (int row = 0; row < 3; row++)
        expected[row][3] =
            sqrt(source[row][0] * source[row][0] + source[row][1] * source[row][1] + source[row][2] * source[row][2]);
    x1_MATRIX_convert4s(result, general_matrix);
    CHECK(near_matrix(result, expected, "convert4s"));

    /* A scaled matrix with unit rows round trips through both conversions. */
    {
        Matrix4 scaled;
        Matrix4 plain;
        Matrix4 back;
        double plain_expected[4][4];
        double scaled_double[4][4];
        make_scaled(scaled, 0.7, 1.0, -2.0, 0.5);
        to_double(scaled_double, scaled);
        ref_plain(plain_expected, scaled_double);
        x1_MATRIX_convert4(plain, scaled);
        CHECK(near_matrix(plain, plain_expected, "convert4 of a scaled matrix"));
        x1_MATRIX_convert4s(back, plain);
        /* The rows of back are the scaled rows and lane w is the scale. */
        for (int row = 0; row < 3; row++) {
            CHECK(near(back[row][3], scaled[row][3]));
            for (int lane = 0; lane < 3; lane++)
                CHECK(near(back[row][lane], plain_expected[row][lane]));
        }
    }

    /* Transposes. */
    x1_MATRIX_transpose4(result, general_matrix);
    for (int row = 0; row < 4; row++)
        for (int column = 0; column < 4; column++)
            CHECK(result[row][column] == general_matrix[column][row]);

    memcpy(matrix, general_matrix, sizeof(matrix));
    x1_MATRIX_transpose3(matrix);
    for (int row = 0; row < 4; row++) {
        for (int column = 0; column < 4; column++) {
            if (row < 3 && column < 3)
                CHECK(matrix[row][column] == general_matrix[column][row]);
            else
                CHECK(matrix[row][column] == general_matrix[row][column]);
        }
    }

    /* The print function prints four rows and returns the length of the last one. */
    CHECK(x1_MATRIX_print(general_matrix) == (int)strlen("\t   4.000   -2.500    6.000    0.500\n"));
}

static void test_products(void) {
    Matrix4 matrix;
    Matrix4 other;
    Matrix4 result;
    double scaled[4][4];
    double plain[4][4];
    double second[4][4];
    double expected[4][4];

    /* destination = other * plain(matrix), and matrix receives its plain form. */
    memcpy(matrix, general_matrix, sizeof(matrix));
    memcpy(other, other_matrix, sizeof(other));
    to_double(scaled, general_matrix);
    ref_plain(plain, scaled);
    to_double(second, other_matrix);
    ref_mul(expected, second, plain);
    x1_MATRIX_convert4MulMatrix(result, matrix, other);
    CHECK(near_matrix(result, expected, "convert4MulMatrix"));
    CHECK(near_matrix(matrix, plain, "convert4MulMatrix source"));
    CHECK(same_bits(other, other_matrix, sizeof(other)));

    /* destination = plain(matrix) * other, and matrix is not written. */
    memcpy(matrix, general_matrix, sizeof(matrix));
    ref_mul(expected, plain, second);
    x1_MATRIX_convert4MulMatrixRev(result, matrix, other);
    CHECK(near_matrix(result, expected, "convert4MulMatrixRev"));
    CHECK(same_bits(matrix, general_matrix, sizeof(matrix)));
    /* The product is what the current matrix registers hold afterwards. */
    {
        Matrix4 current;
        x1_CUR_MATRIX_Get(current);
        CHECK(same_bits(current, result, sizeof(current)));
    }

    /* The destination may be the scaled operand. */
    memcpy(matrix, general_matrix, sizeof(matrix));
    x1_MATRIX_convert4MulMatrixRev(matrix, matrix, other);
    CHECK(near_matrix(matrix, expected, "convert4MulMatrixRev in place"));

    /* mul4sx3 with a rotation: the rotation goes before the rotation rows, the scales and
     * the translation stay and [3][3] becomes 1. */
    {
        Matrix4 source;
        Matrix4 rotation;
        double rotation_double[4][4];
        make_scaled(source, 1.1, 0.3, 1.0, -0.6);
        source[3][3] = 5.0f;
        to_double(expected, source);
        ref_rotation(rotation_double, -0.9, 2.0, 1.0, 3.0);
        for (int row = 0; row < 4; row++)
            for (int column = 0; column < 4; column++)
                rotation[row][column] = (float)rotation_double[row][column];
        ref_rotate_scaled(expected, rotation_double);
        expected[3][3] = 1.0;
        x1_MATRIX_mul4sx3(result, source, rotation);
        CHECK(near_matrix(result, expected, "mul4sx3"));
        x1_MATRIX_mul4sx3(source, source, rotation);
        CHECK(near_matrix(source, expected, "mul4sx3 in place"));
    }

    /* mul4sx3 with a last row in the second operand. The game code adds, to entry c of the
     * translation, the sum over j of source[j][c] * rotation[3][j] times the scale of row c
     * (not of row j). */
    {
        Matrix4 source;
        Matrix4 second_operand;
        memcpy(source, general_matrix, sizeof(source));
        memcpy(second_operand, other_matrix, sizeof(second_operand));
        to_double(scaled, general_matrix);
        for (int row = 0; row < 3; row++) {
            for (int column = 0; column < 3; column++) {
                expected[row][column] = 0.0;
                for (int inner = 0; inner < 3; inner++)
                    expected[row][column] += second[row][inner] * scaled[inner][column];
            }
            expected[row][3] = scaled[row][3];
        }
        for (int column = 0; column < 3; column++) {
            expected[3][column] = scaled[3][column];
            for (int inner = 0; inner < 3; inner++)
                expected[3][column] += second[3][inner] * scaled[inner][column] * scaled[column][3];
        }
        expected[3][3] = 1.0;
        x1_MATRIX_mul4sx3(result, source, second_operand);
        CHECK(near_matrix(result, expected, "mul4sx3 with a last row"));
    }
}

static void test_rotations(void) {
    static const double axes[][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {1, 2, 3}, {-0.5, 0.25, 4.0}};
    static const double angles[] = {0.0, 0.3, -1.2, PI / 2, 2.5, -3.0};
    Matrix4 rotation;
    double expected[4][4];

    /* The rotation matrix about any axis, which need not have unit length. */
    for (size_t axis = 0; axis < sizeof(axes) / sizeof(axes[0]); axis++) {
        for (size_t index = 0; index < sizeof(angles) / sizeof(angles[0]); index++) {
            memset(rotation, 0xAA, sizeof(rotation));
            x1_MATRIX_rotate4(rotation, (float)angles[index], (float)axes[axis][0], (float)axes[axis][1],
                              (float)axes[axis][2]);
            ref_rotation(expected, (float)angles[index], axes[axis][0], axes[axis][1], axes[axis][2]);
            CHECK(near_matrix(rotation, expected, "rotate4"));
        }
    }

    /* The handedness in numbers: a quarter turn about Z takes the X axis to the Y axis. */
    x1_MATRIX_rotate4(rotation, (float)(PI / 2), 0.0f, 0.0f, 1.0f);
    CHECK(near(rotation[0][0], 0.0) && near(rotation[0][1], 1.0) && near(rotation[0][2], 0.0));
    CHECK(near(rotation[1][0], -1.0) && near(rotation[1][1], 0.0) && near(rotation[1][2], 0.0));

    /* The three axis rotations of a plain matrix: the rotation goes before the 3x3 part, the
     * translation stays and the fourth column becomes (0, 0, 0, 1). The 4s forms do the same
     * to the scaled form and keep the scales. */
    for (int axis = 0; axis < 3; axis++) {
        for (size_t index = 0; index < sizeof(angles) / sizeof(angles[0]); index++) {
            float angle = (float)angles[index];
            Matrix4 matrix;
            double source[4][4];
            double turn[4][4];

            ref_rotation(turn, angle, axis == 0, axis == 1, axis == 2);

            memcpy(matrix, general_matrix, sizeof(matrix));
            to_double(source, general_matrix);
            ref_rotate_scaled(source, turn);
            source[0][3] = source[1][3] = source[2][3] = 0.0;
            source[3][3] = 1.0;
            if (axis == 0)
                x1_MATRIX_rotX4(matrix, angle);
            else if (axis == 1)
                x1_MATRIX_rotY4(matrix, angle);
            else
                x1_MATRIX_rotZ4(matrix, angle);
            CHECK(near_matrix(matrix, source, "rotX4, rotY4, rotZ4"));

            make_scaled(matrix, 0.8, -1.0, 0.5, 2.0);
            to_double(source, matrix);
            ref_rotate_scaled(source, turn);
            if (axis == 0)
                x1_MATRIX_rotX4s(matrix, angle);
            else if (axis == 1)
                x1_MATRIX_rotY4s(matrix, angle);
            else
                x1_MATRIX_rotZ4s(matrix, angle);
            CHECK(near_matrix(matrix, source, "rotX4s, rotY4s, rotZ4s"));
        }
    }

    /* The two empty functions exist and do nothing. */
    x1_MATRIX_rotXYZ();
    x1_MATRIX_rotZYX();
}

static void test_translation_and_scale(void) {
    Matrix4 matrix;
    double source[4][4];
    double expected[4][4];
    const double x = 1.5, y = -2.25, z = 0.75;

    /* translate4: the translation row grows by x * row0 + y * row1 + z * row2, all lanes. */
    memcpy(matrix, general_matrix, sizeof(matrix));
    to_double(source, general_matrix);
    memcpy(expected, source, sizeof(expected));
    for (int lane = 0; lane < 4; lane++)
        expected[3][lane] += x * source[0][lane] + y * source[1][lane] + z * source[2][lane];
    x1_MATRIX_translate4(matrix, (float)x, (float)y, (float)z);
    CHECK(near_matrix(matrix, expected, "translate4"));

    /* scale4: columns 0, 1 and 2 times x, y and z. */
    memcpy(matrix, general_matrix, sizeof(matrix));
    memcpy(expected, source, sizeof(expected));
    for (int row = 0; row < 4; row++) {
        expected[row][0] *= x;
        expected[row][1] *= y;
        expected[row][2] *= z;
    }
    x1_MATRIX_scale4(matrix, (float)x, (float)y, (float)z);
    CHECK(near_matrix(matrix, expected, "scale4"));

    /* translate4s: the same as translate4 on the plain form, lanes x, y and z only. */
    memcpy(matrix, general_matrix, sizeof(matrix));
    memcpy(expected, source, sizeof(expected));
    for (int lane = 0; lane < 3; lane++)
        expected[3][lane] += x * source[0][lane] * source[0][3] + y * source[1][lane] * source[1][3] +
                             z * source[2][lane] * source[2][3];
    x1_MATRIX_translate4s(matrix, (float)x, (float)y, (float)z);
    CHECK(near_matrix(matrix, expected, "translate4s"));

    /* scale4s: the three scales times x, y and z. */
    memcpy(matrix, general_matrix, sizeof(matrix));
    memcpy(expected, source, sizeof(expected));
    expected[0][3] *= x;
    expected[1][3] *= y;
    expected[2][3] *= z;
    x1_MATRIX_scale4s(matrix, (float)x, (float)y, (float)z);
    CHECK(near_matrix(matrix, expected, "scale4s"));
}

/* ---- Quaternions ---- */

static void test_quaternions(void) {
    /* Angles below and above the point where the trace turns negative, about axes that make
     * each of x, y and z the largest component in turn. */
    static const double cases[][4] = {
        {0.4, 1, 0, 0},   {0.4, 0, 1, 0},     {0.4, 0, 0, 1},      {1.3, 1, -2, 0.5}, {-0.9, 0.2, 0.3, 1},
        {3.0, 1, 0, 0},   {3.0, 0, 1, 0},     {3.0, 0, 0, 1},      {2.9, 3, 1, 0.5},  {2.9, 0.5, 3, 1},
        {2.9, 1, 0.5, 3}, {2.6, -1, 0.25, 2}, {3.1, 0.5, -2, 0.3}, {PI / 2, 1, 1, 1},
    };

    for (size_t index = 0; index < sizeof(cases) / sizeof(cases[0]); index++) {
        double angle = cases[index][0];
        double expected_quaternion[4];
        double expected_matrix[4][4];
        float quaternion_in[4];
        float quaternion_out[4];
        float flat[16];
        Matrix4 matrix;

        ref_quaternion(expected_quaternion, angle, cases[index][1], cases[index][2], cases[index][3]);
        ref_rotation(expected_matrix, angle, cases[index][1], cases[index][2], cases[index][3]);

        /* The quaternion to its matrix. */
        for (int lane = 0; lane < 4; lane++)
            quaternion_in[lane] = (float)expected_quaternion[lane];
        memset(matrix, 0xAA, sizeof(matrix));
        x1_QUAT_toMatrix4(quaternion_in, matrix);
        CHECK(near_matrix(matrix, expected_matrix, "QUAT_toMatrix4"));

        /* The matrix to its quaternion. q and -q are the same rotation. With a positive
         * trace the function gives the one with a positive w. Otherwise it gives the one
         * whose component of the largest diagonal entry is positive. */
        for (int row = 0; row < 4; row++)
            for (int column = 0; column < 4; column++)
                flat[row * 4 + column] = (float)expected_matrix[row][column];
        x1_MATRIX_toQuat4(flat, quaternion_out);
        {
            double trace = expected_matrix[0][0] + expected_matrix[1][1] + expected_matrix[2][2];
            double signed_quaternion[4];
            double sign = 1.0;
            if (trace <= 0.0) {
                int largest = 0;
                if (expected_matrix[1][1] > expected_matrix[largest][largest])
                    largest = 1;
                if (expected_matrix[2][2] > expected_matrix[largest][largest])
                    largest = 2;
                if (expected_quaternion[largest] < 0.0)
                    sign = -1.0;
            }
            for (int lane = 0; lane < 4; lane++)
                signed_quaternion[lane] = sign * expected_quaternion[lane];
            CHECK(near_vector(quaternion_out, signed_quaternion, 4, "MATRIX_toQuat4"));
        }

        /* The quaternion to an axis and an angle. The angle comes out negated. Near half
         * angles of zero the division by a small sine loses digits, so the cases here stay
         * away from it. */
        {
            float axis_angle[4];
            double length = sqrt(cases[index][1] * cases[index][1] + cases[index][2] * cases[index][2] +
                                 cases[index][3] * cases[index][3]);
            double sign = angle < 0.0 ? -1.0 : 1.0;
            double expected_axis[4] = {sign * cases[index][1] / length, sign * cases[index][2] / length,
                                       sign * cases[index][3] / length, -fabs(angle)};
            x1_QUAT_toAxis(quaternion_in, axis_angle);
            CHECK(near_vector(axis_angle, expected_axis, 4, "QUAT_toAxis"));
        }
    }

    /* The identity quaternion has no axis: the angle becomes zero and the axis is not
     * written. */
    {
        const float identity[4] = {0.0f, 0.0f, 0.0f, 1.0f};
        float axis_angle[4] = {7.0f, 8.0f, 9.0f, 10.0f};
        x1_QUAT_toAxis(identity, axis_angle);
        CHECK(axis_angle[0] == 7.0f && axis_angle[1] == 8.0f && axis_angle[2] == 9.0f && axis_angle[3] == 0.0f);
    }

    /* A matrix of a half turn, where the root of the largest component is taken. */
    {
        const float half_turn_y[16] = {-1, 0, 0, 0, 0, 1, 0, 0, 0, 0, -1, 0, 0, 0, 0, 1};
        const double expected[4] = {0.0, 1.0, 0.0, 0.0};
        float quaternion[4];
        x1_MATRIX_toQuat4(half_turn_y, quaternion);
        CHECK(near_vector(quaternion, expected, 4, "MATRIX_toQuat4 of a half turn"));
    }
}

static void test_interpolation(void) {
    double first_double[4];
    double second_double[4];
    Vector4 first;
    Vector4 second;
    Vector4 negated;
    Vector4 result;
    double expected[4];

    /* Two rotations 1.4 radians apart about one axis: the dot product is cos(0.7). */
    ref_quaternion(first_double, 0.5, 1.0, 2.0, -0.5);
    ref_quaternion(second_double, 1.9, 1.0, 2.0, -0.5);
    first = (Vector4){(float)first_double[0], (float)first_double[1], (float)first_double[2], (float)first_double[3]};
    second =
        (Vector4){(float)second_double[0], (float)second_double[1], (float)second_double[2], (float)second_double[3]};
    negated = (Vector4){-second.x, -second.y, -second.z, -second.w};

    /* Spherical: the ends, and halfway the rotation by the mean angle about the same axis. */
    x1_QUAT_interpS(1.0f, 0.0f, &result, &first, &second);
    CHECK(near_vector(&result.x, first_double, 4, "interpS at 0"));
    x1_QUAT_interpS(0.0f, 1.0f, &result, &first, &second);
    CHECK(near_vector(&result.x, second_double, 4, "interpS at 1"));
    ref_quaternion(expected, 1.2, 1.0, 2.0, -0.5);
    x1_QUAT_interpS(0.5f, 0.5f, &result, &first, &second);
    CHECK(near_vector(&result.x, expected, 4, "interpS halfway"));
    ref_quaternion(expected, 0.5 + 1.4 * 0.25, 1.0, 2.0, -0.5);
    x1_QUAT_interpS(0.75f, 0.25f, &result, &first, &second);
    CHECK(near_vector(&result.x, expected, 4, "interpS at a quarter"));
    /* The destination may be an operand. */
    result = first;
    x1_QUAT_interpS(0.75f, 0.25f, &result, &result, &second);
    CHECK(near_vector(&result.x, expected, 4, "interpS in place"));

    /* A negative dot product. The second quaternion is negated, which makes it the near
     * one, but the weights are still taken from the angle of the dot product as computed:
     * a = acos(dot), weights sin(w * a) / sin(a). The ends are still exact. */
    {
        double dot = -(first_double[0] * second_double[0] + first_double[1] * second_double[1] +
                       first_double[2] * second_double[2] + first_double[3] * second_double[3]);
        double angle = acos(dot);
        double weight = sin(0.5 * angle) / sin(angle);
        CHECK(dot < 0.0);
        x1_QUAT_interpS(1.0f, 0.0f, &result, &first, &negated);
        CHECK(near_vector(&result.x, first_double, 4, "interpS at 0, negative dot"));
        x1_QUAT_interpS(0.0f, 1.0f, &result, &first, &negated);
        CHECK(near_vector(&result.x, second_double, 4, "interpS at 1, negative dot"));
        for (int lane = 0; lane < 4; lane++)
            expected[lane] = weight * first_double[lane] + weight * second_double[lane];
        x1_QUAT_interpS(0.5f, 0.5f, &result, &first, &negated);
        CHECK(near_vector(&result.x, expected, 4, "interpS halfway, negative dot"));
        /* The direction is the one of the halfway rotation. The length is not 1: the
         * weights grow with the angle and here the result is more than twice too long. */
        {
            double halfway[4];
            double length = sqrt((double)result.x * result.x + (double)result.y * result.y +
                                 (double)result.z * result.z + (double)result.w * result.w);
            ref_quaternion(halfway, 1.2, 1.0, 2.0, -0.5);
            CHECK(near(result.x / length, halfway[0]) && near(result.y / length, halfway[1]) &&
                  near(result.z / length, halfway[2]) && near(result.w / length, halfway[3]));
            CHECK(near(length, 2.0 * weight * cos(0.35)));
            CHECK(length > 2.0);
        }
    }

    /* Equal operands: the weights are used as they are. */
    x1_QUAT_interpS(0.25f, 0.5f, &result, &first, &first);
    for (int lane = 0; lane < 4; lane++)
        expected[lane] = 0.75 * first_double[lane];
    CHECK(near_vector(&result.x, expected, 4, "interpS of equal operands"));

    /* Linear, with the same negation. */
    {
        float linear[4];
        for (int lane = 0; lane < 4; lane++)
            expected[lane] = 0.25 * first_double[lane] + 0.75 * second_double[lane];
        x1_QUAT_interpL(linear, &first.x, &second.x, 0.25f, 0.75f);
        CHECK(near_vector(linear, expected, 4, "interpL"));
        x1_QUAT_interpL(linear, &first.x, &negated.x, 0.25f, 0.75f);
        CHECK(near_vector(linear, expected, 4, "interpL, negative dot"));
        x1_QUAT_interpL(linear, &first.x, &second.x, 1.0f, 0.0f);
        CHECK(near_vector(linear, first_double, 4, "interpL at 0"));
        x1_QUAT_interpL(linear, &first.x, &second.x, 0.0f, 1.0f);
        CHECK(near_vector(linear, second_double, 4, "interpL at 1"));
        for (int lane = 0; lane < 4; lane++)
            expected[lane] = 0.5 * first_double[lane] + 0.5 * second_double[lane];
        x1_QUAT_interpL(linear, &first.x, &negated.x, 0.5f, 0.5f);
        CHECK(near_vector(linear, expected, 4, "interpL halfway, negative dot"));
    }
}

/* ---- The current matrix ---- */

static void test_current_matrix(void) {
    Matrix4 scaled;
    Matrix4 result;
    double source[4][4];
    double expected[4][4];

    /* The two identities. */
    x1_CUR_MATRIX_Unit();
    x1_CUR_MATRIX_Get(result);
    ref_identity(expected);
    CHECK(near_matrix(result, expected, "CUR_MATRIX_Unit"));
    x1_CUR_MATRIX_Unit4s();
    x1_CUR_MATRIX_Get(result);
    expected[0][3] = expected[1][3] = expected[2][3] = 1.0;
    CHECK(near_matrix(result, expected, "CUR_MATRIX_Unit4s"));

    /* Set and Get move all 16 values bit for bit, and the matrix lives in vf27..vf30. */
    memcpy(scaled, general_matrix, sizeof(scaled));
    x1_CUR_MATRIX_Set(scaled);
    CHECK(same_bits(x1_vu0_vf[27], general_matrix[0], 16) && same_bits(x1_vu0_vf[28], general_matrix[1], 16) &&
          same_bits(x1_vu0_vf[29], general_matrix[2], 16) && same_bits(x1_vu0_vf[30], general_matrix[3], 16));
    memset(result, 0xAA, sizeof(result));
    x1_CUR_MATRIX_Get(result);
    CHECK(same_bits(result, general_matrix, sizeof(result)));

    /* GetT gives the translation with w = 1 and leaves the matrix alone. */
    {
        Vector4 translation = {9.0f, 9.0f, 9.0f, 9.0f};
        x1_CUR_MATRIX_GetT(&translation);
        CHECK(translation.x == 4.0f && translation.y == -2.5f && translation.z == 6.0f && translation.w == 1.0f);
        x1_CUR_MATRIX_Get(result);
        CHECK(same_bits(result, general_matrix, sizeof(result)));
    }

    /* SetT replaces x, y and z of the translation and nothing else. */
    {
        const Vector4 translation = {-7.0f, 8.5f, 0.25f, 123.0f};
        x1_CUR_MATRIX_SetT(&translation);
        x1_CUR_MATRIX_Get(result);
        to_double(expected, general_matrix);
        expected[3][0] = -7.0;
        expected[3][1] = 8.5;
        expected[3][2] = 0.25;
        CHECK(near_matrix(result, expected, "CUR_MATRIX_SetT"));
    }

    /* SetR replaces the rotation and keeps the scales and the translation. */
    {
        Matrix4 rotation;
        memcpy(rotation, other_matrix, sizeof(rotation));
        x1_CUR_MATRIX_Set(scaled);
        x1_CUR_MATRIX_SetR(rotation);
        x1_CUR_MATRIX_Get(result);
        to_double(expected, general_matrix);
        for (int row = 0; row < 3; row++)
            for (int lane = 0; lane < 3; lane++)
                expected[row][lane] = other_matrix[row][lane];
        CHECK(near_matrix(result, expected, "CUR_MATRIX_SetR"));
    }

    /* Txyz4s: the displacement is in the frame of the matrix, scales included, so the plain
     * translation grows by d.x * row0 + d.y * row1 + d.z * row2 of the plain form. Lane w of
     * the displacement is not used and lane w of the translation is kept. */
    {
        const Vector4 displacement = {1.5f, -2.25f, 0.75f, 99.0f};
        double plain[4][4];
        x1_CUR_MATRIX_Set(scaled);
        x1_CUR_MATRIX_Txyz4s(&displacement);
        x1_CUR_MATRIX_Get(result);
        to_double(source, general_matrix);
        ref_plain(plain, source);
        memcpy(expected, source, sizeof(expected));
        for (int lane = 0; lane < 3; lane++)
            expected[3][lane] += 1.5 * plain[0][lane] - 2.25 * plain[1][lane] + 0.75 * plain[2][lane];
        CHECK(near_matrix(result, expected, "CUR_MATRIX_Txyz4s"));

        /* The same as the function on a matrix in memory. */
        {
            Matrix4 memory;
            memcpy(memory, general_matrix, sizeof(memory));
            x1_MATRIX_translate4s(memory, 1.5f, -2.25f, 0.75f);
            to_double(expected, memory);
            CHECK(near_matrix(result, expected, "CUR_MATRIX_Txyz4s against MATRIX_translate4s"));
        }
    }

    /* Sxyz4s: the three scales times x, y and z. */
    {
        const Vector4 scale = {2.0f, -0.5f, 3.0f, 99.0f};
        x1_CUR_MATRIX_Set(scaled);
        x1_CUR_MATRIX_Sxyz4s(&scale);
        x1_CUR_MATRIX_Get(result);
        to_double(expected, general_matrix);
        expected[0][3] *= 2.0;
        expected[1][3] *= -0.5;
        expected[2][3] *= 3.0;
        CHECK(near_matrix(result, expected, "CUR_MATRIX_Sxyz4s"));
    }
}

static void test_current_rotations(void) {
    static const double angles[] = {0.0, 0.3, -1.2, PI / 2, 2.5, -3.0, 6.0};
    Matrix4 scaled;
    Matrix4 result;
    double expected[4][4];
    double turn[4][4];

    /* The handedness in numbers: from the identity, a quarter turn about Z takes the X axis
     * (row 0) to the Y axis, about X the Y axis to Z and about Y the Z axis to X. */
    {
        int quarter = angle_bits((float)(PI / 2));
        x1_CUR_MATRIX_Unit4s();
        x1_CUR_MATRIX_Rz4s(&quarter);
        x1_CUR_MATRIX_Get(result);
        CHECK(near(result[0][0], 0.0) && near(result[0][1], 1.0) && near(result[0][2], 0.0));
        CHECK(near(result[1][0], -1.0) && near(result[1][1], 0.0) && near(result[1][2], 0.0));
        x1_CUR_MATRIX_Unit4s();
        x1_CUR_MATRIX_Rx4s(&quarter);
        x1_CUR_MATRIX_Get(result);
        CHECK(near(result[1][0], 0.0) && near(result[1][1], 0.0) && near(result[1][2], 1.0));
        CHECK(near(result[2][0], 0.0) && near(result[2][1], -1.0) && near(result[2][2], 0.0));
        x1_CUR_MATRIX_Unit4s();
        x1_CUR_MATRIX_Ry4s(&quarter);
        x1_CUR_MATRIX_Get(result);
        CHECK(near(result[2][0], 1.0) && near(result[2][1], 0.0) && near(result[2][2], 0.0));
        CHECK(near(result[0][0], 0.0) && near(result[0][1], 0.0) && near(result[0][2], -1.0));
    }

    /* Each axis rotation goes before the rotation held. The scales and the translation stay
     * and lane w of the translation becomes 1. */
    for (int axis = 0; axis < 3; axis++) {
        for (size_t index = 0; index < sizeof(angles) / sizeof(angles[0]); index++) {
            float angle = (float)angles[index];
            int bits = angle_bits(angle);

            make_scaled(scaled, 0.8, -1.0, 0.5, 2.0);
            scaled[3][3] = 0.5f;
            to_double(expected, scaled);
            ref_rotation(turn, angle, axis == 0, axis == 1, axis == 2);
            ref_rotate_scaled(expected, turn);
            expected[3][3] = 1.0;

            x1_CUR_MATRIX_Set(scaled);
            if (axis == 0)
                x1_CUR_MATRIX_Rx4s(&bits);
            else if (axis == 1)
                x1_CUR_MATRIX_Ry4s(&bits);
            else
                x1_CUR_MATRIX_Rz4s(&bits);
            x1_CUR_MATRIX_Get(result);
            CHECK(near_matrix(result, expected, "CUR_MATRIX_Rx4s, Ry4s, Rz4s"));

            /* The same turn as the function on a matrix in memory. */
            {
                Matrix4 memory;
                double memory_double[4][4];
                memcpy(memory, scaled, sizeof(memory));
                if (axis == 0)
                    x1_MATRIX_rotX4s(memory, angle);
                else if (axis == 1)
                    x1_MATRIX_rotY4s(memory, angle);
                else
                    x1_MATRIX_rotZ4s(memory, angle);
                to_double(memory_double, memory);
                CHECK(near_matrix(result, memory_double, "CUR_MATRIX rotation against MATRIX rotation"));
            }
        }
    }

    /* The three rotations in one call: angles[0] about Z, angles[1] about Y, angles[2] about
     * X, put before the matrix in that order. The rotation rows become Rx * Ry * Rz * rows,
     * so a point is turned about X first, then about Y, then about Z. */
    {
        static const float sets[][3] = {
            {0.3f, 0.0f, 0.0f},  {0.0f, 0.3f, 0.0f},  {0.0f, 0.0f, 0.3f},
            {0.4f, -1.1f, 2.0f}, {-2.5f, 0.7f, 1.3f}, {1.5707964f, 1.5707964f, 0.0f},
        };
        for (size_t set = 0; set < sizeof(sets) / sizeof(sets[0]); set++) {
            int bits[3] = {angle_bits(sets[set][0]), angle_bits(sets[set][1]), angle_bits(sets[set][2])};
            Matrix4 stepwise;

            make_scaled(scaled, -0.6, 0.5, 1.0, -2.0);
            scaled[3][3] = 0.5f;
            to_double(expected, scaled);
            ref_rotation(turn, sets[set][0], 0, 0, 1);
            ref_rotate_scaled(expected, turn);
            ref_rotation(turn, sets[set][1], 0, 1, 0);
            ref_rotate_scaled(expected, turn);
            ref_rotation(turn, sets[set][2], 1, 0, 0);
            ref_rotate_scaled(expected, turn);
            expected[3][3] = 1.0;

            x1_CUR_MATRIX_Set(scaled);
            x1_CUR_MATRIX_Rzyx4s(bits);
            x1_CUR_MATRIX_Get(result);
            CHECK(near_matrix(result, expected, "CUR_MATRIX_Rzyx4s"));

            /* The single rotations in the same order give the same bits. */
            x1_CUR_MATRIX_Set(scaled);
            x1_CUR_MATRIX_Rz4s(&bits[0]);
            x1_CUR_MATRIX_Ry4s(&bits[1]);
            x1_CUR_MATRIX_Rx4s(&bits[2]);
            x1_CUR_MATRIX_Get(stepwise);
            CHECK(same_bits(result, stepwise, sizeof(result)));

            /* The other order is a different matrix when more than one angle is set. */
            if (set >= 3) {
                double other_order[4][4];
                to_double(other_order, scaled);
                ref_rotation(turn, sets[set][2], 1, 0, 0);
                ref_rotate_scaled(other_order, turn);
                ref_rotation(turn, sets[set][1], 0, 1, 0);
                ref_rotate_scaled(other_order, turn);
                ref_rotation(turn, sets[set][0], 0, 0, 1);
                ref_rotate_scaled(other_order, turn);
                double largest = 0.0;
                for (int row = 0; row < 3; row++)
                    for (int lane = 0; lane < 3; lane++)
                        largest = fmax(largest, fabs(other_order[row][lane] - result[row][lane]));
                CHECK(largest > 0.01);
            }
        }
    }

    /* The order in numbers, with quarter turns about Z and Y: a point is turned about Y
     * before it is turned about Z. */
    {
        int bits[3] = {angle_bits(1.5707964f), angle_bits(1.5707964f), angle_bits(0.0f)};
        x1_CUR_MATRIX_Unit4s();
        x1_CUR_MATRIX_Rzyx4s(bits);
        x1_CUR_MATRIX_Get(result);
        /* Row 0 is the image of the X axis: Ry takes X to -Z, then Rz leaves Z alone. */
        CHECK(near(result[0][0], 0.0) && near(result[0][1], 0.0) && near(result[0][2], -1.0));
        /* Row 1 is the image of the Y axis: Ry leaves it, then Rz takes Y to -X. */
        CHECK(near(result[1][0], -1.0) && near(result[1][1], 0.0) && near(result[1][2], 0.0));
    }
}

static void test_current_product(void) {
    Matrix4 scaled;
    Matrix4 local;
    Matrix4 result;
    double source[4][4];
    double plain[4][4];
    double expected[4][4];

    /* 4s3: the 3x3 part of local goes before the rotation, and the last row of local is a
     * displacement in the frame of the matrix before the call, scales included. Lane w of
     * the rows of local is not used. */
    make_scaled(scaled, 0.9, 1.0, -0.5, 0.25);
    scaled[3][3] = 0.5f;
    memcpy(local, other_matrix, sizeof(local));
    to_double(source, scaled);
    ref_plain(plain, source);
    memcpy(expected, source, sizeof(expected));
    for (int row = 0; row < 3; row++)
        for (int lane = 0; lane < 3; lane++)
            expected[row][lane] = other_matrix[row][0] * source[0][lane] + other_matrix[row][1] * source[1][lane] +
                                  other_matrix[row][2] * source[2][lane];
    for (int lane = 0; lane < 3; lane++)
        expected[3][lane] += other_matrix[3][0] * plain[0][lane] + other_matrix[3][1] * plain[1][lane] +
                             other_matrix[3][2] * plain[2][lane];
    expected[3][3] = 1.0;

    x1_CUR_MATRIX_Set(scaled);
    x1_CUR_MATRIX_4s3(local);
    x1_CUR_MATRIX_Get(result);
    CHECK(near_matrix(result, expected, "CUR_MATRIX_4s3"));
    CHECK(same_bits(local, other_matrix, sizeof(local)));

    /* A whole joint as the animation code builds it: translation, three angles, scale, and
     * the conversion to a plain matrix. The plain matrix is S * Rx * Ry * Rz * T applied to
     * a point in that order, in front of the parent matrix. */
    {
        const Vector4 translation = {1.0f, -2.0f, 3.0f, 0.0f};
        const Vector4 scale = {2.0f, 0.5f, 1.5f, 0.0f};
        const float angles[3] = {0.4f, -1.1f, 2.0f};
        int bits[3] = {angle_bits(angles[0]), angle_bits(angles[1]), angle_bits(angles[2])};
        Matrix4 parent;
        Matrix4 plain_result;
        double parent_plain[4][4];
        double joint[4][4];
        double turn[4][4];
        double step[4][4];

        make_scaled(parent, 0.5, 0.0, 1.0, 1.0);
        to_double(source, parent);
        ref_plain(parent_plain, source);

        ref_identity(joint);
        joint[0][0] = 2.0;
        joint[1][1] = 0.5;
        joint[2][2] = 1.5;
        ref_rotation(turn, angles[2], 1, 0, 0);
        ref_mul(joint, joint, turn);
        ref_rotation(turn, angles[1], 0, 1, 0);
        ref_mul(joint, joint, turn);
        ref_rotation(turn, angles[0], 0, 0, 1);
        ref_mul(joint, joint, turn);
        ref_identity(step);
        step[3][0] = 1.0;
        step[3][1] = -2.0;
        step[3][2] = 3.0;
        ref_mul(joint, joint, step);
        /* The scales of the parent apply to the rotation rows of the child in the scaled
         * form: the scale of row i of the result is parent scale i times joint scale i. So
         * the reference is the product only for a parent without scales. */
        parent[0][3] = parent[1][3] = parent[2][3] = 1.0f;
        to_double(source, parent);
        ref_plain(parent_plain, source);
        ref_mul(expected, joint, parent_plain);

        x1_CUR_MATRIX_Set(parent);
        x1_CUR_MATRIX_Txyz4s(&translation);
        x1_CUR_MATRIX_Rzyx4s(bits);
        x1_CUR_MATRIX_Sxyz4s(&scale);
        x1_CUR_MATRIX_Get(result);
        x1_MATRIX_convert4(plain_result, result);
        CHECK(near_matrix(plain_result, expected, "a joint matrix"));
    }
}

int main(void) {
    /* Game threads run with rounding toward zero and without denormals. */
    zrt_float_mode_enter();

    CHECK(x1_vu0_vf[0][0] == 0.0f && x1_vu0_vf[0][3] == 1.0f);

    test_identity_and_copies();
    test_products();
    test_rotations();
    test_translation_and_scale();
    test_quaternions();
    test_interpolation();
    test_current_matrix();
    test_current_rotations();
    test_current_product();

    CHECK(x1_vu0_vf[0][0] == 0.0f && x1_vu0_vf[0][1] == 0.0f && x1_vu0_vf[0][2] == 0.0f && x1_vu0_vf[0][3] == 1.0f);

    printf("test_x1_matrix: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
