#include "common.h"
#include "shared.h"
#include "main/xgl_cd.h"
#include "main/mcSaveImage.h"
#include "main/partyRoster.h"
#include "main/xglCdReadQueue.h"
#include "main/gameLoop.h"
#include "main/optionsSceneReturn.h"
#include "main/rg_dispmodel.h"
#include "main/xc_decode.h"
#include "main/xgl_font.h"
#include "main/screenMonitor.h"
#include "main/vibration.h"
#include "x3_options.h"

/* Number of entries of gLanguageChoices (the language choices) that xglMcLanguageCycle cycles the language option
   (option3E) through. */
#define LANGUAGE_CHOICE_COUNT 5
/* snapshotFlags bit 1: the taken snapshot holds both rosters (scriptPartySnapshotSave sets it). */
#define SAVE_SNAPSHOT_ALL_ROSTERS 2

static u8 gLanguageChoices[8];
extern u8 x3_gMenuAtlasBuffer[];
extern u8 x3_gFieldEffectPackage[];
extern u8 x3_gSceneMode0File[];
extern u8 x3_gSystemMessageTable[];

void x3_soundDriverSetStreamMode(s32 streamEnable);
void x3_clearSaveWordTable(void);
void x3_placeChangeRequest(s16 slotId, s16 slotIndex);
void x3_placeChangeToPosition(s16 slotId, DoublewordVector4 *position);
void x3_sefResetSceneEffects(void);

s32 x3_stubReturnZeroPrimary(void) {
    return 0;
}

s32 x3_stubReturnZeroSecondary(void) {
    return 0;
}

/* Sets the options of the save image to their defaults (soundMode, subtitlesOn and cursorMemoryOff 1;
   vibrationOff, language and messageSkip 0), switches sound streaming on and clears the
   gLanguageChoices language table.
   kept: the table is cleared through a cursor that walks down from the last entry; a gLanguageChoices[i] = 0 loop
   compiles to a different loop. */
void x3_xglMcOptionsReset(void) {
    s32 i;
    u8 *tableEntry;

    x3_gSaveImage.soundMode = 1;
    x3_gSaveImage.subtitlesOn = 1;
    x3_gSaveImage.cursorMemoryOff = 1;
    x3_gSaveImage.vibrationOff = 0;
    x3_gSaveImage.language = 0;
    x3_gSaveImage.messageSkip = 0;
    x3_soundDriverSetStreamMode(1);
    tableEntry = gLanguageChoices;
    tableEntry += LANGUAGE_CHOICE_COUNT - 1;
    for (i = LANGUAGE_CHOICE_COUNT - 1; i >= 0; i--) {
        *tableEntry = 0;
        tableEntry--;
    }
}

/* PORT: the options of the options page are settings of the program that hold for every save (x3_options.h).
 * Writes them into the save image, in place of the values a save brought, and applies the sound mode and the
 * display adjustment as a load does. */
void x3_xglMcOptionsApply(void) {
    X3SystemOptions options;

    x3_system_options_get(&options);
    x3_gSaveImage.soundMode = options.stereo;
    x3_gSaveImage.subtitlesOn = options.subtitles;
    x3_gSaveImage.vibrationOff = !options.vibration;
    x3_gSaveImage.cursorMemoryOff = !options.cursor_memory;
    x3_gSaveImage.messageSkip = options.message_skip;
    x3_gSaveImage.screenOffsetX = options.screen_x;
    x3_gSaveImage.screenOffsetY = options.screen_y;
    if (x3_gVibrationOff[0] != 0) {
        x3_Vibration_Stop();
    }
    x3_soundDriverSetStreamMode(x3_gSaveImage.soundMode);
    x3_monitorSetupRun(MONITOR_APPLY_SAVED);
}

/* PORT: keeps the options of the save image as settings. The screens that let the player change one call it. */
void x3_xglMcOptionsStore(void) {
    X3SystemOptions options;

    options.stereo = x3_gSaveImage.soundMode != 0;
    options.subtitles = x3_gSaveImage.subtitlesOn != 0;
    options.vibration = x3_gSaveImage.vibrationOff == 0;
    options.cursor_memory = x3_gSaveImage.cursorMemoryOff == 0;
    options.message_skip = x3_gSaveImage.messageSkip != 0;
    options.screen_x = x3_gSaveImage.screenOffsetX;
    options.screen_y = x3_gSaveImage.screenOffsetY;
    x3_system_options_set(&options);
}

/* Steps the language option (gSaveImage.language) to the neighbouring gLanguageChoices value in direction (+1 or -1,
   wrapping), then selects font 1 and reloads the font, the two scene mode files and the buffer arena from disc, which
   depend on the language, and waits for the reads. */
