/*
 * OV01 boot display stub: the empty BootDisplay that gameBootAndScreenLoop calls before InitializeSystem. It is the
 * first function of OV01 (0x00A80000, 8 bytes).
 */
#include "common.h"
#include "ov01/boot_display.h"

/* Empty: does nothing. */
void x3_BootDisplay(void) {}
