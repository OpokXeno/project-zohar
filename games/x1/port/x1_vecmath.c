/* The register file of the vector unit and the routines of its resident microprogram.
 *
 * The console kept one small program in the instruction memory of the unit for the whole run
 * of the game. The game code started a routine of it by address and read the results from the
 * registers. Each routine is a function here that performs the same single-precision
 * operations in the same order on the same registers, so the registers hold afterwards what
 * they held on the console.
 *
 * Conventions of the program:
 *
 *   vf28..vf31  the current matrix M. Each register is one column and the lanes are the rows,
 *               so vf31 is the translation. A matrix in memory is these four registers in
 *               order.
 *   vf24..vf27  the matrix under construction. Most routines build their result there and
 *               end with a copy to vf28..vf31.
 *   vf4..vf7    the arguments.
 *   vf1..vf3    working registers. Lane x of vf1 receives a sine or a cosine.
 *   vi13        the matrix stack pointer, in quadwords of the data memory. The stack is a
 *               ring of 32 matrices in quadwords 0 to 127. A push past the end wraps around.
 *   vi14, vi15  the return links. An entry from the game code clears its link. A call of the
 *               sine or the cosine from another routine leaves the address of the instruction
 *               pair to return to in vi15.
 *
 * The program ran instruction pairs. Both halves of a pair read their operands before either
 * writes its result. The functions keep to that where a pair reads and writes one register.
 *
 * The immediate register of the unit, which the sine loaded with its constants, is not part
 * of the register file. Nothing outside the sine read it.
 */
#include "x1_vecmath.h"

/* The port header of the game code renames printf, which the log header names in an attribute. */
#undef printf

#include "zohar/zlog.h"

/* Register 0 is the constant (0, 0, 0, 1). */
_Thread_local float x1_vu0_vf[32][4] = {{0.0f, 0.0f, 0.0f, 1.0f}};
_Thread_local uint32_t x1_vu0_vi[16];
_Thread_local float x1_vu0_acc[4];
_Thread_local float x1_vu0_q;
_Thread_local uint32_t x1_vu0_clip;
_Thread_local uint32_t x1_vu0_cmsar0;
_Thread_local float x1_vu0_data[256][4];

enum { X = X1_VU0_X, Y = X1_VU0_Y, Z = X1_VU0_Z, W = X1_VU0_W, XYZ = X1_VU0_XYZ, XYZW = X1_VU0_XYZW };
enum { LX = X1_LANE_X, LY = X1_LANE_Y, LZ = X1_LANE_Z, LW = X1_LANE_W };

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

/* sq and lq of the unit: a register to or from a quadword of the data memory. The address
 * wraps at the size of the memory. */
static void data_store(int reg, uint32_t quadword) {
    __builtin_memcpy(x1_vu0_data[quadword & 0xFFu], x1_vu0_vf[reg], 16);
}

static void data_load(int reg, uint32_t quadword) {
    __builtin_memcpy(x1_vu0_vf[reg], x1_vu0_data[quadword & 0xFFu], 16);
}

/*
 * The body of the sine (0x028). Entry 0x020 clears vi15 and runs it.
 *
 *   in   vf4.x  the angle in radians
 *   out  vf1.x  the sine of the angle
 *   also changed: vf2.x, vf3.x, ACC.x, vi1, vi2
 *
 * The angle is reduced to r = angle - n * pi with n = the angle / pi rounded to the nearest
 * integer, so r lies between -pi / 2 and pi / 2. The rounding is a truncation of
 * angle / pi + 0.5 for an angle that is not negative and of angle / pi - 0.5 for a negative
 * one. The sine of r is r + c3 r^3 + c5 r^5 + c7 r^7 + c9 r^9, summed in that order in the
 * accumulator. An odd n negates the result.
 */
