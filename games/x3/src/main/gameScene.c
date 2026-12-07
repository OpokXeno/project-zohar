#include "common.h"
#include "main/xgl_font.h"
#include "main/soundCommand.h"
#include "main/sound_driver.h"
#include "main/runtime.h"
#include "main/gameLoop.h"
#include "main/xgl_pad.h"

#include "main/xgl_render.h"
#include "quadword.h"
#include "main/battle_shared.h"
#include "main/partyRoster.h"
#include "main/gameLoopRuntime.h"
#include "main/optionsSceneReturn.h"
#include "main/mcSaveImage.h"
#include "main/mainMenu.h"

typedef long long s64;

/* Record reached through stateBlockGet() + 0x310 in sceneRecordUpdate. */
typedef struct SceneStateRecord {
    s32 unk_00;
    s32 sceneKind;   /* +0x04: the scene kind set by the resource file (compared with 4) */
    s32 sceneHandle; /* +0x08: passed to sceneSlotLoadRequest, tested against 0 */
} SceneStateRecord;

/* The block stateBlockGet returns: its SceneStateRecord sits at +0x310. */
typedef struct RuntimeStateBlock {
    u8 unk_000[0x310];
    SceneStateRecord sceneRecord;
    u8 unk_31C[0x5E4 - 0x31C];
    u8 eventViewerState[1]; /* +0x5E4: passed to eventViewerResetStart */
    u8 unk_5E5[0x830 - 0x5E5];
    u8 *fogBlock; /* +0x830: fog parameters, 704 and 720 bytes in */
} RuntimeStateBlock;

typedef struct ActorStatusRecord {
    s32 key;     /* +0x00: passed to RgDispModelFindByActor */
    f32 float04; /* +0x04: compared with 0.0f */
    f32 float08; /* +0x08: compared with 0.0f */
} ActorStatusRecord;

/* Motion block of a slot object, +0x150 of ActorSlotRecord. */
typedef struct ActorMotionRecord {
    u8 unk_00[0x1C];
    f32 unk_1C; /* +0x1C: cleared by gameResetSlotAndResume */
    f32 unk_20; /* +0x20: cleared by gameResetSlotAndResume */
    u8 unk_24[0x90 - 0x24];
    s16 unk_90; /* +0x90: cleared by gameResetSlotAndResume */
    s16 unk_92; /* +0x92: cleared by gameResetSlotAndResume */
} ActorMotionRecord;

/* Slot object returned by RgDispModelFindByKey (see the shared slot layout). */
typedef struct ActorSlotRecord {
    s32 slotFlags; /* +0x00 */
    u8 unk_04[4];
    s32 flags; /* +0x08 */
    u8 unk_0C[0x24 - 0x0C];
    struct XenoActor *actor; /* +0x24 */
    u8 unk_28[0x50 - 0x28];
    AlignedVector4 vector50; /* +0x50 */
    u8 unk_60[0x150 - 0x60];
    ActorMotionRecord motion; /* +0x150 */
    u8 unk_1E4[0x200 - 0x1E4];
    ActorStatusRecord threadStatus; /* +0x200 */
} ActorSlotRecord;

extern unsigned char x3_PadData[];

/* Typed views of the unsized objects: the extern stays unsized, so the symbols and their addressing are unchanged. */
#define gGameLoopRuntime (*GAME_LOOP_BLOCK)
#define gPadData (*(PadRecord *)x3_PadData)

s32 x3_Vibration_Stop();
s32 x3_xglPacketSetSendMode();
s32 x3_musicQueueReset();
s32 x3_gameRoutineStackPop();
s32 x3_soundCueSnapshotSave();
s32 x3_soundCueResetAtSystemReset();
s32 x3_slotReleaseFixedSlots();
s32 x3_sefResetWorldAndPackages();
s32 x3_cameraActorFalloffReset();
s32 x3_messageSystemShutdown();
s32 x3_XenoActorPoolInitDefault();
s32 x3_njPlaneSetHook();
s32 x3_gameClearRuntimeFlag();
s32 x3_mapUnitTableClear();
s32 x3_xglRenderClearFrame();

/* Clears the loop flags 0x110 and shuts down the per-scene subsystems (battle win state, movie, sound, rumble, actor
 * pool, render frame). */
void x3_gameResetRuntimeState(void) {
    gGameLoopRuntime.loopFlags &= ~0x110;
    x3_sefResetWorldAndPackages();
    x3_slotReleaseFixedSlots();
    x3_njPlaneSetHook(0);
    x3_gameClearRuntimeFlag();
    x3_cameraActorFalloffReset();
    x3_messageSystemShutdown();
    x3_soundCueSnapshotSave();
    x3_musicQueueReset();
    x3_soundCueResetAtSystemReset();
    x3_mapUnitTableClear();
    x3_XenoActorPoolInitDefault();
    x3_Vibration_Stop();
    x3_xglPacketSetSendMode(0);
    x3_xglRenderClearFrame();
    x3_gameRoutineStackPop(0);
}

s32 x3_gameOverScreen();

/* Shuts the task queue down: clears the state twice, then runs gameOverScreen. */
void x3_gameStopTasks(void) {
    x3_gameRoutineStackPop(0);
    x3_gameRoutineStackPop(0);
    x3_gameOverScreen();
}

/* Button masks of the pad halfwords (PadRecord.held/pressed/repeated, SDK bit layout). */
enum PadButton {
    PAD_BUTTON_SELECT = 0x100,
    PAD_BUTTON_START = 0x800,
    PAD_BUTTON_UP = 0x1000,
    PAD_BUTTON_RIGHT = 0x2000,
    PAD_BUTTON_DOWN = 0x4000,
    PAD_BUTTON_LEFT = 0x8000,
    PAD_BUTTON_L1 = 0x4,
    PAD_BUTTON_R1 = 0x8,
    PAD_BUTTON_TRIANGLE = 0x10,
    PAD_BUTTON_CIRCLE = 0x20
};

/* Rows of the debug stage menu (debugStageMenuStep). */
enum DebugMenuRow {
    DEBUG_MENU_ROW_MODE,
    DEBUG_MENU_ROW_NUMBER,
    DEBUG_MENU_ROW_ENTRY,
    DEBUG_MENU_ROW_RESTORE,
    DEBUG_MENU_ROW_LAST = DEBUG_MENU_ROW_RESTORE
};

#define DEBUG_MENU_MODE_LAST 2
#define DEBUG_MENU_NUMBER_MAX 9999
#define DEBUG_MENU_ENTRY_LAST 14

/* Map selection handed from the debug menu to gameStartSelectedMap (same layout as PlaceHalfwordBits.half). */
typedef struct DebugSelection {
    s16 mapId;
    s16 rosterId;
} DebugSelection;

void x3_debugStageMenuStep(DebugSelection *selection);
s32 x3_gameRoutineReplace();

/* Sets the pad repeat for every port, clears the frame and runs the debug stage menu (debugStageMenuStep) as the next
 * step. */
void x3_gameEnterPadRepeatState(void) {
    x3_xglPadSetRepeat(-1, 0xF00C, 5, 1);
    x3_xglRenderClearFrame();
    x3_gameRoutineReplace(x3_debugStageMenuStep, 1);
}

/* One row of the debug stage menu table gDebugMenuEntries. */
typedef struct DebugMenuEntry {
    s16 id;
    s16 unk_02;
    char *name;
} DebugMenuEntry;

extern unsigned char x3_gDebugMenuBlock[];

extern s32 x3_gDebugMenuRow;
extern s32 x3_gDebugMenuMode;
extern s32 x3_gDebugMenuNumber;
extern s32 x3_gDebugMenuEntryIndex;

extern char *x3_gDebugMenuModeNames[];
void x3_gameResetRuntimeState(void);
void x3_gameEnterPadRepeatState(void);

typedef union PlaceHalfwordBits {
    s64 all;
    struct {
        u16 held;
        s16 pressed;
    } half;
} PlaceHalfwordBits;

/* Kept apart: the union view of the place word (resetCombo, +0x08) decides the emitted halfword stores. */
typedef struct GameLoopPlaceBitsView {
    u8 unk_00[8];
    PlaceHalfwordBits placeBits;
} GameLoopPlaceBitsView;

#define gGameLoopPlaceBits (*(GameLoopPlaceBitsView *)x3_gGameLoopRuntimeStorage)

void x3_gameStartSelectedMap(PlaceHalfwordBits *placeBits);
void x3_gameRoutineStackPush();
s32 x3_saveScreenRun();

/* Debug stage menu: four rows (mode, map number, table entry, restore). Circle on the number row hands the map to
 * gameStartSelectedMap. */
