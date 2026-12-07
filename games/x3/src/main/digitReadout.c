#include "common.h"

typedef signed char s8;

typedef float f32;

typedef unsigned char u8;

typedef int s32;

#include "main/njPlane.h"

void x3_njPlaneInit(NjPlane *plane);
void x3_njPlaneSetMode(NjPlane *plane, s32 mode);

typedef struct HitReadoutPlane {
    NjPlane plane;
    u8 unk_080[0x40];
} HitReadoutPlane;

/* The state block at gHitReadoutState (0x550 bytes): the hit readout of the E.S. battle, with a count row, a pair row
 * and a total row (the position, opacity, frame counter and visibility of each), the six digit planes of the total and
 * the layout (0 ordinary battle, 1 E.S. battle). */
typedef struct HitReadoutState {
    f32 countX; /* 0x000 */
    f32 countY; /* 0x004 */
    u8 unk_008[0x10 - 0x08];
    f32 pairX; /* 0x010 */
    f32 pairY; /* 0x014 */
    u8 unk_018[0x20 - 0x18];
    f32 totalX; /* 0x020 */
    f32 totalY; /* 0x024 */
    u8 unk_028[0x30 - 0x28];
    f32 digitPositions[6][2];  /* 0x030, position of total digit i: x at 0x30 + 8 * i, then y */
    HitReadoutPlane planes[6]; /* 0x060, 0xC0 bytes per slot */
    f32 digitOpacity[6];       /* 0x4E0 */
    s32 totalOpacity;          /* 0x4F8 */
    s32 totalFrames;           /* 0x4FC */
    s32 colourKind;            /* 0x500 */
    s32 totalVisible;          /* 0x504 */
    s32 countOpacity;          /* 0x508 */
    s32 countFrames;           /* 0x50C */
    s32 countVisible;          /* 0x510 */
    s32 pairOpacity;           /* 0x514 */
    s32 pairFrames;            /* 0x518 */
    s32 pairVisible;           /* 0x51C */
    s32 digitFrames;           /* 0x520 */
    s32 pairFirst;             /* 0x524 */
    s32 pairFirstDigits;       /* 0x528 */
    s32 pairSecond;            /* 0x52C */
    s32 count;                 /* 0x530 */
    s32 digitCount;            /* 0x534 */
    s32 shown;                 /* 0x538 */
    s8 digits[6];              /* 0x53C */
    s8 layout;                 /* 0x542 */
    u8 unk_543[0x550 - 0x543];
} HitReadoutState;

extern HitReadoutState x3_gHitReadoutState;
extern s32 x3_gHitReadoutLayout[14];

/* Resets the hit readout at gHitReadoutState: stores the layout (0 ordinary battle, 1 E.S. battle), loads the row
 * positions from gHitReadoutLayout and initialises the six digit planes. */
