#include "common.h"
#include "main/battleCamShot.h"
#include "shared.h"

/* Battle camera director of the main executable: the camera shots (a command stream and a name each), the lists they
   are picked from at random, and the submitters that start them for one or two actor slots. */

void x3_cameraViewFitProjectPoint(char *dst, const char *src);
int x3_xglVectorMulMat(char *destination, const char *format, ...);
static char gCameraViewBuffer[64];
void x3_xglMatrixStackUnit(void);
void x3_xglMatrixStackRotX(f32 angle);
void x3_xglMatrixStackRotY(f32 angle);
void x3_xglMatrixStackTrans(DoublewordAlignedVector4 *translation);
void x3_xglMatrixStackSave(f32 *matrix);

/* Builds the camera view matrix (identity, rotate by -angles[0] about X and -angles[1] about Y, translate by -offset)
   and saves its 16 floats into gCameraViewBuffer, a 64-byte static that is really the camera view buffer
   (xglVectorMulMat below also takes it as its "format"). */
void x3_xglMatrixStackSetCameraView(Vector4 *cameraPosition, f32 *angles) {
    DoublewordAlignedVector4 translation = {-cameraPosition->x, -cameraPosition->y, -cameraPosition->z, 1.0f};

    x3_xglMatrixStackUnit();
    x3_xglMatrixStackRotX(-angles[0]);
    x3_xglMatrixStackRotY(-angles[1]);
    x3_xglMatrixStackTrans(&translation);
    x3_xglMatrixStackSave((f32 *)gCameraViewBuffer);
}

/* Calls xglVectorMulMat(outProjected, gCameraViewBuffer, name). The declaration above is printf-like and unproven;
 * nothing here is text. */
void x3_cameraViewFitProjectPoint(char *outProjected, const char *name) {
    x3_xglVectorMulMat(outProjected, gCameraViewBuffer, name);
}

extern unsigned char x3_gBattleCamShotControlStorage[];

typedef int s32;


/* Clears the 0x50-byte camera shot control block. */
void x3_battleCamShotControlReset(void) {
    memset(x3_gBattleCamShotControlStorage, 0, 0x50);
}

/* One camera shot: its command stream (floats) and its name ("c03", "r80", ...). */
typedef struct CamShotEntry {
    f32 *shotStream;
    const char *shotName;
} CamShotEntry;

/* Camera shot control block at gBattleCamShotControlStorage (gBattleCamShotControl): the current shot, its command
 * cursor and the random pick state; tu239 views the same block. */
typedef struct BattleCamShotControl {
    u8 shotFlags; /* 0x00: bit 0x2 suspends shot submissions; bit 0x1 is tu239's */
    unsigned char unk_01[0x1];
    s16 waitFrames;       /* 0x02: cleared by camShotSet, counted by the wait command */
    s32 lastModeLineId;   /* 0x04: last shot picked by the mode submitter */
    s32 lastLineId;       /* 0x08: shot picked by the last submission (tu239) */
    void *queue;          /* 0x0C: the shot list last submitted */
    f32 *currentShot;     /* 0x10: stream of the running shot */
    f32 *shotCursor;      /* 0x14: command cursor, starts at the stream and is advanced by camShotRunCommands
                             (camShotRefreshActorModes copies currentShot here) */
    const char *shotName; /* 0x18: name of the running shot, the empty shot after camShotReset */
} BattleCamShotControl;

/* shotFlags bit 0x2: shot submissions are suspended. */
#define CAM_SHOT_SUSPENDED 0x2

/* Table at gBattleModeActors: bytes 1 and 2 select the two actors that camShotRefreshActorModes refreshes. */
typedef struct CamShotActorTable {
    u8 unk_00;
    u8 actorIndexA; /* +0x01 */
    u8 actorIndexB; /* +0x02 */
} CamShotActorTable;

/* Actor view: the mode word at +0x4F4 that XenoActorSetMode takes (xenoActor.h names it unmodeled_4f4). */
typedef struct CamShotActor {
    u8 unk_00[0x4F4];
    s16 actorMode; /* +0x4F4 */
} CamShotActor;

extern unsigned char x3_gBattleModeActors[];

#define gBattleCamShotControl (*(BattleCamShotControl *)x3_gBattleCamShotControlStorage)
#define gCamShotActorTable (*(CamShotActorTable *)x3_gBattleModeActors)

/* Runs the pending shot commands, then clears the suspend bit. */
void x3_camShotResume(void) {
    x3_camShotRunCommands();
    gBattleCamShotControl.shotFlags &= ~CAM_SHOT_SUSPENDED;
}

/* Suspends shot submissions by setting the suspend bit. */
void x3_camShotSuspend(void) {
    gBattleCamShotControl.shotFlags |= CAM_SHOT_SUSPENDED;
}

/* Clears the current shot and its cursor and names the shot "No camera". */
void x3_camShotReset(void) {
    gBattleCamShotControl.currentShot = 0;
    gBattleCamShotControl.shotCursor = 0;
    /* JP: カメラ無し
     * EN: No camera (name of the empty shot) */
    gBattleCamShotControl.shotName = "\245\253\245\341\245\351\314\265\244\267";
}

CamShotEntry *x3_camShotPickRandom(CamShotEntry **shotList);
void x3_camShotApplyPicked(CamShotEntry *pickedShot, s32 actorSlotA, s32 actorSlotB);

/* Sets the actor slots, then (unless submissions are suspended) remembers shotList and starts one random shot of it. */
void x3_camShotSubmitRandom(CamShotEntry **shotList, s32 actorSlotA, s32 actorSlotB) {
    extern s32 x3_battleSetActorSlots();
    CamShotEntry *pickedShot;

    x3_battleSetActorSlots(actorSlotA, actorSlotB);
    if (!(gBattleCamShotControl.shotFlags & CAM_SHOT_SUSPENDED)) {
        gBattleCamShotControl.queue = shotList;
        pickedShot = x3_camShotPickRandom(shotList);
        x3_camShotApplyPicked(pickedShot, actorSlotA, actorSlotB);
    }
}

extern s32 x3_battleSetActorSlots(s32, s32);
void x3_camShotSet(f32 *shotStream, const char *shotName);
void x3_cameraViewFitSetMargins(f32, f32);
void x3_cameraTablesClear(void);

/* Sets the actor slots, then (unless submissions are suspended) starts the picked shot, sets the 0.7/0.55 scale and
 * clears the camera tables. */
void x3_camShotApplyPicked(CamShotEntry *pickedShot, s32 actorSlotA, s32 actorSlotB) {
    x3_battleSetActorSlots(actorSlotA, actorSlotB);
    if (gBattleCamShotControl.shotFlags & CAM_SHOT_SUSPENDED) {
        return;
    }
    x3_camShotSet(pickedShot->shotStream, pickedShot->shotName);
    x3_cameraViewFitSetMargins(0.7f, 0.55f);
    x3_cameraTablesClear();
}

/* Enters camera phase 2, makes the shot current (stream, cursor and name) and clears the wait counter. */
void x3_camShotSet(f32 *shotStream, const char *shotName) {
    extern void x3_battleCameraSetPhase();
    x3_battleCameraSetPhase(2);
    gBattleCamShotControl.shotName = shotName;
    gBattleCamShotControl.currentShot = shotStream;
    gBattleCamShotControl.waitFrames = 0;
    gBattleCamShotControl.shotCursor = shotStream;
}

s32 x3_xglSRand();

/* Returns one shot of the null-terminated shotList, chosen by xglSRand modulo the list length. */
CamShotEntry *x3_camShotPickRandom(CamShotEntry **shotList) {
    CamShotEntry **cursor;
    s32 randomRoll;
    s32 candidateCount;

    candidateCount = 0;
    if (shotList[0] != 0) {
        cursor = shotList;
        do {
            cursor += 1;
            candidateCount += 1;
        } while (cursor[0] != 0);
    }
    randomRoll = x3_xglSRand();
    return shotList[randomRoll % candidateCount];
}

s32 x3_XenoActorSetMode();
void *x3_actorSlotGetActor();

/* Copies the current shot to the cursor, then re-applies the mode of the two actors of the shot. */
void x3_camShotRefreshActorModes(void) {
    CamShotActorTable *actorTable = &gCamShotActorTable;
    BattleCamShotControl *shotControl = &gBattleCamShotControl;
    CamShotActor *actorA;
    CamShotActor *actorB;

    shotControl->shotCursor = shotControl->currentShot;
    actorA = x3_actorSlotGetActor(actorTable->actorIndexA);
    if (actorA != 0) {
        x3_XenoActorSetMode(actorA, actorA->actorMode);
    }
    actorB = x3_actorSlotGetActor(actorTable->actorIndexB);
    if (actorB != 0) {
        x3_XenoActorSetMode(actorB, actorB->actorMode);
    }
}

s32 x3_camShotBegin();

/* Shot command 2 (start): one argument, the shot flags, passed to camShotBegin. Returns the next command. */
void *x3_camCmdStart(f32 *cmdArgs) {
    x3_camShotBegin((s32)cmdArgs[0]);
    return cmdArgs + 1;
}

s32 x3_camShotSetLookAt(f32, f32, f32, f32);

/* Shot command 3 (look-at point): blend, x, y, z, passed to camShotSetLookAt. */
void *x3_camCmdLookAt(f32 *cmdArgs) {
    x3_camShotSetLookAt(cmdArgs[0], cmdArgs[1], cmdArgs[2], cmdArgs[3]);
    return cmdArgs + 4;
}

s32 x3_camShotSetEye(f32, f32, f32, f32);

/* Shot command 4 (eye point): blend, x, y, z, passed to camShotSetEye. */
void *x3_camCmdEye(f32 *cmdArgs) {
    x3_camShotSetEye(cmdArgs[0], cmdArgs[1], cmdArgs[2], cmdArgs[3]);
    return cmdArgs + 4;
}

void x3_camShotSetMove(s32, s32);

/* Shot command 5 (move): curve kind and frame count, passed to camShotSetMove. */
void *x3_camCmdMove(f32 *cmdArgs) {
    x3_camShotSetMove((s32)cmdArgs[0], (s32)cmdArgs[1]);
    return cmdArgs + 2;
}

void x3_camShotSetRoll(f32);

/* Shot command 6 (roll): one angle in radians, passed to camShotSetRoll. */
void *x3_camCmdRoll(f32 *cmdArgs) {
    x3_camShotSetRoll(cmdArgs[0]);
    return cmdArgs + 1;
}

/* Shot command 1 (wait): the first call loads the frame count from the argument, later calls count it down. While the
   count is positive the command repeats (returns cmdArgs - 1); at zero the stream moves on. */
void *x3_camCmdWait(f32 *cmdArgs) {
    if (gBattleCamShotControl.waitFrames <= 0) {
        gBattleCamShotControl.waitFrames = (s16)cmdArgs[0];
    } else {
        gBattleCamShotControl.waitFrames = gBattleCamShotControl.waitFrames - 1;
    }
    if (gBattleCamShotControl.waitFrames > 0) {
        return cmdArgs - 1;
    }
    return cmdArgs + 1;
}

void x3_camShotSetupPair(s32 actorSlotA, s32 actorSlotB);
void x3_camShotPlayRandomLine(s32 firstActorSlot, s32 secondActorSlot);
void x3_camShotSubmitRandomClearA(s32 actorSlotA, s32 actorSlotB);
void x3_camShotSubmitModeShot(void);
void x3_camShotSubmitModeAndMark(s32 mode);

/* Resets the shot submitters: each is called once with zero arguments. */
void x3_camShotSubmittersReset(void) {
    x3_camShotSetupPair(0, 0);
    x3_camShotSubmitRandomClearA(0, 0);
    x3_camShotPlayRandomLine(0, 0);
    x3_camShotSubmitModeAndMark(0);
    x3_camShotSubmitModeShot();
}

extern void *(*x3_gBattleCamShotCommandHandlers[8])(f32 *cmdArgs);

/* Runs the shot command stream from the cursor: each code word dispatches through gBattleCamShotCommandHandlers and
   returns the next position, stopping at the end or at a code outside 1 to 6. */
void x3_camShotRunCommands(void) {
    f32 *cmdArgs;
    f32 *nextCmd;

    if (gBattleCamShotControl.shotCursor == 0) {
        return;
    }
    if ((unsigned int)((s32)*gBattleCamShotControl.shotCursor - 1) >= 6) {
        gBattleCamShotControl.shotCursor = 0;
        return;
    }
    /* kept: the goto into the loop body decides the emitted loop shape */
    goto runCommand;
    do {
        nextCmd = 0;
    runCommand:
        cmdArgs = gBattleCamShotControl.shotCursor;
        nextCmd = (*x3_gBattleCamShotCommandHandlers[(s32)*cmdArgs])(cmdArgs + 1);
        gBattleCamShotControl.shotCursor = nextCmd;
        if (nextCmd == 0 || nextCmd == cmdArgs) {
            return;
        }
        if ((unsigned int)((s32)*nextCmd - 1) >= 6) {
            gBattleCamShotControl.shotCursor = 0;
            return;
        }
    } while (1);
}

void *x3_battleGetRecord();
static s32 gCamShotIndexEnabled;
static s32 gCamShotLastTargetId;
/* Scale pending flag: battleCameraRecordReset sets it, battleCameraRecordSetScale clears it, camShotApplyPendingScale
 * checks it. (A file-local symbol of the object, so its name cannot change in this copy.) */
static s32 gCamShotScalePending;

/* The battle camera record that battleGetRecord returns (global gBattleRecord: field of view, distance, scale and actor
   pair); camShotSetupPair, battleCameraRecordReset and battleCameraRecordSetScale all use this one type. */