void x3_debugStageMenuStep(DebugSelection *selection) {
    extern DebugMenuEntry x3_gDebugMenuEntries[];
    char title[64];
    s32 held = gPadData.held | gPadData.directionHeld;
    s32 pressed = gPadData.pressed | gPadData.directionPressed;
    s32 repeated = gPadData.repeated | gPadData.directionRepeated;
    if ((held & PAD_BUTTON_SELECT) && (pressed & PAD_BUTTON_START)) {
        x3_gameRoutineReplace(x3_gameResetRuntimeState, 0);
        return;
    }
    if (pressed & PAD_BUTTON_UP) {
        x3_gDebugMenuRow = x3_gDebugMenuRow > 0 ? --x3_gDebugMenuRow : DEBUG_MENU_ROW_LAST;
    }
    if (pressed & PAD_BUTTON_DOWN) {
        x3_gDebugMenuRow = x3_gDebugMenuRow < DEBUG_MENU_ROW_LAST ? ++x3_gDebugMenuRow : 0;
    }
    switch (x3_gDebugMenuRow) {
    case DEBUG_MENU_ROW_MODE:
        if (repeated & PAD_BUTTON_LEFT) {
            x3_gDebugMenuMode = x3_gDebugMenuMode > 0 ? --x3_gDebugMenuMode : DEBUG_MENU_MODE_LAST;
        }
        if (repeated & PAD_BUTTON_RIGHT) {
            x3_gDebugMenuMode = x3_gDebugMenuMode < DEBUG_MENU_MODE_LAST ? ++x3_gDebugMenuMode : 0;
        }
        *(s32 *)x3_gDebugMenuBlock = x3_gDebugMenuMode;
        break;
    case DEBUG_MENU_ROW_NUMBER:
        if (repeated & PAD_BUTTON_LEFT) {
            x3_gDebugMenuNumber = x3_gDebugMenuNumber > 0 ? --x3_gDebugMenuNumber : DEBUG_MENU_NUMBER_MAX;
        }
        if (repeated & PAD_BUTTON_RIGHT) {
            x3_gDebugMenuNumber = x3_gDebugMenuNumber < DEBUG_MENU_NUMBER_MAX ? ++x3_gDebugMenuNumber : 0;
        }
        if (repeated & PAD_BUTTON_L1) {
            x3_gDebugMenuNumber = x3_gDebugMenuNumber >= 100 ? x3_gDebugMenuNumber - 100 : x3_gDebugMenuNumber + 9900;
        }
        if (repeated & PAD_BUTTON_R1) {
            x3_gDebugMenuNumber = x3_gDebugMenuNumber < 9899 ? x3_gDebugMenuNumber + 100 : x3_gDebugMenuNumber - 9900;
        }
        if (pressed & PAD_BUTTON_CIRCLE) {
            if (x3_gDebugMenuNumber) {
                selection->mapId = x3_gDebugMenuNumber;
                selection->rosterId = x3_gDebugMenuEntries[x3_gDebugMenuEntryIndex].id;
                x3_gameRoutineReplace(x3_gameEnterPadRepeatState, 0);
                x3_gameRoutineStackPush(x3_gameStartSelectedMap, 0);
            }
        }
        break;
    case DEBUG_MENU_ROW_ENTRY:
        if (repeated & PAD_BUTTON_LEFT) {
            x3_gDebugMenuEntryIndex = x3_gDebugMenuEntryIndex > 0 ? --x3_gDebugMenuEntryIndex : DEBUG_MENU_ENTRY_LAST;
        }
        if (repeated & PAD_BUTTON_RIGHT) {
            x3_gDebugMenuEntryIndex = x3_gDebugMenuEntryIndex < DEBUG_MENU_ENTRY_LAST ? ++x3_gDebugMenuEntryIndex : 0;
        }
        break;
    case DEBUG_MENU_ROW_RESTORE:
        if (pressed & PAD_BUTTON_CIRCLE) {
            if (x3_saveScreenRun(1)) {
                x3_stateRestore(&x3_gSaveImage.savedState);
                x3_gDebugMenuNumber = x3_gSaveImage.savedState.saveTag;
            }
        }
        break;
    }
    sprintf(title, "\022\010\010Compiled on %s %s", "Jul 12 2006", "13:22:53");
    x3_xglFontDebugPrintf(16, 16, title);
    x3_xglFontDebugPrintf(16, 32, "Map :%s", x3_gDebugMenuModeNames[x3_gDebugMenuMode]);
    x3_xglFontDebugPrintf(16, 42, "No. :%4d", x3_gDebugMenuNumber);
    x3_xglFontDebugPrintf(16, 52, "MDL :%s", x3_gDebugMenuEntries[x3_gDebugMenuEntryIndex].name);
    ((void (*)())x3_xglFontDebugPrintf)(16, 62, "MCLOAD");
    x3_xglFontDebugPrintf(8, x3_gDebugMenuRow * 10 + 32, ">");
}

void x3_gameLoadMapStep(s16 *out);

/* Applies a map selection: stores its map id, resets the party for the chosen roster id (1..10 and 13..16 are the
 * others) and continues in gameLoadMapStep. */
void x3_gameStartSelectedMap(PlaceHalfwordBits *placeBits) {
    s32 memberIndex;
    s32 pressed;
    u16 held;

    held = placeBits->half.held;
    gGameLoopPlaceBits.placeBits.half.held = held;
    gGameLoopPlaceBits.placeBits.half.pressed = -1;
    pressed = placeBits->half.pressed;
    if (pressed >= 0) {
        gGameLoopRuntime.cursorEntryId = pressed;
        memberIndex = 0;
        x3_battleRosterPairReset();
        x3_battleRosterEntryIdAdd(pressed);
        do {
            if (memberIndex + 1 != pressed) {
                x3_battleRosterEntryIdAdd(memberIndex + 1);
            }
            memberIndex++;
        } while (memberIndex < 10);
        memberIndex = 0;
        do {
            if (memberIndex + 13 != pressed) {
                x3_battleRosterEntryIdAdd(memberIndex + 13);
            }
            memberIndex++;
        } while (memberIndex < 4);
        if (pressed < 13) {
            x3_battleCurrentRosterIndexSet(0);
            x3_battleRosterCursorSet(0, 0);
        } else {
            x3_battleCurrentRosterIndexSet(1);
            x3_battleRosterCursorSet(0, 1);
        }
    }
    x3_xglPadSetDefaults();
    x3_gameRoutineReplace(x3_gameLoadMapStep, 0);
}

typedef struct GameLoopPlaceHalves {
    u8 unk_00[8];
    s16 placeHalves[4];
} GameLoopPlaceHalves;

#define gGameLoopPlaceHalves (*(GameLoopPlaceHalves *)x3_gGameLoopRuntimeStorage)

s32 x3_databaseFlagsClear();

/* Starts map 7000 with the default roster, clears the script tables and continues in gameLoadMapStep. */
void x3_gameStartDefaultMap(void) {
    gGameLoopRuntime.unk_1C4 = 0;
    gGameLoopPlaceHalves.placeHalves[0] = 7000;
    gGameLoopPlaceHalves.placeHalves[1] = -1;
    x3_battleRosterPairReset();
    x3_battleCurrentRosterIndexSet(0);
    x3_battleRosterEntryIdAdd(1);
    x3_battleRosterEntryIdAdd(8);
    x3_battleRosterEntryIdAdd(7);
    x3_battleRosterCursorSet(0, 0);
    x3_databaseFlagsClear();
    x3_gameRoutineReplace(x3_gameLoadMapStep, 0);
}

/* Kept apart: the bitfield halves at +0x08 and the float position at +0x18 of the game loop runtime. */
typedef struct GameLoopPlacementView {
    s32 loopFlags; /* +0x00 */
    u8 unk_04[4];
    s32 mapId : 16;    /* +0x08 */
    s32 subMapId : 16; /* +0x0A */
    u8 unk_0C[8];
    u8 colorRed; /* +0x14 */
    u8 colorGreen;
    u8 colorBlue;
    u8 colorAlpha;
    f32 positionX; /* +0x18 */
    f32 positionY;
    f32 positionZ;
    f32 positionW;
    u8 unk_28[0x1c4 - 0x28];
    s32 unk_1C4; /* +0x1C4 */
    u8 unk_1C8[0x100];
} GameLoopPlacementView;

#define gGameLoopPlacement (*(GameLoopPlacementView *)x3_gGameLoopRuntimeStorage)

/* Starts the saved placement: copies the saved state's id and position into the runtime block and restores its
   state. */
