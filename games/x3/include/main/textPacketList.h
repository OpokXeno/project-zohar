#ifndef INCLUDE_MAIN_TEXTPACKETLIST_H
#define INCLUDE_MAIN_TEXTPACKETLIST_H

typedef int s32;

typedef struct TextPacketEntry {
    s8 packetKind;
    s8 tagKind;
    u8 unk_02[2];
    s32 textCursor;
} TextPacketEntry;

#endif /* INCLUDE_MAIN_TEXTPACKETLIST_H */