typedef struct BattleCameraRecord {
    f32 unk_00; /* +0x00: set by battleCameraRecordSetScale */
    f32 unk_04; /* +0x04: set by battleCameraRecordSetScale */
    f32 unk_08; /* +0x08: set by battleCameraRecordSetScale */
    u8 unk_0C[0x10 - 0x0C];
    f32 unk_10; /* +0x10: set by battleCameraRecordSetScale */
    f32 unk_14; /* +0x14: set by battleCameraRecordSetScale */
    u8 unk_18[0x20 - 0x18];
    f32 unk_20;     /* set from 0.6981312f (camShotSetupPair, battleCameraRecordReset) */
    s32 actorSlotA; /* +0x24 */
    s32 actorSlotB; /* +0x28 */
    f32 unk_2C;     /* set to 13.0f */
    u8 unk_30[0x50 - 0x30];
    s16 unk_50; /* +0x50: set to 45 by battleCameraRecordReset */
    u8 unk_52[0x56 - 0x52];
    union {
        s16 unk_56; /* +0x56: set by battleCameraRecordSetScale */
        u16 unk_56Unsigned;
    } halfword56;
    u8 unk_58[0x60 - 0x58];
} BattleCameraRecord;

/* Clears the battle camera record and the shot state; the record gets the default angle and 45 at +0x50, and the
   scale pending flag is set. */
void x3_battleCameraRecordReset(void) {
    BattleCameraRecord *battleRecord;

    battleRecord = x3_battleGetRecord();
    memset(battleRecord, 0, sizeof(BattleCameraRecord));
    battleRecord->unk_20 = 0.6981312037f;
    battleRecord->unk_50 = 45;
    gCamShotScalePending = 1;
    gCamShotIndexEnabled = 0;
    gCamShotLastTargetId = 0;
}

/* Stores one scale record into the battle record: the mode halfword at +0x56 and the five scale floats, then clears
   gCamShotScalePending. The stores take the floats in the callee's order (see camShotApplyPendingScale for the caller's
   order). */
void x3_battleCameraRecordSetScale(s32 scaleMode, f32 scaleA, f32 scaleB, f32 scaleC, f32 scaleD, f32 scaleE) {
    BattleCameraRecord *battleRecord;

    battleRecord = x3_battleGetRecord();
    battleRecord->unk_14 = scaleB;
    battleRecord->unk_00 = scaleC;
    battleRecord->unk_04 = scaleD;
    battleRecord->unk_08 = scaleE;
    battleRecord->halfword56.unk_56 = scaleMode;
    battleRecord->unk_10 = scaleA;
    gCamShotScalePending = 0;
}

/* Sets the SoroMode flag, which lets camShotIndexAllowed accept the index shots for enemy slots. */
void x3_camShotIndexEnable(void) {
    gCamShotIndexEnabled = 1;
}

/* Index shots play only after SoroMode and when the actor slot is 3 or higher (an enemy). */
s32 x3_camShotIndexAllowed(s32 actorSlot) {
    if (gCamShotIndexEnabled == 0) {
        return 0;
    }
    if (actorSlot < 3) {
        return 0;
    }
    return 1;
}

void x3_camShotEnd(void);
void x3_camShotApplyPendingScale(void);

/* Applies a pending scale record, then ends the shot sequence. */
void x3_camShotFinishScene(void) {
    x3_camShotApplyPendingScale();
    x3_camShotEnd();
}

/* Ends the shot sequence: clears the actor slots to 0 and enters camera phase 4. */
void x3_camShotEnd(void) {
    extern s32 x3_battleCameraSetPhase(s32);
    extern s32 x3_battleSetActorSlots(s32, s32);
    x3_battleSetActorSlots(0, 0);
    x3_battleCameraSetPhase(4);
}

void x3_camShotSubmitRandom(CamShotEntry **shotList, s32 actorSlotA, s32 actorSlotB);
extern CamShotEntry *x3_gCamShotTargetSecondaryEntries[];

/* Submits the secondary target list for targetId, for both slots. */
void x3_camShotSubmitTargetSecondary(s32 targetId) {
    x3_camShotSubmitRandom(x3_gCamShotTargetSecondaryEntries, targetId, targetId);
}

extern CamShotEntry *x3_gCamShotTargetPrimaryEntries[];

/* Submits the primary target list for targetId, for both slots. */
void x3_camShotSubmitTargetPrimary(s32 targetId) {
    x3_camShotSubmitRandom(x3_gCamShotTargetPrimaryEntries, targetId, targetId);
}

extern CamShotEntry *x3_gCamShotSlotPairNoLevelLowSlotEntries[];
extern CamShotEntry *x3_gCamShotSlotPairNoLevelHighSlotEntries[];
extern CamShotEntry *x3_gCamShotSlotPairLowLevelLowSlotEntries[];
extern CamShotEntry *x3_gCamShotSlotPairLowLevelHighSlotEntries[];
extern CamShotEntry *x3_gCamShotSlotPairHighLevelLowSlotEntries[];
extern CamShotEntry *x3_gCamShotSlotPairHighLevelHighSlotEntries[];
s32 x3_camShotMaxLevelWith(s32 unusedActorSlotA, s32 actorSlotB);

/* Picks a candidate list by the highest slot value (none, below 257, or higher) and by the actor slot (below 3 is the
   low-slot list). */
void x3_camShotSubmitSlotPairByLevel(s32 actorSlotA, s32 actorSlotB) {
    s32 maxSlotLevel;

    maxSlotLevel = x3_camShotMaxLevelWith(actorSlotA, actorSlotB);
    if (maxSlotLevel <= 0) {
        if (actorSlotA < 3) {
            x3_camShotSubmitRandom(x3_gCamShotSlotPairNoLevelLowSlotEntries, actorSlotA, actorSlotB);
        } else {
            x3_camShotSubmitRandom(x3_gCamShotSlotPairNoLevelHighSlotEntries, actorSlotA, actorSlotB);
        }
    } else {
        if (maxSlotLevel < 257) {
            if (actorSlotA < 3) {
                x3_camShotSubmitRandom(x3_gCamShotSlotPairLowLevelLowSlotEntries, actorSlotA, actorSlotB);
            } else {
                x3_camShotSubmitRandom(x3_gCamShotSlotPairLowLevelHighSlotEntries, actorSlotA, actorSlotB);
            }
        } else {
            if (actorSlotA < 3) {
                x3_camShotSubmitRandom(x3_gCamShotSlotPairHighLevelLowSlotEntries, actorSlotA, actorSlotB);
            } else {
                x3_camShotSubmitRandom(x3_gCamShotSlotPairHighLevelHighSlotEntries, actorSlotA, actorSlotB);
            }
        }
    }
}

extern CamShotEntry *x3_gCamShotLowSlotEntries[];
extern CamShotEntry *x3_gCamShotHighSlotEntries[];

/* Submits the low-slot list when actorSlotA is below 3, the high-slot list otherwise. */
void x3_camShotSubmitIndexEntry(s32 actorSlotA, s32 actorSlotB) {
    if (actorSlotA < 3) {
        x3_camShotSubmitRandom(x3_gCamShotLowSlotEntries, actorSlotA, actorSlotB);
        return;
    }
    x3_camShotSubmitRandom(x3_gCamShotHighSlotEntries, actorSlotA, actorSlotB);
}

extern CamShotEntry *x3_gCamShotIndexFallbackLowSlotEntries[];
extern CamShotEntry *x3_gCamShotIndexFallbackHighSlotEntries[];

/* Submits an index entry when camShotIndexAllowed(actorSlotB) allows it, otherwise a fixed list chosen by the actor
 * slot. */
void x3_camShotSubmitIndexOrRandomEntry(s32 actorSlotA, s32 actorSlotB) {
    if (x3_camShotIndexAllowed(actorSlotB)) {
        x3_camShotSubmitIndexEntry(actorSlotA, actorSlotB);
        return;
    }
    if (actorSlotA < 3) {
        x3_camShotSubmitRandom(x3_gCamShotIndexFallbackLowSlotEntries, actorSlotA, actorSlotB);
    } else {
        x3_camShotSubmitRandom(x3_gCamShotIndexFallbackHighSlotEntries, actorSlotA, actorSlotB);
    }
}

extern CamShotEntry *x3_gCamShotScoredNoLevelEntries[];
extern CamShotEntry *x3_gCamShotScoredLowLevelEntries[];
extern CamShotEntry *x3_gCamShotScoredHighLevelEntries[];

/* Submits a list chosen by the highest slot level: none (0 or below), low (below 0x101) or high. */
void x3_camShotSubmitScoredEntry(s32 actorSlotA, s32 actorSlotB) {
    s32 maxLevel;

    maxLevel = x3_camShotMaxLevelWith(actorSlotA, actorSlotB);
    if (maxLevel <= 0) {
        x3_camShotSubmitRandom(x3_gCamShotScoredNoLevelEntries, actorSlotA, actorSlotB);
        return;
    }
    if (maxLevel < 0x101) {
        x3_camShotSubmitRandom(x3_gCamShotScoredLowLevelEntries, actorSlotA, actorSlotB);
        return;
    }
    x3_camShotSubmitRandom(x3_gCamShotScoredHighLevelEntries, actorSlotA, actorSlotB);
}

extern CamShotEntry *x3_gCamShotTargetTertiaryEntries[];

/* Submits the tertiary target list for targetId, for both slots. */
void x3_camShotSubmitTargetTertiary(s32 targetId) {
    x3_camShotSubmitRandom(x3_gCamShotTargetTertiaryEntries, targetId, targetId);
}

extern DoublewordAlignedVector4 x3_gBattleCameraFacingVectorA;
extern DoublewordAlignedVector4 x3_gBattleCameraFacingVectorB;
extern Vector4 *x3_gCameraAnglePointers[2];
void x3_cameraPositionSet(void *table, s32 index, s32 count);
void x3_cameraRotationSet(void *table, s32 index, s32 count);

/* Builds two camera-table vectors from gBattleCameraFacingVectorA and gBattleCameraFacingVectorB (x and y flipped when
   sinf of the first actor's y is negative), sets the camera tables and enters phase 1. */
void x3_battleCameraResetFacing(void) {
    DoublewordAlignedVector4 firstVector;
    DoublewordAlignedVector4 secondVector;
    extern void x3_battleCameraSetPhase();

    firstVector = x3_gBattleCameraFacingVectorA;
    secondVector = x3_gBattleCameraFacingVectorB;
    if (sinf(x3_gCameraAnglePointers[0]->y) < 0.0f) {
        secondVector.x = -secondVector.x;
        firstVector.y = -firstVector.y;
    }
    x3_cameraTablesClear();
    x3_cameraPositionSet(&secondVector, 0, 0);
    x3_cameraPositionSet(&secondVector, 0x14, 0);
    x3_cameraRotationSet(&firstVector, 0, 0);
    x3_cameraRotationSet(&firstVector, 0x14, 0);
    x3_battleCameraSetPhase(1);
}

extern CamShotEntry *x3_gCamShotTargetLatchedEntries[];

/* Submits the latched target list for targetId and remembers targetId as the last target. */
void x3_camShotSubmitTargetLatched(s32 targetId) {
    s32 lastTargetId;

    lastTargetId = targetId;
    x3_camShotSubmitRandom(x3_gCamShotTargetLatchedEntries, lastTargetId, lastTargetId);
    gCamShotLastTargetId = lastTargetId;
}

extern CamShotEntry *x3_gCamShotTargetLatchedSecondEntries[];

/* Submits the second latched target list for targetId and remembers targetId as the last target. */
void x3_camShotSubmitTargetLatchedSecond(s32 targetId) {
    s32 lastTargetId;

    lastTargetId = targetId;
    x3_camShotSubmitRandom(x3_gCamShotTargetLatchedSecondEntries, lastTargetId, lastTargetId);
    gCamShotLastTargetId = lastTargetId;
}

extern CamShotEntry *x3_gCamShotLevelTierAZeroEntries[];
extern CamShotEntry *x3_gCamShotLevelTierALowEntries[];
extern CamShotEntry *x3_gCamShotLevelTierAHighEntries[];

/* Submits the tier A list chosen by the actor's level: none (0 or below), low (below 0x101) or high. */
void x3_camShotSubmitTierA(s32 actorSlot) {
    extern s32 x3_actorSlotGetLevel();
    s32 actorLevel;

    actorLevel = x3_actorSlotGetLevel(actorSlot);
    if (actorLevel <= 0) {
        x3_camShotSubmitRandom(x3_gCamShotLevelTierAZeroEntries, actorSlot, actorSlot);
        return;
    }
    if (actorLevel < 0x101) {
        x3_camShotSubmitRandom(x3_gCamShotLevelTierALowEntries, actorSlot, actorSlot);
        return;
    }
    x3_camShotSubmitRandom(x3_gCamShotLevelTierAHighEntries, actorSlot, actorSlot);
}

extern CamShotEntry *x3_gCamShotLevelTierBZeroEntries[];
extern CamShotEntry *x3_gCamShotLevelTierBLowEntries[];
extern CamShotEntry *x3_gCamShotLevelTierBHighEntries[];

/* Submits the tier B list chosen by the actor's level: none (0 or below), low (below 0x101) or high. */
void x3_camShotSubmitTierB(s32 actorSlot) {
    extern s32 x3_actorSlotGetLevel();
    s32 actorLevel;

    actorLevel = x3_actorSlotGetLevel(actorSlot);
    if (actorLevel <= 0) {
        x3_camShotSubmitRandom(x3_gCamShotLevelTierBZeroEntries, actorSlot, actorSlot);
        return;
    }
    if (actorLevel < 0x101) {
        x3_camShotSubmitRandom(x3_gCamShotLevelTierBLowEntries, actorSlot, actorSlot);
        return;
    }
    x3_camShotSubmitRandom(x3_gCamShotLevelTierBHighEntries, actorSlot, actorSlot);
}

extern CamShotEntry *x3_gCamShotBandTierAFallbackHighSlotEntries[];
extern CamShotEntry *x3_gCamShotBandTierAFallbackLowSlotEntries[];

