#ifndef INCLUDE_MAIN_TEXTPACKETWRITE_H
#define INCLUDE_MAIN_TEXTPACKETWRITE_H

#include "main/textPacketList.h"
#include "main/textStep.h"
#include "main/messageControl.h" /* WindowParams */

/* The list of tags met while a text step reveals its text (textScanTags), read by textPacketListProcess. The original
 * kept it at a fixed place of the scratchpad. */
#define TEXT_PACKET_LIST_ENTRIES 512
TextPacketEntry *x3_textPacketListArea(void);

void x3_textSetBalloonMode(s8 balloonMode);
void x3_textSetInactiveTint(s8 inactive);
void x3_textDrawPacket(char *packetOut, const char *textCursor, const char *textEnd, const char *window);
void x3_textCopyMarked(char *packetOut, const char *textBegin, const char *textEnd, const char *marker);
char *x3_textSkipBracketGroup(char *text);
char *x3_textSkipNewlines(char *text, s8 newlineCount);
int x3_textCountNewlines(const char *text);
int x3_textCopyKTag(char *tagBodyOut, const char *tagSource);
void x3_textAgeWindow(TextReveal *window);
void x3_packetBufferSetCurrent(TextPacketEntry *writeCursor);
char *x3_packetSpanUpdate(char *position, char *textEnd, TextReveal *window, s32 advance);
char *x3_textSkipTag(char *text);
s32 x3_textIsNewlineEscape(const char *text);
char *x3_packetSlotAfterHeader(char *text);
char *x3_textFindCloseAngle(char *text);
char *x3_textFindCloseBracket(char *text);

#endif /* INCLUDE_MAIN_TEXTPACKETWRITE_H */