static void micro_sin_body(void) {
    float product;
    uint32_t negative;
    int32_t whole;

    /* vf3.x = angle + 0. The sign of this sum is what the program tested four pairs later. */
    x1_vu0_vadd_bc(X, 3, 4, 0, LX);
    negative = x1_float_bits(x1_vu0_vf[3][0]) >> 31;
    /* vf1.x = 0.5 + angle / pi */
    x1_vu0_acc[0] = x1_vu0_vf[0][0] + 0.5f;
    product = x1_vu0_vf[4][0] * sine_reciprocal_pi;
    x1_vu0_vf[1][0] = x1_vu0_acc[0] + product;
    /* vf2.x = -0.5 + angle / pi */
    x1_vu0_acc[0] = x1_vu0_vf[0][0] + -0.5f;
    product = x1_vu0_vf[4][0] * sine_reciprocal_pi;
    x1_vu0_vf[2][0] = x1_vu0_acc[0] + product;
    /* vi1 = the sign bit of the status flag */
    x1_vu0_vi[1] = negative ? 2u : 0u;
    /* ACC.x = angle */
    x1_vu0_acc[0] = x1_vu0_vf[4][0] + x1_vu0_vf[0][0];
    /* vf3.x = n as an integer */
    x1_vu0_vftoi(X, 3, 1, 0);
    if (x1_vu0_vi[1] != 0)
        x1_vu0_vftoi(X, 3, 2, 0);
    /* vf1.x = r = angle - n * pi, and vi1 = the low 16 bits of n */
    x1_vu0_vitof(X, 1, 3, 0);
    product = x1_vu0_vf[1][0] * sine_pi;
    x1_vu0_vf[1][0] = x1_vu0_acc[0] - product;
    __builtin_memcpy(&whole, &x1_vu0_vf[3][0], 4);
    x1_vu0_vi[1] = (uint32_t)whole & 0xFFFFu;
    /* vf3.x = r^2, vf2.x = r^3, vi1 = n & 1 */
    x1_vu0_vmul(X, 3, 1, 1);
    x1_vu0_vi[2] = 1;
    x1_vu0_vmul(X, 2, 1, 3);
    x1_vu0_vi[1] &= x1_vu0_vi[2];
    /* ACC.x = r */
    x1_vu0_vmula_bc(X, 1, 0, LW);
    /* vf1.x = r^5, ACC.x += c3 * r^3 */
    x1_vu0_vmul(X, 1, 2, 3);
    product = x1_vu0_vf[2][0] * sine_power3;
    x1_vu0_acc[0] = x1_vu0_acc[0] + product;
    /* vf2.x = r^7, ACC.x += c5 * r^5 */
    x1_vu0_vmul(X, 2, 1, 3);
    product = x1_vu0_vf[1][0] * sine_power5;
    x1_vu0_acc[0] = x1_vu0_acc[0] + product;
    /* vf1.x = r^9, ACC.x += c7 * r^7 */
    x1_vu0_vmul(X, 1, 2, 3);
    product = x1_vu0_vf[2][0] * sine_power7;
    x1_vu0_acc[0] = x1_vu0_acc[0] + product;
    /* vf1.x = ACC.x + c9 * r^9 */
    product = x1_vu0_vf[1][0] * sine_power9;
    x1_vu0_vf[1][0] = x1_vu0_acc[0] + product;
    /* An odd n: vf1.x = 0 - vf1.x */
    if (x1_vu0_vi[1] != 0)
        x1_vu0_vsub(X, 1, 0, 1);
}

/*
 * The body of the cosine (0x0f0). Entry 0x0e8 clears vi15 and runs it.
 *
 *   in   vf4.x  the angle in radians
 *   out  vf1.x  the cosine of the angle
 *   also changed: vf4.x, which receives the angle plus pi / 2, and what the sine changes
 *
 * The cosine is the sine of the angle plus a quarter turn.
 */
static void micro_cos_body(void) {
    x1_vu0_vf[4][0] = x1_vu0_vf[4][0] + sine_half_pi;
    micro_sin_body();
}

/* The shared end of the matrix routines (0x200): M = vf24..vf27. Two columns go through a
 * multiplication by lane w of register 0, which is 1, and two through a move. */
static void micro_copy_exit(void) {
    x1_vu0_vmul_bc(XYZW, 28, 24, 0, LW);
    x1_vu0_vmove(XYZW, 29, 25);
    x1_vu0_vmul_bc(XYZW, 30, 26, 0, LW);
    x1_vu0_vmove(XYZW, 31, 27);
}