/* Band entry for one slot: camShotSubmitTierA when camShotIndexAllowed allows it, else a list keyed by the last target
   and the slot side. */
void x3_camShotSubmitTierAWithFallback(s32 actorSlot) {
    if (x3_camShotIndexAllowed(actorSlot)) {
        x3_camShotSubmitTierA(actorSlot);
        return;
    }
    if (actorSlot < 3) {
        x3_camShotSubmitRandom(x3_gCamShotBandTierAFallbackLowSlotEntries, gCamShotLastTargetId, actorSlot);
    } else {
        x3_camShotSubmitRandom(x3_gCamShotBandTierAFallbackHighSlotEntries, gCamShotLastTargetId, actorSlot);
    }
}

extern CamShotEntry *x3_gCamShotBandTierBFallbackSameSideEntries[];
extern CamShotEntry *x3_gCamShotBandTierBFallbackOtherSideEntries[];

/* Band entry for one slot: camShotSubmitTierB when camShotIndexAllowed allows it, else a list keyed by the last target
   and the slot side. */
void x3_camShotSubmitTierBWithFallback(s32 actorSlot) {
    if (x3_camShotIndexAllowed(actorSlot)) {
        x3_camShotSubmitTierB(actorSlot);
        return;
    }
    if (gCamShotLastTargetId < 3 ? actorSlot < 3 : actorSlot >= 3) {
        x3_camShotSubmitRandom(x3_gCamShotBandTierBFallbackSameSideEntries, gCamShotLastTargetId, actorSlot);
    } else {
        x3_camShotSubmitRandom(x3_gCamShotBandTierBFallbackOtherSideEntries, gCamShotLastTargetId, actorSlot);
    }
}

extern CamShotEntry *x3_gCamShotTargetIfSetEntries[];

/* Submits the target-if-set list for targetId, for both slots. */
void x3_camShotSubmitTargetIfSet(s32 targetId) {
    x3_camShotSubmitRandom(x3_gCamShotTargetIfSetEntries, targetId, targetId);
}

extern CamShotEntry *x3_gCamShotNotAllFlaggedEntries[];

/* Submits the not-all-flagged list for slot 0. */
void x3_camShotSubmitNotAllFlagged(void) {
    x3_camShotSubmitRandom(x3_gCamShotNotAllFlaggedEntries, 0, 0);
}

extern CamShotEntry *x3_gCamShotAllFlaggedEntries[];

/* Submits the all-flagged list for slot 3. */
void x3_camShotSubmitAllFlagged(void) {
    x3_camShotSubmitRandom(x3_gCamShotAllFlaggedEntries, 3, 3);
}

/* Largest actorSlotGetLevel() over actor slots 3 to 7. */
s32 x3_camShotMaxEnemyLevel(void) {
    extern s32 x3_actorSlotGetLevel(s32);
    s32 slotLevel;
    s32 checkedActorSlot;
    s32 nextActorSlot;
    s32 maxSlotLevel;

    nextActorSlot = 3;
    maxSlotLevel = 0;
    do {
        checkedActorSlot = nextActorSlot;
        nextActorSlot += 1;
        slotLevel = x3_actorSlotGetLevel(checkedActorSlot);
        if (maxSlotLevel < slotLevel) {
            maxSlotLevel = slotLevel;
        }
    } while (nextActorSlot < 8);
    return maxSlotLevel;
}

/* Larger of actorSlotGetLevel() and actorSlotGetLevel(actorSlotB). */
s32 x3_camShotMaxLevelWith(s32 unusedActorSlotA, s32 actorSlotB) {
    extern s32 x3_actorSlotGetLevel();
    s32 levelA;
    s32 levelB;

    levelA = x3_actorSlotGetLevel();
    levelB = x3_actorSlotGetLevel(actorSlotB);
    return (levelA >= levelB) ? levelA : levelB;
}

extern Vector4 x3_gBattleSpecialMoveUpdateVectors[];
extern Vector4 x3_gBattleSpecialMoveSelectVectors[];
void x3_cameraFovSet(f32 scale, s32 mode, s32 index);

/* Scene camera and phase setup: clears the camera tables, applies the two vector sets for slots 0 and 30 (5 items each)
   and the 1.134 scale, then enters phase 1. */
void x3_battleCameraSetupSpecialMove(void) {
    extern void x3_battleCameraSetPhase();

    x3_cameraTablesClear();
    x3_cameraPositionSet(&x3_gBattleSpecialMoveUpdateVectors[0], 0, 5);
    x3_cameraPositionSet(&x3_gBattleSpecialMoveUpdateVectors[1], 30, 5);
    x3_cameraRotationSet(&x3_gBattleSpecialMoveSelectVectors[0], 0, 5);
    x3_cameraRotationSet(&x3_gBattleSpecialMoveSelectVectors[1], 30, 5);
    x3_cameraFovSet(1.134463191f, 0, 5);
    x3_battleCameraSetPhase(1);
}

typedef struct CamShotScaleEntry {
    f32 scaleA; /* +0x00 */
    f32 scaleB; /* +0x04 */
    f32 unk_08[2];
    f32 scaleC; /* +0x10 */
    f32 scaleD; /* +0x14 */
    f32 scaleE; /* +0x18 */
    f32 unk_1C;
    s32 scaleMode; /* +0x20 */
    s32 unk_24[3];
} CamShotScaleEntry;

extern CamShotScaleEntry x3_gCamShotScaleNoLevelRecord;
extern CamShotScaleEntry x3_gCamShotScaleLevelRecord;

/* Applies the scale record when gCamShotScalePending is set: a random sign flips scaleB and scaleC, and the record
   chosen by camShotMaxEnemyLevel goes to battleCameraRecordSetScale. */
void x3_camShotApplyPendingScale(void) {
    u16 randomBit;
    f32 sign;
    s32 activeSlotValue;

    if (gCamShotScalePending == 0) {
        return;
    }
    randomBit = x3_xglSRand() & 1;
    sign = randomBit ? 1.0f : -1.0f;
    activeSlotValue = x3_camShotMaxEnemyLevel();
    /* kept: the call goes through this prototype so the caller's float argument order (a..e, then mode) is emitted */
    if (activeSlotValue <= 0) {
        ((void (*)(f32 a, f32 b, f32 c, f32 d, f32 e, s32 scaleMode))x3_battleCameraRecordSetScale)(
            x3_gCamShotScaleNoLevelRecord.scaleA, x3_gCamShotScaleNoLevelRecord.scaleB * sign,
            x3_gCamShotScaleNoLevelRecord.scaleC * sign, x3_gCamShotScaleNoLevelRecord.scaleD,
            x3_gCamShotScaleNoLevelRecord.scaleE, x3_gCamShotScaleNoLevelRecord.scaleMode);
    } else {
        ((void (*)(f32 a, f32 b, f32 c, f32 d, f32 e, s32 scaleMode))x3_battleCameraRecordSetScale)(
            x3_gCamShotScaleLevelRecord.scaleA, x3_gCamShotScaleLevelRecord.scaleB * sign,
            x3_gCamShotScaleLevelRecord.scaleC * sign, x3_gCamShotScaleLevelRecord.scaleD, x3_gCamShotScaleLevelRecord.scaleE,
            x3_gCamShotScaleLevelRecord.scaleMode);
    }
}

extern CamShotEntry *x3_gCamShotScaledEntries[];

/* Submits the scaled list for slot 0 and sets the XY scale to 0.95. */
void x3_camShotSubmitScaled(void) {
    x3_camShotSubmitRandom(x3_gCamShotScaledEntries, 0, 0);
    x3_cameraViewFitSetMargins(0.95f, 0.95f);
}

/* Fills the battle record as the slot block of the actor pair, sets the actor slots and enters phase 3. */
void x3_camShotSetupPair(s32 actorSlotA, s32 actorSlotB) {
    extern s32 x3_battleCameraSetPhase(s32);
    extern s32 x3_battleSetActorSlots(s32, s32);
    BattleCameraRecord *battleRecord;
    battleRecord = x3_battleGetRecord();
    memset(battleRecord, 0, sizeof(BattleCameraRecord));
    battleRecord->unk_20 = 0.6981312f;
    battleRecord->unk_2C = 13.0f;
    battleRecord->actorSlotB = actorSlotB;
    battleRecord->actorSlotA = actorSlotA;
    x3_battleSetActorSlots(actorSlotA, actorSlotB);
    x3_battleCameraSetPhase(3);
}

extern CamShotEntry *x3_gCamShotRandomListR70[];

/* Submits the list for one actor slot, passed as both slots. */
void x3_camShotSubmitRandomR70(s32 actorSlot) {
    x3_camShotSubmitRandom(x3_gCamShotRandomListR70, actorSlot, actorSlot);
}

extern CamShotEntry *x3_gCamShotRandomListR80[];

/* Submits the list for one actor slot, passed as both slots. */
void x3_camShotSubmitRandomR80(s32 actorSlot) {
    x3_camShotSubmitRandom(x3_gCamShotRandomListR80, actorSlot, actorSlot);
}

const char x3_gCamShotNameC03[16] = "\014\300@@ c03";
const char x3_gCamShotNameC05[16] = "\014@\300@ c05";
const char x3_gCamShotNameC04[16] = "\014@\300@ c04";
const char x3_gCamShotNameC06[16] = "\014@\300@ c06";
const char x3_gCamShotNameC02[16] = "\014\300@@ c02";
const char x3_gCamShotNameC23[16] = "\014\300@@ c23";
const char x3_gCamShotNameC25[16] = "\014@\300@ c25";
const char x3_gCamShotNameC26[16] = "\014@\300@ c26";
const char x3_gCamShotNameC27[16] = "\014\300@@ c27";
const char x3_gCamShotNameC33[16] = "\014\300@@ c33";
const char x3_gCamShotNameC36[16] = "\014@\300@ c36";
const char x3_gCamShotNameC35[16] = "\014@\300@ c35";
const char x3_gCamShotNameC37[16] = "\014\300@@ c37";
const char x3_gCamShotNameC09[16] = "\014@\300@ c09";
const char x3_gCamShotNameC072[16] = "\014\300@@ c072";
const char x3_gCamShotNameC082[16] = "\014\300@@ c082";
const char x3_gCamShotNameC10[16] = "\014@\300@ c10";
const char x3_gCamShotNameC11[16] = "\014@\300@ c11";
const char x3_gCamShotNameC12[16] = "\014\300@@ c12";
const char x3_gCamShotNameC13[16] = "\014\300@@ c13";
const char x3_gCamShotNameC502[8] = "c502";
const char x3_gCamShotNameC512[8] = "c512";
const char x3_gCamShotNameC503[8] = "c503";
const char x3_gCamShotNameC513[8] = "c513";
const char x3_gCamShotNameC85[16] = "\014@\300@ c85";
const char x3_gCamShotNameC852[16] = "\014@\300@ c852";
const char x3_gCamShotNameC86[16] = "\014\300@@ c86";
const char x3_gCamShotNameC862[16] = "\014\300@@ c862";
const char x3_gCamShotNameC872[8] = "c872";
const char x3_gCamShotNameC882[8] = "c882";
const char x3_gCamShotNameR2000[8] = "r2000";
char x3_gCamShotNameC15[8] = "c15";
char x3_gCamShotNameC16[8] = "c16";
char x3_gCamShotNameC17[8] = "c17";
char x3_gCamShotNameC20[8] = "c20";
char x3_gCamShotNameC07[8] = "c07";
char x3_gCamShotNameC08[8] = "c08";
char x3_gCamShotNameC60[8] = "c60";
char x3_gCamShotNameC61[8] = "c61";
char x3_gCamShotNameC62[8] = "c62";
char x3_gCamShotNameC70[8] = "c70";
char x3_gCamShotNameC71[8] = "c71";
char x3_gCamShotNameC40[8] = "c40";
char x3_gCamShotNameC41[8] = "c41";
char x3_gCamShotNameC45[8] = "c45";
char x3_gCamShotNameC46[8] = "c46";
char x3_gCamShotNameC50[8] = "c50";
char x3_gCamShotNameC51[8] = "c51";
char x3_gCamShotNameC52[8] = "c52";
char x3_gCamShotNameC53[8] = "c53";
char x3_gCamShotNameC55[8] = "c55";
char x3_gCamShotNameC56[8] = "c56";
char x3_gCamShotNameC58[8] = "c58";
char x3_gCamShotNameC59[8] = "c59";
char x3_gCamShotNameC87[8] = "c87";
char x3_gCamShotNameC88[8] = "c88";
char x3_gCamShotNameC90[8] = "c90";
char x3_gCamShotNameC91[8] = "c91";
char x3_gCamShotNameC93[8] = "c93";
char x3_gCamShotNameC95[8] = "c95";
char x3_gCamShotNameC96[8] = "c96";
char x3_gCamShotNameR70[8] = "r70";
char x3_gCamShotNameR80[8] = "r80";
char x3_gCamShotNameR81[8] = "r81";
char x3_gCamShotNameR82[8] = "r82";
char x3_gCamShotNameR02[8] = "r02";
char x3_gCamShotNameR03[8] = "r03";
char x3_gCamShotNameR04[8] = "r04";

void *(*x3_gBattleCamShotCommandHandlers[8])(f32 *cmdArgs) = {0,         x3_camCmdWait, x3_camCmdStart, x3_camCmdLookAt,
                                                           x3_camCmdEye, x3_camCmdMove, x3_camCmdRoll,  0};
unsigned char x3_gBattleCamShotControlStorage[0x50] = {0};
CamShotScaleEntry x3_gCamShotScaleNoLevelRecord = {
    -0.241727918f, -0.410152078f, {0.0f, 1.0f}, -2.0999999f, 2.42000008f, 6.88000011f, 1.0f, 0, {0, 0, 0}};
