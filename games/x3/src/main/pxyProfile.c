#include "common.h"
#include "shared.h"
#include "main/pxyProfile.h"

typedef struct PxyProfileEntry {
    u32 startTicks;
    u32 totalTicks;
    unsigned char pad_08[4];
    int inUse;
    char name[128];
    char text[128];
} PxyProfileEntry;

#define PXY_ENTRY_COUNT 32
/* EE timer 1 count register. */
#define T1_COUNT ((volatile u32 *)0x10000800)

/* The profile slots, scaffold .bss at 0x008C06B0. */
static PxyProfileEntry pxyProfileEntries[PXY_ENTRY_COUNT];

/* Frees every profile slot. */
void x3_pxyProfileClearEntries(void) {
    int profileIndex;

    profileIndex = PXY_ENTRY_COUNT - 1;
    do {
        pxyProfileEntries[profileIndex].inUse = 0;
        profileIndex--;
    } while (profileIndex >= 0);
}

/* Starts the timer of the profile slot `name`: reuses the in-use slot with that name, else claims the first free
 * slot for it (clearing its totals and text). Records the current T1 count as the start. */
void x3_pxyProfileBegin(const char *name) {
    int i;
    int profileSlot;

    profileSlot = -1;
    for (i = 0; i < PXY_ENTRY_COUNT; i++) {
        if (pxyProfileEntries[i].inUse != 0) {
            if (strcmp(pxyProfileEntries[i].name, name) == 0) {
                profileSlot = i;
                break;
            }
        }
    }
    if (profileSlot < 0) {
        for (i = 0; i < PXY_ENTRY_COUNT; i++) {
            if (pxyProfileEntries[i].inUse == 0) {
                profileSlot = i;
                strcpy(pxyProfileEntries[i].name, name);
                pxyProfileEntries[i].startTicks = 0;
                pxyProfileEntries[i].totalTicks = 0;
                pxyProfileEntries[i].text[0] = 0;
                pxyProfileEntries[i].inUse = 1;
                break;
            }
        }
    }
    if (profileSlot >= 0 && profileSlot < PXY_ENTRY_COUNT) {
        pxyProfileEntries[profileSlot].startTicks = *T1_COUNT;
    }
}

/* Adds the ticks since the start of the slot `name` to its total, writes its "name  ms" text line and returns the
 * total in milliseconds; 0 when no in-use slot has the name. */
float x3_pxyProfileEnd(const char *name) {
    int i;
    int profileSlot;
    float elapsedMs;
    float msPerTick;

    profileSlot = -1;
    elapsedMs = 0.0f;
    for (i = 0; i < PXY_ENTRY_COUNT; i++) {
        if (pxyProfileEntries[i].inUse != 0) {
            if (strcmp(pxyProfileEntries[i].name, name) == 0) {
                profileSlot = i;
                break;
            }
        }
    }
    if (profileSlot >= 0) {
        msPerTick = 0.0052173799f;
        pxyProfileEntries[profileSlot].totalTicks =
            pxyProfileEntries[profileSlot].totalTicks + (*T1_COUNT - pxyProfileEntries[profileSlot].startTicks);
        elapsedMs = pxyProfileEntries[profileSlot].totalTicks * msPerTick;
        sprintf(pxyProfileEntries[profileSlot].text, "%s  %3.2f", pxyProfileEntries[profileSlot].name, elapsedMs);
    }
    return elapsedMs;
}

/* Adds the ticks since the start of the in-use slot `name` to its total and returns the total in
 * milliseconds, without formatting the text line; 0 when no in-use slot has the name. */
float x3_pxyProfileEndMs(const char *name) {
    int i;
    int profileSlot;
    float elapsedMs;
    float msPerTick;

    profileSlot = -1;
    elapsedMs = 0.0f;
    for (i = 0; i < PXY_ENTRY_COUNT; i++) {
        if (pxyProfileEntries[i].inUse != 0) {
            if (strcmp(pxyProfileEntries[i].name, name) == 0) {
                profileSlot = i;
                break;
            }
        }
    }
    if (profileSlot >= 0 && profileSlot < PXY_ENTRY_COUNT) {
        msPerTick = 0.0052173799f;
        pxyProfileEntries[profileSlot].totalTicks =
            pxyProfileEntries[profileSlot].totalTicks + (*T1_COUNT - pxyProfileEntries[profileSlot].startTicks);
        elapsedMs = pxyProfileEntries[profileSlot].totalTicks * msPerTick;
    }
    return elapsedMs;
}

/* Returns the total of the in-use slot `name` in milliseconds, without adding the time since its start; 0 when no
 * in-use slot has the name. */
float x3_pxyProfileGetMs(const char *name) {
    int i;
    int profileSlot;
    float elapsedMs;
    float msPerTick;

    profileSlot = -1;
    elapsedMs = 0.0f;
    for (i = 0; i < PXY_ENTRY_COUNT; i++) {
        if (pxyProfileEntries[i].inUse != 0) {
            if (strcmp(pxyProfileEntries[i].name, name) == 0) {
                profileSlot = i;
                break;
            }
        }
    }
    if (profileSlot >= 0 && profileSlot < PXY_ENTRY_COUNT) {
        msPerTick = 0.0052173799f;
        elapsedMs = pxyProfileEntries[profileSlot].totalTicks * msPerTick;
    }
    return elapsedMs;
}

int x3_debugDrawStringShadow(const char *text, int x, int y, float scale, int color, int depth, int flushNow);

/* Same as pxyProfileGetMs, but the name is compared in every slot, in use or not, so a free slot that still holds
 * the name also counts. */
float x3_pxyProfileGetMsUnchecked(const char *name) {
    int i;
    int profileSlot;
    float elapsedMs;
    float msPerTick;

    profileSlot = -1;
    elapsedMs = 0.0f;
    for (i = 0; i < PXY_ENTRY_COUNT; i++) {
        if (strcmp(pxyProfileEntries[i].name, name) == 0) {
            profileSlot = i;
            break;
        }
    }
    if (profileSlot >= 0) {
        msPerTick = 0.0052173799f;
        elapsedMs = pxyProfileEntries[profileSlot].totalTicks * msPerTick;
    }
    return elapsedMs;
}

/* Draws the text line of every in-use slot that has a name, one below another from y = 100 in steps of 17, through
 * the shadowed debug text debugDrawStringShadow (white, scale 1.3, depth 0xFFFFFF, flushed at once). */
void x3_pxyProfileDrawEntries(void) {
    int i;
    int lineCount;

    lineCount = 0;
    for (i = 0; i < PXY_ENTRY_COUNT; i++) {
        if (pxyProfileEntries[i].inUse != 0) {
            if (pxyProfileEntries[i].name[0] != 0) {
                x3_debugDrawStringShadow(pxyProfileEntries[i].text, 10, lineCount * 17 + 100, 1.3f, -1, 0x00FFFFFF, 1);
                lineCount++;
            }
        }
    }
}

/* .bss, autobss: the uninitialized data of this file, in address order. */
static PxyProfileEntry pxyProfileEntries[PXY_ENTRY_COUNT];