/* d = M * s: column 0 times s.x plus column 1 times s.y plus column 2 times s.z plus
 * column 3 times s.w, accumulated in that order. */
static void micro_transform(int d, int s) {
    x1_vu0_vmula_bc(XYZW, 28, s, LX);
    x1_vu0_vmadda_bc(XYZW, 29, s, LY);
    x1_vu0_vmadda_bc(XYZW, 30, s, LZ);
    x1_vu0_vmadd_bc(XYZW, d, 31, s, LW);
}

/*
 * Matrix stack unit (0x108, body 0x110).
 *
 *   out  M = the identity
 *
 * Built from register 0 alone: products with its zero lane clear the columns, sums with its
 * lane w set the ones.
 */
static void micro_matrix_stack_unit(void) {
    x1_vu0_vmul_bc(Y | Z | W, 28, 0, 0, LX);
    x1_vu0_vmove(XYZW, 31, 0);
    x1_vu0_vmul_bc(X | Z | W, 29, 0, 0, LX);
    x1_vu0_vmr32(XYZW, 30, 0);
    x1_vu0_vadd_bc(X, 28, 0, 0, LW);
    x1_vu0_vadd_bc(Y, 29, 0, 0, LW);
}

/*
 * Matrix stack multiply (0x130, body 0x138).
 *
 *   in   vf4..vf7  the columns of a matrix A
 *   out  M = M * A
 *   also changed: vf24..vf27 (the same product), ACC
 */
static void micro_matrix_stack_mul(void) {
    micro_transform(24, 4);
    micro_transform(25, 5);
    micro_transform(26, 6);
    micro_transform(27, 7);
    micro_copy_exit();
}

/*
 * Matrix stack reverse (0x1b8, body 0x1c0).
 *
 *   out  M = the transpose of M, all four rows and columns
 *   also changed: vf24..vf27
 *
 * The translation column becomes the bottom row, so this inverts only a pure rotation.
 * Sixteen moves of one lane each. Those written as a sum add the zero lane of register 0 and
 * those written as a product multiply by its lane w.
 */
static void micro_matrix_stack_reverse(void) {
    x1_vu0_vadd_bc(Y, 24, 0, 29, LX);
    x1_vu0_vmove(W, 27, 31);
    x1_vu0_vadd_bc(Z, 24, 0, 30, LX);
    x1_vu0_vmr32(Z, 27, 30);
    x1_vu0_vadd_bc(Z, 25, 0, 30, LY);
    x1_vu0_vmove(X, 24, 28);
    x1_vu0_vmul_bc(W, 25, 0, 31, LY);
    x1_vu0_vmr32(W, 24, 31);
    x1_vu0_vadd_bc(X, 26, 0, 28, LZ);
    x1_vu0_vmove(Y, 25, 29);
    x1_vu0_vmul_bc(W, 26, 0, 31, LZ);
    x1_vu0_vmr32(X, 25, 28);
    x1_vu0_vadd_bc(X, 27, 0, 28, LW);
    x1_vu0_vmove(Z, 26, 30);
    x1_vu0_vadd_bc(Y, 27, 0, 29, LW);
    x1_vu0_vmr32(Y, 26, 29);
    micro_copy_exit();
}

/*
 * Matrix stack inverse (0x218, body 0x220).
 *
 *   out  M = the inverse of M, taken as a 3x3 part with a translation
 *   also changed: vf1..vf7, vf24..vf27, ACC, Q
 *
 * vf4..vf6 and vf24..vf26 receive two copies of the 3x3 part with the lanes permuted, so
 * that three cross products give the rows of the cofactor matrix in vf3, vf7 and vf27. The
 * determinant is the dot product of column 0 of M with the first lanes of those rows. Its
 * reciprocal scales the rows. The new translation is minus the scaled rows applied to the
 * old one. Lane w of the columns becomes (0, 0, 0, 1). A determinant of zero gives the
 * largest finite value as the reciprocal.
 */
