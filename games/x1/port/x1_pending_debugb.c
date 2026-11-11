/* Weak stand-ins that the table of test programs of x1_boot.c needs: an entry of an overlay
 * that a test of the main unit does not link, and an entry whose code is not on the disc. The
 * real function replaces its stand-in at link time. */
#include "zohar/zlog.h"

#define X1_PENDING __attribute__((weak))

/* ---- The battle configuration screen (overlay 1: debug_entry.c) ----
 *
 * SimajiriTest and YamamotoTest open it. */

X1_PENDING void x1_debugBattleConfig(void) {
    zlog_write(zlog_channel("x1.boot"), ZLOG_WARN, "debugBattleConfig: not present in this build");
}

/* ---- Code of overlay 99, which the disc does not hold ----
 *
 * YtachiTest calls this address of the development overlay 99. No shipped overlay has code
 * there, so the call has nothing to run in any build. */

X1_PENDING void x1_overlay99_missing_entry(void) {
    zlog_write(zlog_channel("x1.boot"), ZLOG_WARN,
               "YtachiTest: the function at 0x00A0A5F0 of overlay 99 is not on the disc, nothing to call");
}
