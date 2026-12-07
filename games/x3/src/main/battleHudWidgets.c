#include "common.h"
#include "shared.h"

typedef signed char s8;
typedef int s32;
typedef unsigned char u8;
typedef float f32;
typedef short s16;
typedef unsigned long long u64;
typedef unsigned int u32;
typedef unsigned short u16;
#include "main/njPlane.h"
#include "main/battleHudWidgets.h"
#include "main/fontQueue.h"

/* The battle message window state block at gBattleMessageBytes. */
typedef struct BattleMessage {
    f32 x; /* +0x00: -1.0f until set */
    f32 y; /* +0x04: -1.0f until set */
    u8 unk_08[0x10 - 0x08];
    u8 frame[0x110 - 0x10];       /* +0x10: passed to linedPanelInit, linedPanelSetRowSpacing and linedPanelSetMargin */
    u8 textString[0x210 - 0x110]; /* +0x110: passed to njStringSetLineText and njStringDraw */
    s32 unk_210;
    u8 *textSource; /* the current page, laid out by battleMessageLayoutPage */
    u8 *textNext;   /* the text after the last page mark */
    s32 unk_21C;
    s32 requestedX; /* -1 after init */
    s32 markLineWidth;
    s32 boxWidth;
    s32 lineCount;
    s32 flags[2]; /* +0x230: [0] = 1 while the window is open (set by battleMessageOpen and battleMessageClose), [1] =
                     kind of the page mark that ended the page */
    u8 stringBuffer[0x800];
    s8 cursorFrame;
    u8 unk_A39[0xA40 - 0xA39];
} BattleMessage;

extern BattleMessage x3_gBattleMessageBytes[];

#define gBattleMessage (x3_gBattleMessageBytes[0])

/* Returns 1 while the battle message window is open (flags[0]). */
s32 x3_battleMessageIsOpen(void) {
    return gBattleMessage.flags[0];
}

s32 x3_linedPanelInit();
s32 x3_linedPanelSetMargin();
s32 x3_linedPanelSetRowSpacing();

/* Resets the message window state: text positions to -1, text pointers, flags and the page buffer to zero, then
 * initialises the frame (plane host) with the 0x18 and 2 words. */
void x3_battleMessageReset(void) {
    BattleMessage *message = x3_gBattleMessageBytes;
    u8 *frame;

    frame = message->frame;
    message->x = -1.0f;
    message->unk_210 = 0;
    message->y = -1.0f;
    message->requestedX = -1;
    message->textSource = 0;
    message->textNext = 0;
    message->unk_21C = 0;
    message->lineCount = 0;
    message->boxWidth = 0;
    message->flags[1] = 0;
    message->cursorFrame = 0;
    message->flags[0] = 0;
    memset(message->stringBuffer, 0, 0x800);
    x3_linedPanelInit(frame);
    x3_linedPanelSetRowSpacing(frame, 0x18);
    x3_linedPanelSetMargin(frame, 2);
}

s32 x3_njStringLayoutCount();
s32 x3_xglFontCopyTextUnit();
extern s32 x3_gBattleMessageHeaderBytes[];

extern s32 x3_gBattleMessagePrefixBytes[];

typedef struct {
    u8 bytes[4];
} Block4Copy;

typedef struct {
    u8 bytes[3];
} Block3Copy;

s32 x3_battleMessageLayoutPage(u8 *textStart);

/* Control bytes that replace a page mark: stored at the same offset in the page buffer and in the layout line. */
#define MESSAGE_MARK_BYTE(index, value)                                                                                \
    (gBattleMessage.stringBuffer[outLength + (index)] = layoutLine[layoutLength + (index)] = (value))

/* Lays out one page of a message text: copies its characters into the page buffer with the line breaks and the mark
 * control codes, stops at the first page mark (A1FC, A2A5 or A2A3) and returns the widest line width. */
s32 x3_battleMessageLayoutPage(u8 *textStart) {
    u8 layoutLine[0x100];
    u8 headerBytes[4];
    u8 prefixBytes[3];
    u8 unitBuffer[16];
    s32 unitLength;
    s32 maxLineWidth;
    s32 layoutLength;
    s32 outLength;
    s32 lineWidth;
    u8 *nextText;
    u8 *cursor;

    *(Block4Copy *)headerBytes = *(Block4Copy *)x3_gBattleMessageHeaderBytes;
    *(Block3Copy *)prefixBytes = *(Block3Copy *)x3_gBattleMessagePrefixBytes;
    maxLineWidth = 0;
    layoutLength = 5;
    outLength = 0;
    memset(layoutLine, 0, 0x80);
    cursor = textStart;
    memset(gBattleMessage.stringBuffer, 0, 0x800);
    gBattleMessage.textSource = cursor;
    gBattleMessage.textNext = 0;
    gBattleMessage.flags[1] = 0;
    gBattleMessage.lineCount = 0;
    layoutLine[0] = headerBytes[0];
    layoutLine[1] = headerBytes[1];
    layoutLine[2] = headerBytes[2];
    layoutLine[3] = prefixBytes[0];
    layoutLine[4] = prefixBytes[1];

    if (*cursor != 0) {
        do {
            x3_xglFontCopyTextUnit(unitBuffer, cursor, &unitLength);
            if (unitLength == 2) {
                if (cursor[0] == 0xA1 && cursor[1] == 0xFC) {
                    layoutLine[layoutLength] = 0;
                    lineWidth = x3_njStringLayoutCount(layoutLine, (s32)(gBattleMessage.x + 15.0f), (s32)gBattleMessage.y);
                    gBattleMessage.markLineWidth = lineWidth;
                    MESSAGE_MARK_BYTE(0, 0x15);
                    MESSAGE_MARK_BYTE(1, 2);
                    MESSAGE_MARK_BYTE(2, 2);
                    MESSAGE_MARK_BYTE(3, 0x14);
                    MESSAGE_MARK_BYTE(4, 0x20);
                    MESSAGE_MARK_BYTE(5, 0x15);
                    MESSAGE_MARK_BYTE(6, 2);
                    MESSAGE_MARK_BYTE(7, 2);
                    MESSAGE_MARK_BYTE(8, 4);
                    MESSAGE_MARK_BYTE(9, 0);
                    layoutLength += 10;
                    cursor += 2;
                    if (cursor[0] == 0xA) {
                        cursor += 1;
                    }
                    gBattleMessage.flags[1] = 1;
                    nextText = cursor;
                    gBattleMessage.textNext = nextText;
                    goto finish;
                } else if (cursor[0] == 0xA2 && cursor[1] == 0xA5) {
                    layoutLine[layoutLength] = 0;
                    lineWidth = x3_njStringLayoutCount(layoutLine, (s32)(gBattleMessage.x + 15.0f), (s32)gBattleMessage.y);
                    gBattleMessage.markLineWidth = lineWidth;
                    MESSAGE_MARK_BYTE(0, 0x15);
                    MESSAGE_MARK_BYTE(1, 2);
                    MESSAGE_MARK_BYTE(2, 2);
                    MESSAGE_MARK_BYTE(3, 0x14);
                    MESSAGE_MARK_BYTE(4, 0x20);
                    MESSAGE_MARK_BYTE(5, 0x15);
                    MESSAGE_MARK_BYTE(6, 2);
                    MESSAGE_MARK_BYTE(7, 2);
                    MESSAGE_MARK_BYTE(8, 4);
                    MESSAGE_MARK_BYTE(9, 0);
                    layoutLength += 10;
                    cursor += 2;
                    if (cursor[0] == 0xA) {
                        cursor += 1;
                    }
                    gBattleMessage.flags[1] = 3;
                    nextText = cursor;
                    gBattleMessage.textNext = nextText;
                    goto finish;
                } else if (cursor[0] == 0xA2 && cursor[1] == 0xA3) {
                    layoutLine[layoutLength] = 0;
                    lineWidth = x3_njStringLayoutCount(layoutLine, (s32)(gBattleMessage.x + 15.0f), (s32)gBattleMessage.y);
                    gBattleMessage.markLineWidth = lineWidth;
                    MESSAGE_MARK_BYTE(0, 0x15);
                    MESSAGE_MARK_BYTE(1, 2);
                    MESSAGE_MARK_BYTE(2, 2);
                    MESSAGE_MARK_BYTE(3, 0x14);
                    MESSAGE_MARK_BYTE(4, 0x20);
                    MESSAGE_MARK_BYTE(5, 0x15);
                    MESSAGE_MARK_BYTE(6, 2);
                    MESSAGE_MARK_BYTE(7, 2);
                    MESSAGE_MARK_BYTE(8, 4);
                    MESSAGE_MARK_BYTE(9, 0);
                    layoutLength += 10;
                    cursor += 2;
                    if (cursor[0] == 0xA) {
                        cursor += 1;
                    }
                    gBattleMessage.flags[1] = 2;
                    nextText = cursor;
                    gBattleMessage.textNext = nextText;
                    goto finish;
                } else {
                    gBattleMessage.stringBuffer[outLength] = cursor[0];
                    gBattleMessage.stringBuffer[outLength + 1] = cursor[1];
                    layoutLine[layoutLength] = cursor[0];
                    layoutLine[layoutLength + 1] = cursor[1];
                    outLength += 2;
                    layoutLength += 2;
                    cursor += 2;
                }
            } else {
                if (cursor[0] == 0x5C && cursor[1] == 0x6E) {
                    layoutLine[layoutLength] = 0;
                    lineWidth = x3_njStringLayoutCount(layoutLine, (s32)(gBattleMessage.x + 15.0f), (s32)gBattleMessage.y);
                    gBattleMessage.stringBuffer[outLength] = 0x5C;
                    gBattleMessage.stringBuffer[outLength + 1] = 0x6E;
                    outLength += 2;
                    if (maxLineWidth < lineWidth) {
                        maxLineWidth = lineWidth;
                    }
                    memset(layoutLine, 0, 0x100);
                    layoutLength = 5;
                    cursor += 2;
                    layoutLine[0] = headerBytes[0];
                    layoutLine[1] = headerBytes[1];
                    layoutLine[2] = headerBytes[2];
                    layoutLine[3] = prefixBytes[0];
                    layoutLine[4] = prefixBytes[1];
                    gBattleMessage.lineCount = gBattleMessage.lineCount + 1;
                } else {
                    gBattleMessage.stringBuffer[outLength] = cursor[0];
                    layoutLine[layoutLength] = cursor[0];
                    outLength += 1;
                    layoutLength += 1;
                    cursor += 1;
                }
            }
        } while (*cursor != 0);
    }

finish:
    layoutLine[layoutLength] = 0;
    lineWidth = x3_njStringLayoutCount(layoutLine, (s32)(gBattleMessage.x + 15.0f), (s32)gBattleMessage.y);
    gBattleMessage.stringBuffer[outLength] = 0;
    gBattleMessage.lineCount = gBattleMessage.lineCount + 1;
    return (maxLineWidth < lineWidth) ? lineWidth : maxLineWidth;
}

