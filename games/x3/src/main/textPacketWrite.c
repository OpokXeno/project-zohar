#include "common.h"

/* Returns 1 for the box edges 1 and 2 (any mode other than 0 and 3), else 0: they choose the alternate tail texture
 * column. */
int x3_balloonTailEdgeIsRightOrBottom(int balloonMode) {
    if (balloonMode != 3 && balloonMode != 0) {
        return 1;
    }
    return 0;
}

typedef signed char s8;

extern s8 x3_gTextBalloonMode;

/* Stores balloonMode in gTextBalloonMode (1 for a balloon, 0 for a screen window): a nonzero value selects the balloon
 * text header and tag templates. */
void x3_textSetBalloonMode(s8 balloonMode) {
    x3_gTextBalloonMode = balloonMode;
}

extern s8 x3_gTextInactiveTint;

/* Stores inactive in gTextInactiveTint; when it is nonzero the drawing functions append the grey tint packet
 * (textInactiveTintPacket) of an inactive speaker. */
void x3_textSetInactiveTint(s8 inactive) {
    x3_gTextInactiveTint = inactive;
}

typedef struct TextPacket60 {
    unsigned char packetBytes[60];
} TextPacket60;

typedef struct TextPacket5 {
    unsigned char packetBytes[5];
} TextPacket5;

s8 *textFindCharOrEnd(s8 *, int);
s8 *x3_textSkipTag(s8 *text);
s8 *x3_textWriteKTag(s8 *packetOut, s8 *text);
s8 *x3_textWriteSymbolPacket(s8 *packetOut);
s8 *x3_textWriteLRPacket(s8 *packetOut);
s8 *x3_textWindowTagWrite(s8 *packetOut, int windowBegin, int windowEnd, s8 *window);
const char *x3_xglFontCopyTextUnit(char *textUnitBuffer, const char *text, int *length);
extern const unsigned int x3_textHeaderPacket[16];
extern const unsigned int x3_textHeaderPacketBalloon[16];
extern const unsigned int x3_textInactiveTintPacket[2];
extern const unsigned int x3_textTrailerPacket[2];

/* Writes the text as packet data: a 60-byte header, then the characters with
   the tags handled by the helpers below, then a 5-byte trailer. */
void x3_textDrawPacket(s8 *packetOut, s8 *textCursor, s8 *textEnd, s8 *window) {
    int unitLength;
    int openTagChar;
    int digitOneChar;
    int digitTwoChar;

    if ((*(unsigned char *)&x3_gTextBalloonMode) == 0) {
        *(TextPacket60 *)packetOut = *(TextPacket60 *)x3_textHeaderPacket;
    } else {
        *(TextPacket60 *)packetOut = *(TextPacket60 *)x3_textHeaderPacketBalloon;
    }
    if ((*(unsigned char *)&x3_gTextInactiveTint) != 0) {
        strcat(packetOut, (const unsigned int *)&x3_textInactiveTintPacket);
    }
    packetOut = textFindCharOrEnd(packetOut, 0);
    if (textCursor < textEnd) {
        /* kept: these constants stay in registers across the calls in the loop. */
        openTagChar = '<';
        digitOneChar = '1';
        digitTwoChar = '2';
        while (textCursor < textEnd) {
            if (*textCursor == '\\' && textCursor[1] == 'n') {
                *packetOut = '\n';
                packetOut++;
                textCursor += 2;
                continue;
            }
            if (*textCursor == openTagChar) {
                if (textCursor[1] == 'k') {
                    packetOut = x3_textWriteKTag(packetOut, textCursor);
                } else if ((*textCursor == openTagChar && textCursor[1] == -95 && textCursor[2] == -5) ||
                           (*textCursor == openTagChar && textCursor[1] == -95 && textCursor[2] == -33) ||
                           (*textCursor == openTagChar && textCursor[1] == -94 && textCursor[2] == -92) ||
                           (*textCursor == openTagChar && textCursor[1] == -94 && textCursor[2] == -94)) {
                    packetOut = x3_textWriteSymbolPacket(packetOut);
                } else if ((*textCursor == openTagChar && textCursor[1] == 'L' && textCursor[2] == digitOneChar) ||
                           (*textCursor == openTagChar && textCursor[1] == 'L' && textCursor[2] == digitTwoChar) ||
                           (*textCursor == openTagChar && textCursor[1] == 'R' && textCursor[2] == digitOneChar) ||
                           (*textCursor == openTagChar && textCursor[1] == 'R' && textCursor[2] == digitTwoChar)) {
                    packetOut = x3_textWriteLRPacket(packetOut);
                }
                textCursor = x3_textSkipTag(textCursor);
                continue;
            }
            if (window != 0) {
                packetOut = x3_textWindowTagWrite(packetOut, (int)textCursor, (int)textEnd, window);
            }
            x3_xglFontCopyTextUnit(0, textCursor, &unitLength);
            memcpy(packetOut, textCursor, unitLength);
            textCursor += unitLength;
            packetOut += unitLength;
        }
    }
    *(TextPacket5 *)packetOut = *(TextPacket5 *)x3_textTrailerPacket;
}

