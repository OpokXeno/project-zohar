#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "common.h"
#include "shared.h"
#include "main/xgl_render.h"
#include "main/gr_screen.h"
#include "main/pxy_debug_draw.h"
#include "main/pxy_packet_state.h"
#include "x2_draw.h"
#include "main/nml_model_set.h"

extern u8 *x2_pxyGlyphDigits[];
extern u8 *x2_pxyGlyphUpper[];
extern u8 *x2_pxyGlyphLower[];
extern u8 x2_pxyGlyphUnderscore[];
extern u8 x2_pxyGlyphPeriod[];
extern u8 x2_pxyGlyphSlash[];
extern u8 x2_pxyGlyphParenOpen[];
extern u8 x2_pxyGlyphParenClose[];
/* The depth buffer page, a member of the render state sRender (+0x08) that the original also named as a global. */
#define sRenderDepthBase (x2_sRender.vram.depth_base)

/* The longest stroke list of a glyph, in points. */
#define PXY_DEBUG_GLYPH_POINTS 32
#define PXY_DEBUG_STROKE_END 0xFF
#define PXY_DEBUG_STROKE_BREAK 0xFE

/*
 * One character of the debug text: line strips through the stroke points of the glyph, each point (glyph[0] * scale +
 * x, glyph[1] * scale + y) in whole pixels, at depth z, in color (red in the low byte), without blending, with the depth
 * test greater or equal and depth written. A 0xFE pair starts a new strip, a 0xFF byte ends the glyph. glyph points at
 * the first stroke byte pair. depthBase is the depth buffer the original named. With deferred the strips are queued for
 * the group the model library plays with the hooks at the end of the frame (key 10), else drawn at once.
 */
static void pxy_debug_emit_glyph(const u8 *glyph, int x, int y, float scale, u32 color, u32 z, u32 depthBase,
                                 int deferred) {
    X2DrawVertex strip[PXY_DEBUG_GLYPH_POINTS];
    ZrState state;
    int count = 0;

    (void)depthBase;
    x2_draw_state(&state);
    x2_draw_test(&state, 0, 0, 0, 0, 0, 0, 1, 2);
    x2_draw_depth_write(&state, 1);
    memset(strip, 0, sizeof(strip));
    for (;; glyph += 2) {
        if (glyph[0] == PXY_DEBUG_STROKE_END || glyph[0] == PXY_DEBUG_STROKE_BREAK) {
            if (deferred) {
                x2_nmlModelDirectPrimitives(10, &state, X2_DRAW_LINE_STRIP, strip, count, 0, 0);
            } else {
                x2_draw_primitives(&state, X2_DRAW_LINE_STRIP, strip, count, 0, 0);
            }
            count = 0;
            if (glyph[0] == PXY_DEBUG_STROKE_END) {
                break;
            }
            continue;
        }
        if (count < PXY_DEBUG_GLYPH_POINTS) {
            strip[count].x = ((int)(glyph[0] * scale) + x) << 4;
            strip[count].y = ((int)(glyph[1] * scale) + y) << 4;
            strip[count].z = z & 0xFFFFFF;
            strip[count].rgba = color;
            count++;
        }
    }
}

u8 x2_pxyDebugDrawChar(u8 ch, int x, int y, float scale, u32 color, u32 z, int flush) {
    u8 advance = 0;
    u8 *glyph = 0;
    int code = ch;

    if (code >= 48 && code < 58) {
        glyph = x2_pxyGlyphDigits[code - 48];
    } else if (code >= 65 && code < 91) {
        glyph = x2_pxyGlyphUpper[code - 65];
    } else if (code >= 97 && code < 123) {
        glyph = x2_pxyGlyphLower[code - 97];
    } else if (code == 46) {
        glyph = x2_pxyGlyphPeriod;
    } else if (code == 47) {
        glyph = x2_pxyGlyphSlash;
    } else if (code == 95) {
        glyph = x2_pxyGlyphUnderscore;
    } else if (code == 40) {
        glyph = x2_pxyGlyphParenOpen;
    } else if (code == 41) {
        glyph = x2_pxyGlyphParenClose;
    } else if (code == 32) {
        return 7;
    }
    if (glyph == 0) {
        return advance;
    }
    advance = *glyph++;
    pxy_debug_emit_glyph(glyph, x, y, scale, color, z, sRenderDepthBase, flush == 0);
    return advance;
}

