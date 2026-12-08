/* header_harvest: hand-maintained (owner header of main/optionalBlocks; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_MAIN_SKILLBOARDBACKGROUND_H
#define INCLUDE_MAIN_SKILLBOARDBACKGROUND_H

/* Skill board background (mnu\skillbg.bin): loaded-state test, empty hooks and the section locator, used by other
 * files. */

#include "shared.h"

void x3_skillBgFlushEmpty(void);
void x3_skillBgClearEmpty(void);
s32 x3_skillBgIsReady(void);
void x3_skillBgLoadSections(void);

#endif /* INCLUDE_MAIN_SKILLBOARDBACKGROUND_H */
