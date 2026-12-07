#include "common.h"
#include "shared.h"

#include "debug_break.h"
#include "main/xglDebugFile.h"

int x3_xglDebFileSize(const char *name);
int x3_xglDebFileRead(const char *name, void *fileBytes);
int x3_xglDebFileWrite(const char *name, const void *fileBytes, int fileByteCount);

/*
 * EE Timer 0.  T0_COUNT is the free-running counter and T0_MODE its control
 * word; bit 7 (0x80) of T0_MODE is CUE, which starts the count.
 */
#define T0_COUNT ((volatile u32 *)0x10000000)

#define T0_MODE ((volatile u32 *)0x10000010)
#define T0_MODE_CUE 0x80
#define T0_COUNT_MASK 0xffff

/* Restarts EE Timer 0: clears the count and writes the mode word with CUE set. */
void x3_xglTimer0Reset(int timerModeBits) {
    *T0_COUNT = 0;
    *T0_MODE = timerModeBits + T0_MODE_CUE;
}

/* Returns the EE Timer 0 count, masked to 16 bits. */
int x3_xglTimer0Get(void) {
    return *T0_COUNT & T0_COUNT_MASK;
}

/* The two-letter language codes "jp", "jp", "us", "en", "de", "fr", "it", "es", "zh" and "ko", each read as one
 * halfword (first letter in the low byte). */
typedef struct XglLanguageCodes {
    unsigned short twoLetterCodes[10];
} XglLanguageCodes;

const XglLanguageCodes x3_xglLanguageCodeTable = {
    {0x706a, 0x706a, 0x7375, 0x6e65, 0x6564, 0x7266, 0x7469, 0x7365, 0x687a, 0x6f6b},
};
/* The language setting byte; 0 selects entry 2. */
extern unsigned char x3_xglLanguageSetting[];

#define XGL_LANGUAGE_DEFAULT 2

/* Returns the two-letter code of the selected language as a halfword; a non-null buffer receives its two characters.
 * Not a debug function. */
unsigned short x3_xglGetLanguageCode(char *languageBytes) {
    XglLanguageCodes languageCodes = x3_xglLanguageCodeTable;
    unsigned int language = x3_xglLanguageSetting[0];

    if (language == 0) {
        language = XGL_LANGUAGE_DEFAULT;
    }
    /* From here on language holds the code of the selected language. */
    language = languageCodes.twoLetterCodes[language];
    if (languageBytes != 0) {
        languageBytes[0] = language;
        languageBytes[1] = language >> 8;
    }
    return language;
}

/* Empty debug file hook: does nothing. */
void x3_xglDebFileEmpty(void) {}

/* Disabled host file stub (one of three): prints "Don't use xglDebFileSize()", traps with DEBUG_BREAK and returns -1.
 */
int x3_xglDebFileSize(const char *name) {
    printf("Don't use xglDebFileSize()\n");
    DEBUG_BREAK();
    return -1;
}

/* Debug stub: prints a fixed message, traps with DEBUG_BREAK and returns -1. */
int x3_xglDebFileRead(const char *name, void *fileBytes) {
    printf("Don't use xglDebFileRead()\n");
    DEBUG_BREAK();
    return -1;
}

/* Debug stub: prints a fixed message, traps with DEBUG_BREAK and returns -1. */
int x3_xglDebFileWrite(const char *name, const void *fileBytes, int fileByteCount) {
    printf("Don't use xglDebFileWrite()\n");
    DEBUG_BREAK();
    return -1;
}
