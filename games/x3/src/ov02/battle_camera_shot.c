/*
 * The battle camera shot director of the E.S. battle: the current shot mode and its two E.S. (gBattleArmedTrigger), the
 * reset of camera 0, the per-frame update that plays the shot, and the outcome code of the current attack.
 */
#include "common.h"
#include "shared.h"
#include "main/xgl_2.h"
#include "main/xgl_camera.h"
#include "ov02/robo_attackseq.h"
#include "ov02/battle_data_records.h"
#include "main/runtime.h"

typedef int s32;

typedef struct BattleCameraShot {
    AlignedVector4 vectors[4]; /* +0x00: copies of gDefaultSpringOffset after arming is reset */
    float unk_40;              /* +0x40: 0 after a reset */
    float unk_44;              /* +0x44: 0 after a reset */
    s32 firstActorTblIndex;    /* +0x48: -1 after a reset */
    s32 secondActorTblIndex;   /* +0x4C: -1 after a reset */
    s32 shotMode;
    s32 debugCameraActive;
    unsigned char unk_58[0x60 - 0x58]; /* the reset clears 0x60 bytes */
} BattleCameraShot;

static BattleCameraShot gBattleArmedTrigger;
/* Cleared by battleCameraShotReset; when non-zero, battleCameraShotDebugPoll calls debugCameraUpdate and marks the
 * debug camera active (battleCameraShotUpdate then skips one update step). */
extern s32 gBattleCameraShotDebugRequest;
void x3_battleEnterModeOne(void);
void x3_debugCameraUpdate(void);

/* The kind of the current E.S. attack (reported by the damageKind native): 0 a weapon attack without a combination or a
 * weapon technique, 1 another special attack, 2 or 3 a weapon attack with a combination of one or two rounds, -1 an
 * item or no attack. */
s32 x3_roboAttackSeqKindGet(void) {
    RoboAttackSeq *attackSeq;
    s32 resultCode;

    attackSeq = x3_roboAttackSeqGetState();
    resultCode = -1;
    switch (attackSeq->unk_1C) {
    case 0:
    case 1:
        if (attackSeq->combinationState == 2) {
            if (attackSeq->combinationAttackersGranted == 1) {
                resultCode = 2;
            } else if (attackSeq->combinationAttackersGranted == 2) {
                resultCode = 3;
            }
        } else {
            resultCode = 0;
        }
        break;
    case 2:
        if (attackSeq->tech != 0 && attackSeq->tech->kind == 0) {
            resultCode = 0;
        } else {
            resultCode = 1;
        }
        break;
    }
    return resultCode;
}

/* Field of view of camera 0 while the shot state is reset: 50 degrees in radians. */
#define BATTLE_CAMERA_SHOT_FOV 0.8726647f

/* Clears the camera shot state and gBattleCameraShotDebugRequest, places camera 0 (state 4), enters battle mode one and
 * sets the trigger's four vectors, two floats and two ids to their start values. */
void x3_battleCameraShotReset(void) {
    struct XglCamera *camera;

    gBattleCameraShotDebugRequest = 0;
    memset(&gBattleArmedTrigger, 0, sizeof(gBattleArmedTrigger));
    camera = x3_xglStudioGetCamera2(0);
    camera->cameraState = 4;
    camera->travel.rotation.x = 0.0f;
    camera->travel.rotation.y = 0.0f;
    camera->travel.rotation.z = 0.0f;
    camera->travel.position.x = 0.0f;
    camera->travel.position.y = 2.0f;
    camera->travel.position.z = 6.0f;
    camera->travel.fov = BATTLE_CAMERA_SHOT_FOV;
    x3_battleEnterModeOne();
    /* kept: last vector first decides the emitted order. */
    gBattleArmedTrigger.vectors[3] = x3_gDefaultSpringOffset;
    gBattleArmedTrigger.vectors[2] = x3_gDefaultSpringOffset;
    gBattleArmedTrigger.vectors[1] = x3_gDefaultSpringOffset;
    gBattleArmedTrigger.vectors[0] = x3_gDefaultSpringOffset;
    /* kept: the chained assignment decides the emitted order. */
    gBattleArmedTrigger.unk_40 = gBattleArmedTrigger.unk_44 = 0.0f;
    gBattleArmedTrigger.firstActorTblIndex = gBattleArmedTrigger.secondActorTblIndex = -1;
}

/* Debug camera hook: when gBattleCameraShotDebugRequest is set, runs debugCameraUpdate and marks the debug camera
 * active. */
void x3_battleCameraShotDebugPoll(void) {
    /* kept: the local pointer forms the address before the test (direct member access changes the emitted order). */
    BattleCameraShot *trigger = &gBattleArmedTrigger;

    if (gBattleCameraShotDebugRequest != 0) {
        x3_debugCameraUpdate();
        trigger->debugCameraActive = 1;
    }
}

void x3_battleCameraUpdate();

/* Per-frame update of the camera shot: when the debug camera was active it is cleared and the frame is skipped;
 * otherwise a shot with a mode runs one battle update step (the camera director). */
