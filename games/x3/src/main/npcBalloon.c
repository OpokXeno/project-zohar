#include "common.h"
#include "shared.h"

typedef int s32;

typedef float f32;

/* One 0xD0-byte balloon slot of the table at gNpcBalloonRecords (24 balloons over people, started by extalk.Msg; the
 * caller of npcBalloonRelease tests active). The text step of the balloon starts at +0x10. */
typedef struct NpcBalloon {
    s32 active; /* +0x00: 1 while the slot is live */
    unsigned char unk_04[0xC];
    s32 tagFlags; /* +0x10: start of the balloon text step; bit 0 is tested by the caller; stepStateResetToPending sets
                     0x800 */
    s32 tagRef;   /* +0x14: cleared by stepStateResetToPending */
    unsigned char unk_18[0xC0 - 0x18];
    s32 speaker;   /* +0xC0: actor id of the speaker (rgDispModelGetActorId) */
    f32 hearRange; /* +0xC4: hearing range, 5.0 by default */
    f32 scale;     /* +0xC8: size factor, 1.0 by default */
    f32 sideAngle; /* +0xCC: side angle of the balloon, 1000.0f until chosen on the first frame */
} NpcBalloon;

s32 x3_rgDispModelGetActorId(void);

/* Starts a balloon slot for a speaker: stores the speaker actor id, marks the slot active, sets hearing range 5.0, size
 * factor 1.0 and the 1000.0 side angle sentinel that npcBalloonUpdate tests. */
void x3_npcBalloonStart(NpcBalloon *balloon, s32 speaker) {
    /* kept: slotAlias keeps the stores through a second pointer (codegen) */
    NpcBalloon **slotAlias;

    balloon->speaker = speaker;
    slotAlias = &balloon;
    (*slotAlias)->active = 1;
    (*slotAlias)->hearRange = 5.0f;
    balloon->scale = 1.0f;
    (*slotAlias)->sideAngle = 1000.0f;
    /* the original call passes speaker; the definition is src/main/tu103.c:64 */
    ((s32 (*)(s32 slotNumber))x3_rgDispModelGetActorId)(speaker);
}

extern void *x3_gCameraSlotPointers[];
f32 x3_xglAtan2(f32 y, f32 x);
void x3_xglProjectPointToScreen(f32 *x, f32 *y, Vector4 *point);
void x3_xglStudioSetActiveCameraMatrices(void);
void x3_xglStudioCameraPlaneOffset(f32 *point, f32 x, f32 y);
void x3_textStepSetPosition(void *state, Vector4 *vec);
void x3_balloonSetRectFromPoint(void *state, Vector4 *vec, f32 *scale);
void x3_textStepUpdateFrame(void *state);
void x3_stepStateFetchOffset(f32 *a, f32 *b, void *state);
void x3_textStepSetSortKey(void *state, f32 scale);
void x3_textStepSetVisibility(void *state, f32 scale);
void x3_vec2Scale(f32 *dst, f32 *src, f32 scale);
f32 x3_xglPointLength(Vector4 *a, Vector4 *b);

/* sum = first + second, four floats, done with VU0 lqc2 loads, vadd.xyzw and an sqc2 store. */
static inline void VuAddVector4(Vector4 *sum, Vector4 *first, Vector4 *second) {
    __asm__ __volatile__("lqc2 $vf20,0(%1)\n lqc2 $vf21,0(%2)\n vadd.xyzw $vf20,$vf20,$vf21\n sqc2 $vf20,0(%0)"
                         :
                         : "r"(sum), "r"(first), "r"(second)
                         : "memory");
}

struct SpeakerRecord;
struct SpeakerPoint;
void x3_speakerHeadPointGet(DoublewordAlignedVector4 *anchorPoint, const struct SpeakerRecord *speakerRecord);
f32 x3_speakerHearingFalloff(f32 falloffRadius, struct SpeakerPoint *originPoint, struct SpeakerPoint *sourcePoint);

/* speakerHearingFalloff is called with a fourth argument (the anchored point) that its three-parameter definition
 * ignores. */
