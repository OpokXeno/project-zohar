/* header_harvest: hand-maintained (its types and prototypes are written by hand; the harvest would drop them). */
#ifndef INCLUDE_OV04_TEXT_UTIL_H
#define INCLUDE_OV04_TEXT_UTIL_H

#include "ov04/board.h"

/* Functions of ov04/text_util.c that other OV04 files call. */
s16 x3_textFindString(const char *text, const char *pattern);
s16 x3_textFindSkippingAscii(const unsigned char *text, const unsigned char *pattern, s16 *last);
void x3_textInsert(char *text, const char *insert, short position, short count);
int x3_textIsNoLineStartChar(const unsigned char *character);

void x3_soundDefaultSlotReset(void);
void x3_musicPlay(s16 music);
s16 x3_textFindChar(const unsigned char *text, const unsigned char *character);
void x3_textCopyRange(unsigned char *destination, const unsigned char *source, s16 first, s16 last);

#endif
