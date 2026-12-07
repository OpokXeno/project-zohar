#include "common.h"

typedef int s32;

typedef signed char s8;

typedef unsigned char u8;

/* The xgl camera fields this file touches (the full struct is in main/xgl_2.h). */
struct XglCamera {
    unsigned int active;
    unsigned int cameraState;
};

/* battleMode values, set by battleEnterModeZero, battleEnterModeOne and battleEnterModeTwo. */
enum { BATTLE_MODE_ZERO, BATTLE_MODE_ONE, BATTLE_MODE_TWO };

/* Battle mode block at 0x3E0170: the mode byte, the two actor slots of the shot, the camera phase bytes and the suspend
 * byte. */
typedef struct BattleModeState {
    s8 battleMode; /* +0x00: BATTLE_MODE_ZERO, BATTLE_MODE_ONE or BATTLE_MODE_TWO (set by battleEnterModeZero/One/Two)
                    */
    s8 firstActorSlot;  /* +0x01 */
    s8 secondActorSlot; /* +0x02 */
    u8 nextSyncMode;    /* +0x03 (gBattlePhase): copied to syncMode before cameraSyncMove */
    u8 syncMode;        /* +0x04 (gBattleSyncMode) */
    s8 suspended;       /* +0x05: nonzero skips the battle update */
    u8 unk_06[10];
} BattleModeState;

extern BattleModeState x3_gBattleModeActors;
extern s8 gBattlePhase[];
extern s8 gBattleSyncMode[];
static s8 gBattleRecord[0xA0];
extern s32 x3_gCameraSlotPointers[];

typedef struct BattleProbeRecord {
    float distance; /* +0x00 */
    s32 unk04;
    s32 *actorRef; /* +0x08 */
    s32 unk0C;
} BattleProbeRecord;

void x3_unitMotionResultGet(BattleProbeRecord *probe, s32 actor);
s32 x3_roboCurrentMotionActorGet(s32 actor);

/* Returns the motion actor of an actor slot: mode 0 reads it from the probe record that unitMotionResultGet
 * (unitMotionResultGet of the overlay) fills, mode 1 asks the E.S. code (roboCurrentMotionActorGet); 0 in any other
 * mode. Called by the battle actor code. */
s32 x3_battleSlotMotionActorGet(s32 actor) {
    BattleProbeRecord probe;

    if (x3_gBattleModeActors.battleMode == BATTLE_MODE_ZERO) {
        x3_unitMotionResultGet(&probe, actor);
        if (probe.actorRef != 0 && *probe.actorRef != 0) {
            return *probe.actorRef;
        }
        return 0;
    }
    if (x3_gBattleModeActors.battleMode == BATTLE_MODE_ONE) {
        return x3_roboCurrentMotionActorGet(actor);
    }
    return 0;
}

s32 x3_sefReadProbePoint(s32, s32, s32, s32);

/* Reads the probe point of actor at pose into outMatrix through sefReadProbePoint; returns whether it returned nonzero.
 */
s32 x3_battleActorMatrixLoad(s32 outMatrix, s32 actor, s32 pose) {
    return x3_sefReadProbePoint(actor, pose, outMatrix, 1) != 0;
}

void x3_roboCurrentPercentRatio(s32 actor, float *distance, float *height);

/* Returns the radius of an actor slot: mode 0 takes the size of the probe record (unitMotionResultGet), mode 1 the
 * distance from roboCurrentPercentRatio (E.S. code); 0.5 in any other mode. actorSlotLoad stores it as the slot radius.
 */
float x3_battleSlotRadiusGet(s32 actor) {
    BattleProbeRecord probe;
    float distance;
    float height;

    if (x3_gBattleModeActors.battleMode == BATTLE_MODE_ZERO) {
        x3_unitMotionResultGet(&probe, actor);
        return probe.distance;
    }
    if (x3_gBattleModeActors.battleMode == BATTLE_MODE_ONE) {
        x3_roboCurrentPercentRatio(actor, &distance, &height);
        return distance;
    }
    return 0.5f;
}

