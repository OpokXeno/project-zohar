#include "common.h"
#include "main/assert_fail.h"

/* Exit path shared by the assertion and error reporters: prints "> Exit Program", then traps (break). */ void
x2_assertExit(void);
extern const char x2_assertBannerTop[];
extern const char x2_assertFormat[];
extern const char x2_assertBannerBottom[];

/* Assertion failure report: prints the banner, "ASSERTION <file, line> :: message", then exits. */
void x2_assertFailed(const char *message, const char *file, int line) {
    printf(x2_assertBannerTop);
    printf(x2_assertFormat, file, line, message);
    printf(x2_assertBannerBottom);
    x2_assertExit();
}

#include "debug_break.h"

extern const char x2_exitProgramBanner[];

/* Exit path shared by the assertion and error reporters: prints "> Exit Program", then traps (break). */
void x2_assertExit(void) {
    printf(x2_exitProgramBanner);
    DEBUG_BREAK();
}



extern const char x2_errorBanner[];

/* Fatal error with a printf-style message: prints "> Error!!", the formatted message, then exits. */
void x2_errorFatal(const char *format, ...) {
    va_list args;

    printf(x2_errorBanner);
    va_start(args, format);
    vprintf(format, args);
    printf(format);
    x2_assertExit();
}

const char x2_assertBannerTop[64] = "_-_-_-_-_-_-_-_-_-_-_-_-_-_-_-_-_-_-_-_-_-_-_-_-_-_-_-_-_\n\n";

const char x2_assertFormat[32] = "ASSERTION <%s, %d> :: %s\n\n";

const char x2_assertBannerBottom[64] = "_-_-_-_-_-_-_-_-_-_-_-_-_-_-_-_-_-_-_-_-_-_-_-_-_-_-_-_-_\n";

const char x2_exitProgramBanner[64] = "> Exit Program ==========================================\n";

const char x2_errorBanner[16] = "> Error!!\n";
