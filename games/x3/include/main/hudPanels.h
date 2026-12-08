/* header_harvest: hand-maintained (its types and prototypes are written by hand; the harvest would drop them). */
#ifndef INCLUDE_MAIN_HUDPANELS_H
#define INCLUDE_MAIN_HUDPANELS_H

#include "shared.h"
#include "main/njPlane.h"
#include "main/njString.h"
#include "main/njPlaneRegistry.h"
#include "main/subHost.h"

/* One record of a battle HUD slot panel: the three party panels (x3_gLayoutSlotRecords) and the target panel
 * (x3_gTargetPanel) share it. The comments give the offsets of the original record, which was 0xCF0 bytes. The strings
 * hold real pointers and the planes keep their 0x40-byte tails, so the members after them lie further on here. The
 * original code read the same record through ten overlapping views and this one type replaces them, so each member
 * carries the name its readers use. */
typedef struct SlotRecord {
    f32 x;           /* 0x000 */
    f32 y;           /* 0x004 */
    const char *textRef; /* 0x008: the text of the panel (the slot table B word) */
    NjString text;   /* 0x010 */
    f32 bubbleLeft;  /* 0x110: the target panel bubble box (the party panels do not read these five) */
    f32 bubbleTop;   /* 0x114 */
    f32 bubbleRight; /* 0x118 */
    f32 bubbleBottom; /* 0x11C */
    s32 bubbleWidth; /* 0x120 */
    s32 wordE;       /* 0x124: the linked index */
    s32 pairAFirst;  /* 0x128 */
    s32 pairASecond; /* 0x12C */
    s32 pairCFirst;  /* 0x130 */
    s32 pairCSecond; /* 0x134 */
    s32 pairBFirst;  /* 0x138 */
    s32 pairBSecond; /* 0x13C */
    s32 stage;       /* 0x140 */
    s32 stepStart;   /* 0x144: the slot table C word */
    s32 stepEnd;     /* 0x148 */
    s32 wordD;       /* 0x14C */
    f32 home_x;      /* 0x150 */
    f32 home_y;      /* 0x154 */
    u8 unmodeled_158[8];
    f32 slotFloat160; /* 0x160 */
    f32 slotFloat164; /* 0x164 */
    u8 unmodeled_168[8];
    f32 label_x;     /* 0x170 */
    f32 label_y;     /* 0x174 */
    u8 unmodeled_178[8];
    f32 anchor_x;    /* 0x180 */
    f32 anchor_y;    /* 0x184 */
    u8 unmodeled_188[8];
    f32 counter_x;   /* 0x190 */
    f32 counter_y;   /* 0x194 */
    u8 unmodeled_198[8];
    f32 number_x;    /* 0x1A0 */
    f32 number_y;    /* 0x1A4 */
    u8 unmodeled_1A8[8];
    NjPlaneWithTail planes[12]; /* 0x1B0, stride 0xC0: ten panel planes, then the two glyph planes at 0x930 and 0x9F0 */
    u8 unmodeled_AB0[8];
    DrawEntry label;       /* 0xAB8 */
    DrawEntry labelEntryB; /* 0xAD4 */
    DrawEntry labelEntryC; /* 0xAF0 */
    u8 unmodeled_B0C[4];
    NjString labelString;  /* 0xB10: the effect text of the party panels, the label bar of the target panel */
    const char *effects[40]; /* 0xC10 */
    s32 gaugesShown; /* 0xCB0 */
    s32 onScreen;    /* 0xCB4 */
    s32 maskA;       /* 0xCB8 */
    s32 prevMaskA;   /* 0xCBC */
    s32 maskB;       /* 0xCC0 */
    s32 prevMaskB;   /* 0xCC4 */
    s32 maskC;       /* 0xCC8 */
    s16 resetHalf;   /* 0xCCC */
    s16 level;       /* 0xCCE, clamped to 0..128 */
    s16 levels[6];   /* 0xCD0 */
    s16 draw_count;  /* 0xCDC */
    s16 alphaCount;  /* 0xCDE */
    s8 displayMode;  /* 0xCE0 */
    s8 lastMode;     /* 0xCE1 */
    s8 shade[5];     /* 0xCE2 */
    s8 resetByteA;   /* 0xCE7 */
    s8 resetByteB;   /* 0xCE8 */
    s8 slideStep;    /* 0xCE9 */
    s8 slideTimer;   /* 0xCEA */
    u8 unmodeled_CEB[5];
} SlotRecord;

/* The state of the command list in mode A, which mode B shares for its fade out: the origin and the four slot
 * positions of the list, the offset plane, the three entry planes (the planes of mode B's three rows too), the ten entries
 * and the counters of the visible window. */
typedef struct CommandListAState {
    f32 originX;                 /* +0x000 */
    f32 originY;                 /* +0x004 */
    u8 unmodeled_08[8];
    f32 slotPosition[4][2];      /* +0x010: x, y of the offset plane and of the three entry planes */
    NjPlaneWithTail offsetPlane; /* +0x030 */
    SubHost entryPlanes[3];      /* +0x1B0 */
    NjPlaneEntry entries[10];    /* +0x750 */
    s32 pendingValue;            /* +0x840: the number of entries */
    s32 frameCounter;            /* +0x844 */
    s32 stageCounter;            /* +0x848 */
    s32 currentEntryNumber;      /* +0x84C */
    s32 enabled;                 /* +0x850 */
    s32 fade[4];                 /* +0x854: the fade levels of the three entry planes and of the frame */
} CommandListAState;

extern CommandListAState x3_gCommandListA;
extern SlotRecord x3_gLayoutSlotRecords[3];
extern SlotRecord x3_gTargetPanel[1];

/* The record of a party panel (0 to 2) or of the target panel. */
SlotRecord *x3_slotRecordFetch(s32 index);
/* The first word of the pair of a slot (nonzero while the slot has a member). */
s32 x3_slotGetWordA(s32 visibleSlotIndex);

/* Entry point of the command list slide that is still in asm; the return type is the one its callers use. */
s32 x3_sceneSlotPairsUpdate(s32 mode);

/* The text of the current entry of the enabled command list (mode A or B); 0 while neither is enabled. */
const char *x3_commandListCurrentValue(void);

#endif /* INCLUDE_MAIN_HUDPANELS_H */