static void micro_matrix_stack_inverse(void) {
    x1_vu0_vadd_bc(Z, 4, 0, 28, LY);
    x1_vu0_vmove(Y, 26, 28);
    x1_vu0_vadd_bc(X, 24, 0, 30, LZ);
    x1_vu0_vmr32(X, 4, 29);
    x1_vu0_vadd_bc(X, 5, 0, 29, LZ);
    x1_vu0_vmove(Y, 4, 30);
    x1_vu0_vadd_bc(Z, 26, 0, 29, LY);
    x1_vu0_vmr32(Y, 24, 28);
    x1_vu0_vadd_bc(Y, 6, 0, 30, LX);
    x1_vu0_vmove(Z, 24, 29);
    x1_vu0_vadd_bc(Z, 6, 0, 28, LX);
    x1_vu0_vmr32(Y, 5, 30);
    x1_vu0_vadd_bc(Y, 25, 0, 28, LX);
    x1_vu0_vmove(Z, 5, 28);
    x1_vu0_vadd_bc(Z, 25, 0, 29, LX);
    x1_vu0_vmr32(X, 26, 30);
    /* The three rows of the cofactor matrix. */
    x1_vu0_vmula(XYZ, 4, 24);
    x1_vu0_vmove(X, 6, 29);
    x1_vu0_vmsub(XYZ, 3, 5, 26);
    x1_vu0_vmove(X, 25, 30);
    x1_vu0_vmula(XYZ, 5, 25);
    x1_vu0_vmsub(XYZ, 7, 6, 24);
    x1_vu0_vmula(XYZ, 6, 26);
    x1_vu0_vmsub(XYZ, 27, 4, 25);
    /* vf1.x = the determinant */
    x1_vu0_vmula_bc(X, 3, 28, LX);
    x1_vu0_vmadda_bc(X, 7, 28, LY);
    x1_vu0_vmadd_bc(X, 1, 27, 28, LZ);
    /* Q = 1 / determinant, vf2 = the cofactor rows applied to the translation */
    x1_vu0_vmula_bc(XYZ, 3, 31, LX);
    x1_vu0_vdiv(0, LW, 1, LX);
    x1_vu0_vmadda_bc(XYZ, 7, 31, LY);
    x1_vu0_vmr32(W, 28, 0);
    x1_vu0_vmadd_bc(XYZ, 2, 27, 31, LZ);
    x1_vu0_vmr32(W, 29, 0);
    x1_vu0_vmulq(XYZ, 28, 3);
    x1_vu0_vmulq(XYZ, 29, 7);
    x1_vu0_vmr32(W, 30, 0);
    x1_vu0_vmulq(XYZ, 30, 27);
    x1_vu0_vmove(W, 31, 0);
    x1_vu0_vmulq(XYZ, 1, 2);
    x1_vu0_vsub(XYZ, 31, 0, 1);
}

/*
 * Matrix stack scale (0x2e8, body 0x2f0).
 *
 *   in   vf4  the four scale factors
 *   out  M = M * the diagonal matrix of vf4: column i times lane i of vf4
 *   also changed: vf24..vf27
 */
static void micro_matrix_stack_scale(void) {
    x1_vu0_vmul_bc(XYZW, 24, 28, 4, LX);
    x1_vu0_vmul_bc(XYZW, 25, 29, 4, LY);
    x1_vu0_vmul_bc(XYZW, 26, 30, 4, LZ);
    x1_vu0_vmul_bc(XYZW, 27, 31, 4, LW);
    micro_copy_exit();
}

/*
 * Matrix stack translate (0x310, body 0x318).
 *
 *   in   vf4  the translation (x, y, z, 1)
 *   out  M = M * the translation matrix: only column 3 changes, to M * vf4
 *   also changed: ACC
 */
static void micro_matrix_stack_trans(void) {
    micro_transform(31, 4);
}

/*
 * Matrix stack rotate about an axis (0x338, body 0x340).
 *
 *   in   vf5    the axis, a unit vector
 *        vf4.x  the angle in radians
 *   out  M = M * R, with R the rotation by the angle about the axis
 *   also changed: vf1..vf7, vf24..vf27, ACC, vi1, vi2, vi15
 *
 * With s and c the sine and the cosine: vf24 = axis * s, vf7 = axis * (1 - c), and the
 * columns of R are (1 - c) * axis.i * axis plus c on the diagonal and plus or minus the
 * lanes of axis * s elsewhere. The columns are built in vf4..vf7 and the product is the
 * multiply routine.
 */
