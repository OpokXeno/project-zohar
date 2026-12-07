/*
 * Original TU 97: 0x00ab6770..0x00ab78e8 (26 functions)
 */
#include "common.h"
#include "ov02/robo_battle.h"
#include "ov02/robo.h"
#include "ov02/robo_battle_table.h"
#include "ov02/battle_noop_callbacks.h"

extern const char x3_gListCountAssertText[48];
extern const char x3_gTestSourceFile[];

/* Fixed-size list of 16 entries and its count. */
struct FixedList {
    s32 anList[16];
    s32 nListNum;
};

/* Appends value to the list; asserts when the list is already full. */
void x3_fixedListAppend(struct FixedList *fixedList, s32 appendValue) {
    s32 appendIndex;
    s32 *storedCount;

    if (fixedList->nListNum >= 16) {
        x3_assertFailed(x3_gListCountAssertText, x3_gTestSourceFile, 1005);
    }
    storedCount = &fixedList->nListNum;
    appendIndex = *storedCount;
    fixedList->anList[appendIndex] = appendValue;
    *storedCount = appendIndex + 1;
}

/* Adds value to the list unless it is already there: returns 0 when it was found, otherwise appends it and returns 1.
 */
s32 x3_fixedListAddUnique(struct FixedList *fixedList, s32 appendValue) {
    s32 i;

    for (i = 0; i < fixedList->nListNum; i++) {
        if (fixedList->anList[i] == appendValue) {
            return 0;
        }
    }
    x3_fixedListAppend(fixedList, appendValue);
    return 1;
}

/* Robo unit record: the slot index at +0xE4. */
struct RoboCommandUnit {
    unsigned char unk_00[0xE4];
    int primarySlot;
};

/* Robo unit slot: three float fields at +0x24, +0x34 and +0x44. */
struct RoboUnitDisplacement {
    unsigned char unk_00[0x24];
    f32 offsetX;
    unsigned char unk_28[0xC];
    f32 offsetY;
    unsigned char unk_38[0xC];
    f32 offsetZ;
};

/* Does nothing (empty hook). */
void x3_battleHookNoop(void) {}

#include "main/battle_shared.h"
#include "main/xgl_2.h"

void x3_xglStudioReset(void);
void x3_setCurrentStudio(s32 studioIndex);
void x3_xglStudioMainCameraInit(void);
void x3_xglCameraSetPadPort(XglCamera *camera, int padPort);
void x3_xglCameraInit(XglCamera *camera);
void x3_xglCameraMove(XglCamera *camera);
void x3_xglRenderIoBegin(void);

/* Resets the four studios and their cameras, then sets camera 0's travel view. */
void x3_battleStudiosCamerasReset(void) {
    s32 studioIndex;
    XglCamera *camera;
    XglCamera *mainCamera;

    x3_xglStudioReset();
    for (studioIndex = 0; studioIndex < 4; studioIndex++) {
        x3_setCurrentStudio(studioIndex);
        x3_xglStudioMainCameraInit();
        camera = x3_xglStudioGetCamera2(0);
        camera->cameraState = 2;
        x3_xglCameraSetPadPort(camera, 0);
        camera = x3_xglStudioGetCamera2(1);
        x3_xglCameraInit(camera);
        x3_xglCameraMove(camera);
        x3_xglCameraSetPadPort(camera, 0);
        camera->cameraState = 2;
    }
    x3_xglRenderIoBegin();
    mainCamera = x3_xglStudioGetCamera2(0);
    mainCamera->cameraState = 4;
    mainCamera->travel.position.y = 2.0f;
    mainCamera->travel.position.z = 6.0f;
    mainCamera->travel.rotation.x = 0.0f;
    mainCamera->travel.rotation.y = 0.0f;
    mainCamera->travel.rotation.z = 0.0f;
    mainCamera->travel.position.x = 0.0f;
    mainCamera->travel.fov = 0.8726647f;
}

/* One block from 0xAB83A0: gBattleBenchState, gRoboStartupStage and gBattleCameraShotDebugRequest are labels inside it
   (the last two are not 8-aligned, so they cannot be objects of their own). */
typedef struct StudioStartupBlock {
    s32 soundWorkMemory;
    s32 unk04;
    int studioHoldState[3];     /* +0x08: gBattleBenchState */
    int roboStartupStage[8];    /* +0x14: gRoboStartupStage */
    s32 armedTriggerRequest[5]; /* +0x34: gBattleCameraShotDebugRequest */
} StudioStartupBlock;

extern StudioStartupBlock x3_gBattleBenchBlock;
extern const char x3_gMemModuleName[];
void *x3_poolBlockAlloc(int size);
void x3_soundWorkSource(s32 a, s32 b, s32 c);
u32 x3_soundWorkBufferSize(u32 size);

/* Allocates the 0x100000-byte sound work block (asserts when the pool has no room), clears the four sound work sources
 * and gives sources 0 and 1 the sizes of buffers 12 and 3. */
void x3_battleSoundWorkSetup(void) {
    s32 soundSourceId;
    s32 soundWorkMemory;
    s32 secondWorkMemory;
    u32 firstWorkLength;
    u32 secondWorkLength;
    StudioStartupBlock *startup = &x3_gBattleBenchBlock;

    soundWorkMemory = (s32)x3_poolBlockAlloc(0x100000);
    startup->soundWorkMemory = soundWorkMemory;
    if (soundWorkMemory == 0) {
        x3_assertFailed(x3_gMemModuleName, x3_gTestSourceFile, 1092);
    }
    for (soundSourceId = 0; soundSourceId < 4; soundSourceId++) {
        x3_soundWorkSource(soundSourceId, 0, 0);
    }
    firstWorkLength = x3_soundWorkBufferSize(12);
    x3_soundWorkSource(0, soundWorkMemory, firstWorkLength);
    secondWorkMemory = soundWorkMemory + firstWorkLength;
    secondWorkLength = x3_soundWorkBufferSize(3);
    x3_soundWorkSource(1, secondWorkMemory, secondWorkLength);
}

