#include "common.h"
#include "shared.h"

#include "main/messageRuntime.h"
#include "main/cameraShared.h"
#include "main/xenoActor.h"
#include "vu0_macro.h"

/* The balloon slot is the TalkBalloon of the message block (main/messageRuntime.h). The speaker is the model key that
 * rgDispModelGetActorId turns into the actor each frame. */
typedef TalkBalloon NpcBalloon;

XenoActor *x3_rgDispModelGetActorId(s32 key);

/* Starts a balloon slot for a speaker: stores the speaker key, marks the slot active, sets hearing range 5.0, size
 * factor 1.0 and the 1000.0 side angle sentinel that npcBalloonUpdate tests. */
void x3_npcBalloonStart(NpcBalloon *balloon, s32 speaker) {
    balloon->speaker = speaker;
    balloon->active = 1;
    balloon->hearRange = 5.0f;
    balloon->scale = 1.0f;
    balloon->sideAngle = 1000.0f;
}

f32 x3_xglAtan2(f32 y, f32 x);
s32 x3_xglProjectPointToScreen(f32 *outX, f32 *outY, const Vector4 *vertex);
void x3_xglStudioSetActiveCameraMatrices(void);
void x3_xglStudioCameraPlaneOffset(Vector4 *point, f32 x, f32 y);
void x3_vec2Scale(f32 *dst, f32 *src, f32 scale);
f32 x3_xglPointLength(Vector4 *a, Vector4 *b);

/* sum = first + second on all four lanes. */
static inline void VuAddVector4(Vector4 *sum, Vector4 *first, Vector4 *second) {
    Vu0AddVector(sum, first, second);
}

void x3_speakerHeadPointGet(DoublewordAlignedVector4 *anchorPoint, const XenoActor *speaker);
f32 x3_speakerHearingFalloff(f32 falloffRadius, XenoActor *originPoint, XenoActor *sourcePoint);

/*
 * Per-frame update of one balloon slot (messageWindowsUpdate calls it for each active slot). Places the balloon beside
 * the head point of its speaker, fits its size, sets its visibility from the speaker's distance to the player and its
 * sort key from the camera distance.
 */
void x3_npcBalloonUpdate(NpcBalloon *balloon) {
    Vector4 offsetVector;
    DoublewordAlignedVector4 slotWorldPos;
    Vector4 anchoredPos;
    f32 scaledOffset[2];
    f32 halfScaledOffset[2];
    f32 falloffStrength;
    f32 cameraDistance;
    f32 stepRatio;
    f32 stepSpeed;
    XenoActor *playerPoint;
    XenoActor *speakerRecord;
    f32 cosAngle;
    f32 sinAngle;
    TextStep *effectStepBlock;

    effectStepBlock = &balloon->step;
    playerPoint = x3_rgDispModelGetActorId(0);
    speakerRecord = x3_rgDispModelGetActorId(balloon->speaker);
    x3_speakerHeadPointGet(&slotWorldPos, speakerRecord);

    if (balloon->sideAngle == 1000.0f) {
        x3_xglStudioSetActiveCameraMatrices();
        x3_xglProjectPointToScreen(&offsetVector.x, &offsetVector.y, &slotWorldPos);
        balloon->sideAngle = x3_xglAtan2(-offsetVector.y * 0.5f, 320.0f - offsetVector.x);
    }
    cosAngle = cosf(balloon->sideAngle);
    sinAngle = sinf(balloon->sideAngle);
    x3_xglStudioCameraPlaneOffset(&offsetVector, cosAngle * 0.25f, sinAngle * -0.25f);
    VuAddVector4(&anchoredPos, &offsetVector, &slotWorldPos);
    x3_textStepSetPosition(effectStepBlock, &anchoredPos);
    x3_vec2Scale(scaledOffset, &balloon->step.offsetX, balloon->scale * 0.016666668f);
    x3_vec2Scale(halfScaledOffset, scaledOffset, 0.5f);
    x3_xglStudioCameraPlaneOffset(&offsetVector, (halfScaledOffset[0] * cosAngle) - halfScaledOffset[0],
                                  scaledOffset[1] + 0.25f);
    VuAddVector4(&offsetVector, &anchoredPos, &offsetVector);
    x3_balloonSetRectFromPoint(effectStepBlock, &offsetVector, scaledOffset);
    x3_stepStateFetchOffset(&stepRatio, &stepSpeed, effectStepBlock);
    stepSpeed = stepSpeed * (balloon->scale * 1.25f);
    stepRatio = zgs_console_div((effectStepBlock->rectBottom - effectStepBlock->rectTop), (stepSpeed * 16.0f));
    if (stepRatio > 1.0f) {
        stepRatio = zgs_console_div(1.0f, stepRatio);
        x3_vec2Scale(scaledOffset, scaledOffset, stepRatio);
        x3_vec2Scale(halfScaledOffset, scaledOffset, 0.5f);
        x3_xglStudioCameraPlaneOffset(&offsetVector, (halfScaledOffset[0] * cosAngle) - halfScaledOffset[0],
                                      scaledOffset[1] + (stepRatio * 0.25f));
        VuAddVector4(&offsetVector, &anchoredPos, &offsetVector);
        x3_balloonSetRectFromPoint(effectStepBlock, &offsetVector, scaledOffset);
    }
    falloffStrength = x3_speakerHearingFalloff(balloon->hearRange, playerPoint, speakerRecord);
    x3_textStepSetVisibility(effectStepBlock, falloffStrength);
    cameraDistance = x3_xglPointLength((Vector4 *)&slotWorldPos, x3_gCameraSlotPointers.position);
    x3_textStepSetSortKey(effectStepBlock, cameraDistance);
    x3_textStepUpdateFrame(effectStepBlock);
}

