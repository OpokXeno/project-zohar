#include "common.h"
#include "main/partyRoster.h"
#include "main/padStatus.h"
#include "main/fontWidth.h"
#include "main/pagedTable.h"
#include "main/memPool.h"
#include "main/sound_driver.h"

/* PagedTable flags (header comment): indices are not page-relative; the wave phase is held at 0. */
#define PAGED_TABLE_FLAG_INDEX_UNPAGED 0x02
#define PAGED_TABLE_FLAG_WAVE_HELD 0x10

/* Clears the cursor, the filled entry count, the page size and the navigation options. */
void x3_pagedTableResetCounters(PagedTable *pagedTable) {
    pagedTable->cursor = 0;
    pagedTable->filledEntryCount = 0;
    pagedTable->pageSize = 0;
    pagedTable->navOptions = 0;
}

/* Sets the page size and the navigation options (altPageSize field: bit 0 clamps the cursor, 0x8, 0x10, 0x20, 0x40,
 * 0x80, 0x100 select the pad handling); a zero cursor and count reset the table, otherwise the count is clamped and the
 * cursor is set from it. */
void x3_pagedTableSetLayout(PagedTable *pagedTable, s32 cursor, s32 filledEntryCount, s32 pageSize, s32 navOptions) {
    pagedTable->pageSize = pageSize;
    pagedTable->navOptions = navOptions;
    if ((cursor == 0) && (filledEntryCount == 0)) {
        pagedTable->cursor = 0;
        pagedTable->filledEntryCount = 0;
        return;
    }
    x3_pagedTableClampFilledCount(pagedTable, filledEntryCount);
    x3_pagedTableSetCursor(pagedTable, cursor);
}

/* Clamps the filled entry count to 0..0xFFFF and pulls the cursor back inside it. */
void x3_pagedTableClampFilledCount(PagedTable *pagedTable, s32 requestedCount) {
    if (requestedCount < 0) {
        requestedCount = 0;
    } else if (requestedCount > 0xFFFF) {
        requestedCount = 0xFFFF;
    }
    pagedTable->filledEntryCount = requestedCount;
    if (pagedTable->cursor >= (u16)requestedCount) {
        pagedTable->cursor = (u16)requestedCount - 1;
    }
}

/* Adds one to the filled entry count, unless it is already 0xFFFF. */
void x3_pagedTableIncrementCount(PagedTable *pagedTable) {
    s32 filledCount;

    filledCount = pagedTable->filledEntryCount;
    if (filledCount <= 0xFFFEU) {
        pagedTable->filledEntryCount = filledCount + 1;
    }
}

/* Stores a new cursor clamped to the filled entries (0 .. filled - 1). */
void x3_pagedTableSetCursor(PagedTable *pagedTable, s32 cursor) {
    s32 filledCount;

    filledCount = pagedTable->filledEntryCount;
    if (cursor >= filledCount) {
        cursor = filledCount - 1;
    }
    if (cursor < 0) {
        cursor = 0;
    }
    pagedTable->cursor = cursor;
}

/* Returns the page size, or the filled entry count when the table has no page size. */
u16 x3_pagedTableGetPageLength(PagedTable *pagedTable) {
    s32 pageLength;

    pageLength = pagedTable->pageSize;
    if (pageLength == 0) {
        pageLength = pagedTable->filledEntryCount;
    }
    return pageLength;
}

/* Returns the cursor's page index (cursor / pageSize), or 0 when there is no page size. */
u32 x3_pagedTableGetPageIndex(PagedTable *pagedTable) {
    if (pagedTable->pageSize != 0) {
        return (u32)pagedTable->cursor / (u32)pagedTable->pageSize;
    }
    return 0;
}

/* Returns the first entry index of the cursor's page (page index * pageSize), or 0 without a page size. */
u32 x3_pagedTableGetPageStart(PagedTable *pagedTable) {
    if (pagedTable->pageSize != 0) {
        return x3_pagedTableGetPageIndex(pagedTable) * pagedTable->pageSize;
    }
    return 0;
}