void x3_njStringReset(u8 *text);
void x3_njStringSetTint(u8 *text, u64 color);
void x3_njStringSetZoom(u8 *text, s32 zoomX, s32 zoomY);
void x3_njStringSetFlags(u8 *text, s32 styleFlags);
void x3_njStringSetPosition(u8 *text, f32 x, f32 y);

/* Starts a message text at (x, y): stores the requested x and the placement, clamps a negative x to 0 for the box,
 * sets up the text string and points the current page at textSource. */
void x3_battleMessageStart(s32 x, s32 y, u8 *textSource) {
    gBattleMessage.requestedX = x;
    gBattleMessage.y = (f32)y;
    if (x < 0) {
        x = 0;
    }
    gBattleMessage.x = (f32)x;
    x3_njStringReset(gBattleMessage.textString);
    x3_njStringSetTint(gBattleMessage.textString, 0x80808080);
    x3_njStringSetZoom(gBattleMessage.textString, 15, 15);
    x3_njStringSetFlags(gBattleMessage.textString, 12);
    x3_njStringSetPosition(gBattleMessage.textString, gBattleMessage.x + 15.0f, gBattleMessage.y + 4.0f);
    gBattleMessage.unk_210 = (s32)textSource;
    gBattleMessage.textSource = textSource;
}

/* Turns the page when the page ended on a mark: with no text left the window is closed and the state
 * re-initialised; otherwise the current page becomes the text after the mark. */
void x3_battleMessageAdvance(void) {
    s8 *cursor;

    if (gBattleMessage.flags[1] == 0) {
        return;
    }
    /* kept: the signed byte cursor makes the zero test a signed load */
    cursor = (s8 *)gBattleMessage.textNext;
    if (*cursor == 0) {
        x3_battleMessageClose();
        x3_battleMessageReset();
        return;
    }
    switch (gBattleMessage.flags[1]) {
    case 1:
        gBattleMessage.textSource = (u8 *)cursor;
        gBattleMessage.unk_21C = 0;
        break;
    case 2:
        gBattleMessage.textSource = (u8 *)cursor;
        gBattleMessage.unk_21C = 0;
        break;
    case 3:
        gBattleMessage.textSource = (u8 *)cursor;
        gBattleMessage.unk_21C = 0;
        break;
    default:
        gBattleMessage.unk_21C = 0;
        gBattleMessage.textSource = gBattleMessage.textNext;
        break;
    }
}

void x3_linedPanelSetWidth(u8 *planeHost, f32 level);
void x3_linedPanelSetOffset(u8 *planeHost, f32 x, f32 y);
void x3_linedPanelSetLastRow(u8 *planeHost, s32 value);
s32 x3_linedPanelGetHeight(u8 *planeHost);
void x3_listFrameSetPlane(u8 *planeHost);
void x3_battleMessageStep(void);

/* Per-frame step of the message window: lays out the current page, centres the box when x was negative, keeps it
 * inside the 512 x 448 screen and updates the frame and string positions. */
void x3_battleMessageStep(void) {
    s32 width;

    if (gBattleMessage.textSource == 0) {
        return;
    }
    width = x3_battleMessageLayoutPage(gBattleMessage.textSource);
    gBattleMessage.boxWidth = width + 0x20;
    if (gBattleMessage.requestedX < 0) {
        gBattleMessage.x = (f32)(0x100 - gBattleMessage.boxWidth / 2);
    }
    if (gBattleMessage.x < 0.0f) {
        gBattleMessage.x = 0.0f;
    } else if (gBattleMessage.x + (f32)gBattleMessage.boxWidth > 512.0f) {
        gBattleMessage.x = (f32)(0x200 - gBattleMessage.boxWidth);
    }
    x3_linedPanelSetWidth(gBattleMessage.frame, (f32)gBattleMessage.boxWidth);
    x3_linedPanelSetOffset(gBattleMessage.frame, gBattleMessage.x, gBattleMessage.y);
    x3_linedPanelSetLastRow(gBattleMessage.frame, gBattleMessage.lineCount);
    /* kept: the flags word is read through the base pointer; the typed member form changes the load */
    {
        u8 *base = (u8 *)x3_gBattleMessageBytes;
        if ((*(s32 *)(base + 0x128) & 0x80) != 0) {
            x3_njStringSetPosition(gBattleMessage.textString, 256.0f, gBattleMessage.y + 4.0f);
        } else {
            x3_njStringSetPosition(gBattleMessage.textString, gBattleMessage.x + 15.0f, gBattleMessage.y + 4.0f);
        }
    }
    x3_listFrameSetPlane(gBattleMessage.frame);
    if (gBattleMessage.y < 0.0f) {
        gBattleMessage.y = 0.0f;
        x3_linedPanelSetOffset(gBattleMessage.frame, gBattleMessage.x, gBattleMessage.y);
        x3_listFrameSetPlane(gBattleMessage.frame);
        x3_njStringSetPosition(gBattleMessage.textString, gBattleMessage.x + 15.0f, gBattleMessage.y + 4.0f);
    } else if (gBattleMessage.y + (f32)x3_linedPanelGetHeight(gBattleMessage.frame) > 448.0f) {
        gBattleMessage.y = (f32)(0x1C0 - x3_linedPanelGetHeight(gBattleMessage.frame));
        x3_linedPanelSetOffset(gBattleMessage.frame, gBattleMessage.x, gBattleMessage.y);
        x3_listFrameSetPlane(gBattleMessage.frame);
        x3_njStringSetPosition(gBattleMessage.textString, gBattleMessage.x + 15.0f, gBattleMessage.y + 4.0f);
    }
    gBattleMessage.unk_21C = (s32)gBattleMessage.textSource;
    gBattleMessage.cursorFrame = (gBattleMessage.cursorFrame + 1) & 0x1F;
}

s32 x3_listFrameDraw(void *);
s32 x3_njPlaneSpawnPair(s32, s32, s8);
s32 x3_njStringSetLineText(void *, void *);
s32 x3_njStringDraw(void *);

/* Draws the open message window: the box, its frame and the page text, and when the page ended on a mark the bobbing
 * page cursor (njPlaneSpawnPair, whose result is returned); otherwise 0. */
s32 x3_battleMessageDraw(void) {
    BattleMessage *message;
    s32 openState;
    void *textString;

    message = x3_gBattleMessageBytes;
    openState = message->flags[0];
    textString = message->textString;
    if (openState != 0) {
        x3_battleMessageStep();
        x3_listFrameDraw(message->frame);
        x3_njStringSetLineText(textString, message->stringBuffer);
        x3_njStringDraw(textString);
        openState = message->flags[1];
        if (openState != 0) {
            return x3_njPlaneSpawnPair((message->x + 20.0f) + message->markLineWidth,
                                    (message->y + 13.0f) + ((message->lineCount * 0x18) - 0x18), message->cursorFrame);
        }
    }
    return openState;
}

/* Plays system sound 4 with seVoiceStartDefault, then opens the message window (flags[0] = 1). */
void x3_battleMessageOpen(void) {
    extern s32 x3_seVoiceStartDefault();
    x3_seVoiceStartDefault(4);
    gBattleMessage.flags[0] = 1;
}

/* Plays system sound 5 with seVoiceStartDefault, then closes the message window (flags[0] = 0). */
void x3_battleMessageClose(void) {
    extern void x3_seVoiceStartDefault();
    x3_seVoiceStartDefault(5);
    gBattleMessage.flags[0] = 0;
}

void x3_njPlaneInit();
void x3_njPlaneSetOffset(NjPlane *, f32, f32);
void x3_njPlaneSetSize(NjPlane *, f32, f32);
void x3_njPlaneSetLevel(NjPlane *, f32);
void x3_njPlaneSubmitGsRecords();

/* A plane record with the 0xC0-byte transform buffer around it: the plane is the first 0x80 bytes. */
typedef struct HudPlane {
    NjPlane plane;
    unsigned char planeTail[0xC0 - 0x80];
} HudPlane;

/* Submits two plane transforms at the same level: a black shadow at (x, y - 2) and a grey plane at (x + 2, y). */
void x3_hudShadowRuleDraw(s32 x, s32 y, s32 z, s32 level) {
    HudPlane transformA;
    HudPlane transformB;
    f32 levelF;

    x3_njPlaneInit(&transformA.plane);
    levelF = level;
    x3_njPlaneSetOffset(&transformA.plane, x, y - 2);
    x3_njPlaneSetSize(&transformA.plane, z, 5.0f);
    x3_njPlaneSetTint(&transformA.plane, 0.0f, 0.0f, 0.0f);
    x3_njPlaneSetLevel(&transformA.plane, levelF);
    x3_njPlaneInit(&transformB.plane);
    x3_njPlaneSetOffset(&transformB.plane, x + 2, y);
    x3_njPlaneSetSize(&transformB.plane, z - 4, 1.0f);
    x3_njPlaneSetTint(&transformB.plane, 165.0f, 165.0f, 165.0f);
    x3_njPlaneSetLevel(&transformB.plane, levelF);
    x3_njPlaneSubmitGsRecords(&transformA.plane);
    x3_njPlaneSubmitGsRecords(&transformB.plane);
}

typedef struct HudLabelDraw {
    s32 x;     /* +0x00 */
    s32 y;     /* +0x04 */
    s32 sizeX; /* +0x08 */
    s32 sizeY; /* +0x0C */
    u8 *text;  /* +0x10: looked up by scene link index */
    f32 r;     /* +0x14 */
    f32 g;     /* +0x18 */
    f32 b;     /* +0x1C */
    f32 alpha; /* +0x20 */
} HudLabelDraw;

typedef struct HudLabel {
    HudLabelDraw draw; /* +0x00 */
    s32 kind;          /* +0x24 */
} HudLabel;

u8 *x3_hudTextLookup(s32 index);
long long __fixunssfdi(f32 value);
s32 x3_njPlaneDrawTextRecordCentred(void *spec);

/* Draws one HUD label by kind: kinds 1 to 9 set the colour and the scene link text of a single line; kinds 10
 * and 11 draw a line with a shadow copy one step down-right; kinds 12 to 15 queue one of the four text strings. */
