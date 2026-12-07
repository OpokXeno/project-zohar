#include "common.h"
#include "shared.h"

typedef signed char s8;
typedef unsigned char u8;
typedef int s32;
typedef float f32;

#include "x3_original_defect.h"

#define SLOPE_COUNT 16

extern Vector4 x3_gSlopeRecordsStorage[SLOPE_COUNT];
extern unsigned char x3_gSlopeFlags[SLOPE_COUNT];

f32 x3_xglSin(f32 angle);
f32 x3_xglCos(f32 angle);
void x3_xglVectorScaleXYZ(Vector4 *destination, const Vector4 *source, float scale);

/* Clears every slope record to (0, 0, 0, 1) and every flag byte to 0. */
void x3_slopeResetAll(void) {
    s32 i;
    u8 *flagCursor;
    Vector4 *pointCursor;

    flagCursor = x3_gSlopeFlags;
    pointCursor = x3_gSlopeRecordsStorage;
    for (i = 0; i < SLOPE_COUNT; i++) {
        pointCursor->x = 0;
        pointCursor->y = 0;
        pointCursor->z = 0;
        pointCursor->w = 1.0f;
        pointCursor += 1;
        *flagCursor = 0;
        flagCursor += 1;
    }
}

/* Native slopeSet: sets slope record pointIndex from three integer arguments: pointArgValues[0] is the direction angle
 * in hundredths of a degree (stored as sine and cosine), pointArgValues[1] the speed and pointArgValues[2] the weight,
 * both scaled by 0.01; the flag becomes 2 (speed mode, see slopeApplyPush). */
void x3_slopeSetSpeedMode(s32 pointIndex, s32 *pointArgValues) {
    f32 inputScale = 0.01f;
    f32 piValue = 3.14159274f;
    f32 angle;
    f32 sinValue;

    if (pointIndex < 0 || pointIndex >= SLOPE_COUNT) {
        /* B5: a slope record number outside 0..15 from a script wrote beside the slope table */
        X3_ORIGINAL_DEFECT(B5, "slope record number out of range");
        return;
    }
    angle = (f32)pointArgValues[0] * inputScale * piValue / 180.0f;
    sinValue = x3_xglSin(angle);
    x3_gSlopeRecordsStorage[pointIndex].x = sinValue;
    x3_gSlopeRecordsStorage[pointIndex].y = x3_xglCos(angle);
    x3_gSlopeRecordsStorage[pointIndex].z = (f32)pointArgValues[1] * inputScale;
    x3_gSlopeRecordsStorage[pointIndex].w = (f32)pointArgValues[2] * inputScale;
    x3_gSlopeFlags[pointIndex] = 2;
}

/* Native slopeSpeed: sets slope record pointIndex like slopeSetSpeedMode, but divides the speed by 30 (it is given per
 * second) and sets the flag to 1 (constant mode, see slopeApplyPush). */
void x3_slopeSetConstantMode(s32 pointIndex, s32 *pointArgValues) {
    f32 inputScale = 0.01f;
    f32 piValue = 3.14159274f;
    f32 angle;
    f32 sinValue;

    if (pointIndex < 0 || pointIndex >= SLOPE_COUNT) {
        /* B5: a slope record number outside 0..15 from a script wrote beside the slope table */
        X3_ORIGINAL_DEFECT(B5, "slope record number out of range");
        return;
    }
    angle = (f32)pointArgValues[0] * inputScale * piValue / 180.0f;
    sinValue = x3_xglSin(angle);
    x3_gSlopeRecordsStorage[pointIndex].x = sinValue;
    x3_gSlopeRecordsStorage[pointIndex].y = x3_xglCos(angle);
    x3_gSlopeRecordsStorage[pointIndex].z = (f32)pointArgValues[1] * inputScale / 30.0f;
    x3_gSlopeRecordsStorage[pointIndex].w = (f32)pointArgValues[2] * inputScale;
    x3_gSlopeFlags[pointIndex] = 1;
}

/* Native slopeoff: clears bit 2 of the flag byte of slope record vectorIndex (the slope also acts on the stream-driven
 * actors) when isEnabled is nonzero, and sets it otherwise. */