void x3_gameStartSavedPlacement() {
    StateSaveImage *placement = &x3_gSaveImage.savedState;
    /* The low half of saveTag as a u16: plain placement->saveTag (also with a (u16) cast) schedules the first position
     * store ahead of the two id stores. */
    gGameLoopPlacement.mapId = *(u16 *)&placement->saveTag;
    gGameLoopPlacement.subMapId = -1;
    gGameLoopPlacement.unk_1C4 = 0;
    gGameLoopPlacement.positionX = placement->positionX;
    gGameLoopPlacement.positionY = placement->positionY;
    gGameLoopPlacement.positionZ = placement->positionZ;
    gGameLoopPlacement.positionW = placement->positionW;
    gGameLoopPlacement.loopFlags |= 0x800000;
    x3_stateRestore(placement);
    x3_xglMcImageUnpack();
    if (x3_bitmapTestBit(0xc7)) {
        gGameLoopPlacement.loopFlags |= 0x8000000;
    }
    if (gGameLoopPlacement.mapId == 0x1db0) {
        gGameLoopPlacement.mapId = 0x5a0;
        gGameLoopPlacement.positionX = 8.2f;
        gGameLoopPlacement.positionY = 1.2f;
        gGameLoopPlacement.positionZ = 4.31f;
        gGameLoopPlacement.positionW = 0;
        x3_storyProgressSet(0x16e);
    }
    x3_gameRoutineReplace(x3_gameLoadMapStep, 0);
}

extern u16 x3_gReplayRequest[];

/* Starts the map requested through gReplayRequest (map id and two flag bits), restores the saved state and continues in
 * gameLoadMapStep. */
void x3_gameStartRequestedMap(void) {
    u16 *mapRequest = x3_gReplayRequest;
    s32 requestBits;

    gGameLoopPlaceHalves.placeHalves[1] = -1;
    gGameLoopPlaceHalves.placeHalves[0] = mapRequest[1];
    gGameLoopRuntime.unk_1C4 = 0;
    x3_stateRestore(&x3_gSaveImage.savedState);
    x3_xglMcImageUnpack();
    x3_battleRosterPairReset();
    x3_battleCurrentRosterIndexSet(0);
    x3_battleRosterEntryIdAdd(1);
    x3_battleRosterCursorSet(0, 0);
    requestBits = mapRequest[0];

    if (requestBits & 1) {
        gGameLoopRuntime.loopFlags |= 0x01000000;
    }
    if (requestBits & 2) {
        gGameLoopRuntime.loopFlags |= 0x02000000;
    }
    x3_gameRoutineReplace(x3_gameLoadMapStep, 0);
}

const char x3_gDebugValueFormat[24] = "NO MAP [%4d]";

/* Prints the value at the debug position; start or circle returns to the loop. */
void x3_debugPrintValue(s16 *printedValue) {
    x3_xglFontDebugPrintf(8, 0x20, x3_gDebugValueFormat, *printedValue);
    if (gPadData.pressed & (PAD_BUTTON_START | PAD_BUTTON_CIRCLE)) {
        x3_gameRoutineStackPop(0);
    }
}

void x3_intermissionScreenRun();
s32 x3_gameIdFileLoad();
void x3_gameWaitSceneLoad(void);

/* Prepares the next scene load: sets the wait counters to 15, stops rumble, loads the requested map and falls back to
 * the value printer when the load fails. */
void x3_gameLoadMapStep(s16 *mapIdOut) {
    x3_gameRoutineReplace(x3_gameWaitSceneLoad, 0);
    x3_xglClockSampleDayTime();
    x3_intermissionScreenRun();
    gGameLoopRuntime.frameCountdown = 15;
    gGameLoopRuntime.waitFrames = 15;
    gGameLoopRuntime.scaleObject = 0;
    x3_Vibration_Stop();
    x3_mapUnitTableClear();
    if (x3_gameIdFileLoad(gGameLoopPlaceHalves.placeHalves[0], 0) == 0) {
        *mapIdOut = gGameLoopPlaceHalves.placeHalves[0];
        x3_gameRoutineReplace(x3_debugPrintValue, 0);
    }
    gGameLoopRuntime.displayFlags = 0;
}

/* Kept apart: the unsigned sceneKind field type decides the emitted compare (sltiu). */
typedef struct UnsignedSceneStateRecord {
    s32 unk_00;
    u32 sceneKind;
} UnsignedSceneStateRecord;

typedef struct UnsignedRuntimeStateBlock {
    u8 unk_000[8];
    UnsignedSceneStateRecord runtimeRecord; /* +0x08: its sceneKind (+0x0C) is the runtime scene state */
    u8 unk_010[0x310 - 0x10];
    UnsignedSceneStateRecord sceneRecord;
} UnsignedRuntimeStateBlock;

void x3_gameSetupSceneMemory(void);
s32 x3_xglCdReadQueuedCount();
RuntimeStateBlock *x3_stateBlockGet();
void x3_musicQueueClear();
void x3_stateBlockCommit();

/* Waits for the load, sets loop flag 0x20000000 from the scene transition and commits the state block. */
void x3_gameWaitSceneLoad(void) {
    UnsignedRuntimeStateBlock *sceneStateBlock;
    UnsignedSceneStateRecord *sceneRecord;
    UnsignedSceneStateRecord *runtimeSceneRecord;
    u32 sceneKind;

    sceneStateBlock = ((UnsignedRuntimeStateBlock * (*)()) x3_stateBlockGet)();
    runtimeSceneRecord = &sceneStateBlock->runtimeRecord;
    sceneRecord = &sceneStateBlock->sceneRecord;
    if (x3_xglCdReadQueuedCount(2) != 0) {
        return;
    }
    sceneKind = sceneRecord->sceneKind;
    gGameLoopRuntime.loopFlags &= ~0x20000000;
    switch (sceneKind) {
    case 0:
    case 1:
    case 3:
        switch (runtimeSceneRecord->sceneKind) {
        case 4:
        case 5:
        case 6:
            gGameLoopRuntime.loopFlags |= 0x20000000;
            x3_musicQueueFadeStop(8);
            break;
        }
        break;
    case 4:
    case 5:
        x3_musicQueueClear();
        gGameLoopRuntime.musicKey = 0;
        break;
    }
    if (runtimeSceneRecord->sceneKind == 2) {
        gGameLoopRuntime.musicKey = 0;
    }
    x3_stateBlockCommit();
    x3_gameRoutineReplace(x3_gameSetupSceneMemory, 1);
}

void x3_gameInitSceneSubsystems(void);
void x3_poolReleaseNonMatching();
void x3_memoryBanksReset();
void x3_memoryBanksReserve();
void x3_stateBlockSetHead();
void x3_sceneSlotIdsClear();
void x3_sbPlaceScriptLoad();
s32 x3_sceneSlotLoadRequest();

/* Sets up the memory banks for the scene kind in the state block, then starts its scene handle (sceneSlotLoadRequest).
 */
void x3_gameSetupSceneMemory(void) {
    SceneStateRecord *scene;

    scene = &x3_stateBlockGet()->sceneRecord;
    gGameLoopRuntime.loopFlags = (gGameLoopRuntime.loopFlags & 0x3FF00000) | 3;
    x3_poolReleaseNonMatching(1, 0xCF000000, 0xFF000000);
    x3_memoryBanksReset(240);
    x3_memoryBanksReserve(1);
    switch (scene->sceneKind) {
    default:
    case 0:
        gGameLoopRuntime.loopFlags &= ~1;
        x3_memoryBanksReset(12);
        x3_memoryBanksReserve(2);
        break;
    case 1:
        gGameLoopRuntime.loopFlags = (gGameLoopRuntime.loopFlags & ~1) | 0x20;
        x3_memoryBanksReserve(14);
        break;
    case 2:
        x3_memoryBanksReset(8);
        x3_memoryBanksReserve(6);
        x3_musicQueueClear();
        break;
    case 3:
        x3_memoryBanksReset(12);
        x3_memoryBanksReserve(2);
        break;
    case 4:
        x3_memoryBanksReset(12);
        x3_memoryBanksReserve(2);
        x3_sceneSlotIdsClear(1);
        x3_soundCueSnapshotSave();
        break;
    case 5:
        x3_memoryBanksReset(8);
        x3_memoryBanksReserve(6);
        x3_sceneSlotIdsClear(1);
        x3_soundCueSnapshotSave();
        break;
    case 6:
        x3_memoryBanksReset(12);
        x3_memoryBanksReserve(2);
        x3_sceneSlotIdsClear(1);
        x3_soundCueSnapshotSave();
        break;
    }
    if (scene->sceneHandle != 0) {
        gGameLoopRuntime.loopFlags &= ~2;
        x3_stateBlockSetHead(gGameLoopRuntime.unk_1C4);
        x3_sceneSlotLoadRequest(scene->sceneHandle, 0, 0);
    }
    x3_sbPlaceScriptLoad((s16)gGameLoopRuntime.placeWord, 0);
    x3_gameRoutineReplace(x3_gameInitSceneSubsystems, 1);
}