extern const char x3_gDebugInitFunctionName[];
extern int gBattleBenchState[];
void x3_debugLogSourcePosition(const char *file, s32 line, const char *format, ...);
s32 x3_poolInit(s32 base, s32 size);
s32 x3_xglCdReadQueueClear(void);
void x3_xglRenderLockClear(void);
void x3_xglCullingSuspend(void);
void x3_sefResetEffectSystem(void);
void x3_battleMapNumberSet(s32 newMonsValue);
void x3_battleInit(void);
void x3_battleModelBlocksAlloc(void);
void x3_sbNativeOwnersInit(void);
void x3_cameraInit(void);
void x3_batNativesRegister(void);
void x3_sbRegisterNativeOwner(void);
void x3_battleSendCommandAndWait(void);
unsigned char *x3_XenoActorPoolInitDefault(void);
void x3_battleCurrentRosterIndexSet(s32 index);
FormationRecord *x3_partyRecordTableGet(void);
FormationRecord *x3_enemyRecordTableGet(void);

/* Init of the KomatsuTest battle bench (logs "DebugInit()"): pools, subsystems and the default formation records, then
 * the studio and battle status blocks. */
void x3_battleBenchInit(void) {
    s32 initialStatus;
    FormationRecord *partyRecords;
    FormationRecord *enemyRecords;

    initialStatus = 1;
    x3_debugLogSourcePosition(x3_gTestSourceFile, 1110, x3_gDebugInitFunctionName);
    x3_poolInit(0x00E00000, 0x01200000);
    x3_xglCdReadQueueClear();
    x3_battleStudiosCamerasReset();
    x3_xglRenderLockClear();
    x3_xglCullingSuspend();
    x3_sefResetEffectSystem();
    x3_battleMapNumberSet(38);
    x3_battleInit();
    x3_battleModelBlocksAlloc();
    x3_sbNativeOwnersInit();
    x3_cameraInit();
    x3_batNativesRegister();
    x3_sbRegisterNativeOwner();
    x3_battleSendCommandAndWait();
    x3_XenoActorPoolInitDefault();
    x3_xglSleep();
    partyRecords = x3_partyRecordTableGet();
    enemyRecords = x3_enemyRecordTableGet();
    partyRecords[0].entryId = 13;
    partyRecords[1].entryId = 16;
    partyRecords[2].entryId = 15;
    enemyRecords[0].entryId = 134;
    enemyRecords[1].entryId = 137;
    enemyRecords[2].entryId = 131;
    enemyRecords[3].entryId = 0;
    enemyRecords[4].entryId = 0;
    x3_battleSoundWorkSetup();
    memset(gBattleBenchState, 0, 0x38);
    x3_gBattleRequest.battleFlags = initialStatus;
    x3_gBattleRequest.battleMode = 0;
    x3_gBattleRequest.unk_00 = 0;
    x3_battleCurrentRosterIndexSet(1);
    x3_gBattleStatusBlock.statusWords[0] = initialStatus;
    x3_gBattleStatusBlock.statusWords[6] = initialStatus;
}

#include "ov02/scene_load.h"

void x3_XenoActorReleaseAll();
void x3_xglCullingResume();
void x3_xglRenderClearFrame();
void x3_xglSleep();
void x3_poolBlockFree();
void x3_soundSlotStop(int soundSlotNumber);
extern const char x3_gDebugExitFunctionName[];

/* DebugExit::XenoActorDestroy(): clears the studio hold block and the thread flags, releases the actors and
 * the render state, stops sound slot 0 and frees the startup pool block. */
void x3_battleBenchExit(void) {
    s32 frames;
    s32 totalSeconds;
    s32 seconds;
    s32 minutes;
    s32 hours;

    x3_debugLogSourcePosition(x3_gTestSourceFile, 0x4AD, x3_gDebugExitFunctionName);
    frames = x3_roboBattleFrameCountGet();
    totalSeconds = frames / 30;
    /* kept: the unused seconds, minutes and hours splits decide the emitted order. */
    seconds = totalSeconds % 60;
    minutes = totalSeconds / 60 % 60;
    hours = totalSeconds / 3600;
    x3_gBattleRequest.battleFlags = 0;
    memset(gBattleBenchState, 0, 0x38);
    x3_xglSleep();
    x3_XenoActorReleaseAll();
    x3_xglCullingResume();
    x3_xglRenderClearFrame();
    x3_soundSlotStop(0);
    x3_poolBlockFree(x3_gBattleBenchBlock.soundWorkMemory);
    x3_gBattleBenchBlock.soundWorkMemory = 0;
}

void x3_assertFailed(const char *message, const char *file, int line);
void x3_publishEntryRecords(void);
s32 x3_roboParamCurrentModeCost(void *unit);
s32 x3_battleCurrentRosterEntryCountGet(void);
s32 x3_battleCurrentRosterEntryIdGet(s32 index);
void x3_battleRosterEntryIdAdd(s32 rosterId);

/* Selects the thread flags and mode from the Mvs select stage (gBattleBenchState[6]); with exactly three roster
 * entries, adds each missing id from 13 to 16. */