void x3_slopeSetStreamActors(s32 vectorIndex, s32 isEnabled) {
    u8 *enabledFlag;
    u8 *disabledFlag;

    if (vectorIndex < 0 || vectorIndex >= SLOPE_COUNT) {
        /* B5: a slope record number outside 0..15 from a script wrote beside the slope table */
        X3_ORIGINAL_DEFECT(B5, "slope record number out of range");
        return;
    }
    if (isEnabled != 0) {
        enabledFlag = &x3_gSlopeFlags[vectorIndex];
        *enabledFlag &= 0xFB;
        return;
    }
    disabledFlag = &x3_gSlopeFlags[vectorIndex];
    *disabledFlag |= 4;
}

/* Adds the push of slope record pointIndex to a movement: outVector = inputVector * weight + (x, 0, y) * speed. In
 * speed mode (flag 2) the push also grows with inputVector.w (the walker's speed); in constant mode (flag 1) it does
 * not; with neither flag outVector is a copy of inputVector. */
void x3_slopeApplyPush(Vector4 *outVector, Vector4 *inputVector, s32 pointIndex) {
    DoublewordAlignedVector4 scaledPointVector;
    DoublewordAlignedVector4 scaledInput;
    s32 pointFlags;
    unsigned char pointScale;
    f32 unitW = 1.0f;

    if (pointIndex < 0 || pointIndex >= SLOPE_COUNT) {
        /* B5: a slope record number outside 0..15 read beside the slope table */
        X3_ORIGINAL_DEFECT(B5, "slope record number out of range");
        *outVector = *inputVector;
        return;
    }

    /* scaledInput first holds the point's (x, 0, y, 1) vector, which scaledPointVector copies. */
    scaledInput.x = x3_gSlopeRecordsStorage[pointIndex].x;
    scaledInput.y = 0.0f;
    scaledInput.z = x3_gSlopeRecordsStorage[pointIndex].y;
    scaledInput.w = unitW;
    scaledPointVector = scaledInput;
    pointFlags = x3_gSlopeFlags[pointIndex];
    if ((pointFlags & 2) != 0) {
        x3_xglVectorScaleXYZ(&scaledPointVector, &scaledPointVector, inputVector->w * x3_gSlopeRecordsStorage[pointIndex].z);
        x3_xglVectorScaleXYZ(&scaledInput, inputVector, x3_gSlopeRecordsStorage[pointIndex].w);
        outVector->y = 0.0f;
        outVector->w = unitW;
        outVector->x = scaledInput.x + scaledPointVector.x;
        outVector->z = scaledInput.z + scaledPointVector.z;
    } else if ((pointScale = pointFlags & 1) != 0) { /* kept: the assignment in the test decides the emitted order */
        x3_xglVectorScaleXYZ(&scaledPointVector, &scaledPointVector, x3_gSlopeRecordsStorage[pointIndex].z);
        x3_xglVectorScaleXYZ(&scaledInput, inputVector, x3_gSlopeRecordsStorage[pointIndex].w);
        outVector->y = 0.0f;
        outVector->w = unitW;
        outVector->x = scaledInput.x + scaledPointVector.x;
        outVector->z = scaledInput.z + scaledPointVector.z;
    } else {
        *outVector = *inputVector;
    }
}

/* Writes the direction of slope record pointIndex into outPoint as (x, 0, y, 0): the record's y (cosine) goes to z. Has
 * no caller. */
void x3_slopeDirectionGet(Vector4 *outPoint, s32 pointIndex) {
    f32 zeroComponent = 0.0f;
    f32 pointY;

    outPoint->x = x3_gSlopeRecordsStorage[pointIndex].x;
    pointY = x3_gSlopeRecordsStorage[pointIndex].y;
    outPoint->w = zeroComponent;
    outPoint->y = zeroComponent;
    outPoint->z = pointY;
}

/* The slope records and their flag bytes. The original read the flags as the 16 bytes that follow the records, here they
 * are a separate array. */
Vector4 x3_gSlopeRecordsStorage[SLOPE_COUNT];
unsigned char x3_gSlopeFlags[SLOPE_COUNT];