void x3_sceneRecordUpdate(void);
void x3_studioCameraInit();
void x3_studioMainCameraSetup();
void x3_xglCullingMapClear();
void x3_tiGlobalCollClearHandle();
void x3_sefResetWorldAndFiles();
void x3_elevatorTableReset();
void x3_slotMemoryLayoutInit();
void x3_battleRosterCacheRefresh();
void x3_gameLoopRebuildQueue();
s32 x3_characterInfoHasFlag800();
void x3_residentFileRequest();
void x3_menuAtlasLoadForStoryProgress();
void x3_partyResourcesRequest();
s32 x3_sefSetSceneMode();

/* Initializes the scene subsystems (camera, culling map, actor pool, map flags) and clears the runtime handles. */
void x3_gameInitSceneSubsystems(void) {
    SceneStateRecord *sceneRecord;
    RuntimeStateBlock *sceneStateBlock;

    sceneStateBlock = x3_stateBlockGet();
    sceneRecord = &sceneStateBlock->sceneRecord;
    x3_studioCameraInit();
    x3_studioMainCameraSetup();
    x3_xglCullingMapClear();
    x3_Vibration_Stop();
    x3_XenoActorPoolInitDefault();
    x3_tiGlobalCollClearHandle();
    x3_sefResetWorldAndFiles();
    x3_sefSetSceneMode(1);
    x3_elevatorTableReset();
    x3_slotMemoryLayoutInit(20);
    x3_battleRosterCacheRefresh();
    x3_gameLoopRebuildQueue();
    gGameLoopRuntime.nextPlaceNumber = 0;
    gGameLoopRuntime.nextEntryMarker = -1;
    gGameLoopRuntime.effectHandle = 0;
    gGameLoopRuntime.activeHandle = 0;
    gGameLoopRuntime.pendingHandle = 0;
    gGameLoopRuntime.scale16C = x3_characterInfoHasFlag800(gGameLoopRuntime.cursorEntryId) ? 5.0f : 1.0f;
    gGameLoopRuntime.trapCount = 0;
    memset(gGameLoopRuntime.scriptParamSlots, 0, sizeof(gGameLoopRuntime.scriptParamSlots));
    x3_residentFileRequest();
    x3_menuAtlasLoadForStoryProgress(0);
    if (sceneRecord->sceneKind != 4) {
        x3_partyResourcesRequest();
    }
    x3_gameRoutineReplace(x3_sceneRecordUpdate, 0);
}

s32 x3_GameSynopsisCrossfadeWait();
s32 x3_xglRenderLockClear();
s32 x3_xglCdWaitQueueDrain();
s32 x3_sceneListSubmitKeys();
s32 x3_gameLoopLoadStreams();
s32 x3_streamInstallPoll();
s32 x3_gameLoopLoadFirstStream();
void x3_gameSetupSceneNatives(void);
void x3_gameAbortSceneShutdown(void);
s32 x3_slotLoadedId();
s32 x3_stateBlockReset();
s32 x3_slotZeroLoadDecode();
s32 x3_stageSetup();
s32 x3_soundCueReset();

/* Per-frame scene update: resets the state block, runs the streams and picks the next step by the loop flags. */
void x3_sceneRecordUpdate(void) {
    SceneStateRecord *sceneRecord;
    RuntimeStateBlock *sceneBlock;

    sceneRecord = &x3_stateBlockGet()->sceneRecord;
    if (x3_slotLoadedId(0) == 0) {
        return;
    }
    x3_stateBlockReset();
    if (!(gGameLoopRuntime.loopFlags & 2)) {
        x3_slotZeroLoadDecode();
        x3_stageSetup();
    }
    x3_gameLoopLoadStreams();
    if (sceneRecord->sceneKind != 4) {
        sceneBlock = x3_stateBlockGet();
        x3_sceneListSubmitKeys(&sceneBlock->sceneRecord);
    }
    x3_xglCdWaitQueueDrain(0, 1, 0);
    x3_soundCueReset();
    x3_streamInstallPoll(1);
    x3_gameLoopLoadFirstStream(0);
    x3_GameSynopsisCrossfadeWait();
    if (gGameLoopRuntime.loopFlags & 0x04000000) {
        x3_gameRoutineReplace(x3_gameAbortSceneShutdown, 0);
        return;
    }
    x3_xglClockShiftStartTime();
    if (!(gGameLoopRuntime.loopFlags & 0x10000000)) {
        x3_xglRenderClearFrame();
    }
    x3_xglRenderLockClear();
    x3_gameRoutineReplace(x3_gameSetupSceneNatives, 0);
}

typedef struct BcfState {
    s32 flags;
    u8 unk_04[0x6];
    s16 unk_0A;
    u8 unk_0C[0xC];
    f32 posX;
    f32 posY;
    f32 posZ;
    f32 unk_24;
    u8 unk_28[0x100 - 0x28];
    void *camera;
    u8 unk_104[0x1E8 - 0x104];
    f32 shadowPlaneNear;
    f32 shadowPlaneFar;
} BcfState;

#define gBcfState (*(BcfState *)x3_gGameLoopRuntimeStorage)

s32 x3_musicQueueCountGet();
void x3_xevSetMode(s32 driveStatus);
void x3_eventViewerResetStart();
s32 x3_eventViewerCdPoll();
void x3_sbNativeOwnersInit();
void x3_cameraInitModule();
void x3_cameraInit();
void x3_messageSystemInit();
void x3_sbRegisterIdNatives();
void x3_enepcRegisterNatives();
void x3_addDefaultNativeOwner();
void x3_scriptRegisterNatives();
void x3_sbNativeOwnersRegister();
void x3_batNativesRegister();
void x3_sbRegisterNativeOwner();
ActorSlotRecord *x3_playerSlotCreate();
f32 x3_mapUnitSetPosition();
void x3_mapUnitSetRotation();
f32 x3_markerPositionGet();
void x3_cameraSetCurrent();
void x3_fieldAiSetPlayerActor();
void x3_gameStartSbImageClearColor(void);
void x3_gameStartSbImage(void);

#define ZERO_VECTOR(v) __asm__("sqc2 $vf0, 0(%0)" : : "r"(v) : "memory")

/* Registers the natives and the camera of the new scene and picks the next step by the scene state (6 starts
 * gameStartSbImageClearColor). */
void x3_gameSetupSceneNatives(void) {
    RuntimeStateBlock *sceneStateBlock;
    SceneStateRecord *sceneRecord;
    ActorSlotRecord *sceneSlot;
    f32 x3_gCameraFalloffFractions[4];
    f32 zoom;

    sceneStateBlock = x3_stateBlockGet();
    sceneRecord = &sceneStateBlock->sceneRecord;
    if (gBcfState.flags & 0x20000000) {
        if (x3_musicQueueCountGet() != 0) {
            return;
        }
        if (x3_soundSlotSetVolume(0, 0, -1) != 0) {
            return;
        }
    }
    if (sceneRecord->sceneKind == 4) {
        x3_xevSetMode(1);
        x3_eventViewerResetStart(sceneStateBlock->eventViewerState);
        x3_eventViewerCdPoll();
    }
    x3_sbNativeOwnersInit();
    x3_cameraInitModule();
    x3_cameraInit();
    x3_messageSystemInit();
    x3_sbRegisterIdNatives();
    x3_enepcRegisterNatives();
    x3_addDefaultNativeOwner();
    x3_scriptRegisterNatives();
    x3_sbNativeOwnersRegister();
    x3_batNativesRegister();
    x3_sbRegisterNativeOwner();
    sceneSlot = x3_playerSlotCreate();
    if (sceneSlot != 0) {
        gBcfState.camera = sceneSlot;
        if (gBcfState.flags & 0x800000) {
            ZERO_VECTOR(x3_gCameraFalloffFractions);
            x3_gCameraFalloffFractions[0] = gBcfState.posX;
            x3_gCameraFalloffFractions[1] = gBcfState.posY;
            x3_gCameraFalloffFractions[2] = gBcfState.posZ;
            x3_mapUnitSetPosition(sceneSlot, x3_gCameraFalloffFractions);
            ZERO_VECTOR(x3_gCameraFalloffFractions);
            x3_gCameraFalloffFractions[1] = gBcfState.unk_24;
            x3_mapUnitSetRotation(sceneSlot, x3_gCameraFalloffFractions);
        } else {
            ZERO_VECTOR(x3_gCameraFalloffFractions);
            zoom = x3_markerPositionGet(x3_gCameraFalloffFractions, gBcfState.unk_0A) * 0.0015339807f;
            x3_mapUnitSetPosition(sceneSlot, x3_gCameraFalloffFractions);
            ZERO_VECTOR(x3_gCameraFalloffFractions);
            x3_gCameraFalloffFractions[1] = zoom;
            x3_mapUnitSetRotation(sceneSlot, x3_gCameraFalloffFractions);
        }
        x3_cameraSetCurrent(sceneSlot->actor);
        x3_fieldAiSetPlayerActor((s32)sceneSlot->actor);
        gBcfState.shadowPlaneNear = 2.0f;
        gBcfState.shadowPlaneFar = -2.0f;
        if (sceneSlot->slotFlags & 0x100) {
            gBcfState.shadowPlaneNear = 10.0f;
            gBcfState.shadowPlaneFar = -10.0f;
        }
    }
    if (sceneRecord->sceneKind == 6) {
        x3_gameRoutineReplace(x3_gameStartSbImageClearColor, 0);
    } else {
        x3_gameRoutineReplace(x3_gameStartSbImage, 0);
    }
}