static void micro_matrix_stack_rot_v(void) {
    x1_vu0_vi[15] = 0x350 / 8;
    micro_sin_body();
    x1_vu0_vmul_bc(XYZW, 24, 5, 1, LX);
    x1_vu0_vi[15] = 0x360 / 8;
    micro_cos_body();
    x1_vu0_vsub_bc(W, 25, 0, 1, LX);
    x1_vu0_vmr32(W, 7, 0);
    x1_vu0_vmul_bc(XYZ, 7, 5, 25, LW);
    x1_vu0_vmul_bc(XYZW, 2, 7, 5, LX);
    x1_vu0_vmul_bc(XYZW, 3, 7, 5, LY);
    x1_vu0_vmul_bc(XYZW, 26, 7, 5, LZ);
    x1_vu0_vmr32(W, 4, 0);
    /* Column 0. */
    x1_vu0_vadd_bc(X, 4, 2, 1, LX);
    x1_vu0_vadd_bc(Y, 4, 2, 24, LZ);
    x1_vu0_vsub_bc(Z, 4, 2, 24, LY);
    x1_vu0_vmr32(W, 5, 0);
    /* Column 1. */
    x1_vu0_vsub_bc(X, 5, 3, 24, LZ);
    x1_vu0_vadd_bc(Y, 5, 3, 1, LX);
    x1_vu0_vadd_bc(Z, 5, 3, 24, LX);
    x1_vu0_vmr32(W, 6, 0);
    /* Column 2, and column 3 = (0, 0, 0, 1). */
    x1_vu0_vadd_bc(X, 6, 26, 24, LY);
    x1_vu0_vsub_bc(Y, 6, 26, 24, LX);
    x1_vu0_vadd_bc(Z, 6, 26, 1, LX);
    x1_vu0_vmove(XYZW, 7, 0);
    micro_matrix_stack_mul();
}

/* The start of the three rotations about a coordinate axis: vf5.x = the sine and vf1.x = the
 * cosine of vf4.x. The argument is the address of the routine body. */
static void micro_sin_cos(int body_address) {
    x1_vu0_vi[15] = (uint32_t)(body_address + 0x10) / 8;
    micro_sin_body();
    x1_vu0_vadd_bc(X, 5, 0, 1, LX);
    x1_vu0_vi[15] = (uint32_t)(body_address + 0x20) / 8;
    micro_cos_body();
}

/*
 * Matrix stack rotate about X (0x3d0, body 0x3d8).
 *
 *   in   vf4.x  the angle in radians
 *   out  M = M * Rx: column 1 = c * column 1 + s * column 2,
 *                    column 2 = c * column 2 - s * column 1
 *   also changed: vf1..vf5 (lane x), vf24..vf27, ACC, vi1, vi2, vi15
 */
static void micro_matrix_stack_rot_x(void) {
    micro_sin_cos(0x3d8);
    x1_vu0_vmula_bc(XYZW, 29, 1, LX);
    x1_vu0_vmove(XYZW, 24, 28);
    x1_vu0_vmadd_bc(XYZW, 25, 30, 5, LX);
    x1_vu0_vmove(XYZW, 27, 31);
    x1_vu0_vmula_bc(XYZW, 30, 1, LX);
    x1_vu0_vmsub_bc(XYZW, 26, 29, 5, LX);
    micro_copy_exit();
}

/*
 * Matrix stack rotate about Y (0x418, body 0x420).
 *
 *   in   vf4.x  the angle in radians
 *   out  M = M * Ry: column 0 = c * column 0 - s * column 2,
 *                    column 2 = c * column 2 + s * column 0
 *   also changed: as the rotation about X
 */
static void micro_matrix_stack_rot_y(void) {
    micro_sin_cos(0x420);
    x1_vu0_vmula_bc(XYZW, 28, 1, LX);
    x1_vu0_vmove(XYZW, 25, 29);
    x1_vu0_vmsub_bc(XYZW, 24, 30, 5, LX);
    x1_vu0_vmove(XYZW, 27, 31);
    x1_vu0_vmula_bc(XYZW, 30, 1, LX);
    x1_vu0_vmadd_bc(XYZW, 26, 28, 5, LX);
    micro_copy_exit();
}