void x3_hitReadoutInit(s8 layout) {
    s32 planeIndex;

    x3_gHitReadoutState.layout = layout;
    if (layout == 0) {
        x3_gHitReadoutState.countX = x3_gHitReadoutLayout[2];
        x3_gHitReadoutState.countY = x3_gHitReadoutLayout[3];
    } else {
        f32 leadValue;
        leadValue = x3_gHitReadoutLayout[0];
        x3_gHitReadoutState.countY = x3_gHitReadoutLayout[1];
        x3_gHitReadoutState.pairX = x3_gHitReadoutLayout[2];
        x3_gHitReadoutState.pairY = x3_gHitReadoutLayout[3];
        x3_gHitReadoutState.countX = leadValue;
    }
    x3_gHitReadoutState.totalX = x3_gHitReadoutLayout[4];
    x3_gHitReadoutState.totalY = x3_gHitReadoutLayout[5];
    for (planeIndex = 0; planeIndex < 6; planeIndex++) {
        x3_njPlaneInit(&x3_gHitReadoutState.planes[planeIndex].plane);
        x3_njPlaneSetMode(&x3_gHitReadoutState.planes[planeIndex].plane, 2);
        x3_gHitReadoutState.digitPositions[planeIndex][0] = (x3_gHitReadoutLayout[10] + planeIndex * 20);
        x3_gHitReadoutState.digitPositions[planeIndex][1] = (x3_gHitReadoutLayout[11] + 4);
    }
    x3_gHitReadoutState.digitFrames = 0;
    x3_gHitReadoutState.count = 0;
    memset(x3_gHitReadoutState.digits, 0, 6);
    x3_gHitReadoutState.colourKind = 0;
    x3_gHitReadoutState.shown = 0;
    x3_gHitReadoutState.digitCount = 0;
    x3_gHitReadoutState.totalFrames = 0;
    x3_gHitReadoutState.totalOpacity = 0;
    x3_gHitReadoutState.countFrames = 0;
    x3_gHitReadoutState.countOpacity = 0;
    x3_gHitReadoutState.pairFrames = 0;
    x3_gHitReadoutState.pairOpacity = 0;
    x3_gHitReadoutState.totalVisible = 0;
    /* kept: do-while(0) block (a reset macro) holds the 510/51C stores last */
    do {
        x3_gHitReadoutState.countVisible = 0;
        x3_gHitReadoutState.pairVisible = 0;
    } while (0);
}

/* Shows the total row (totalVisible) and restarts its opacity and frame counter. */
void x3_hitReadoutStart(void) {
    x3_gHitReadoutState.totalVisible = 1;
    x3_gHitReadoutState.totalFrames = 0;
    x3_gHitReadoutState.totalOpacity = 0;
}

/* Stores the two numbers of the pair row and shows it (a negative number hides it), then counts the decimal digits of
 * the first number into pairFirstDigits (at most 6) to place the separator. */
void x3_hitReadoutPairDigitsSet(s32 number, s32 secondNumber) {
    s32 digitIndex;
    s32 remaining;

    x3_gHitReadoutState.pairFirst = number;
    x3_gHitReadoutState.pairSecond = secondNumber;
    if (number < 0 || secondNumber < 0) {
        x3_gHitReadoutState.pairVisible = 0;
        return;
    }
    if (x3_gHitReadoutState.pairVisible == 0) {
        x3_gHitReadoutState.pairOpacity = 0;
        x3_gHitReadoutState.pairVisible = 1;
        x3_gHitReadoutState.pairFrames = 0;
    }
    x3_gHitReadoutState.pairFirstDigits = 0;
    remaining = x3_gHitReadoutState.pairFirst;
    for (digitIndex = 0; digitIndex < 6; digitIndex++) {
        remaining /= 10;
        x3_gHitReadoutState.pairFirstDigits++;
        if (remaining == 0) {
            break;
        }
    }
}

/* Writes the six decimal digits of the total into the digit slots, drops the leading zeros (a total of 0 keeps one
 * digit), stores the count shown in the count row and the colour kind of the total, and updates the visibility flags:
 * the count row is shown only when the count is 2 or more and layout is not 0. */