void x3_hudLabelDraw(HudLabel label) {
    HudLabelDraw shadow;
    u8 labelText[4][0x100];

    switch (label.kind) {
    case 0: break;
    case 1:
        label.draw.r = 174.0f;
        label.draw.g = 67.0f;
        label.draw.b = 80.0f;
        label.draw.text = x3_hudTextLookup(0x11);
        x3_njPlaneDrawTextRecordCentred(&label.draw);
        break;
    case 2:
        label.draw.r = 196.0f;
        label.draw.g = 178.0f;
        label.draw.b = 89.0f;
        label.draw.text = x3_hudTextLookup(0x12);
        x3_njPlaneDrawTextRecordCentred(&label.draw);
        break;
    case 3:
        label.draw.r = 90.0f;
        label.draw.g = 91.0f;
        label.draw.b = 172.0f;
        label.draw.text = x3_hudTextLookup(0x13);
        x3_njPlaneDrawTextRecordCentred(&label.draw);
        break;
    case 4:
        label.draw.r = 148.0f;
        label.draw.g = 117.0f;
        label.draw.b = 167.0f;
        label.draw.text = x3_hudTextLookup(0x14);
        x3_njPlaneDrawTextRecordCentred(&label.draw);
        break;
    case 5:
        label.draw.r = 90.0f;
        label.draw.g = 91.0f;
        label.draw.b = 172.0f;
        label.draw.text = x3_hudTextLookup(0x15);
        x3_njPlaneDrawTextRecordCentred(&label.draw);
        break;
    case 6:
        label.draw.r = 148.0f;
        label.draw.g = 117.0f;
        label.draw.b = 167.0f;
        label.draw.text = x3_hudTextLookup(0x16);
        x3_njPlaneDrawTextRecordCentred(&label.draw);
        break;
    case 7:
        label.draw.r = 196.0f;
        label.draw.g = 178.0f;
        label.draw.b = 89.0f;
        label.draw.text = x3_hudTextLookup(0x17);
        x3_njPlaneDrawTextRecordCentred(&label.draw);
        break;
    case 8:
        label.draw.r = 174.0f;
        label.draw.g = 67.0f;
        label.draw.b = 80.0f;
        label.draw.text = x3_hudTextLookup(0x18);
        x3_njPlaneDrawTextRecordCentred(&label.draw);
        break;
    case 9:
        label.draw.r = 52.0f;
        label.draw.g = 89.0f;
        label.draw.b = 84.0f;
        label.draw.text = x3_hudTextLookup(0x19);
        x3_njPlaneDrawTextRecordCentred(&label.draw);
        break;
    case 10:
        label.draw.r = 255.0f;
        label.draw.g = 255.0f;
        label.draw.b = 255.0f;
        label.draw.text = x3_hudTextLookup(0x1A);
        shadow = label.draw;
        shadow.x = label.draw.x + 8;
        shadow.y = label.draw.y + 0x10;
        shadow.text = x3_hudTextLookup(0x1B);
        x3_njPlaneDrawTextRecordCentred(&label.draw);
        x3_njPlaneDrawTextRecordCentred(&shadow);
        break;
    case 11:
        label.draw.r = 255.0f;
        label.draw.g = 255.0f;
        label.draw.b = 100.0f;
        label.draw.text = x3_hudTextLookup(0x1A);
        shadow = label.draw;
        shadow.x = label.draw.x + 8;
        shadow.y = label.draw.y + 0x10;
        shadow.text = x3_hudTextLookup(0x1B);
        x3_njPlaneDrawTextRecordCentred(&label.draw);
        x3_njPlaneDrawTextRecordCentred(&shadow);
        break;
    case 12:
        x3_njStringReset(labelText[0]);
        x3_njStringSetPosition(labelText[0], (f32)label.draw.x, (f32)label.draw.y);
        x3_njStringSetTint(labelText[0], ((unsigned long long)__fixunssfdi(label.draw.alpha) << 24) | 0x808080);
        x3_njStringSetFlags(labelText[0], 0x88C);
        x3_njStringSetLineText(labelText[0], x3_hudTextLookup(0x1c));
        x3_njStringDraw(labelText[0]);
        break;
    case 13:
        x3_njStringReset(labelText[1]);
        x3_njStringSetPosition(labelText[1], (f32)label.draw.x, (f32)label.draw.y);
        x3_njStringSetTint(labelText[1], ((unsigned long long)__fixunssfdi(label.draw.alpha) << 24) | 0x808080);
        x3_njStringSetFlags(labelText[1], 0x88C);
        x3_njStringSetLineText(labelText[1], x3_hudTextLookup(0x1d));
        x3_njStringDraw(labelText[1]);
        break;
    case 14:
        x3_njStringReset(labelText[2]);
        x3_njStringSetPosition(labelText[2], (f32)label.draw.x, (f32)label.draw.y);
        x3_njStringSetTint(labelText[2], ((unsigned long long)__fixunssfdi(label.draw.alpha) << 24) | 0x808080);
        x3_njStringSetFlags(labelText[2], 0x88C);
        x3_njStringSetLineText(labelText[2], x3_hudTextLookup(0x1e));
        x3_njStringDraw(labelText[2]);
        break;
    case 15:
        x3_njStringReset(labelText[3]);
        x3_njStringSetPosition(labelText[3], (f32)label.draw.x, (f32)label.draw.y);
        x3_njStringSetTint(labelText[3], ((unsigned long long)__fixunssfdi(label.draw.alpha) << 24) | 0x808080);
        x3_njStringSetFlags(labelText[3], 0x88C);
        x3_njStringSetLineText(labelText[3], x3_hudTextLookup(0x1f));
        x3_njStringDraw(labelText[3]);
        break;
    }
}

/* Zeroes one 0x40-byte unit marker slot. */
void x3_unitMarkerClear(void *marker) {
    memset(marker, 0, 0x40);
}

s32 x3_XenoActorMulVector(s32, s32, void *, s32);

/* One unit marker slot (0x40 bytes each in gUnitMarkers): the actor, the point to project at +0x10 and the linked flag
 * at +0x34. */
typedef struct UnitMarkerSlot {
    s32 actor; /* +0x00 */
    u8 unk_04[0x10 - 0x04];
    u8 transformBuffer[0x34 - 0x10]; /* +0x10: passed to XenoActorMulVector */
    s32 linked;                      /* +0x34 */
    u8 unk_38[0x40 - 0x38];
} UnitMarkerSlot;

/* Stores actor in the slot; the first non-zero actor also links the slot through XenoActorMulVector. */
void x3_unitMarkerSetActor(UnitMarkerSlot *marker, s32 actor) {
    marker->actor = actor;
    if ((actor != 0) && (marker->linked == 0)) {
        x3_XenoActorMulVector(actor, 2, marker->transformBuffer, 1);
        marker->linked = 1;
    }
}

typedef struct UnitMarker {
    s32 actor; /* +0x00 */
    u8 unmodeled_04[0x10 - 0x04];
    u8 point[0x18 - 0x10]; /* +0x10: passed to _CurRotTransPersClipScreen */
    f32 baseLevel;         /* +0x18 */
    f32 offsetLevel;       /* +0x1C */
    f32 fadeLevel;         /* +0x20 */
    f32 spreadLevel;       /* +0x24 */
    f32 phase;             /* +0x28 */
    s32 screenX;           /* +0x2C */
    s32 screenY;           /* +0x30 */
    s32 linked;            /* +0x34 */
} UnitMarker;

void *x3_xglStudioGetActiveCamera(void);
void x3__CurMatrixSet(void *matrix);
void x3__CurSetViewScaleTrans(void *scale, void *translation);
s32 x3__CurRotTransPersClipScreen(s32 *screenOut, void *point);
void x3_unitMarkerStep(UnitMarker *sprite);

/* Per-frame update of one unit marker while it is linked: a marker without actor is unlinked; a linked one advances its
 * phase, fades out after phase 60, grows its glow after phase 6 and recomputes its screen position from the
 * active camera (the camera block offsets 0x470, 0x80 and 0x70 have no struct in include/). */
void x3_unitMarkerStep(UnitMarker *sprite) {
    void *camera;
    s32 screen[2];
    f32 phase;

    if (sprite->actor == 0) {
        sprite->linked = 0;
    }
    if (sprite->linked != 0) {
        if (sprite->spreadLevel >= 128.0f) {
            sprite->spreadLevel = 128.0f;
        }
        phase = sprite->phase + 1.0f;
        sprite->phase = phase;
        if (phase <= 16.0f) {
            sprite->fadeLevel = 128.0f;
        } else if (60.0f < phase) {
            sprite->fadeLevel -= 5.818182f;
            if (sprite->fadeLevel < 0.0f) {
                sprite->fadeLevel = 0.0f;
                sprite->linked = 0;
            }
        }
        phase = sprite->phase;
        if (!(phase <= 6.0f)) {
            if (phase <= 14.0f) {
                sprite->offsetLevel += 4.0f;
                sprite->spreadLevel += 4.0f;
            } else {
                sprite->spreadLevel -= 4.0f;
                if (sprite->baseLevel < 0.0f) {
                    sprite->spreadLevel = 0.0f;
                }
            }
        }
        camera = x3_xglStudioGetActiveCamera();
        x3__CurMatrixSet((u8 *)camera + 0x470);
        x3__CurSetViewScaleTrans((u8 *)camera + 0x80, (u8 *)camera + 0x70);
        if (x3__CurRotTransPersClipScreen(screen, sprite->point) == 0) {
            x3__CurRotTransPersClipScreen(screen, sprite->point);
            sprite->screenX = screen[0] / 16 - 0x700;
            sprite->screenY = screen[1] / 16 - 0x720;
            if ((f32)sprite->screenX < 60.0f) {
                sprite->screenX = 0x3C;
            } else if (452.0f < (f32)sprite->screenX) {
                sprite->screenX = 0x1C4;
            }
            if ((f32)sprite->screenY < 130.0f) {
                sprite->screenY = 0x82;
            } else if (318.0f < (f32)sprite->screenY) {
                sprite->screenY = 0x13E;
            }
        } else {
            sprite->screenX = 0x3C;
            sprite->screenY = 0xE0;
        }
    }
}

typedef struct HudColor {
    f32 r;
    f32 g;
    f32 b;
    f32 alpha;
} HudColor;

typedef struct HudLabelDrawView {
    s32 x;          /* +0x00 */
    s32 y;          /* +0x04 */
    s32 sizeX;      /* +0x08 */
    s32 sizeY;      /* +0x0C */
    u8 *text;       /* +0x10: looked up by scene link index */
    HudColor color; /* +0x14 */
} HudLabelDrawView;

typedef enum HudLabelKind {
    HUD_LABEL_NONE = 0,
    HUD_LABEL_WHITE = 10, /* r = g = b = 255 */
    HUD_LABEL_YELLOW = 11 /* r = g = 255, b = 100 */
} HudLabelKind;

/* The label of the marker loop: its colour is four separate floats. Kept apart from HudLabel: the label type
 * of that loop changes the emitted code (checked). */
typedef struct HudLabelView {
    HudLabelDrawView draw; /* +0x00 */
    HudLabelKind kind;     /* +0x24 */
} HudLabelView;

s32 x3_xglFontBindAtlas();
void x3_unitMarkerDraw(UnitMarker *sprite);

