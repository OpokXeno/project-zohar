#include "common.h"
#include "shared.h"

#include <stdarg.h>
#include <stdio.h>

void x3_LOG(const void *loggedVector, const char *format, ...);
void x3_tracePrint(const char *format, ...);

/* Formats the arguments into a 256-byte buffer and prints it with printf as one %s argument. A longer text is cut at
 * the buffer's end. */
void x3_tracePrint(const char *format, ...) {
    va_list formatArgs;
    char formattedText[0x100];

    va_start(formatArgs, format);
    vsnprintf(formattedText, sizeof(formattedText), format, formatArgs);
    printf("%s", formattedText);
    va_end(formatArgs);
}

/* Variadic no-op: call sites pass a logged vector, a format and arguments, and nothing is printed. */
void x3_LOG(const void *loggedVector, const char *format, ...) {
    (void)loggedVector;
    (void)format;
}

/* Variadic no-op with the LOG signature. No caller in the tree names it. */
void x3_sefLogVectorSinkPrimary(const void *loggedVector, const char *format, ...) {
    (void)loggedVector;
    (void)format;
}

/* Variadic no-op with the LOG signature. No caller in the tree names it. */
void x3_sefLogVectorSinkSecondary(const void *loggedVector, const char *format, ...) {
    (void)loggedVector;
    (void)format;
}

/* Variadic no-op with the LOG signature. No caller in the tree names it. */
void x3_sefLogVectorSinkTertiary(const void *loggedVector, const char *format, ...) {
    (void)loggedVector;
    (void)format;
}