void x3_hitReadoutTotalDigitsSet(s32 number, s32 countValue, s8 layoutFlag, s32 colourKindValue) {
    s32 remaining;
    s32 digitIndex;
    s32 radix;

    x3_gHitReadoutState.shown = 1;
    x3_gHitReadoutState.count = countValue;
    x3_gHitReadoutState.digitFrames = 0;
    x3_gHitReadoutState.digitCount = 0;
    remaining = number;
    radix = 10;
    for (digitIndex = 5; digitIndex >= 0; digitIndex--) {
        x3_gHitReadoutState.digits[digitIndex] = remaining % radix;
        remaining = remaining / radix;
    }
    for (digitIndex = 0; digitIndex < 6; digitIndex++) {
        if (x3_gHitReadoutState.digits[digitIndex] > 0) {
            x3_gHitReadoutState.digitCount = digitIndex;
            break;
        }
    }
    if (number == 0) {
        x3_gHitReadoutState.digitCount = 5;
    } else {
        for (digitIndex = 0; digitIndex < 6 - x3_gHitReadoutState.digitCount; digitIndex++) {
            x3_gHitReadoutState.digits[digitIndex] = x3_gHitReadoutState.digits[x3_gHitReadoutState.digitCount + digitIndex];
        }
    }
    x3_gHitReadoutState.digitCount = 6 - x3_gHitReadoutState.digitCount;
    if (x3_gHitReadoutState.totalVisible == 0 && layoutFlag == 0) {
        x3_gHitReadoutState.totalOpacity = 0;
        x3_gHitReadoutState.totalFrames = 0;
        x3_gHitReadoutState.totalVisible = 1;
    }
    x3_gHitReadoutState.colourKind = colourKindValue;
    x3_gHitReadoutState.countVisible = 0;
    if (x3_gHitReadoutState.count >= 2) {
        x3_gHitReadoutState.countVisible = 1;
    }
    if (layoutFlag == 0) {
        x3_gHitReadoutState.countVisible = 0;
    }
    if (x3_gHitReadoutState.countVisible == 0) {
        x3_gHitReadoutState.countOpacity = 0;
        x3_gHitReadoutState.countFrames = 0;
        x3_gHitReadoutState.countVisible = 0;
    }
}

/* Hides the hit readout: clears shown, the six digits, the digit frame counter and the pair row flag. */
void x3_hitReadoutReset(void) {
    x3_gHitReadoutState.shown = 0;
    memset(x3_gHitReadoutState.digits, 0, 6);
    x3_gHitReadoutState.digitFrames = 0;
    x3_gHitReadoutState.pairVisible = 0;
}

void x3_njPlaneSetSize(NjPlane *plane, f32 x, f32 y);
void x3_njPlaneSetOffset(NjPlane *plane, f32 x, f32 y);
void x3_njPlaneSetLevel(NjPlane *plane, f32 level);
double dpFromInt(s32 value);
double dpmul(double lhs, double rhs);
double dpAdd(double lhs, double rhs);
float dptofp(double value);
s32 dpToInt(double value);

/* Per-frame update: advances the frame counters of the visible rows (capped at 100) and recomputes the row opacities
 * and slide-in positions and the size, opacity and position of each of the six digit planes of the total. */