/* Draws one unit marker while it is linked: a white centre label that grows while the phase is 6 or
 * less, and eight yellow labels at small offsets around it that form the glow; labels 1 to 8 take their kind from the
 * loop. */
void x3_unitMarkerDraw(UnitMarker *sprite) {
    HudLabelView labels[9];
    s32 halfGrow;
    s32 growPixels;
    s32 i;

    if (sprite->linked == 0) {
        return;
    }
    x3_xglFontBindAtlas();
    for (i = 0; i < 9; i++) {
        labels[i].draw.x = sprite->screenX;
        labels[i].draw.y = sprite->screenY;
        labels[i].draw.color.alpha = sprite->spreadLevel;
        labels[i].draw.sizeX = 0x20;
        labels[i].draw.sizeY = 0x18;
        labels[i].kind = HUD_LABEL_YELLOW;
    }
    if (sprite->phase <= 6.0f) {
        growPixels = (s32)((6.0f - sprite->phase) * 8.0f);
        labels[0].draw.sizeY = growPixels + 0x12;
        halfGrow = growPixels / 2;
        labels[0].draw.x = sprite->screenX - halfGrow;
        labels[0].draw.y = sprite->screenY - halfGrow;
    } else {
        labels[0].draw.sizeY = 0x12;
    }
    if (sprite->linked == 0) {
        return;
    }
    labels[0].draw.sizeX = 0;
    labels[0].kind = HUD_LABEL_WHITE;
    labels[0].draw.color.alpha = sprite->fadeLevel;
    x3_hudLabelDraw(*(HudLabel *)&labels[0]);
    labels[1].draw.x = sprite->screenX - 5;
    labels[1].draw.y = sprite->screenY - 3;
    x3_hudLabelDraw(*(HudLabel *)&labels[1]);
    labels[2].draw.x = sprite->screenX - 3;
    labels[2].draw.y = sprite->screenY - 5;
    x3_hudLabelDraw(*(HudLabel *)&labels[2]);
    labels[3].draw.x = sprite->screenX - 1;
    labels[3].draw.y = sprite->screenY - 3;
    x3_hudLabelDraw(*(HudLabel *)&labels[3]);
    labels[4].draw.x = sprite->screenX - 3;
    labels[4].draw.y = sprite->screenY - 1;
    x3_hudLabelDraw(*(HudLabel *)&labels[4]);
    labels[5].draw.x = sprite->screenX - 4;
    labels[5].draw.y = sprite->screenY - 4;
    x3_hudLabelDraw(*(HudLabel *)&labels[5]);
    labels[6].draw.x = sprite->screenX - 2;
    labels[6].draw.y = sprite->screenY - 4;
    x3_hudLabelDraw(*(HudLabel *)&labels[6]);
    labels[7].draw.x = sprite->screenX - 2;
    labels[7].draw.y = sprite->screenY - 2;
    x3_hudLabelDraw(*(HudLabel *)&labels[7]);
    labels[8].draw.x = sprite->screenX - 4;
    labels[8].draw.y = sprite->screenY - 2;
    x3_hudLabelDraw(*(HudLabel *)&labels[8]);
}

void x3_unitMarkerClear(void *marker);
static UnitMarkerSlot gUnitMarkers[5];

/* Clears each of the five unit marker slots with unitMarkerClear. */
void x3_unitMarkersClear(void) {
    s32 markerIndex;
    u8 *nextMarker;
    u8 *marker;
    nextMarker = gUnitMarkers;
    marker = gUnitMarkers;
    for (markerIndex = 0; markerIndex < 5; markerIndex++) {
        x3_unitMarkerClear(marker);
        nextMarker += 0x40;
        marker = nextMarker;
    }
}

/* Binds actor to the first free unit marker slot, unless a slot already holds that actor. */
void x3_unitMarkerBind(s32 actor) {
    s32 slotIndex;
    s32 alreadyBound;

    alreadyBound = 0;
    for (slotIndex = 0; slotIndex < 5; slotIndex++) {
        if (gUnitMarkers[slotIndex].linked != 0 && gUnitMarkers[slotIndex].actor == actor) {
            alreadyBound = 1;
        }
    }
    if (alreadyBound == 0) {
        /* kept: the goto scan is the matched form of the free slot search */
        slotIndex = 0;
    scanSlot:
        if (slotIndex >= 5) {
            return;
        }
        if (gUnitMarkers[slotIndex].linked == 0) {
            x3_unitMarkerSetActor(&gUnitMarkers[slotIndex], actor);
        } else {
            slotIndex++;
            goto scanSlot;
        }
    }
}

/* Clears each of the five unit marker slots with unitMarkerClear (same loop as unitMarkersClear). */
void x3_unitMarkersReset(void) {
    s32 markerIndex;
    u8 *nextMarker;
    u8 *marker;
    nextMarker = gUnitMarkers;
    marker = gUnitMarkers;
    for (markerIndex = 0; markerIndex < 5; markerIndex++) {
        x3_unitMarkerClear(marker);
        nextMarker += 0x40;
        marker = nextMarker;
    }
}

/* Runs one frame of each of the five unit markers (unitMarkerStep). */
void x3_unitMarkersStep(void) {
    s32 markerIndex;
    u8 *nextMarker;
    u8 *marker;
    nextMarker = gUnitMarkers;
    marker = gUnitMarkers;
    for (markerIndex = 0; markerIndex < 5; markerIndex++) {
        x3_unitMarkerStep(marker);
        nextMarker += 0x40;
        marker = nextMarker;
    }
}

/* Draws each of the five unit markers (unitMarkerDraw). */
void x3_unitMarkersDraw(void) {
    s32 markerIndex;
    u8 *nextMarker;
    u8 *marker;
    nextMarker = gUnitMarkers;
    marker = gUnitMarkers;
    for (markerIndex = 0; markerIndex < 5; markerIndex++) {
        x3_unitMarkerDraw(marker);
        nextMarker += 0x40;
        marker = nextMarker;
    }
}

typedef struct TargetPanel {
    f32 x; /* +0x00 */
    f32 y; /* +0x04 */
    u8 unk_08[0x80 - 0x08];
    u8 iconRow[0x460 - 0x80]; /* +0x80: passed to targetIconRowInit */
    s32 pageTimer;            /* +0x460: frames on the current page */
    s32 page;                 /* +0x464: page shown by analysisPanelDraw */
    s32 alpha;                /* +0x468 */
    s32 cursorEnabled;        /* +0x46C */
} TargetPanel;

extern TargetPanel x3_gAnalysisPanelBlock[];

/* Sets the target panel fade target (shown or hidden) and restarts its page: the page and the page timer go to zero. */
void x3_analysisPanelSetEnable(s32 enableCursor) {
    TargetPanel *cursor = x3_gAnalysisPanelBlock;
    s32 cursorEnable;
    cursorEnable = enableCursor;
    cursor->page = 0;
    cursor->pageTimer = 0;
    cursor->cursorEnabled = cursorEnable;
}

extern f32 x3_gAnalysisPanelLayout[];

/* The icon row of the target panel: its position, five planes from +0x10, the 16-bit level (+0x3D0), five icon codes
 * (+0x3D2) and the step between icons (+0x3D7, 24 pixels). */
typedef struct TargetIconRow {
    f32 x; /* +0x00 */
    f32 y; /* +0x04 */
    u8 unk_08[0x10 - 0x08];
    HudPlane planes[5];     /* +0x10 */
    s16 id;                 /* +0x3D0 */
    u8 name[0x3D7 - 0x3D2]; /* +0x3D2 */
    s8 priority;            /* +0x3D7 */
    u8 unk_3D8[0x3E0 - 0x3D8];
} TargetIconRow;

s32 x3_targetIconRowInit(TargetIconRow *entry);

/* Puts the target panel at its start position with alpha 0 and hidden, then initialises its icon row and returns
 * the targetIconRowInit result. */
s32 x3_analysisPanelReset(void) {
    TargetPanel *cursor = x3_gAnalysisPanelBlock;
    f32 posX;
    f32 posY;
    posX = x3_gAnalysisPanelLayout[0];
    posY = x3_gAnalysisPanelLayout[1];
    cursor->x = posX;
    cursor->alpha = 0;
    cursor->cursorEnabled = 0;
    cursor->y = posY;
    return x3_targetIconRowInit(cursor->iconRow);
}

typedef struct HudPoint {
    f32 x;
    f32 y;
} HudPoint;

void x3_hudPointCopy(HudPoint *dst, HudPoint pos);

/* Stores alpha in the cursor, clamped to the range 0 to 0x80. */
static inline void targetPanelSetAlpha(TargetPanel *cursor, s32 alpha) {
    cursor->alpha = alpha;
    if (alpha > 0x80) {
        cursor->alpha = 0x80;
    }
    if (cursor->alpha < 0) {
        cursor->alpha = 0;
    }
}

/* Per-frame update of the target panel: its alpha moves 16 toward shown or hidden, then its icon row is moved to the
 * panel position offset by layout points 60 and 61 and gets the alpha as its level. */
void x3_analysisPanelStep(void) {
    TargetPanel *cursor;
    s32 alpha;
    PointerRingOrigin entryPosArg;
    PointerRingOrigin entryPos;
    extern void x3_targetIconRowSetLevel();

    cursor = x3_gAnalysisPanelBlock;
    if (cursor->cursorEnabled != 0) {
        targetPanelSetAlpha(cursor, cursor->alpha + 0x10);
    } else {
        targetPanelSetAlpha(cursor, cursor->alpha - 0x10);
    }
    alpha = x3_gAnalysisPanelBlock->alpha;
    entryPos.x = x3_gAnalysisPanelBlock->x + x3_gAnalysisPanelLayout[60];
    entryPos.y = x3_gAnalysisPanelBlock->y + x3_gAnalysisPanelLayout[61];
    entryPosArg = entryPos;
    x3_targetIconRowSetLevel(&x3_gAnalysisPanelBlock->iconRow, alpha);
    /* kept: the cast passes the origin to hudPointCopy as a PointerRingOrigin argument (matched call form) */
    ((void (*)(void *, PointerRingOrigin))x3_hudPointCopy)(&x3_gAnalysisPanelBlock->iconRow, entryPosArg);
}

/* The HUD record of the target that the panel reads (gTargetPanel): its name text, the unit id, three
 * current/maximum gauges, the bitmask of the pages to cycle through and the five icon codes of the icon row. */
typedef struct TargetRecord {
    u8 unk_000[0x8];
    u8 *title; /* +0x008 */
    u8 unk_00C[0x124 - 0x00C];
    s32 characterId; /* +0x124 */
    s32 gaugeA;      /* +0x128 */
    s32 gaugeAMax;   /* +0x12C */
    s32 gaugeB;      /* +0x130 */
    s32 gaugeBMax;   /* +0x134 */
    s32 gaugeC;      /* +0x138 */
    s32 gaugeCMax;   /* +0x13C */
    u8 unk_140[0xCC8 - 0x140];
    s32 pageMask; /* +0xCC8: bit n shows page n; -2 shows the single default page */
    u8 unk_CCC[0xCE2 - 0xCCC];
    u8 name[0xE]; /* +0xCE2 */
} TargetRecord;

