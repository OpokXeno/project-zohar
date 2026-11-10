#include "common.h"
#include "shared.h"

#define va_start(ap, last) ((ap) = (va_list)__builtin_next_arg(last) - (8 - __builtin_args_info(2)) * 8)
#define va_end(ap) ((void)0)

typedef char *va_list;

extern int vprintf(const char *format, va_list args);

/* Text: ESC[1;36mMDMSG:ESC[m %s\n */
const char x1_debugMessageInfoFormat[] = "\033[1;36mMDMSG:\033[m %s\n";

/* Text: ESC[1;35mMDMSG:ESC[m %s\n */
const char x1_debugMessageWarnFormat[] = "\033[1;35mMDMSG:\033[m %s\n";

#define DEBUG_STRING_BUFFER_SIZE 0x100

static char dstr[DEBUG_STRING_BUFFER_SIZE];

/* Prints a message through vprintf, wrapped in the info tag; format and the variadic arguments are as for printf. */
void x1_MOutputDebugString(const char *format, ...) {
    va_list args;

    va_start(args, format);
    sprintf(dstr, x1_debugMessageInfoFormat, format);
    vprintf(dstr, args);
    va_end(args);
}

/* Same as MOutputDebugString, wrapped in the warning tag. */
void x1_MOutputDebugStringWarn(const char *format, ...) {
    va_list args;

    va_start(args, format);
    sprintf(dstr, x1_debugMessageWarnFormat, format);
    vprintf(dstr, args);
    va_end(args);
}
