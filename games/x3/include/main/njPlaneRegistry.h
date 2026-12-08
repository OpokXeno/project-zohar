#ifndef INCLUDE_MAIN_NJPLANEREGISTRY_H
#define INCLUDE_MAIN_NJPLANEREGISTRY_H

#include "main/njPlane.h"
#include "main/njString.h"
#include "main/selectPanel.h"
#include "main/sheetFrame.h"

/* The nj plane registry of the battle HUD: one block of storage that the HUD scene files look at through several
 * views. Every view starts with NjPlaneRegistryHead, the part that holds planes, strings and entries. The strings are
 * records with real pointers and are larger than the original's 0x100 bytes, so everything after the head lies
 * further on than the offsets of the original (which are written below as OLD+). A view adds its own members after the
 * head and counts its offsets from sizeof(NjPlaneRegistryHead), where the original counted from 0x10FF0. */

/* One entry of the registry list: the text it shows, the help text of its pick and its state words. */
typedef struct NjPlaneEntry {
    const char *text;
    const char *pick;
    s32 value;
    s32 value2;
    s32 flag;
    s32 entryIndex; /* the number the entry was added with, the value a pick returns */
} NjPlaneEntry;

/* The head of every view of the registry. */
typedef struct NjPlaneRegistryHead {
    f32 headerX;         /* OLD+0x00 */
    f32 headerY;         /* OLD+0x04 */
    u8 unk_08[8];
    f32 originX;         /* OLD+0x10 */
    f32 originY;         /* OLD+0x14 */
    const char *headerText[2]; /* OLD+0x18: the two heading texts of the list (the scene links) */
    u8 unk_28[8];
    DrawPlaneSlot planeSlots[5]; /* OLD+0x30 */
    NjString text[2][0x80];            /* OLD+0x3F0 */
    NjPlaneEntry entries[0x80];        /* OLD+0x103F0 */
} NjPlaneRegistryHead;

/* 0x1C-byte gauge bar: position, length, filled length (fill), inner length (length - 2), opacity and palette (1 HP, 2
 * EP, 3 break). DrawObject embeds three of them (leftEntry, middleEntry, rightEntry). */
typedef struct DrawEntry {
    s32 x;           /* 0x00 */
    s32 y;           /* 0x04 */
    s32 length;      /* 0x08 */
    f32 fill;        /* 0x0C */
    f32 innerLength; /* 0x10 */
    f32 alpha;       /* 0x14 */
    s8 palette;      /* 0x18 */
    u8 unk_19[0x3];
} DrawEntry;

/* A line of the reserve member panel: position, name string, name text, three bars (break, HP, EP) and the HP, EP and
 * break values with their maxima. */
typedef struct DrawObject {
    f32 posX; /* 0x000 */
    f32 posY; /* 0x004 */
    u8 unk_08[0x8];
    NjString stringHeader; /* 0x010 */
    const char *nameText;
    DrawEntry leftEntry;
    DrawEntry middleEntry;
    DrawEntry rightEntry;
    s32 hp;
    s32 maxHp;
    s32 ep;
    s32 maxEp;
    s32 breakValue;
    s32 maxBreak;
    s32 unmodeled_180;
    u8 unmodeled_184[0xC];
} DrawObject;

/* The registry as the E.S. choice panel sees it: the panel position, the bound entry, its two selectors and the active
 * count. The pointer is wider than the original's word, so the selectors lie 4 bytes further on and the unused bytes
 * after them are fewer. */
typedef struct EsChoiceRegistryTail {
    f32 offset_x;                      /* OLD+0x11670 */
    f32 offset_y;                      /* OLD+0x11674 */
    EsChoiceEntry *currentSelectEntry; /* OLD+0x11678 */
    s32 currentFirstSelector;
    s32 currentSecondSelector;
    u8 unk_pad[8];
    s32 activeSelectCount; /* OLD+0x11690 */
    s32 selectedEntry;     /* OLD+0x11694 */
} EsChoiceRegistryTail;

/* The state of the command list in mode B, over the bytes the E.S. choice panel keeps its tail in: the panel position
 * is not read in mode B, the value table of mode 10 is the choice entry of the E.S. choice panel and the step counters
 * are its two selectors and the words after them. */
typedef struct CommandListBState {
    f32 offsetX;                /* OLD+0x11670 */
    f32 offsetY;                /* OLD+0x11674 */
    EsChoiceEntry *valueTable;  /* OLD+0x11678 */
    s32 stepCounts[4];          /* OLD+0x1167C */
    s32 packEntryCount;         /* OLD+0x11690 */
    s32 selectedEntry;          /* OLD+0x11694 */
    s32 scrollBase;             /* OLD+0x11698 */
    s32 selectedRow;            /* OLD+0x1169C */
    s32 layoutMode;             /* OLD+0x116A0 */
    s32 enabled;                /* OLD+0x116A4 */
} CommandListBState;

/* The whole registry. The reserve member panel and the E.S. choice panel keep their state in it, the choice panel
 * sharing the bytes from OLD+0x11670 with the state of the other panels (the raw bytes). */
typedef struct NjPlaneRegistryStorage {
    NjPlaneRegistryHead head;
    TiFrameSheet sheetBox; /* OLD+0x10FF0: the sheet the mode B list draws in modes 2 to 4 */
    f32 reserveOffsetX; /* OLD+0x11010 */
    f32 reserveOffsetY; /* OLD+0x11014 */
    u8 unk_11018[0x8];
    DrawObject drawObjects[4]; /* OLD+0x11020 */
    s32 drawObjectActive[4];   /* OLD+0x11660 */
    union {
        EsChoiceRegistryTail esChoice; /* OLD+0x11670 */
        CommandListBState modeB;
        u8 raw[0x100];
    } modeState;
} NjPlaneRegistryStorage;

extern NjPlaneRegistryStorage x3_gNjPlaneRegistryStorage;

#endif /* INCLUDE_MAIN_NJPLANEREGISTRY_H */