u32 x3_pagedTableGetPageOffset(PagedTable *pagedTable) {
    if (pagedTable->pageSize != 0) {
        return pagedTable->cursor % pagedTable->pageSize;
    }
    return pagedTable->cursor;
}

/* Returns the number of pages (filled entries rounded up to whole pages), or 1 without a page size. */
s32 x3_pagedTableGetPageCount(PagedTable *pagedTable) {
    if (pagedTable->pageSize != 0) {
        return ((pagedTable->filledEntryCount - 1) / pagedTable->pageSize) + 1;
    }
    return 1;
}

s32 x3_menuPadConfirmPressed(void);
s32 x3_menuPadCancelPressed(void);

/*
 * Applies the navigation bits of the status header to the cursor and returns the status bits.
 * *navStatus is cursor + 1 for mode 20, ~cursor for mode 40, 0 otherwise.
 */
s32 x3_pagedTableUpdateCursorFromStatus(PagedTable *pagedTable, s32 *navStatus) {
    s32 statusBits = 0;
    s32 maskLow;
    s32 maskHigh;
    s32 pageLength;
    s32 pageFirstEntry;
    s32 pageLastEntry;
    s32 altWrapAllowed;
    s32 navOptionBits;
    s32 pageSteps;
    s32 headerBitsA;
    s32 headerBitsB;

    navOptionBits = pagedTable->navOptions;
    altWrapAllowed = (navOptionBits ^ 1) & 1;
    pageLength = x3_pagedTableGetPageLength(pagedTable);
    if (((pagedTable->navOptions & 0x40) == 0) && (pagedTable->filledEntryCount != 0)) {
        if ((pagedTable->navOptions & 8) != 0) {
            maskLow = 0x8000;
            maskHigh = 0x2000;
        } else {
            maskLow = 0x1000;
            maskHigh = 0x4000;
        }
        headerBitsA = 0;
        headerBitsB = 0;
        if ((pagedTable->navOptions & 0x10) != 0) {
            if ((pagedTable->navOptions & 8) != 0) {
                /* kept: the s32 locals widen the halfword before the mask; they decide the emitted order. */
                s32 repeatedHalfA;
                s32 repeatedHalfB;
                repeatedHalfA = x3_menuPadStatusGet()->repeated;
                headerBitsA = repeatedHalfA & 0x1000;
                repeatedHalfB = x3_menuPadStatusGet()->repeated;
                headerBitsB = repeatedHalfB & 0x4000;
            } else {
                s32 repeatedHalfA;
                s32 repeatedHalfB;
                repeatedHalfA = x3_menuPadStatusGet()->repeated;
                headerBitsA = repeatedHalfA & 0x8000;
                repeatedHalfB = x3_menuPadStatusGet()->repeated;
                headerBitsB = repeatedHalfB & 0x2000;
            }
        }
        if ((pagedTable->navOptions & 0x20) != 0) {
            headerBitsA |= x3_menuPadStatusGet()->stickRepeated & 0x90;
            headerBitsB |= x3_menuPadStatusGet()->stickRepeated & 0x60;
        }
        if (pageLength >= pagedTable->filledEntryCount) {
            headerBitsA = 0;
            headerBitsB = 0;
        }
        if ((pagedTable->navOptions & 4) != 0) {
            pageFirstEntry = x3_pagedTableGetPageStart(pagedTable);
            pageLastEntry = pageFirstEntry + x3_pagedTableGetPageLength(pagedTable) - 1;
            if (pageLastEntry >= pagedTable->filledEntryCount) {
                pageLastEntry = pagedTable->filledEntryCount - 1;
            }
            if ((x3_menuPadStatusGet()->repeated & maskLow) != 0 && pageFirstEntry < pagedTable->cursor) {
                pagedTable->cursor = pagedTable->cursor - 1;
                statusBits = 1;
            } else if ((x3_menuPadStatusGet()->pressed & maskLow) != 0) {
                pagedTable->cursor = pageLastEntry;
                statusBits = 1;
            }
            if ((x3_menuPadStatusGet()->repeated & maskHigh) != 0 && pagedTable->cursor < pageLastEntry) {
                statusBits |= 1;
                pagedTable->cursor = pagedTable->cursor + 1;
            } else if ((x3_menuPadStatusGet()->pressed & maskHigh) != 0) {
                pagedTable->cursor = pageFirstEntry;
                statusBits |= 1;
            }
        } else {
            if ((x3_menuPadStatusGet()->repeated & maskLow) != 0 && pagedTable->cursor != 0) {
                pagedTable->cursor = pagedTable->cursor - 1;
                statusBits = 1;
            } else if (altWrapAllowed != 0 && (x3_menuPadStatusGet()->pressed & maskLow) != 0) {
                pagedTable->cursor = pagedTable->filledEntryCount - 1;
                statusBits = 1;
            }
            if ((x3_menuPadStatusGet()->repeated & maskHigh) != 0 &&
                pagedTable->cursor < pagedTable->filledEntryCount - 1) {
                pagedTable->cursor = pagedTable->cursor + 1;
                statusBits |= 1;
            } else if (altWrapAllowed != 0 && (x3_menuPadStatusGet()->pressed & maskHigh) != 0) {
                pagedTable->cursor = 0;
                statusBits |= 1;
            }
        }
        if (headerBitsA != 0) {
            if (pagedTable->cursor - pageLength >= 0) {
                pagedTable->cursor = pagedTable->cursor - pageLength;
            } else {
                pagedTable->cursor = 0;
            }
            statusBits |= 2;
        }
        if (headerBitsB != 0) {
            pageSteps = (pagedTable->cursor + pageLength) / pageLength;
            if (x3_pagedTableGetPageCount(pagedTable) - 1 >= pageSteps) {
                s32 nextCursor = pagedTable->cursor + pageLength;
                if (pagedTable->filledEntryCount - 1 >= nextCursor) {
                    pagedTable->cursor = nextCursor;
                } else {
                    pagedTable->cursor = pagedTable->filledEntryCount - 1;
                }
            } else {
                pagedTable->cursor = pagedTable->filledEntryCount - 1;
            }
            statusBits |= 2;
        }
    }
    *navStatus = 0;
    if (x3_menuPadConfirmPressed() != 0 && (pagedTable->navOptions & 0x80) == 0) {
        statusBits |= 4;
        *navStatus = pagedTable->cursor + 1;
    } else if (x3_menuPadCancelPressed() != 0 && (pagedTable->navOptions & 0x100) == 0) {
        statusBits |= 8;
        *navStatus = ~pagedTable->cursor;
    }
    return statusBits;
}