typedef struct TextTemplate {
    unsigned char packetBytes[47];
} TextTemplate;

typedef unsigned int u32;

extern const u32 x3_textTemplatePacket[12];
extern const u32 x3_textTemplatePacketBalloon[2];
extern const u32 x3_textDebugIdTemplate[2];
s8 *x3_textFindCloseBracket(s8 *text);

/* Writes a bracketed text tag: the template packet, an optional debug string, then the
   text up to ']' (the byte at ']' is replaced by 0 for the copy and restored). */
void x3_textDrawBracketTag(TextTemplate *packetOut, s8 *text) {
    s8 *closeBracket;
    s8 savedByte;

    if ((*(unsigned char *)&x3_gTextBalloonMode) == 0) {
        *packetOut = *(TextTemplate *)x3_textTemplatePacket;
    } else {
        *(TextPacket5 *)packetOut = *(TextPacket5 *)x3_textTemplatePacketBalloon;
    }
    if ((*(unsigned char *)&x3_gTextInactiveTint) != 0) {
        strcat((s8 *)packetOut, x3_textDebugIdTemplate);
    }
    closeBracket = x3_textFindCloseBracket(text);
    savedByte = *closeBracket;
    *closeBracket = 0;
    strcat((s8 *)packetOut, text);
    *closeBracket = savedByte;
}

typedef struct TextPacket4 {
    unsigned char packetBytes[4];
} TextPacket4;

extern const unsigned int x3_textMarkerOpenPacket[2];
extern const unsigned int x3_textMarkerClosePacket[2];

/* Copies the text from textBegin to textEnd as packet data. At marker it writes a 4-byte packet and
   keeps it open; the next newline writes a second 4-byte packet and closes it. double-byte lead
   bytes (0x80 bit set) are copied as two bytes. */
void x3_textCopyMarked(s8 *packetOut, s8 *textBegin, s8 *textEnd, s8 *marker) {
    s8 *textCursor;
    int markerOpen;
    int markedChar;

    *(TextPacket60 *)packetOut = *(TextPacket60 *)x3_textHeaderPacket;
    packetOut = textFindCharOrEnd(packetOut, 0);
    markerOpen = 0;
    textCursor = textBegin;
    while (textCursor < textEnd) {
        if (textCursor == marker) {
            *(TextPacket4 *)packetOut = *(TextPacket4 *)x3_textMarkerOpenPacket;
            markerOpen = 1;
            packetOut += 4;
        }
        markedChar = *textCursor;
        if (markedChar == '\\' && textCursor[1] == 'n') {
            *packetOut = '\n';
            packetOut++;
            textCursor += 2;
            if (markerOpen != 0) {
                *(TextPacket4 *)packetOut = *(TextPacket4 *)x3_textMarkerClosePacket;
                packetOut += 4;
                markerOpen = 0;
            }
            continue;
        }
        if (*(unsigned char *)textCursor & 0x80) {
            *packetOut++ = *textCursor++;
        }
        *packetOut++ = *textCursor++;
    }
    *packetOut = 0;
}

typedef int s32;

s8 *textFindCharOrEnd(s8 *, s32);

