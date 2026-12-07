#ifndef INCLUDE_MAIN_TEXTPACKETLIST_H
#define INCLUDE_MAIN_TEXTPACKETLIST_H

/* One tag met while a text step revealed its text (textScanTags of textPacketWrite.c): kind 1 a keyword label <k...>,
 * kind 2 a button tag with its button number 0 to 7, kind 0 the end of the list. textPosition points at the tag in the
 * text. The original kept the position as a 32-bit address. */
typedef struct TextPacketEntry {
    signed char packetKind;
    signed char buttonNumber;
    const char *textPosition;
} TextPacketEntry;

#endif /* INCLUDE_MAIN_TEXTPACKETLIST_H */