void x3_battleCameraShotUpdate(void) {
    s32 hasShotMode;

    if (gBattleArmedTrigger.debugCameraActive != 0) {
        gBattleArmedTrigger.debugCameraActive = 0;
    } else {
        hasShotMode = gBattleArmedTrigger.shotMode != 0;
        /* kept: the do/while(0) keeps the call out of tail position; plain if/else changes the frame. */
        do {
            if (hasShotMode) {
                x3_battleCameraUpdate();
            }
        } while (0);
    }
}

s32 x3_roboUnitTblIndexFind(BattleActor *actor);
s32 x3_camShotSubmitScaled(void);
s32 x3_camShotSetupPair(s32 a, s32 b);
s32 x3_camShotSubmitRandomR70(s32 a);
s32 x3_camShotSubmitRandomR80(s32 a);
s32 x3_camShotPlayRandomLine(s32 a, s32 b);
s32 x3_camShotSubmitRandomClearA(s32 a, s32 b);
s32 x3_camShotSubmitModeShot(void);
s32 x3_camShotSubmitFixedClearA(s32 a, s32 b);
s32 x3_camShotSubmitFixedSetB(s32 a, s32 b);
s32 x3_camShotSubmitRandomClearB(s32 a, s32 b);
s32 x3_camShotSubmitRandomSetC(s32 a, s32 b);
s32 x3_camShotSubmitSelectedActors(void);
s32 x3_camShotSubmitModeAndMark(s32 a);
s32 x3_camShotSubmitValueList(s32 a);
s32 x3_camShotSubmitDefault(void);
s32 x3_camShotSubmitListA(s32 a);
s32 x3_camShotSubmitListB(s32 a);
s32 x3_camShotSubmitListC(s32 a);
s32 x3_camShotSubmitListD(s32 a);
s32 x3_camShotSubmitListE(s32 a);
s32 x3_camShotSubmitListF(s32 a);

/* Selects the camera shot of an E.S. step: stores the shot mode and the table indices of the two battle actors in
 * gBattleArmedTrigger, then starts the shot (text function) that the mode selects. */
void x3_battleCameraShotSet(s32 armMode, BattleActor *firstActor, BattleActor *secondActor) {
    BattleCameraShot *trigger = &gBattleArmedTrigger;

    trigger->firstActorTblIndex = x3_roboUnitTblIndexFind(firstActor);
    trigger->secondActorTblIndex = x3_roboUnitTblIndexFind(secondActor);
    trigger->shotMode = armMode;
    switch (armMode) {
    case 1: x3_camShotSetupPair(trigger->firstActorTblIndex, trigger->secondActorTblIndex); return;
    case 2: x3_camShotPlayRandomLine(trigger->firstActorTblIndex, trigger->secondActorTblIndex); return;
    case 3: x3_camShotPlayRandomLine(trigger->firstActorTblIndex, trigger->secondActorTblIndex); return;
    case 4: x3_camShotSubmitRandomClearA(trigger->firstActorTblIndex, trigger->secondActorTblIndex); return;
    case 5: x3_camShotSubmitRandomSetC(trigger->firstActorTblIndex, trigger->secondActorTblIndex); return;
    case 6: x3_camShotSubmitRandomClearB(trigger->firstActorTblIndex, trigger->secondActorTblIndex); return;
    case 7: x3_camShotSubmitModeShot(); return;
    case 8: x3_camShotSubmitSelectedActors(); return;
    case 9: x3_camShotSubmitModeShot(); return;
    case 10:
        x3_camShotPlayRandomLine(trigger->firstActorTblIndex, trigger->secondActorTblIndex);
        x3_camShotSubmitModeShot();
        return;
    case 11: x3_camShotSubmitModeAndMark(trigger->firstActorTblIndex); return;
    case 12: x3_camShotSubmitFixedClearA(trigger->firstActorTblIndex, trigger->secondActorTblIndex); return;
    case 13: x3_camShotSubmitFixedSetB(trigger->firstActorTblIndex, trigger->secondActorTblIndex); return;
    case 14: x3_camShotSubmitRandomR70(trigger->firstActorTblIndex); return;
    case 15: x3_camShotSubmitRandomR70(trigger->firstActorTblIndex); return;
    case 16: x3_camShotSubmitRandomR70(trigger->firstActorTblIndex); return;
    case 17: x3_camShotSubmitValueList(trigger->firstActorTblIndex); return;
    case 18: x3_camShotSubmitDefault(); return;
    case 19: x3_camShotSubmitListA(trigger->firstActorTblIndex); return;
    case 20: x3_camShotSubmitListB(trigger->secondActorTblIndex); return;
    case 21: x3_camShotSubmitListC(trigger->secondActorTblIndex); return;
    case 22: x3_camShotSubmitRandomR80(trigger->firstActorTblIndex); return;
    case 23: x3_camShotSubmitRandomR70(trigger->firstActorTblIndex); return;
    case 24: x3_camShotSubmitScaled(); return;
    case 25: x3_camShotSubmitListD(trigger->firstActorTblIndex); return;
    case 26: x3_camShotSubmitListE(trigger->firstActorTblIndex); return;
    case 27: x3_camShotSubmitListF(trigger->firstActorTblIndex); break;
    }
}