void x3_hitReadoutUpdate(void) {
    s32 planeIndex;
    s32 planeStride;
    s32 age;
    s32 width;
    s32 halfWidth;
    s32 countFrames;
    s32 pairFrames;
    s32 totalFrames;
    s32 restX;
    s32 totalRestX;

    if (x3_gHitReadoutState.shown != 0) {
        x3_gHitReadoutState.digitFrames = x3_gHitReadoutState.digitFrames + 1;
        if (x3_gHitReadoutState.totalVisible != 0) {
            x3_gHitReadoutState.totalFrames = x3_gHitReadoutState.totalFrames + 1;
        }
        if (x3_gHitReadoutState.countVisible != 0) {
            x3_gHitReadoutState.countFrames = x3_gHitReadoutState.countFrames + 1;
        }
        if (x3_gHitReadoutState.pairVisible != 0) {
            x3_gHitReadoutState.pairFrames = x3_gHitReadoutState.pairFrames + 1;
        }
    }
    if (x3_gHitReadoutState.digitFrames >= 101) {
        x3_gHitReadoutState.digitFrames = 100;
    }
    if (x3_gHitReadoutState.totalFrames >= 101) {
        x3_gHitReadoutState.totalFrames = 100;
    }
    if (x3_gHitReadoutState.countFrames >= 101) {
        x3_gHitReadoutState.countFrames = 100;
    }
    if (x3_gHitReadoutState.pairFrames >= 101) {
        x3_gHitReadoutState.pairFrames = 100;
    }
    for (planeIndex = 0, planeStride = 0; planeIndex < 6; planeIndex++, planeStride += 20) {
        x3_njPlaneSetMode(&x3_gHitReadoutState.planes[planeIndex].plane, 0);
        age = x3_gHitReadoutState.digitFrames - planeIndex;
        x3_gHitReadoutState.digitOpacity[planeIndex] = dptofp(dpmul(dpFromInt(age - 2), 128.0));
        if (128.0f < x3_gHitReadoutState.digitOpacity[planeIndex]) {
            x3_gHitReadoutState.digitOpacity[planeIndex] = 128.0f;
        }
        if (x3_gHitReadoutState.digitOpacity[planeIndex] < 0.0f) {
            x3_gHitReadoutState.digitOpacity[planeIndex] = 0.0f;
        }
        width = 48 - 12 * age;
        if (width < 0) {
            width = 0;
        }
        halfWidth = width >> 1;
        x3_gHitReadoutState.digitPositions[planeIndex][0] = (x3_gHitReadoutLayout[10] + planeStride - halfWidth);
        x3_gHitReadoutState.digitPositions[planeIndex][1] = (x3_gHitReadoutLayout[11] - halfWidth + 2);
        width += 36;
        x3_njPlaneSetSize(&x3_gHitReadoutState.planes[planeIndex].plane, width, width);
        countFrames = x3_gHitReadoutState.countFrames;
        x3_gHitReadoutState.countOpacity = dpToInt(dpmul(dpFromInt(countFrames), 64.0));
        if (x3_gHitReadoutState.countOpacity >= 129) {
            x3_gHitReadoutState.countOpacity = 128;
        }
        if (x3_gHitReadoutState.countOpacity < 0) {
            x3_gHitReadoutState.countOpacity = 0;
        }
        totalFrames = x3_gHitReadoutState.totalFrames;
        x3_gHitReadoutState.totalOpacity = dpToInt(dpmul(dpFromInt(totalFrames), 64.0));
        if (x3_gHitReadoutState.totalOpacity >= 129) {
            x3_gHitReadoutState.totalOpacity = 128;
        }
        if (x3_gHitReadoutState.totalOpacity < 0) {
            x3_gHitReadoutState.totalOpacity = 0;
        }
        if (x3_gHitReadoutState.layout == 0) {
            restX = x3_gHitReadoutLayout[2];
            x3_gHitReadoutState.countX = dptofp(dpAdd(dpFromInt(restX), dpmul(dpFromInt(countFrames - 2), 10.0)));
            if (restX < x3_gHitReadoutState.countX) {
                x3_gHitReadoutState.countX = restX;
            }
            totalRestX = x3_gHitReadoutLayout[4];
            x3_gHitReadoutState.totalX = dptofp(dpAdd(dpFromInt(totalRestX), dpmul(dpFromInt(totalFrames - 2), 10.0)));
            if (totalRestX < x3_gHitReadoutState.totalX) {
                x3_gHitReadoutState.totalX = totalRestX;
            }
        } else {
            restX = x3_gHitReadoutLayout[0];
            x3_gHitReadoutState.countX = dptofp(dpAdd(dpFromInt(restX), dpmul(dpFromInt(countFrames - 2), 10.0)));
            if (restX < x3_gHitReadoutState.countX) {
                x3_gHitReadoutState.countX = restX;
            }
            totalRestX = x3_gHitReadoutLayout[4];
            x3_gHitReadoutState.totalX = dptofp(dpAdd(dpFromInt(totalRestX), dpmul(dpFromInt(totalFrames - 2), 10.0)));
            if (totalRestX < x3_gHitReadoutState.totalX) {
                x3_gHitReadoutState.totalX = totalRestX;
            }
            pairFrames = x3_gHitReadoutState.pairFrames;
            x3_gHitReadoutState.pairOpacity = dpToInt(dpmul(dpFromInt(pairFrames), 64.0));
            if (x3_gHitReadoutState.pairOpacity >= 129) {
                x3_gHitReadoutState.pairOpacity = 128;
            }
            if (x3_gHitReadoutState.pairOpacity < 0) {
                x3_gHitReadoutState.pairOpacity = 0;
            }
            restX = x3_gHitReadoutLayout[2];
            x3_gHitReadoutState.pairX = dptofp(dpAdd(dpFromInt(restX), dpmul(dpFromInt(pairFrames - 2), 10.0)));
            if (restX < x3_gHitReadoutState.pairX) {
                x3_gHitReadoutState.pairX = restX;
            }
        }
        x3_njPlaneSetTint(&x3_gHitReadoutState.planes[planeIndex].plane, 196.0f, 196.0f, 196.0f);
        x3_njPlaneSetLevel(&x3_gHitReadoutState.planes[planeIndex].plane, x3_gHitReadoutState.digitOpacity[planeIndex]);
        x3_njPlaneSetOffset(&x3_gHitReadoutState.planes[planeIndex].plane, x3_gHitReadoutState.digitPositions[planeIndex][0],
                         x3_gHitReadoutState.digitPositions[planeIndex][1]);
    }
}