/* Returns the text after a leading [...] group. Without a leading '[' it returns text itself;
   without a closing ']' it returns the terminator. */
s8 *x3_textSkipBracketGroup(s8 *text) {
    s8 *closeBracket;
    s8 *afterGroup;

    afterGroup = text;
    if (*text != '[') {
        return afterGroup;
    }
    closeBracket = textFindCharOrEnd(text, ']');
    afterGroup = closeBracket;
    if (*closeBracket != 0) {
        afterGroup = closeBracket + 1;
    }
    return afterGroup;
}

/* Advances text past newlineCount literal \n sequences; stops at the terminator. */
s8 *x3_textSkipNewlines(s8 *text, s8 newlineCount) {
    if (newlineCount <= 0) {
        return text;
    }
    for (;;) {
        if (*text == 0) {
            return text;
        }
        if (*text == '\\' && text[1] == 'n') {
            text += 2;
            newlineCount--;
            if (newlineCount == 0) {
                break;
            }
        } else {
            text++;
        }
    }
    return text;
}

/* Returns the number of literal \n sequences in text. */
int x3_textCountNewlines(s8 *text) {
    int newlineCount;

    newlineCount = 0;
    while (*text != 0) {
        if (*text == '\\') {
            if (text[1] == 'n') {
                newlineCount++;
            }
        }
        text++;
    }
    return newlineCount;
}

/* Copies the body of a <k...> tag from tagSource into tagBodyOut (0-terminated). Returns 1
   when tagSource starts with <k, else 0. */
int x3_textCopyKTag(s8 *tagBodyOut, s8 *tagSource) {
    if (tagSource[0] != '<' || tagSource[1] != 'k') {
        return 0;
    }
    tagSource += 2;
    while (*tagSource != '>') {
        *tagBodyOut++ = *tagSource++;
    }
    *tagBodyOut = 0;
    return 1;
}

typedef unsigned char u8;

typedef struct PacketSpanBuffer {
    u8 budget[2];
    u8 speed;
    u8 stopped;
    u8 requestedRows;
    u8 windowBytes[7];
} PacketSpanBuffer;

/* Ages the 7 window bytes by one step: each positive (signed) byte is decremented. */
void x3_textAgeWindow(PacketSpanBuffer *window) {
    s32 i;
    s32 windowByte;

    for (i = 0; i < 7; i++) {
        windowByte = window->windowBytes[i];
        if ((s8)window->windowBytes[i] > 0) {
            window->windowBytes[i] = windowByte - 1;
        }
    }
}

/* One 8-byte packet entry: a tag byte, then a 32-bit value (see packetEntryAppend). */
typedef struct PacketEntry {
    u8 tag;
    u8 unk01[3];
    s32 packetWord;
} PacketEntry;

extern PacketEntry *x3_packetWriteCursor;

/* Makes writeCursor the current packet write position and clears its tag; a null cursor is stored as is. */
void x3_packetBufferSetCurrent(PacketEntry *writeCursor) {
    x3_packetWriteCursor = writeCursor;
    if (writeCursor != 0) {
        writeCursor->tag = 0;
    }
}

typedef struct PacketSpanBufferView {
    short budget;
    u8 speed;
    u8 stopped;
    u8 requestedRows;
    u8 windowBytes[7];
} PacketSpanBufferView;

s8 *x3_packetSpanAdvance(s8 *cursor, s8 *end, PacketSpanBufferView *view, s32 advance);

/* Advances the span with packetSpanAdvance and updates the 7 window bytes: window mode 0 clears them; otherwise, when
 * the position moved, they shift down by half the span and the vacated tail becomes 3. Returns the new position. */
u32 x3_packetSpanUpdate(u32 position, s32 windowMode, PacketSpanBuffer *window, s32 advance) {
    s32 windowShift;
    u8 *windowStart;
    s32 spanLength;
    u32 limit;
    u32 startPosition;

    windowStart = window->windowBytes;
    startPosition = position;
    window->requestedRows = 0;
    limit = (u32)x3_packetSpanAdvance((s8 *)position, (s8 *)windowMode, (PacketSpanBufferView *)window, advance);
    if (window->speed == 0) {
        memset(windowStart, 0, 7);
    } else if (startPosition < limit) {
        spanLength = limit - startPosition;
        windowShift = spanLength >> 1;
        if (windowShift < 7) {
            memcpy(windowStart, windowStart + windowShift, 7 - windowShift);
            memset((windowStart - windowShift) + 7, 3, windowShift);
        } else {
            memset(windowStart, 3, 7);
        }
    }
    return limit;
}