void x3_gameSendSceneColor(void);
s32 x3_sbLoadedFileGet();
s32 x3_sbNativeBufferGet();
s32 x3_sbImageLinkImports();
s32 x3_slotTransitionFramesLeft();
s32 x3_sbStartImage();

/* Starts the script image of the current native owner, then clears the color bytes in gameSendSceneColor. */
void x3_gameStartSbImage(void) {
    s32 imageId;

    if ((gGameLoopRuntime.loopFlags & 0x10000000) || (x3_slotTransitionFramesLeft() == 0)) {
        x3_slotReleaseFixedSlots();
        if (x3_sbLoadedFileGet(0) != 0) {
            imageId = x3_sbNativeBufferGet(0);
            gGameLoopRuntime.loopFlags |= 0x10;
            x3_sbImageLinkImports(imageId);
            x3_sbStartImage(imageId);
        }
        x3_gameRoutineReplace(x3_gameSendSceneColor, 0);
    }
}

extern s32 x3_gScratchpadColorCommand[];
void x3_gameStartPlaceMusic(void);
void x3_filterPrevFadeAwayStart(s32 *sendParams);

/* Sends the stored color to the scratchpad, clears it with the environment color and enters gameStartPlaceMusic (which
 * starts the music of the place). */
void x3_gameSendSceneColor(void) {
    s32 *commandBlock;

    if (!(gGameLoopRuntime.loopFlags & 0x10000000)) {
        commandBlock = (s32 *)x3_gScratchpadColorCommand;
        commandBlock[1] = gGameLoopRuntime.colorRed;
        commandBlock[2] = gGameLoopRuntime.colorGreen;
        commandBlock[3] = gGameLoopRuntime.colorBlue;
        x3_filterPrevFadeAwayStart(commandBlock);
    }
    gGameLoopRuntime.colorBlue = 0;
    gGameLoopRuntime.colorGreen = 0;
    gGameLoopRuntime.colorRed = 0;
    x3_gEnvFlags.color.red = x3_gEnvFlags.color.green = x3_gEnvFlags.color.blue = 0;
    gGameLoopRuntime.loopFlags = (gGameLoopRuntime.loopFlags & 0xFF3FFFFF) | 0x100;
    x3_gameRoutineReplace(x3_gameStartPlaceMusic, 0);
}

s32 x3_poolBlockWalkReport();
void x3_gameMainPlayStep();
s32 x3_sbBattleScriptLoad();

/* Re-applies the music of the place and the handles; the place pair 0xDAC (current) / 0xDB6 (previous) clears the pad
 * directions and buttons. */
void x3_gameStartPlaceMusic(void) {
    x3_poolBlockWalkReport();
    if (gGameLoopRuntime.loopFlags & 0x20000000) {
        x3_musicQueuePlay(gGameLoopRuntime.musicKey, -1, 8, 0x20);
    } else {
        x3_musicQueuePlay(gGameLoopRuntime.musicKey, -1, 0, 0x20);
    }
    if (gGameLoopRuntime.pendingHandle != 0) {
        x3_sbBattleScriptLoad(gGameLoopRuntime.pendingHandle, 1);
    }
    if (gGameLoopRuntime.activeHandle != 0) {
        x3_sceneSlotLoadRequest(gGameLoopRuntime.activeHandle, 1, 1);
    }
    if ((gGameLoopRuntime.placeWord & ((0xFFFFLL << 0x20) | 0xFFFF)) == ((0xDB6LL << 0x20) | 0xDAC)) {
        gPadData.leftY = 0;
        gPadData.leftX = 0;
        gPadData.position[3] = 0;
        gPadData.position[2] = 0;
        gPadData.held = 0;
    }
    x3_gameRoutineReplace(x3_gameMainPlayStep, 0);
}

/* Variant of gameStartSbImage plus the color clear, entered from gameSetupSceneNatives when the scene state is 6. */
void x3_gameStartSbImageClearColor(void) {
    s32 imageId;

    if (x3_xglCdReadQueuedCount(0) == 0 && x3_slotTransitionFramesLeft() == 0) {
        ((void (*)())x3_slotReleaseFixedSlots)();
        gGameLoopRuntime.colorBlue = 0;
        gGameLoopRuntime.colorGreen = 0;
        gGameLoopRuntime.colorRed = 0;
        x3_gEnvFlags.color.blue = 0;
        x3_gEnvFlags.color.green = 0;
        x3_gEnvFlags.color.red = 0;
        gGameLoopRuntime.loopFlags = (gGameLoopRuntime.loopFlags & 0xFF3FFFFF) | 0x100;
        x3_poolBlockWalkReport();
        x3_gameRoutineReplace(x3_gameMainPlayStep, 0);
        if (x3_sbLoadedFileGet(0) != 0) {
            imageId = x3_sbNativeBufferGet(0);
            x3_sbImageLinkImports(imageId);
            ((void (*)())x3_sbStartImage)(imageId);
            gGameLoopRuntime.loopFlags |= 0x10;
        }
    }
}

/* Filler enum: only its alias set matters, the flag bits are tested as plain masks. */
enum SlotEnumWord { SLOT_ENUM_NONE, SLOT_ENUM_WIDTH = 0x7fffffff };

/* Kept apart from ActorSlotRecord: the enum flag words decide the emitted order. */
typedef struct SlotEnumView {
    enum SlotEnumWord flags; /* +0x00 */
    s32 unk_04;
    s32 unk_08;
    enum SlotEnumWord flagsC; /* +0x0C */
    u8 unk_10[0x154 - 0x10];
    s32 unk_154;        /* +0x154: copied into BattleRequest.unk_00 */
    s32 controllerMode; /* +0x158: controller mode of the slot, the Triangle menu opens only at 0 */
} SlotEnumView;

extern const s32 x3_gMainPlayTriangleParams[];
s32 x3_padStartAndSoftResetHeld();
s32 x3_playerEnemyContact();
s32 x3_MMathRandomNext();
void x3_njPlaneSetRange();
void x3_warningEffectUpdate();
void x3_cameraCaptureOrRestoreSlots();
void x3_soundDriverSetOutputMode();
void x3_soundSlotSetLevelIfStill();
void x3_filterCrossFadeStart();
void x3_gamePartySwitchStart(AlignedVector4 *savedVector);
void x3_jumpPointPreload();
void x3_playerExitTriangleCheck();
void x3_gameRequestContactBattle(void);
void x3_gameRequestScriptedBattle();

/* Kept: the inline helper decides how the flag test is scheduled. */
static inline s32 gameLoopPlaneFlagSet() {
    return gGameLoopRuntime.loopFlags & 0x20;
}

void *x3_RgDispModelFindByKey();

/* Parameters (0x14, 1) of the filterCrossFadeStart call on the triangle path of gameMainPlayStep. */
const s32 x3_gMainPlayTriangleParams[2] = {0x14, 0x01};

/* Main play step of the scene loop: updates the plane hook, handles the triangle button (camera, sound and wait frames)
 * and the pending requests that switch to other steps. */