int x2_pxyDebugDrawString(const char *str, int x, int y, float scale, u32 color, u32 depth, int flush) {
    int i;
    int advanceTotal = 0;

    for (i = 0; i < strlen(str); i++) {
        advanceTotal +=
            x2_pxyDebugDrawChar(str[i], (int)((float)x + (float)advanceTotal * scale), y, scale, color, depth, flush);
    }
    return advanceTotal;
}

int x2_pxyDebugDrawStringShadow(const char *str, int x, int y, float scale, u32 color, u32 depth, int flush) {
    int i;
    int advanceTotal = 0;

    for (i = 0; i < strlen(str); i++) {
        advanceTotal += x2_pxyDebugDrawChar(str[i], (int)((float)(x + 1) + (float)advanceTotal * scale), y + 1, scale, 0,
                                         depth, flush);
    }
    advanceTotal = 0;
    for (i = 0; i < strlen(str); i++) {
        advanceTotal +=
            x2_pxyDebugDrawChar(str[i], (int)((float)x + (float)advanceTotal * scale), y, scale, color, depth, flush);
    }
    return advanceTotal;
}

/* pxyTextColor and pxyTextScale are read by pxyDebugPrintf, which passes them on to pxyDebugDrawString. */
int x2_pxyTextColor = -1;
float x2_pxyTextScale = 1.0f;
int x2_pxyTextDepth = 0xFFFFFF;

void x2_pxyDebugSetTextStyle(int color, float scale, int depth) {
    x2_pxyTextColor = color;
    x2_pxyTextScale = scale;
    x2_pxyTextDepth = depth;
}



void x2_pxyDebugPrintf(int x, int y, const char *format, ...) {
    char buffer[512];
    va_list args;

    va_start(args, format);
    vsprintf(buffer, format, args);
    va_end(args);
    x2_pxyDebugDrawString(buffer, x, y, x2_pxyTextScale, x2_pxyTextColor, x2_pxyTextDepth, 1);
}

/* Glyph stroke data of the lower-case and digit-tail blocks, with the lower-case pointer table. */
u8 x2_pxyGlyphUnderscore[] = {7, 0, 7, 6, 7, 0, 7, 255};
u8 x2_pxyGlyphPeriod[16] = {7, 2, 6, 3, 6, 3, 7, 2, 7, 2, 6, 255, 0, 0, 0, 0};
u8 x2_pxyGlyphSlash[] = {7, 5, 1, 1, 7, 5, 1, 255};
u8 x2_pxyGlyphParenOpen[16] = {7, 4, 1, 3, 2, 3, 6, 4, 7, 3, 6, 255, 0, 0, 0, 0};
u8 x2_pxyGlyphParenClose[16] = {7, 2, 1, 3, 2, 3, 6, 2, 7, 3, 6, 255, 0, 0, 0, 0};
u8 x2_pxyGlyphUpperA[24] = {7, 1, 7, 1, 3, 3, 1, 5, 3, 5, 7, 5, 5, 1, 5, 5, 5, 255, 0, 0, 0, 0, 0, 0};
u8 x2_pxyGlyphUpperB[32] = {7, 1, 7, 1, 1, 4, 1, 5, 2, 5,   3, 4, 4, 1, 4, 4,
                         4, 5, 5, 5, 6, 4, 7, 1, 7, 255, 0, 0, 0, 0, 0, 0};