/* Returns the position after the next '>' (or the terminator when there is none). */
s8 *x3_textSkipTag(s8 *text) {
    s8 *cursor;

    for (cursor = text;; cursor++) {
        if (*cursor == 0) {
            return cursor;
        }
        if (*cursor == '>') {
            break;
        }
    }
    return cursor + 1;
}

s32 packetSlotWord(s32);

/* Returns packetSlotWord of the slot after the packet header (packetHeaderSlot + 2). */
s32 x3_packetSubmitAfterHeader(s32 packetHeaderSlot) {
    return packetSlotWord(packetHeaderSlot + 2);
}

/* Appends a tag-2 packet entry (word, then byte) at packetWriteCursor, then clears the tag of
   the entry after it. Does nothing without a cursor. */
void x3_packetAppendTagEntry(s32 wordToAppend, s32 byteToAppend) {
    PacketEntry *nextPacketEntry;

    if (x3_packetWriteCursor != 0) {
        x3_packetWriteCursor->tag = 2;
        x3_packetWriteCursor->packetWord = wordToAppend;
        x3_packetWriteCursor->unk01[0] = byteToAppend;
        nextPacketEntry = x3_packetWriteCursor + 1;
        x3_packetWriteCursor = nextPacketEntry;
        nextPacketEntry->tag = 0;
    }
}

/* Returns 1 when text starts with a literal \n sequence, else 0. */
s32 x3_textIsNewlineEscape(s8 *text) {
    if (text[0] == '\\') {
        if (text[1] == 'n') {
            return 1;
        }
    }
    return 0;
}

/* Returns packetHeaderSlot + 2, the slot after the two-slot packet header. */
s32 x3_packetSlotAfterHeader(s32 packetHeaderSlot) {
    return packetHeaderSlot + 2;
}

/* Returns text + 1 when text starts with '[', else 0. kept: the skipBytes temporary spells the +1 in the emitted form.
 */
s8 *x3_textSkipOpenBracket(s8 *text) {
    int skipBytes;
    return ((*text) != 0x5B) ? (0) : (text + (1 & (skipBytes = 0xFFFFFFFFu)));
}

/* Returns the position of the first '>' in text, or the terminator when there is none. */
s8 *x3_textFindCloseAngle(s8 *text) {
    return textFindCharOrEnd(text, 0x3E);
}

extern const u32 *x3_textWindowTagStrings[6];

/* Writes the 4-byte string of the window tag that the half distance between windowBegin and
   windowEnd selects in the 7-byte window. Returns packetOut + 4 after a write, packetOut when
   nothing is written. */
s8 *x3_textWindowTagWrite(s8 *packetOut, s32 windowBegin, s32 windowEnd, s8 *window) {
    s32 windowIndex;
    s8 windowTag;

    windowIndex = (windowEnd - windowBegin + 1) >> 1;
    if (windowIndex <= 0) {
        return packetOut;
    }
    if (windowIndex >= 7) {
        return packetOut;
    }
    windowIndex = 7 - windowIndex;
    windowTag = window[windowIndex];
    if (windowTag <= 0) {
        return packetOut;
    }
    strcpy(packetOut, ((const u32 **)&x3_textWindowTagStrings)[windowTag]);
    return packetOut + 4;
}

/* Returns the position of the first ']' in text, or the terminator when there is none. */
s8 *x3_textFindCloseBracket(s8 *text) {
    return textFindCharOrEnd(text, 0x5D);
}

typedef struct TextPacket10 {
    unsigned char packetBytes[10];
} TextPacket10;

extern const u32 x3_textHeaderPacket[16];
extern const u32 x3_textWidthStepPacket[4];
extern const u32 x3_textWidthEndPacket[4];
int x3_xglFontGetStringWidth(const char *text);