typedef short s16;

/* A tint of four floats: red, green, blue, alpha. */
typedef struct TintRgba {
    f32 red;
    f32 green;
    f32 blue;
    f32 alpha;
} TintRgba;

typedef struct ReadoutTextRecord {
    s32 x;
    s32 y;
    s32 zero;
    s32 scale;
    s32 link;
    TintRgba tint;
} ReadoutTextRecord;

typedef struct ReadoutRect {
    s16 x0;
    s16 y0;
    s16 x1;
    s16 y1;
} ReadoutRect;

s32 x3_xglFontGetStateMask();
void x3_njPlaneSetTintWord(NjPlane *plane, long long colour);
void x3_xglFontBindAtlas();
s32 x3_hudTextLookup(s32 key);
void x3_fontQueueRectTwoColors(ReadoutRect *rect, s32 colour, s32 unk1, s32 unk2);
void x3_njPlaneDrawNumberCentred(NjPlane *plane, s32 value, s32 unk);
void x3_njPlaneDrawNumberFrom(NjPlane *plane, s32 value, s32 unk);
void x3_njPlaneDrawTextRecord(ReadoutTextRecord *cursor);
void x3_njPlaneDrawGlyph(NjPlane *plane, s32 value, s32 unk);
void x3_fontQueueColorState(s32 value);

/* Draws the rows of the hit readout (count row, pair row, total row; each enabled by its visible flag while shown is
 * set), then restores the font state mask. */