CamShotScaleEntry x3_gCamShotScaleLevelRecord = {
    -0.0317649692f, -0.412246466f, {0.0f, 1.0f}, -2.75999999f, 2.13000011f, 7.80000019f, 1.0f, 0, {0, 0, 0}};
DoublewordAlignedVector4 x3_gBattleCameraFacingVectorA = {-0.248709232f, 0.426732689f, 0.0f, 1.0f};
DoublewordAlignedVector4 x3_gBattleCameraFacingVectorB = {2.99000001f, 2.29999995f, 8.56000042f, 1.0f};
Vector4 x3_gBattleSpecialMoveSelectVectors[2] = {{0.270525843f, -3.14159036f, 0.0f, 1.0f},
                                              {0.88051796f, -3.14159036f, 0.0f, 1.0f}};
Vector4 x3_gBattleSpecialMoveUpdateVectors[2] = {{0.0f, 1.0f, 1.70000005f, 1.0f}, {0.0f, 1.0f, 1.70000005f, 1.0f}};

f32 x3_gCamShotStreamC15[28] = {2.0f,          0.0f, 3.0f,         0.0f,         0.0f,         -0.400000006f, 0.0f,
                             4.0f,          0.0f, 0.800000012f, 0.400000006f, -1.04999995f, 1.0f,          12.0f,
                             5.0f,          4.0f, 10.0f,        3.0f,         0.0f,         0.150000006f,  -0.5f,
                             -0.150000006f, 4.0f, 0.0f,         2.04999995f,  1.25f,        -2.5f,         0.0f};
f32 x3_gCamShotStreamC16[28] = {2.0f,          0.0f,  3.0f, 0.0f,  0.0f, -0.300000012f, 0.0f,  4.0f, 0.0f, 0.75f,
                             -0.550000012f, -1.5f, 1.0f, 12.0f, 5.0f, 4.0f,          10.0f, 3.0f, 0.0f, 0.0f,
                             -0.400000006f, 0.0f,  4.0f, 0.0f,  1.5f, -1.20000005f,  -3.0f, 0.0f};
f32 x3_gCamShotStreamC17[28] = {2.0f, 0.0f, 3.0f,        0.0f,          0.150000006f, -0.349999994f, 0.0f,
                             4.0f, 0.0f, 1.10000002f, -0.850000024f, 1.10000002f,  1.0f,          12.0f,
                             5.0f, 4.0f, 10.0f,       3.0f,          0.0f,         0.25f,         -0.400000006f,
                             0.0f, 4.0f, 0.0f,        2.5999999f,    -1.29999995f, 2.6500001f,    0.0f};
f32 x3_gCamShotStreamC20[14] = {2.0f, 2.0f, 3.0f,         0.0f,          -0.200000003f, -0.300000012f, 0.0f,
                             4.0f, 0.0f, 0.600000024f, -0.400000006f, -1.10000002f,  0.0f,          0.0f};
f32 x3_gCamShotStreamC03[26] = {2.0f,         133120.0f,    3.0f,         0.600000024f, 0.0f,          -0.699999988f, 0.5f,
                             4.0f,         0.800000012f, 0.600000024f, 0.400000006f, -2.0f,         5.0f,          3.0f,
                             15.0f,        3.0f,         1.0f,         0.300000012f, -0.449999988f, 0.5f,          4.0f,
                             0.800000012f, 1.5f,         0.400000006f, -5.0f,        0.0f};
f32 x3_gCamShotStreamC05[26] = {
    2.0f, 135296.0f, 3.0f, 0.100000001f, 0.0f, -0.600000024f, 0.0f, 4.0f, 0.0f, 1.0f, -1.35000002f, 1.39999998f, 5.0f,
    3.0f, 20.0f,     3.0f, 0.899999976f, 0.0f, -0.300000012f, 0.0f, 4.0f, 0.0f, 1.0f, -1.35000002f, 1.0f,        0.0f};
f32 x3_gCamShotStreamC04[26] = {2.0f,  135296.0f,   3.0f,          0.400000006f,  0.0f,          -0.25f, 0.0f,
                             4.0f,  0.0f,        2.79999995f,   -0.600000024f, 6.0f,          5.0f,   1.0f,
                             10.0f, 3.0f,        0.899999976f,  0.0f,          -0.550000012f, 0.0f,   4.0f,
                             0.0f,  1.20000005f, -0.600000024f, 1.10000002f,   0.0f};
f32 x3_gCamShotStreamC06[26] = {2.0f,  135296.0f,   3.0f,         0.5f,        0.0f,          0.0f, 0.0f,
                             4.0f,  0.0f,        2.5f,         3.0f,        5.5f,          5.0f, 3.0f,
                             10.0f, 3.0f,        0.899999976f, 0.0f,        -0.699999988f, 0.0f, 4.0f,
                             0.0f,  1.29999995f, 0.949999988f, 1.54999995f, 0.0f};
f32 x3_gCamShotStreamC02[14] = {2.0f, 133120.0f, 3.0f, 1.0f,          0.0f,         -0.400000006f, 1.0f,
                             4.0f, 1.0f,      1.5f, -0.400000006f, -3.29999995f, 0.0f,          0.0f};
f32 x3_gCamShotStreamC23[26] = {2.0f,          133120.0f,    3.0f,  0.0f, 0.0f, -0.800000012f, 0.0f,  4.0f, 1.0f,
                             0.600000024f,  0.400000006f, -2.0f, 5.0f, 4.0f, 20.0f,         3.0f,  0.5f, 0.0f,
                             -0.699999988f, 0.0f,         4.0f,  1.0f, 2.5f, -0.5f,         -6.0f, 0.0f};
f32 x3_gCamShotStreamC25[26] = {2.0f,  131200.0f,   3.0f,         0.150000006f, 0.0f,         -0.300000012f, 0.0f,
                             4.0f,  0.0f,        1.60000002f,  -1.35000002f, 1.39999998f,  5.0f,          3.0f,
                             15.0f, 3.0f,        0.699999988f, 0.0f,         0.200000003f, 0.0f,          4.0f,
                             0.0f,  1.60000002f, -1.35000002f, 1.0f,         0.0f};
f32 x3_gCamShotStreamC26[26] = {
    2.0f, 131200.0f, 3.0f, 0.449999988f, 0.0f, 0.5f,         0.0f, 4.0f, 0.0f, 2.20000005f, -0.899999976f, 6.0f, 5.0f,
    3.0f, 15.0f,     3.0f, 0.899999976f, 0.0f, 0.600000024f, 0.0f, 4.0f, 0.0f, 1.0f,        -0.899999976f, 2.0f, 0.0f};
f32 x3_gCamShotStreamC27[14] = {2.0f, 133120.0f, 3.0f,        0.600000024f, 0.0f,         -0.800000012f, 0.0f,
                             4.0f, 1.0f,      1.39999998f, -1.20000005f, -4.30000019f, 0.0f,          0.0f};
f32 x3_gCamShotStreamC33[26] = {2.0f,         133120.0f, 3.0f,  0.5f, 0.0f, -1.20000005f, -0.699999988f, 4.0f, 1.0f,
                             2.0f,         0.0f,      -3.5f, 5.0f, 3.0f, 20.0f,        3.0f,          0.5f, 0.0f,
                             -1.20000005f, 0.0f,      4.0f,  1.0f, 3.0f, -0.5f,        -6.0f,         0.0f};
f32 x3_gCamShotStreamC36[26] = {2.0f,  131200.0f, 3.0f,         0.200000003f, 0.0f,        -0.100000001f, 0.0f,
                             4.0f,  0.0f,      1.29999995f,  -1.35000002f, 1.39999998f, 5.0f,          3.0f,
                             20.0f, 3.0f,      0.800000012f, 0.0f,         1.20000005f, 0.0f,          4.0f,
                             0.0f,  1.5f,      -1.35000002f, 1.20000005f,  0.0f};
f32 x3_gCamShotStreamC35[26] = {2.0f,  131200.0f,    3.0f,         0.5f,         0.0f, 1.20000005f, 0.0f,
                             4.0f,  0.0f,         1.5f,         -1.20000005f, 5.5f, 5.0f,        3.0f,
                             10.0f, 3.0f,         0.899999976f, 0.0f,         1.0f, 0.0f,        4.0f,
                             0.0f,  0.800000012f, -1.20000005f, 1.79999995f,  0.0f};
f32 x3_gCamShotStreamC37[14] = {2.0f, 133120.0f, 3.0f, 0.5f,  0.0f,         -1.60000002f, 0.0f,
                             4.0f, 1.0f,      1.0f, -0.5f, -4.69999981f, 0.0f,         0.0f};
f32 x3_gCamShotStreamC07[26] = {2.0f,  168450.0f,   3.0f,          0.349999994f,  0.0f,          -0.400000006f, 0.0f,
                             4.0f,  0.0f,        -0.600000024f, -0.349999994f, 2.79999995f,   5.0f,          1.0f,
                             60.0f, 3.0f,        0.349999994f,  0.0f,          -0.400000006f, 0.0f,          4.0f,
                             0.0f,  1.10000002f, -0.349999994f, 2.79999995f,   0.0f};
f32 x3_gCamShotStreamC08[26] = {
    2.0f, 168450.0f, 3.0f, 0.300000012f, 0.0f, -0.400000006f, 0.0f, 4.0f, 0.0f, 2.0f, 1.79999995f,   5.69999981f, 5.0f,
    4.0f, 60.0f,     3.0f, 0.300000012f, 0.0f, -0.400000006f, 0.0f, 4.0f, 0.0f, 1.0f, -0.400000006f, 2.5f,        0.0f};
f32 x3_gCamShotStreamC09[14] = {2.0f, 167936.0f, 3.0f,         0.0500000007f, 0.200000003f, -0.300000012f, 0.0500000007f,
                             4.0f, 0.0f,      0.699999988f, -0.400000006f, 1.89999998f,  0.0f,          0.0f};
f32 x3_gCamShotStreamC072[26] = {2.0f,  168450.0f, 3.0f,          0.349999994f,  0.0f,        -0.5f, 0.0f,
                              4.0f,  0.0f,      -0.400000006f, -0.300000012f, 3.79999995f, 5.0f,  1.0f,
                              60.0f, 3.0f,      0.349999994f,  0.0f,          -0.5f,       0.0f,  4.0f,
                              0.0f,  1.5f,      -0.300000012f, 3.79999995f,   0.0f};
f32 x3_gCamShotStreamC082[26] = {2.0f,  168450.0f,   3.0f,          0.300000012f, 0.0f,        -0.400000006f, 0.0f,
                              4.0f,  0.0f,        2.0f,          1.60000002f,  5.69999981f, 5.0f,          4.0f,
                              60.0f, 3.0f,        0.300000012f,  0.0f,         -0.5f,       0.0f,          4.0f,
                              0.0f,  1.29999995f, -0.200000003f, 3.5f,         0.0f};
f32 x3_gCamShotStreamC10[14] = {2.0f, 17408.0f, 3.0f,        0.600000024f, 0.0f,        -0.75f, 0.0f,
                             4.0f, 0.0f,     1.20000005f, -0.5f,        4.80000019f, 0.0f,   0.0f};
f32 x3_gCamShotStreamC11[26] = {2.0f,  1536.0f,     3.0f,         0.600000024f,  0.0f,         -1.0f, 0.0f,
                             4.0f,  0.0f,        -2.0f,        -0.600000024f, 3.9000001f,   5.0f,  1.0f,
                             90.0f, 3.0f,        0.800000012f, 0.0f,          -1.29999995f, 0.0f,  4.0f,
                             0.0f,  2.20000005f, 0.899999976f, 6.0f,          0.0f};
f32 x3_gCamShotStreamC12[26] = {2.0f,  1024.0f, 3.0f,  0.0f, 0.0f,        -0.400000006f, -0.5f, 4.0f,         0.0f,
                             3.0f,  1.0f,    -5.5f, 5.0f, 4.0f,        35.0f,         3.0f,  0.699999988f, 0.0f,
                             -0.5f, 0.0f,    4.0f,  1.0f, 4.80000019f, 1.79999995f,   -6.0f, 0.0f};
f32 x3_gCamShotStreamC13[26] = {
    2.0f, 17920.0f, 3.0f, 0.600000024f, 0.0f, -1.20000005f,  0.0f, 4.0f, 1.0f, -1.20000005f, 0.200000003f, -7.0f, 5.0f,
    1.0f, 70.0f,    3.0f, 0.600000024f, 0.0f, -0.899999976f, 0.0f, 4.0f, 1.0f, 1.79999995f,  1.0f,         -6.0f, 0.0f};
f32 x3_gCamShotStreamC60[26] = {
    2.0f, 135552.0f, 3.0f, 0.100000001f, 0.0f, -0.649999976f, 0.0f, 4.0f, 0.0f, 1.0f, -1.0f, 1.60000002f, 5.0f,
    3.0f, 15.0f,     3.0f, 0.899999976f, 0.0f, -0.400000006f, 0.0f, 4.0f, 0.0f, 1.0f, -1.0f, 1.20000005f, 0.0f};
f32 x3_gCamShotStreamC61[26] = {2.0f,  135552.0f,   3.0f,          0.5f,          0.0f,         0.349999994f, 0.0f,
                             4.0f,  0.0f,        2.70000005f,   -0.800000012f, 4.80000019f,  5.0f,         3.0f,
                             10.0f, 3.0f,        0.899999976f,  0.0f,          0.300000012f, 0.0f,         4.0f,
                             0.0f,  1.54999995f, -0.800000012f, 1.0f,          0.0f};
f32 x3_gCamShotStreamC62[26] = {2.0f,  135552.0f, 3.0f,         0.200000003f, 0.0f,        -0.100000001f, 0.0f,
                             4.0f,  0.0f,      1.29999995f,  -1.35000002f, 1.39999998f, 5.0f,          3.0f,
                             15.0f, 3.0f,      0.800000012f, 0.0f,         1.20000005f, 0.0f,          4.0f,
                             0.0f,  1.5f,      -1.35000002f, 1.20000005f,  0.0f};