void x3_battleStartupRosterUpdate(void) {
    s32 startupStage;
    s32 rosterCount;
    s32 presentRosterMask;
    s32 rosterIndex;
    s32 rosterId;
    s32 rosterBit;

    x3_gBattleRequest.battleFlags = 1;
    startupStage = gBattleBenchState[6];
    x3_gBattleRequest.battleMode = 0;
    switch (startupStage) {
    case 1: x3_gBattleRequest.battleFlags = 9; break;
    case 2: x3_gBattleRequest.battleMode = 2; break;
    case 3: x3_gBattleRequest.battleMode = 3; break;
    }
    if (gBattleBenchState[3] == 1 || gBattleBenchState[13] == 0) {
        return;
    }
    rosterCount = x3_battleCurrentRosterEntryCountGet();
    if (rosterCount == 3) {
        presentRosterMask = 0;
        rosterIndex = 0;
        while (rosterIndex < rosterCount) {
            presentRosterMask |= 1 << (x3_battleCurrentRosterEntryIdGet(rosterIndex) - 13);
            rosterIndex++;
        }
        for (rosterId = 13; rosterId < 17; rosterId++) {
            rosterBit = 1 << (rosterId - 13);
            if ((presentRosterMask & rosterBit) == 0) {
                x3_battleRosterEntryIdAdd(rosterId);
            }
        }
    }
}

extern const char x3_gNameAndTagFormat[];

struct OvTextRow {
    const char *text;
    int id;
};

/* A text block: an index into rows, a title, the row table, and two callbacks. */
struct OvTextBlock {
    int selectedRow;
    const char *title;
    const struct OvTextRow *rows;
    int rowCount;
    void (*onEnter)();
    void (*onExit)();
};

extern struct OvTextBlock x3_gHitMenuBlock;
extern struct OvTextBlock x3_gControlMenuBlock;

/* Debug studio pass over the battle units: prints the hit menu line when hold 5 is set, applies hold 12 (restore HP and
 * EP, clear points), hold 7 (mode cost) and hold 3 (flag, then return), otherwise the control menu row. */
void x3_battleBenchOptionsApply(void) {
    BattleActor *battleActor;
    s32 battleUnitId;
    s32 unitsSeen;

    if (gBattleBenchState[5] != 0) {
        x3_debugLogSourcePosition(x3_gTestSourceFile, 1281, x3_gNameAndTagFormat, x3_gHitMenuBlock.title,
                               x3_gHitMenuBlock.rows[x3_gHitMenuBlock.selectedRow].text);
    }
    if (gBattleBenchState[12] != 0) {
        for (battleUnitId = 0; battleUnitId < 13; battleUnitId++) {
            battleActor = x3_roboBattleUnitGet(battleUnitId, x3_gTestSourceFile, 1287);
            if (x3_battleActorHasUnitHandle(battleActor) != 0) {
                ROBO_ACTOR_STATS(battleActor)->hp = ROBO_ACTOR_STATS(battleActor)->maxHp;
                ROBO_ACTOR_STATS(battleActor)->ep = ROBO_ACTOR_STATS(battleActor)->maxEp;
                ROBO_ACTOR_STATS(battleActor)->currentPoints = 0;
            }
        }
    }
    if (gBattleBenchState[7] == 1) {
        for (battleUnitId = 0; battleUnitId < 13; battleUnitId++) {
            battleActor = x3_roboBattleUnitGet(battleUnitId, x3_gTestSourceFile, 1301);
            if (x3_battleActorHasUnitHandle(battleActor) != 0) {
                battleActor->actorFlags |= 0x40000;
                ROBO_ACTOR_STATS(battleActor)->currentPoints = x3_roboParamCurrentModeCost(battleActor);
            }
        }
    }
    if (gBattleBenchState[3] == 1) {
        for (battleUnitId = 0; battleUnitId < 13; battleUnitId++) {
            battleActor = x3_roboBattleUnitGet(battleUnitId, x3_gTestSourceFile, 1314);
            if (x3_battleActorHasUnitHandle(battleActor) != 0) {
                ROBO_ACTOR_STATS(battleActor)->unk_8E = 0;
                battleActor->actorFlags |= 0x100000;
            }
        }
        return;
    }
    switch (x3_gControlMenuBlock.rows[x3_gControlMenuBlock.selectedRow].id) {
    case 0:
        unitsSeen = 0;
        for (battleUnitId = 0; battleUnitId < 13; battleUnitId++) {
            battleActor = x3_roboBattleUnitGet(battleUnitId, x3_gTestSourceFile, 1327);
            if (x3_battleActorHasUnitHandle(battleActor) != 0) {
                ROBO_ACTOR_STATS(battleActor)->unk_8E = ++unitsSeen == 1 ? 3 : 0;
            }
        }
        break;
    case 1:
        for (battleUnitId = 0; battleUnitId < 4; battleUnitId++) {
            battleActor = x3_roboBattleUnitGet(battleUnitId, x3_gTestSourceFile, 1337);
            if (x3_battleActorHasUnitHandle(battleActor) != 0) {
                ROBO_ACTOR_STATS(battleActor)->unk_8E = 3;
            }
        }
        break;
    case 2:
        for (battleUnitId = 0; battleUnitId < 13; battleUnitId++) {
            battleActor = x3_roboBattleUnitGet(battleUnitId, x3_gTestSourceFile, 1346);
            if (x3_battleActorHasUnitHandle(battleActor) != 0) {
                ROBO_ACTOR_STATS(battleActor)->unk_8E = 3;
            }
        }
        break;
    case 3:
        for (battleUnitId = 0; battleUnitId < 13; battleUnitId++) {
            battleActor = x3_roboBattleUnitGet(battleUnitId, x3_gTestSourceFile, 1355);
            if (x3_battleActorHasUnitHandle(battleActor) != 0) {
                ROBO_ACTOR_STATS(battleActor)->unk_8E = 0;
                battleActor->actorFlags |= 0x100000;
            }
        }
        break;
    }
}

extern int gRoboStartupStage[];
int x3_xglCdReadQueuedCount();

#include "main/xc_decode.h"

void x3_battleResultRunOnce();

/* Loads the three robo startup files into the pool once the startup stage is 2, waits for the disc
 * reads, then frees the handles. The original frees the first handle twice and never frees the second one
 * (kept). */