void x3_gameMainPlayStep() {
    SlotEnumView *actorSlot = (SlotEnumView *)x3_RgDispModelFindByKey(0);
    u16 pressedButtons = gPadData.pressed;
    s32 planeHookActive;
    if (x3_padStartAndSoftResetHeld()) {
        x3_gameAbortRequest();
    }
    x3_MMathRandomNext();
    planeHookActive = gameLoopPlaneFlagSet() != 0;
    if (actorSlot && !(actorSlot->flags & 0x400000)) {
        planeHookActive = 0;
    }
    if (planeHookActive) {
        x3_njPlaneSetRange(x3_itemCountGet(0, 0x38), gGameLoopRuntime.trapCount == 0);
    }
    x3_njPlaneSetHook(planeHookActive);
    x3_warningEffectUpdate();
    if (gGameLoopRuntime.loopFlags & 0x4000000) {
        x3_gameRoutineReplace(x3_gameAbortSceneShutdown, 0);
        return;
    }
    if (gGameLoopRuntime.loopFlags & 0x10000) {
        gGameLoopRuntime.loopFlags |= 0x80000000;
        x3_gameRoutineStackPush(x3_gameRequestScriptedBattle, 0);
        return;
    }
    if (gGameLoopRuntime.loopFlags & 1) {
        return;
    }
    if (!actorSlot) {
        return;
    }
    if (!(gGameLoopRuntime.loopFlags & 0x4800) && (actorSlot->flags & 0x400000) && !actorSlot->controllerMode) {
        if (pressedButtons & PAD_BUTTON_TRIANGLE) {
            x3_cameraCaptureOrRestoreSlots(1);
            x3_soundDriverSetOutputMode(1);
            x3_soundSlotSetLevelIfStill(1, 1);
            x3_mainMenuRun(((s32)actorSlot->flags >> 8) & 1);
            x3_cameraCaptureOrRestoreSlots(0);
            x3_soundDriverSetOutputMode(0);
            x3_soundSlotSetLevelIfStill(1, 0);
            gGameLoopRuntime.waitFrames = 5;
            actorSlot->flagsC &= 0xfff2ffff;
        }
        if (gGameLoopRuntime.waitFrames > 0) {
            gGameLoopRuntime.waitFrames--;
        } else if (actorSlot->flags & 0x10000000) {
            if (x3_battleCurrentRosterCursorAdvance()) {
                x3_filterCrossFadeStart(x3_gMainPlayTriangleParams);
                gGameLoopRuntime.loopFlags |= 8;
                actorSlot->flags &= 0xefbfffff;
                x3_gameRoutineStackPush(x3_gamePartySwitchStart, 0);
                return;
            }
        }
    }
    x3_jumpPointPreload();
    x3_playerExitTriangleCheck();
    if (x3_playerEnemyContact()) {
        gGameLoopRuntime.loopFlags |= 0x80000000;
        x3_gameRoutineStackPush(x3_gameRequestContactBattle, 0);
        return;
    }
}

void x3_gamePartySwitchWait(AlignedVector4 *restoredVector);
extern const s32 x3_gSlotVectorSaveParams[];

/* Parameters (5, 0, 0, 0, 0x80, 0) of the filterPrevFadeAwayStart call in gamePartySwitchStart. */
const s32 x3_gSlotVectorSaveParams[6] = {5, 0, 0, 0, 0x80, 0};

/* Copies the current slot's vector at +0x50 into savedVector, runs partyResourcesUpdate under loop flag 0x40000000 and
 * waits in gamePartySwitchWait. */
void x3_gamePartySwitchStart(AlignedVector4 *savedVector) {
    ActorSlotRecord *actorSlot;
    AlignedVector4 *slotVector;

    actorSlot = (ActorSlotRecord *)x3_RgDispModelFindByKey(0);
    slotVector = &actorSlot->vector50;
    __asm__ __volatile__("lq $8, 0(%2)\n"
                         "sq $8, 0(%1)\n"
                         : "=m"(*savedVector)
                         : "r"(savedVector), "r"(slotVector)
                         : "$8", "memory");
    gGameLoopRuntime.loopFlags |= 0x40000000;
    x3_partyResourcesUpdate();
    gGameLoopRuntime.loopFlags &= 0xBFFFFFFF;
    x3_filterPrevFadeAwayStart((s32 *)x3_gSlotVectorSaveParams);
    x3_gameRoutineReplace(x3_gamePartySwitchWait, 0);
}

/* Writes source back into the current slot's vector at +0x50 when the wait ends and sets its flag 0x400000. */
void x3_gamePartySwitchWait(AlignedVector4 *restoredVector) {
    ActorSlotRecord *actorSlot;
    AlignedVector4 *slotVector;

    if (x3_slotTransitionFramesLeft(restoredVector) == 0) {
        gGameLoopRuntime.loopFlags &= ~8;
        actorSlot = (ActorSlotRecord *)x3_RgDispModelFindByKey(0);
        actorSlot->slotFlags |= 0x400000;
        slotVector = &actorSlot->vector50;
        __asm__ __volatile__("lq $8, 0(%2)\n"
                             "sq $8, 0(%1)\n"
                             : "=m"(*slotVector)
                             : "r"(slotVector), "r"(restoredVector)
                             : "$8", "memory");
        x3_gameRoutineStackPop(0);
    }
}

void x3_gameSuspendPlaceScript(void);
void *x3_RgDispModelFindByActor();

/* Fills the battle request from the event table of the current actor (contact battle; the table must be of type 4) and
 * goes to gameSuspendPlaceScript. */
void x3_gameRequestContactBattle(void) {
    ActorSlotRecord *actorSlot;
    ActorStatusRecord *threadStatus;
    SbThreadEntryTable *threadTable;
    SbThreadEntry *headEntry;
    BattleRequest *battleRequest;
    s32 threadMode;
    s32 threadTableFlags;

    actorSlot = (ActorSlotRecord *)x3_RgDispModelFindByKey(0);
    threadStatus = &actorSlot->threadStatus;
    threadTable = (SbThreadEntryTable *)x3_RgDispModelFindByActor(threadStatus->key);
    headEntry = &threadTable->threadEntries[0];
    battleRequest = &x3_gBattleRequest;
    if (threadTable == 0) {
        gGameLoopRuntime.loopFlags &= 0x7FFFFFFF;
        x3_gameRoutineStackPop(0);
        return;
    }
    if (threadTable->tableTypeId != 4) {
        gGameLoopRuntime.loopFlags &= 0x7FFFFFFF;
        x3_gameRoutineStackPop(0);
        return;
    }
    battleRequest->unk_00 = headEntry->entryWord4;
    battleRequest->unk_04 = (s16)gGameLoopRuntime.queueCount;
    bcopy(gGameLoopRuntime.queue, battleRequest->unk_08, 16);
    battleRequest->battleFlags = 0;
    if (threadStatus->float04 < 0.0f) {
        threadMode = (threadStatus->float08 < 0.0f) ? 2 : 3;
    } else {
        threadMode = (threadStatus->float08 < 0.0f) ? 2 : 0;
    }
    threadTableFlags = threadTable->tableFlags;
    battleRequest->battleMode = threadMode;
    battleRequest->enemySlot = -1;
    battleRequest->enemyRecord = threadTable;
    if (threadTableFlags & 0x40000000) {
        battleRequest->battleMode = 0;
    }
    if (actorSlot->slotFlags & 0x100) {
        battleRequest->battleFlags |= 1;
    }
    if (threadTableFlags & 0x20000000) {
        battleRequest->battleFlags |= 2;
    }
    if (gGameLoopRuntime.loopFlags & 0x40000) {
        battleRequest->battleFlags |= 4;
    }
    if (gGameLoopRuntime.loopFlags & 0x80000) {
        battleRequest->battleFlags |= 0x10;
    }
    if (threadTableFlags & 0x2000) {
        battleRequest->battleFlags |= 8;
    }
    x3_gameRoutineReplace(x3_gameSuspendPlaceScript, 1);
}

/* Fills the battle request for a scripted battle: from the runtime block when flag 0x20000 is set, otherwise from the
 * actor found by id. */
void x3_gameRequestScriptedBattle() {
    BattleRequest *battleRequest;
    SlotEnumView *actorSlot;
    s32 loopFlags;
    actorSlot = (SlotEnumView *)x3_RgDispModelFindByKey(0);
    battleRequest = &x3_gBattleRequest;
    battleRequest->battleFlags = 0;
    battleRequest->enemySlot = -1;
    battleRequest->battleMode = 0;
    battleRequest->enemyRecord = 0;
    if (actorSlot->flags & 0x100) {
        battleRequest->battleFlags = 1;
    }
    loopFlags = gGameLoopRuntime.loopFlags;
    if (loopFlags & 0x40000) {
        battleRequest->battleFlags |= 4;
    }
    if (loopFlags & 0x80000) {
        battleRequest->battleFlags |= 0x10;
    }
    if (loopFlags & 0x20000) {
        battleRequest->unk_00 = gGameLoopRuntime.param160;
        battleRequest->unk_04 = gGameLoopRuntime.effectMode;
        battleRequest->unk_08[0] = gGameLoopRuntime.param160;
        battleRequest->unk_08[1] = gGameLoopRuntime.param164;
        battleRequest->unk_08[2] = gGameLoopRuntime.param168;
        battleRequest->battleFlags |= 2;
    } else {
        actorSlot = (SlotEnumView *)x3_RgDispModelFindByKey(gGameLoopRuntime.param160);
        if (!actorSlot) {
            gGameLoopRuntime.loopFlags &= 0x7ffeffff;
            x3_gameRoutineStackPop(0);
            return;
        }
        battleRequest->unk_00 = actorSlot->unk_154;
        battleRequest->unk_04 = (s16)gGameLoopRuntime.queueCount;
        bcopy(gGameLoopRuntime.queue, battleRequest->unk_08, 16);
        battleRequest->enemyRecord = (SbThreadEntryTable *)actorSlot;
        if (actorSlot->flags & 0x20000000) {
            battleRequest->battleFlags |= 2;
        }
        if (actorSlot->flags & 0x2000) {
            battleRequest->battleFlags |= 8;
        }
    }
    x3_gameRoutineReplace(x3_gameSuspendPlaceScript, 1);
}

