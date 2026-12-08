/*
 * OV04 original TU 15: 0x00a9dd40..0x00a9e368 (10 functions)
 */
#include "common.h"
#include "main/sound_driver.h"
#include "ov04/board.h"
#include "ov04/libc.h"
#include "ov04/text_util.h"
#include "ov04/minigame_main.h"

/* Music: the background music ids (gScreenModeControlStorage.music; MUSIC_ID_NONE forgets it) on sound slot
 * SOUND_SLOT_MUSIC. */
/* Sound slot levels and ramp steps (soundSlotSetVolume(slot, level, rampStep)). */
/* Text table entry of the no-line-start character list. */
/* Text strings hold 2-byte characters: the offset steps and the index divisor. */
/* Bytes below this are ASCII; the high-byte search skips them. */

/* Starts background music 0 or 1 on sound slot 0 at full volume, unless it already plays.
   Caller: boardPlayStart (board_play.c). */
void x3_musicPlay(s16 music) {
    if (x3_gScreenModeControlStorage.music != music) {
        switch (music) {
        case MUSIC_ID_M55: x3_soundSlotStartNumbered(SOUND_SLOT_MUSIC, "M55"); break;
        case MUSIC_ID_M09: x3_soundSlotStartNumbered(SOUND_SLOT_MUSIC, "M09"); break;
        }
        x3_gScreenModeControlStorage.music = music;
        x3_soundSlotSetVolume(SOUND_SLOT_MUSIC, SOUND_VOLUME_FULL, 0);
    }
}

/* Forgets the playing music (music = -1) and fades sound slot 0 out with ramp step 0x1E.
   Callers: the title update (screen_modes.c), the milestone check (menus.c) and stageCheckGameOver (actor.c). */
void x3_soundDefaultSlotReset(void) {
    x3_gScreenModeControlStorage.music = MUSIC_ID_NONE;
    x3_soundSlotSetVolume(SOUND_SLOT_MUSIC, 0, SOUND_RAMP_STEP_FADE_OUT);
}

/* Returns 1 when the 2-byte character is in the no-line-start list (text table entry 0x24D), else 0. */
int x3_textIsNoLineStartChar(const unsigned char *character) {
    const unsigned char *noLineStartList = x3_gTextData + x3_gTextOffsets[TEXT_ID_NO_LINE_START];
    s16 listLength = strlen(noLineStartList);
    s32 charByteOffset;

    for (charByteOffset = 0; charByteOffset < listLength; charByteOffset += TEXT_CHAR_BYTES) {
        if (character[0] == noLineStartList[charByteOffset] && character[1] == noLineStartList[charByteOffset + 1]) {
            return 1;
        }
    }
    return 0;
}

/* Returns 1 when character is the full-width space (EUC-JP 0xA1A1). */
s32 x3_textIsFullWidthSpace(const unsigned char *character) {
    /* JP: (全角スペース)
     * EN: Full-width space (EUC-JP 0xA1A1) */
    unsigned char space[] = "\xA1\xA1";

    if (character[0] == space[0] && character[1] == space[1]) {
        return 1;
    }
    return 0;
}

/* Returns the character index of the first 2-byte character of text equal to character, or -1. */
s16 x3_textFindChar(const unsigned char *text, const unsigned char *character) {
    s16 length = strlen(text);
    s32 charByteOffset;

    for (charByteOffset = 0; charByteOffset < length; charByteOffset += TEXT_CHAR_BYTES) {
        if (character[0] == text[charByteOffset] && character[1] == text[charByteOffset + 1]) {
            return charByteOffset / TEXT_CHAR_BYTES;
        }
    }
    return -1;
}

/* Copies the bytes copyFromPos..copyToPos (inclusive) of sourceText to destinationText and ends it with a 0 byte. */
void x3_textCopyRange(unsigned char *destinationText, const unsigned char *sourceText, s16 copyFromPos, s16 copyToPos) {
    s32 i;

    for (i = 0; i < copyToPos - copyFromPos + 1; i++) {
        destinationText[i] = sourceText[copyFromPos + i];
    }
    destinationText[copyToPos - copyFromPos + 1] = 0;
}

/* Inserts insertedCount bytes of insertText at position of text, moving the rest back; -1 inserts all of insertText. */
void x3_textInsert(char *text, const char *insertText, short position, short insertedCount) {
    short length = strlen(text);
    short insertLength = strlen(insertText);
    int i;

    if (insertedCount == -1) {
        insertedCount = insertLength;
    }
    for (i = length - 1; i >= position; i--) {
        text[i + insertedCount] = text[i];
    }
    for (i = 0; i < insertedCount; i++) {
        text[position + i] = insertText[i];
    }
    text[length + insertedCount] = 0;
}

/* Removes the bytes deleteFromPos..deleteToPos (inclusive) from text, moving the rest forward. */
void x3_textDeleteRange(unsigned char *text, s16 deleteFromPos, s16 deleteToPos) {
    s16 length = strlen(text);
    s32 i;

    if (deleteFromPos < length) {
        for (i = 0; i < length - deleteToPos; i++) {
            text[deleteFromPos + i] = text[deleteToPos + i + 1];
        }
        text[length - (deleteToPos - deleteFromPos)] = 0;
    }
}

/* Returns the byte index of the first occurrence of pattern in text, or -1. Caller: transform_pool.c, which finds the
 * digit tags ("h1", "m1", "num1", "#l", "xx" ...) of the best time, score, status and cursor texts. */
s16 x3_textFindString(const char *text, const char *pattern) {
    s32 i;
    s32 matchLength;

    for (i = 0; i < strlen(text); i++) {
        for (matchLength = 0; matchLength < strlen(pattern) && text[i + matchLength] == pattern[matchLength];
             matchLength++) {
        }
        if (matchLength == strlen(pattern)) {
            return i;
        }
    }
    return -1;
}

/* Searches high-byte characters, skipping ASCII bytes, and stores the last matched byte index. */
s16 x3_textFindSkippingAscii(const unsigned char *text, const unsigned char *pattern, s16 *lastMatchOffset) {
    int matchStart;
    s16 scanOffset;
    s16 patternOffset;
    int found;

    for (matchStart = 0; matchStart < strlen(text); matchStart++) {
        patternOffset = 0;
        scanOffset = matchStart;
        found = 1;
        if (text[scanOffset] < TEXT_ASCII_LIMIT) {
            continue;
        }
        for (; patternOffset < strlen(pattern); scanOffset++) {
            if (scanOffset >= strlen(text)) {
                found = 0;
                break;
            }
            if (text[scanOffset] < TEXT_ASCII_LIMIT) {
                continue;
            }
            if (text[scanOffset] != pattern[patternOffset++]) {
                found = 0;
                break;
            }
        }
        if (found == 1) {
            *lastMatchOffset = scanOffset - 1;
            return matchStart;
        }
    }
    return -1;
}