void x3_roboRunStartupRequests(void) {
    XcLoadCommand startupCommand;
    void *firstStartupHandle;
    void *thirdStartupHandle;

    if (gRoboStartupStage[0] == 2) {
        x3_xcBlockClear(&startupCommand);
        startupCommand.key = 0x09010001;
        firstStartupHandle = x3_xcLoadToPool(&startupCommand);
        x3_xcBlockClear(&startupCommand);
        startupCommand.key = 0x09010002;
        x3_xcLoadToPool(&startupCommand);
        x3_xcBlockClear(&startupCommand);
        startupCommand.key = 0x09000004;
        thirdStartupHandle = x3_xcLoadToPool(&startupCommand);
        while (x3_xglCdReadQueuedCount(3) > 0) {
            x3_xglSleep();
        }
        x3_battleResultRunOnce(1);
        x3_poolBlockFree(firstStartupHandle);
        x3_poolBlockFree(firstStartupHandle);
        x3_poolBlockFree(thirdStartupHandle);
    }
}

/* Starts the next battle round (calls roboBattleStart). */
void x3_battleBenchRoundStart(void) {
    x3_roboBattleStart();
}

/* Does nothing. */
void x3_battleBenchSlotNoop(void) {}

/* Debug test: sets the HP of every battle unit with at least 2 HP to 1, then publishes the entry records. */
void x3_battleBenchUnitsHpToOne(void) {
    int battleUnitIndex;
    BattleActor *unitActor;

    for (battleUnitIndex = 0; battleUnitIndex < ROBO_BATTLE_UNIT_COUNT; battleUnitIndex++) {
        unitActor = x3_roboBattleUnitGet(battleUnitIndex, x3_gTestSourceFile, 0x588);
        if (x3_battleActorHasUnitHandle(unitActor) != 0) {
            if (ROBO_ACTOR_STATS(unitActor)->hp >= 2) {
                ROBO_ACTOR_STATS(unitActor)->hp = 1;
            }
        }
    }
    x3_publishEntryRecords();
}

int x3_battleActorPostResetEvents(void *unitActor);

/* Posts the reset events and status effects of every battle unit, then publishes the entry records. */
void x3_roboUnitsRefreshActors(void) {
    int battleUnitIndex;
    BattleActor *unitActor;

    x3_battleAlwaysReady();
    for (battleUnitIndex = 0; battleUnitIndex < ROBO_BATTLE_UNIT_COUNT; battleUnitIndex++) {
        unitActor = x3_roboBattleUnitGet(battleUnitIndex, x3_gTestSourceFile, 0x59C);
        if (x3_battleActorHasUnitHandle(unitActor) != 0) {
            x3_battleActorPostResetEvents(unitActor);
            x3_battleActorSpawnStatusEffects(unitActor);
        }
    }
    x3_publishEntryRecords();
}

int x3_roboOrderCursorKey();

/* Clears the offsets of the primary slot of the current unit to zero. */
f32 x3_roboCurrentUnitDisplacementClear(void) {
    struct RoboCommandUnit *currentCommandUnit;
    struct RoboUnitDisplacement *primarySlotDisplacement;
    int currentUnitId;

    currentUnitId = x3_roboOrderCursorKey();
    currentCommandUnit = x3_roboBattleUnitGet(currentUnitId, x3_gTestSourceFile, 0x5AA);
    primarySlotDisplacement = x3_roboBattleUnitGet(currentCommandUnit->primarySlot, x3_gTestSourceFile, 0x5AB);
    if (primarySlotDisplacement != 0) {
        primarySlotDisplacement->offsetZ = 0.0f;
        primarySlotDisplacement->offsetY = 0.0f;
        primarySlotDisplacement->offsetX = 0.0f;
    }
    return 0.0f;
}

/* Sets the offsets of the primary slot of the current unit to 30 on each axis. */
void x3_roboCurrentUnitDisplacementSetFixed(void) {
    struct RoboCommandUnit *currentCommandUnit;
    struct RoboUnitDisplacement *primarySlotDisplacement;
    int currentUnitId;

    currentUnitId = x3_roboOrderCursorKey();
    currentCommandUnit = x3_roboBattleUnitGet(currentUnitId, x3_gTestSourceFile, 0x5B7);
    primarySlotDisplacement = x3_roboBattleUnitGet(currentCommandUnit->primarySlot, x3_gTestSourceFile, 0x5B8);
    if (primarySlotDisplacement != 0) {
        primarySlotDisplacement->offsetZ = 30.0f;
        primarySlotDisplacement->offsetY = 30.0f;
        primarySlotDisplacement->offsetX = 30.0f;
    }
}

/* Looks up every battle unit slot and checks its handle. Then the studio hold timing is handed to the scratchpad. */
extern s32 x3_gBattleBenchTiming[];
void x3_filterCrossFadeStart(void *timingBlock);

void x3_battleUnitsCheckAndSendTiming(void) {
    int battleUnitIndex;

    for (battleUnitIndex = 0; battleUnitIndex < ROBO_BATTLE_UNIT_COUNT; battleUnitIndex++) {
        x3_battleActorHasUnitHandle(x3_roboBattleUnitGet(battleUnitIndex, x3_gTestSourceFile, 0x5C8));
    }
    x3_filterCrossFadeStart(x3_gBattleBenchTiming);
}

/* The studio flag block at gBattleBenchState: sceneHoldFlag and cameraHoldFlag are toggled by the functions below. */
struct StudioHoldState {
    unsigned char unk_00[0x28];
    int sceneHoldFlag;
    int cameraHoldFlag;
};

/* Toggles the camera hold; releasing it sets the camera state to 4. */
void x3_battleBenchCameraHoldToggle(void) {
    struct StudioHoldState *holdState;
    int isCameraHeld;

    holdState = gBattleBenchState;
    isCameraHeld = (holdState->cameraHoldFlag) == 0;
    holdState->cameraHoldFlag = isCameraHeld;
    if (isCameraHeld == 0) {
        x3_xglStudioGetCamera2(0)->cameraState = 4;
    }
}