s32 x3_unitMotionFlagBitsGet();

/* Probe of the slot level: unitMotionFlagBitsGet() in battle mode 0, else 0. actorSlotLoad stores it as the slot level.
 */
s32 x3_battleSlotLevelGet(void) {
    if (x3_gBattleModeActors.battleMode == BATTLE_MODE_ZERO) {
        return x3_unitMotionFlagBitsGet();
    }
    return 0;
}

s32 x3_roboCurrentBattleKeyGet();

/* Probe of the slot extent: roboCurrentBattleKeyGet(actorSlotIndex, 1) in battle mode 1 (E.S. battle), else 0.
 * actorSlotLoad stores it as the slot extent. */
s32 x3_battleSlotExtentGet(s32 actorSlotIndex) {
    if (x3_gBattleModeActors.battleMode == BATTLE_MODE_ONE) {
        return x3_roboCurrentBattleKeyGet(actorSlotIndex, 1);
    }
    return 0;
}

void x3_battleResetState(void);

/* Clears the first six bytes of the mode block and the battle record, sets BATTLE_MODE_ZERO and resets the battle
 * state. */
void x3_battleEnterModeZero(void) {
    memset(&x3_gBattleModeActors, 0, 6);
    memset(gBattleRecord, 0, 0xA0);
    x3_gBattleModeActors.battleMode = BATTLE_MODE_ZERO;
    x3_battleResetState();
}

/* Clears the first six bytes of the mode block and the battle record, sets BATTLE_MODE_ONE and resets the battle state.
 */
void x3_battleEnterModeOne(void) {
    memset(&x3_gBattleModeActors, 0, 6);
    memset(gBattleRecord, 0, 0xA0);
    x3_gBattleModeActors.battleMode = BATTLE_MODE_ONE;
    x3_battleResetState();
}

/* Clears the first six bytes of the mode block and the battle record, sets BATTLE_MODE_TWO and resets the battle state.
 */
void x3_battleEnterModeTwo(void) {
    memset(&x3_gBattleModeActors, 0, 6);
    memset(gBattleRecord, 0, 0xA0);
    x3_gBattleModeActors.battleMode = BATTLE_MODE_TWO;
    x3_battleResetState();
}

s32 x3_battleCamShotControlReset();
s32 x3_actorSlotsInit();
s32 x3_battleCameraRecordReset();
s32 x3_battleRecordReset();
s32 x3_camShotStateReset();
s32 x3_cameraSlotsSelect();
s32 x3_cameraPendingClear();
s32 x3_cameraWaveSlotsClear();
s32 x3_cameraForgetLookAtActor();
struct XglCamera *x3_xglStudioGetCamera2(s32);

/* Common reset of the battle camera state (shot control, camera slots, tables and pending values, shot state, actor
 * slots), called by battleEnterModeZero, battleEnterModeOne and battleEnterModeTwo. */
void x3_battleResetState(void) {
    gBattleSyncMode[0] = -1;
    x3_xglStudioGetCamera2(0)->cameraState = 4;
    x3_cameraSlotsSelect();
    x3_battleCamShotControlReset();
    x3_battleCameraRecordReset();
    x3_cameraWaveSlotsClear();
    x3_cameraForgetLookAtActor();
    x3_cameraPendingClear();
    x3_battleRecordReset();
    x3_camShotStateReset();
    x3_actorSlotsInit();
}

s32 x3_cameraPendingRestore();
s32 x3_actorSlotsLoadAll();
s32 x3_camShotResume();
s32 x3_camShotUpdate();
void x3_battlePhaseDispatch(void);
void x3_cameraWaveSlotsUpdate(void);
s32 x3_cameraSyncMove();

