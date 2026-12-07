/* header_harvest: hand-maintained (owner header of main/xgl_cd_clock; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_MAIN_OPTIONSSCENERETURN_H
#define INCLUDE_MAIN_OPTIONSSCENERETURN_H

/* Functions of main/xgl_cd_clock used by other TUs. */

#include "shared.h"

/* Sets the options of the save image (sound mode, subtitles, vibration, cursor memory, movie mode, language) to their
   defaults and switches sound streaming on. */
void x3_xglMcOptionsReset(void);
/* PORT: writes the program's settings of these options into the save image and applies them. */
void x3_xglMcOptionsApply(void);
/* PORT: keeps the options of the save image, which the player has just changed, as the program's settings. */
void x3_xglMcOptionsStore(void);
/* Steps the language option (gSaveImage.language) to the next (direction 1) or previous (-1) language table value and
   reloads the font and scene files that depend on the language. */
void x3_xglMcLanguageCycle(s32 direction);
/* Enters a temporary place and stores the way back in the save image (gSaveImage.sceneReturn). */
void x3_sceneEnterWithReturn(s32 slotId, s32 slotIndex, s32 selectSecondRoster);
/* Leaves the temporary place sceneEnterWithReturn entered. */
void x3_sceneReturnRestore(void);
/* Stores the clock's day time in xglClockLastDayTime. */
void x3_xglClockSampleDayTime(void);
/* Moves gSaveGameHeader.startTime and xglClockLastDayTime forward by the time elapsed since the last sample. */
void x3_xglClockShiftStartTime(void);

s32 x3_stubReturnZeroSecondary(void);

#endif /* INCLUDE_MAIN_OPTIONSSCENERETURN_H */