/* Releases a balloon slot: resets its step block (stepStateResetToPending) and clears the whole slot. */
void x3_npcBalloonRelease(NpcBalloon *balloon) {
    x3_stepStateResetToPending(&balloon->step);
    memset(balloon, 0, sizeof(NpcBalloon));
}

/* Sets the hearing range of a balloon slot. */
void x3_npcBalloonSetHearRange(NpcBalloon *balloon, f32 newHearRange) {
    balloon->hearRange = newHearRange;
}

/* Sets the size factor of a balloon slot. */
void x3_npcBalloonSetScale(NpcBalloon *balloon, f32 newScale) {
    balloon->scale = newScale;
}

/* Pulse curve: the phase ramp (1.5 * phase - 0.25) is clamped to [0, 1], then mapped to 2 * (1 - ramp^2) - 1. */
f32 x3_effectPulseCurve(f32 pulsePhase) {
    f32 rampValue;

    rampValue = (pulsePhase * 1.5f) - 0.25f;
    if (rampValue <= 0.0f) {
        rampValue = 0.0f;
    }
    if (rampValue >= 1.0f) {
        rampValue = 1.0f;
    }
    return (2.0f * (1.0f - (rampValue * rampValue))) - 1.0f;
}

/* Pulse envelope: the clamped phase ramp is squared, then mapped to sin((1 - ramp^2) * pi) * 0.5. */
f32 x3_effectPulseSinCurve(f32 pulsePhase) {
    f32 rampValue;

    rampValue = (pulsePhase * 1.5f) - 0.25f;
    if (rampValue <= 0.0f) {
        rampValue = 0.0f;
    }
    if (rampValue >= 1.0f) {
        rampValue = 1.0f;
    }
    rampValue = rampValue * rampValue;
    return sinf((1.0f - rampValue) * 3.141592f) * 0.5f;
}

/* Head point of a speaker: its position plus 0.95 of the height of its body. */
void x3_speakerHeadPointGet(DoublewordAlignedVector4 *anchorPoint, const XenoActor *speaker) {
    *anchorPoint = speaker->position;
    anchorPoint->y += speaker->extents.y * 0.95f;
}

/* Visibility strength of the speaker sourcePoint for the player originPoint: zero beyond falloffRadius, linear fade
 * over the 1.5 units inside it. The strength is the camera falloff of the actor. */
f32 x3_speakerHearingFalloff(f32 falloffRadius, XenoActor *originPoint, XenoActor *sourcePoint) {
    f32 pointStrength;
    f32 pointDistance;

    pointStrength = sourcePoint->cameraFalloff;
    pointDistance = x3_xglPointLength((Vector4 *)&originPoint->position, (Vector4 *)&sourcePoint->position);
    if (falloffRadius < pointDistance) {
        return 0.0f;
    }
    if ((falloffRadius - 1.5f) <= pointDistance) {
        pointStrength = pointStrength * (-(pointDistance - falloffRadius) / 1.5f);
    }
    return pointStrength;
}