/* Writes the <k...> tag at text as 10-byte packets at packetOut. The tag body is copied into a
   60-byte packet at packetOut + 4 and measured with xglFontGetStringWidth; packets are 9 bytes
   apart and the last one stores the remaining width in packetOut[3]. Returns packetOut + 9. */
s8 *x3_textWriteKTag(s8 *packetOut, s8 *text) {
    s8 *tagBody;
    s8 *tagDest;
    s8 *tagBodyEnd;
    s8 *tagNameEnd;
    s32 length;

    tagBody = text + 2;
    tagDest = packetOut + 4;
    tagBodyEnd = tagBody;
    if (*tagBody != '>') {
        do {
            tagBodyEnd = (s8 *)x3_xglFontCopyTextUnit(0, tagBodyEnd, 0);
        } while (*tagBodyEnd != '>');
    }
    *(TextPacket60 *)tagDest = *(TextPacket60 *)x3_textHeaderPacket;
    tagNameEnd = textFindCharOrEnd(tagDest, 0);
    length = tagBodyEnd - tagBody;
    memcpy(tagNameEnd, tagBody, length);
    tagNameEnd += length;
    *tagNameEnd = 0;
    length = x3_xglFontGetStringWidth((const char *)tagDest) + 19;
    while (length >= 256) {
        *(TextPacket10 *)packetOut = *(TextPacket10 *)x3_textWidthStepPacket;
        packetOut += 9;
        length -= 255;
    }
    *(TextPacket10 *)packetOut = *(TextPacket10 *)x3_textWidthEndPacket;
    packetOut[3] = length;
    return packetOut + 9;
}

extern const u32 x3_textSymbolPacket[4];

/* Writes the 10-byte tag packet textSymbolPacket at packetOut and returns the NUL that ends it. */
s8 *x3_textWriteSymbolPacket(s8 *packetOut) {
    *(TextPacket10 *)packetOut = *(const TextPacket10 *)x3_textSymbolPacket;
    return textFindCharOrEnd(packetOut, 0);
}

extern const u32 x3_textLRPacket[4];

/* Writes the 10-byte tag packet textLRPacket at packetOut and returns the NUL that ends it. */
s8 *x3_textWriteLRPacket(s8 *packetOut) {
    *(TextPacket10 *)packetOut = *(const TextPacket10 *)x3_textLRPacket;
    return textFindCharOrEnd(packetOut, 0);
}

extern s8 *x3_textScanTags(s8 *scanText, s8 *scanEnd, PacketSpanBufferView *windowView, s32 mode);
s32 x3_packetTableGet(s32 packetTableKey);
extern s32 x3_gPacketSpanStepTable[4];

/* Advances the text cursor over one window step: skips <w> tags, copies the text units into the window and
 * returns the stop position. The reveal budget is reduced by the table entry gPacketSpanStepTable[advance]. */
s8 *x3_packetSpanAdvance(s8 *cursor, s8 *textEnd, PacketSpanBufferView *windowView, s32 advance) {
    s32 currentChar;
    extern s8 *x3_textSkipTag(s8 * text);

    if (windowView->stopped != 0) {
        return cursor;
    }
    if (cursor >= textEnd) {
        windowView->budget = 0;
        return textEnd;
    }
    windowView->budget -= *(unsigned short *)&x3_gPacketSpanStepTable[advance];
    if (advance == 2 && (short)windowView->budget > 0) {
        windowView->budget = 0;
    }
    if (windowView->speed != 0 && (short)windowView->budget > 0) {
        return cursor;
    }
    if (*cursor == 0) {
        windowView->budget = 0;
        return cursor;
    }
    do {
        currentChar = *cursor;
        if (currentChar == '<') {
            if (cursor[1] == 'w') {
                cursor = x3_textSkipTag(cursor);
            }
        }
        if (currentChar != '<' || *cursor != currentChar) {
            cursor = (s8 *)x3_xglFontCopyTextUnit(0, cursor, 0);
            windowView->budget += x3_packetTableGet(windowView->speed);
        }
        cursor = x3_textScanTags(cursor, textEnd, windowView, advance);
        if (cursor >= textEnd) {
            windowView->budget = 0;
            return textEnd;
        }
    } while (windowView->speed == 0 || (windowView->budget <= 0 && windowView->stopped == 0));
    if (advance == 2 && (short)(unsigned short)windowView->budget > 0) {
        windowView->budget = 0;
    }
    return cursor;
}