extern TargetRecord x3_gTargetPanel;

/* The drop record of the target (battleDropRecordGet): experience, skill points, money and three items, each a 1-based
 * inventory category and an item number. The record is only halfword aligned, so its leading word is read unaligned. */
typedef struct TargetStats {
    UnalignedU32 exp; /* +0x00 */
    s16 skillPoints;  /* +0x04 */
    s16 money;        /* +0x06 */
    u8 unk_08[0xB - 0x8];
    u8 itemCategory[3]; /* +0x0B: 1-based */
    u8 itemNumber[3];   /* +0x0E */
} TargetStats;

/* The character info batUnitRecordGet returns: the mode in the low two bits of flags, a marker in bit 4. */
typedef struct TargetInfo {
    u8 unk_00[0x1A];
    u16 flags; /* +0x1A */
} TargetInfo;

void x3_xglFontDrawStringScaled(s32 x, s32 y, u8 *text, s32 size);
void x3_xglFontQueueCursorSprite(s32 x, s32 y, s32 size);
void x3_xglFontDrawDigits(s32 x, s32 y, s32 value, s32 size);
void x3_xglFontDrawUnsignedNumber(s32 x, s32 y, u32 value, s32 size);
void x3_xglFontSetDigitStep(s32 step);
s32 x3_xglFontGetDepthIndex(void);
void x3_xglFontSetDepthIndex(s32 colorIndex);
s32 x3_njStringLayoutAll(u8 *text);
void x3_njStringSetAlpha(u8 *text, s32 alpha);
void x3_njPlaneSetMode(NjPlane *plane, s32 mode);
void *x3_battleDropRecordGet(s32 characterId);
s16 *x3_battleEnemyFlagsGet(s32 characterId);
void *x3_batUnitRecordGet(s32 characterId);
u8 *x3_stringTableGet(s32 messageIndex);
u8 *x3_battlePairEntryTextGet(s32 group, s32 index, s32 variant);
u8 *x3_itemNameByCategory(s32 itemIndex, s32 variant);

struct TargetIconRow;
void x3_targetIconRowSetIcons(struct TargetIconRow *textString, u8 *nameBytes);

void x3_targetIconRowDraw(TargetIconRow *entry);

/* Layout point n of gAnalysisPanelLayout, relative to the corner of the target panel. */
#define PANEL_LAYOUT_X(point) (x3_gAnalysisPanelBlock->x + x3_gAnalysisPanelLayout[(point) * 2])
#define PANEL_LAYOUT_Y(point) (x3_gAnalysisPanelBlock->y + x3_gAnalysisPanelLayout[(point) * 2 + 1])

/* A screen pixel as an unsnapped GS primitive coordinate (12.4 fixed point, centred). */
static __inline__ s32 hudGsX(s32 x) {
    return x * 16 + 0x6FF8;
}

/* Converts a y position to the GS y value: 16 units per pixel plus the 0x71F8 origin. */
static __inline__ s32 hudGsY(s32 y) {
    return y * 16 + 0x71F8;
}

/* Text and digit positions: layout point converted to a snapped GS coordinate; the offsets are added after the
 * float position is truncated to a pixel (the _SHIFTED forms add a float shift before it). */
#define PANEL_TEXT_X(point) CELL_GS_X_SNAPPED((s32)PANEL_LAYOUT_X(point))
#define PANEL_TEXT_Y(point) CELL_GS_Y_SNAPPED((s32)PANEL_LAYOUT_Y(point))
#define PANEL_TEXT_Y_BELOW(point, pixels) CELL_GS_Y_SNAPPED((s32)PANEL_LAYOUT_Y(point) + (pixels))
#define PANEL_TEXT_X_SHIFTED(point, shift) CELL_GS_X_SNAPPED((s32)(PANEL_LAYOUT_X(point) + (shift)))
#define PANEL_TEXT_X_SHIFTED_INT(point, pixels) CELL_GS_X_SNAPPED((s32)PANEL_LAYOUT_X(point) + (pixels))
#define PANEL_COLOR(rgb) (((u64)x3_gAnalysisPanelBlock->alpha << 24) | (rgb))

/* Draws the target panel (analysis result) from gTargetPanel: shaded halves, name, kind, the
 * gauges, the cycling page name, up to three item names and the four reaction symbols; compact drops the third row. */