/* Stops sound slot 0 (it releases no hold flag). */
void x3_battleBenchSoundStop(void) {
    x3_soundSlotStop(0);
}

/* Toggles the scene hold flag. */
void x3_studioToggleSceneHold(void) {
    struct StudioHoldState *holdState;

    holdState = gBattleBenchState;
    holdState->sceneHoldFlag = (holdState->sceneHoldFlag) == 0;
}

/* Does nothing. */
void x3_studioUpdateNoop(void) {}

/* Does nothing. */
void x3_studioStepNoop(void) {}

extern s32 x3_gBattleBenchTimerSlots[];

/* Averages the eight samples: each step halves the running sum (the sign of the sum rounds the halving toward zero)
 * and keeps the low 17 bits, sign extended. Every eighth call (bit 3 of the old timer count) stores the average in the
 * halfword gBattleBenchBlock.unk04. */
void x3_studioTimerSampleAverage(s32 unusedFirst, s32 unusedSecond, s16 *samples) {
    s32 average;
    s32 oldTimerCount;
    s32 i;
    s32 runningTotal;

    average = samples[0];
    /* kept: the empty do/while(0) decides the emitted order of the sample loop. */
    do {
    } while (0);
    for (i = 1; i < 8; i++) {
        runningTotal = average + samples[i];
        average = (s32)((runningTotal + ((unsigned int)runningTotal >> 31)) << 15) >> 16;
    }
    oldTimerCount = x3_gBattleBenchTimerSlots[0];
    x3_gBattleBenchTimerSlots[0] = oldTimerCount + 1;
    if ((oldTimerCount & 8) != 0) {
        *(s16 *)&x3_gBattleBenchBlock.unk04 = average;
    }
}

/* Does nothing. */
void x3_studioExitNoop(void) {}

#include "main/poolBlock.h"

extern struct OvTextBlock x3_gMainLoopMenuBlock;
extern struct OvTextBlock x3_gEncounterMenuBlock;
extern struct OvTextBlock x3_gMvsSelectMenuBlock;
extern struct OvTextBlock x3_gFullHpAtStartMenuBlock;
extern struct OvTextBlock x3_gPcPlusOneMenuBlock;
extern struct OvTextBlock x3_gLinkRateMenuBlock;
extern struct OvTextBlock x3_gAnimaAwakeningMenuBlock;
extern struct OvTextBlock x3_gCursorMemoryMenuBlock;
extern struct OvTextBlock x3_gSubtitlesMenuBlock;
extern struct OvTextBlock x3_gEnemyAddMenuBlock;
extern unsigned char x3_gSaveImage[];
extern const char x3_gLoopCountFormat[];
void x3_battleBenchResidentReload(void);
void x3_roboBattleStartup(void);
void x3_roboBattleMainLoop(void);
void x3_battleMapStateReset(void);
void x3_seNoOpCallback(void);
void x3_roboBattleStateReset(void);
void x3_battleShutdown(void);
void x3_entryQueueFlushSelected(s32 flags);

/* Typed view of the studio hold/stage/armed-trigger block so armedTriggerRequest uses its own alias set. */
enum RoboArmedTrigger { ROBO_ARMED_TRIGGER_NONE = 0 };

struct StudioLoopBlock {
    int hold[3];
    int stage[8];
    enum RoboArmedTrigger armed[5];
};

/* The studio loop: every pass shows the three hold values, refreshes the robo startup stages and the aged-entry bytes
 * from the selected rows of the menu blocks, runs the scene steps and counts the passes. */
void x3_battleBenchMainLoop(void) {
    SceneScriptBlock *sceneScript;
    struct OvTextBlock *hitMenu;
    struct OvTextBlock *mainLoopMenu;
    struct OvTextBlock *linkRateMenu;
    struct OvTextBlock *mvsSelectMenu;
    struct OvTextBlock *fullHpMenu;
    struct OvTextBlock *pcPlusOneMenu;
    struct OvTextBlock *encounterMenu;
    struct OvTextBlock *animaMenu;
    struct OvTextBlock *enemyAddMenu;
    struct OvTextBlock *cursorMemoryMenu;
    struct OvTextBlock *subtitlesMenu;
    int *holdValues;
    u8 *agedEntries;
    struct StudioLoopBlock *studioLoop;
    s32 resumeAction;
    s32 linkRateId;
    s32 fullHpId;
    s32 pcPlusOneId;
    s32 one;
    one = 1;
    holdValues = gBattleBenchState;
    x3_battleBenchInit();
    sceneScript = &gSceneScriptHandlerBlock[0];
    hitMenu = &x3_gHitMenuBlock;
    mainLoopMenu = &x3_gMainLoopMenuBlock;
    linkRateMenu = &x3_gLinkRateMenuBlock;
    mvsSelectMenu = &x3_gMvsSelectMenuBlock;
    fullHpMenu = &x3_gFullHpAtStartMenuBlock;
    pcPlusOneMenu = &x3_gPcPlusOneMenuBlock;
    agedEntries = x3_gSaveImage;
    encounterMenu = &x3_gEncounterMenuBlock;
    animaMenu = &x3_gAnimaAwakeningMenuBlock;
    enemyAddMenu = &x3_gEnemyAddMenuBlock;
    cursorMemoryMenu = &x3_gCursorMemoryMenuBlock;
    subtitlesMenu = &x3_gSubtitlesMenuBlock;
    /* kept: the do/goto loop top and the one local decide the emitted order. */
    do {
    loop:
        sceneScript->color_r = 112;
        sceneScript->color_b = 48;
        sceneScript->color_g = 48;
        sceneScript->color_a = 0x80;
        x3_debugLogSourcePosition(x3_gTestSourceFile, 1939, x3_gLoopCountFormat, holdValues[0], holdValues[1], holdValues[2]);
        x3_battleMapStateReset();
        x3_seNoOpCallback();
        x3_roboBattleStateReset();
    } while (0);
    if (holdValues[3] != one && x3_battleAlwaysTrue() == 0) {
        x3_battleShutdown();
        return x3_battleBenchExit();
    }
    studioLoop = (struct StudioLoopBlock *)gBattleBenchState;
    studioLoop->stage[2] = hitMenu->rows[hitMenu->selectedRow].id;
    studioLoop->stage[0] = mainLoopMenu->rows[mainLoopMenu->selectedRow].id;
    studioLoop->stage[6] = mvsSelectMenu->rows[mvsSelectMenu->selectedRow].id;
    linkRateId = linkRateMenu->rows[linkRateMenu->selectedRow].id;
    fullHpId = fullHpMenu->rows[fullHpMenu->selectedRow].id;
    pcPlusOneId = pcPlusOneMenu->rows[pcPlusOneMenu->selectedRow].id;
    studioLoop->stage[1] = linkRateId;
    studioLoop->stage[3] = encounterMenu->rows[encounterMenu->selectedRow].id;
    studioLoop->armed[1] = (enum RoboArmedTrigger)fullHpId;
    studioLoop->stage[4] = animaMenu->rows[animaMenu->selectedRow].id;
    studioLoop->armed[2] = (enum RoboArmedTrigger)pcPlusOneId;
    studioLoop->stage[5] = enemyAddMenu->rows[enemyAddMenu->selectedRow].id;
    agedEntries[70] = cursorMemoryMenu->rows[cursorMemoryMenu->selectedRow].id;
    agedEntries[63] = subtitlesMenu->rows[subtitlesMenu->selectedRow].id;
    x3_poolBlockWalkReport();
    x3_battleStartupRosterUpdate();
    x3_roboBattleStartup();
    x3_battleBenchOptionsApply();
    x3_roboBattleMainLoop();
    x3_battleShutdown();
    x3_xglSleep();
    x3_roboRunStartupRequests();
    x3_entryQueueFlushSelected(1);
    x3_soundSlotStop(0);
    x3_battleBenchResidentReload();
    resumeAction = x3_gBattleRequest.resumeAction;
    if (resumeAction == one) {
        studioLoop->hold[1]++;
    }
    if (resumeAction == 2) {
        studioLoop->hold[2]++;
    }
    studioLoop->hold[0]++;
    goto loop;
}

