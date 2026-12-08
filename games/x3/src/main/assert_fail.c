#include "common.h"
#include "shared.h"
#include "main/assert_fail.h"
#include "debug_break.h"

#include <stdarg.h>
#include <stdio.h>

/*
 * The reporters of failed assertions and fatal errors. The release ignores the text of an assertion and stops at once
 * through assertExit.
 *
 * The original also kept here the connection to the helper service on the console's second processor (main/ioRpc.c
 * keeps its stores in the game's memory now, with nothing to connect to) and, after the reporters, the constant tables
 * and messages of the compression library that the program carried. No file of the game reads them, and the library
 * is not part of the port.
 */

void x3_assertExit(void);

extern const char x3_errorBanner[16];

/* Failed assertion: ignores the text, file and line and exits through assertExit (nothing is printed about the cause).
 */
void x3_assertFailed(const char *message, const char *file, int line) {
    (void)message;
    (void)file;
    (void)line;
    x3_assertExit();
}

/* Failed assertion with a printf-style message (condition, file, line, format, ...): like assertFailed, it ignores
 * every argument and exits through assertExit. */
void x3_assertFailedWithFormat(const char *condition, const char *file, int line, const char *format, ...) {
    (void)condition;
    (void)file;
    (void)line;
    (void)format;
    x3_assertExit();
}

/* Debug log with a source position (file, line, format, ...): does nothing in the retail program. */
void x3_debugLogSourcePosition(const char *file, int line, const char *format, ...) {
    (void)file;
    (void)line;
    (void)format;
}

/* Warning when a condition fails, with a printf-style message (condition, file, line, format, ...): does nothing in the
 * retail program. */
void x3_assertWarnFormatted(const char *condition, const char *file, int line, const char *format, ...) {
    (void)condition;
    (void)file;
    (void)line;
    (void)format;
}

/* Exit path of assertFailed, assertFailedWithFormat and errorFatal: prints "> Exit Program ====", then stops (the
 * port's debug break). */
void x3_assertExit(void) {
    printf("> Exit Program ==========================================\n");
    DEBUG_BREAK();
}

/* Fatal error with a printf-style message (no caller in the tree): prints "> Error!!", the formatted message, then the
 * format string once more as plain text, then exits through assertExit. */
void x3_errorFatal(const char *format, ...) {
    va_list formatArgs;

    printf("%s", x3_errorBanner);
    va_start(formatArgs, format);
    vprintf(format, formatArgs);
    va_end(formatArgs);
    printf("%s", format);
    x3_assertExit();
}

const char x3_errorBanner[16] = "> Error!!\n";