extern void *x3_gPagedTablePoolHandle;
static s32 gPagedTablePoolCounter;

/* Bump allocator inside the table pool: returns the next block of `bytes` (rounded up to 4) or 0 for size 0. */
void *x3_pagedTablePoolAlloc(s32 requestedBytes) {
    u8 *bumpAddress;

    if (requestedBytes == 0) {
        return 0;
    }
    bumpAddress = (u8 *)x3_gPagedTablePoolHandle + gPagedTablePoolCounter;
    {
        const s32 align = (s32)sizeof(void *);
        gPagedTablePoolCounter = (gPagedTablePoolCounter + requestedBytes + align - 1) & ~(align - 1);
    }
    return bumpAddress;
}

/* Rewinds the table pool bump allocator to its start. */
void x3_pagedTablePoolResetCounter(void) {
    gPagedTablePoolCounter = 0;
}


/* Allocates the 0x4000-byte table pool once, then rewinds its allocator. */
void x3_pagedTablePoolInit(void) {
    if (x3_gPagedTablePoolHandle == 0) {
        /* PORT: the tables keep an array of pointers each, so the pool grows with the pointer's size (0x4000 bytes
         * with the console's four-byte pointers). */
        x3_gPagedTablePoolHandle = x3_memPoolAlloc(0x4000 * (sizeof(void *) / 4));
    }
    x3_pagedTablePoolResetCounter();
}


/* Rewinds the allocator, frees the table pool when there is one, and returns the free result (0 without a pool). */
s32 x3_pagedTablePoolShutdown(void) {
    x3_pagedTablePoolResetCounter();
    if (x3_gPagedTablePoolHandle != 0) {
        x3_memPoolFree(x3_gPagedTablePoolHandle);
    }
    x3_gPagedTablePoolHandle = 0;
    /* the pool free of the port has no result, the original returned the free result (0 without a pool) */
    return 0;
}

