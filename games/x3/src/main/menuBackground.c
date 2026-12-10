#include "common.h"
#include "shared.h"
#include "main/menuBackground.h"

typedef signed char s8;

extern u8 *x3_gFontEscapeBuffer;

typedef int s32;

s32 x3_unsignedDecimalDigits(u32 number);

/* Text helper unrelated to the menu background. Copies text into gFontEscapeBuffer (at most 255 characters, then a 0).
 * A byte with the high bit set is a lead byte and is copied with the byte after it. Each placeholder byte becomes the
 * next digit of number, most significant first; once the digits are used up it becomes the 7 control byte. */
char *x3_fontFormatPlaceholderNumber(const char *text, s32 number, s8 placeholder) {
    u8 *outputCursor = x3_gFontEscapeBuffer;
    s32 outputLength = 0;
    s32 digitsLeft = x3_unsignedDecimalDigits(number);

    while (*text != 0 && outputLength < 255) {
        if (*text & 0x80) {
            *outputCursor++ = *text++;
            outputLength++;
            *outputCursor = *text;
        } else if (*text == placeholder) {
            if (digitsLeft != 0) {
                s32 scaledNumber = number;
                s32 placeIndex;

                for (placeIndex = 1; placeIndex < digitsLeft; placeIndex++) {
                    scaledNumber /= 10;
                }
                digitsLeft--;
                *outputCursor = scaledNumber % 10 + '0';
            } else {
                *outputCursor = 7;
            }
        } else {
            *outputCursor = *text;
        }
        text++;
        outputCursor++;
        outputLength++;
    }
    *outputCursor = 0;
    return x3_gFontEscapeBuffer;
}

extern void *x3_gMenuBgModel;
extern void *x3_gMenuBgTexture;

/* Forgets the main menu background: gMenuBgModel (model) and gMenuBgTexture (texture) become 0. */
void x3_menuBgClearSections(void) {
    x3_gMenuBgModel = 0;
    x3_gMenuBgTexture = 0;
}

extern unsigned char x3_gMenuBgFile[];

/* Section offsets of the main menu background file (mnu\umn.bin) as xcLocatePayload returns them. */
typedef struct XcPayloadSections {
    /* 0x00 */ s32 firstSectionOffset;
    /* 0x04 */ s32 hasFirstSection;
    /* 0x08 */ s32 secondSectionOffset;
    /* 0x0C */ s32 hasSecondSection;
} XcPayloadSections;

s32 x3_xcLocatePayload(XcPayloadSections **payload, void *source);

/* Locates the main menu background (mnu\umn.bin) in gMenuBgFile and points gMenuBgModel (its model) and gMenuBgTexture
 * (its texture) at its sections (0 when a section is absent). Returns the second section offset, or 0 when there is no
 * second section. */
s32 x3_menuBgLoadSections(void) {
    XcPayloadSections *sections;
    s32 secondSectionOffset;
    void *firstSection;
    void *secondSection;

    x3_xcLocatePayload(&sections, x3_gMenuBgFile);
    secondSection = 0;
    firstSection = 0;
    if (sections->hasFirstSection != 0) {
        firstSection = (u8 *)sections + sections->firstSectionOffset;
    }
    secondSectionOffset = sections->hasSecondSection;
    x3_gMenuBgModel = firstSection;
    if (secondSectionOffset != 0) {
        secondSectionOffset = sections->secondSectionOffset;
        secondSection = (u8 *)sections + secondSectionOffset;
    }
    x3_gMenuBgTexture = secondSection;
    return secondSectionOffset;
}

void *x3_gMenuBgModel = 0;
void *x3_gMenuBgTexture = 0;
_Alignas(16) unsigned char x3_gMenuBgFile[40960] = {0};