/* Per-frame update of the battle camera: does nothing while the block is suspended. Otherwise it selects the camera
 * slots, restores the pending values, loads the actor slots, runs the shot commands and their points, dispatches the
 * camera phase, updates the camera slots and copies nextSyncMode to syncMode before cameraSyncMove. */
void x3_battleCameraUpdate(void) {
    if (x3_gBattleModeActors.suspended != 0) {
        return;
    }
    x3_cameraSlotsSelect();
    x3_cameraPendingRestore();
    x3_actorSlotsLoadAll();
    x3_camShotResume();
    x3_camShotUpdate();
    x3_battlePhaseDispatch();
    x3_cameraWaveSlotsUpdate();
    x3_gBattleModeActors.syncMode = x3_gBattleModeActors.nextSyncMode;
    x3_cameraSyncMove();
}

/* Stores isPending in the mode block byte at +0x05 (suspended): nonzero makes battleCameraUpdate skip the camera
 * update, i.e. the camera director stops. This is not an event flag. */
void x3_battleCameraSuspend(s8 isPending) {
    gBattleSyncMode[1] = isPending;
}

void x3_actorSlotsClearFlags();

/* Clears the loaded bits of the actor slots (actorSlotsClearFlags). */
void x3_battleActorSlotsClearFlags(void) {
    x3_actorSlotsClearFlags();
}

void x3_actorSlotsSetReady();
void x3_camShotSuspend();
void x3_camShotReset();

/* Stores the camera phase in the next-sync-mode byte (+0x03) and marks the actor slots ready. Phase 1 also suspends
 * shot submissions and resets the shot. */
void x3_battleCameraSetPhase(s32 nextBattlePhase) {
    gBattlePhase[0] = nextBattlePhase;
    x3_actorSlotsSetReady();
    if (nextBattlePhase != 1) {
        return;
    }
    x3_camShotSuspend();
    x3_camShotReset();
}

/* Stores the two battle actor slots in the mode block (+0x01 and +0x02). */
void x3_battleSetActorSlots(s8 firstActorSlot, s8 secondActorSlot) {
    x3_gBattleModeActors.firstActorSlot = firstActorSlot;
    x3_gBattleModeActors.secondActorSlot = secondActorSlot;
}

/* Returns the 0xA0-byte battle record gBattleRecord. */
void *x3_battleGetRecord(void) {
    return gBattleRecord;
}

s32 x3_cameraTracksUpdate();
void x3_cameraAnimUpdate(struct CameraAnim *anim);
void x3_battleCameraFramingUpdate(struct TiRingSource *ringSource);

/* Dispatches the camera phase byte gBattlePhase[0]: phases 1 and 2 run cameraTracksUpdate, phase 3 runs
 * cameraAnimUpdate on gBattleRecord and phase 4 runs battleCameraFramingUpdate (its result is unused). */
void x3_battlePhaseDispatch(void) {
    switch (gBattlePhase[0]) {
    case 1:
    case 2: x3_cameraTracksUpdate(); break;
    case 3:
        /* kept: gBattleRecord is viewed as the CameraAnim that cameraAnimUpdate takes (tu265.c). */
        x3_cameraAnimUpdate((struct CameraAnim *)gBattleRecord);
        break;
    case 4:
        /* kept: battleCameraFramingUpdate is called through an s32-returning pointer and its result is tested. */
        if (((s32 (*)(s8 *battleRecord))x3_battleCameraFramingUpdate)(gBattleRecord) != 0) {
            /* the finished step has no handler here (a compiled-out report) */
        }
        break;
    }
}

s32 x3_xglMatrixStackSetCameraView(s32, s32);

/* Builds the camera view matrix: xglMatrixStackSetCameraView saves it from gCameraSlotPointers[0] (offset) and [1]
 * (angles). */
void x3_battleCameraViewBuild(void) {
    x3_xglMatrixStackSetCameraView(x3_gCameraSlotPointers[0], x3_gCameraSlotPointers[1]);
}

BattleModeState x3_gBattleModeActors = {0};
