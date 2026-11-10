#ifndef INCLUDE_OV01_CMD_H
#define INCLUDE_OV01_CMD_H

#include "shared.h"
#include "ov01/battle_init.h"

/* Functions and data used by other translation units (src/ov01/cmd.c). */

/*
 * The largest think data the battle takes: the size of the original's think buffer. A larger
 * file is cut to this size when the battle copies it.
 */
#define THINK_DATA_CAPACITY 0x4000

/*
 * Names the think file the next thinkInit copies: its bytes and its size. Without a call the
 * battle copies the think buffer the map loader filled (dataThinkAdrGet, THINK_DATA_CAPACITY
 * bytes). The bytes must stay valid until thinkInit has run. Null clears the choice.
 */
void x1_thinkFileSet(const void *file, int size);

/* Frees the battle's copy of the think data and ends every think process. */
void x1_thinkRelease(void);

/* The size of the think data the battle runs, 0 before thinkInit. */
int x1_thinkDataSizeGet(void);

/* The number of think data accesses refused because they fell outside the data. */
int x1_thinkAccessErrorCount(void);

void x1_thinkSysInit(void);
void x1_thinkInit(void);
int x1_thinkInitExec(void);
int x1_thinkTurnStartExec(BattleUnit *unit);
int x1_thinkTurnEndExec(BattleUnit *unit);
int x1_thinkUnitAtkExec(BattleUnit *unit);
int x1_thinkProcessExec(void);
int x1_thinkExecChk(void);
int x1_thinkMonsTblNumGet(void);
void x1_camInit(void);
int x1_camInitExec(void);

/* The battle message window at x, y with text, for frames frames (battleMsgPut) or until
 * its last page is read (battleMsgPut2). The text must stay valid while the window shows. */
void x1_battleMsgPut(int x, int y, const char *text, int frames);
void x1_battleMsgPut2(int x, int y, const char *text);
int x1_battleMsgEndChk(void);

#endif /* INCLUDE_OV01_CMD_H */
