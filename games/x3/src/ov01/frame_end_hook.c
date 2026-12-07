/*
 * OV01 frame end hook: an empty function called once per frame before xglSleep (device check and title menu loops).
 */
#include "common.h"
#include "ov01/frame_end_hook.h"

/* Empty in this build; device_check_sync and the title menu loop call it right before xglSleep. */
void x3_frameEndHook(void) {}
