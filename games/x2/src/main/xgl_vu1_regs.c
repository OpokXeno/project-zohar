#include "common.h"
#include "main/xgl_vu1_regs.h"


/*
 * Angle of the vector (x, y) in radians: atan of y / x, then moved into the
 * half-plane of the vector. A zero x is replaced by a tiny value.
 */
float x2_xglAtan2Angle(float x, float y) {
    float angle;
    float divisor;

    divisor = x;
    if (divisor == 0.0f) {
        divisor = 0.00001f;
    }
    angle = atanf(y / divisor);
    if (divisor > 0.0f) {
        if (angle < 0.0f) {
            angle += 6.2831855f;
        }
    } else {
        angle += 3.1415927f;
    }
    return angle;
}

/* The original read the registers of its second vector unit here, sixteen values each time,
 * and threw them away: a wait for that unit. Nothing is left to wait for. */
void x2_xglVu1ReadControlRegisters(void) {
}

void x2_xglVu1ReadIntegerRegisters(void) {
}
