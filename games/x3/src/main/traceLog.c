#include "common.h"
#include "main/ee_stdarg.h"
#include "shared.h"

void x3_LOG(const void *loggedVector, const char *format, ...);
void x3_tracePrint(const char *format, ...);


/* Formats the arguments with vsprintf into a 256-byte buffer and prints it with printf as one %s argument. */
void x3_tracePrint(const char *format, ...) {
    va_list formatArgs;
    char formattedText[0x100];

    va_start(formatArgs, format);
    vsprintf(formattedText, format, formatArgs);
    printf("%s", formattedText);
    va_end(formatArgs);
}

/* Variadic no-op: call sites pass a logged vector, a format and arguments, and nothing is printed. */
void x3_LOG(const void *loggedVector, const char *format, ...) {}

/* Variadic no-op with the LOG signature. No caller in the tree names it. */
void x3_sefLogVectorSinkPrimary(const void *loggedVector, const char *format, ...) {}

/* Variadic no-op with the LOG signature. No caller in the tree names it. */
void x3_sefLogVectorSinkSecondary(const void *loggedVector, const char *format, ...) {}

/* Variadic no-op with the LOG signature. No caller in the tree names it. */
void x3_sefLogVectorSinkTertiary(const void *loggedVector, const char *format, ...) {}
