#include "common.h"
#include "shared.h"
#include "main/TiXacAnimCurve.h"

f32 x3_xacGetKeyValue(TiXacKey *pKeyHeader);
void x3_xacGetStartKeyValueAngle(TiXacKey *keyHeader, f32 *keyValue, f32 *outTangentAngle);
void x3_xacGetEndKeyValueAngle(TiXacKey *keyHeader, f32 *keyValue, f32 *inTangentAngle);
f32 x3_xacGetKeyOutTangentAngle(TiXacKey *key);
f32 x3_xacGetKeyInTangentAngle(TiXacKey *key);
f32 x3_xacEvalCubicSegment(f32 animTime, const TiXacKey *key, const f32 *coeffs);
extern f32 x3_tiXacAnimCurveTimeScale;
f32 x3_xacEvalLinearKeys(f32 animTime, TiXacKey *key, TiXacKey *nextKey);
extern f32 x3_gXacFallbackSlope;

void x3_xacBuildCubicSegment(f32 *outCoeffs, f32 *keyTimes, f32 *keyValues);

/* Builds the cubic of one key segment in local time from four key times and values: outCoeffs[0] is the leading term,
   outCoeffs[3] the constant. The start slope comes from the first segment and the end slope from the last one;
   a zero-length segment keeps the fallback slope gXacFallbackSlope. */
void x3_xacBuildCubicSegment(f32 *outCoeffs, f32 *keyTimes, f32 *keyValues) {
    f32 firstKeyValue;
    f32 timeStart;
    f32 keyTimeStep;
    f32 timeEnd;
    f32 timeSpan;
    f32 lastKeyValue;
    f32 valueDelta;
    f32 startSlope;
    f32 endSlope;
    f32 startTangentSpan;
    f32 endTangentSpan;
    f32 invSpanSquared;
    f32 twoValueDelta;
    f32 spanSquared;

    timeStart = keyTimes[0];
    /* kept: keyTimeStep holds the first segment step, then the last one; the reuse decides the emitted order. */
    keyTimeStep = keyTimes[1] - timeStart;
    timeEnd = keyTimes[3];
    lastKeyValue = keyValues[3];
    firstKeyValue = keyValues[0];
    timeSpan = timeEnd - timeStart;
    valueDelta = lastKeyValue - firstKeyValue;
    startSlope = x3_gXacFallbackSlope;
    endSlope = startSlope;
    if (keyTimeStep != 0.0f) {
        startSlope = (keyValues[1] - firstKeyValue) / keyTimeStep;
    }
    keyTimeStep = timeEnd - keyTimes[2];
    if (keyTimeStep != 0.0f) {
        endSlope = (lastKeyValue - keyValues[2]) / keyTimeStep;
    }
    /* kept: empty do-while(0) blocks: removing them changes the emitted order. */
    do {
    } while (0);
    spanSquared = timeSpan * timeSpan;
    twoValueDelta = valueDelta + valueDelta;
    do {
    } while (0);
    startTangentSpan = timeSpan * startSlope;
    invSpanSquared = zgs_console_div(1.0f, spanSquared);
    endTangentSpan = timeSpan * endSlope;
    outCoeffs[2] = startSlope;
    outCoeffs[0] = zgs_console_div((((startTangentSpan + endTangentSpan) - twoValueDelta) * invSpanSquared), timeSpan);
    outCoeffs[1] = (((3.0f * valueDelta) - startTangentSpan - startTangentSpan - endTangentSpan)) * invSpanSquared;
    outCoeffs[3] = keyValues[0];
}

/* Reads two key values of one key header: the first through xacGetKeyValue, the second through
 * xacGetKeyOutTangentAngle. */
void x3_xacGetStartKeyValueAngle(TiXacKey *keyHeader, f32 *keyValue, f32 *outTangentAngle) {
    *keyValue = x3_xacGetKeyValue(keyHeader);
    *outTangentAngle = x3_xacGetKeyOutTangentAngle(keyHeader);
}

/* Reads the value and the in-tangent angle of the key header keyHeader: keyValue through xacGetKeyValue and
   inTangentAngle through xacGetKeyInTangentAngle. Used for the end key of a segment. */
void x3_xacGetEndKeyValueAngle(TiXacKey *keyHeader, f32 *keyValue, f32 *inTangentAngle) {
    *keyValue = x3_xacGetKeyValue(keyHeader);
    *inTangentAngle = x3_xacGetKeyInTangentAngle(keyHeader);
}

/* Evaluates the curve of one key pair at time: the two key segments (position and tangent) are built from the key
 * values and the trig of each second value, then the cubic is evaluated. */
f32 x3_xacEvalCubicKeys(f32 animTime, TiXacKey *key, TiXacKey *nextKey) {
    f32 keyValue;
    f32 keyOutTangent;
    f32 nextKeyValue;
    f32 nextKeyInTangent;
    f32 bezierTimes[4];
    f32 bezierValues[4];
    f32 coeffs[4];

    x3_xacGetStartKeyValueAngle(key, &keyValue, &keyOutTangent);
    x3_xacGetEndKeyValueAngle(nextKey, &nextKeyValue, &nextKeyInTangent);
    bezierTimes[0] = key->origin * (1.0f / 30.0f);
    bezierValues[0] = keyValue;
    bezierTimes[1] = bezierTimes[0] + cosf(keyOutTangent);
    bezierValues[1] = bezierValues[0] + sinf(keyOutTangent);
    bezierTimes[3] = nextKey->origin * (1.0f / 30.0f);
    bezierValues[3] = nextKeyValue;
    bezierTimes[2] = bezierTimes[3] - cosf(nextKeyInTangent);
    bezierValues[2] = bezierValues[3] - sinf(nextKeyInTangent);
    x3_xacBuildCubicSegment(coeffs, bezierTimes, bezierValues);
    return x3_xacEvalCubicSegment(animTime, key, coeffs);
}

/* Cubic segment of one key: coeffs[0] is the leading term, coeffs[3] the constant (Horner form). */
f32 x3_xacEvalCubicSegment(f32 animTime, const TiXacKey *key, const f32 *coeffs) {
    f32 segmentTime;

    segmentTime = (animTime - key->origin) * x3_tiXacAnimCurveTimeScale;
    return segmentTime * (segmentTime * (segmentTime * coeffs[0] + coeffs[1]) + coeffs[2]) + coeffs[3];
}

/* Blends the value of one key with the next key over the segment between them; a zero span counts as one frame. */
f32 x3_xacEvalLinearKeys(f32 animTime, TiXacKey *key, TiXacKey *nextKey) {
    f32 elapsedFrames;
    f32 segmentSeconds;
    f32 elapsedSeconds;
    f32 fraction;
    f32 startKeyValue;
    f32 endKeyValue;

    elapsedFrames = animTime - key->origin;
    elapsedSeconds = elapsedFrames / 30.0f;
    segmentSeconds = nextKey->origin - key->origin;
    if (segmentSeconds == 0.0f) {
        segmentSeconds = 1.0f;
    }
    segmentSeconds = segmentSeconds / 30.0f;
    startKeyValue = x3_xacGetKeyValue(key);
    endKeyValue = x3_xacGetKeyValue(nextKey);
    fraction = zgs_console_div(elapsedSeconds, segmentSeconds);
    return startKeyValue + (endKeyValue - startKeyValue) * fraction;
}

/* Time scale of a curve segment: 1/30 (frames to seconds). */
f32 x3_tiXacAnimCurveTimeScale = 1.0f / 30.0f;

/* Fallback slope of xacBuildCubicSegment for a zero-length segment. */
f32 x3_gXacFallbackSlope = 5729578.0;
