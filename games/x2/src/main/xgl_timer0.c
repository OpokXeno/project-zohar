#include "common.h"
#include "shared.h"
#include "main/xgl_mc_request.h"
#include "main/xgl_timer0.h"

/*
 * The language code of the captions. The original file also held the console's timer 0 and the unpacking of a
 * packed file of the disc: the port's packs hold the files unpacked, and nothing called the timer.
 */

/* The two-letter codes "en", "jp", "en", "de", "fr", "it", "es", "zh" and "ko",
 * each read as one halfword (first letter in the low byte). */
typedef struct XglLanguageCodes {
    unsigned short code[9];
} XglLanguageCodes;

extern const XglLanguageCodes x2_xglLanguageCodeTable;

/* Returns the code of xglLanguageCodeTable indexed by SaveData.caption_all; a non-null buffer receives its two
 * bytes. */
unsigned short x2_xglGetLanguageCode(char *buffer) {
    XglLanguageCodes codes = x2_xglLanguageCodeTable;
    unsigned short code = codes.code[x2_SaveData.caption_all];

    if (buffer != 0) {
        buffer[0] = (char)code;
        buffer[1] = (char)(code >> 8);
    }
    return code;
}

/* Two-letter language codes, one halfword each (first letter in the low byte). */
const XglLanguageCodes x2_xglLanguageCodeTable = {
    {0x6e65, 0x706a, 0x6e65, 0x6564, 0x7266, 0x7469, 0x7365, 0x687a, 0x6f6b}};
