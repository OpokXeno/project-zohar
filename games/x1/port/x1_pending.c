/* The last stand-ins of the game, and the handler of code that the disc does not hold.
 *
 * Every file of the game is in the build, and the program links every game library whole, so
 * the two weak stand-ins below are never used by the program: they let a test that does not
 * link an overlay call the test programs of x1_boot.c. Each starts with ZDBG_STAND_IN,
 * which counts its calls for the report of an automated run (zohar/zdbg_stand_in.h). */
#include "x1_port.h"

#include "zohar/zdbg_stand_in.h"
#include "zohar/zlog.h"

#define X1_PENDING __attribute__((weak))

/* The entry of overlay 11 (ov11/tanaka_test.c), for tests that do not link the overlay. */
X1_PENDING void x1_TanakaTest(void) {
    ZDBG_STAND_IN();
    zlog_write(zlog_channel("x1"), ZLOG_INFO, "the test overlay 11 (TanakaTest) is not linked");
}

/* The battle configuration screen of overlay 1 (ov01/debug_entry.c), which SimajiriTest and
 * YamamotoTest open, for tests that do not link the overlay. */
X1_PENDING void x1_debugBattleConfig(void) {
    ZDBG_STAND_IN();
    zlog_write(zlog_channel("x1.boot"), ZLOG_WARN, "debugBattleConfig: not present in this build");
}

/* YtachiTest calls an address of the development overlay 99, which the disc does not hold:
 * no shipped overlay has code there, so the call has nothing to run in any build. This is the
 * only definition. */
void x1_overlay99_missing_entry(void) {
    zlog_write(zlog_channel("x1.boot"), ZLOG_WARN,
               "YtachiTest: the function at 0x00A0A5F0 of overlay 99 is not on the disc, nothing to call");
}
