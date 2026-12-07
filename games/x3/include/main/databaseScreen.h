/* header_harvest: hand-maintained (owner header of the Database screen controller; tools/header_harvest.py leaves it
 * alone). */
#ifndef INCLUDE_MAIN_DATABASESCREEN_H
#define INCLUDE_MAIN_DATABASESCREEN_H

/* Functions of the Database screen controller used by other TUs. */

#include "shared.h"

s32 x3_databaseTopChoiceShown(void);
void x3_databaseNoop(void);
void x3_databaseScreenInit(void);
void x3_databaseScreenFrame(void);
void x3_databaseScreenDraw(void);
void x3_databaseScreenShutdown(void);
s32 x3_databaseExitRequested(void);

#endif /* INCLUDE_MAIN_DATABASESCREEN_H */