void x3_hitReadoutDraw(void) {
    ReadoutTextRecord textRecord;
    TintRgba tint;
    ReadoutRect fontRect;
    HitReadoutPlane countPlane;
    HitReadoutPlane firstPlane;
    HitReadoutPlane secondPlane;
    HitReadoutPlane separatorPlane;
    s32 colourIndex;
    s32 stateMask;
    s32 index;

    stateMask = x3_xglFontGetStateMask();
    if (x3_gHitReadoutState.shown != 0) {
        if (x3_gHitReadoutState.countVisible != 0) {
            tint.blue = 196.0f;
            tint.alpha = (f32)x3_gHitReadoutState.countOpacity;
            tint.green = 196.0f;
            tint.red = 196.0f;
            x3_njPlaneInit(&countPlane.plane);
            if (x3_gHitReadoutState.layout == 0) {
                x3_njPlaneSetOffset(&countPlane.plane, (f32)(x3_gHitReadoutLayout[8] + 0x18),
                                 (f32)(x3_gHitReadoutLayout[9] + 2));
            } else {
                x3_njPlaneSetOffset(&countPlane.plane, (f32)(x3_gHitReadoutLayout[6] + 0x18),
                                 (f32)(x3_gHitReadoutLayout[7] + 2));
            }
            x3_njPlaneSetTintWord(&countPlane.plane, ((long long)x3_gHitReadoutState.countOpacity << 0x18) | 0x7E7EC5);
            x3_xglFontBindAtlas();
            textRecord.scale = 0x12;
            textRecord.zero = 0;
            textRecord.y = (s32)x3_gHitReadoutState.countY;
            textRecord.x = (s32)(x3_gHitReadoutState.countX + 21.0f);
            textRecord.link = x3_hudTextLookup(14);
            tint.red = 70.0f;
            tint.green = 71.0f;
            tint.blue = 133.0f;
            textRecord.tint = tint;
            if (x3_gHitReadoutState.count >= 2) {
                fontRect.x0 = (s16)(((s32)x3_gHitReadoutState.countX * 0x10) + 0x6FF8);
                fontRect.y0 = (s16)(((s32)x3_gHitReadoutState.countY * 0x10) + 0x71F8);
                fontRect.x1 = (s16)(((s32)(x3_gHitReadoutState.countX + 196.0f) * 0x10) + 0x6FF8);
                fontRect.y1 = (s16)(((s32)(x3_gHitReadoutState.countY + 19.0f) * 0x10) + 0x71F8);
                colourIndex = x3_gHitReadoutState.countOpacity;
                if (colourIndex >= 0x61) {
                    colourIndex = 0x60;
                }
                x3_fontQueueRectTwoColors(&fontRect, colourIndex << 0x18, 0, 0x101);
                x3_njPlaneDrawNumberCentred(&countPlane.plane, x3_gHitReadoutState.count, 24);
                x3_njPlaneDrawTextRecord(&textRecord);
            }
        }
        if (x3_gHitReadoutState.pairVisible != 0) {
            tint.blue = 196.0f;
            tint.alpha = (f32)x3_gHitReadoutState.pairOpacity;
            tint.green = 196.0f;
            tint.red = 196.0f;
            x3_njPlaneInit(&firstPlane.plane);
            x3_njPlaneSetOffset(&firstPlane.plane, (f32)(x3_gHitReadoutLayout[8] + 0x14), (f32)(x3_gHitReadoutLayout[9] + 2));
            x3_njPlaneSetTintWord(&firstPlane.plane, ((long long)x3_gHitReadoutState.pairOpacity << 0x18) | 0xA0C5A0);
            x3_njPlaneInit(&separatorPlane.plane);
            x3_njPlaneSetOffset(&separatorPlane.plane,
                             (f32)(x3_gHitReadoutLayout[8] + (x3_gHitReadoutState.pairFirstDigits * 0x10) + 0x14),
                             (f32)x3_gHitReadoutLayout[9]);
            x3_njPlaneSetTintWord(&separatorPlane.plane, ((long long)x3_gHitReadoutState.pairOpacity << 0x18) | 0xA0C5A0);
            x3_njPlaneSetMode(&separatorPlane.plane, 2);
            x3_njPlaneInit(&secondPlane.plane);
            x3_njPlaneSetOffset(&secondPlane.plane,
                             (f32)(x3_gHitReadoutLayout[8] + (x3_gHitReadoutState.pairFirstDigits * 0x10) + 0x2C),
                             (f32)(x3_gHitReadoutLayout[9] + 2));
            x3_njPlaneSetTintWord(&secondPlane.plane, ((long long)x3_gHitReadoutState.pairOpacity << 0x18) | 0xA0C5A0);
            x3_xglFontBindAtlas();
            textRecord.scale = 0x12;
            textRecord.zero = 0;
            textRecord.y = (s32)x3_gHitReadoutState.pairY;
            textRecord.x = (s32)(x3_gHitReadoutState.pairX + 8.0f);
            textRecord.link = x3_hudTextLookup(50);
            tint.red = 70.0f;
            tint.green = 71.0f;
            tint.blue = 133.0f;
            textRecord.tint = tint;
            fontRect.x0 = (s16)(((s32)x3_gHitReadoutState.pairX * 0x10) + 0x6FF8);
            fontRect.y0 = (s16)(((s32)x3_gHitReadoutState.pairY * 0x10) + 0x71F8);
            fontRect.x1 = (s16)(((s32)(x3_gHitReadoutState.pairX + 196.0f) * 0x10) + 0x6FF8);
            fontRect.y1 = (s16)(((s32)(x3_gHitReadoutState.pairY + 19.0f) * 0x10) + 0x71F8);
            colourIndex = x3_gHitReadoutState.pairOpacity;
            if (colourIndex >= 0x61) {
                colourIndex = 0x60;
            }
            x3_fontQueueRectTwoColors(&fontRect, colourIndex << 0x18, 0, 0x101);
            if (x3_gHitReadoutState.pairSecond > 0) {
                x3_njPlaneDrawGlyph(&separatorPlane.plane, 0x8A, 0);
            }
            x3_njPlaneDrawNumberFrom(&firstPlane.plane, x3_gHitReadoutState.pairFirst, 24);
            x3_njPlaneDrawNumberFrom(&secondPlane.plane, x3_gHitReadoutState.pairSecond, 24);
            x3_njPlaneDrawTextRecord(&textRecord);
        }
        if (x3_gHitReadoutState.totalVisible != 0) {
            textRecord.y = (s32)x3_gHitReadoutState.totalY;
            textRecord.x = (s32)(x3_gHitReadoutState.totalX + 12.0f);
            textRecord.link = x3_hudTextLookup(15);
            tint.red = 72.0f;
            tint.green = 119.0f;
            tint.blue = 114.0f;
            tint.alpha = (f32)x3_gHitReadoutState.totalOpacity;
            textRecord.scale = 0x12;
            textRecord.zero = 0;
            textRecord.tint = tint;
            fontRect.x0 = (s16)(((s32)x3_gHitReadoutState.totalX * 0x10) + 0x6FF8);
            fontRect.y0 = (s16)(((s32)x3_gHitReadoutState.totalY * 0x10) + 0x71F8);
            fontRect.x1 = (s16)(((s32)(x3_gHitReadoutState.totalX + 196.0f) * 0x10) + 0x6FF8);
            fontRect.y1 = (s16)(((s32)(x3_gHitReadoutState.totalY + 19.0f) * 0x10) + 0x71F8);
            colourIndex = x3_gHitReadoutState.totalOpacity;
            if (colourIndex >= 0x61) {
                colourIndex = 0x60;
            }
            x3_fontQueueRectTwoColors(&fontRect, colourIndex << 0x18, 0, 0x101);
            x3_xglFontBindAtlas();
            x3_njPlaneDrawTextRecord(&textRecord);
            {
                for (index = 0; index < x3_gHitReadoutState.digitCount; index++) {
                    switch (x3_gHitReadoutState.colourKind) {
                    case 1: x3_njPlaneSetTint(&x3_gHitReadoutState.planes[index].plane, 68.0f, 203.0f, 68.0f); break;
                    case 2: x3_njPlaneSetTint(&x3_gHitReadoutState.planes[index].plane, 68.0f, 203.0f, 183.0f); break;
                    default: x3_njPlaneSetTint(&x3_gHitReadoutState.planes[index].plane, 196.0f, 196.0f, 196.0f); break;
                    }
                    x3_njPlaneDrawGlyph(&x3_gHitReadoutState.planes[index].plane, (s8)x3_gHitReadoutState.digits[index] + 0x2B,
                                     0);
                }
            }
        }
    }
    x3_fontQueueColorState(stateMask);
}

/* .data: table of word pairs read by the asm functions above. */
s32 x3_gHitReadoutLayout[14] = {0, 282, 0, 312, 0, 342, 95, 278, 89, 308, 89, 334, 24, 24};

/* .bss: the uninitialized data of this file, in address order. */
HitReadoutState x3_gHitReadoutState;