extern u8 x3_gSceneMode0File[];
extern const char x3_gResidentReloadText[];
void x3_sefResetEffectWorld(void);
s32 x3_moveScriptBufferGet(void);

/* Loads the scene-mode file and the base block through the load command, then waits until the disc reads finish. */
void x3_battleBenchResidentReload(void) {
    XcLoadCommand loadCommand;

    x3_debugLogSourcePosition(x3_gTestSourceFile, 0x7D7, x3_gResidentReloadText);
    x3_sefResetEffectWorld();
    x3_xcBlockClear(&loadCommand);
    loadCommand.key = 0x4000001;
    loadCommand.buffer = x3_gSceneMode0File;
    loadCommand.channel = 0;
    loadCommand.completionCallback = 0;
    x3_xcLoadFile(&loadCommand);
    loadCommand.key = 0x6020001;
    loadCommand.buffer = (void *)x3_moveScriptBufferGet();
    x3_xcLoadFile(&loadCommand);
    while (x3_xglCdReadQueuedCount(0) != 0) {
        x3_xglSleep();
    }
}

void x3_debugMenuNoopHead();
void x3_ringCursorMove();
extern const struct OvTextRow x3_gHitRows[];
extern const char x3_gForcedEvadeText[];
extern const char x3_gForcedGuardText[];
extern const char x3_gNormalText[];
extern const char x3_gHitTitleText[];
extern const struct OvTextRow x3_gEncounterRows[];
extern const char x3_gEnRearAttackText[];
extern const char x3_gPcRearAttackText[];
extern const char x3_gPcFirstStrikeText[];
extern const char x3_gEncounterTitleText[];
extern const struct OvTextRow x3_gMvsSelectRows[];
extern const char x3_gLastInCategoryText[];
extern const char x3_gFirstInCategoryText[];
extern const char x3_gMvsSelectTitleText[];
extern const struct OvTextRow x3_gFullHpAtStartRows[];
extern const char x3_gOffText[];
extern const char x3_gOnText[];
extern const char x3_gFullHpAtStartTitleText[];
extern const struct OvTextRow x3_gPcPlusOneRows[];
extern const char x3_gOnExceptAgingText[];
extern const char x3_gPcPlusOneTitleText[];
extern const struct OvTextRow x3_gControlRows[];
extern const char x3_gAllOnAlertText[];
extern const char x3_gAllControlledText[];
extern const char x3_gControlAllyText[];
extern const char x3_gControlTitleText[];
extern const struct OvTextRow x3_gLinkRateRows[];
extern const char x3_gAlwaysLinkText[];
extern const char x3_gLinkRateTitleText[];
extern const struct OvTextRow x3_gAnimaAwakeningRows[];
extern const char x3_gAnimaFestivalText[];
extern const char x3_gAnimaAwakeningTitleText[];
extern const struct OvTextRow x3_gCursorMemoryRows[];
extern const char x3_gCursorMemoryTitleText[];
extern const struct OvTextRow x3_gSubtitlesRows[];
extern const char x3_gSubtitlesTitleText[];
extern const struct OvTextRow x3_gEnemyAddRows[];
extern const char x3_gEnemyAdd4Text[];
extern const char x3_gEnemyAdd3Text[];
extern const char x3_gEnemyAdd2Text[];
extern const char x3_gEnemyAdd1Text[];
extern const char x3_gNoneText[];
extern const char x3_gEnemyAddTitleText[];
extern const struct OvTextRow x3_gMainLoopRows[];
extern const char x3_gResultScreenOnText[];
extern const char x3_gAgingAutoText[];
extern const char x3_gResultScreenOffText[];
extern const char x3_gMainLoopTitleText[];
extern const char x3_gListCountAssertText[];

