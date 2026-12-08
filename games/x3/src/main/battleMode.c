#include "common.h"
#include "vu0_macro.h"
#include "main/xenoActor.h"
#include "main/xgl_2.h"
#include "main/cameraShared.h"
#include "main/battleCamShotShared.h"
#include "main/battleActorSlots.h"
#include "main/battleCamShot.h"
#include "main/cameraModule.h"
#include "main/game_camera.h"
#include "main/cameraTrack.h"
#include "x3_freecam.h"
void x3_battleRecordReset(void);
void x3_camShotStateReset(void);
void x3_camShotUpdate(void);
void x3_cameraForgetLookAtActor(void);
void x3_cameraWaveSlotsClear(void);

typedef int s32;
typedef float f32;

typedef signed char s8;

typedef unsigned char u8;

/* battleMode values, set by battleEnterModeZero, battleEnterModeOne and battleEnterModeTwo. */
enum { BATTLE_MODE_ZERO, BATTLE_MODE_ONE, BATTLE_MODE_TWO };

/* The battle mode block (BattleModeBlock) and the battle camera record (BattleCameraRecord) are the shared types of the
 * battle camera director. The original reached the phase byte as gBattlePhase and the sync byte and the suspend byte as
 * gBattleSyncMode[0] and [1], which are fields of the block here. */
BattleModeBlock x3_gBattleModeActors = {0};
static BattleCameraRecord gBattleRecord;
struct CameraAnim;
struct TiRingSource;

/* The record the unit code fills. For the port actorRef is a real pointer to the slot that holds the motion actor, so the
 * record is no longer 16 bytes. Only this file and the filler of the record use the layout. */
typedef struct BattleProbeRecord {
    float distance; /* +0x00 */
    s32 unk04;
    XenoActor **actorRef; /* the slot of the motion actor */
    s32 unk0C;
} BattleProbeRecord;

void x3_unitMotionResultGet(BattleProbeRecord *probe, s32 actorSlotIndex);
XenoActor *x3_roboCurrentMotionActorGet(s32 actorSlotIndex);

/* Returns the motion actor of an actor slot: mode 0 reads it from the probe record that unitMotionResultGet
 * (unitMotionResultGet of the overlay) fills, mode 1 asks the E.S. code (roboCurrentMotionActorGet); 0 in any other
 * mode. Called by the battle actor code. */