void x3_analysisPanelDraw(s8 compact) {
    FontRect frame;
    u8 *pageNames[16];
    u8 valueText[0x100];
    u8 labelText[0x100];
    HudPlane arrows[4];
    TargetStats *dropRecord;
    s16 *characterKindWord;
    TargetInfo *characterInfo;
    s32 savedColorIndex;
    s32 savedStateMask;
    u8 *modeIcon;
    u8 *markerIcon;
    u8 *kindName;
    u8 *itemName;
    s32 lineOffset;
    s32 loopIndex;
    s32 pageMask;
    s32 pageCount;
    s32 alpha;

    modeIcon = 0;
    markerIcon = 0;
    savedColorIndex = x3_xglFontGetDepthIndex();
    savedStateMask = x3_xglFontGetStateMask();
    memset(pageNames, 0, sizeof(pageNames));
    lineOffset = 24;
    if (compact != 0) {
        lineOffset = 0;
    }
    kindName = 0;
    x3_njStringReset(valueText);
    x3_njStringSetZoom(valueText, 15, 15);
    x3_njStringSetAlpha(valueText, x3_gAnalysisPanelBlock->alpha);
    x3_njStringSetFlags(valueText, 0x80C);
    x3_njStringReset(labelText);
    x3_njStringSetZoom(labelText, 15, 15);
    x3_njStringSetAlpha(labelText, x3_gAnalysisPanelBlock->alpha);
    x3_njStringSetFlags(labelText, 0x80C);
    for (loopIndex = 0; loopIndex < 4; loopIndex++) {
        x3_njPlaneInit(&arrows[loopIndex].plane);
        x3_njPlaneSetLevel(&arrows[loopIndex].plane, x3_gAnalysisPanelBlock->alpha);
        x3_njPlaneSetMode(&arrows[loopIndex].plane, 2);
    }

    dropRecord = x3_battleDropRecordGet(x3_gTargetPanel.characterId);
    characterKindWord = x3_battleEnemyFlagsGet(x3_gTargetPanel.characterId);
    characterInfo = x3_batUnitRecordGet(x3_gTargetPanel.characterId);
    if (characterInfo != 0) {
        if ((characterInfo->flags & 3) == 0) {
            modeIcon = x3_stringTableGet(0x42);
        } else if ((characterInfo->flags & 3) == 2) {
            modeIcon = x3_stringTableGet(0x43);
        } else if ((characterInfo->flags & 3) == 1) {
            modeIcon = x3_stringTableGet(0x44);
        } else {
            modeIcon = 0;
        }
        if (characterInfo->flags & 0x10) {
            markerIcon = x3_stringTableGet(0x66);
        } else {
            markerIcon = 0;
        }

        pageMask = x3_gTargetPanel.pageMask;
        pageCount = 0;
        if (pageMask == -2) {
            pageNames[0] = x3_stringTableGet(0x67);
        } else {
            for (loopIndex = 1; loopIndex < 16; loopIndex++) {
                if ((pageMask >> loopIndex) & 1) {
                    pageNames[pageCount++] = x3_battlePairEntryTextGet(0, loopIndex, 0);
                }
            }
        }

        x3_gAnalysisPanelBlock->pageTimer++;
        if (x3_gAnalysisPanelBlock->pageTimer >= 31) {
            x3_gAnalysisPanelBlock->page++;
            if (x3_gAnalysisPanelBlock->page > pageCount - 1) {
                x3_gAnalysisPanelBlock->page = 0;
            }
            x3_gAnalysisPanelBlock->pageTimer = 0;
        }
    }

    x3_xglFontSetDepthIndex(0xFFFF01);
    alpha = x3_gAnalysisPanelBlock->alpha;
    if (alpha > 96) {
        alpha = 96;
    }
    if (alpha < 0) {
        alpha = 0;
    }
    frame.left = hudGsX((s32)x3_gAnalysisPanelBlock->x);
    frame.top = hudGsY((s32)x3_gAnalysisPanelBlock->y);
    frame.right = hudGsX((s32)x3_gAnalysisPanelBlock->x + 256);
    frame.bottom = hudGsY((s32)x3_gAnalysisPanelBlock->y + 239);
    x3_fontQueueRectTwoColors(&frame, alpha << 24, 0, 0x101);
    frame.left = hudGsX((s32)x3_gAnalysisPanelBlock->x + 256);
    frame.top = hudGsY((s32)x3_gAnalysisPanelBlock->y);
    frame.right = hudGsX((s32)x3_gAnalysisPanelBlock->x + 512);
    frame.bottom = hudGsY((s32)x3_gAnalysisPanelBlock->y + 239);
    x3_fontQueueRectTwoColors(&frame, alpha << 24, 0, 0x1010);

    x3_njStringSetPosition(valueText, PANEL_LAYOUT_X(1), PANEL_LAYOUT_Y(1));
    x3_njStringSetTint(valueText, PANEL_COLOR(0x808080));
    x3_njStringSetLineText(valueText, x3_gTargetPanel.title);
    x3_njStringDraw(valueText);

    if (characterKindWord != 0) {
        s32 kindMask = *characterKindWord;

        kindMask &= 0xF0;

        if (kindMask == 0x10) {
            kindName = x3_stringTableGet(0x47);
        }
        if (kindMask == 0x20) {
            kindName = x3_stringTableGet(0x48);
        }
        if (kindMask == 0x30) {
            kindName = x3_stringTableGet(0x49);
        }
        if (kindMask == 0) {
            kindName = x3_stringTableGet(0x46);
        }
        if (kindMask == 0x40) {
            kindName = x3_stringTableGet(0x6B);
        }
    }
    x3_njStringSetPosition(valueText, PANEL_LAYOUT_X(11), PANEL_LAYOUT_Y(11) + lineOffset);
    x3_njStringSetTint(valueText, PANEL_COLOR(0x808080));
    x3_njStringSetLineText(valueText, kindName);
    x3_njStringDraw(valueText);

    x3_njStringSetPosition(labelText, PANEL_LAYOUT_X(29), PANEL_LAYOUT_Y(29));
    x3_njStringSetTint(labelText, PANEL_COLOR(0x545934));
    x3_njStringSetLineText(labelText, x3_hudTextLookup(0x2C));
    x3_njStringDraw(labelText);

    x3_njStringSetPosition(valueText, PANEL_LAYOUT_X(32), PANEL_LAYOUT_Y(32));
    x3_njStringSetTint(valueText, PANEL_COLOR(0x545934));
    x3_njStringSetLineText(valueText, x3_hudTextLookup(0x2E));
    x3_njStringDraw(valueText);
    x3_njStringSetPosition(valueText, PANEL_LAYOUT_X(33), PANEL_LAYOUT_Y(32));
    x3_njStringSetTint(valueText, PANEL_COLOR(0x545934));
    x3_njStringSetLineText(valueText, x3_hudTextLookup(0x30));
    x3_njStringDraw(valueText);
    x3_njStringSetPosition(valueText, PANEL_LAYOUT_X(32), PANEL_LAYOUT_Y(33));
    x3_njStringSetTint(valueText, PANEL_COLOR(0x545934));
    x3_njStringSetLineText(valueText, x3_hudTextLookup(0x2F));
    x3_njStringDraw(valueText);
    x3_njStringSetPosition(valueText, PANEL_LAYOUT_X(33), PANEL_LAYOUT_Y(33));
    x3_njStringSetTint(valueText, PANEL_COLOR(0x545934));
    x3_njStringSetLineText(valueText, x3_hudTextLookup(0x2D));
    x3_njStringDraw(valueText);

    x3_njStringSetPosition(valueText, PANEL_LAYOUT_X(31), PANEL_LAYOUT_Y(31));
    x3_njStringSetTint(valueText, PANEL_COLOR(0x545934));
    x3_njStringSetLineText(valueText, x3_hudTextLookup(0x2D));
    x3_njStringDraw(valueText);
    x3_njStringSetPosition(valueText, PANEL_LAYOUT_X(31) + 55.0f, PANEL_LAYOUT_Y(31));
    x3_njStringSetTint(valueText, PANEL_COLOR(0x808080));
    x3_njStringSetLineText(valueText, pageNames[x3_gAnalysisPanelBlock->page]);
    x3_njStringDraw(valueText);

    if (dropRecord != 0) {
        u8 missingName[2] = "-";

        itemName = x3_itemNameByCategory(dropRecord->itemCategory[0] - 1, dropRecord->itemNumber[0]);
        if (itemName == 0) {
            itemName = missingName;
        }
        x3_njStringSetZoom(valueText, 14, 14);
        x3_njStringSetPosition(valueText, PANEL_LAYOUT_X(26) + 16.0f, PANEL_LAYOUT_Y(26) - 5.0f);
        x3_njStringSetTint(valueText, PANEL_COLOR(0x808080));
        x3_njStringSetLineText(valueText, itemName);
        x3_njStringDraw(valueText);

        itemName = x3_itemNameByCategory(dropRecord->itemCategory[1] - 1, dropRecord->itemNumber[1]);
        if (itemName == 0) {
            itemName = missingName;
        }
        x3_njStringSetPosition(valueText, PANEL_LAYOUT_X(27) + 16.0f, PANEL_LAYOUT_Y(27) - 5.0f);
        x3_njStringSetTint(valueText, PANEL_COLOR(0x808080));
        x3_njStringSetLineText(valueText, itemName);
        x3_njStringDraw(valueText);

        if (compact == 0) {
            itemName = x3_itemNameByCategory(dropRecord->itemCategory[2] - 1, dropRecord->itemNumber[2]);
            if (itemName == 0) {
                itemName = missingName;
            }
            x3_njStringSetPosition(valueText, PANEL_LAYOUT_X(28) + 16.0f, PANEL_LAYOUT_Y(28) - 5.0f);
            x3_njStringSetTint(valueText, PANEL_COLOR(0x808080));
            x3_njStringSetLineText(valueText, itemName);
            x3_njStringDraw(valueText);
        }
    }

    x3_xglFontBindAtlas();
    x3_fontQueueColorState(PANEL_COLOR(0x545934));
    x3_xglFontDrawStringScaled(PANEL_TEXT_X(3), PANEL_TEXT_Y(3), x3_hudTextLookup(0), 13);
    if (compact == 0) {
        x3_xglFontDrawStringScaled(PANEL_TEXT_X(4), PANEL_TEXT_Y(4), x3_hudTextLookup(1), 13);
        x3_xglFontDrawStringScaled(PANEL_TEXT_X(5), PANEL_TEXT_Y(5), x3_hudTextLookup(2), 13);
    }
    x3_xglFontDrawStringScaled(PANEL_TEXT_X(6), PANEL_TEXT_Y_BELOW(6, lineOffset), x3_hudTextLookup(0x20), 13);
    x3_xglFontDrawStringScaled(PANEL_TEXT_X(7), PANEL_TEXT_Y_BELOW(7, lineOffset), x3_hudTextLookup(0x2B), 13);
    x3_xglFontDrawStringScaled(PANEL_TEXT_X(8), PANEL_TEXT_Y_BELOW(8, lineOffset), x3_hudTextLookup(0x21), 13);
    x3_xglFontDrawStringScaled(PANEL_TEXT_X(9), PANEL_TEXT_Y_BELOW(9, lineOffset), x3_hudTextLookup(0x22), 13);
    x3_xglFontDrawStringScaled(PANEL_TEXT_X(10), PANEL_TEXT_Y_BELOW(10, lineOffset), x3_hudTextLookup(0x23), 13);
    x3_xglFontDrawStringScaled(PANEL_TEXT_X(25), PANEL_TEXT_Y(25), x3_hudTextLookup(0x24), 13);
    x3_fontQueueColorState(PANEL_COLOR(0x562E2D));
    x3_xglFontDrawStringScaled(PANEL_TEXT_X(26), PANEL_TEXT_Y(26), x3_hudTextLookup(0x25), 13);
    x3_xglFontDrawStringScaled(PANEL_TEXT_X(27), PANEL_TEXT_Y(27), x3_hudTextLookup(0x26), 13);
    if (compact == 0) {
        x3_xglFontDrawStringScaled(PANEL_TEXT_X(28), PANEL_TEXT_Y(28), x3_hudTextLookup(0x27), 13);
    }

    x3_fontQueueColorState(PANEL_COLOR(0x545934));
    x3_xglFontDrawStringScaled(PANEL_TEXT_X_SHIFTED(3, x3_gAnalysisPanelLayout[4]), PANEL_TEXT_Y(3), ":", 13);
    if (compact == 0) {
        x3_xglFontDrawStringScaled(PANEL_TEXT_X_SHIFTED(4, x3_gAnalysisPanelLayout[4]), PANEL_TEXT_Y(4), ":", 13);
        x3_xglFontDrawStringScaled(PANEL_TEXT_X_SHIFTED(5, x3_gAnalysisPanelLayout[4]), PANEL_TEXT_Y(5), ":", 13);
    }
    x3_xglFontDrawStringScaled(PANEL_TEXT_X_SHIFTED(6, x3_gAnalysisPanelLayout[4]), PANEL_TEXT_Y_BELOW(6, lineOffset), ":",
                            13);
    x3_xglFontDrawStringScaled(PANEL_TEXT_X_SHIFTED(7, x3_gAnalysisPanelLayout[4]), PANEL_TEXT_Y_BELOW(7, lineOffset), ":",
                            13);
    x3_xglFontDrawStringScaled(PANEL_TEXT_X_SHIFTED(8, x3_gAnalysisPanelLayout[4]), PANEL_TEXT_Y_BELOW(8, lineOffset), ":",
                            13);
    x3_xglFontDrawStringScaled(PANEL_TEXT_X_SHIFTED(9, x3_gAnalysisPanelLayout[4]), PANEL_TEXT_Y_BELOW(9, lineOffset), ":",
                            13);
    x3_xglFontDrawStringScaled(PANEL_TEXT_X_SHIFTED(10, x3_gAnalysisPanelLayout[4]), PANEL_TEXT_Y_BELOW(10, lineOffset), ":",
                            13);
    x3_xglFontDrawStringScaled(PANEL_TEXT_X_SHIFTED(25, x3_gAnalysisPanelLayout[4]), PANEL_TEXT_Y(25), ":", 13);
    x3_xglFontDrawStringScaled(CELL_GS_X_SNAPPED((s32)(PANEL_LAYOUT_X(29) + x3_njStringLayoutAll(labelText) + 4.0f)),
                            PANEL_TEXT_Y_BELOW(29, 6), ":", 13);
    x3_xglFontDrawStringScaled(PANEL_TEXT_X_SHIFTED(31, x3_gAnalysisPanelLayout[4]), PANEL_TEXT_Y_BELOW(31, 6), ":", 13);

    x3_fontQueueColorState(PANEL_COLOR(0x808080));
    x3_xglFontSetDigitStep(10);
    x3_xglFontDrawDigits(PANEL_TEXT_X(12), PANEL_TEXT_Y(12), x3_gTargetPanel.gaugeA, 16);
    x3_xglFontQueueCursorSprite(PANEL_TEXT_X(13), PANEL_TEXT_Y(13), 16);
    x3_xglFontDrawUnsignedNumber(PANEL_TEXT_X(14), PANEL_TEXT_Y(14), x3_gTargetPanel.gaugeAMax, 16);
    if (compact == 0) {
        x3_xglFontDrawDigits(PANEL_TEXT_X(15), PANEL_TEXT_Y(15), x3_gTargetPanel.gaugeB, 16);
        x3_xglFontQueueCursorSprite(PANEL_TEXT_X(16), PANEL_TEXT_Y(16), 16);
        x3_xglFontDrawUnsignedNumber(PANEL_TEXT_X(17), PANEL_TEXT_Y(17), x3_gTargetPanel.gaugeBMax, 16);
        x3_xglFontDrawDigits(PANEL_TEXT_X(18), PANEL_TEXT_Y(18), x3_gTargetPanel.gaugeC, 16);
        x3_xglFontQueueCursorSprite(PANEL_TEXT_X(19), PANEL_TEXT_Y(19), 16);
        x3_xglFontDrawUnsignedNumber(PANEL_TEXT_X(20), PANEL_TEXT_Y(20), x3_gTargetPanel.gaugeCMax, 16);
    }
    if (modeIcon != 0) {
        x3_xglFontDrawStringScaled(PANEL_TEXT_X(21), PANEL_TEXT_Y_BELOW(21, lineOffset), modeIcon, 15);
    }
    if (markerIcon != 0) {
        x3_xglFontDrawStringScaled(PANEL_TEXT_X(14), PANEL_TEXT_Y_BELOW(21, lineOffset), markerIcon, 15);
    }
    if (dropRecord != 0) {
        x3_xglFontDrawUnsignedNumber(PANEL_TEXT_X(22), PANEL_TEXT_Y_BELOW(22, lineOffset), dropRecord->exp, 16);
        x3_xglFontDrawUnsignedNumber(PANEL_TEXT_X(23), PANEL_TEXT_Y_BELOW(23, lineOffset), dropRecord->skillPoints, 16);
        x3_xglFontDrawUnsignedNumber(PANEL_TEXT_X(24), PANEL_TEXT_Y_BELOW(24, lineOffset), dropRecord->money, 16);
    }

    x3_fontQueueColorState(PANEL_COLOR(0x808080));
    x3_njPlaneSetOffset(&arrows[0].plane, PANEL_LAYOUT_X(32) - 24.0f, PANEL_LAYOUT_Y(32) + 4.0f);
    x3_njPlaneSetOffset(&arrows[1].plane, PANEL_LAYOUT_X(33) - 24.0f, PANEL_LAYOUT_Y(32) + 4.0f);
    x3_njPlaneSetOffset(&arrows[2].plane, PANEL_LAYOUT_X(32) - 24.0f, PANEL_LAYOUT_Y(33) + 4.0f);
    x3_njPlaneSetOffset(&arrows[3].plane, PANEL_LAYOUT_X(33) - 24.0f, PANEL_LAYOUT_Y(33) + 4.0f);
    x3_njPlaneDrawGlyph(&arrows[0].plane, 0x79, 0);
    x3_njPlaneDrawGlyph(&arrows[1].plane, 0x78, 0);
    x3_njPlaneDrawGlyph(&arrows[2].plane, 0x76, 0);
    x3_njPlaneDrawGlyph(&arrows[3].plane, 0x77, 0);
    x3_xglFontDrawStringScaled(PANEL_TEXT_X_SHIFTED_INT(32, -8), PANEL_TEXT_Y_BELOW(32, 6), ":", 13);
    x3_xglFontDrawStringScaled(PANEL_TEXT_X_SHIFTED_INT(33, -8), PANEL_TEXT_Y_BELOW(32, 6), ":", 13);
    x3_xglFontDrawStringScaled(PANEL_TEXT_X_SHIFTED_INT(32, -8), PANEL_TEXT_Y_BELOW(33, 6), ":", 13);
    x3_xglFontDrawStringScaled(PANEL_TEXT_X_SHIFTED_INT(33, -8), PANEL_TEXT_Y_BELOW(33, 6), ":", 13);
    x3_targetIconRowSetIcons((struct TargetIconRow *)x3_gAnalysisPanelBlock->iconRow, x3_gTargetPanel.name);
    x3_targetIconRowDraw((struct TargetIconRow *)x3_gAnalysisPanelBlock->iconRow);
    x3_fontQueueColorState(savedStateMask);
    x3_xglFontSetDepthIndex(savedColorIndex);
}