void x3_gameActorSetupStep(void);
s32 x3_shatterTransitionStart();
s32 x3_sbThreadsSuspend();
void x3_seVoiceStartDefault(unsigned int handle);

/* Battle encounter step: marks the current script thread slot, suspends the place script threads, stops the fade, saves
 * the sound cue snapshot, plays sound 0x1F and starts the actor setup step. */
void x3_gameSuspendPlaceScript(void) {
    SbThreadEntry *threadEntry;
    s32 threadFlags;
    s32 threadSlot;
    s32 suspendHandle;

    threadEntry = &x3_gBattleRequest.enemyRecord->threadEntries[0];
    if ((x3_gBattleRequest.enemyRecord != 0) && (threadEntry->threadSlot >= 0)) {
        threadFlags = x3_gBattleRequest.battleFlags | BATTLE_REQUEST_SLOT_SAVED;
        x3_gBattleRequest.battleFlags = threadFlags;
        threadSlot = threadEntry->threadSlot;
        x3_gBattleRequest.enemySlot = threadSlot;
    }
    suspendHandle = x3_sbNativeBufferGet(0);
    x3_sbThreadsSuspend(suspendHandle);
    x3_musicQueueFadeStop(0);
    x3_soundCueSnapshotSave();
    x3_seVoiceStartDefault(0x1F);
    x3_shatterTransitionStart();
    x3_gameRoutineReplace(x3_gameActorSetupStep, 0);
}

s32 x3_warningEffectRelease();
s32 x3_gameRunBattle(void);
s32 x3_playerEngineSoundStop();
s32 x3_sefBufferOwnedEffects();
s32 x3_xenoActorFreezeAll();

/* Stops the actor sound, resets the actor attributes and enters the battle (gameRunBattle). */
void x3_gameActorSetupStep(void) {
    s32 actorSoundHandle;

    actorSoundHandle = (s32)x3_RgDispModelFindByKey(0);
    x3_playerEngineSoundStop(actorSoundHandle);
    x3_warningEffectRelease();
    x3_xenoActorFreezeAll(1);
    x3_sefBufferOwnedEffects();
    x3_sefSetSceneMode(0);
    x3_Vibration_Stop();
    gGameLoopRuntime.loopFlags &= ~0x100;
    x3_gameRoutineReplace(x3_gameRunBattle, 1);
}

s32 x3_soundDriverCheckStatus();
s32 x3_soundLayoutModeSelect();
s32 x3_gameLoopLoadSoundStream();
void x3_gameResetSlotAndResume(void);
s32 x3_soundCueSnapshotRestore();
s32 x3_battleRequestRun();
s32 x3_cameraStepPending();

/* Waits for the transition, sets up the camera and sound, then continues in gameResetSlotAndResume (or leaves through
 * gameAbortSceneShutdown on flag 0x4000000). */
s32 x3_gameRunBattle(void) {
    s32 playStateResult;

    playStateResult = x3_xglCdReadQueuedCount(3);
    if (playStateResult == 0) {
        x3_soundDriverCheckStatus(0x13);
        x3_cameraStepPending(1);
        x3_battleRequestRun();
        x3_cameraStepPending(0);
        if (gGameLoopRuntime.loopFlags & 0x04000000) {
            gGameLoopRuntime.loopFlags = gGameLoopRuntime.loopFlags & (~0x100);
            x3_gameRoutineStackPop(0);
            return x3_gameRoutineReplace(x3_gameAbortSceneShutdown, 0);
        }
        x3_soundLayoutModeSelect(0);
        x3_partyResourcesUpdate();
        x3_gameLoopLoadFirstStream(1);
        x3_gameLoopLoadSoundStream();
        x3_soundCueSnapshotRestore();
        x3_musicQueuePlay(gGameLoopRuntime.musicKey, -1, 0, 0x20);
        return x3_gameRoutineReplace(x3_gameResetSlotAndResume, 0);
    }
    return playStateResult;
}

void x3_gameApplyResumeAction(void);
s32 x3_sbThreadsResume();
void x3_XenoActorRewindToRange();
void x3_XenoActorSetMode();
s32 x3_sbEventMessagePost();

/* Clears the current slot's motion and mode, resumes the threads and sets up the next step (gameApplyResumeAction). */
void x3_gameResetSlotAndResume(void) {
    ActorSlotRecord *actorSlot;
    ActorMotionRecord *motion;
    BattleRequest *battleRequest;
    struct XenoActor *model;

    actorSlot = (ActorSlotRecord *)x3_RgDispModelFindByKey(0);
    motion = &actorSlot->motion;
    battleRequest = &x3_gBattleRequest;
    if (actorSlot != 0) {
        model = actorSlot->actor;
        actorSlot->flags &= 0xFFF2FFFF;
        motion->unk_1C = motion->unk_20 = 0.0f;
        motion->unk_92 = 0;
        motion->unk_90 = 0;
        x3_XenoActorRewindToRange(model);
        x3_XenoActorSetMode(model, 0);
    }
    x3_sbThreadsResume(x3_sbNativeBufferGet(0));
    gGameLoopRuntime.loopFlags &= 0x7FFFFFFF;
    if (gGameLoopRuntime.loopFlags & 0x10000) {
        x3_sbEventMessagePost(3, battleRequest->resumeAction, gGameLoopRuntime.param160);
    } else {
        x3_sbEventMessagePost(3, battleRequest->resumeAction, battleRequest->enemyRecord->unk_28);
    }
    x3_gameRoutineReplace(x3_gameApplyResumeAction, 0);
}

void x3_gameStartWaitFrames(void);

/* Resumes the thread entry by its mode, applies the fog override and starts the wait-frames step. */
void x3_gameApplyResumeAction(void) {
    RuntimeStateBlock *sceneStateBlock;
    ActorSlotRecord *actorSlot;
    SbThreadEntryTable *threadTable;
    BattleRequest *battleRequest;
    s32 headEntryWord;
    s32 loopFlag21;

    sceneStateBlock = x3_stateBlockGet();
    actorSlot = (ActorSlotRecord *)x3_RgDispModelFindByKey(0);
    battleRequest = &x3_gBattleRequest;
    switch (battleRequest->resumeAction) {
    case 0:
    case 3:
    case 4: break;
    case 1:
        threadTable = battleRequest->enemyRecord;
        if (threadTable != 0) {
            loopFlag21 = (gGameLoopRuntime.loopFlags >> 21) & 1;
            headEntryWord = threadTable->threadEntries[0].entryWord0;
            if (headEntryWord != 0) {
                x3_saveWordSetBit(headEntryWord, loopFlag21, 1);
            }
            x3_mapUnitRelease(threadTable);
        }
        break;
    case 2:
        if ((gGameLoopRuntime.loopFlags & 0x80) == 0) {
            gGameLoopRuntime.loopFlags &= 0xFFFFFEFF;
            x3_xglRenderClearFrame();
            x3_gameRoutineReplace(x3_gameStopTasks, 0);
            x3_gameRoutineStackPush(x3_gameResetRuntimeState, 0);
            return;
        }
        break;
    }
    x3_sefSetSceneMode(1);
    x3_sefReplayBufferedEffects();
    if (sceneStateBlock->fogBlock != 0) {
        x3_sefSetFogOverride(sceneStateBlock->fogBlock + 704, sceneStateBlock->fogBlock + 720);
    }
    x3_xenoActorFreezeAll(0);
    x3_trapClearAll();
    x3_castCharacterStunsCut();
    if (actorSlot != 0) {
        x3_mapUnitModeSet(actorSlot, 90);
    }
    x3_gameRoutineReplace(x3_gameStartWaitFrames, 0);
}

/* Sets the wait counter to 30 and the loop flag 0x100, then ends this step. */
void x3_gameStartWaitFrames(void) {
    s32 newLoopFlags;

    newLoopFlags = (gGameLoopRuntime.loopFlags | 0x100) & 0xFFFCFFFF;
    gGameLoopRuntime.waitFrames = 0x1E;
    gGameLoopRuntime.loopFlags = newLoopFlags;
    x3_gameRoutineStackPop(0);
}