void x3_xglMcLanguageCycle(s32 direction) {
    s32 currentLanguage;
    s32 tableIndex;
    s32 i;
    XcLoadCommand command;

    tableIndex = 0;
    currentLanguage = x3_gSaveImage.language;
    for (i = 0; i < LANGUAGE_CHOICE_COUNT; i++) {
        if (gLanguageChoices[i] == currentLanguage) {
            tableIndex = i;
            break;
        }
    }
    /* kept: the modulo is a separate statement; the single expression tableIndex = (tableIndex + direction + 5) % 5 is
       allocated to other registers. */
    tableIndex += direction + LANGUAGE_CHOICE_COUNT;
    tableIndex %= LANGUAGE_CHOICE_COUNT;
    x3_gSaveImage.language = gLanguageChoices[tableIndex];

    x3_xglFontLoad(1, 0);

    x3_xcBlockClear(&command);
    command.channel = 2;
    command.key = 0x09000001;
    command.buffer = x3_gMenuAtlasBuffer;
    x3_xcLoadFile(&command);
    command.key = 0x04000002;
    command.buffer = x3_gFieldEffectPackage;
    x3_xcLoadFile(&command);
    command.key = 0x04000001;
    command.buffer = x3_gSceneMode0File;
    x3_xcLoadFile(&command);
    command.key = 0x09000004;
    command.buffer = x3_gSystemMessageTable;
    x3_xcLoadFile(&command);
    x3_xglCdWaitQueueDrain(3, 1, 0);
}

void x3_xglClockRead(XglClock *clock);

unsigned int x3_xglClockDayTime2UInt(XglClock *clock_time);

int x3_xglClockLastDayTime = 0;

/* Enters a temporary scene with a way back, unless one already runs: refreshes roster 0 of a taken roster snapshot,
   stores the position of display model 0, the value slot and the current roster in sceneReturn, selects roster 1
   when selectSecondRoster is set, clears the save word table and requests value slot (slotId, slotIndex). */
void x3_sceneEnterWithReturn(s32 slotId, s32 slotIndex, s32 selectSecondRoster) {
    RgDispModel *model;

    if (GAME_LOOP_BLOCK->loopFlags & LOOP_FLAG_SCENE_RETURN) {
        return;
    }
    if (x3_gSaveGameHeader.snapshotFlags != 0) {
        x3_gSaveGameHeader.roster.rosters[0] = x3_gBattleRosterTable.rosterPair.rosters[0];
    }
    model = x3_RgDispModelFindByKey(0);
    x3_gSaveImage.sceneReturn.position.vector = model->position;
    x3_gSaveImage.sceneReturn.placeNumber = GAME_LOOP_BLOCK->placeNumber;
    x3_gSaveImage.sceneReturn.rosterIndex = x3_battleCurrentRosterIndexGet();
    if (selectSecondRoster) {
        x3_battleCurrentRosterIndexSet(1);
    }
    GAME_LOOP_BLOCK->loopFlags |= LOOP_FLAG_SCENE_RETURN;
    x3_clearSaveWordTable();
    x3_placeChangeRequest(slotId, slotIndex);
}

/* Leaves the temporary scene sceneEnterWithReturn entered: puts a taken roster snapshot back (both rosters when
   snapshotFlags bit 1 is set, else roster 0) and drops it, then restores the roster and the value slot position
   saved in sceneReturn and resets the scene effects. */
void x3_sceneReturnRestore(void) {
    if (!(GAME_LOOP_BLOCK->loopFlags & LOOP_FLAG_SCENE_RETURN)) {
        return;
    }
    if (x3_gSaveGameHeader.snapshotFlags != 0) {
        if (x3_gSaveGameHeader.snapshotFlags & SAVE_SNAPSHOT_ALL_ROSTERS) {
            x3_gBattleRosterTable.rosterPair = x3_gSaveGameHeader.roster;
        } else {
            x3_gBattleRosterTable.rosterPair.rosters[0] = x3_gSaveGameHeader.roster.rosters[0];
        }
        x3_gSaveGameHeader.snapshotFlags = 0;
    }
    GAME_LOOP_BLOCK->loopFlags &= ~LOOP_FLAG_SCENE_RETURN;
    x3_battleCurrentRosterIndexSet(x3_gSaveImage.sceneReturn.rosterIndex);
    x3_placeChangeToPosition(x3_gSaveImage.sceneReturn.placeNumber, &x3_gSaveImage.sceneReturn.position);
    x3_sefResetSceneEffects();
}

/* Reads the console clock and stores its day time in xglClockLastDayTime. */
void x3_xglClockSampleDayTime(void) {
    XglClock clock_time;

    x3_xglClockRead(&clock_time);
    x3_xglClockLastDayTime = x3_xglClockDayTime2UInt(&clock_time);
}

/* Moves gSaveGameHeader.startTime and xglClockLastDayTime forward by the time elapsed since the last sample, so
   that time does not count as play time. */
void x3_xglClockShiftStartTime(void) {
    XglClock clock_time;
    unsigned int now;
    int elapsed;

    x3_xglClockRead(&clock_time);
    now = x3_xglClockDayTime2UInt(&clock_time);
    elapsed = now - x3_xglClockLastDayTime;
    x3_gSaveGameHeader.startTime += elapsed;
    x3_xglClockLastDayTime += elapsed;
}

/* .bss, autobss: the uninitialized data of this file, in address order. */
static u8 gLanguageChoices[8];
