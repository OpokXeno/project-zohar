/* header_harvest: hand-maintained (owner header of main/tu185; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_MAIN_PAGEDTABLE_H
#define INCLUDE_MAIN_PAGEDTABLE_H

/* Types owned by main/tu185 and shared with other TUs: PagedTable, the menu list record of the pagedTable* API. */

#include "shared.h"

/* One entry key of a PagedTable: the low bits are the key the entry was appended with (bits 0..2 its kind, 1 = the
   entry pointer is text); the flag bits are set per entry. */
#define PAGED_TABLE_KEY_KIND_MASK 0x7
#define PAGED_TABLE_KEY_DISABLED 0x100     /* a greyed entry (tu177's equip menu sets it) */
#define PAGED_TABLE_KEY_RULE 0x200         /* an extra gap follows the entry */
#define PAGED_TABLE_KEY_HIDDEN 0x400       /* neither frame nor text is drawn */
#define PAGED_TABLE_KEY_DIMMED 0x800       /* drawn in the disabled colours */
#define PAGED_TABLE_KEY_FIXED_FRAME 0x8000 /* the frame ignores the fade level */
/* The entry slots are pointer sized. A slot holds either a pointer (text entries) or a small number (an item id, a
   roster index). These two carry a number through a slot without a cast the 64-bit build rejects. */
#ifndef PAGED_TABLE_VALUE
#define PAGED_TABLE_VALUE(number) ((void *)(intptr_t)(number))
#define PAGED_TABLE_INT(entry) ((s32)(intptr_t)(entry))
#endif
typedef struct PagedTableKey {
    u16 flags;
} PagedTableKey;

/* PagedTable.flags: the cursor entry fades out like the others instead of pulsing. */
#define PAGED_TABLE_CURSOR_UNLIT 0x1

/* 0x3C-byte paged menu list: entry pointers, 16-bit keys, slot and flag bytes, the cursor and the page layout. */
typedef struct PagedTable {
    u16 cursor;           /* 0x00 */
    u16 filledEntryCount; /* 0x02 */
    u16 pageSize;         /* 0x04 */
    u16 navOptions;   /* 0x06: navigation options (bit flags: 0x1 clamp, 0x4, 0x8, 0x10, 0x20, 0x40, 0x80, 0x100 select
                         the pad handling), not a size */
    s32 textBox[4];   /* 0x08: x, y, width and height of the text box (pagedTableSetTextBox) */
    s32 headerSize;   /* 0x18 */
    s32 headerOffset; /* 0x1C */
    s32 flags;        /* 0x20: PAGED_TABLE_CURSOR_UNLIT, 0x02 indices not page-relative, 0x10 wave phase held at 0 */
    void **entryPointers;     /* 0x24 */
    PagedTableKey *entryKeys; /* 0x28 */
    s8 *entrySlotBytes;       /* 0x2C */
    s8 *entryFlags;           /* 0x30 */
    u16 capacity;             /* 0x34 */
    u16 firstVisible;         /* 0x36: first visible entry of the page */
    float wavePhase;          /* 0x38 */
} PagedTable;

void x3_pagedTableResetCounters(PagedTable *pagedTable);
void x3_pagedTableSetLayout(PagedTable *pagedTable, s32 cursor, s32 filledEntryCount, s32 pageSize, s32 altPageSize);
void x3_pagedTableClampFilledCount(PagedTable *pagedTable, s32 count);
void x3_pagedTableIncrementCount(PagedTable *pagedTable);
void x3_pagedTableSetCursor(PagedTable *pagedTable, s32 cursor);
u16 x3_pagedTableGetPageLength(PagedTable *pagedTable);
u32 x3_pagedTableGetPageIndex(PagedTable *pagedTable);
u32 x3_pagedTableGetPageStart(PagedTable *pagedTable);
u32 x3_pagedTableGetPageOffset(PagedTable *pagedTable);
s32 x3_pagedTableGetPageCount(PagedTable *pagedTable);
s32 x3_pagedTableUpdateCursorFromStatus(PagedTable *pagedTable, s32 *statusOut);
void *x3_pagedTablePoolAlloc(s32 poolBytes);
void x3_pagedTablePoolResetCounter(void);
void x3_pagedTablePoolInit(void);
s32 x3_pagedTablePoolShutdown(void);
void x3_pagedTableInit(PagedTable *pagedTable, s32 capacity);
s32 x3_pagedTableGetPageRelativeIndex(PagedTable *pagedTable, s32 entryIndex);
void x3_pagedTableSetPageSizes(PagedTable *pagedTable, s32 pageSize, s32 altPageSize);
void x3_pagedTableAppend(PagedTable *pagedTable, void *appendedPointer, s32 entryKey);
void x3_pagedTableSetEntry(PagedTable *pagedTable, s32 entryIndex, void *entryPointer, s32 entryKey);
void x3_pagedTableSetTextBox(PagedTable *pagedTable, u8 alignment, s32 width, s32 pageRows);
void x3_pagedTableSetCount(PagedTable *pagedTable, s32 filledEntryCount);
u16 x3_pagedTableSeek(PagedTable *pagedTable, s32 cursor);
void x3_pagedTableMoveCursor(PagedTable *pagedTable, s32 delta);
void x3_pagedTableStepCursorUnmasked(PagedTable *pagedTable, s32 delta, s32 mask);
void x3_pagedTableUpdatePending(PagedTable *pagedTable);
void x3_pagedTableAnimateSlots(PagedTable *pagedTable);
void x3_pagedTableSetSlotByte(PagedTable *pagedTable, s32 entryIndex, s32 slotByte);
s32 x3_pagedTableUpdate(PagedTable *pagedTable, s32 *statusOut);
void *x3_pagedTableGetEntryAt(PagedTable *pagedTable, s32 entryIndex);
void *x3_pagedTableGetCurrentEntry(PagedTable *pagedTable);
u16 x3_pagedTableGetKeyAt(PagedTable *pagedTable, s32 entryIndex);
u8 x3_pagedTableGetSlotByte(PagedTable *pagedTable, s32 entryIndex);
u8 x3_pagedTableGetFlagByte(PagedTable *pagedTable, s32 entryIndex);
s32 x3_pagedTableGetStatus(PagedTable *pagedTable);
s32 x3_sbNativePartyInit(void);

#endif /* INCLUDE_MAIN_PAGEDTABLE_H */
