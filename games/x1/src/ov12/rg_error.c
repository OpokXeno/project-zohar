/*
 * OV12 original TU 61: 0x00a31768..0x00a31970 (2 functions)
 */
#include "common.h"
#include "ov12/rg_error.h"
#include "ov12/xrg_exit.h"
#include "ov12/xrg_v_log.h"

const char x1_errorSeparatorLine[] = "------------------------------------------\n";
const char x1_errorSourcePath[] = "../rg_error.euc.c";
const char x1_errorFatalBanner[] = "RG : FATAL-ERROR\n";
const char x1_errorFatalLocationFormat[] = "\n\nerror in %s at %d\n";

/*
 * Prints a fatal error banner, the formatted message and the source location,
 * then exits with status 1.
 */
void x1_RgError(const char *format, const char *source_file, int line, ...) {
    va_list ap;
    va_start(ap, line);

    x1_XrgLog(x1_errorSeparatorLine, x1_errorSourcePath, 18);
    x1_XrgLog(x1_errorFatalBanner, x1_errorSourcePath, 19);
    x1_XrgVLog(format, x1_errorSourcePath, 20, ap);
    x1_XrgLog(x1_errorFatalLocationFormat, x1_errorSourcePath, 21, source_file, line);
    x1_XrgLog(x1_errorSeparatorLine, x1_errorSourcePath, 22);

    va_end(ap);

    x1_XrgExit(1);
}

const char x1_errorWarningBanner[] = "RG : WARNING!\n";
const char x1_errorWarningLocationFormat[] = "\n\nwarning in %s at %d\n";

/* Prints a warning banner, the formatted message and the source location. */
void x1_RgWarn(const char *format, const char *source_file, int line, ...) {
    va_list ap;
    va_start(ap, line);

    x1_XrgLog(x1_errorSeparatorLine, x1_errorSourcePath, 31);
    x1_XrgLog(x1_errorWarningBanner, x1_errorSourcePath, 32);
    x1_XrgVLog(format, x1_errorSourcePath, 33, ap);
    x1_XrgLog(x1_errorWarningLocationFormat, x1_errorSourcePath, 34, source_file, line);
    x1_XrgLog(x1_errorSeparatorLine, x1_errorSourcePath, 35);

    va_end(ap);
}