/* Sets up a table with room for capacity entries: when capacity is nonzero the pointer, key, slot and flag arrays come
 * from the pool, zeroed; the header and text box are reset. */
void x3_pagedTableInit(PagedTable *pagedTable, s32 capacity) {
    s32 pointerArrayBytes;
    s32 entryKeyBytes;
    PagedTableKey *entryKeyTable;
    s8 *slotByteArray;
    s8 *flagArray;
    void **pointerArray;
    s32 initialHeaderOffset;

    pointerArrayBytes = capacity * (s32)sizeof(void *);
    /* kept: the empty do-while decides the emitted order of the entryKeyBytes computation. */
    do {
        entryKeyBytes = capacity * 2;
    } while (0);
    x3_pagedTableResetCounters(pagedTable);
    pagedTable->capacity = capacity;
    if (capacity != 0) {
        pointerArray = x3_pagedTablePoolAlloc(pointerArrayBytes);
        pagedTable->entryPointers = pointerArray;
        entryKeyTable = x3_pagedTablePoolAlloc(entryKeyBytes);
        pagedTable->entryKeys = entryKeyTable;
        slotByteArray = x3_pagedTablePoolAlloc(capacity);
        pagedTable->entrySlotBytes = slotByteArray;
        flagArray = x3_pagedTablePoolAlloc(capacity);
        pagedTable->entryFlags = flagArray;
        memset(pagedTable->entryPointers, 0, pointerArrayBytes);
        memset(pagedTable->entryKeys, 0, entryKeyBytes);
        memset(pagedTable->entrySlotBytes, 0, capacity);
        memset(pagedTable->entryFlags, 0, capacity);
    }
    pagedTable->wavePhase = 0;
    pagedTable->flags = 0;
    pagedTable->textBox[0] = 0;
    pagedTable->textBox[1] = 0;
    pagedTable->textBox[2] = 0;
    initialHeaderOffset = 0x18;
    pagedTable->headerSize = 0x40;
    pagedTable->textBox[3] = 0;
    pagedTable->firstVisible = 0;
    pagedTable->headerOffset = initialHeaderOffset;
}

/*
 * Maps an entry index to its slot in the current page (index - pending, the first visible entry, clamped to the page).
 * With flag 0x02 set in flags the index is returned unchanged.
 */
s32 x3_pagedTableGetPageRelativeIndex(PagedTable *pagedTable, s32 entryIndex) {
    s32 pageOffset;

    pageOffset = entryIndex - pagedTable->firstVisible;
    if ((pagedTable->flags & PAGED_TABLE_FLAG_INDEX_UNPAGED) != 0) {
        return entryIndex;
    }
    if (pageOffset < 0) {
        pageOffset = 0;
    } else if (pageOffset >= pagedTable->pageSize) {
        pageOffset = pagedTable->pageSize - 1;
    }
    return pageOffset;
}

/* Sets the page size and the navigation options, then resets the header, the first visible entry (pending), the
 * counters and the slot bytes. */
void x3_pagedTableSetPageSizes(PagedTable *pagedTable, s32 pageSize, s32 navOptions) {

    x3_pagedTableSetLayout(pagedTable, 0, 0, (u16)pageSize, (u16)navOptions);
    pagedTable->headerOffset = 0x18;
    pagedTable->headerSize = 0x40;
    pagedTable->flags = 0;
    pagedTable->textBox[0] = 0;
    pagedTable->textBox[1] = 0;
    pagedTable->textBox[2] = 0;
    pagedTable->textBox[3] = 0;
    pagedTable->firstVisible = 0;
    pagedTable->wavePhase = 0;
    if (pagedTable->capacity != 0) {
        memset(pagedTable->entrySlotBytes, 0, pagedTable->capacity);
    }
}

