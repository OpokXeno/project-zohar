/* header_harvest: hand-maintained (its types and prototypes are written by hand; the harvest would drop them). */
#ifndef INCLUDE_OV04_PASSWORD_H
#define INCLUDE_OV04_PASSWORD_H

#include "ov04/board.h"

/* Functions of ov04/password.c that other OV04 files call. */
void x3_boardPasswordTextBuild(s16 boardIndex, char *text);
extern char *x3_gPasswordTextBuffer;
extern s16 x3_gLastPasswordSize;
extern unsigned char *x3_gPasswordData; /* the encoded board: a stream of 2 to 12-bit fields */
extern unsigned char *x3_gPasswordText; /* the password being checked */
extern char x3_gPasswordWrongText[];    /* the line whose check character does not fit, empty when none */
extern char x3_gPasswordWrongCheck[];   /* the check characters, set with gPasswordWrongText */

void x3_textFormatWrapped(unsigned char *source, char *dest);
s16 x3_boardPasswordEncode(s16 boardIndex, unsigned char *data);
void x3_boardPasswordToText(unsigned char *data, s16 count, unsigned char *text);
void x3_bitStreamWrite(s32 value, s16 bitCount, unsigned char *buffer, s16 *bitOffset);
s32 x3_boardPasswordFromText(unsigned char *text, unsigned char *data);
void x3_boardPasswordDecode(unsigned char *data, s16 boardIndex);
s32 x3_bitStreamRead(s16 bitCount, unsigned char *buffer, s16 *bitOffset);
s32 x3_boardCoordAdvance(s16 *group, s16 *row, s16 *column, s16 count);
s16 x3_textCountLineStartChars(char *text);

#endif