const struct OvTextRow x3_gHitRows[3] = {{x3_gNormalText, 0}, {x3_gForcedGuardText, 2}, {x3_gForcedEvadeText, 3}};

/* JP: 強制回避
 * EN: Forced evasion */
const char x3_gForcedEvadeText[16] = "\266\257\300\251\262\363\310\362";

/* JP: 強制ガード
 * EN: Forced guard */
const char x3_gForcedGuardText[16] = "\266\257\300\251\245\254\241\274\245\311";

/* JP: 通常
 * EN: Normal */
const char x3_gNormalText[8] = "\304\314\276\357";

/* JP: ヒット
 * EN: Hit */
const char x3_gHitTitleText[8] = "\245\322\245\303\245\310";

const struct OvTextRow x3_gEncounterRows[4] = {
    {x3_gNormalText, 0}, {x3_gPcFirstStrikeText, 1}, {x3_gPcRearAttackText, 2}, {x3_gEnRearAttackText, 3}};

/* JP: ENが背後をとった
 * EN: EN took the rear position (enemy side) */
const char x3_gEnRearAttackText[24] = "EN\244\254\307\330\270\345\244\362\244\310\244\303\244\277";

/* JP: PCが背後をとった
 * EN: PC took the rear position */
const char x3_gPcRearAttackText[24] = "PC\244\254\307\330\270\345\244\362\244\310\244\303\244\277";

/* JP: PCが先制をとった
 * EN: PC took the first strike */
const char x3_gPcFirstStrikeText[24] = "PC\244\254\300\350\300\251\244\362\244\310\244\303\244\277";

/* JP: エンカウント
 * EN: Encounter */
const char x3_gEncounterTitleText[16] = "\245\250\245\363\245\253\245\246\245\363\245\310";

const struct OvTextRow x3_gMvsSelectRows[3] = {{x3_gNormalText, 0}, {x3_gFirstInCategoryText, 1}, {x3_gLastInCategoryText, 2}};

/* JP: 各カテゴリーの最後
 * EN: Last of each category */
const char x3_gLastInCategoryText[24] = "\263\306\245\253\245\306\245\264\245\352\241\274\244\316\272\307\270\345";

/* JP: 各カテゴリーの最初
 * EN: First of each category */
const char x3_gFirstInCategoryText[24] = "\263\306\245\253\245\306\245\264\245\352\241\274\244\316\272\307\275\351";

/* JP: MVS選択
 * EN: MVS selection */
const char x3_gMvsSelectTitleText[8] = "MVS\301\252\302\362";

const struct OvTextRow x3_gFullHpAtStartRows[2] = {{x3_gOnText, 1}, {x3_gOffText, 0}};

const char x3_gOffText[8] = "OFF";

const char x3_gOnText[8] = "ON";

/* JP: 開始時に体力全快
 * EN: Full HP at start */
const char x3_gFullHpAtStartTitleText[24] = "\263\253\273\317\273\376\244\313\302\316\316\317\301\264\262\367";

const struct OvTextRow x3_gPcPlusOneRows[2] = {{x3_gOnExceptAgingText, 1}, {x3_gOffText, 0}};

/* JP: ON(エージング以外、3人出撃時のみ)
 * EN: ON (except aging; only with 3 deployed) */
const char x3_gOnExceptAgingText[40] = "ON("
                                    "\245\250\241\274\245\270\245\363\245\260\260\312\263\260\241\2423\277\315\275\320"
                                    "\267\342\273\376\244\316\244\337)";

/* JP: PCを+1
 * EN: PC +1 */
const char x3_gPcPlusOneTitleText[8] = "PC\244\362+1";

const struct OvTextRow x3_gControlRows[4] = {
    {x3_gNormalText, 0}, {x3_gControlAllyText, 1}, {x3_gAllControlledText, 2}, {x3_gAllOnAlertText, 3}};

/* JP: 全員警戒
 * EN: All on alert */
const char x3_gAllOnAlertText[16] = "\301\264\260\367\267\331\262\374";

/* JP: 全員操作
 * EN: All controlled */
const char x3_gAllControlledText[16] = "\301\264\260\367\301\340\272\356";

/* JP: 味方を操作
 * EN: Control allies */
const char x3_gControlAllyText[16] = "\314\243\312\375\244\362\301\340\272\356";

/* JP: 操作
 * EN: Control */
const char x3_gControlTitleText[8] = "\301\340\272\356";

const struct OvTextRow x3_gLinkRateRows[2] = {{x3_gNormalText, 0}, {x3_gAlwaysLinkText, 1}};

/* JP: 必ず連携が発生
 * EN: Link always occurs */
const char x3_gAlwaysLinkText[16] = "\311\254\244\272\317\242\267\310\244\254\310\257\300\270";

/* JP: 連携発生率
 * EN: Link occurrence rate */
const char x3_gLinkRateTitleText[16] = "\317\242\267\310\310\257\300\270\316\250";

const struct OvTextRow x3_gAnimaAwakeningRows[2] = {{x3_gNormalText, 0}, {x3_gAnimaFestivalText, 1}};

/* JP: アニマ祭り(常に最大値&必殺技無限)
 * EN: Anima festival (always max, unlimited special attacks) */
const char x3_gAnimaFestivalText[40] = "\245\242\245\313\245\336\272\327\244\352(\276\357\244\313\272\307\302\347\303\315&"
                                    "\311\254\273\246\265\273\314\265\270\302)";

/* JP: アニマ覚醒
 * EN: Anima awakening */
const char x3_gAnimaAwakeningTitleText[16] = "\245\242\245\313\245\336\263\320\300\303";

const struct OvTextRow x3_gCursorMemoryRows[2] = {{x3_gOnText, 0}, {x3_gOffText, 1}};

/* JP: カーソル記憶
 * EN: Cursor memory */
const char x3_gCursorMemoryTitleText[16] = "\245\253\241\274\245\275\245\353\265\255\262\261";