u8 x2_pxyGlyphUpperC[24] = {7, 5, 2, 4, 1, 2, 1, 1, 2, 1, 6, 2, 7, 4, 7, 5, 6, 4, 7, 255, 0, 0, 0, 0};
u8 x2_pxyGlyphUpperD[24] = {7, 1, 7, 1, 1, 4, 1, 5, 2, 5, 6, 4, 7, 1, 7, 4, 7, 255, 0, 0, 0, 0, 0, 0};
u8 x2_pxyGlyphUpperE[24] = {7, 5, 1, 1, 1, 1, 7, 5, 7, 1, 7, 254, 254, 1, 4, 4, 4, 1, 4, 255, 0, 0, 0, 0};
u8 x2_pxyGlyphUpperF[16] = {7, 5, 1, 1, 1, 1, 7, 1, 4, 4, 4, 1, 4, 255, 0, 0};
u8 x2_pxyGlyphUpperG[24] = {7, 5, 2, 4, 1, 2, 1, 1, 2, 1, 6, 2, 7, 4, 7, 5, 6, 5, 4, 4, 4, 5, 4, 255};
u8 x2_pxyGlyphUpperH[16] = {7, 1, 1, 1, 7, 1, 4, 5, 4, 5, 1, 5, 7, 5, 1, 255};
u8 x2_pxyGlyphUpperI[16] = {7, 2, 1, 4, 1, 3, 1, 3, 7, 4, 7, 2, 7, 4, 7, 255};
u8 x2_pxyGlyphUpperJ[16] = {7, 3, 1, 5, 1, 4, 1, 4, 6, 3, 7, 2, 7, 1, 6, 255};
u8 x2_pxyGlyphUpperK[24] = {7, 1, 1, 1, 7, 1, 4, 2, 4, 5, 1, 2, 4, 5, 7, 2, 4, 255, 0, 0, 0, 0, 0, 0};
u8 x2_pxyGlyphUpperL[16] = {7, 1, 1, 1, 7, 5, 7, 1, 7, 255, 0, 0, 0, 0, 0, 0};
u8 x2_pxyGlyphUpperM[16] = {7, 1, 7, 1, 1, 3, 7, 5, 1, 5, 7, 5, 1, 255, 0, 0};
u8 x2_pxyGlyphUpperN[16] = {7, 1, 7, 1, 1, 5, 7, 5, 1, 5, 7, 255, 0, 0, 0, 0};
u8 x2_pxyGlyphUpperO[24] = {7, 1, 2, 1, 6, 2, 7, 4, 7, 5, 6, 5, 2, 4, 1, 2, 1, 1, 2, 255, 0, 0, 0, 0};
u8 x2_pxyGlyphUpperP[24] = {7, 1, 7, 1, 1, 4, 1, 5, 2, 5, 3, 4, 4, 1, 4, 4, 4, 255, 0, 0, 0, 0, 0, 0};
u8 x2_pxyGlyphUpperQ[32] = {7, 1, 2, 1,   6,   2, 7, 4, 7, 5, 6, 5,   2, 4, 1, 2,
                         1, 1, 2, 254, 254, 3, 5, 5, 7, 3, 5, 255, 0, 0, 0, 0};
u8 x2_pxyGlyphUpperR[32] = {7, 1,   7,   1, 1, 4, 1, 5, 2, 5,   3, 4, 4, 1, 4, 4,
                         4, 254, 254, 2, 4, 5, 7, 2, 4, 255, 0, 0, 0, 0, 0, 0};
u8 x2_pxyGlyphUpperS[32] = {7, 5, 2, 4, 1, 2, 1, 1, 2, 1, 3, 2,   4, 4, 4, 5,
                         5, 5, 6, 4, 7, 2, 7, 1, 6, 2, 7, 255, 0, 0, 0, 0};
u8 x2_pxyGlyphUpperT[16] = {7, 1, 1, 5, 1, 3, 1, 3, 7, 3, 1, 255, 0, 0, 0, 0};
u8 x2_pxyGlyphUpperU[16] = {7, 1, 1, 1, 6, 2, 7, 4, 7, 5, 6, 5, 1, 5, 6, 255};
u8 x2_pxyGlyphUpperV[16] = {7, 1, 1, 3, 7, 5, 1, 3, 7, 255, 0, 0, 0, 0, 0, 0};
u8 x2_pxyGlyphUpperW[16] = {7, 1, 1, 2, 7, 3, 1, 4, 7, 5, 1, 4, 7, 255, 0, 0};
u8 x2_pxyGlyphUpperX[16] = {7, 1, 1, 5, 7, 1, 1, 254, 254, 1, 7, 5, 1, 1, 7, 255};
u8 x2_pxyGlyphUpperY[16] = {7, 1, 1, 3, 4, 3, 7, 3, 4, 5, 1, 3, 4, 255, 0, 0};
u8 x2_pxyGlyphUpperZ[16] = {7, 1, 1, 5, 1, 1, 7, 5, 7, 1, 7, 255, 0, 0, 0, 0};
u8 *x2_pxyGlyphDigits[10] = {x2_pxyDigitStrokeTable + 4,   x2_pxyDigitStrokeTable + 36,  x2_pxyDigitStrokeTable + 52,
                          x2_pxyDigitStrokeTable + 76,  x2_pxyDigitStrokeTable + 108, x2_pxyDigitStrokeTable + 124,
                          x2_pxyDigitStrokeTable + 148, x2_pxyDigitStrokeTable + 172, x2_pxyDigitStrokeTable + 188,
                          x2_pxyDigitStrokeTable + 228};