void x3_packetEntryAppend(s32 wordToAppend);

/* Reads the <...> tags at text, up to the first plain character or the end. <w> (mode 0)
   records the header slot times 20 and returns at once; <s>, <f>, <k> and <l> set the span
   fields or append a packet entry; the button tags (double-byte symbols and L1/L2/R1/R2) append entries 0 to 7.
   \n and $ are skipped. Returns the position where the scan stopped. */
s8 *x3_textScanTags(s8 *scanText, s8 *scanEnd, PacketSpanBufferView *windowView, s32 scanMode) {
    s8 tagCode;

    extern s32 x3_packetSubmitAfterHeader(s32 packetHeaderSlot);
    extern s8 *x3_textSkipTag(s8 * scanText);
    extern void x3_packetAppendTagEntry(s32 wordToAppend, s32 byteToAppend);

    while (*scanText != 0 && scanText < scanEnd) {
        if (*scanText == '<') {
            tagCode = scanText[1];
            if (tagCode == 'w') {
                if (scanMode == 0) {
                    windowView->budget = x3_packetSubmitAfterHeader((s32)scanText) * 20;
                    return scanText;
                }
            } else if (tagCode == 's') {
                windowView->speed = x3_packetSubmitAfterHeader((s32)scanText);
            } else if (tagCode == 'f') {
                windowView->stopped = 1;
            } else if (tagCode == 'k') {
                x3_packetEntryAppend((s32)scanText);
            } else if (tagCode == 'l') {
                windowView->requestedRows = x3_packetSubmitAfterHeader((s32)scanText);
            } else {
                /* kept: the repeated '<' tests set the branch order the match needs. */
                if (*scanText == '<' && scanText[1] == -95 && scanText[2] == -5) {
                    x3_packetAppendTagEntry((s32)scanText, 0);
                } else if (*scanText == '<' && scanText[1] == -95 && scanText[2] == -33) {
                    x3_packetAppendTagEntry((s32)scanText, 1);
                } else if (*scanText == '<' && scanText[1] == -94 && scanText[2] == -92) {
                    x3_packetAppendTagEntry((s32)scanText, 2);
                } else if (*scanText == '<' && scanText[1] == -94 && scanText[2] == -94) {
                    x3_packetAppendTagEntry((s32)scanText, 3);
                } else if (*scanText == '<' && scanText[1] == 'L' && scanText[2] == '1') {
                    x3_packetAppendTagEntry((s32)scanText, 4);
                } else if (*scanText == '<' && scanText[1] == 'L' && scanText[2] == '2') {
                    x3_packetAppendTagEntry((s32)scanText, 5);
                } else if (*scanText == '<' && scanText[1] == 'R' && scanText[2] == '1') {
                    x3_packetAppendTagEntry((s32)scanText, 6);
                } else if (*scanText == '<' && scanText[1] == 'R' && scanText[2] == '2') {
                    x3_packetAppendTagEntry((s32)scanText, 7);
                }
            }
            scanText = x3_textSkipTag(scanText);
        } else if (*scanText == '\\' && scanText[1] == 'n') {
            scanText += 2;
        } else if (*scanText == '$') {
            scanText = (s8 *)x3_xglFontCopyTextUnit((char *)0, scanText, (int *)0);
        } else {
            break;
        }
    }
    return scanText;
}

extern s32 x3_gPacketWindowStepTable[];

/* Returns gPacketWindowStepTable[key]. A negative key uses index 1; a key of 9 or more uses index 0x96, past the 10
 * declared entries. */
s32 x3_packetTableGet(s32 packetTableKey) {
    if (packetTableKey < 0) {
        packetTableKey = 1;
    }
    if (packetTableKey >= 9) {
        packetTableKey = 0x96;
    }
    return x3_gPacketWindowStepTable[packetTableKey];
}

