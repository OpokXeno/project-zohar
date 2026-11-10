/* The register file of the vector unit and the sine and cosine of its resident microprogram,
 * for the code that is not yet converted to x1_vec.h (task X1-M2-57).
 *
 * The console kept one small program in the instruction memory of the unit for the whole run
 * of the game. The game code started a routine of it by address and read the results from the
 * registers. The sine and the cosine are functions here that perform the same single-precision
 * operations in the same order on the same registers, so the registers hold afterwards what
 * they held on the console. The other routines are the plain functions of x1_vec.c.
 *
 * Conventions of the program:
 *
 *   vf4         the argument.
 *   vf1..vf3    working registers. Lane x of vf1 receives the sine or the cosine.
 *   vi15        the return link, which an entry from the game code clears.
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

enum { X = X1_VU0_X };
enum { LX = X1_LANE_X, LW = X1_LANE_W };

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
    default: break;
    }
    /* The game code starts the program at the entries above only. Any other address is
     * inside a routine or outside the program. */
    zdbg_assert_fail(ZDBG_KIND_INVARIANT, __FILE__, __LINE__, "VU0 microprogram routine not ported");
}