/* Appends an entry at the filled count (key masked to 16 bits, flag byte cleared), then increments the count. */
void x3_pagedTableAppend(PagedTable *pagedTable, void *appendedPointer, s32 entryKey) {
    s32 storedKey;
    u16 appendIndex;

    storedKey = entryKey & 0xFFFF;
    if (pagedTable->capacity != 0) {
        appendIndex = pagedTable->filledEntryCount;
        pagedTable->entryKeys[appendIndex].flags = storedKey;
        pagedTable->entryPointers[appendIndex] = appendedPointer;
        pagedTable->entryFlags[pagedTable->filledEntryCount] = 0;
    }
    x3_pagedTableIncrementCount(pagedTable);
}

/* Stores an entry pointer and its key (masked to 16 bits) at one index; only when the table has capacity. */
void x3_pagedTableSetEntry(PagedTable *pagedTable, s32 entryIndex, void *entryPointer, s32 entryKey) {
    s32 storedKey;

    storedKey = entryKey & 0xFFFF;
    if (pagedTable->capacity != 0) {
        pagedTable->entryPointers[entryIndex] = entryPointer;
        pagedTable->entryKeys[entryIndex].flags = storedKey;
    }
}

/*
 * Lays out the text box of the table: the extent is the widest font entry when width is 0, the span is
 * the page length times pageRows; textBox is moved by the alignment bits (low nibble horizontal, high vertical).
 */
void x3_pagedTableSetTextBox(PagedTable *pagedTable, u8 alignment, s32 width, s32 pageRows) {
    s32 extent = 0;
    s32 boxHeight;
    s32 i;
    s32 entryWidth;
    s32 horizontal;
    s32 vertical;

    pagedTable->textBox[3] = 0;
    pagedTable->textBox[2] = 0;
    pagedTable->textBox[1] = 0;
    pagedTable->textBox[0] = 0;
    if ((pagedTable->navOptions & 8) != 0) {
        boxHeight = pageRows;
        extent = x3_pagedTableGetPageLength(pagedTable) * width;
    } else {
        boxHeight = x3_pagedTableGetPageLength(pagedTable) * pageRows;
        if (pagedTable->capacity != 0 && width == 0) {
            for (i = 0; i < pagedTable->filledEntryCount; i++) {
                entryWidth = 0;
                if ((pagedTable->entryKeys[i].flags & PAGED_TABLE_KEY_KIND_MASK) == 1) {
                    entryWidth = x3_xglFontGetFormattedWidth(pagedTable->entryPointers[i]);
                }
                if (extent < entryWidth) {
                    extent = entryWidth;
                }
            }
            width = extent;
        } else {
            extent = width;
        }
    }

    horizontal = alignment & 3;
    switch (horizontal) {
    case 0: break;
    case 1: pagedTable->textBox[0] = pagedTable->textBox[0] - (extent >> 1); break;
    case 2: pagedTable->textBox[0] = pagedTable->textBox[0] - extent; break;
    }
    pagedTable->textBox[2] = extent;

    vertical = alignment >> 4;
    switch (vertical) {
    case 0: break;
    case 1: pagedTable->textBox[1] = pagedTable->textBox[1] - (boxHeight >> 1); break;
    case 2: pagedTable->textBox[1] = pagedTable->textBox[1] - boxHeight; break;
    }
    pagedTable->textBox[3] = boxHeight;
    pagedTable->headerOffset = pageRows;
    pagedTable->headerSize = width;
}

/* Sets the filled entry count, pulls the cursor back into it (0 when empty), then updates the first visible entry
 * (pending). */
void x3_pagedTableSetCount(PagedTable *pagedTable, s32 filledEntryCount) {
    s32 currentCursor;

    pagedTable->filledEntryCount = filledEntryCount;
    if (filledEntryCount <= 0) {
        pagedTable->cursor = 0;
    } else {
        currentCursor = pagedTable->cursor;
        if (currentCursor >= filledEntryCount) {
            pagedTable->cursor = filledEntryCount - 1;
        }
    }
    x3_pagedTableUpdatePending(pagedTable);
}

/* Moves the cursor to cursor (clamped to the filled entries) and updates the first visible entry (pending). Returns the
 * cursor, or the slot clear result when the cursor moved. */