u8 *x2_pxyGlyphUpper[26] = {x2_pxyGlyphUpperA, x2_pxyGlyphUpperB, x2_pxyGlyphUpperC, x2_pxyGlyphUpperD, x2_pxyGlyphUpperE, x2_pxyGlyphUpperF,
                         x2_pxyGlyphUpperG, x2_pxyGlyphUpperH, x2_pxyGlyphUpperI, x2_pxyGlyphUpperJ, x2_pxyGlyphUpperK, x2_pxyGlyphUpperL,
                         x2_pxyGlyphUpperM, x2_pxyGlyphUpperN, x2_pxyGlyphUpperO, x2_pxyGlyphUpperP, x2_pxyGlyphUpperQ, x2_pxyGlyphUpperR,
                         x2_pxyGlyphUpperS, x2_pxyGlyphUpperT, x2_pxyGlyphUpperU, x2_pxyGlyphUpperV, x2_pxyGlyphUpperW, x2_pxyGlyphUpperX,
                         x2_pxyGlyphUpperY, x2_pxyGlyphUpperZ};
u8 x2_pxyGlyphLowerA[24] = {7, 2, 2, 4, 2, 5, 3, 5, 7, 2, 7, 1, 6, 1, 5, 2, 4, 5, 4, 255, 0, 0, 0, 0};
u8 x2_pxyGlyphLowerB[16] = {7, 1, 1, 1, 7, 4, 7, 5, 6, 5, 5, 4, 4, 1, 4, 255};
u8 x2_pxyGlyphLowerC[24] = {7, 5, 4, 4, 3, 2, 3, 1, 4, 1, 6, 2, 7, 4, 7, 5, 6, 4, 7, 255, 0, 0, 0, 0};
u8 x2_pxyGlyphLowerD[16] = {7, 5, 1, 5, 7, 2, 7, 1, 6, 1, 5, 2, 4, 5, 4, 255};
u8 x2_pxyGlyphLowerE[24] = {7, 1, 5, 5, 5, 5, 4, 4, 3, 2, 3, 1, 4, 1, 6, 2, 7, 5, 7, 2, 7, 255, 0, 0};
u8 x2_pxyGlyphLowerF[24] = {7, 5, 1, 4, 1, 3, 2, 3, 7, 3, 3, 1, 3, 5, 3, 4, 3, 255, 0, 0, 0, 0, 0, 0};
u8 x2_pxyGlyphLowerG[24] = {7, 2, 8, 4, 8, 5, 7, 5, 4, 4, 3, 2, 3, 1, 4, 1, 5, 2, 6, 5, 6, 255, 0, 0};
u8 x2_pxyGlyphLowerH[16] = {7, 1, 0, 1, 7, 1, 3, 4, 3, 5, 4, 5, 7, 5, 4, 255};
u8 x2_pxyGlyphLowerI[16] = {7, 3, 7, 3, 4, 3, 7, 254, 254, 3, 2, 3, 1, 255, 0, 0};
u8 x2_pxyGlyphLowerJ[24] = {7, 1, 7, 2, 7, 3, 6, 3, 4, 3, 6, 254, 254, 3, 2, 3, 1, 255, 0, 0, 0, 0, 0, 0};
u8 x2_pxyGlyphLowerK[32] = {7, 1,   1,   1, 7, 1, 5, 2, 5, 3, 4, 4, 4, 5,   3, 4,
                         4, 254, 254, 2, 5, 3, 6, 4, 6, 5, 7, 4, 6, 255, 0, 0};