typedef f32 (*EffectFalloffFn)(f32, struct SpeakerPoint *, struct SpeakerPoint *, Vector4 *);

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
    struct SpeakerPoint *playerPoint;
    struct SpeakerRecord *speakerRecord;
    f32 cosAngle;
    f32 sinAngle;
    s32 *effectStepBlock;

    effectStepBlock = &balloon->tagFlags;
    /* the original calls pass a slot number; the definition is src/main/tu103.c:64 */
    playerPoint = (struct SpeakerPoint *)((s32 (*)(s32 slotNumber))x3_rgDispModelGetActorId)(0);
    speakerRecord = (struct SpeakerRecord *)((s32 (*)(s32 slotNumber))x3_rgDispModelGetActorId)(balloon->speaker);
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
    x3_vec2Scale(scaledOffset, (f32 *)&balloon->unk_18[0x20 - 0x18], balloon->scale * 0.016666668f);
    x3_vec2Scale(halfScaledOffset, scaledOffset, 0.5f);
    x3_xglStudioCameraPlaneOffset(&offsetVector, (halfScaledOffset[0] * cosAngle) - halfScaledOffset[0],
                               scaledOffset[1] + 0.25f);
    VuAddVector4(&offsetVector, &anchoredPos, &offsetVector);
    x3_balloonSetRectFromPoint(effectStepBlock, &offsetVector, scaledOffset);
    x3_stepStateFetchOffset(&stepRatio, &stepSpeed, effectStepBlock);
    stepSpeed = stepSpeed * (balloon->scale * 1.25f);
    stepRatio = ((((f32 *)effectStepBlock)[11]) - (((f32 *)effectStepBlock)[9])) / (stepSpeed * 16.0f);
    if (stepRatio > 1.0f) {
        stepRatio = 1.0f / stepRatio;
        x3_vec2Scale(scaledOffset, scaledOffset, stepRatio);
        x3_vec2Scale(halfScaledOffset, scaledOffset, 0.5f);
        x3_xglStudioCameraPlaneOffset(&offsetVector, (halfScaledOffset[0] * cosAngle) - halfScaledOffset[0],
                                   scaledOffset[1] + (stepRatio * 0.25f));
        VuAddVector4(&offsetVector, &anchoredPos, &offsetVector);
        x3_balloonSetRectFromPoint(effectStepBlock, &offsetVector, scaledOffset);
    }
    falloffStrength = ((EffectFalloffFn)x3_speakerHearingFalloff)(balloon->hearRange, playerPoint,
                                                               (struct SpeakerPoint *)speakerRecord, &anchoredPos);
    x3_textStepSetVisibility(effectStepBlock, falloffStrength);
    cameraDistance = x3_xglPointLength((Vector4 *)&slotWorldPos, x3_gCameraSlotPointers[0]);
    x3_textStepSetSortKey(effectStepBlock, cameraDistance);
    x3_textStepUpdateFrame(effectStepBlock);
}

s32 x3_stepStateResetToPending(void *);

/* Releases a balloon slot: resets its step block (stepStateResetToPending) and clears the whole slot. */
void x3_npcBalloonRelease(NpcBalloon *balloon) {
    x3_stepStateResetToPending(&balloon->tagFlags);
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

typedef struct SpeakerRecord {
    unsigned char unk_00[0x10];
    Vector4 pos;
    DoublewordAlignedVector4 saved;
} SpeakerRecord;

/* Head point of a speaker: its saved point plus 0.95 of the height of its extent (pos.y). */
void x3_speakerHeadPointGet(DoublewordAlignedVector4 *anchorPoint, const SpeakerRecord *speakerRecord) {
    *anchorPoint = speakerRecord->saved;
    anchorPoint->y += speakerRecord->pos.y * 0.95f;
}

typedef struct SpeakerPoint {
    unsigned char unk_00[0x20];
    Vector4 pos;
    unsigned char unk_30[0x68];
    f32 strength;
} SpeakerPoint;

/* Visibility strength of the speaker sourcePoint for the player originPoint: zero beyond falloffRadius, linear fade
 * over the 1.5 units inside it. */
f32 x3_speakerHearingFalloff(f32 falloffRadius, SpeakerPoint *originPoint, SpeakerPoint *sourcePoint) {
    f32 pointStrength;
    f32 pointDistance;

    pointStrength = sourcePoint->strength;
    pointDistance = x3_xglPointLength(&originPoint->pos, &sourcePoint->pos);
    if (falloffRadius < pointDistance) {
        return 0.0f;
    }
    if ((falloffRadius - 1.5f) <= pointDistance) {
        pointStrength = pointStrength * (-(pointDistance - falloffRadius) / 1.5f);
    }
    return pointStrength;
}