u16 x3_pagedTableSeek(PagedTable *pagedTable, s32 cursor) {
    u16 previous;
    u16 seekResult;

    previous = pagedTable->cursor;
    x3_pagedTableSetCursor(pagedTable, cursor & 0xFFFF);
    x3_pagedTableUpdatePending(pagedTable);
    seekResult = pagedTable->cursor;
    if (seekResult != previous) {
        seekResult = pagedTable->capacity;
        if (seekResult != 0) {
            memset(pagedTable->entrySlotBytes, 0, seekResult);
            /* the original returned the low half of the memset result, the slot array address */
            seekResult = (u16)(uintptr_t)pagedTable->entrySlotBytes;
        }
    }
    return seekResult;
}

/* Moves the cursor by delta over the filled entries; wraps unless navOptions bit 0 clamps it. */
void x3_pagedTableMoveCursor(PagedTable *pagedTable, s32 delta) {
    s32 newCursor;

    if (pagedTable->filledEntryCount == 0) {
        x3_pagedTableSeek(pagedTable, 0);
        return;
    }
    newCursor = pagedTable->cursor + delta;
    if (newCursor < 0) {
        if ((pagedTable->navOptions & 1) != 0) {
            newCursor = 0;
        } else {
            while (newCursor < 0) {
                newCursor += pagedTable->filledEntryCount;
            }
            newCursor = newCursor % pagedTable->filledEntryCount;
        }
    }
    if (newCursor >= pagedTable->filledEntryCount) {
        if ((pagedTable->navOptions & 1) != 0) {
            newCursor = pagedTable->filledEntryCount - 1;
        } else {
            while (newCursor >= pagedTable->filledEntryCount) {
                newCursor -= pagedTable->filledEntryCount;
            }
        }
    }
    x3_pagedTableSetCursor(pagedTable, newCursor);
    x3_pagedTableUpdatePending(pagedTable);
}

/* Steps the cursor by delta up to `count` times, stopping at the first entry whose key has no bit of mask. */
void x3_pagedTableStepCursorUnmasked(PagedTable *pagedTable, s32 delta, s32 mask) {
    s32 i;
    s32 loopEntryCount = pagedTable->filledEntryCount;

    for (i = 0; i < loopEntryCount; i++) {
        x3_pagedTableMoveCursor(pagedTable, delta);
        if (!(x3_pagedTableGetKeyAt(pagedTable, pagedTable->cursor) & mask)) {
            break;
        }
    }
}

/* Recomputes the first visible entry (pending field) from the cursor and the page length. */
void x3_pagedTableUpdatePending(PagedTable *pagedTable) {
    if ((pagedTable->flags & 4) != 0) {
        s32 limit = pagedTable->filledEntryCount - x3_pagedTableGetPageLength(pagedTable);
        if (pagedTable->firstVisible >= limit && pagedTable->cursor >= limit) {
            if (limit < 0) {
                pagedTable->firstVisible = 0;
            } else {
                pagedTable->firstVisible = limit;
            }
        } else {
            if (pagedTable->cursor < pagedTable->firstVisible ||
                pagedTable->cursor >= pagedTable->firstVisible + x3_pagedTableGetPageLength(pagedTable)) {
                pagedTable->firstVisible = pagedTable->cursor;
            }
        }
    } else {
        pagedTable->firstVisible = x3_pagedTableGetPageStart(pagedTable);
    }
}

float x3_xglCos(float angle);

/*
 * Animates the slot bytes and flag bytes toward a target set by a cosine wave; the phase advances
 * by 0.0785 radians per call unless flags 0x10 resets it.
 */
