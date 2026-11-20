#ifndef INCLUDE_MAIN_MSG_TEXT_DRAW_H
#define INCLUDE_MAIN_MSG_TEXT_DRAW_H

/* Functions of src/main/msg_text_draw.c that other files call. */

#include "main/msg_slot_core.h"

#include "main/xgl_font.h"

/*
 * SDK string functions the sell/talk text builders call; no TU of the recovered code defines them.
 * (The libgcc soft-float helpers are emitted by the compiler from plain arithmetic and are not declared.)
 */
char *strcat(char *dst,
             const char *src); /* appends src to dst (strcat); callers use the result only in formatAcquiredText */
char *strncat(char *dst, const char *src, int count); /* appends at most count characters of src (strncat) */

int x2_talkBoxContentX(MsgSlot *box);
int x2_talkBoxContentY(MsgSlot *box);
void x2_drawAcquiredText(MsgSlot *block);
void x2_drawShadowedText(int x, int y, int z, unsigned int *text);
int x2_sellCountFilledSlots(int *words);
void x2_flushFontBatch(void);
int x2_textSlotFirstRowY(const MsgSlot *slot);
void x2_fontPrintIntRow(int x, int y, int color, char *fmt, int *values);
/* xglFontPrintExtFunc callback: sets the SCISSOR_1 rows of the talk box; the box argument 1 means the full screen. */
void x2_talkBoxScissorCallback(FontDrawCursor *cursor, void *argument);

int x2_textLineCount(MsgSlot *entry);
const char *x2_textSkipLines(const char *text, int lines);
int x2_textCountLinesBefore(const char *text, const char *end);
void x2_textBoxMeasure(int *width, int *height, const char *text, int *font, const char *end);
const char *x2_textSkipBracketTag(const char *text);
const char *x2_textTagBody(const char *text);
int x2_textMaxLineWidth(MsgSlot *entry);
int x2_textCountLinesOf(const char *text);
int x2_sellCountFilled(int *words, int count);
int x2_decimalDigitAt(x2_s64 value, int pos);
void x2_timecodeDrawContents(MsgSlot *box);
void x2_drawSellPanel(MsgSlot *widget);
void x2_msgWindowDrawLineList(MsgSlot *box);
int x2_acquiredTextWidth(char *name_text, int count);

/* Frame remainder (30 per second) to hundredths of a second, as double: the original multiplies by 3.333. */
#define HUNDREDTHS_PER_FRAME 3.333

#endif /* INCLUDE_MAIN_MSG_TEXT_DRAW_H */