extern u8 gPointerRingPieces[];
extern u8 gPointerRingModeBlocks[];

/* Resets the twelve ring pieces at gPointerRingPieces (origin 40, 40, tint and level 128) and sets the mode of the
 * planes at gPointerRingModeBlocks; the last block gets a zero offset and a cleared flag word. */
void x3_pointerRingInit(void) {
    HudPlane *planeRecord;
    u8 *base;
    s32 countdown;
    f32 zero;

    planeRecord = (HudPlane *)gPointerRingPieces;
    countdown = 0xB;
    do {
        x3_njPlaneInit(&planeRecord->plane);
        x3_njPlaneSetSize(&planeRecord->plane, 40.0f, 40.0f);
        countdown--;
        x3_njPlaneSetTint(&planeRecord->plane, 128.0f, 54.0f, 0.0f);
        x3_njPlaneSetLevel(&planeRecord->plane, 128.0f);
        planeRecord++;
    } while (countdown >= 0);

    base = gPointerRingModeBlocks;
    x3_njPlaneSetMode((NjPlane *)base, 4);
    x3_njPlaneSetMode((NjPlane *)(base + 0xC0), 8);
    x3_njPlaneSetMode((NjPlane *)(base + 0x180), 0xC);
    x3_njPlaneSetMode((NjPlane *)(base + 0x300), 4);
    x3_njPlaneSetMode((NjPlane *)(base + 0x3C0), 8);
    x3_njPlaneSetMode((NjPlane *)(base + 0x480), 0xC);
    x3_njPlaneSetMode((NjPlane *)(base + 0x600), 4);
    x3_njPlaneSetMode((NjPlane *)(base + 0x6C0), 8);
    x3_njPlaneSetMode((NjPlane *)(base + 0x780), 0xC);
    base -= 0xD0;
    zero = 0.0f;
    ((NjPlane *)base)->offset_y = zero;
    *(s32 *)(base + 0x994) = 0;
    ((NjPlane *)base)->offset_x = zero;
}

/* The pointer ring: its origin, twelve 40 x 40 pieces of 0xC0 bytes at +0x10, two rotation matrices and the angle,
 * and the active flag at +0x994 (set by pointerRingSetActive). */
typedef struct PointerRing {
    HudPoint origin; /* +0x00 */
    u8 unk_008[0x10 - 0x08];
    u8 planeRecords[12][0xC0]; /* +0x10: twelve sub-blocks, 0xC0 apart */
    f32 matrix[2][16]; /* +0x910: rotation matrices, rotated by the angle and by the angle plus a quarter turn */
    f32 angle;         /* +0x990: wrapped at a full turn */
    s32 active;        /* +0x994 */
    s32 unk_998[2];    /* +0x998 */
} PointerRing;

extern PointerRing x3_gPointerRingBlock[];

#define gPointerRing (x3_gPointerRingBlock[0])

/* Stores the centre of the pointer ring. */
void x3_pointerRingSetOrigin(PointerRingOrigin origin) {
    gPointerRing.origin.x = origin.x;
    gPointerRing.origin.y = origin.y;
}

typedef struct RingCorner {
    f32 xy[2];
    u8 unk_08[0x8];
} RingCorner;

typedef struct RingCornerQuad {
    RingCorner corner[4];
} RingCornerQuad;

void x3_xglVectorMulMat(RingCorner *destination, f32 *matrix, RingCorner *source);
void x3_xglMatrixUnit(f32 *matrix);
void x3_xglMatrixRotZ(f32 *destination, f32 *source, f32 angle);
void x3_njPlaneSetMatrix(void *plane, RingCornerQuad *quad);

/* Steps the pointer ring: advances the angle by 3 degrees (wrapped at a full turn), fills the twelve
 * corner quads, rotates the two groups of four by the ring matrices and moves them to the ring origin. The first
 * four pieces take the corner offset, the rest take their quads. */
void x3_pointerRingStep(void) {
    RingCornerQuad cornerQuads[12];
    RingCornerQuad *quadCursor;
    f32 angle;
    s32 i;

    angle = gPointerRing.angle + 0.05235988f;
    gPointerRing.angle = angle;
    if (6.2831855f < angle) {
        gPointerRing.angle = angle - 6.2831855f;
    }

    quadCursor = cornerQuads;
    for (i = 0; i < 3; i++) {
        quadCursor[0].corner[0].xy[0] = -39.5f;
        quadCursor[1].corner[0].xy[0] = -0.5f;
        quadCursor[0].corner[0].xy[1] = -39.5f;
        quadCursor[1].corner[0].xy[1] = -39.5f;
        quadCursor[0].corner[1].xy[0] = -39.5f;
        quadCursor[1].corner[1].xy[0] = -0.5f;
        quadCursor[0].corner[1].xy[1] = 0.5f;
        quadCursor[1].corner[1].xy[1] = 0.5f;
        quadCursor[0].corner[2].xy[0] = 0.5f;
        quadCursor[1].corner[2].xy[0] = 39.5f;
        quadCursor[0].corner[2].xy[1] = -39.5f;
        quadCursor[1].corner[2].xy[1] = -39.5f;
        quadCursor[0].corner[3].xy[0] = 0.5f;
        quadCursor[1].corner[3].xy[0] = 39.5f;
        quadCursor[0].corner[3].xy[1] = 0.5f;
        quadCursor[1].corner[3].xy[1] = 0.5f;
        quadCursor[2].corner[0].xy[0] = -39.5f;
        quadCursor[3].corner[0].xy[0] = -0.5f;
        quadCursor[2].corner[0].xy[1] = -0.5f;
        quadCursor[3].corner[0].xy[1] = -0.5f;
        quadCursor[2].corner[1].xy[0] = -39.5f;
        quadCursor[3].corner[1].xy[0] = -0.5f;
        quadCursor[2].corner[1].xy[1] = 39.5f;
        quadCursor[3].corner[1].xy[1] = 39.5f;
        quadCursor[2].corner[2].xy[0] = 0.5f;
        quadCursor[3].corner[2].xy[0] = 39.5f;
        quadCursor[2].corner[2].xy[1] = -0.5f;
        quadCursor[3].corner[2].xy[1] = -0.5f;
        quadCursor[2].corner[3].xy[0] = 0.5f;
        quadCursor[3].corner[3].xy[0] = 39.5f;
        quadCursor[2].corner[3].xy[1] = 39.5f;
        quadCursor[3].corner[3].xy[1] = 39.5f;
        quadCursor += 4;
    }

    x3_xglMatrixUnit(gPointerRing.matrix[0]);
    x3_xglMatrixUnit(gPointerRing.matrix[1]);
    x3_xglMatrixRotZ(gPointerRing.matrix[0], gPointerRing.matrix[0], gPointerRing.angle);
    x3_xglMatrixRotZ(gPointerRing.matrix[1], gPointerRing.matrix[1], gPointerRing.angle + 1.5707964f);

    for (i = 0; i < 4; i++) {
        x3_xglVectorMulMat(&cornerQuads[4 + i].corner[0], gPointerRing.matrix[0], &cornerQuads[4 + i].corner[0]);
        x3_xglVectorMulMat(&cornerQuads[4 + i].corner[1], gPointerRing.matrix[0], &cornerQuads[4 + i].corner[1]);
        x3_xglVectorMulMat(&cornerQuads[4 + i].corner[2], gPointerRing.matrix[0], &cornerQuads[4 + i].corner[2]);
        x3_xglVectorMulMat(&cornerQuads[4 + i].corner[3], gPointerRing.matrix[0], &cornerQuads[4 + i].corner[3]);
        cornerQuads[4 + i].corner[0].xy[0] += gPointerRing.origin.x;
        cornerQuads[4 + i].corner[0].xy[1] += gPointerRing.origin.y;
        cornerQuads[4 + i].corner[1].xy[0] += gPointerRing.origin.x;
        cornerQuads[4 + i].corner[1].xy[1] += gPointerRing.origin.y;
        cornerQuads[4 + i].corner[2].xy[0] += gPointerRing.origin.x;
        cornerQuads[4 + i].corner[2].xy[1] += gPointerRing.origin.y;
        cornerQuads[4 + i].corner[3].xy[0] += gPointerRing.origin.x;
        cornerQuads[4 + i].corner[3].xy[1] += gPointerRing.origin.y;
        x3_xglVectorMulMat(&cornerQuads[8 + i].corner[0], gPointerRing.matrix[1], &cornerQuads[8 + i].corner[0]);
        x3_xglVectorMulMat(&cornerQuads[8 + i].corner[1], gPointerRing.matrix[1], &cornerQuads[8 + i].corner[1]);
        x3_xglVectorMulMat(&cornerQuads[8 + i].corner[2], gPointerRing.matrix[1], &cornerQuads[8 + i].corner[2]);
        x3_xglVectorMulMat(&cornerQuads[8 + i].corner[3], gPointerRing.matrix[1], &cornerQuads[8 + i].corner[3]);
        cornerQuads[8 + i].corner[0].xy[0] += gPointerRing.origin.x;
        cornerQuads[8 + i].corner[0].xy[1] += gPointerRing.origin.y;
        cornerQuads[8 + i].corner[1].xy[0] += gPointerRing.origin.x;
        cornerQuads[8 + i].corner[1].xy[1] += gPointerRing.origin.y;
        cornerQuads[8 + i].corner[2].xy[0] += gPointerRing.origin.x;
        cornerQuads[8 + i].corner[2].xy[1] += gPointerRing.origin.y;
        cornerQuads[8 + i].corner[3].xy[0] += gPointerRing.origin.x;
        cornerQuads[8 + i].corner[3].xy[1] += gPointerRing.origin.y;
    }

    for (i = 0; i < 12; i++) {
        if (i < 4) {
            x3_njPlaneSetOffset((NjPlane *)gPointerRing.planeRecords[i],
                             gPointerRing.origin.x + cornerQuads[i].corner[0].xy[0],
                             gPointerRing.origin.y + cornerQuads[i].corner[0].xy[1]);
        } else {
            x3_njPlaneSetMatrix(gPointerRing.planeRecords[i], &cornerQuads[i]);
        }
    }
}