void x3_pagedTableAnimateSlots(PagedTable *pagedTable) {
    s32 filledCount;
    s32 slotGoal;
    s32 animatedCount;
    s32 i;

    if (pagedTable->capacity == 0) {
        return;
    }
    if ((pagedTable->flags & PAGED_TABLE_FLAG_WAVE_HELD) != 0) {
        pagedTable->wavePhase = 0;
    } else {
        pagedTable->wavePhase += 0.07853981853f;
        if (pagedTable->wavePhase > 6.283185482f) {
            pagedTable->wavePhase -= 6.283185482f;
        }
    }
    slotGoal = (s32)(x3_xglCos(pagedTable->wavePhase) * 32.0f) + 96;

    if ((pagedTable->flags & PAGED_TABLE_FLAG_INDEX_UNPAGED) != 0) {
        animatedCount = pagedTable->filledEntryCount;
    } else {
        animatedCount = pagedTable->pageSize;
    }
    if (pagedTable->filledEntryCount < animatedCount) {
        animatedCount = pagedTable->filledEntryCount;
    }
    for (i = 0; i < animatedCount; i++) {
        if (((pagedTable->flags & 1) == 0) && (((pagedTable->flags & 0x20) != 0) ||
                                               (x3_pagedTableGetPageRelativeIndex(pagedTable, pagedTable->cursor) == i))) {
            u8 slotByteNow = pagedTable->entrySlotBytes[i];
            if (slotByteNow + 16 < slotGoal) {
                pagedTable->entrySlotBytes[i] = slotByteNow + 16;
            } else if (slotByteNow - 16 > slotGoal) {
                pagedTable->entrySlotBytes[i] = slotByteNow - 16;
            } else {
                pagedTable->entrySlotBytes[i] = slotGoal;
            }
        } else {
            u8 slotByteNow = pagedTable->entrySlotBytes[i];
            if (slotByteNow - 16 > 0) {
                pagedTable->entrySlotBytes[i] = slotByteNow - 16;
            } else {
                pagedTable->entrySlotBytes[i] = 0;
            }
        }
    }
    filledCount = pagedTable->filledEntryCount;
    for (i = 0; i < filledCount; i++) {
        if ((pagedTable->entryKeys[i].flags & PAGED_TABLE_KEY_DISABLED) != 0) {
            u8 flagByteNow = pagedTable->entryFlags[i];
            if (flagByteNow + 16 < 48) {
                pagedTable->entryFlags[i] = flagByteNow + 16;
            } else if (flagByteNow - 16 > 48) {
                pagedTable->entryFlags[i] = flagByteNow - 16;
            } else {
                pagedTable->entryFlags[i] = 48;
            }
        } else {
            u8 flagByteNow = pagedTable->entryFlags[i];
            if (flagByteNow + 16 < 128) {
                pagedTable->entryFlags[i] = flagByteNow + 16;
            } else {
                pagedTable->entryFlags[i] = 128;
            }
        }
    }
}

/* Writes a slot byte at the entry's page-relative index; only when the table has capacity. */
void x3_pagedTableSetSlotByte(PagedTable *pagedTable, s32 entryIndex, s32 slotByte) {
    if (pagedTable->capacity != 0) {
        pagedTable->entrySlotBytes[x3_pagedTableGetPageRelativeIndex(pagedTable, entryIndex)] = slotByte;
    }
}

/*
 * Runs pagedTableUpdateCursorFromStatus and, when it reports a status, updates the first visible entry and plays the
 * menu sound cues (seVoiceStartDefault: 1 cursor moved, 2 positive status, 8 negative status, 3 first visible entry
 * changed).
 */