/*
 * Matrix stack rotate about Z (0x460, body 0x468).
 *
 *   in   vf4.x  the angle in radians
 *   out  M = M * Rz: column 0 = c * column 0 + s * column 1,
 *                    column 1 = c * column 1 - s * column 0
 *   also changed: as the rotation about X
 */
static void micro_matrix_stack_rot_z(void) {
    micro_sin_cos(0x468);
    x1_vu0_vmula_bc(XYZW, 28, 1, LX);
    x1_vu0_vmove(XYZW, 26, 30);
    x1_vu0_vmadd_bc(XYZW, 24, 29, 5, LX);
    x1_vu0_vmove(XYZW, 27, 31);
    x1_vu0_vmula_bc(XYZW, 29, 1, LX);
    x1_vu0_vmsub_bc(XYZW, 25, 28, 5, LX);
    micro_copy_exit();
}

/*
 * Matrix stack frustum (0x4a8, body 0x4b0).
 *
 *   in   data memory quadword 0x80  (left, bottom, near, 0)
 *        data memory quadword 0x81  (right, top, far, 0)
 *   out  M = M * P, with P the perspective projection of that frustum
 *   also changed: vf1..vf13, vf24..vf27, ACC, Q, vi1
 *
 * The columns of P, built in vf4..vf7:
 *
 *   column 0  (2n / (r - l), 0, 0, 0)
 *   column 1  (0, 2n / (t - b), 0, 0)
 *   column 2  ((r + l) / (r - l), (t + b) / (t - b), -(f + n) / (f - n), -1)
 *   column 3  (0, 0, -2fn / (f - n), 0)
 *
 * Each quotient is a product with a reciprocal, and the three reciprocals are three
 * divisions of 1.
 */
static void micro_matrix_stack_frustum(void) {
    x1_vu0_vmul_bc(XYZW, 4, 0, 0, LX);
    x1_vu0_vi[1] = X1_VU0_DATA_FRUSTUM_LOW;
    x1_vu0_vmul_bc(XYZW, 5, 0, 0, LX);
    data_load(8, x1_vu0_vi[1]);
    x1_vu0_vmul_bc(XYZW, 7, 0, 0, LX);
    data_load(9, x1_vu0_vi[1] + 1);
    /* vf11 = (r - l, t - b, f - n), vf10 = (r + l, t + b, f + n), vf12 = (2n, 2n, 2n) */
    x1_vu0_vsub(XYZ, 11, 9, 8);
    x1_vu0_vmove(W, 6, 0);
    x1_vu0_vadd(XYZ, 10, 8, 9);
    x1_vu0_vdiv(0, LW, 11, LX);
    x1_vu0_vadd_bc(XYZ, 1, 0, 8, LZ);
    x1_vu0_vadd(XYZ, 12, 1, 1);
    /* vf13 = the three reciprocals, each used as soon as it is there */
    x1_vu0_vaddq(X, 13, 0);
    x1_vu0_vmul(X, 4, 12, 13);
    x1_vu0_vdiv(0, LW, 11, LY);
    x1_vu0_vaddq(Y, 13, 0);
    x1_vu0_vmul(Y, 5, 12, 13);
    x1_vu0_vdiv(0, LW, 11, LZ);
    x1_vu0_vaddq(Z, 13, 0);
    x1_vu0_vmul(XYZ, 6, 10, 13);
    /* vf6.z = 0 - (f + n) / (f - n), vf6.w = 0 - 1 */
    x1_vu0_vsub(Z | W, 6, 4, 6);
    x1_vu0_vmul(Z, 2, 12, 9);
    x1_vu0_vmul(Z, 3, 2, 13);
    x1_vu0_vsub(Z, 7, 4, 3);
    micro_matrix_stack_mul();
}

/* The push of both push routines: M to the four quadwords at the stack pointer, then the
 * pointer moves up by one matrix and wraps at 32 matrices. vi1 is left holding the mask. */
