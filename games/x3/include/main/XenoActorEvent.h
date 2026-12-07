/* header_harvest: hand-maintained (XenoActorEvent.c / XenoActorEvent_Effect.c split 2026-12-04). */
#ifndef INCLUDE_MAIN_XENOACTOREVENT_H
#define INCLUDE_MAIN_XENOACTOREVENT_H

#include "main/xenoActor.h"

/* Cluster header of the current event record (the count at +0x50, named actorCount, counts the wind records). */
typedef struct XenoActorTable {
    u8 unk_00[0x50];
    u32 windCount;
} XenoActorTable;

typedef struct XenoActorRefA {
    u8 unk_00[0x30];
    s32 id;
} XenoActorRefA;

typedef struct XenoActorRefB {
    u8 unk_00[0x24];
    s32 id;
    s32 kind;
} XenoActorRefB;

typedef struct XenoCdActorSlot {
    u8 unk_000[0x640];
    XenoActorRefA *refA;
    XenoActorRefB *refB;
} XenoCdActorSlot;

/* The event descriptor (sXevDesc in the asserts of the event player), held in gXevDesc.
 * The path buffers at +0x1810 are gXenoActorBufferA/B/C; +0x3F4C is the mode word and +0x3F50 the frame status word. */
extern unsigned char x3_gXevDesc[];

typedef struct XevDesc {
    u8 unk_0000[0x1850];
    u8 cachedFilePath[0x84];
    XenoActorTable *currentActorRecord;
    u8 unk_18D8[0x2648];
    s32 unk_3F20;
    u8 unk_3F24[0xC];
    s32 unk_3F30;
    u8 unk_3F34[0x4];
    s32 unk_3F38;
    u8 unk_3F3C[0x21C];
    s32 cachedFileSize;
} XevDesc;

/* A view of gXevDesc as the event descriptor XevDesc. */
#define gEventDesc (*(XevDesc *)x3_gXevDesc)

#endif
