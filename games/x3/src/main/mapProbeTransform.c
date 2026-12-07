#include "common.h"

#include "shared.h"

/* The part of the actor collision object that the floor kind code reads: the kind at +0x24 and unitWeight at +0x28. */
typedef struct FloorKindView {
    u8 unmodeled_00[0x24];
    u32 modeWord;
    f32 scale;
} FloorKindView;

extern u8 x3_gSlopeFlags[];
f32 x3_xglSin(f32);
f32 x3_xglCos(f32);

typedef int s32;

#include "main/undulatePoints.h"
#include "main/mapProbeTransform.h"

void x3_floorKindMove(Vector4 *outVec, Vector4 *srcVec, FloorKindView *probe, s32 always);

/* Turns the floor kind code of the actor into a change of its movement: kinds 0x10000 + d * 0x100 + w are a moving
 * walkway pushing along (sin, 0, cos) of 180 - 45 * (d - 1) degrees, 0x10000 + low nibble below 4 is slow ground
 * (scaled fraction), 0x10000 + s * 0x10 + 4..15 is slope record s (slope push when always is set or bit 2 of the record
 * is set); other kinds scale x and z by unitWeight. */
void x3_floorKindMove(Vector4 *outVec, Vector4 *srcVec, FloorKindView *probe, s32 always) {
    u32 kindCode = probe->modeWord;
    s32 stepIndex;
    s32 vectorIndex;
    f32 angle;
    f32 weight;
    f32 fraction;
    f32 amplitude;
    f32 cosine;
    f32 z;
    f32 scale;

    if ((kindCode & 0xFFFF0000) == 0x10000) {
        if (kindCode & 0xF00) {
            stepIndex = ((kindCode >> 8) & 0xF) - 1;
            weight = 0.5f;
            if ((kindCode & 0xF) != 0) {
                weight = kindCode & 0xF;
            }
            angle = (((-stepIndex) * 45.0f) + 180.0f) * 3.1415927f / 180.0f;
            amplitude = srcVec->w;
            amplitude = amplitude * weight;
            outVec->x = srcVec->x + x3_xglSin(angle) * amplitude;
            cosine = x3_xglCos(angle);
            z = srcVec->z;
            z = z + cosine * amplitude;
            outVec->y = 0;
        } else if ((kindCode & 0xF) < 4) {
            scale = probe->scale;
            if ((kindCode & 3) != 0) {
                fraction = 1.0f - (kindCode & 3) * scale;
            } else {
                fraction = 1.0f - scale * 0.5f;
            }
            outVec->x = srcVec->x * fraction;
            z = srcVec->z * fraction;
            outVec->y = 0;
        } else {
            vectorIndex = (kindCode >> 4) & 0xF;
            if (always == 0 && (x3_gSlopeFlags[vectorIndex] & 4) == 0) {
                outVec->x = srcVec->x * probe->scale;
                z = srcVec->z * probe->scale;
                outVec->z = z;
                outVec->y = 0;
                return;
            }
            x3_slopeApplyPush(outVec, outVec, vectorIndex);
            return;
        }
    } else {
        outVec->x = srcVec->x * probe->scale;
        z = srcVec->z * probe->scale;
        outVec->z = z;
        outVec->y = 0;
        return;
    }
    outVec->z = z;
}

/* floorKindMove with always = 1: used by the player's walking code and the flat map objects. */
void x3_floorKindMoveAlways(Vector4 *outVec, Vector4 *srcVec, FloorKindView *probe) {
    x3_floorKindMove(outVec, srcVec, probe, 1);
}

/* floorKindMove with always = 0: used by the stream-driven actors. */
void x3_floorKindMoveStream(Vector4 *outVec, Vector4 *srcVec, FloorKindView *probe) {
    x3_floorKindMove(outVec, srcVec, probe, 0);
}