const struct OvTextRow x3_gSubtitlesRows[2] = {{x3_gOnText, 1}, {x3_gOffText, 0}};

/* JP: 字幕
 * EN: Subtitles */
const char x3_gSubtitlesTitleText[8] = "\273\372\313\353";

const struct OvTextRow x3_gEnemyAddRows[5] = {
    {x3_gNoneText, 0}, {x3_gEnemyAdd1Text, 1}, {x3_gEnemyAdd2Text, 2}, {x3_gEnemyAdd3Text, 3}, {x3_gEnemyAdd4Text, 4}};

const char x3_gEnemyAdd4Text[8] = "4";

const char x3_gEnemyAdd3Text[8] = "3";

const char x3_gEnemyAdd2Text[8] = "2";

const char x3_gEnemyAdd1Text[8] = "1";

/* JP: 無し
 * EN: None */
const char x3_gNoneText[8] = "\314\265\244\267";

/* JP: エネミー追加
 * EN: Enemy add */
const char x3_gEnemyAddTitleText[16] = "\245\250\245\315\245\337\241\274\304\311\262\303";

const struct OvTextRow x3_gMainLoopRows[3] = {{x3_gResultScreenOffText, 0}, {x3_gAgingAutoText, 1}, {x3_gResultScreenOnText, 2}};

/* JP: リザルト画面有り
 * EN: Result screen on */
const char x3_gResultScreenOnText[24] = "\245\352\245\266\245\353\245\310\262\350\314\314\315\255\244\352";

/* JP: エージング(全自動&リザルト画面無し)
 * EN: Aging (fully automatic, no result screen) */
const char x3_gAgingAutoText[40] = "\245\250\241\274\245\270\245\363\245\260(\301\264\274\253\306\260&"
                                "\245\352\245\266\245\353\245\310\262\350\314\314\314\265\244\267)";

/* JP: リザルト画面無し
 * EN: Result screen off */
const char x3_gResultScreenOffText[24] = "\245\352\245\266\245\353\245\310\262\350\314\314\314\265\244\267";

/* JP: メインループ
 * EN: Main loop */
const char x3_gMainLoopTitleText[16] = "\245\341\245\244\245\363\245\353\241\274\245\327";

const char x3_gListCountAssertText[48] = "pFix->nListNum < (int)NUM_OF(pFix->anList)";

const char x3_gTestSourceFile[16] = "test.euc.c";

const char x3_gMemModuleName[8] = "mem";

const char x3_gDebugInitFunctionName[16] = "DebugInit()";

const char x3_gDebugExitFunctionName[32] = "DebugExit::XenoActorDestroy()";

const char x3_gNameAndTagFormat[8] = "%s [%s]";

const char x3_gLoopCountFormat[24] = "Loop:%d(W:%d L:%d)";

/* JP: 常駐リソース読み直し
 * EN: Reload resident resources */
const char x3_gResidentReloadText[24] = "\276\357\303\363\245\352\245\275\241\274\245\271\306\311\244\337\304\276\244\267";

StudioStartupBlock x3_gBattleBenchBlock = {0, 0, {0}, {0}, {0, 1, 0, 0, 0}};

struct OvTextBlock x3_gHitMenuBlock = {0, x3_gHitTitleText, x3_gHitRows, 3, x3_debugMenuNoopHead, x3_ringCursorMove};

struct OvTextBlock x3_gEncounterMenuBlock = {0, x3_gEncounterTitleText, x3_gEncounterRows, 4, x3_debugMenuNoopHead, x3_ringCursorMove};

struct OvTextBlock x3_gMvsSelectMenuBlock = {0, x3_gMvsSelectTitleText, x3_gMvsSelectRows, 3, x3_debugMenuNoopHead, x3_ringCursorMove};

struct OvTextBlock x3_gFullHpAtStartMenuBlock = {0, x3_gFullHpAtStartTitleText, x3_gFullHpAtStartRows,
                                              2, x3_debugMenuNoopHead,       x3_ringCursorMove};

struct OvTextBlock x3_gPcPlusOneMenuBlock = {1, x3_gPcPlusOneTitleText, x3_gPcPlusOneRows, 2, x3_debugMenuNoopHead, x3_ringCursorMove};

struct OvTextBlock x3_gControlMenuBlock = {0, x3_gControlTitleText, x3_gControlRows, 4, x3_debugMenuNoopHead, x3_ringCursorMove};

struct OvTextBlock x3_gLinkRateMenuBlock = {0, x3_gLinkRateTitleText, x3_gLinkRateRows, 2, x3_debugMenuNoopHead, x3_ringCursorMove};

struct OvTextBlock x3_gAnimaAwakeningMenuBlock = {0, x3_gAnimaAwakeningTitleText, x3_gAnimaAwakeningRows,
                                               2, x3_debugMenuNoopHead,        x3_ringCursorMove};

struct OvTextBlock x3_gCursorMemoryMenuBlock = {0, x3_gCursorMemoryTitleText, x3_gCursorMemoryRows,
                                             2, x3_debugMenuNoopHead,      x3_ringCursorMove};

struct OvTextBlock x3_gSubtitlesMenuBlock = {0, x3_gSubtitlesTitleText, x3_gSubtitlesRows, 2, x3_debugMenuNoopHead, x3_ringCursorMove};

struct OvTextBlock x3_gEnemyAddMenuBlock = {0, x3_gEnemyAddTitleText, x3_gEnemyAddRows, 5, x3_debugMenuNoopHead, x3_ringCursorMove};

struct OvTextBlock x3_gMainLoopMenuBlock = {0, x3_gMainLoopTitleText, x3_gMainLoopRows, 3, x3_debugMenuNoopHead, x3_ringCursorMove};

s32 x3_gBattleBenchTiming[2] = {60, 2};

s32 x3_gBattleBenchTimerSlots[4] = {0};
