#include "common.h"

typedef unsigned char u8;
typedef int s32;
typedef long long s64;
typedef float f32;
/* Port: the message is a char pointer (the original took the address as an int) and the line buffer is bounded. The
 * text goes through a format, so a message with a percent sign is read as one. */
static char gDebugLineText[512];

/* Prints messageText as a cyan "CF3:" info line; the line is then printed as a format with the variadic arguments. */
void x3_debugInfoPrintf(const char *messageText, ...) {
    va_list formatArgs;
    va_start(formatArgs, messageText);

    snprintf(gDebugLineText, sizeof(gDebugLineText), "\033[1;36mCF3:\033[m %s\n", messageText);
    vprintf(gDebugLineText, formatArgs);
    va_end(formatArgs);
}

/* Prints messageText as a magenta "CF3:" note line; the line is then printed as a format with the variadic arguments.
 */
void x3_debugNotePrintf(const char *messageText, ...) {
    va_list formatArgs;
    va_start(formatArgs, messageText);

    snprintf(gDebugLineText, sizeof(gDebugLineText), "\033[1;35mCF3: %s\033[m\n", messageText);
    vprintf(gDebugLineText, formatArgs);
    va_end(formatArgs);
}

/* Prints messageText as a yellow "CF3:" warning line; the line is then printed as a format with the variadic arguments.
 */
void x3_debugWarnPrintf(const char *messageText, ...) {
    va_list formatArgs;
    va_start(formatArgs, messageText);

    snprintf(gDebugLineText, sizeof(gDebugLineText), "\033[1;33mCF3:\033[m %s\n", messageText);
    vprintf(gDebugLineText, formatArgs);
    va_end(formatArgs);
}