u8 x2_pxyGlyphLowerL[16] = {7, 3, 1, 3, 6, 4, 7, 3, 6, 255, 0, 0, 0, 0, 0, 0};
u8 x2_pxyGlyphLowerM[32] = {7, 1,   7,   1, 3, 2, 3, 3, 4, 4,   3, 5, 4, 5, 7, 5,
                         6, 254, 254, 3, 4, 3, 7, 3, 4, 255, 0, 0, 0, 0, 0, 0};
u8 x2_pxyGlyphLowerN[16] = {7, 1, 7, 1, 3, 4, 3, 5, 4, 5, 7, 5, 4, 255, 0, 0};
u8 x2_pxyGlyphLowerO[24] = {7, 1, 6, 2, 7, 4, 7, 5, 6, 5, 4, 4, 3, 2, 3, 1, 4, 1, 6, 255, 0, 0, 0, 0};
u8 x2_pxyGlyphLowerP[16] = {7, 1, 8, 1, 3, 4, 3, 5, 4, 5, 5, 4, 6, 1, 6, 255};
u8 x2_pxyGlyphLowerQ[16] = {7, 5, 8, 5, 3, 2, 3, 1, 4, 1, 5, 2, 6, 5, 6, 255};
u8 x2_pxyGlyphLowerR[16] = {7, 1, 3, 1, 7, 1, 5, 3, 3, 5, 3, 3, 3, 255, 0, 0};
u8 x2_pxyGlyphLowerS[24] = {7, 5, 3, 2, 3, 1, 4, 2, 5, 4, 5, 5, 6, 4, 7, 1, 7, 4, 7, 255, 0, 0, 0, 0};
u8 x2_pxyGlyphLowerT[16] = {7, 3, 1, 3, 7, 3, 3, 1, 3, 5, 3, 1, 3, 255, 0, 0};
u8 x2_pxyGlyphLowerU[16] = {7, 1, 3, 1, 6, 2, 7, 5, 7, 5, 3, 5, 7, 255, 0, 0};
u8 x2_pxyGlyphLowerV[16] = {7, 1, 3, 1, 5, 3, 7, 5, 5, 5, 3, 5, 5, 255, 0, 0};
u8 x2_pxyGlyphLowerW[32] = {7, 1,   3,   1, 6, 2, 7, 3, 6, 4,   7, 5, 6, 5, 3, 5,
                         4, 254, 254, 3, 3, 3, 6, 3, 3, 255, 0, 0, 0, 0, 0, 0};
u8 x2_pxyGlyphLowerX[16] = {7, 1, 3, 5, 7, 1, 3, 254, 254, 1, 7, 5, 3, 1, 7, 255};
u8 x2_pxyGlyphLowerY[16] = {7, 1, 3, 3, 7, 5, 3, 3, 7, 2, 8, 1, 8, 2, 8, 255};
u8 x2_pxyGlyphLowerZ[16] = {7, 1, 3, 5, 3, 4, 4, 1, 7, 5, 7, 1, 7, 255, 0, 0};
u8 *x2_pxyGlyphLower[28] = {x2_pxyGlyphLowerA,
                         x2_pxyGlyphLowerB,
                         x2_pxyGlyphLowerC,
                         x2_pxyGlyphLowerD,
                         x2_pxyGlyphLowerE,
                         x2_pxyGlyphLowerF,
                         x2_pxyGlyphLowerG,
                         x2_pxyGlyphLowerH,
                         x2_pxyGlyphLowerI,
                         x2_pxyGlyphLowerJ,
                         x2_pxyGlyphLowerK,
                         x2_pxyGlyphLowerL,
                         x2_pxyGlyphLowerM,
                         x2_pxyGlyphLowerN,
                         x2_pxyGlyphLowerO,
                         x2_pxyGlyphLowerP,
                         x2_pxyGlyphLowerQ,
                         x2_pxyGlyphLowerR,
                         x2_pxyGlyphLowerS,
                         x2_pxyGlyphLowerT,
                         x2_pxyGlyphLowerU,
                         x2_pxyGlyphLowerV,
                         x2_pxyGlyphLowerW,
                         x2_pxyGlyphLowerX,
                         x2_pxyGlyphLowerY,
                         x2_pxyGlyphLowerZ,
                         0,
                         0};