f32 x3_gCamShotStreamC70[30] = {
    2.0f,  512.0f, 3.0f, 0.0f,           0.0f,  -0.5f, 0.0f,         4.0f, 0.0f,          0.150000006f,
    0.0f,  -2.0f,  6.0f, 0.00872663967f, 5.0f,  4.0f,  60.0f,        3.0f, 0.0f,          0.0f,
    -0.5f, 0.0f,   4.0f, 0.0f,           0.25f, -0.5f, -2.29999995f, 6.0f, 0.0349065587f, 0.0f};
f32 x3_gCamShotStreamC71[30] = {
    2.0f,          512.0f,       3.0f, 0.0f, -0.0500000007f, -0.349999994f, 0.0f,         4.0f, 0.0f, 0.699999988f,
    -0.5f,         -2.79999995f, 6.0f, 0.0f, 5.0f,           4.0f,          50.0f,        3.0f, 0.0f, -0.0500000007f,
    -0.300000012f, 0.0f,         4.0f, 0.0f, 0.400000006f,   -0.400000006f, -1.70000005f, 6.0f, 0.0f, 0.0f};
f32 x3_gCamShotStreamC40[30] = {
    2.0f,          0.0f,   3.0f, 0.0f,          0.0f,         -0.300000012f, 0.0f,         4.0f, 0.0f,          0.5f,
    -0.300000012f, -2.25f, 6.0f, 0.0872664005f, 5.0f,         8.0f,          40.0f,        3.0f, 0.0f,          0.0f,
    -0.300000012f, 0.0f,   4.0f, 0.0f,          0.150000006f, -0.600000024f, -1.54999995f, 6.0f, 0.0872664005f, 0.0f};
f32 x3_gCamShotStreamC41[30] = {2.0f,         0.0f,          3.0f,          0.0f,          0.0f,          -0.300000012f,
                             0.0f,         4.0f,          0.0f,          1.0f,          -0.300000012f, -2.25f,
                             6.0f,         0.0872664005f, 5.0f,          8.0f,          40.0f,         3.0f,
                             0.0f,         0.0f,          -0.300000012f, -0.200000003f, 4.0f,          0.0f,
                             0.850000024f, -0.300000012f, -1.35000002f,  6.0f,          0.0872664005f, 0.0f};
f32 x3_gCamShotStreamC45[26] = {
    2.0f,          0.0f,          3.0f,  0.0f, -0.100000001f, -0.300000012f, -0.200000003f, 4.0f, 0.0f,
    0.800000012f,  -0.5f,         -1.5f, 5.0f, 4.0f,          30.0f,         3.0f,          0.0f, -0.100000001f,
    -0.400000006f, -0.200000003f, 4.0f,  0.0f, 0.800000012f,  -0.200000003f, -1.5f,         0.0f};
f32 x3_gCamShotStreamC46[26] = {2.0f,  0.0f,         3.0f,          0.0f,         -0.100000001f, -0.5f, 0.0f,
                             4.0f,  0.0f,         0.400000006f,  -0.5f,        -1.79999995f,  5.0f,  4.0f,
                             30.0f, 3.0f,         0.0f,          0.0f,         -0.300000012f, 0.0f,  4.0f,
                             0.0f,  0.100000001f, -0.699999988f, -1.60000002f, 0.0f};
f32 x3_gCamShotStreamC50[30] = {2.0f,        512.0f,       3.0f,  0.0f,         0.0f,          -0.699999988f, 0.0f, 4.0f,
                             0.0f,        -1.70000005f, -1.0f, -3.79999995f, 6.0f,          0.0f,          5.0f, 4.0f,
                             80.0f,       3.0f,         0.0f,  0.0f,         -0.699999988f, 0.0f,          4.0f, 0.0f,
                             1.10000002f, -0.5f,        -5.0f, 6.0f,         0.139626235f,  0.0f};
f32 x3_gCamShotStreamC51[30] = {2.0f,          0.0f,  3.0f, 0.0f, 0.0f, -0.800000012f, 0.0f,  4.0f, 0.0f,          -1.0f,
                             0.5f,          -4.5f, 6.0f, 0.0f, 5.0f, 4.0f,          50.0f, 3.0f, 0.0f,          0.0f,
                             -0.800000012f, 0.0f,  4.0f, 0.0f, 2.0f, -1.0f,         -5.0f, 6.0f, -0.139626235f, 0.0f};
f32 x3_gCamShotStreamC502[30] = {2.0f,  512.0f, 3.0f,         0.0f,  0.0f,         -0.800000012f, 0.0f, 4.0f,
                              0.0f,  1.0f,   -1.20000005f, -3.5f, 6.0f,         0.0f,          5.0f, 4.0f,
                              60.0f, 3.0f,   0.0f,         0.0f,  -1.0f,        0.0f,          4.0f, 0.0f,
                              2.5f,  -4.0f,  -10.1999998f, 6.0f,  0.139626235f, 0.0f};
f32 x3_gCamShotStreamC512[30] = {2.0f,  512.0f,       3.0f,  0.0f,  0.0f,          -1.20000005f,  0.0f, 4.0f,
                              0.0f,  -6.0f,        2.0f,  -5.0f, 6.0f,          0.0174532793f, 5.0f, 4.0f,
                              50.0f, 3.0f,         0.0f,  0.0f,  -1.20000005f,  0.0f,          4.0f, 0.0f,
                              3.5f,  -1.79999995f, -7.0f, 6.0f,  -0.174532801f, 0.0f};
f32 x3_gCamShotStreamC503[30] = {2.0f,  512.0f, 3.0f,         0.0f,  0.0f,         -0.800000012f, 0.0f, 4.0f,
                              0.0f,  1.0f,   -1.20000005f, -3.5f, 6.0f,         0.0f,          5.0f, 4.0f,
                              50.0f, 3.0f,   0.0f,         -0.5f, -1.5f,        0.0f,          4.0f, 0.0f,
                              1.5f,  -3.0f,  -10.1999998f, 6.0f,  0.122172952f, 0.0f};
f32 x3_gCamShotStreamC513[30] = {2.0f,  512.0f,       3.0f,          0.0f,  0.0f,          -1.70000005f,  0.0f, 4.0f,
                              0.0f,  -4.0f,        -0.699999988f, -8.5f, 6.0f,          0.0174532793f, 5.0f, 4.0f,
                              50.0f, 3.0f,         0.0f,          -0.5f, -1.89999998f,  0.0f,          4.0f, 0.0f,
                              2.0f,  -3.20000005f, -9.5f,         6.0f,  -0.122172952f, 0.0f};
f32 x3_gCamShotStreamC52[30] = {2.0f,  512.0f,       3.0f,  0.0f,         0.0f,          -0.600000024f, 0.0f, 4.0f,
                             0.0f,  0.150000006f, 0.5f,  -3.20000005f, 6.0f,          0.052359838f,  5.0f, 4.0f,
                             50.0f, 3.0f,         0.0f,  0.0f,         -0.600000024f, 0.0f,          4.0f, 0.0f,
                             0.25f, -1.20000005f, -4.5f, 6.0f,         0.0872664005f, 0.0f};
f32 x3_gCamShotStreamC53[30] = {2.0f,  512.0f,       3.0f,         0.0f,  0.0f,          -0.600000024f, 0.0f, 4.0f,
                             0.0f,  -1.5f,        0.5f,         -4.0f, 6.0f,          0.0f,          5.0f, 4.0f,
                             50.0f, 3.0f,         0.0f,         0.0f,  -0.600000024f, 0.0f,          4.0f, 0.0f,
                             2.0f,  -1.20000005f, -4.30000019f, 6.0f,  0.0872664005f, 0.0f};
f32 x3_gCamShotStreamC55[30] = {2.0f,         512.0f,       3.0f,         0.0f,  0.0f,          -1.20000005f,  0.0f, 4.0f,
                             0.0f,         0.300000012f, 1.20000005f,  -4.5f, 6.0f,          0.0872664005f, 5.0f, 4.0f,
                             50.0f,        3.0f,         0.0f,         0.0f,  -1.20000005f,  0.0f,          4.0f, 0.0f,
                             0.600000024f, -2.5999999f,  -8.10000038f, 6.0f,  0.0872664005f, 0.0f};
f32 x3_gCamShotStreamC56[30] = {2.0f,  512.0f, 3.0f, 0.0f, 0.0f,        -1.0f, 0.0f,  4.0f, 0.0f,          -6.5f,
                             -0.5f, -5.5f,  6.0f, 0.0f, 5.0f,        4.0f,  50.0f, 3.0f, 0.0f,          0.0f,
                             -1.5f, 0.0f,   4.0f, 0.0f, 3.79999995f, -3.0f, -9.0f, 6.0f, 0.0872664005f, 0.0f};
f32 x3_gCamShotStreamC58[30] = {2.0f,         512.0f,       3.0f,        0.0f,  0.0f,          -1.60000002f,  0.0f, 4.0f,
                             0.0f,         0.300000012f, 1.20000005f, -4.5f, 6.0f,          0.0872664005f, 5.0f, 4.0f,
                             50.0f,        3.0f,         0.0f,        0.0f,  -1.79999995f,  0.0f,          4.0f, 0.0f,
                             0.600000024f, -3.20000005f, -8.5f,       6.0f,  0.0872664005f, 0.0f};
f32 x3_gCamShotStreamC59[30] = {2.0f,  512.0f, 3.0f, 0.0f, 0.0f,        -1.0f, 0.0f,  4.0f, 0.0f,          -6.5f,
                             -0.5f, -5.5f,  6.0f, 0.0f, 5.0f,        4.0f,  50.0f, 3.0f, 0.0f,          0.0f,
                             -1.5f, 0.0f,   4.0f, 0.0f, 3.79999995f, -3.0f, -9.0f, 6.0f, 0.0872664005f, 0.0f};
f32 x3_gCamShotStreamC85[30] = {2.0f,          17920.0f, 3.0f, 1.0f, 0.0f, -1.0f, 0.0f,  4.0f, 0.0f,          -3.0f,
                             0.200000003f,  7.0f,     6.0f, 0.0f, 5.0f, 4.0f,  90.0f, 3.0f, 1.0f,          0.0f,
                             -0.699999988f, 0.0f,     4.0f, 0.0f, 2.5f, 1.0f,  10.0f, 6.0f, -0.139626235f, 0.0f};
f32 x3_gCamShotStreamC852[30] = {2.0f,        17920.0f, 3.0f,  1.0f,  0.0f,          -1.5f, 0.0f, 4.0f,
                              1.0f,        1.5f,     0.0f,  10.0f, 6.0f,          0.0f,  5.0f, 4.0f,
                              90.0f,       3.0f,     1.0f,  0.0f,  -0.800000012f, 0.0f,  4.0f, 0.0f,
                              2.70000005f, 1.0f,     10.0f, 6.0f,  -0.139626235f, 0.0f};
f32 x3_gCamShotStreamC86[30] = {2.0f,          1536.0f, 3.0f, 1.0f, 0.0f, -0.200000003f, 0.0f,   4.0f, 1.0f,         -6.0f,
                             1.20000005f,   -6.5f,   6.0f, 0.0f, 5.0f, 4.0f,          80.0f,  3.0f, 1.0f,         0.0f,
                             -0.200000003f, 0.0f,    4.0f, 1.0f, 1.5f, 0.0f,          -10.0f, 6.0f, 0.139626235f, 0.0f};
f32 x3_gCamShotStreamC862[30] = {2.0f,         1536.0f, 3.0f, 1.0f, 0.0f, -0.200000003f, 0.0f,   4.0f, 1.0f,         1.0f,
                              0.800000012f, -5.0f,   6.0f, 0.0f, 5.0f, 4.0f,          80.0f,  3.0f, 1.0f,         0.0f,
                              0.0f,         0.0f,    4.0f, 1.0f, 1.0f, 0.300000012f,  -10.0f, 6.0f, 0.139626235f, 0.0f};
f32 x3_gCamShotStreamC87[26] = {2.0f,          17920.0f,      3.0f,  0.0f, 0.0f, -0.800000012f, 0.0f,  4.0f, 0.0f,
                             1.5f,          -0.800000012f, -3.0f, 5.0f, 4.0f, 110.0f,        3.0f,  0.0f, 0.0f,
                             -0.699999988f, 0.0f,          4.0f,  0.0f, 1.5f, 0.300000012f,  -3.0f, 0.0f};
f32 x3_gCamShotStreamC88[26] = {2.0f,          17920.0f, 3.0f,  0.0f, 0.0f, -0.699999988f, 0.0f,  4.0f, 0.0f,
                             -5.5f,         0.0f,     -5.5f, 5.0f, 4.0f, 110.0f,        3.0f,  0.0f, 0.0f,
                             -0.800000012f, 0.0f,     4.0f,  0.0f, 4.0f, 2.0f,          -6.0f, 0.0f};
f32 x3_gCamShotStreamC872[26] = {2.0f,          17920.0f,      3.0f, 1.0f, 0.0f, -0.800000012f, 0.0f, 4.0f, 1.0f,
                              1.5f,          -0.800000012f, 3.0f, 5.0f, 4.0f, 110.0f,        3.0f, 1.0f, 0.0f,
                              -0.699999988f, 0.0f,          4.0f, 1.0f, 1.5f, 0.300000012f,  3.0f, 0.0f};
f32 x3_gCamShotStreamC882[26] = {2.0f,          17920.0f, 3.0f, 1.0f, 0.0f, -0.699999988f, 0.0f, 4.0f, 1.0f,
                              -5.5f,         0.0f,     5.5f, 5.0f, 4.0f, 110.0f,        3.0f, 1.0f, 0.0f,
                              -0.800000012f, 0.0f,     4.0f, 1.0f, 4.0f, 2.0f,          6.0f, 0.0f};
