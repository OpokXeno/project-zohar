/*
 * OV02 original TU 7: 0x00a83ce0..0x00a83d10 (6 functions)
 */
#include "common.h"
#include "ov02/battle_noop_callbacks.h"

typedef int s32;

/* Scene script slot with nothing to run. */
void x3_sceneScriptNoOp(void) {}

/* Callback slot with nothing to run. */
void x3_battleCallbackNoOp(void) {}

/* Always 1. */
s32 x3_battleAlwaysTrue(void) {
    return 1;
}

/* Always 1: ready. */
s32 x3_battleAlwaysReady(void) {
    return 1;
}

/* Always 1: enabled. */
s32 x3_battleAlwaysEnabled(void) {
    return 1;
}

/* Reset slot with nothing to run. */
void x3_battleResetNoOp(void) {}