XenoActor *x3_battleSlotMotionActorGet(s32 actor) {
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

s32 x3_sefReadProbePoint(XenoActor *actor, s32 pose, AlignedVector4 *out, s32 useCameraView);

/* Reads the probe point of actor at pose into outMatrix through sefReadProbePoint; returns whether it returned nonzero.
 * The original declared only the first parameter at the call in actorSlotClampVector and the actor and pose reached
 * this function in the argument registers of the caller. The port passes them. */
s32 x3_battleActorMatrixLoad(AlignedVector4 *outMatrix, XenoActor *actor, s32 pose) {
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

s32 x3_unitMotionFlagBitsGet(s32 actorSlotIndex);

/* Probe of the slot level: unitMotionFlagBitsGet() in battle mode 0, else 0. actorSlotLoad stores it as the slot level.
 */
s32 x3_battleSlotLevelGet(s32 actorSlotIndex) {
    if (x3_gBattleModeActors.battleMode == BATTLE_MODE_ZERO) {
        return x3_unitMotionFlagBitsGet(actorSlotIndex);
    }
    return 0;
}

s32 x3_roboCurrentBattleKeyGet(s32 actorSlotIndex);

/* Probe of the slot extent: roboCurrentBattleKeyGet(actorSlotIndex) in battle mode 1 (E.S. battle), else 0.
 * actorSlotLoad stores it as the slot extent. */
s32 x3_battleSlotExtentGet(s32 actorSlotIndex) {
    if (x3_gBattleModeActors.battleMode == BATTLE_MODE_ONE) {
        return x3_roboCurrentBattleKeyGet(actorSlotIndex);
    }
    return 0;
}

void x3_battleResetState(void);

/* Clears the first six bytes of the mode block and the battle record, sets BATTLE_MODE_ZERO and resets the battle
 * state. */
void x3_battleEnterModeZero(void) {
    memset(&x3_gBattleModeActors, 0, 6);
    memset(&gBattleRecord, 0, sizeof(gBattleRecord));
    x3_gBattleModeActors.battleMode = BATTLE_MODE_ZERO;
    x3_battleResetState();
}

/* Clears the first six bytes of the mode block and the battle record, sets BATTLE_MODE_ONE and resets the battle state.
 */
void x3_battleEnterModeOne(void) {
    memset(&x3_gBattleModeActors, 0, 6);
    memset(&gBattleRecord, 0, sizeof(gBattleRecord));
    x3_gBattleModeActors.battleMode = BATTLE_MODE_ONE;
    x3_battleResetState();
}

/* Clears the first six bytes of the mode block and the battle record, sets BATTLE_MODE_TWO and resets the battle state.
 */
void x3_battleEnterModeTwo(void) {
    memset(&x3_gBattleModeActors, 0, 6);
    memset(&gBattleRecord, 0, sizeof(gBattleRecord));
    x3_gBattleModeActors.battleMode = BATTLE_MODE_TWO;
    x3_battleResetState();
}

struct XglCamera *x3_xglStudioGetCamera2(s32);

/* Common reset of the battle camera state (shot control, camera slots, tables and pending values, shot state, actor
 * slots), called by battleEnterModeZero, battleEnterModeOne and battleEnterModeTwo. */
void x3_battleResetState(void) {
    x3_gBattleModeActors.syncMode = -1;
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

void x3_battlePhaseDispatch(void);
void x3_cameraWaveSlotsUpdate(void);

/* Per-frame update of the battle camera: does nothing while the block is suspended. Otherwise it selects the camera
 * slots, restores the pending values, loads the actor slots, runs the shot commands and their points, dispatches the
 * camera phase, updates the camera slots and copies nextSyncMode to syncMode before cameraSyncMove. */
void x3_battleCameraUpdate(void) {
    /* PORT: the game's camera code reads its own pose, not the free camera's. */
    x3_freecam_restore();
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
    x3_gBattleModeActors.suspended = isPending;
}


/* Clears the loaded bits of the actor slots (actorSlotsClearFlags). */
void x3_battleActorSlotsClearFlags(void) {
    x3_actorSlotsClearFlags();
}


/* Stores the camera phase in the next-sync-mode byte (+0x03) and marks the actor slots ready. Phase 1 also suspends
 * shot submissions and resets the shot. */
void x3_battleCameraSetPhase(s32 nextBattlePhase) {
    x3_gBattleModeActors.nextSyncMode = nextBattlePhase;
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
    return &gBattleRecord;
}

void x3_cameraAnimUpdate(struct CameraAnim *anim);
void x3_battleCameraFramingUpdate(struct TiRingSource *ringSource);

/* Dispatches the camera phase byte gBattlePhase[0]: phases 1 and 2 run cameraTracksUpdate, phase 3 runs
 * cameraAnimUpdate on gBattleRecord and phase 4 runs battleCameraFramingUpdate (its result is unused). */
void x3_battlePhaseDispatch(void) {
    switch (x3_gBattleModeActors.nextSyncMode) {
    case 1:
    case 2: x3_cameraTracksUpdate(); break;
    case 3:
        /* kept: gBattleRecord is viewed as the CameraAnim that cameraAnimUpdate takes (tu265.c). */
        x3_cameraAnimUpdate((struct CameraAnim *)&gBattleRecord);
        break;
    case 4:
        /* the original tests the result of battleCameraFramingUpdate and has no handler for the finished step */
        x3_battleCameraFramingUpdate((struct TiRingSource *)&gBattleRecord);
        break;
    }
}

void x3_xglMatrixStackSetCameraView(const Vector4 *position, const Vector4 *angles);

/* Builds the camera view matrix: xglMatrixStackSetCameraView saves it from gCameraSlotPointers[0] (offset) and [1]
 * (angles). */
void x3_battleCameraViewBuild(void) {
    x3_xglMatrixStackSetCameraView(x3_gCameraSlotPointers.position, x3_gCameraSlotPointers.angles);
}