f32 x3_gCamShotStreamC90[26] = {2.0f,  512.0f,        3.0f,  0.0f, 0.0f,         -0.5f,         -0.300000012f, 4.0f, 0.0f,
                             1.5f,  3.0f,          -5.5f, 5.0f, 4.0f,         50.0f,         3.0f,          0.0f, 0.0f,
                             -0.5f, -0.300000012f, 4.0f,  0.0f, 0.899999976f, -0.899999976f, -1.5f,         0.0f};
f32 x3_gCamShotStreamC91[26] = {
    2.0f, 1024.0f, 3.0f, 0.0f, 0.0f, -0.5f, -0.0500000007f, 4.0f, 0.0f, 2.5f,         0.5f,         -6.19999981f, 5.0f,
    4.0f, 45.0f,   3.0f, 0.0f, 0.0f, -0.5f, -0.0500000007f, 4.0f, 0.0f, -4.69999981f, -1.10000002f, -1.85000002f, 0.0f};
f32 x3_gCamShotStreamC93[54] = {
    2.0f,          768.0f,        3.0f,         0.0f, 0.0f,          -0.25f,        0.0f,         4.0f, 0.0f,
    3.5f,          -1.5f,         -2.70000005f, 5.0f, 4.0f,          35.0f,         3.0f,         0.0f, 0.150000006f,
    -0.25f,        0.0f,          4.0f,         0.0f, -0.800000012f, -0.5f,         -2.70000005f, 1.0f, 25.0f,
    2.0f,          768.0f,        3.0f,         0.0f, 0.0500000007f, -0.300000012f, 0.0f,         4.0f, 0.0f,
    -1.0f,         -0.300000012f, -2.8499999f,  5.0f, 7.0f,          30.0f,         3.0f,         0.0f, 0.0500000007f,
    -0.300000012f, 0.0f,          4.0f,         0.0f, -0.100000001f, -0.550000012f, -1.20000005f, 0.0f, 0.0f};
f32 x3_gCamShotStreamC95[28] = {1.0f, 40.0f, 2.0f,   1792.0f,      3.0f,          0.0f,          0.0f,
                             0.0f, 0.0f,  4.0f,   0.0f,         -0.200000003f, 3.0f,          0.200000003f,
                             5.0f, 8.0f,  170.0f, 3.0f,         0.0f,          0.0f,          0.0f,
                             0.0f, 4.0f,  0.0f,   0.300000012f, 12.0f,         -0.200000003f, 0.0f};
f32 x3_gCamShotStreamC96[28] = {1.0f,  30.0f, 2.0f,  1536.0f, 3.0f,  0.0f,  0.0f,   -1.0f, 0.0f, 4.0f,
                             0.0f,  4.0f,  10.0f, -16.0f,  5.0f,  1.0f,  170.0f, 3.0f,  0.0f, 0.0f,
                             -1.0f, 0.0f,  4.0f,  0.0f,    -4.0f, 10.0f, -16.0f, 0.0f};
f32 x3_gCamShotStreamR2000[26] = {2.0f, 1552.0f, 3.0f, 0.0f, 0.0f, 0.0f,  0.0f, 4.0f, 0.0f, 0.0f, 150.0f, 110.0f, 5.0f,
                               4.0f, 55.0f,   3.0f, 0.0f, 0.0f, -1.5f, 0.0f, 4.0f, 0.0f, 0.0f, -1.0f,  55.0f,  0.0f};
f32 x3_gCamShotStreamR70[14] = {2.0f, 0.0f, 3.0f, 0.0f,  0.0f,  -2.29999995f, 0.0f,
                             4.0f, 0.0f, 3.0f, -4.5f, -7.0f, 0.0f,         0.0f};
f32 x3_gCamShotStreamR80[28] = {2.0f,        0.0f,  3.0f, 0.0f,  0.0f,  -3.0f, 0.0f,   4.0f, 0.0f, 7.5f,
                             3.20000005f, -5.5f, 1.0f, 14.0f, 5.0f,  4.0f,  11.0f,  3.0f, 0.0f, 0.0f,
                             -3.5f,       0.0f,  4.0f, 0.0f,  19.0f, 12.5f, -14.0f, 0.0f};
f32 x3_gCamShotStreamR81[28] = {2.0f,  0.0f,   3.0f, 0.0f,  0.0f,  -3.0f, 0.0f,   4.0f, 0.0f, 6.0f,
                             -4.0f, -11.0f, 1.0f, 14.0f, 5.0f,  4.0f,  11.0f,  3.0f, 0.0f, 0.0f,
                             -3.0f, 0.0f,   4.0f, 0.0f,  12.0f, -8.0f, -22.0f, 0.0f};
f32 x3_gCamShotStreamR82[28] = {2.0f,  0.0f,   3.0f, 0.0f,  0.0f, -2.0f, 0.0f,  4.0f, 0.0f, 8.30000019f,
                             -8.0f, -19.0f, 1.0f, 14.0f, 5.0f, 4.0f,  11.0f, 3.0f, 0.0f, 0.0f,
                             -2.5f, 0.0f,   4.0f, 0.0f,  4.0f, -7.0f, -9.0f, 0.0f};
f32 x3_gCamShotStreamR02[26] = {2.0f,         98313.0f, 3.0f,  0.5f, 0.0f, -1.29999995f, 0.0f,  4.0f, 0.5f,
                             3.0f,         -0.5f,    10.0f, 5.0f, 1.0f, 10.0f,        3.0f,  0.5f, 0.0f,
                             -1.29999995f, 0.0f,     4.0f,  0.5f, 3.0f, -0.5f,        10.0f, 0.0f};
f32 x3_gCamShotStreamR03[26] = {2.0f,  102409.0f, 3.0f, 0.400000006f, 0.0f, -3.0f, 0.0f, 4.0f,         0.400000006f,
                             7.0f,  3.0f,      7.5f, 5.0f,         1.0f, 10.0f, 3.0f, 0.400000006f, 0.0f,
                             -3.0f, 0.0f,      4.0f, 0.400000006f, 7.0f, 3.0f,  7.5f, 0.0f};
f32 x3_gCamShotStreamR04[26] = {2.0f, 102409.0f, 3.0f, 0.5f, 0.0f, 2.0f, 0.0f, 4.0f, 0.5f, 2.5f, 1.5f, 2.0f, 5.0f,
                             1.0f, 10.0f,     3.0f, 0.5f, 0.0f, 2.0f, 0.0f, 4.0f, 0.5f, 2.5f, 1.5f, 2.0f, 0.0f};
f32 x3_gCamShotStreamCompact[14] = {2.0f, 37123.0f, 3.0f, 0.349999994f, 0.0f,  -3.0f, 0.0f,
                                 4.0f, 0.0f,     3.5f, 2.0f,         20.0f, 0.0f,  0.0f};

CamShotEntry x3_gCamShotEntryC15 = {x3_gCamShotStreamC15, x3_gCamShotNameC15};
CamShotEntry x3_gCamShotEntryC16 = {x3_gCamShotStreamC16, x3_gCamShotNameC16};
CamShotEntry x3_gCamShotEntryC17 = {x3_gCamShotStreamC17, x3_gCamShotNameC17};
CamShotEntry x3_gCamShotEntryC20 = {x3_gCamShotStreamC20, x3_gCamShotNameC20};
CamShotEntry x3_gCamShotEntryC03 = {x3_gCamShotStreamC03, x3_gCamShotNameC03};
CamShotEntry x3_gCamShotEntryC05 = {x3_gCamShotStreamC05, x3_gCamShotNameC05};
CamShotEntry x3_gCamShotEntryC04 = {x3_gCamShotStreamC04, x3_gCamShotNameC04};
CamShotEntry x3_gCamShotEntryC06 = {x3_gCamShotStreamC06, x3_gCamShotNameC06};
CamShotEntry x3_gCamShotEntryC02 = {x3_gCamShotStreamC02, x3_gCamShotNameC02};
CamShotEntry x3_gCamShotEntryC23 = {x3_gCamShotStreamC23, x3_gCamShotNameC23};
CamShotEntry x3_gCamShotEntryC25 = {x3_gCamShotStreamC25, x3_gCamShotNameC25};
CamShotEntry x3_gCamShotEntryC26 = {x3_gCamShotStreamC26, x3_gCamShotNameC26};
CamShotEntry x3_gCamShotEntryC27 = {x3_gCamShotStreamC27, x3_gCamShotNameC27};
CamShotEntry x3_gCamShotEntryC33 = {x3_gCamShotStreamC33, x3_gCamShotNameC33};
CamShotEntry x3_gCamShotEntryC36 = {x3_gCamShotStreamC36, x3_gCamShotNameC36};
CamShotEntry x3_gCamShotEntryC35 = {x3_gCamShotStreamC35, x3_gCamShotNameC35};
CamShotEntry x3_gCamShotEntryC37 = {x3_gCamShotStreamC37, x3_gCamShotNameC37};
CamShotEntry x3_gCamShotEntryC07 = {x3_gCamShotStreamC07, x3_gCamShotNameC07};
CamShotEntry x3_gCamShotEntryC08 = {x3_gCamShotStreamC08, x3_gCamShotNameC08};
CamShotEntry x3_gCamShotEntryC09 = {x3_gCamShotStreamC09, x3_gCamShotNameC09};
CamShotEntry x3_gCamShotEntryC072 = {x3_gCamShotStreamC072, x3_gCamShotNameC072};
CamShotEntry x3_gCamShotEntryC082 = {x3_gCamShotStreamC082, x3_gCamShotNameC082};
CamShotEntry x3_gCamShotEntryC10 = {x3_gCamShotStreamC10, x3_gCamShotNameC10};
CamShotEntry x3_gCamShotEntryC11 = {x3_gCamShotStreamC11, x3_gCamShotNameC11};
CamShotEntry x3_gCamShotEntryC12 = {x3_gCamShotStreamC12, x3_gCamShotNameC12};
CamShotEntry x3_gCamShotEntryC13 = {x3_gCamShotStreamC13, x3_gCamShotNameC13};
CamShotEntry x3_gCamShotEntryC60 = {x3_gCamShotStreamC60, x3_gCamShotNameC60};
CamShotEntry x3_gCamShotEntryC61 = {x3_gCamShotStreamC61, x3_gCamShotNameC61};
CamShotEntry x3_gCamShotEntryC62 = {x3_gCamShotStreamC62, x3_gCamShotNameC62};
CamShotEntry x3_gCamShotEntryC70 = {x3_gCamShotStreamC70, x3_gCamShotNameC70};
CamShotEntry x3_gCamShotEntryC71 = {x3_gCamShotStreamC71, x3_gCamShotNameC71};
CamShotEntry x3_gCamShotEntryC40 = {x3_gCamShotStreamC40, x3_gCamShotNameC40};
CamShotEntry x3_gCamShotEntryC41 = {x3_gCamShotStreamC41, x3_gCamShotNameC41};
CamShotEntry x3_gCamShotEntryC45 = {x3_gCamShotStreamC45, x3_gCamShotNameC45};
CamShotEntry x3_gCamShotEntryC46 = {x3_gCamShotStreamC46, x3_gCamShotNameC46};
CamShotEntry x3_gCamShotEntryC50 = {x3_gCamShotStreamC50, x3_gCamShotNameC50};
CamShotEntry x3_gCamShotEntryC51 = {x3_gCamShotStreamC51, x3_gCamShotNameC51};
CamShotEntry x3_gCamShotEntryC502 = {x3_gCamShotStreamC502, x3_gCamShotNameC502};
CamShotEntry x3_gCamShotEntryC512 = {x3_gCamShotStreamC512, x3_gCamShotNameC512};
CamShotEntry x3_gCamShotEntryC503 = {x3_gCamShotStreamC503, x3_gCamShotNameC503};
CamShotEntry x3_gCamShotEntryC513 = {x3_gCamShotStreamC513, x3_gCamShotNameC513};
CamShotEntry x3_gCamShotEntryC52 = {x3_gCamShotStreamC52, x3_gCamShotNameC52};
CamShotEntry x3_gCamShotEntryC53 = {x3_gCamShotStreamC53, x3_gCamShotNameC53};
CamShotEntry x3_gCamShotEntryC55 = {x3_gCamShotStreamC55, x3_gCamShotNameC55};
CamShotEntry x3_gCamShotEntryC56 = {x3_gCamShotStreamC56, x3_gCamShotNameC56};
CamShotEntry x3_gCamShotEntryC58 = {x3_gCamShotStreamC58, x3_gCamShotNameC58};
CamShotEntry x3_gCamShotEntryC59 = {x3_gCamShotStreamC59, x3_gCamShotNameC59};
CamShotEntry x3_gCamShotEntryC85 = {x3_gCamShotStreamC85, x3_gCamShotNameC85};
CamShotEntry x3_gCamShotEntryC852 = {x3_gCamShotStreamC852, x3_gCamShotNameC852};
CamShotEntry x3_gCamShotEntryC86 = {x3_gCamShotStreamC86, x3_gCamShotNameC86};
CamShotEntry x3_gCamShotEntryC862 = {x3_gCamShotStreamC862, x3_gCamShotNameC862};
CamShotEntry x3_gCamShotEntryC87 = {x3_gCamShotStreamC87, x3_gCamShotNameC87};
CamShotEntry x3_gCamShotEntryC88 = {x3_gCamShotStreamC88, x3_gCamShotNameC88};
CamShotEntry x3_gCamShotEntryC872 = {x3_gCamShotStreamC872, x3_gCamShotNameC872};
CamShotEntry x3_gCamShotEntryC882 = {x3_gCamShotStreamC882, x3_gCamShotNameC882};
CamShotEntry x3_gCamShotEntryC90 = {x3_gCamShotStreamC90, x3_gCamShotNameC90};
CamShotEntry x3_gCamShotEntryC91 = {x3_gCamShotStreamC91, x3_gCamShotNameC91};
CamShotEntry x3_gCamShotEntryC93 = {x3_gCamShotStreamC93, x3_gCamShotNameC93};
CamShotEntry x3_gCamShotEntryC95 = {x3_gCamShotStreamC95, x3_gCamShotNameC95};
CamShotEntry x3_gCamShotEntryC96 = {x3_gCamShotStreamC96, x3_gCamShotNameC96};
CamShotEntry x3_gCamShotEntryR2000 = {x3_gCamShotStreamR2000, x3_gCamShotNameR2000};
CamShotEntry x3_gCamShotEntryR70 = {x3_gCamShotStreamR70, x3_gCamShotNameR70};
CamShotEntry x3_gCamShotEntryR80 = {x3_gCamShotStreamR80, x3_gCamShotNameR80};
CamShotEntry x3_gCamShotEntryR81 = {x3_gCamShotStreamR81, x3_gCamShotNameR81};
CamShotEntry x3_gCamShotEntryR82 = {x3_gCamShotStreamR82, x3_gCamShotNameR82};
CamShotEntry x3_gCamShotEntryR02 = {x3_gCamShotStreamR02, x3_gCamShotNameR02};
CamShotEntry x3_gCamShotEntryR03 = {x3_gCamShotStreamR03, x3_gCamShotNameR03};
CamShotEntry x3_gCamShotEntryR04 = {x3_gCamShotStreamR04, x3_gCamShotNameR04};