static void micro_push(void) {
    data_store(28, x1_vu0_vi[13]);
    data_store(29, x1_vu0_vi[13] + 1);
    data_store(30, x1_vu0_vi[13] + 2);
    data_store(31, x1_vu0_vi[13] + 3);
    x1_vu0_vi[13] = (x1_vu0_vi[13] + 4) & 0xFFFFu;
    x1_vu0_vi[1] = 0x7c;
    x1_vu0_vi[13] &= x1_vu0_vi[1];
}

/*
 * Matrix stack push and unit (0x538, body 0x540).
 *
 *   out  the stack holds M on top, and M = the identity
 *   also changed: vi1, vi13
 */
static void micro_matrix_stack_push_unit(void) {
    micro_push();
    micro_matrix_stack_unit();
}

/*
 * Matrix stack push (0x580, body 0x588).
 *
 *   out  the stack holds M on top. M stays as it is
 *   also changed: vi1, vi13
 */
static void micro_matrix_stack_push(void) {
    micro_push();
}

/*
 * Matrix stack pop (0x5c8, body 0x5d0).
 *
 *   in   vi1  the number of matrices to drop
 *   out  M = the matrix that is on top after the drop
 *   also changed: vi1, vi2, vi13
 *
 * The stack pointer moves down by four quadwords for each matrix and wraps at 32 matrices.
 */
static void micro_matrix_stack_pop(void) {
    x1_vu0_vi[2] = (x1_vu0_vi[1] + x1_vu0_vi[1]) & 0xFFFFu;
    x1_vu0_vi[1] = (x1_vu0_vi[2] + x1_vu0_vi[2]) & 0xFFFFu;
    x1_vu0_vi[13] = (x1_vu0_vi[13] - x1_vu0_vi[1]) & 0xFFFFu;
    x1_vu0_vi[1] = 0x7c;
    x1_vu0_vi[13] &= x1_vu0_vi[1];
    data_load(28, x1_vu0_vi[13]);
    data_load(29, x1_vu0_vi[13] + 1);
    data_load(30, x1_vu0_vi[13] + 2);
    data_load(31, x1_vu0_vi[13] + 3);
}

/*
 * Matrix stack multiply a vector (0x620, body 0x628).
 *
 *   in   vf4  a vector
 *   out  vf5 = M * vf4, all four lanes
 *   also changed: ACC
 */
static void micro_matrix_stack_mul_vector(void) {
    micro_transform(5, 4);
}

/*
 * Matrix stack rotate, translate and project (0x648, body 0x650).
 *
 *   in   vf4  a point
 *        vf5  the screen scale
 *        vf6  the screen offset
 *   out  vf7  the screen point: x and y as integers with 4 fraction bits, z as an integer
 *             without fraction bits, w = 1 / (the w of M * point) as a float
 *   also changed: vf1..vf3, ACC, Q
 *
 * p = M * point, then p / p.w, times the scale, plus the offset on x, y and z. A w of zero
 * gives the largest finite value as the reciprocal.
 */
static void micro_matrix_stack_rtps(void) {
    micro_transform(1, 4);
    x1_vu0_vdiv(0, LW, 1, LW);
    x1_vu0_vmulq(XYZW, 2, 1);
    x1_vu0_vmul(XYZ, 3, 2, 5);
    x1_vu0_vadd(XYZ, 1, 3, 6);
    x1_vu0_vftoi(X | Y, 7, 1, 4);
    x1_vu0_vftoi(Z, 7, 1, 0);
    x1_vu0_vmulq(W, 7, 0);
}

/*
 * Light matrix (0x6a8). The entry has no separate body and leaves vi14 alone.
 *
 *   in   vf4            the ambient colour
 *        vf5, vf7, vf9  the colours of the three parallel lights
 *        vf6, vf8, vf10 the directions of the three parallel lights
 *   out  vf20..vf23     the direction matrix: lane i of register j is lane j of direction i
 *                       for i and j from 0 to 2, so each register holds one coordinate of the
 *                       three directions. Lane w of each is 0 and vf23 = (0, 0, 0, 1)
 *        vf24..vf27     the colour matrix: the three colours and then the ambient colour as
 *                       columns, with lane w = (0, 0, 0, 1)
 *
 * M is not read and not changed.
 */
