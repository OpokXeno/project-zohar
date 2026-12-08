#ifndef INCLUDE_OV02_ROBO_UNIT_NATIVES_H
#define INCLUDE_OV02_ROBO_UNIT_NATIVES_H

#include "ov02/robo.h"

struct SbThread;

/* Functions of ov02/robo_unit_natives: the natives of the robo owner, each int (SbThread *, int *). */
int x3_roboScriptNativeMenuCtrl(struct SbThread *thread, int *status);
int x3_roboScriptNativeTutorial(struct SbThread *thread, int *status);
int x3_roboScriptNativeShowCursor(struct SbThread *thread, int *status);
int x3_roboScriptNativeHideCursor(struct SbThread *thread, int *status);
int x3_roboScriptNativeMapRotXY(struct SbThread *thread, int *status);
int x3_roboScriptNativeSpecialFlag(struct SbThread *thread, int *status);
int x3_roboScriptNativeIsManual(struct SbThread *thread, int *status);
int x3_roboScriptNativeSetAlpha(struct SbThread *thread, int *status);

#endif