/* Appends a tag-1 packet entry holding wordToAppend at packetWriteCursor and clears the tag of the entry after it; does
 * nothing without a cursor. */
void x3_packetEntryAppend(s32 wordToAppend) {
    PacketEntry *nextPacketEntry;

    if (x3_packetWriteCursor != 0) {
        x3_packetWriteCursor->tag = 1;
        nextPacketEntry = x3_packetWriteCursor + 1;
        x3_packetWriteCursor->packetWord = wordToAppend;
        x3_packetWriteCursor = nextPacketEntry;
        nextPacketEntry->tag = 0;
    }
}

/* .rodata: word tables read by the asm functions of this TU (guessed word layout). */
const u32 x3_textHeaderPacket[16] = {
    0xD02190Bu,  0x10101202u, 0x1B010215u, 0x8001440Fu, 0x61687324u, 0x2B776F64u, 0x332B2C32u, 0x3030302Cu,
    0x3B303030u, 0x62757224u, 0x342D7979u, 0x7270243Bu, 0x3B31706Fu, 0x33787824u, 0x3B302Cu,   0};

const u32 x3_textHeaderPacketBalloon[16] = {
    0xD02190Bu,  0x12121202u, 0x1B010215u, 0x8001440Fu, 0x61687324u, 0x2B776F64u, 0x332B2C32u, 0x3030302Cu,
    0x3B303030u, 0x62757224u, 0x352D7979u, 0x7270243Bu, 0x3B31706Fu, 0x33787824u, 0x3B302Cu,   0};

const u32 x3_textInactiveTintPacket[2] = {0x7050500Cu, 0};

const u32 x3_textTrailerPacket[2] = {0x8001440Fu, 0};

const u32 x3_textWindowTagStrC[2] = {0x3001440Fu, 0};

const u32 x3_textWindowTagStrB[2] = {0x4801440Fu, 0};

const u32 x3_textWindowTagStrA[2] = {0x6001440Fu, 0};

const u32 x3_textTemplatePacket[12] = {0xD02190Bu,  0x11111202u, 0x6868300Cu, 0x61687324u, 0x2B776F64u, 0x312B2C32u,
                                    0x3030302Cu, 0x3B303030u, 0x6F727024u, 0x243B3170u, 0x2C337878u, 15152};

const u32 x3_textTemplatePacketBalloon[2] = {0x80A8280Cu, 0};

const u32 x3_textDebugIdTemplate[2] = {0x4820200Cu, 0};

const u32 x3_textMarkerOpenPacket[2] = {0xB060400Cu, 0};

const u32 x3_textMarkerClosePacket[2] = {0xC0C0C00Cu, 0};

const u32 x3_textWidthStepPacket[4] = {0xFF020215u, 0x2021520u, 4, 0};

const u32 x3_textWidthEndPacket[4] = {0x1020215u, 0x2021520u, 4, 0};

const u32 x3_textSymbolPacket[4] = {0x10020215u, 0x2021520u, 4, 0};

const u32 x3_textLRPacket[4] = {0x15020215u, 0x2021520u, 4, 0};

s8 x3_gTextBalloonMode = 0;
s8 x3_gTextInactiveTint = 0;
short x3_gTextDrawStateShort = 0;
s32 x3_gTextDrawStateWord = 0;

/* .sdata: the pointer table below points at this word. */
u32 x3_textEmptyWindowTag = 0;

/* .data: the pointer table of textWindowTagWrite (entries point at the tables above). */
const u32 *x3_textWindowTagStrings[6] = {&x3_textEmptyWindowTag, x3_textWindowTagStrA, x3_textWindowTagStrB,
                                      x3_textWindowTagStrC,   x3_textWindowTagStrC, 0};

s32 x3_gPacketSpanStepTable[4] = {20, 60, 20, 0};

s32 x3_gPacketWindowStepTable[10] = {1, 1, 3, 6, 10, 15, 20, 30, 45, 150};

u32 x3_gWindowParams[4] = {0, 0, 0, 0};

PacketEntry *x3_packetWriteCursor = 0;