extern const s32 x3_gSceneEnvironmentParams[];

void x3_xglRenderClearDepth();
void x3_scQueueDefaultRequest();
void x3_gameResetFlagsAndAdvance(void);

/* Parameters (0x1E, 1) of the filterCrossFadeStart call in gameSceneEndEnvironment. */
const s32 x3_gSceneEnvironmentParams[2] = {0x1E, 0x01};

/* Scene-end environment step: calls gameIdFileLoad for the placement map, then clears the depth for the 6xxx maps or
 * applies the placement color to the environment; stops sound slot 1 unless the scene state is 4, queues the default
 * request and shuts the camera falloff and movie down when loop flag 2 is clear. Continues in gameResetFlagsAndAdvance.
 */
void x3_gameSceneEndEnvironment() {
    SceneStateRecord *sceneRecord = &x3_stateBlockGet()->sceneRecord;
    gGameLoopPlacement.loopFlags |= 0x80000000;
    x3_gameIdFileLoad(gGameLoopPlacement.mapId, 1);
    if (gGameLoopPlacement.mapId / 1000 == 6) {
        gGameLoopPlacement.loopFlags |= 0x10000000;
        x3_xglRenderClearDepth();
    } else {
        x3_filterCrossFadeStart(x3_gSceneEnvironmentParams);
        ((void (*)())x3_xglRenderClearFrame)();
        x3_gEnvFlags.color.red = gGameLoopPlacement.colorRed;
        x3_gEnvFlags.color.green = gGameLoopPlacement.colorGreen;
        x3_gEnvFlags.color.blue = gGameLoopPlacement.colorBlue;
    }
    if (sceneRecord->sceneKind != 4) {
        x3_soundSlotStop(1);
    }
    x3_scQueueDefaultRequest();
    if (!(gGameLoopPlacement.loopFlags & 2)) {
        x3_cameraActorFalloffReset();
        x3_messageSystemShutdown();
    }
    x3_gameRoutineReplace(x3_gameResetFlagsAndAdvance, 0);
}

s32 x3_sefResetSceneEffects();

/* Clears the scene loop flags and goes back to gameLoadMapStep. */
void x3_gameResetFlagsAndAdvance(void) {
    s32 newLoopFlags;
    s32 newLoopFlagsHigh;

    newLoopFlags = gGameLoopRuntime.loopFlags & (~0xB10);
    newLoopFlagsHigh = gGameLoopRuntime.subFlags & 0xFFFF0000;
    gGameLoopRuntime.loopFlags = newLoopFlags;
    gGameLoopRuntime.subFlags = newLoopFlagsHigh;
    x3_sefResetSceneEffects();
    x3_njPlaneSetHook(0);
    x3_soundCueReset();
    x3_gameRoutineReplace(x3_gameLoadMapStep, 1);
}

void x3_gameResetFlagsAndWait(void);
s32 x3_xglCdReadQueueDrop();
extern const s32 x3_gSceneShutdownParams[];

/* Parameters (0x1E, 1) of the filterCrossFadeStart call in gameSceneEndShutdown. */
const s32 x3_gSceneShutdownParams[2] = {0x1E, 0x01};

/* Scene-end shutdown: sets loop flag 0x80000000, clears the environment color, shuts the camera falloff and the movie
 * down (when loop flag 2 is clear) and clears flag 0x10, then calls xglCdReadQueueDrop(3) and waits in
 * gameResetFlagsAndWait. */
void x3_gameSceneEndShutdown(void) {
    s32 skipShutdown;

    gGameLoopRuntime.loopFlags |= 0x80000000;
    x3_filterCrossFadeStart((s32)x3_gSceneShutdownParams);
    x3_gEnvFlags.color.red = 0;
    x3_gEnvFlags.color.green = 0;
    x3_gEnvFlags.color.blue = 0;
    skipShutdown = gGameLoopRuntime.loopFlags & 2;
    if (!skipShutdown) {
        x3_cameraActorFalloffReset();
        x3_messageSystemShutdown();
        gGameLoopRuntime.loopFlags &= ~0x10;
    }
    x3_xglCdReadQueueDrop(3);
    x3_gameRoutineReplace(x3_gameResetFlagsAndWait, 0);
}

void x3_gameWaitSceneDone(void);
s32 x3_sefResetEffectWorld();

/* Clears the scene loop flags and waits for the scene to finish. */
void x3_gameResetFlagsAndWait(void) {
    s32 newLoopFlags;
    s32 newLoopFlagsHigh;

    newLoopFlags = gGameLoopRuntime.loopFlags & 0xFCFFF4EF;
    newLoopFlagsHigh = gGameLoopRuntime.subFlags & 0xFFFF0000;
    gGameLoopRuntime.loopFlags = newLoopFlags;
    gGameLoopRuntime.subFlags = newLoopFlagsHigh;
    x3_sefResetEffectWorld();
    x3_njPlaneSetHook(0);
    x3_gameRoutineReplace(x3_gameWaitSceneDone, 1);
}

/* Returns to gameResetRuntimeState when the slot record count is back to zero. */
void x3_gameWaitSceneDone(void) {
    x3_xglCdWaitQueueDrain(3, 1, 0);
    if (x3_slotTransitionFramesLeft() == 0) {
        x3_gameRoutineReplace(x3_gameResetRuntimeState, 0);
    }
}

void x3_gameResetFlagsAndFinish(void);

/* Same as gameSceneEndShutdown without the loop-flag set; used on the abort path. */
void x3_gameAbortSceneShutdown(void) {
    s32 loopFlags;
    s32 skipShutdown;

    loopFlags = gGameLoopRuntime.loopFlags;
    x3_gEnvFlags.color.red = 0;
    x3_gEnvFlags.color.green = 0;
    x3_gEnvFlags.color.blue = 0;
    skipShutdown = loopFlags & 2;
    if (!skipShutdown) {
        x3_cameraActorFalloffReset();
        x3_messageSystemShutdown();
        gGameLoopRuntime.loopFlags &= ~0x10;
    }
    x3_xglCdReadQueueDrop(3);
    x3_gameRoutineReplace(x3_gameResetFlagsAndFinish, 0);
}

void x3_gameFinishSceneReset(void);

/* Clears the scene loop flags and finishes in gameFinishSceneReset. */
void x3_gameResetFlagsAndFinish(void) {
    s32 newLoopFlags;
    s32 newLoopFlagsHigh;

    newLoopFlags = gGameLoopRuntime.loopFlags & 0xF8FFF4EF;
    newLoopFlagsHigh = gGameLoopRuntime.subFlags & 0xFFFF0000;
    gGameLoopRuntime.loopFlags = newLoopFlags;
    gGameLoopRuntime.subFlags = newLoopFlagsHigh;
    x3_sefResetEffectWorld();
    x3_njPlaneSetHook(0);
    x3_gameRoutineReplace(x3_gameFinishSceneReset, 1);
}

s32 x3_mapCollisionInit();

/* Initializes the map collision and returns to gameResetRuntimeState. */
void x3_gameFinishSceneReset(void) {
    x3_xglCdWaitQueueDrain(3, 1, 0);
    x3_mapCollisionInit(0);
    x3_gameRoutineReplace(x3_gameResetRuntimeState, 0);
}

unsigned char x3_gDebugMenuBlock[44] = {0};
s32 x3_gDebugFlagWords[4] = {0};
s32 x3_gSaveBitmapA[32] = {0};
unsigned char x3_gSaveFlagBytes[32] = {0};
s32 x3_gSaveWordTable[128] = {0};
s32 x3_gSaveBitmapB[32] = {0};
signed char x3_gInventoryTable[1728] = {0};
char *x3_gDebugMenuModeNames[4] = {"NORMAL", "TEST", "CHECK", 0};
s32 x3_gScratchpadColorCommand[8] = {0x1E, 0, 0, 0, 0x80, 0, 0, 0};

const DebugMenuEntry x3_gDebugMenuEntries[15] = {
    {1, 0, "SHION"},  {2, 0, "JIN"},      {3, 0, "MOMO"},   {4, 0, "ZIGGY"},   {5, 0, "KOSMOS"},
    {6, 0, "CHAOS"},  {7, 0, "JR"},       {8, 0, "MIYUKI"}, {9, 0, "CANNAN"},  {10, 0, "ALLEN"},
    {13, 0, "ASHER"}, {14, 0, "ZEBULUN"}, {15, 0, "DINAN"}, {16, 0, "REUBEN"}, {-1, -1, "NO CHANGE"},
};

s32 x3_gDebugMenuRow = 1;
s32 x3_gDebugMenuMode = 0;
s32 x3_gDebugMenuNumber = 0;
s32 x3_gDebugMenuEntryIndex = 0;