CamShotEntry *x3_gCamShotTargetSecondaryEntries[4] = {&x3_gCamShotEntryC15, &x3_gCamShotEntryC16, &x3_gCamShotEntryC17, 0};
CamShotEntry *x3_gCamShotTargetPrimaryEntries[2] = {&x3_gCamShotEntryC20, 0};
CamShotEntry *x3_gCamShotSlotPairNoLevelLowSlotEntries[4] = {&x3_gCamShotEntryC04, &x3_gCamShotEntryC06, &x3_gCamShotEntryC05, 0};
CamShotEntry *x3_gCamShotSlotPairNoLevelHighSlotEntries[4] = {&x3_gCamShotEntryC03, &x3_gCamShotEntryC02, 0, 0};
CamShotEntry *x3_gCamShotSlotPairLowLevelLowSlotEntries[4] = {&x3_gCamShotEntryC26, &x3_gCamShotEntryC25, 0, 0};
CamShotEntry *x3_gCamShotSlotPairLowLevelHighSlotEntries[4] = {&x3_gCamShotEntryC23, &x3_gCamShotEntryC27, 0, 0};
CamShotEntry *x3_gCamShotSlotPairHighLevelLowSlotEntries[4] = {&x3_gCamShotEntryC35, &x3_gCamShotEntryC36, 0, 0};
CamShotEntry *x3_gCamShotSlotPairHighLevelHighSlotEntries[4] = {&x3_gCamShotEntryC33, &x3_gCamShotEntryC37, 0, 0};
CamShotEntry *x3_gCamShotLowSlotEntries[4] = {&x3_gCamShotEntryC07, &x3_gCamShotEntryC08, &x3_gCamShotEntryC09, 0};
CamShotEntry *x3_gCamShotHighSlotEntries[4] = {&x3_gCamShotEntryC072, &x3_gCamShotEntryC082, 0, 0};
CamShotEntry *x3_gCamShotIndexFallbackLowSlotEntries[4] = {&x3_gCamShotEntryC10, &x3_gCamShotEntryC11, 0, 0};
CamShotEntry *x3_gCamShotIndexFallbackHighSlotEntries[4] = {&x3_gCamShotEntryC12, &x3_gCamShotEntryC13, 0, 0};
CamShotEntry *x3_gCamShotScoredNoLevelEntries[2] = {&x3_gCamShotEntryC60, 0};
CamShotEntry *x3_gCamShotScoredLowLevelEntries[2] = {&x3_gCamShotEntryC61, 0};
CamShotEntry *x3_gCamShotScoredHighLevelEntries[2] = {&x3_gCamShotEntryC62, 0};
CamShotEntry *x3_gCamShotTargetTertiaryEntries[6] = {&x3_gCamShotEntryC70, &x3_gCamShotEntryC71, 0, 0, 0, 0};
CamShotEntry *x3_gCamShotTargetLatchedEntries[4] = {&x3_gCamShotEntryC40, &x3_gCamShotEntryC41, 0, 0};
CamShotEntry *x3_gCamShotTargetLatchedSecondEntries[4] = {&x3_gCamShotEntryC45, &x3_gCamShotEntryC46, 0, 0};
CamShotEntry *x3_gCamShotLevelTierAZeroEntries[4] = {&x3_gCamShotEntryC50, &x3_gCamShotEntryC51, 0, 0};
CamShotEntry *x3_gCamShotLevelTierALowEntries[4] = {&x3_gCamShotEntryC502, &x3_gCamShotEntryC512, 0, 0};
CamShotEntry *x3_gCamShotLevelTierAHighEntries[4] = {&x3_gCamShotEntryC503, &x3_gCamShotEntryC513, 0, 0};
CamShotEntry *x3_gCamShotLevelTierBZeroEntries[4] = {&x3_gCamShotEntryC52, &x3_gCamShotEntryC53, 0, 0};
CamShotEntry *x3_gCamShotLevelTierBLowEntries[4] = {&x3_gCamShotEntryC55, &x3_gCamShotEntryC56, 0, 0};
CamShotEntry *x3_gCamShotLevelTierBHighEntries[4] = {&x3_gCamShotEntryC58, &x3_gCamShotEntryC59, 0, 0};
CamShotEntry *x3_gCamShotBandTierAFallbackHighSlotEntries[4] = {&x3_gCamShotEntryC85, &x3_gCamShotEntryC852, 0, 0};
CamShotEntry *x3_gCamShotBandTierAFallbackLowSlotEntries[4] = {&x3_gCamShotEntryC86, &x3_gCamShotEntryC862, 0, 0};
CamShotEntry *x3_gCamShotBandTierBFallbackSameSideEntries[4] = {&x3_gCamShotEntryC87, &x3_gCamShotEntryC88, 0, 0};
CamShotEntry *x3_gCamShotBandTierBFallbackOtherSideEntries[4] = {&x3_gCamShotEntryC872, &x3_gCamShotEntryC882, 0, 0};
CamShotEntry *x3_gCamShotTargetIfSetEntries[4] = {&x3_gCamShotEntryC90, &x3_gCamShotEntryC91, &x3_gCamShotEntryC93, 0};
CamShotEntry *x3_gCamShotNotAllFlaggedEntries[2] = {&x3_gCamShotEntryC95, 0};
CamShotEntry *x3_gCamShotAllFlaggedEntries[2] = {&x3_gCamShotEntryC96, 0};
CamShotEntry *x3_gCamShotScaledEntries[2] = {&x3_gCamShotEntryR2000, 0};
CamShotEntry *x3_gCamShotRandomListR70[2] = {&x3_gCamShotEntryR70, 0};
CamShotEntry *x3_gCamShotRandomListR80[4] = {&x3_gCamShotEntryR80, &x3_gCamShotEntryR81, &x3_gCamShotEntryR82, 0};

unsigned char x3_gScratchWindowViewport[16]; /* gCameraWaveSavedEdgeX and gCameraWaveSavedEdgeY (tu265) are its words at +8
                                             and +12 */
unsigned char x3_gScratchWindowSourceSize[16];

extern void *x3_gBattleCamShotRandomClearATable[];
extern void *x3_gBattleCamShotSpecialLine[];
extern void *x3_gBattleCamShotLines[];
void *x3_actorSlotGetActor(s32 slot);

/* Picks a shot from gBattleCamShotLines that differs from the last one played and starts it.
 * When the special shot gBattleCamShotSpecialLine is picked, both actor slots are looked up first.
 * kept: the null-actor guard decides where firstActor lives across the second actorSlotGetActor call. */
void x3_camShotPlayRandomLine(s32 firstActorSlot, s32 secondActorSlot) {
    s32 pickedShot;
    void *firstActor;
    void *secondActor;

    gBattleCamShotControl.shotFlags |= 1;
    do {
        pickedShot = x3_camShotPickRandom(x3_gBattleCamShotLines);
        if (pickedShot == (s32)x3_gBattleCamShotSpecialLine) {
            firstActor = x3_actorSlotGetActor(firstActorSlot);
            secondActor = x3_actorSlotGetActor(secondActorSlot);
            if (firstActor == 0 || secondActor == 0) {
                secondActor = 0;
            }
        }
    } while (gBattleCamShotControl.lastLineId == pickedShot);
    gBattleCamShotControl.queue = x3_gBattleCamShotLines;
    x3_camShotApplyPicked(pickedShot, firstActorSlot, secondActorSlot);
    gBattleCamShotControl.lastLineId = pickedShot;
}

/* Clears shot flag bit 0, then starts a random shot of gBattleCamShotRandomClearATable that differs from the last one.
 */
void x3_camShotSubmitRandomClearA(s32 firstActorSlot, s32 secondActorSlot) {
    s32 pickedShot;

    gBattleCamShotControl.shotFlags &= 0xFE;
    do {
        pickedShot = x3_camShotPickRandom(x3_gBattleCamShotRandomClearATable);
    } while (gBattleCamShotControl.lastLineId == pickedShot);
    gBattleCamShotControl.queue = x3_gBattleCamShotRandomClearATable;
    x3_camShotApplyPicked(pickedShot, firstActorSlot, secondActorSlot);
    gBattleCamShotControl.lastLineId = pickedShot;
}

s32 x3_actorSlotGetExtent(s32 slot);

typedef struct BattleActorSlots {
    u8 battleMode;
    u8 firstActorSlot;
    u8 secondActorSlot;
} BattleActorSlots;

extern unsigned char x3_gBattleModeActors[];

#define gBattleActorSlots (*(BattleActorSlots *)x3_gBattleModeActors)

extern void *x3_gBattleCamShotModeTableDefault[];
extern void *x3_gBattleCamShotModeTableExtent[];
extern void *x3_gBattleCamShotEntryR26[];

/* Mode shot: does nothing while shot flag bit 0 is set. Otherwise it picks a shot from one of two lists by the
 * two actors' extents (0xAF and 0xAB are the two values that select the second list), never repeats the last
 * pick, and starts it through camShotApplyPicked. */
void x3_camShotSubmitModeShot(void) {
    s32 firstExtent;
    s32 secondExtent;
    void **shotTable;
    s32 pickedShot;
    s32 shotFlags;

    shotFlags = gBattleCamShotControl.shotFlags;
    if (shotFlags & 1) {
        return;
    }
    firstExtent = x3_actorSlotGetExtent(gBattleActorSlots.firstActorSlot);
    secondExtent = x3_actorSlotGetExtent(gBattleActorSlots.secondActorSlot);
    if (firstExtent != 0xAF && firstExtent != 0xAB && secondExtent != 0xAF && secondExtent != 0xAB) {
        shotTable = x3_gBattleCamShotModeTableDefault;
    } else {
        shotTable = x3_gBattleCamShotModeTableExtent;
    }
    do {
        pickedShot = x3_camShotPickRandom(shotTable);
        if (pickedShot == (s32)x3_gBattleCamShotEntryR26) {
            if (x3_actorSlotGetActor(gBattleActorSlots.secondActorSlot) == 0) {
                return;
            }
        }
    } while (gBattleCamShotControl.lastModeLineId == pickedShot);
    gBattleCamShotControl.queue = shotTable;
    x3_camShotApplyPicked(pickedShot, gBattleActorSlots.firstActorSlot, gBattleActorSlots.secondActorSlot);
    gBattleCamShotControl.lastModeLineId = pickedShot;
}

extern void *x3_gBattleCamShotFixedClearATable[];

/* Clears shot flag bit 0, then submits the shot list gBattleCamShotFixedClearATable through camShotSubmitRandom. */
void x3_camShotSubmitFixedClearA(s32 firstActorSlot, s32 secondActorSlot) {
    gBattleCamShotControl.shotFlags &= 0xFE;
    x3_camShotSubmitRandom(x3_gBattleCamShotFixedClearATable, firstActorSlot, secondActorSlot);
}

extern void *x3_gBattleCamShotFixedSetBTable[];

/* Sets shot flag bit 0, then submits the shot list gBattleCamShotFixedSetBTable through camShotSubmitRandom. */
void x3_camShotSubmitFixedSetB(s32 firstActorSlot, s32 secondActorSlot) {
    gBattleCamShotControl.shotFlags |= 1;
    x3_camShotSubmitRandom(x3_gBattleCamShotFixedSetBTable, firstActorSlot, secondActorSlot);
}

extern void *x3_gBattleCamShotRandomClearBTable[];

/* Starts a random shot of gBattleCamShotRandomClearBTable that differs from the last one, remembers the list, then
 * clears shot flag bit 0. */
void x3_camShotSubmitRandomClearB(s32 firstActorSlot, s32 secondActorSlot) {
    s32 pickedShot;

    do {
        pickedShot = x3_camShotPickRandom(x3_gBattleCamShotRandomClearBTable);
    } while (gBattleCamShotControl.lastLineId == pickedShot);
    gBattleCamShotControl.queue = x3_gBattleCamShotRandomClearBTable;
    gBattleCamShotControl.shotFlags &= 0xFE;
    x3_camShotApplyPicked(pickedShot, firstActorSlot, secondActorSlot);
    gBattleCamShotControl.lastLineId = pickedShot;
}

extern void *x3_gBattleCamShotRandomSetCTable[];

/* Starts a random shot of gBattleCamShotRandomSetCTable that differs from the last one, remembers the list, then sets
 * shot flag bit 0. */
