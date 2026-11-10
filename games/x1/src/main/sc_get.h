/*
 * Declarations local to src/main/sc_get.c.
 */

#ifndef SRC_MAIN_SC_GET_H
#define SRC_MAIN_SC_GET_H

#include "shared.h"
#include "main/sc_get.h"

typedef unsigned short ScSchedulerWord;

typedef unsigned int ScSchedulerWord32;

extern int x1_scWaitParseScript(ScriptTask *task);
extern int x1_scMoveParseScript(ScriptTask *task);
static int scONGOSUB(ScriptTask *task);
static int scParseScript(ScriptTask *task);

#endif /* SRC_MAIN_SC_GET_H */
