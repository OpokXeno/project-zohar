#include "common.h"
#include "shared.h"

/* outVec.xy = inVec.xy * scale; z and w are not written. */
void x3_vec2Scale(Vector4 *outVec, const Vector4 *inVec, f32 scale) {
    outVec->x = inVec->x * scale;
    outVec->y = inVec->y * scale;
}

/* Returns the distance between fromPos and toPos in the XY plane. */

float x3_CheckDist2DXY(const Vector4 *fromPos, const Vector4 *toPos) {
    return __builtin_sqrtf((toPos->x - fromPos->x) * (toPos->x - fromPos->x) +
                           (toPos->y - fromPos->y) * (toPos->y - fromPos->y));
}

/* outVec.xy = lhsVec.xy + rhsVec.xy; z and w are not written. */
void x3_vec2Add(Vector4 *outVec, const Vector4 *lhsVec, const Vector4 *rhsVec) {
    outVec->x = lhsVec->x + rhsVec->x;
    outVec->y = lhsVec->y + rhsVec->y;
}

/* outVec.xy = lhsVec.xy - rhsVec.xy; z and w are not written. */
void x3_vec2Sub(Vector4 *outVec, const Vector4 *lhsVec, const Vector4 *rhsVec) {
    outVec->x = lhsVec->x - rhsVec->x;
    outVec->y = lhsVec->y - rhsVec->y;
}

void x3_vec2Scale(Vector4 *outVec, const Vector4 *inVec, f32 scale);
void x3_vec2Length(f32 *outLength, Vector4 *inVec);

/* outVec.xy = inVec.xy / |inVec.xy|, using the XY length from vec2Length (no zero check). */
void x3_vec2Normalize(Vector4 *outVec, Vector4 *inVec) {
    f32 length;

    x3_vec2Length(&length, inVec);
    x3_vec2Scale(outVec, inVec, zgs_console_div(1.0f, length));
}

/* Length of the XY part of inVec, written through outLength (used to normalize in vec2Normalize). */
void x3_vec2Length(f32 *outLength, Vector4 *inVec) {
    *outLength = __builtin_sqrtf(inVec->x * inVec->x + inVec->y * inVec->y);
}

/* outVec.xy = scaledVec.xy * scale + addVec.xy; z and w are not written. */
void x3_vec2ScaleAdd(Vector4 *outVec, const Vector4 *scaledVec, const Vector4 *addVec, f32 scale) {
    outVec->x = scaledVec->x * scale + addVec->x;
    outVec->y = scaledVec->y * scale + addVec->y;
}