s32 x3_pagedTableUpdate(PagedTable *pagedTable, s32 *navStatus) {
    s32 statusBits;
    s32 cursorBefore;
    s32 scrollStep;
    s32 pageLength;
    s32 limit;
    s32 pendingFlag = 0;

    cursorBefore = pagedTable->cursor;
    statusBits = x3_pagedTableUpdateCursorFromStatus(pagedTable, navStatus);
    if (statusBits != 0) {
        if ((pagedTable->flags & 4) != 0) {
            if ((statusBits & 2) != 0) {
                scrollStep = x3_pagedTableGetPageLength(pagedTable);
            } else {
                scrollStep = 1;
            }
            while (pagedTable->cursor < pagedTable->firstVisible) {
                if (pagedTable->firstVisible - scrollStep > 0) {
                    pagedTable->firstVisible = pagedTable->firstVisible - scrollStep;
                } else {
                    pagedTable->firstVisible = 0;
                }
            }
            pageLength = x3_pagedTableGetPageLength(pagedTable);
            while (pagedTable->cursor > pagedTable->firstVisible + pageLength - 1) {
                limit = pagedTable->filledEntryCount - pageLength;
                if (pagedTable->firstVisible + scrollStep < limit) {
                    pagedTable->firstVisible = pagedTable->firstVisible + scrollStep;
                } else if (limit > 0) {
                    pagedTable->firstVisible = limit;
                } else {
                    pagedTable->firstVisible = 0;
                }
            }
        } else {
            pagedTable->firstVisible = x3_pagedTableGetPageStart(pagedTable);
        }

        if (pagedTable->capacity != 0 && *navStatus > 0) {
            if ((pagedTable->entryKeys[*navStatus - 1].flags & PAGED_TABLE_KEY_DISABLED) != 0) {
                *navStatus = 0;
                pendingFlag = 1;
            }
        }
        if ((pagedTable->flags & 8) != 0) {
            if (cursorBefore != pagedTable->cursor) {
                x3_seVoiceStartDefault(1);
            }
            if (*navStatus > 0 && (pagedTable->flags & 0x40) == 0) {
                x3_seVoiceStartDefault(2);
            }
            if (*navStatus < 0) {
                x3_seVoiceStartDefault(8);
            }
            if (pendingFlag != 0) {
                x3_seVoiceStartDefault(3);
            }
        }
        if (cursorBefore != pagedTable->cursor) {
            pagedTable->wavePhase = 0;
        } else if (*navStatus > 0) {
            pagedTable->wavePhase = 0;
        } else if (*navStatus < 0) {
            pagedTable->wavePhase = 0;
        }
    }
    return statusBits;
}

/* Returns the entry pointer at entryIndex, or 0 past the filled entries or without capacity. */
void *x3_pagedTableGetEntryAt(PagedTable *pagedTable, s32 entryIndex) {
    if (pagedTable->capacity != 0) {
        if (entryIndex < pagedTable->filledEntryCount) {
            return pagedTable->entryPointers[entryIndex];
        }
        return 0;
    }
    return 0;
}

/* Returns the entry pointer under the cursor, or 0 without capacity. */
void *x3_pagedTableGetCurrentEntry(PagedTable *pagedTable) {
    if (pagedTable->capacity != 0) {
        return pagedTable->entryPointers[pagedTable->cursor];
    }
    return 0;
}

/* Returns the key of the entry at entryIndex, or 0 without capacity. */
u16 x3_pagedTableGetKeyAt(PagedTable *pagedTable, s32 entryIndex) {
    if (pagedTable->capacity != 0) {
        return pagedTable->entryKeys[entryIndex].flags;
    }
    return 0U;
}

/* Returns the slot byte of the entry at its page-relative index; without capacity, 0x80 for the cursor entry and 0
 * otherwise. */
u8 x3_pagedTableGetSlotByte(PagedTable *pagedTable, s32 entryIndex) {
    if (pagedTable->capacity != 0) {
        return pagedTable->entrySlotBytes[x3_pagedTableGetPageRelativeIndex(pagedTable, entryIndex)];
    }
    return ((pagedTable->cursor ^ entryIndex) != 0) ? 0U : 0x80U;
}

/* Returns the flag byte of the entry at entryIndex, or 0x80 without capacity. */
u8 x3_pagedTableGetFlagByte(PagedTable *pagedTable, s32 entryIndex) {
    if (pagedTable->capacity != 0) {
        return pagedTable->entryFlags[entryIndex];
    }
    return 0x80U;
}

/* Returns bit 0 when the first visible entry (pending) is nonzero and bit 1 when more entries follow the current page.
 */
s32 x3_pagedTableGetStatus(PagedTable *pagedTable) {
    s32 statusBits;
    s32 pending;

    pending = pagedTable->firstVisible;
    statusBits = pending != 0;
    return ((pagedTable->firstVisible + x3_pagedTableGetPageLength(pagedTable)) < pagedTable->filledEntryCount)
               ? (statusBits | 2)
               : statusBits;
}

/* Calls newGameStateReset and returns 1. It is the native ptInit of the script engine (party init) and touches no
 * table. */
s32 x3_sbNativePartyInit(void) {
    x3_newGameStateReset();
    return 1;
}

void *x3_gPagedTablePoolHandle = 0;