void x3_camShotSubmitRandomSetC(s32 firstActorSlot, s32 secondActorSlot) {
    s32 pickedShot;

    do {
        pickedShot = x3_camShotPickRandom(x3_gBattleCamShotRandomSetCTable);
    } while (gBattleCamShotControl.lastLineId == pickedShot);
    gBattleCamShotControl.queue = x3_gBattleCamShotRandomSetCTable;
    gBattleCamShotControl.shotFlags |= 1;
    x3_camShotApplyPicked(pickedShot, firstActorSlot, secondActorSlot);
    gBattleCamShotControl.lastLineId = pickedShot;
}

/* Shot names (" r05", " r26": a 0xC0C0400C header word and the name) and the short names used by the shot lists. */
const unsigned int x3_gBattleCamShotTagR05[4] = {0xC0C0400C, 0x35307220, 0, 0};

const unsigned int x3_gBattleCamShotTagR26[4] = {0xC0C0400C, 0x36327220, 0, 0};

const char x3_gBattleCamShotNameR302[8] = "r302";

const char x3_gBattleCamShotNameR312[8] = "r312";

extern char x3_gBattleCamShotNameR06[];
extern char x3_gBattleCamShotNameR23[];
extern char x3_gBattleCamShotNameR24[];
extern char x3_gBattleCamShotNameR27[];
extern char x3_gBattleCamShotNameR28[];
extern char x3_gBattleCamShotNameR29[];
extern char x3_gBattleCamShotNameR30[];
extern char x3_gBattleCamShotNameR31[];
extern char x3_gBattleCamShotNameR32[];
extern char x3_gBattleCamShotNameR33[];
extern char x3_gBattleCamShotNameR34[];
extern char x3_gBattleCamShotNameR35[];
extern char x3_gBattleCamShotNameR36[];
extern char x3_gBattleCamShotNameR37[];
extern char x3_gBattleCamShotNameR38[];

void *x3_gBattleCamShotSpecialLine[2] = {x3_gCamShotStreamCompact, x3_gBattleCamShotTagR05};

float x3_gBattleCamShotRShotStreamR06[26] = {
    2.0f, 98313.0f, 3.0f, 0.449999988f, 0.0f, -1.79999995f, 0.0f, 4.0f, 0.400000006f, 1.70000005f, -1.5f, 8.5f, 5.0f,
    1.0f, 10.0f,    3.0f, 0.449999988f, 0.0f, -1.79999995f, 0.0f, 4.0f, 0.400000006f, 1.70000005f, -1.5f, 8.5f, 0.0f};

void *x3_gBattleCamShotEntryR06[2] = {x3_gBattleCamShotRShotStreamR06, x3_gBattleCamShotNameR06};

void *x3_gBattleCamShotLines[6] = {&x3_gCamShotEntryR02,         &x3_gCamShotEntryR03,      &x3_gCamShotEntryR04,
                                x3_gBattleCamShotSpecialLine, x3_gBattleCamShotEntryR06, 0};

void *x3_gBattleCamShotRandomClearATable[6] = {
    &x3_gCamShotEntryR02, &x3_gCamShotEntryR03, &x3_gCamShotEntryR04, x3_gBattleCamShotEntryR06, 0, 0};

float x3_gBattleCamShotRShotStreamR23[14] = {2.0f, 32769.0f,     3.0f,  0.5f,  0.0f,  -2.0f, 0.0f,
                                          4.0f, 0.200000003f, 17.5f, -5.0f, 20.0f, 0.0f,  0.0f};

void *x3_gBattleCamShotEntryR23[2] = {x3_gBattleCamShotRShotStreamR23, x3_gBattleCamShotNameR23};

float x3_gBattleCamShotRShotStreamR24[14] = {2.0f, 129.0f,       3.0f,  0.600000024f, 0.0f,   -2.5f, 0.0f,
                                          4.0f, 0.800000012f, 21.0f, -2.29999995f, -20.0f, 0.0f,  0.0f};

void *x3_gBattleCamShotEntryR24[2] = {x3_gBattleCamShotRShotStreamR24, x3_gBattleCamShotNameR24};

float x3_gBattleCamShotRShotStreamR26[14] = {2.0f, 2050.0f,      3.0f,  0.699999988f, 0.0f,  -3.0f, 0.0f,
                                          4.0f, 0.699999988f, 25.0f, -16.5f,       -4.0f, 0.0f,  0.0f};

void *x3_gBattleCamShotEntryR26[2] = {x3_gBattleCamShotRShotStreamR26, x3_gBattleCamShotTagR26};

float x3_gBattleCamShotRShotStreamR27[14] = {2.0f, 32769.0f, 3.0f,  0.300000012f, 0.0f,  -3.0f, 0.0f,
                                          4.0f, 0.5f,     10.5f, 7.55000019f,  21.5f, 0.0f,  0.0f};

void *x3_gBattleCamShotEntryR27[2] = {x3_gBattleCamShotRShotStreamR27, x3_gBattleCamShotNameR27};

float x3_gBattleCamShotRShotStreamR28[26] = {2.0f,  2048.0f, 3.0f,  0.5f, 0.0f,  -2.5f,  0.0f,  4.0f, 0.0f,
                                          25.0f, -13.0f,  35.0f, 5.0f, 4.0f,  15.0f,  3.0f,  0.5f, 0.0f,
                                          -2.5f, 0.0f,    4.0f,  0.0f, 16.0f, -12.0f, 20.0f, 0.0f};

void *x3_gBattleCamShotEntryR28[2] = {x3_gBattleCamShotRShotStreamR28, x3_gBattleCamShotNameR28};

float x3_gBattleCamShotRShotStreamR29[26] = {
    2.0f, 2048.0f, 3.0f, 0.300000012f, 0.0f, -3.0f, 0.0f, 4.0f, 0.5f, 15.5f, -2.0f, -6.30000019f, 5.0f,
    4.0f, 25.0f,   3.0f, 0.600000024f, 0.0f, -3.0f, 0.0f, 4.0f, 1.0f, 26.0f, -1.5f, 7.5f,         0.0f};

void *x3_gBattleCamShotEntryR29[2] = {x3_gBattleCamShotRShotStreamR29, x3_gBattleCamShotNameR29};

void *x3_gBattleCamShotModeTableDefault[8] = {x3_gBattleCamShotEntryR23,
                                           x3_gBattleCamShotEntryR24,
                                           x3_gBattleCamShotEntryR26,
                                           x3_gBattleCamShotEntryR27,
                                           x3_gBattleCamShotEntryR28,
                                           x3_gBattleCamShotEntryR29,
                                           0,
                                           0};

void *x3_gBattleCamShotModeTableExtent[6] = {
    x3_gBattleCamShotEntryR23, x3_gBattleCamShotEntryR27, x3_gBattleCamShotEntryR28, x3_gBattleCamShotEntryR29, 0, 0};

float x3_gBattleCamShotRShotStreamR30[14] = {2.0f, 6144.0f, 3.0f,  0.0f,  0.0f,   0.0f, 0.0f,
                                          4.0f, 0.0f,    12.5f, -5.0f, -70.0f, 0.0f, 0.0f};

void *x3_gBattleCamShotEntryR30[2] = {x3_gBattleCamShotRShotStreamR30, x3_gBattleCamShotNameR30};

float x3_gBattleCamShotRShotStreamR31[14] = {2.0f, 2048.0f, 3.0f,  0.0f,  0.0f,   -2.0f, 0.0f,
                                          4.0f, 0.0f,    10.0f, -7.0f, -40.0f, 0.0f,  0.0f};

void *x3_gBattleCamShotEntryR31[2] = {x3_gBattleCamShotRShotStreamR31, x3_gBattleCamShotNameR31};

float x3_gBattleCamShotRShotStreamR32[14] = {2.0f, 4099.0f, 3.0f, 0.5f, 0.0f,  -3.20000005f, 0.0f,
                                          4.0f, 0.0f,    4.5f, 0.5f, 28.0f, 0.0f,         0.0f};

void *x3_gBattleCamShotEntryR32[2] = {x3_gBattleCamShotRShotStreamR32, x3_gBattleCamShotNameR32};

void *x3_gBattleCamShotFixedClearATable[4] = {x3_gBattleCamShotEntryR30, x3_gBattleCamShotEntryR31, x3_gBattleCamShotEntryR32, 0};

float x3_gBattleCamShotRShotStreamR302[14] = {2.0f, 37123.0f, 3.0f, 0.349999994f, 0.0f,  -3.0f, 0.0f,
                                           4.0f, 0.0f,     3.5f, 1.0f,         18.0f, 0.0f,  0.0f};

void *x3_gBattleCamShotEntryR302[2] = {x3_gBattleCamShotRShotStreamR302, x3_gBattleCamShotNameR302};

float x3_gBattleCamShotRShotStreamR312[16] = {2.0f, 37123.0f, 3.0f,  0.300000012f, 0.0f, -3.0f,         0.0f, 4.0f,
                                           0.0f, 4.0f,     -1.5f, 20.0f,        6.0f, 0.0925023779f, 0.0f, 0.0f};

void *x3_gBattleCamShotEntryR312[2] = {x3_gBattleCamShotRShotStreamR312, x3_gBattleCamShotNameR312};

void *x3_gBattleCamShotFixedSetBTable[4] = {x3_gBattleCamShotEntryR302, x3_gBattleCamShotEntryR312, 0, 0};

float x3_gBattleCamShotRShotStreamR33[16] = {2.0f, 71681.0f, 3.0f,        0.349999994f, 0.0f, -3.0f,        0.0f, 4.0f,
                                          0.0f, 3.5f,     1.70000005f, 22.0f,        6.0f, 0.209439352f, 0.0f, 0.0f};

void *x3_gBattleCamShotEntryR33[2] = {x3_gBattleCamShotRShotStreamR33, x3_gBattleCamShotNameR33};

float x3_gBattleCamShotRShotStreamR34[16] = {2.0f, 69633.0f, 3.0f,  0.0f,   0.0f, -3.5f,         -5.5f, 4.0f,
                                          0.0f, 8.5f,     -4.0f, -35.0f, 6.0f, -0.209439352f, 0.0f,  0.0f};

void *x3_gBattleCamShotEntryR34[2] = {x3_gBattleCamShotRShotStreamR34, x3_gBattleCamShotNameR34};

float x3_gBattleCamShotRShotStreamR35[30] = {
    2.0f, 72192.0f, 3.0f, 0.0f, 0.0f, -3.5f, -5.5f, 4.0f, 0.0f, 3.0f, -4.0f,      -30.0f, 6.0f, -0.174532801f, 5.0f,
    4.0f, 25.0f,    3.0f, 0.5f, 0.0f, 3.0f,  0.0f,  4.0f, 1.0f, 3.0f, 2.4000001f, -17.0f, 6.0f, -0.174532801f, 0.0f};

void *x3_gBattleCamShotEntryR35[2] = {x3_gBattleCamShotRShotStreamR35, x3_gBattleCamShotNameR35};

void *x3_gBattleCamShotRandomClearBTable[4] = {x3_gBattleCamShotEntryR33, x3_gBattleCamShotEntryR34, x3_gBattleCamShotEntryR35, 0};

float x3_gBattleCamShotRShotStreamR36[16] = {2.0f, 4353.0f,     3.0f,        0.349999994f, 0.0f, -3.0f,        0.0f, 4.0f,
                                          0.0f, 3.70000005f, 1.70000005f, 19.0f,        6.0f, 0.174532801f, 0.0f, 0.0f};

void *x3_gBattleCamShotEntryR36[2] = {x3_gBattleCamShotRShotStreamR36, x3_gBattleCamShotNameR36};

float x3_gBattleCamShotRShotStreamR37[28] = {2.0f,  6144.0f, 3.0f, 0.0f,  0.0f, -3.0f, 0.0f,  4.0f, 0.0f, 3.79999995f,
                                          0.5f,  -19.0f,  1.0f, 40.0f, 5.0f, 7.0f,  5.0f,  3.0f, 1.0f, 0.0f,
                                          -3.0f, 0.0f,    4.0f, 1.0f,  3.0f, 1.0f,  22.0f, 0.0f};

void *x3_gBattleCamShotEntryR37[2] = {x3_gBattleCamShotRShotStreamR37, x3_gBattleCamShotNameR37};

float x3_gBattleCamShotRShotStreamR38[16] = {2.0f, 4097.0f, 3.0f,  0.0f,   0.0f, -3.0f,        0.0f, 4.0f,
                                          1.0f, 6.5f,    -1.5f, -25.0f, 6.0f, 0.174532801f, 0.0f, 0.0f};

void *x3_gBattleCamShotEntryR38[2] = {x3_gBattleCamShotRShotStreamR38, x3_gBattleCamShotNameR38};

void *x3_gBattleCamShotRandomSetCTable[4] = {x3_gBattleCamShotEntryR36, x3_gBattleCamShotEntryR37, x3_gBattleCamShotEntryR38, 0};

/* .sdata: the shot names (4-byte arrays, 8-aligned). */
char x3_gBattleCamShotNameR06[] = "r06";

char x3_gBattleCamShotNameR23[] = "r23";

char x3_gBattleCamShotNameR24[] = "r24";

char x3_gBattleCamShotNameR27[] = "r27";

char x3_gBattleCamShotNameR28[] = "r28";

char x3_gBattleCamShotNameR29[] = "r29";

char x3_gBattleCamShotNameR30[] = "r30";

char x3_gBattleCamShotNameR31[] = "r31";

char x3_gBattleCamShotNameR32[] = "r32";

char x3_gBattleCamShotNameR33[] = "r33";

char x3_gBattleCamShotNameR34[] = "r34";

char x3_gBattleCamShotNameR35[] = "r35";

char x3_gBattleCamShotNameR36[] = "r36";

char x3_gBattleCamShotNameR37[] = "r37";

char x3_gBattleCamShotNameR38[] = "r38";