static void micro_light_calc_matrix(void) {
    x1_vu0_vadd(XYZ, 24, 5, 0);
    x1_vu0_vmr32(W, 25, 0);
    x1_vu0_vadd(XYZ, 25, 7, 0);
    x1_vu0_vmr32(W, 26, 0);
    x1_vu0_vadd(XYZ, 26, 9, 0);
    x1_vu0_vmove(W, 27, 0);
    x1_vu0_vadd(XYZ, 27, 4, 0);
    x1_vu0_vmr32(W, 24, 0);
    x1_vu0_vadd_bc(Y, 20, 0, 8, LX);
    x1_vu0_vmove(Z, 22, 10);
    x1_vu0_vadd_bc(Z, 20, 0, 10, LX);
    x1_vu0_vmr32(Y, 22, 8);
    x1_vu0_vadd_bc(Z, 21, 0, 10, LY);
    x1_vu0_vmove(X, 20, 6);
    x1_vu0_vsub(W, 21, 0, 0);
    x1_vu0_vmr32(W, 20, 0);
    x1_vu0_vadd_bc(X, 22, 0, 6, LZ);
    x1_vu0_vmove(Y, 21, 8);
    x1_vu0_vmul_bc(XYZW, 23, 0, 0, LW);
    x1_vu0_vsub(W, 22, 0, 0);
    x1_vu0_vmr32(X, 21, 6);
}

void x1_vu0_micro_call(int address) {
    switch (address) {
    case X1_VU0_MICRO_SIN:
        x1_vu0_vi[15] = 0;
        micro_sin_body();
        return;
    case X1_VU0_MICRO_COS:
        x1_vu0_vi[15] = 0;
        micro_cos_body();
        return;
    case X1_VU0_MICRO_LIGHT_CALC_MATRIX: micro_light_calc_matrix(); return;
    default: break;
    }

    void (*routine)(void) = 0;
    switch (address) {
    case X1_VU0_MICRO_MATRIX_STACK_UNIT: routine = micro_matrix_stack_unit; break;
    case X1_VU0_MICRO_MATRIX_STACK_MUL: routine = micro_matrix_stack_mul; break;
    case X1_VU0_MICRO_MATRIX_STACK_REVERSE: routine = micro_matrix_stack_reverse; break;
    case X1_VU0_MICRO_MATRIX_STACK_INVERSE: routine = micro_matrix_stack_inverse; break;
    case X1_VU0_MICRO_MATRIX_STACK_SCALE: routine = micro_matrix_stack_scale; break;
    case X1_VU0_MICRO_MATRIX_STACK_TRANS: routine = micro_matrix_stack_trans; break;
    case X1_VU0_MICRO_MATRIX_STACK_ROT_V: routine = micro_matrix_stack_rot_v; break;
    case X1_VU0_MICRO_MATRIX_STACK_ROT_X: routine = micro_matrix_stack_rot_x; break;
    case X1_VU0_MICRO_MATRIX_STACK_ROT_Y: routine = micro_matrix_stack_rot_y; break;
    case X1_VU0_MICRO_MATRIX_STACK_ROT_Z: routine = micro_matrix_stack_rot_z; break;
    case X1_VU0_MICRO_MATRIX_STACK_FRUSTUM: routine = micro_matrix_stack_frustum; break;
    case X1_VU0_MICRO_MATRIX_STACK_PUSH_UNIT: routine = micro_matrix_stack_push_unit; break;
    case X1_VU0_MICRO_MATRIX_STACK_PUSH: routine = micro_matrix_stack_push; break;
    case X1_VU0_MICRO_MATRIX_STACK_POP: routine = micro_matrix_stack_pop; break;
    case X1_VU0_MICRO_MATRIX_STACK_MUL_VECTOR: routine = micro_matrix_stack_mul_vector; break;
    case X1_VU0_MICRO_MATRIX_STACK_RTPS: routine = micro_matrix_stack_rtps; break;
    default: break;
    }
    if (routine == 0) {
        /* The game code starts the program at the entries above only. Any other address is
         * inside a routine or outside the program. */
        zdbg_assert_fail(ZDBG_KIND_INVARIANT, __FILE__, __LINE__, "VU0 microprogram routine not ported");
        return;
    }
    /* Every one of these entries starts with a pair that clears its return link. */
    x1_vu0_vi[14] = 0;
    routine();
}
