/*
 * OV12 original TU 31: 0x00a1f7e0..0x00a1fa30 (6 functions)
 */
#include "common.h"
#include "ov12/assert_prog.h"
#include "ov12/rg_dull_flag.h"

void x1_InitRgDullFlag(RgDullFlag *pDull) {
    if (pDull == 0) {
        x1_assert_prog("pDull != NIL", "../rg_dull_flag.euc.c", 14);
    }
    pDull->time = 0.0f;
    pDull->dullTime = 0.0f;
}

void x1_RgDullFlagSetDullTime(RgDullFlag *pDull, float fTime) {
    if (pDull == 0) {
        x1_assert_prog("pDull != NIL", "../rg_dull_flag.euc.c", 25);
    }
    if (!(fTime >= 0.0f)) {
        x1_assert_prog("fTime >= RG_FCONST(0.0)", "../rg_dull_flag.euc.c", 26);
    }
    pDull->dullTime = fTime;
}

void x1_RgDullFlagSetFlag(RgDullFlag *pDull) {
    if (pDull == 0) {
        x1_assert_prog("pDull != NIL", "../rg_dull_flag.euc.c", 33);
    }
    pDull->time = pDull->dullTime;
}

void x1_RgDullFlagResetFlag(RgDullFlag *pDull) {
    if (pDull == 0) {
        x1_assert_prog("pDull != NIL", "../rg_dull_flag.euc.c", 40);
    }
    pDull->time = 0.0f;
}

/* Returns 1 while the flag time is positive, else 0. */
int x1_RgDullFlagGet(RgDullFlag *pDull) {
    if (pDull == 0) {
        x1_assert_prog("pDull != NIL", "../rg_dull_flag.euc.c", 50);
    }
    if (pDull->time <= 0.0f) {
        return 0;
    }
    return 1;
}

/* Counts the flag time down by fTime, clamped at zero. */
void x1_RgDullFlagPassTime(RgDullFlag *pDull, float fTime) {
    if (pDull == 0) {
        x1_assert_prog("pDull != NIL", "../rg_dull_flag.euc.c", 60);
    }
    if (!(fTime > 0.0f)) {
        x1_assert_prog("fTime > RG_FCONST(0.0)", "../rg_dull_flag.euc.c", 61);
    }
    pDull->time -= fTime;
    if (pDull->time <= 0.0f) {
        pDull->time = 0.0f;
    }
}