s32 x3_njPlaneDrawGlyph();
s32 x3_njPlaneDrawFontCellQuad();

/* Draws the pointer ring: when it is active, frees the font buffer and draws its twelve pieces (the first
 * four as glyph 0x25, the rest as font cell quads 0x26). */
void x3_pointerRingDraw(void) {
    if (gPointerRing.active == 0) {
        return;
    }
    x3_xglFontBindAtlas();
    x3_njPlaneDrawGlyph(gPointerRing.planeRecords[0], 0x25, 0);
    x3_njPlaneDrawGlyph(gPointerRing.planeRecords[1], 0x25, 0);
    x3_njPlaneDrawGlyph(gPointerRing.planeRecords[2], 0x25, 0);
    x3_njPlaneDrawGlyph(gPointerRing.planeRecords[3], 0x25, 0);
    x3_njPlaneDrawFontCellQuad(gPointerRing.planeRecords[4], 0x26, 0);
    x3_njPlaneDrawFontCellQuad(gPointerRing.planeRecords[5], 0x26, 0);
    x3_njPlaneDrawFontCellQuad(gPointerRing.planeRecords[6], 0x26, 0);
    x3_njPlaneDrawFontCellQuad(gPointerRing.planeRecords[7], 0x26, 0);
    x3_njPlaneDrawFontCellQuad(gPointerRing.planeRecords[8], 0x26, 0);
    x3_njPlaneDrawFontCellQuad(gPointerRing.planeRecords[9], 0x26, 0);
    x3_njPlaneDrawFontCellQuad(gPointerRing.planeRecords[10], 0x26, 0);
    x3_njPlaneDrawFontCellQuad(gPointerRing.planeRecords[11], 0x26, 0);
}

/* Turns the pointer ring on (1) or off (0). */
void x3_pointerRingSetActive(s32 active) {
    s32 activeValue;

    activeValue = active;
    gPointerRing.active = activeValue;
}

/* Resets an icon row: its five planes get mode 2 and a zero origin, the icon codes are cleared and the step is 24. */
s32 x3_targetIconRowInit(TargetIconRow *entry) {
    s32 planeIndex;

    for (planeIndex = 0; planeIndex < 5; planeIndex++) {
        x3_njPlaneInit(&entry->planes[planeIndex].plane);
        x3_njPlaneSetMode(&entry->planes[planeIndex].plane, 2);
    }
    {
        f32 zero = 0.0f;
        entry->y = zero;
        entry->x = zero;
    }
    memset(entry->name, 0, 5);
    entry->priority = 24;
}

/* Copies a point into destination. */
void x3_hudPointCopy(HudPoint *destination, HudPoint source) {
    destination->x = source.x;
    destination->y = source.y;
}

/* Stores the step between the icons of an icon row. */
void x3_targetIconRowSetStep(TargetIconRow *textString, s8 priority) {
    textString->priority = priority;
}

/* Stores the 16-bit level of an icon row. */
void x3_targetIconRowSetLevel(TargetIconRow *textString, s16 id) {
    textString->id = id;
}

/* Copies the five icon codes of an icon row from nameBytes. */
void x3_targetIconRowSetIcons(TargetIconRow *textString, u8 *nameBytes) {
    s32 charIndex;
    u8 *nameByte;
    u8 *namePos;

    namePos = textString->name;
    charIndex = 0;
    do {
        nameByte = nameBytes + charIndex;
        charIndex += 1;
        *namePos = *nameByte;
        namePos += 1;
    } while (charIndex < 5);
}

/* Draws the symbol of icon code glyph (0 to 4) into plane: codes 1 to 4 are glyphs 0x76 to 0x79 of
 * njPlaneDrawGlyph (the four reaction symbols); 0 and any other value draw nothing. The goto table is the matched form.
 */
void x3_targetIconDraw(s32 plane, s32 glyph) {
    switch (glyph) {
    case 0: goto drawNothing;
    case 1: goto glyphCell0;
    case 2: goto glyphCell1;
    case 3: goto glyphCell2;
    case 4: goto glyphCell3;
    default: goto drawNothing;
    }
glyphCell0:
    x3_njPlaneDrawGlyph(plane, 0x76, 0);
    return;
glyphCell1:
    x3_njPlaneDrawGlyph(plane, 0x77, 0);
    return;
glyphCell2:
    x3_njPlaneDrawGlyph(plane, 0x78, 0);
    return;
glyphCell3:
    x3_njPlaneDrawGlyph(plane, 0x79, 0);
drawNothing:;
}

void x3_fontDrawAtlasCell(s32 x, s32 y, s32 cell);
void x3_njPlaneSetTintWord(NjPlane *plane, u64 colour);

/* Draws an icon row: a transform plane takes the row colour, five boxes are placed at the row origin one step apart
 * and show their icon symbol, then the atlas cells under the boxes are queued. */
void x3_targetIconRowDraw(TargetIconRow *entry) {
    HudPlane transform;
    NjPlane *plane;
    s32 index;
    s32 level;
    f32 offsetX;
    f32 offsetY;

    x3_njPlaneInit(&transform.plane);
    x3_njPlaneSetMode(&transform.plane, 2);
    x3_njPlaneSetTintWord(&transform.plane, PANEL_COLOR(0x808080));
    for (index = 0; index < 5; index++) {
        plane = &entry->planes[index].plane;
        level = entry->id;
        if (level >= 0x41) {
            level = 0x40;
        }
        x3_njPlaneSetOffset(plane, entry->x + (f32)(entry->priority * index), entry->y);
        x3_njPlaneSetLevel(plane, (f32)level);
        x3_njPlaneDrawGlyph(plane, 0x7A, 0);
        offsetX = plane->offset_x + 2.0f;
        offsetY = plane->offset_y + 21.0f;
        x3_njPlaneSetOffset(&transform.plane, offsetX, offsetY);
        x3_targetIconDraw((s32)&transform.plane, (s8)entry->name[index]);
    }
    x3_fontQueueColorState(PANEL_COLOR(0x808080));
    x3_fontDrawAtlasCell((((s32)entry->planes[0].plane.offset_x << 4) + 0x70B8) & 0xFFF8,
                      (((s32)entry->planes[0].plane.offset_y << 4) + 0x7248) & 0xFFF8, 0);
    x3_fontDrawAtlasCell((((s32)entry->planes[1].plane.offset_x << 4) + 0x7098) & 0xFFF8,
                      (((s32)entry->planes[1].plane.offset_y << 4) + 0x7248) & 0xFFF8, 1);
    x3_fontDrawAtlasCell((((s32)entry->planes[2].plane.offset_x << 4) + 0x70A8) & 0xFFF8,
                      (((s32)entry->planes[2].plane.offset_y << 4) + 0x7248) & 0xFFF8, 2);
    x3_fontDrawAtlasCell((((s32)entry->planes[3].plane.offset_x << 4) + 0x70A8) & 0xFFF8,
                      (((s32)entry->planes[3].plane.offset_y << 4) + 0x7248) & 0xFFF8, 3);
    x3_fontDrawAtlasCell((((s32)entry->planes[4].plane.offset_x << 4) + 0x70A8) & 0xFFF8,
                      (((s32)entry->planes[4].plane.offset_y << 4) + 0x7248) & 0xFFF8, 4);
}

PointerRing x3_gPointerRingBlock[1];
BattleMessage x3_gBattleMessageBytes[1];
u32 x3_gBannerStateArea[9];

u8 x3_gBannerIcon;
u8 x3_gBannerPhaseBytes[11];

s32 x3_gBattleMessageHeaderBytes[1] = {0x000F0F12};

s32 x3_gBattleMessagePrefixBytes[1] = {0x00000319};

f32 x3_gAnalysisPanelLayout[72] = {0.0f,   101.0f, 12.0f,  7.0f,   44.0f,  0.0f,   12.0f,  36.0f,  12.0f,  53.0f,  12.0f,
                                70.0f,  12.0f,  77.0f,  12.0f,  98.0f,  12.0f,  119.0f, 12.0f,  136.0f, 12.0f,  153.0f,
                                67.0f,  92.0f,  131.0f, 33.0f,  131.0f, 33.0f,  142.0f, 33.0f,  131.0f, 50.0f,  131.0f,
                                50.0f,  142.0f, 50.0f,  131.0f, 67.0f,  131.0f, 67.0f,  142.0f, 67.0f,  67.0f,  77.0f,
                                67.0f,  116.0f, 67.0f,  133.0f, 67.0f,  150.0f, 319.0f, 16.0f,  335.0f, 36.0f,  335.0f,
                                56.0f,  335.0f, 76.0f,  320.0f, 109.0f, 335.0f, 133.0f, 320.0f, 215.0f, 355.0f, 176.0f,
                                431.0f, 195.0f, 370.0f, 215.0f, 0.0f,   0.0f};

TargetPanel x3_gAnalysisPanelBlock[1];

/* .bss, autobss: the uninitialized data of this file, in address order. */
