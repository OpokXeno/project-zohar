/* ---- head of former main/tu362.c ---- */
#include "common.h"

typedef signed char s8;

typedef int s32;

s32 x3_bannerStart();
s32 x3_bannerSetIcon(s8);

/* ---- former main/tu362.c ---- */
void x3_startBonusBannerShow(s8 sceneLinkFlag) {
    x3_bannerSetIcon(sceneLinkFlag);
    x3_bannerStart();
}

s32 x3_bannerStop();

/* Clears the start bonus banner counters (bannerStop). */
void x3_flushPending(void) {
    x3_bannerStop();
}

static s8 gSceneSharedMode;

/* Stores the shared scene mode byte in gSceneSharedMode. */
void x3_sceneSharedModeSet(s8 sceneSharedMode) {
    gSceneSharedMode = sceneSharedMode;
}

typedef unsigned char u8;

typedef float f32;

typedef short s16;

#include "main/njPlane.h"
#include "shared.h"
#include "main/hudPanels.h"

/* One byte of the style bytes of a SlotRecord. SlotRecord below is the 0xCF0-byte record of a party panel (the three at
 * gLayoutSlotRecords, stride 0xCF0) or of the target panel (gTargetPanel). */
typedef struct StyleByte {
    u8 value;
} StyleByte;

typedef struct SlotRecord {
    f32 x;                   /* 0x000 */
    f32 y;                   /* 0x004 */
    s32 pairFirst;           /* 0x008 */
    s32 pairSecond;          /* 0x00C */
    u8 text[0x118];          /* 0x010, njString object handle */
    s32 pairAFirst;          /* 0x128 */
    s32 pairASecond;         /* 0x12C */
    u8 unk_130[0x8];         /* 0x130 */
    s32 pairBFirst;          /* 0x138 */
    s32 pairBSecond;         /* 0x13C */
    u8 unk_140[0x10];        /* 0x140 */
    f32 home_x;              /* 0x150 */
    f32 home_y;              /* 0x154 */
    u8 unk_158[0x18];        /* 0x158 */
    f32 label_x;             /* 0x170 */
    f32 label_y;             /* 0x174 */
    u8 unk_178[0x8];         /* 0x178 */
    f32 anchor_x;            /* 0x180 */
    f32 anchor_y;            /* 0x184 */
    u8 unk_188[0x7A8];       /* 0x188 */
    NjPlane plane_a;         /* 0x930, NjPlane (main/njPlane.h) */
    u8 unk_9B0[0x40];        /* 0x9B0 */
    NjPlane plane_b;         /* 0x9F0, NjPlane (main/njPlane.h) */
    u8 unk_A70[0x48];        /* 0xA70 */
    u8 label[0x214];         /* 0xAB8, second string object handle */
    s16 resetHalf;           /* 0xCCC */
    s16 level;               /* 0xCCE, clamped to 0..128 */
    u8 unk_CD0[0xC];         /* 0xCD0 */
    s16 draw_count;          /* 0xCDC */
    u8 unk_CDE[0x2];         /* 0xCDE */
    s8 displayMode;          /* 0xCE0 */
    u8 unk_CE1;              /* 0xCE1 */
    StyleByte styleBytes[5]; /* 0xCE2 */
    s8 resetByteA;           /* 0xCE7 */
    s8 resetByteB;           /* 0xCE8 */
    u8 unk_CE9[0x7];         /* 0xCE9 */
} SlotRecord;

/* The word-0 view of one 0xCF0-byte record in the slot tables (stride 0xCF0 = sizeof(SlotRecord)). */
typedef struct SlotCell {
    s32 headWord;     /* 0x000 */
    u8 unk_04[0xCEC]; /* 0x004 */
} SlotCell;

/* Shared state block at gMrPackStateBlock; only its tail words are used here (tu364 reads 0x84C..0x850). */
typedef struct CommandListABlock {
    u8 unk_000[0x854]; /* 0x000 */
    s32 tail[4];       /* 0x854 */
} CommandListABlock;

void x3_slotSetLevel(SlotRecord *levelSlot, f32 level);
void x3_slotSetPosition(SlotRecord *positionedSlot, f32 x, f32 y);
extern s32 x3_gSlotLayoutTableA[];
extern s32 x3_gSlotLayoutTableB[];
SlotRecord x3_gLayoutSlotRecords[3];
void x3_slotSetHomePosition(SlotRecord *slot, f32 x, f32 y);

/* The global slot record at 0x005C4C90: the fourth record after the three slots of gLayoutSlotRecords. The words below
 * are views of its fields, named by their original addresses (the words between them are unread record fields). */
SlotRecord x3_gTargetPanel[1];
#define SLOT_RECORD_VIEW(type, offset) ((type *)((u8 *)x3_gTargetPanel + (offset)))
#define gTargetPanelWordB SLOT_RECORD_VIEW(s32, 0x008)
#define gLabelRecordBuffer SLOT_RECORD_VIEW(u8, 0x010)
#define gTargetPanelWordE SLOT_RECORD_VIEW(s32, 0x124)
#define gTargetPanelCopyOnlyWord SLOT_RECORD_VIEW(u8, 0x128)
#define gTargetPanelWordC SLOT_RECORD_VIEW(s32, 0x144)
#define gTargetPanelWordD SLOT_RECORD_VIEW(s32, 0x14C)
#define gTargetPanelWordA SLOT_RECORD_VIEW(s32, 0xCB0)
#define gTargetPanelWordF SLOT_RECORD_VIEW(s32, 0xCB8)
#define gTargetPanelWordG SLOT_RECORD_VIEW(s32, 0xCC0)
#define gTargetPanelWordH SLOT_RECORD_VIEW(s32, 0xCC8)
#define gTargetPanelInfoLevel SLOT_RECORD_VIEW(u8, 0xCE0)

/* Places the three visible slots for layoutIndex from table A, or table B when useSecondTable
   is set (slotSetHomePosition for A, slotSetPosition for B). */
void x3_slotLayoutUpdate(s32 layoutIndex, s32 useSecondTable) {
    f32 layoutIndexFloat;
    f32 minPosition0;
    f32 minPosition1;
    f32 minPosition2;
    f32 slotOffset0;
    f32 slotOffset1;
    f32 position0;
    f32 position1;
    f32 position2;
    f32 levelScale;
    SlotRecord *secondVisibleSlot;
    SlotRecord *thirdVisibleSlot;

    if (useSecondTable != 0) {
        f32 layoutIndexFloat;
        f32 minPosition0;
        f32 minPosition1;
        f32 minPosition2;
        f32 slotOffset0;
        f32 slotOffset1;
        f32 position0;
        f32 position1;
        f32 position2;
        f32 levelScale;
        SlotRecord *secondVisibleSlot;
        SlotRecord *thirdVisibleSlot;

        layoutIndexFloat = (f32)layoutIndex;
        minPosition0 = (f32)x3_gSlotLayoutTableB[0];
        slotOffset0 = layoutIndexFloat - 4.0f;
        position0 = minPosition0 - (slotOffset0 * 10.0f);
        if (position0 < minPosition0) {
            position0 = minPosition0;
        }
        levelScale = 19.166666f;
        x3_slotSetPosition(x3_gLayoutSlotRecords, position0, (f32)x3_gSlotLayoutTableB[1]);
        x3_slotSetLevel(x3_gLayoutSlotRecords, (layoutIndexFloat - 2.0f) * levelScale);
        minPosition1 = (f32)x3_gSlotLayoutTableB[2];
        slotOffset1 = layoutIndexFloat - 6.0f;
        position1 = minPosition1 - (slotOffset1 * 10.0f);
        if (position1 < minPosition1) {
            position1 = minPosition1;
        }
        secondVisibleSlot = &x3_gLayoutSlotRecords[1];
        x3_slotSetPosition(secondVisibleSlot, position1, (f32)x3_gSlotLayoutTableB[3]);
        x3_slotSetLevel(secondVisibleSlot, slotOffset0 * levelScale);
        minPosition2 = (f32)x3_gSlotLayoutTableB[4];
        position2 = minPosition2 - ((layoutIndexFloat - 8.0f) * 10.0f);
        if (position2 < minPosition2) {
            position2 = minPosition2;
        }
        thirdVisibleSlot = &x3_gLayoutSlotRecords[2];
        x3_slotSetPosition(thirdVisibleSlot, position2, (f32)x3_gSlotLayoutTableB[5]);
        x3_slotSetLevel(thirdVisibleSlot, slotOffset1 * levelScale);
        return;
    }
    layoutIndexFloat = (f32)layoutIndex;
    minPosition0 = (f32)x3_gSlotLayoutTableA[0];
    slotOffset0 = layoutIndexFloat - 4.0f;
    position0 = minPosition0 - (slotOffset0 * 10.0f);
    if (position0 < minPosition0) {
        position0 = minPosition0;
    }
    levelScale = 19.166666f;
    x3_slotSetHomePosition(x3_gLayoutSlotRecords, position0, (f32)x3_gSlotLayoutTableA[1]);
    x3_slotSetLevel(x3_gLayoutSlotRecords, (layoutIndexFloat - 2.0f) * levelScale);
    minPosition1 = (f32)x3_gSlotLayoutTableA[2];
    slotOffset1 = layoutIndexFloat - 6.0f;
    position1 = minPosition1 - (slotOffset1 * 10.0f);
    if (position1 < minPosition1) {
        position1 = minPosition1;
    }
    secondVisibleSlot = &x3_gLayoutSlotRecords[1];
    x3_slotSetHomePosition(secondVisibleSlot, position1, (f32)x3_gSlotLayoutTableA[3]);
    x3_slotSetLevel(secondVisibleSlot, slotOffset0 * levelScale);
    minPosition2 = (f32)x3_gSlotLayoutTableA[4];
    position2 = minPosition2 - ((layoutIndexFloat - 8.0f) * 10.0f);
    if (position2 < minPosition2) {
        position2 = minPosition2;
    }
    thirdVisibleSlot = &x3_gLayoutSlotRecords[2];
    x3_slotSetHomePosition(thirdVisibleSlot, position2, (f32)x3_gSlotLayoutTableA[5]);
    x3_slotSetLevel(thirdVisibleSlot, slotOffset1 * levelScale);
}

typedef struct FloatPair {
    f32 x;
    f32 y;
} FloatPair;

extern s32 x3_gHudOffsetLimits[];
s32 x3_hudSlotOffsetClamp(s32 index, FloatPair pair);
s32 x3_stateSlotStoreClamped(s32 index, s32 unclampedValue);

/* Sets the four slot pairs and the four clamped stored values from one counter (0..100); returns
   the result of the last pair call. tu357 sceneLevelStep passes its counterA and keeps the result. */
s32 x3_sceneSlotPairsUpdate(s32 counter) {
    FloatPair pairs[4];
    s32 *layoutTable;
    s32 lastPairResult;
    f32 counterFloat;
    f32 counterScale;

    layoutTable = x3_gHudOffsetLimits;
    counterFloat = (f32)counter;
    counterScale = 19.166666f;
    pairs[0].x = counterFloat * 10.0f;
    pairs[1].x = (counterFloat - 2.0f) * 10.0f;
    pairs[2].x = (counterFloat - 4.0f) * 10.0f;
    pairs[3].x = (counterFloat - 6.0f) * 10.0f;
    pairs[0].y = (f32)layoutTable[1];
    pairs[1].y = (f32)layoutTable[3];
    pairs[2].y = (f32)layoutTable[5];
    pairs[3].y = (f32)layoutTable[7];
    x3_hudSlotOffsetClamp(0, pairs[0]);
    x3_hudSlotOffsetClamp(1, pairs[1]);
    x3_hudSlotOffsetClamp(2, pairs[2]);
    lastPairResult = x3_hudSlotOffsetClamp(3, pairs[3]);
    x3_stateSlotStoreClamped(0, (s32)(counterFloat * counterScale));
    x3_stateSlotStoreClamped(1, (s32)((counterFloat - 2.0f) * counterScale));
    x3_stateSlotStoreClamped(2, (s32)((counterFloat - 4.0f) * counterScale));
    x3_stateSlotStoreClamped(3, (s32)((counterFloat - 6.0f) * counterScale));
    return lastPairResult;
}

extern s32 x3_gMrPackStateBlock[];

/* Zeroes the four tail words of the command list A state block at gMrPackStateBlock. */
void x3_stateTailClear(s32 state) {
    CommandListABlock *packStateA = (CommandListABlock *)x3_gMrPackStateBlock;

    packStateA->tail[0] = 0;
    packStateA->tail[1] = 0;
    packStateA->tail[2] = 0;
    packStateA->tail[3] = 0;
}

static s32 gSelectedPanelChanged;

/* Returns 1 when the selected panel changed in the last sceneSlotPairUpdate (gSelectedPanelChanged), else 0. */
s32 x3_counterGetValue(void) {
    return gSelectedPanelChanged;
}

typedef struct SlotRecordView {
    f32 x;             /* 0x000 */
    f32 y;             /* 0x004 */
    s32 pairFirst;     /* 0x008 */
    s32 pairSecond;    /* 0x00C */
    u8 text[0x118];    /* 0x010, njString object handle */
    s32 pairAFirst;    /* 0x128 */
    s32 pairASecond;   /* 0x12C */
    s32 pairCFirst;    /* 0x130 */
    s32 pairCSecond;   /* 0x134 */
    s32 pairBFirst;    /* 0x138 */
    s32 pairBSecond;   /* 0x13C */
    u8 unk_140[0x10];  /* 0x140 */
    f32 home_x;        /* 0x150 */
    f32 home_y;        /* 0x154 */
    u8 unk_158[0x18];  /* 0x158 */
    f32 label_x;       /* 0x170 */
    f32 label_y;       /* 0x174 */
    u8 unk_178[0x8];   /* 0x178 */
    f32 anchor_x;      /* 0x180 */
    f32 anchor_y;      /* 0x184 */
    u8 unk_188[0x7A8]; /* 0x188 */
    u8 plane_a[0x80];  /* 0x930, NjPlane (main/njPlane.h) */
    u8 unk_9B0[0x40];  /* 0x9B0 */
    u8 plane_b[0x80];  /* 0x9F0, NjPlane (main/njPlane.h) */
    u8 unk_A70[0x48];  /* 0xA70 */
    u8 label[0x214];   /* 0xAB8, second string object handle */
    s16 resetHalf;     /* 0xCCC */
    s16 level;         /* 0xCCE, clamped to 0..128 */
    u8 unk_CD0[0xC];   /* 0xCD0 */
    s16 draw_count;    /* 0xCDC */
    u8 unk_CDE[0x2];   /* 0xCDE */
    s8 displayMode;    /* 0xCE0 */
    u8 unk_CE1[0x6];   /* 0xCE1 */
    s8 resetByteA;     /* 0xCE7 */
    s8 resetByteB;     /* 0xCE8 */
    u8 unk_CE9[0x7];   /* 0xCE9 */
} SlotRecordView;

static s8 gSelectedSlot[3];
static f32 gPulsePhase;
static s32 gPlaneLevel;
static f32 gPulseScale;

typedef struct SlotRecordLocal {
    f32 x;                 /* 0x000 */
    f32 y;                 /* 0x004 */
    s32 pairFirst;         /* 0x008 */
    s32 pairSecond;        /* 0x00C */
    u8 text[0x114];        /* 0x010, njString object handle */
    s32 textTail;          /* 0x124 */
    s32 pairAFirst;        /* 0x128 */
    s32 pairASecond;       /* 0x12C */
    s32 slotWord130;       /* 0x130 */
    s32 slotWord134;       /* 0x134 */
    s32 pairBFirst;        /* 0x138 */
    s32 pairBSecond;       /* 0x13C */
    s32 slotWord140;       /* 0x140 */
    u8 unk_144[0xC];       /* 0x144 */
    f32 home_x;            /* 0x150 */
    f32 home_y;            /* 0x154 */
    u8 unk_158[0x8];       /* 0x158 */
    f32 slotFloat160;      /* 0x160 */
    f32 slotFloat164;      /* 0x164 */
    u8 unk_168[0x8];       /* 0x168 */
    f32 label_x;           /* 0x170 */
    f32 label_y;           /* 0x174 */
    u8 unk_178[0x8];       /* 0x178 */
    f32 anchor_x;          /* 0x180 */
    f32 anchor_y;          /* 0x184 */
    u8 unk_188[0x8];       /* 0x188 */
    f32 slotFloat190;      /* 0x190 */
    f32 slotFloat194;      /* 0x194 */
    u8 unk_198[0x8];       /* 0x198 */
    f32 slotFloat1A0;      /* 0x1A0 */
    f32 slotFloat1A4;      /* 0x1A4 */
    u8 unk_1A8[0x8];       /* 0x1A8 */
    NjPlane plane_c;       /* 0x1B0, NjPlane (main/njPlane.h) */
    u8 unk_230[0x40];      /* 0x230 */
    NjPlane plane_d;       /* 0x270, NjPlane (main/njPlane.h) */
    u8 unk_2F0[0x100];     /* 0x2F0 */
    NjPlane plane_e;       /* 0x3F0, NjPlane */
    u8 unk_470[0x40];      /* 0x470 */
    NjPlane plane_f;       /* 0x4B0, NjPlane */
    u8 unk_530[0x40];      /* 0x530 */
    NjPlane plane_g;       /* 0x570, NjPlane */
    u8 unk_5F0[0x40];      /* 0x5F0 */
    NjPlane plane_h;       /* 0x630, NjPlane */
    u8 unk_6B0[0x40];      /* 0x6B0 */
    NjPlane plane_i;       /* 0x6F0, NjPlane */
    u8 unk_770[0x40];      /* 0x770 */
    NjPlane plane_j;       /* 0x7B0, NjPlane */
    u8 unk_830[0x40];      /* 0x830 */
    NjPlane plane_k;       /* 0x870, NjPlane */
    u8 unk_8F0[0x40];      /* 0x8F0 */
    NjPlane plane_a;       /* 0x930, NjPlane (main/njPlane.h) */
    u8 unk_9B0[0x40];      /* 0x9B0 */
    NjPlane plane_b;       /* 0x9F0, NjPlane (main/njPlane.h) */
    u8 unk_A70[0x48];      /* 0xA70 */
    u8 label[0x1C];        /* 0xAB8, DrawEntry (drawEntry* calls) */
    u8 labelEntryB[0x1C];  /* 0xAD4, DrawEntry */
    u8 labelEntryC[0x1C];  /* 0xAF0, DrawEntry */
    u8 unk_B0C[0x4];       /* 0xB0C */
    u8 labelString[0x100]; /* 0xB10, njString object handle */
    u8 unk_C10[0x28];      /* 0xC10 */
    u8 unk_C38[0x78];      /* 0xC38 */
    s32 labelWordCB0;      /* 0xCB0 */
    s32 labelWordCB4;      /* 0xCB4 */
    s32 labelWordCB8;      /* 0xCB8 */
    u8 unk_CBC[0x4];       /* 0xCBC */
    s32 labelWordCC0;      /* 0xCC0 */
    u8 unk_CC4[0x4];       /* 0xCC4 */
    s32 labelWordCC8;      /* 0xCC8 */
    s16 resetHalf;         /* 0xCCC */
    s16 level;             /* 0xCCE, clamped to 0..128 */
    s16 resetHalfCD0;      /* 0xCD0 */
    s16 resetHalfCD2;      /* 0xCD2 */
    s16 resetHalfCD4;      /* 0xCD4 */
    s16 resetHalfCD6;      /* 0xCD6 */
    s16 resetHalfCD8;      /* 0xCD8 */
    s16 resetHalfCDA;      /* 0xCDA */
    s16 draw_count;        /* 0xCDC */
    s16 resetHalfB;        /* 0xCDE */
    s8 displayMode;        /* 0xCE0 */
    s8 resetByteC;         /* 0xCE1 */
    u8 unk_CE2[0x5];       /* 0xCE2 */
    s8 resetByteA;         /* 0xCE7 */
    s8 resetByteB;         /* 0xCE8 */
    s8 resetByteD;         /* 0xCE9 */
    s8 resetByteE;         /* 0xCEA */
    u8 unk_CEB[0x5];       /* 0xCEB */
} SlotRecordLocal;

void x3_slotRecordReinit(SlotRecordLocal *slot);
void x3_labelRecordReset(void);

/* Resets the three visible slot records, the label record and the pulse and slot globals. */
void x3_slotSystemReset(void) {
    s32 slotIndex;

    for (slotIndex = 0; slotIndex < 3; slotIndex++) {
        x3_slotRecordReinit(&x3_gLayoutSlotRecords[slotIndex]);
    }
    x3_labelRecordReset();
    gSelectedSlot[0] = 0;
    gPulsePhase = 0;
    gPlaneLevel = 0;
    gPulseScale = 0;
}

extern SlotCell gSlotWordCellsA[];

/* Stores storedWord in the table A head word of a visible slot (index 0..2); other indices
   write the target panel record word. */
void x3_slotSetWordA(s32 visibleSlotIndex, s32 storedWord) {
    if (visibleSlotIndex < 3) {
        gSlotWordCellsA[visibleSlotIndex].headWord = storedWord;
        return;
    }
    gTargetPanelWordA[0] = storedWord;
}

extern SlotCell gSlotWordCellsB[];

/* Stores storedWord in the table B head word of a visible slot (index 0..2); other indices
   write the target panel record word. */
void x3_slotSetWordB(s32 visibleSlotIndex, s32 storedWord) {
    if (visibleSlotIndex < 3) {
        gSlotWordCellsB[visibleSlotIndex].headWord = storedWord;
        return;
    }
    gTargetPanelWordB[0] = storedWord;
}

extern SlotRecord gSlotPairCellsA[];

/* Stores the pair (pairFirst, pairSecond) in table A pair words of a visible slot (index 0..2)
   or in the target panel record's pairA words. */
void x3_slotSetPairA(s32 visibleSlotIndex, s32 pairFirst, s32 pairSecond) {
    s32 *pairSecondAddr;
    s32 *pairSecondAddrAlias;
    SlotRecord *targetPanel;
    s32 savedPairFirst;
    SlotRecord *indexedSlot;
    s32 savedPairSecond;

    pairSecondAddr = &savedPairSecond;
    savedPairFirst = pairFirst;
    savedPairSecond = pairSecond;
    if (visibleSlotIndex < 3) {
        indexedSlot = &gSlotPairCellsA[visibleSlotIndex];
        indexedSlot->pairFirst = savedPairFirst;
        indexedSlot->pairSecond = savedPairSecond;
        return;
    }
    targetPanel = x3_gTargetPanel;
    targetPanel->pairAFirst = savedPairFirst;
    pairSecondAddrAlias = pairSecondAddr;
    targetPanel->pairASecond = *pairSecondAddrAlias;
}

extern SlotRecord gSlotPairCellsB[];

typedef struct SlotPairCell {
    s32 first;
    s32 second;
} SlotPairCell;

/* Stores a pair at the start of the visible slot record gSlotPairCellsB[index], or in the pairC words of the
   target panel record for any other index. */
void x3_slotSetCounterPairs(s32 visibleSlotIndex, s32 pairFirst, s32 pairSecond) {
    SlotPairCell *pairCell;

    if (visibleSlotIndex < 3) {
        pairCell = (SlotPairCell *)&gSlotPairCellsB[visibleSlotIndex];
        pairCell->first = pairFirst;
        pairCell->second = pairSecond;
        return;
    }
    ((SlotRecordView *)&x3_gTargetPanel)->pairCFirst = pairFirst;
    ((SlotRecordView *)&x3_gTargetPanel)->pairCSecond = pairSecond;
}

/* Stores the pair (pairFirst, pairSecond) in table B pair words of a visible slot (index 0..2)
   or in the target panel record's pairB words. */
void x3_slotSetPairB(s32 visibleSlotIndex, s32 pairFirst, s32 pairSecond) {
    SlotRecord *targetPanel;
    s32 savedPairFirst;
    SlotRecord *indexedSlot;
    s32 savedPairSecond;

    savedPairFirst = pairFirst;
    savedPairSecond = pairSecond;
    if (visibleSlotIndex < 3) {
        indexedSlot = &gSlotPairCellsB[visibleSlotIndex];
        indexedSlot->pairFirst = savedPairFirst;
        indexedSlot->pairSecond = savedPairSecond;
        return;
    }
    targetPanel = x3_gTargetPanel;
    targetPanel->pairBFirst = savedPairFirst;
    targetPanel->pairBSecond = savedPairSecond;
}

extern SlotCell gSlotWordCellsC[];

/* Stores storedWord in the table C head word of a visible slot (index 0..2); other indices
   write the target panel record word. */
void x3_slotSetWordC(s32 visibleSlotIndex, s32 storedWord) {
    if (visibleSlotIndex < 3) {
        gSlotWordCellsC[visibleSlotIndex].headWord = storedWord;
        return;
    }
    gTargetPanelWordC[0] = storedWord;
}

extern SlotCell gSlotWordCellsD[];

/* Stores storedWord in the table D head word of a visible slot (index 0..2); other indices
   write the target panel record word. */
void x3_slotSetWordD(s32 visibleSlotIndex, s32 storedWord) {
    if (visibleSlotIndex < 3) {
        gSlotWordCellsD[visibleSlotIndex].headWord = storedWord;
        return;
    }
    gTargetPanelWordD[0] = storedWord;
}

extern SlotCell gSlotWordCellsE[];

/* Stores storedWord in the table E head word of a visible slot (index 0..2); other indices
   write the target panel record word. */
void x3_slotSetWordE(s32 visibleSlotIndex, s32 storedWord) {
    if (visibleSlotIndex < 3) {
        gSlotWordCellsE[visibleSlotIndex].headWord = storedWord;
        return;
    }
    gTargetPanelWordE[0] = storedWord;
}

extern SlotCell gSlotWordCellsF[];

/* Stores storedWord with bits 20..23 cleared (mask 0xFF0FFFFF) in the table F head word of a
   visible slot (index 0..2); other indices write the target panel record word. */
void x3_slotSetWordMaskedF(s32 visibleSlotIndex, s32 storedWord) {
    s32 masked_value;

    if (visibleSlotIndex < 3) {
        masked_value = storedWord & 0xFF0FFFFF;
        gSlotWordCellsF[visibleSlotIndex].headWord = masked_value;
        return;
    }
    gTargetPanelWordF[0] = storedWord;
}

extern SlotCell gSlotWordCellsG[];

/* Stores storedWord in the table G head word of a visible slot (index 0..2); other indices
   write the target panel record word. */
void x3_slotSetWordG(s32 visibleSlotIndex, s32 storedWord) {
    if (visibleSlotIndex < 3) {
        gSlotWordCellsG[visibleSlotIndex].headWord = storedWord;
        return;
    }
    gTargetPanelWordG[0] = storedWord;
}

/* Copies five style bytes into the visible slot record (or the target panel record); the source order 0, 1, 3, 2, 4
   is the record order of the data. */
void x3_slotSetStyleBytes(s32 visibleSlotIndex, u8 *styleSource) {
    if (visibleSlotIndex < 3) {
        x3_gLayoutSlotRecords[visibleSlotIndex].styleBytes[0].value = styleSource[0];
        x3_gLayoutSlotRecords[visibleSlotIndex].styleBytes[1].value = styleSource[1];
        x3_gLayoutSlotRecords[visibleSlotIndex].styleBytes[2].value = styleSource[3];
        x3_gLayoutSlotRecords[visibleSlotIndex].styleBytes[3].value = styleSource[2];
        x3_gLayoutSlotRecords[visibleSlotIndex].styleBytes[4].value = styleSource[4];
        return;
    }
    x3_gTargetPanel->styleBytes[0].value = styleSource[0];
    x3_gTargetPanel->styleBytes[1].value = styleSource[1];
    x3_gTargetPanel->styleBytes[2].value = styleSource[3];
    x3_gTargetPanel->styleBytes[3].value = styleSource[2];
    x3_gTargetPanel->styleBytes[4].value = styleSource[4];
}

extern SlotCell gSlotWordCellsH[];

/* Stores storedWord in the table H head word of a visible slot (index 0..2); other indices
   write the target panel record word. */
void x3_slotSetWordH(s32 visibleSlotIndex, s32 storedWord) {
    if (visibleSlotIndex < 3) {
        gSlotWordCellsH[visibleSlotIndex].headWord = storedWord;
        return;
    }
    gTargetPanelWordH[0] = storedWord;
}

/* Selects the current slot in gSelectedSlot[0]; an index of 3 or more selects 3 (none). */
void x3_slotSelectCurrent(s32 slotIndex) {
    if (slotIndex < 3) {
        gSelectedSlot[0] = slotIndex;
    } else {
        gSelectedSlot[0] = 3;
    }
}

/* Returns the table E head word of the selected slot (gSelectedSlot), or 0 when it is out of
   range. */
s32 x3_slotGetCurrentWordE(void) {
    if (gSelectedSlot[0] < 3) {
        return gSlotWordCellsE[gSelectedSlot[0]].headWord;
    }
    return 0;
}

/* Returns the record of a visible slot, or the target panel record for any other index. */
SlotRecord *x3_slotRecordFetch(s32 visibleSlotIndex) {
    if (visibleSlotIndex < 3) {
        return &x3_gLayoutSlotRecords[visibleSlotIndex];
    }
    return x3_gTargetPanel;
}

/* Returns the table A head word of a visible slot (index 0..2); other indices read the
   target panel record word. */
s32 x3_slotGetWordA(s32 visibleSlotIndex) {
    if (visibleSlotIndex < 3) {
        return gSlotWordCellsA[visibleSlotIndex].headWord;
    }
    return gTargetPanelWordA[0];
}

extern SlotRecord gSlotLabelRecords[];
s32 x3_njStringLayoutAll();

/* Calls njStringLayoutAll on the label record of a visible slot (index 0..2), or on
   gLabelRecordBuffer otherwise. */
s32 x3_slotQueryI(s32 visibleSlotIndex) {
    if (visibleSlotIndex < 3) {
        return x3_njStringLayoutAll(&gSlotLabelRecords[visibleSlotIndex]);
    }
    return x3_njStringLayoutAll(gLabelRecordBuffer);
}

/* Returns home_x of slot record 0 (gLayoutSlotRecords). */
f32 x3_partyPanelHomeX(void) {
    return x3_gLayoutSlotRecords[0].home_x;
}

/* Returns the table E head word of a visible slot (index 0..2); other indices read the
   target panel record word. */
s32 x3_slotGetWordE(s32 visibleSlotIndex) {
    if (visibleSlotIndex < 3) {
        return gSlotWordCellsE[visibleSlotIndex].headWord;
    }
    return gTargetPanelWordE[0];
}

/* Places the three visible slots: layout table A for mode 0 (slotSetHomePosition), table B for mode 1
 * (slotSetPosition). */
void x3_slotLayoutPlaceAll(s32 layoutMode) {
    switch (layoutMode) {
    case 0:
        x3_slotSetHomePosition(&x3_gLayoutSlotRecords[0], (f32)x3_gSlotLayoutTableA[0], (f32)x3_gSlotLayoutTableA[1]);
        x3_slotSetHomePosition(&x3_gLayoutSlotRecords[1], (f32)x3_gSlotLayoutTableA[2], (f32)x3_gSlotLayoutTableA[3]);
        x3_slotSetHomePosition(&x3_gLayoutSlotRecords[2], (f32)x3_gSlotLayoutTableA[4], (f32)x3_gSlotLayoutTableA[5]);
        return;
    case 1:
        x3_slotSetPosition(&x3_gLayoutSlotRecords[0], (f32)x3_gSlotLayoutTableB[0], (f32)x3_gSlotLayoutTableB[1]);
        x3_slotSetPosition(&x3_gLayoutSlotRecords[1], (f32)x3_gSlotLayoutTableB[2], (f32)x3_gSlotLayoutTableB[3]);
        x3_slotSetPosition(&x3_gLayoutSlotRecords[2], (f32)x3_gSlotLayoutTableB[4], (f32)x3_gSlotLayoutTableB[5]);
        break;
    }
}

float x3_xglSin(float angle);

typedef struct SlotPlane {
    NjPlane plane;   /* 0x00 */
    u8 unk_80[0x40]; /* 0x80 */
} SlotPlane;

typedef struct SlotRecordSecond {
    f32 x;                   /* 0x000 */
    f32 y;                   /* 0x004 */
    s32 pairFirst;           /* 0x008 */
    s32 pairSecond;          /* 0x00C */
    u8 text[0x118];          /* 0x010, njString object handle */
    s32 pairAFirst;          /* 0x128 */
    s32 pairASecond;         /* 0x12C */
    s32 pairCFirst;          /* 0x130 */
    s32 pairCSecond;         /* 0x134 */
    s32 pairBFirst;          /* 0x138 */
    s32 pairBSecond;         /* 0x13C */
    u8 unk_140[0x10];        /* 0x140 */
    f32 home_x;              /* 0x150 */
    f32 home_y;              /* 0x154 */
    u8 unk_158[0x18];        /* 0x158 */
    f32 label_x;             /* 0x170 */
    f32 label_y;             /* 0x174 */
    u8 unk_178[0x8];         /* 0x178 */
    f32 anchor_x;            /* 0x180 */
    f32 anchor_y;            /* 0x184 */
    u8 unk_188[0x8];         /* 0x188 */
    f32 plane_c_x;           /* 0x190 */
    f32 plane_c_y;           /* 0x194 */
    u8 unk_198[0x8];         /* 0x198 */
    f32 plane_d_x;           /* 0x1A0 */
    f32 plane_d_y;           /* 0x1A4 */
    u8 unk_1A8[0x8];         /* 0x1A8 */
    SlotPlane planes[10];    /* 0x1B0, stride 0xC0 */
    u8 plane_a[0x80];        /* 0x930, NjPlane (main/njPlane.h) */
    u8 unk_9B0[0x40];        /* 0x9B0 */
    u8 plane_b[0x80];        /* 0x9F0, NjPlane (main/njPlane.h) */
    u8 unk_A70[0x48];        /* 0xA70 */
    u8 label[0x1C];          /* 0xAB8, second string object handle */
    u8 pairLabel[0x1C];      /* 0xAD4 */
    u8 gaugeLabel[0x20];     /* 0xAF0 */
    u8 string[0x100];        /* 0xB10 */
    char *effects[40];       /* 0xC10 */
    s32 gaugesShown;         /* 0xCB0 */
    s32 unk_CB4;             /* 0xCB4 */
    s32 maskA;               /* 0xCB8 */
    s32 prevMaskA;           /* 0xCBC */
    s32 maskB;               /* 0xCC0 */
    s32 prevMaskB;           /* 0xCC4 */
    u8 unk_CC8[0x4];         /* 0xCC8 */
    s16 resetHalf;           /* 0xCCC */
    s16 level;               /* 0xCCE, clamped to 0..128 */
    u8 unk_CD0[0xC];         /* 0xCD0 */
    s16 draw_count;          /* 0xCDC */
    s16 stringAlpha;         /* 0xCDE */
    s8 displayMode;          /* 0xCE0 */
    s8 flagCE1;              /* 0xCE1 */
    StyleByte styleBytes[5]; /* 0xCE2 */
    s8 resetByteA;           /* 0xCE7 */
    s8 resetByteB;           /* 0xCE8 */
    s8 slideStep;            /* 0xCE9 */
    s8 slideTimer;           /* 0xCEA */
    u8 unk_CEB[0x5];         /* 0xCEB */
} SlotRecordSecond;

void x3_hudSlotSecondUpdate(SlotRecordSecond *slot);

typedef struct SlotRecordFourth {
    f32 x;                /* 0x000 */
    f32 y;                /* 0x004 */
    s32 pairFirst;        /* 0x008 */
    s32 pairSecond;       /* 0x00C */
    u8 text[0x118];       /* 0x010, njString object handle */
    s32 pairAFirst;       /* 0x128 */
    s32 pairASecond;      /* 0x12C */
    s32 pairCFirst;       /* 0x130 */
    s32 pairCSecond;      /* 0x134 */
    s32 pairBFirst;       /* 0x138 */
    s32 pairBSecond;      /* 0x13C */
    s32 barCount;         /* 0x140 */
    s32 barDecay;         /* 0x144 */
    s32 barMax;           /* 0x148 */
    u8 unk_14C[0x4];      /* 0x14C */
    f32 home_x;           /* 0x150 */
    f32 home_y;           /* 0x154 */
    u8 unk_158[0x18];     /* 0x158 */
    f32 label_x;          /* 0x170 */
    f32 label_y;          /* 0x174 */
    u8 unk_178[0x8];      /* 0x178 */
    f32 anchor_x;         /* 0x180 */
    f32 anchor_y;         /* 0x184 */
    u8 unk_188[0x8];      /* 0x188 */
    f32 trail_x;          /* 0x190 */
    f32 trail_y;          /* 0x194 */
    u8 unk_198[0x8];      /* 0x198 */
    f32 badge_x;          /* 0x1A0 */
    f32 badge_y;          /* 0x1A4 */
    u8 unk_1A8[0x8];      /* 0x1A8 */
    SlotPlane planes[10]; /* 0x1B0 */
    u8 plane_a[0x80];     /* 0x930, NjPlane (main/njPlane.h) */
    u8 unk_9B0[0x40];     /* 0x9B0 */
    u8 plane_b[0x80];     /* 0x9F0, NjPlane (main/njPlane.h) */
    u8 unk_A70[0x48];     /* 0xA70 */
    u8 label[0x1C];       /* 0xAB8, second string object handle */
    u8 labelB[0x1C];      /* 0xAD4 */
    u8 labelC[0x20];      /* 0xAF0 */
    u8 string2[0x100];    /* 0xB10 */
    u8 *list[40];         /* 0xC10 */
    s32 flag3248;         /* 0xCB0 */
    u8 unk_CB4[0x4];      /* 0xCB4 */
    s32 maskA;            /* 0xCB8 */
    s32 prevMaskA;        /* 0xCBC */
    s32 maskB;            /* 0xCC0 */
    s32 prevMaskB;        /* 0xCC4 */
    u8 unk_CC8[0x4];      /* 0xCC8 */
    s16 resetHalf;        /* 0xCCC */
    s16 level;            /* 0xCCE, clamped to 0..128 */
    u8 unk_CD0[0xC];      /* 0xCD0 */
    s16 draw_count;       /* 0xCDC */
    s16 trailLevel;       /* 0xCDE */
    s8 displayMode;       /* 0xCE0 */
    s8 modeFlag;          /* 0xCE1 */
    u8 unk_CE2[0x5];      /* 0xCE2 */
    s8 resetByteA;        /* 0xCE7 */
    s8 resetByteB;        /* 0xCE8 */
    s8 slideA;            /* 0xCE9 */
    s8 slideB;            /* 0xCEA */
    u8 unk_CEB[0x5];      /* 0xCEB */
} SlotRecordFourth;

void x3_hudSlotFourthUpdate(SlotRecordFourth *s);
void x3_targetPanelUpdate(s8 flag);

/* Advances the pulse phase (gPulsePhase by 0.19634955f, wrapped at 6.2831855f), updates the pulse level and
   factor, then draws the three visible slots for drawMode 0 or 1. */
void x3_slotPulseUpdate(s32 drawMode) {
    gPulsePhase += 0.19634955f;
    if (6.2831855f < gPulsePhase) {
        gPulsePhase = 0.0f;
    }
    gPlaneLevel = (s32)((x3_xglSin(gPulsePhase) + 1.0f) * 16.0f);
    gPulseScale = x3_xglSin(gPulsePhase) + 1.0f;
    switch (drawMode) {
    case 0:
        x3_hudSlotSecondUpdate(&x3_gLayoutSlotRecords[0]);
        x3_hudSlotSecondUpdate(&x3_gLayoutSlotRecords[1]);
        x3_hudSlotSecondUpdate(&x3_gLayoutSlotRecords[2]);
        x3_targetPanelUpdate(0);
        return;
    case 1:
        x3_hudSlotFourthUpdate(&x3_gLayoutSlotRecords[0]);
        x3_hudSlotFourthUpdate(&x3_gLayoutSlotRecords[1]);
        x3_hudSlotFourthUpdate(&x3_gLayoutSlotRecords[2]);
        x3_targetPanelUpdate(1);
        break;
    }
}

const s32 x3_gPlaneOffsetTable[16] = {-2, 0, -1, -1, 0, -2, 1, -1, 2, 0, 1, 1, 0, 2, -1, 1};

const f32 x3_gF32PairZeroTwo[2] = {0.0f, 2.0f};

const s32 x3_gHudRingOffsets[18] = {-2, 0, -1, -1, 0, -2, 1, -1, 2, 0, 1, 1, 0, 2, -1, 1, 0, 0};

void x3_xglFontBindAtlas();
void x3_njPlaneInit(NjPlane *plane);
void x3_njPlaneSetOffset(NjPlane *plane, f32 x, f32 y);
void x3_njPlaneSetLevel(NjPlane *plane, f32 level);
void x3_njPlaneSetMode(NjPlane *plane, s32 mode);
void x3_njPlaneDrawGlyph();

/* Draws eight plane glyphs around the anchored slot's anchor position plus gPlaneOffsetTable,
   when draw_count is positive. */
void x3_slotDrawPlanes(SlotRecord *anchoredSlot) {
    s32 plane_buffer[0x30];
    s32 base_x;
    s32 base_y;
    s32 offset_x;
    s32 offset_y;
    s32 plane_index;
    const s32 *planeOffsets;

    base_x = (s32)(anchoredSlot->anchor_x + 30.0f);
    base_y = (s32)(anchoredSlot->anchor_y + 5.0f);
    if (anchoredSlot->draw_count > 0) {
        x3_xglFontBindAtlas();
        planeOffsets = x3_gPlaneOffsetTable;
        for (plane_index = 0; plane_index < 8; plane_index++) {
            x3_njPlaneInit((NjPlane *)&plane_buffer[0]);
            x3_njPlaneSetTint((NjPlane *)&plane_buffer[0], 128.0f, 128.0f, 128.0f);
            x3_njPlaneSetLevel((NjPlane *)&plane_buffer[0], (f32)gPlaneLevel);
            x3_njPlaneSetMode((NjPlane *)&plane_buffer[0], 0x22);
            offset_x = planeOffsets[0];
            offset_y = planeOffsets[1];
            planeOffsets += 2;
            x3_njPlaneSetOffset((NjPlane *)&plane_buffer[0], (f32)(base_x + offset_x), (f32)(base_y + offset_y));
            x3_njPlaneDrawGlyph(&plane_buffer[0], 0x89, 0);
        }
    }
}

#include "main/selectPanel.h"

s32 x3_xglFontGetDepthIndex(void);
void x3_xglFontSetDepthIndex(s32 index);
s32 x3_xglFontGetStateMask(void);
void x3_fontQueueColorState(s32 color);
void x3_fontQueueDepthTest(s32 enable);
s32 x3_sineWaveFastGet(void);
void x3_njPlaneSetSize(NjPlane *plane, f32 x, f32 y);
s32 x3_njPlaneQueueTexturedRect();
s32 x3_njStringSetTint(void *, x3_u64);
void x3_hudGaugeBarDraw(u8 *text);
s32 x3_hudTextLookup(s32);
s32 x3_xglFontDrawStringScaled(s32 startX, s32 startY, s8 *text, s32 scale);
s32 x3_xglFontDrawDigits(s32 x, s32 y, s32 value, s32 size);
s32 x3_xglFontDrawUnsignedNumber(s32 x, s32 y, s32 value, s32 size);
void x3_njStringSetLineText(u8 *text, s32 limit);
void x3_njStringDraw(u8 *text);

typedef struct NjPlaneAligned {
    NjPlane plane;
    AlignedVector4 planeMatrix[4];
} NjPlaneAligned;

typedef struct NjPlaneBuffer {
    NjPlane plane;
    u8 planeMatrix[0x40];
} NjPlaneBuffer;

typedef struct SlotRecordDraw {
    f32 x;                    /* 0x000 */
    f32 y;                    /* 0x004 */
    s32 pairFirst;            /* 0x008 */
    s32 pairSecond;           /* 0x00C */
    u8 text[0x114];           /* 0x010, njString object handle */
    s32 linkedIndex;          /* 0x124 */
    s32 pairAFirst;           /* 0x128 */
    s32 pairASecond;          /* 0x12C */
    s32 pairCFirst;           /* 0x130 */
    s32 pairCSecond;          /* 0x134 */
    s32 pairBFirst;           /* 0x138 */
    s32 pairBSecond;          /* 0x13C */
    s32 stage;                /* 0x140 */
    s32 stepStart;            /* 0x144 */
    s32 stepEnd;              /* 0x148 */
    u8 unmodeled_14C[4];      /* 0x14C */
    f32 homePos[2];           /* 0x150 */
    u8 unmodeled_158[0x18];   /* 0x158 */
    f32 labelPos[2];          /* 0x170 */
    u8 unmodeled_178[0x8];    /* 0x178 */
    f32 anchorPos[2];         /* 0x180 */
    u8 unmodeled_188[8];      /* 0x188 */
    f32 counterPos[2];        /* 0x190 */
    u8 unmodeled_198[8];      /* 0x198 */
    f32 numberPos[2];         /* 0x1A0 */
    u8 unmodeled_1A8[8];      /* 0x1A8 */
    NjPlaneAligned sprite[3]; /* 0x1B0 */
    u8 unmodeled_3F0[0x540];  /* 0x3F0 */
    NjPlaneAligned plane_a;   /* 0x930 */
    NjPlaneAligned plane_b;   /* 0x9F0 */
    u8 unmodeled_AB0[0x8];    /* 0xAB0 */
    u8 label[0x1F8];          /* 0xAB8, second string object handle */
    s32 labelShown;           /* 0xCB0 */
    u8 unmodeled_CB4[0x18];   /* 0xCB4 */
    s16 resetHalf;            /* 0xCCC */
    s16 level;                /* 0xCCE, clamped to 0..128 */
    u8 unmodeled_CD0[0xC];    /* 0xCD0 */
    s16 draw_count;           /* 0xCDC */
    u8 unmodeled_CDE[0x2];    /* 0xCDE */
    s8 displayMode;           /* 0xCE0 */
    u8 shownMode;             /* 0xCE1 */
    StyleByte styleBytes[5];  /* 0xCE2 */
    s8 resetByteA;            /* 0xCE7 */
    s8 resetByteB;            /* 0xCE8 */
    s8 flagCE9;               /* 0xCE9 */
    u8 unmodeled_CEA[6];      /* 0xCEA */
} SlotRecordDraw;

typedef struct SlotDrawTable {
    SlotRecordDraw slots[3];
} SlotDrawTable;

struct SlotRecordThird;
void x3_hudSlotThirdDrawRing(struct SlotRecordThird *slot);

/* Font coordinates: sub-pixel units, 8-aligned, offset to the screen origin. */
#define FONT_SCREEN_X(value) ((((s32)(value) << 4) + 0x6FF8) & 0xFFF8)
#define FONT_SCREEN_Y(value) ((((s32)(value) << 4) + 0x71F8) & 0xFFF8)
#define gVisibleSlots (*(SlotDrawTable *)&x3_gLayoutSlotRecords)

/* Draws the three visible HUD slot panels, labels, counters and status glyphs for mode 0 or 1, saving and restoring
 * font state. */
void x3_hudSlotPanelsDraw(s32 mode) {
    NjPlaneBuffer planeBuffers[3];
    s32 visibleSlotIndex;
    s32 savedColor;
    s32 savedMask;
    s32 level;
    s32 labelAlpha;
    s32 step;

    savedColor = x3_xglFontGetDepthIndex();
    x3_xglFontSetDepthIndex(0xFFFF01);
    savedMask = x3_xglFontGetStateMask();
    switch (mode) {
    case 0:
        for (visibleSlotIndex = 0; visibleSlotIndex < 3; visibleSlotIndex++) {
            if (gVisibleSlots.slots[visibleSlotIndex].pairFirst == 0) {
                continue;
            }
            level = gVisibleSlots.slots[visibleSlotIndex].level;
            if (level > 64) {
                level = 64;
            }
            x3_njPlaneInit(&planeBuffers[visibleSlotIndex].plane);
            x3_njPlaneSetSize(&planeBuffers[visibleSlotIndex].plane,
                           (f32)(0x200 - x3_gSlotLayoutTableA[visibleSlotIndex * 2]), 21.0f);
            x3_njPlaneSetOffset(&planeBuffers[visibleSlotIndex].plane, gVisibleSlots.slots[visibleSlotIndex].homePos[0],
                             gVisibleSlots.slots[visibleSlotIndex].homePos[1]);
            x3_njPlaneSetLevel(&planeBuffers[visibleSlotIndex].plane, (f32)level);
            x3_fontQueueColorState((s32)((long long)gVisibleSlots.slots[visibleSlotIndex].level << 24 | 0x808080));
            if (gVisibleSlots.slots[visibleSlotIndex].labelShown != 0) {
                s32 textAlpha;
                x3_fontQueueDepthTest(0);
                if (visibleSlotIndex == gSelectedSlot[0]) {
                    x3_njPlaneSetLevel(&planeBuffers[visibleSlotIndex].plane, (f32)(x3_sineWaveFastGet() + 42));
                    x3_njPlaneSetTint(&planeBuffers[visibleSlotIndex].plane, 95.0f, 255.0f, 227.0f);
                    x3_njPlaneQueueTexturedRect(&planeBuffers[visibleSlotIndex].plane);
                    x3_njStringSetTint(gVisibleSlots.slots[visibleSlotIndex].text, 0x80767B5D);
                } else {
                    x3_njPlaneSetTint(&planeBuffers[visibleSlotIndex].plane, 0.0f, 0.0f, 0.0f);
                    x3_njPlaneQueueTexturedRect(&planeBuffers[visibleSlotIndex].plane);
                    x3_njStringSetTint(gVisibleSlots.slots[visibleSlotIndex].text, 0x80626262);
                }
                if (x3_gEffectPool[0].tailWordA != 0 && gTargetPanelWordE[0] < 18) {
                    if (x3_gEffectPool[1].tailWordA != 0) {
                        x3_njPlaneSetLevel(&planeBuffers[visibleSlotIndex].plane, (f32)(x3_sineWaveFastGet() + 42));
                        x3_njPlaneSetTint(&planeBuffers[visibleSlotIndex].plane, 95.0f, 128.0f, 255.0f);
                        x3_njPlaneQueueTexturedRect(&planeBuffers[visibleSlotIndex].plane);
                        x3_njStringSetTint(gVisibleSlots.slots[visibleSlotIndex].text, 0x80767B5D);
                    } else if (gVisibleSlots.slots[visibleSlotIndex].linkedIndex == gTargetPanelWordE[0]) {
                        x3_njPlaneSetLevel(&planeBuffers[visibleSlotIndex].plane, (f32)(x3_sineWaveFastGet() + 42));
                        x3_njPlaneSetTint(&planeBuffers[visibleSlotIndex].plane, 95.0f, 128.0f, 255.0f);
                        x3_njPlaneQueueTexturedRect(&planeBuffers[visibleSlotIndex].plane);
                        x3_njStringSetTint(gVisibleSlots.slots[visibleSlotIndex].text, 0x80767B5D);
                    }
                }
                x3_hudGaugeBarDraw(&gVisibleSlots.slots[visibleSlotIndex].label[0x38]);
                if (gVisibleSlots.slots[visibleSlotIndex].displayMode == 0 &&
                    gVisibleSlots.slots[visibleSlotIndex].flagCE9 == 0) {
                    textAlpha = gVisibleSlots.slots[visibleSlotIndex].level;
                } else {
                    textAlpha = gVisibleSlots.slots[visibleSlotIndex].draw_count;
                }
                x3_hudGaugeBarDraw(&gVisibleSlots.slots[visibleSlotIndex].label[0]);
                x3_hudGaugeBarDraw(&gVisibleSlots.slots[visibleSlotIndex].label[0x1C]);
                x3_xglFontBindAtlas();
                x3_fontQueueColorState((s32)((long long)textAlpha << 24 | 0x545934));
                x3_xglFontDrawStringScaled(FONT_SCREEN_X(gVisibleSlots.slots[visibleSlotIndex].labelPos[0]),
                                        FONT_SCREEN_Y(gVisibleSlots.slots[visibleSlotIndex].labelPos[1]),
                                        x3_hudTextLookup(0), 13);
                x3_fontQueueColorState((s32)((long long)textAlpha << 24 | 0x562E2D));
                x3_xglFontDrawStringScaled(FONT_SCREEN_X(gVisibleSlots.slots[visibleSlotIndex].anchorPos[0]),
                                        FONT_SCREEN_Y(gVisibleSlots.slots[visibleSlotIndex].anchorPos[1]),
                                        x3_hudTextLookup(1), 13);
                if (gVisibleSlots.slots[visibleSlotIndex].pairAFirst == 0) {
                    x3_fontQueueColorState((s32)((long long)textAlpha << 24 | 0x80));
                } else if (gVisibleSlots.slots[visibleSlotIndex].pairAFirst * 4 <=
                           gVisibleSlots.slots[visibleSlotIndex].pairASecond) {
                    x3_fontQueueColorState((s32)((long long)textAlpha << 24 | 0x146771));
                } else {
                    x3_fontQueueColorState((s32)((long long)textAlpha << 24 | 0x808080));
                }
                x3_xglFontDrawDigits(FONT_SCREEN_X(gVisibleSlots.slots[visibleSlotIndex].counterPos[0]),
                                  FONT_SCREEN_Y(gVisibleSlots.slots[visibleSlotIndex].counterPos[1]),
                                  gVisibleSlots.slots[visibleSlotIndex].pairAFirst, 15);
                x3_fontQueueColorState((s32)((long long)textAlpha << 24 | 0x808080));
                x3_xglFontDrawDigits(FONT_SCREEN_X(gVisibleSlots.slots[visibleSlotIndex].numberPos[0]),
                                  FONT_SCREEN_Y(gVisibleSlots.slots[visibleSlotIndex].numberPos[1]),
                                  gVisibleSlots.slots[visibleSlotIndex].pairCFirst, 15);
                x3_njStringSetLineText(gVisibleSlots.slots[visibleSlotIndex].text,
                                    gVisibleSlots.slots[visibleSlotIndex].pairFirst);
                x3_njStringDraw(gVisibleSlots.slots[visibleSlotIndex].text);
                x3_njStringDraw(&gVisibleSlots.slots[visibleSlotIndex].label[0x58]);
                x3_fontQueueColorState(0x808080);
                x3_njPlaneDrawGlyph(&gVisibleSlots.slots[visibleSlotIndex].plane_a.plane, 124, 0);
                x3_njPlaneDrawGlyph(&gVisibleSlots.slots[visibleSlotIndex].plane_b.plane, 125, 0);
            }
            gVisibleSlots.slots[visibleSlotIndex].shownMode = gVisibleSlots.slots[visibleSlotIndex].displayMode;
        }
        break;
    case 1:
        for (visibleSlotIndex = 0; visibleSlotIndex < 3; visibleSlotIndex++) {
            if (gVisibleSlots.slots[visibleSlotIndex].pairFirst == 0) {
                continue;
            }
            level = gVisibleSlots.slots[visibleSlotIndex].level;
            if (level > 64) {
                level = 64;
            }
            x3_njPlaneInit(&planeBuffers[visibleSlotIndex].plane);
            x3_njPlaneSetSize(&planeBuffers[visibleSlotIndex].plane,
                           (f32)(0x200 - x3_gSlotLayoutTableB[visibleSlotIndex * 2]), 21.0f);
            x3_njPlaneSetOffset(&planeBuffers[visibleSlotIndex].plane, gVisibleSlots.slots[visibleSlotIndex].homePos[0],
                             gVisibleSlots.slots[visibleSlotIndex].homePos[1]);
            x3_njPlaneSetLevel(&planeBuffers[visibleSlotIndex].plane, (f32)level);
            x3_fontQueueColorState((s32)((long long)gVisibleSlots.slots[visibleSlotIndex].level << 24 | 0x808080));
            if (gVisibleSlots.slots[visibleSlotIndex].labelShown != 0) {
                x3_fontQueueDepthTest(0);
                if (visibleSlotIndex == gSelectedSlot[0]) {
                    x3_njPlaneSetLevel(&planeBuffers[visibleSlotIndex].plane, (f32)(x3_sineWaveFastGet() + 42));
                    x3_njPlaneSetTint(&planeBuffers[visibleSlotIndex].plane, 95.0f, 255.0f, 227.0f);
                    x3_njPlaneQueueTexturedRect(&planeBuffers[visibleSlotIndex].plane);
                    x3_njStringSetTint(gVisibleSlots.slots[visibleSlotIndex].text, 0x80767B5D);
                } else {
                    x3_njPlaneSetTint(&planeBuffers[visibleSlotIndex].plane, 0.0f, 0.0f, 0.0f);
                    x3_njPlaneQueueTexturedRect(&planeBuffers[visibleSlotIndex].plane);
                    x3_njStringSetTint(gVisibleSlots.slots[visibleSlotIndex].text, 0x80626262);
                }
                if (x3_gEffectPool[0].tailWordA != 0 && gTargetPanelWordE[0] < 18) {
                    if (x3_gEffectPool[1].tailWordA != 0) {
                        x3_njPlaneSetLevel(&planeBuffers[visibleSlotIndex].plane, (f32)(x3_sineWaveFastGet() + 42));
                        x3_njPlaneSetTint(&planeBuffers[visibleSlotIndex].plane, 95.0f, 128.0f, 255.0f);
                        x3_njPlaneQueueTexturedRect(&planeBuffers[visibleSlotIndex].plane);
                        x3_njStringSetTint(gVisibleSlots.slots[visibleSlotIndex].text, 0x80767B5D);
                    } else if (gVisibleSlots.slots[visibleSlotIndex].linkedIndex == gTargetPanelWordE[0]) {
                        x3_njPlaneSetLevel(&planeBuffers[visibleSlotIndex].plane, (f32)(x3_sineWaveFastGet() + 42));
                        x3_njPlaneSetTint(&planeBuffers[visibleSlotIndex].plane, 95.0f, 128.0f, 255.0f);
                        x3_njPlaneQueueTexturedRect(&planeBuffers[visibleSlotIndex].plane);
                        x3_njStringSetTint(gVisibleSlots.slots[visibleSlotIndex].text, 0x80767B5D);
                    }
                }
                if (gVisibleSlots.slots[visibleSlotIndex].displayMode == 0 &&
                    gVisibleSlots.slots[visibleSlotIndex].flagCE9 == 0) {
                    labelAlpha = gVisibleSlots.slots[visibleSlotIndex].level;
                } else {
                    labelAlpha = gVisibleSlots.slots[visibleSlotIndex].draw_count;
                }
                x3_hudGaugeBarDraw(&gVisibleSlots.slots[visibleSlotIndex].label[0]);
                x3_xglFontBindAtlas();
                x3_fontQueueColorState((s32)((long long)labelAlpha << 24 | 0x545934));
                x3_xglFontDrawStringScaled(FONT_SCREEN_X(gVisibleSlots.slots[visibleSlotIndex].labelPos[0]),
                                        FONT_SCREEN_Y(gVisibleSlots.slots[visibleSlotIndex].labelPos[1]),
                                        x3_hudTextLookup(0), 13);
                if (gVisibleSlots.slots[visibleSlotIndex].pairAFirst == 0) {
                    x3_fontQueueColorState((s32)((long long)labelAlpha << 24 | 0x80));
                } else if (gVisibleSlots.slots[visibleSlotIndex].pairAFirst * 4 <=
                           gVisibleSlots.slots[visibleSlotIndex].pairASecond) {
                    x3_fontQueueColorState((s32)((long long)labelAlpha << 24 | 0x146771));
                } else {
                    x3_fontQueueColorState((s32)((long long)labelAlpha << 24 | 0x808080));
                }
                x3_xglFontDrawDigits(FONT_SCREEN_X(gVisibleSlots.slots[visibleSlotIndex].counterPos[0]),
                                  FONT_SCREEN_Y(gVisibleSlots.slots[visibleSlotIndex].counterPos[1]),
                                  gVisibleSlots.slots[visibleSlotIndex].pairAFirst, 15);
                x3_fontQueueColorState((s32)((long long)labelAlpha << 24 | 0x808080));
                if (gVisibleSlots.slots[visibleSlotIndex].stepStart != 0 &&
                    gVisibleSlots.slots[visibleSlotIndex].pairAFirst > 0) {
                    step = gVisibleSlots.slots[visibleSlotIndex].stepStart - 1;
                    if (step > 2) {
                        step = 2;
                    }
                    if (step < 0) {
                        step = 0;
                    }
                    x3_njPlaneDrawGlyph(&gVisibleSlots.slots[visibleSlotIndex].sprite[0].plane, 36, 0);
                    x3_njPlaneDrawGlyph(&gVisibleSlots.slots[visibleSlotIndex].sprite[2].plane, step + 128, 0);
                    x3_slotDrawPlanes((SlotRecord *)&gVisibleSlots.slots[visibleSlotIndex]);
                } else {
                    if (labelAlpha > 96) {
                        labelAlpha = 96;
                    }
                    x3_njPlaneDrawGlyph(&gVisibleSlots.slots[visibleSlotIndex].sprite[0].plane, 32, 0);
                    if (gVisibleSlots.slots[visibleSlotIndex].stage == 0) {
                        x3_njPlaneDrawGlyph(&gVisibleSlots.slots[visibleSlotIndex].sprite[1].plane, 33, 0);
                    } else if (gVisibleSlots.slots[visibleSlotIndex].stage == 1) {
                        if (gVisibleSlots.slots[visibleSlotIndex].stepEnd == 1) {
                            x3_njPlaneDrawGlyph(&gVisibleSlots.slots[visibleSlotIndex].sprite[1].plane, 33, 0);
                        } else {
                            x3_njPlaneDrawGlyph(&gVisibleSlots.slots[visibleSlotIndex].sprite[2].plane, 33, 0);
                            x3_njPlaneDrawGlyph(&gVisibleSlots.slots[visibleSlotIndex].sprite[1].plane, 34, 0);
                        }
                    } else if (gVisibleSlots.slots[visibleSlotIndex].stage == 2) {
                        if (gVisibleSlots.slots[visibleSlotIndex].stepEnd == 2) {
                            x3_njPlaneDrawGlyph(&gVisibleSlots.slots[visibleSlotIndex].sprite[1].plane, 34, 0);
                        } else {
                            x3_njPlaneDrawGlyph(&gVisibleSlots.slots[visibleSlotIndex].sprite[2].plane, 34, 0);
                            x3_njPlaneDrawGlyph(&gVisibleSlots.slots[visibleSlotIndex].sprite[1].plane, 35, 0);
                        }
                    }
                    x3_hudSlotThirdDrawRing((struct SlotRecordThird *)&gVisibleSlots.slots[visibleSlotIndex]);
                }
                x3_fontQueueColorState((s32)((long long)labelAlpha << 24 | 0xCC728E));
                x3_xglFontDrawUnsignedNumber(FONT_SCREEN_X(gVisibleSlots.slots[visibleSlotIndex].numberPos[0]),
                                          FONT_SCREEN_Y(gVisibleSlots.slots[visibleSlotIndex].numberPos[1]),
                                          gVisibleSlots.slots[visibleSlotIndex].stage, 15);
                x3_njStringSetLineText(gVisibleSlots.slots[visibleSlotIndex].text,
                                    gVisibleSlots.slots[visibleSlotIndex].pairFirst);
                x3_njStringDraw(gVisibleSlots.slots[visibleSlotIndex].text);
                x3_njStringDraw(&gVisibleSlots.slots[visibleSlotIndex].label[0x58]);
                x3_fontQueueColorState(0x808080);
                x3_njPlaneDrawGlyph(&gVisibleSlots.slots[visibleSlotIndex].plane_a.plane, 124, 0);
                x3_njPlaneDrawGlyph(&gVisibleSlots.slots[visibleSlotIndex].plane_b.plane, 125, 0);
            }
            gVisibleSlots.slots[visibleSlotIndex].shownMode = gVisibleSlots.slots[visibleSlotIndex].displayMode;
        }
        break;
    }
    x3_fontQueueColorState(savedMask);
    x3_xglFontSetDepthIndex(savedColor);
}

typedef struct SlotRecordAlt {
    f32 x;             /* 0x000 */
    f32 y;             /* 0x004 */
    s32 pairFirst;     /* 0x008 */
    s32 pairSecond;    /* 0x00C */
    u8 text[0x100];    /* 0x010, njString object handle */
    f32 gaugeX;        /* 0x110 */
    f32 gaugeY;        /* 0x114 */
    f32 markerX;       /* 0x118 */
    f32 markerY;       /* 0x11C */
    s32 gaugeSpan;     /* 0x120 */
    u8 unk_124[4];     /* 0x124 */
    s32 pairAFirst;    /* 0x128 */
    s32 pairASecond;   /* 0x12C */
    u8 unk_130[0x8];   /* 0x130 */
    s32 pairBFirst;    /* 0x138 */
    s32 pairBSecond;   /* 0x13C */
    u8 unk_140[0x10];  /* 0x140 */
    f32 home_x;        /* 0x150 */
    f32 home_y;        /* 0x154 */
    u8 unk_158[0x18];  /* 0x158 */
    f32 label_x;       /* 0x170 */
    f32 label_y;       /* 0x174 */
    u8 unk_178[0x8];   /* 0x178 */
    f32 anchor_x;      /* 0x180 */
    f32 anchor_y;      /* 0x184 */
    u8 unk_188[0x7A8]; /* 0x188 */
    u8 plane_a[0x80];  /* 0x930, NjPlane (main/njPlane.h) */
    u8 unk_9B0[0x40];  /* 0x9B0 */
    u8 plane_b[0x80];  /* 0x9F0, NjPlane (main/njPlane.h) */
    u8 unk_A70[0x48];  /* 0xA70 */
    u8 label[0x58];    /* 0xAB8, second string object handle */
    u8 labelText[4];   /* 0xB10, string object handle */
    f32 labelRowY;     /* 0xB14 */
    u8 unk_B18[0x198]; /* 0xB18 */
    s32 enabledA;      /* 0xCB0 */
    s32 enabledB;      /* 0xCB4 */
    u8 unk_CB8[0x14];  /* 0xCB8 */
    s16 resetHalf;     /* 0xCCC */
    s16 level;         /* 0xCCE, clamped to 0..128 */
    s16 levels[5];     /* 0xCD0 */
    u8 unk_CDA[2];     /* 0xCDA */
    s16 draw_count;    /* 0xCDC */
    s16 alphaCount;    /* 0xCDE */
    s8 displayMode;    /* 0xCE0 */
    u8 lastMode;       /* 0xCE1 */
    s8 shade[5];       /* 0xCE2 */
    s8 resetByteA;     /* 0xCE7 */
    s8 resetByteB;     /* 0xCE8 */
    u8 unk_CE9[0x7];   /* 0xCE9 */
} SlotRecordAlt;

void x3_fontQueueColorState(s32 colour);
void x3_fontQueueRectTwoColors(s16 *rect, s32 colourA, s32 colourB, s32 flags);
void x3_fontDrawAtlasCell(s32 x, s32 y, s32 index);

typedef struct F32Pair {
    f32 first;
    f32 second;
} F32Pair;

/* Converts a pixel x to the GS 12.4 coordinate used by the font queue rects (x * 16 plus the window offset). */
static __inline__ s32 gsCoordX(s32 x) {
    return x * 16 + 0x6FF8;
}

/* Converts a pixel y to the GS 12.4 coordinate used by the font queue rects (y * 16 plus the window offset). */
static __inline__ s32 gsCoordY(s32 y) {
    return y * 16 + 0x71F8;
}

#define gTargetPanelAlt (((SlotRecordAlt *)&x3_gTargetPanel)[0])

/* Draws the target panel record's value bars, value label and gauge (its SlotRecordAlt view) when its two enable words
   are set. drawMode 0 also draws the second label line; the font colour and state are saved and restored. */
void x3_targetPanelDraw(s32 drawMode) {
    s16 barRect[4];
    s16 markerRect[4];
    F32Pair pairCopy;
    NjPlaneBuffer planeBuffer;
    s32 savedColourIndex;
    s32 savedStateMask;
    s32 barRowY;

    savedColourIndex = x3_xglFontGetDepthIndex();
    /* kept: the unused pairCopy load of gF32PairZeroTwo is part of the matched code. */
    pairCopy = *(F32Pair *)x3_gF32PairZeroTwo;
    if (!(x3_gEffectPool[0].actor != 0 && x3_gEffectPool[0].tailWordC != 0 && x3_gEffectPool[0].tailWordA != 0 &&
          x3_gEffectPool[0].tailWordD != 0)) {
        gTargetPanelWordA[0] = 0;
        return;
    }
    x3_xglFontSetDepthIndex(0xFFFF01);
    savedStateMask = x3_xglFontGetStateMask();
    x3_fontQueueColorState(0x80808080);
    switch (drawMode) {
    case 0:
        if (gTargetPanelAlt.enabledA != 0 && gTargetPanelAlt.enabledB != 0) {
            s32 colour;
            s32 barIndex;
            s32 barX;
            s32 labelAlpha;
            s32 labelWidth;
            s32 halfWidth;
            s32 quarterWidth;
            u8 *labelText;
            if (x3_gTargetPanel[0].displayMode >= 2) {
                x3_hudGaugeBarDraw(x3_gTargetPanel[0].label);
                x3_hudGaugeBarDraw(&x3_gTargetPanel[0].label[0x38]);
            }
            x3_njPlaneDrawGlyph(&x3_gTargetPanel[0].unk_188[0x3E8], 0x7A, 0);
            x3_njPlaneDrawGlyph(&x3_gTargetPanel[0].unk_188[0x4A8], 0x7A, 0);
            x3_njPlaneDrawGlyph(&x3_gTargetPanel[0].unk_188[0x568], 0x7A, 0);
            x3_njPlaneDrawGlyph(&x3_gTargetPanel[0].unk_188[0x628], 0x7A, 0);
            x3_njPlaneDrawGlyph(&x3_gTargetPanel[0].unk_188[0x6E8], 0x7A, 0);
            x3_xglFontBindAtlas();
            x3_njPlaneInit(&planeBuffer.plane);
            x3_njPlaneSetMode(&planeBuffer.plane, 2);
            barIndex = 0;
            x3_njPlaneSetTint(&planeBuffer.plane, 196.0f, 196.0f, 196.0f);
            barRowY = (s32)(x3_gTargetPanel[0].home_y + 3.0f);
            do {
                barX = (s32)(x3_gTargetPanel[0].home_x - 62.0f + (f32)(barIndex * 24));
                colour = (s32)(((long long)gTargetPanelAlt.levels[barIndex] << 24) | 0x808080);
                x3_fontQueueColorState(colour);
                if ((unsigned int)(barIndex - 1) < 2U) {
                    x3_fontDrawAtlasCell(((barX * 16) + 0x70A8) & 0xFFF8, (unsigned short)gsCoordY(barRowY + 2), barIndex);
                } else {
                    x3_fontDrawAtlasCell(((barX * 16) + 0x70C8) & 0xFFF8, (unsigned short)gsCoordY(barRowY + 2), barIndex);
                }
                x3_njPlaneSetOffset(&planeBuffer.plane, (f32)(barX + 2), (f32)(barRowY + 18));
                x3_njPlaneSetLevel(&planeBuffer.plane, (f32)gTargetPanelAlt.levels[barIndex]);
                if (gTargetPanelAlt.shade[barIndex] != 0) {
                    x3_njPlaneDrawGlyph(&planeBuffer.plane, gTargetPanelAlt.shade[barIndex] + 117, 0);
                }
                barIndex++;
            } while (barIndex < 5);
            if (x3_gTargetPanel[0].displayMode >= 3) {
                labelText = gTargetPanelAlt.labelText;
                labelWidth = x3_njStringLayoutAll(labelText);
                labelAlpha = gTargetPanelAlt.alphaCount;
                if (labelAlpha >= 65) {
                    labelAlpha = 64;
                }
                colour = labelAlpha << 24;
                halfWidth = labelWidth / 2;
                quarterWidth = labelWidth / 4;
                barRect[0] = gsCoordX((s32)x3_gTargetPanel[0].home_x - halfWidth);
                barRect[1] = gsCoordY((s32)gTargetPanelAlt.labelRowY);
                barRect[2] = gsCoordX((s32)x3_gTargetPanel[0].home_x - quarterWidth);
                barRect[3] = gsCoordY((s32)gTargetPanelAlt.labelRowY + 22);
                x3_fontQueueRectTwoColors(barRect, 0, colour, 0x101);
                barRect[0] = gsCoordX((s32)x3_gTargetPanel[0].home_x - quarterWidth);
                barRect[1] = gsCoordY((s32)gTargetPanelAlt.labelRowY);
                barRect[2] = gsCoordX(((s32)x3_gTargetPanel[0].home_x));
                barRect[3] = gsCoordY((s32)gTargetPanelAlt.labelRowY + 22);
                x3_fontQueueRectTwoColors(barRect, colour, colour, 0x101);
                barRect[0] = gsCoordX(((s32)x3_gTargetPanel[0].home_x));
                barRect[1] = gsCoordY((s32)gTargetPanelAlt.labelRowY);
                barRect[2] = gsCoordX((s32)x3_gTargetPanel[0].home_x + quarterWidth);
                barRect[3] = gsCoordY((s32)gTargetPanelAlt.labelRowY + 22);
                x3_fontQueueRectTwoColors(barRect, colour, colour, 0x101);
                barRect[0] = gsCoordX((s32)x3_gTargetPanel[0].home_x + quarterWidth);
                barRect[1] = gsCoordY((s32)gTargetPanelAlt.labelRowY);
                barRect[2] = gsCoordX((s32)x3_gTargetPanel[0].home_x + halfWidth);
                barRect[3] = gsCoordY((s32)gTargetPanelAlt.labelRowY + 22);
                x3_fontQueueRectTwoColors(barRect, colour, 0, 0x101);
                x3_njStringDraw(labelText);
            }
            if ((s8)x3_gTargetPanel[0].displayMode > 0) {
                barRect[0] = gsCoordX(((s32)gTargetPanelAlt.gaugeX));
                barRect[1] = gsCoordY((s32)gTargetPanelAlt.gaugeY);
                barRect[2] = gsCoordX((((s32)gTargetPanelAlt.gaugeX) + gTargetPanelAlt.gaugeSpan / 4));
                barRect[3] = gsCoordY((s32)gTargetPanelAlt.gaugeY + 22);
                x3_fontQueueRectTwoColors(barRect, 0, 0x40000000, 0x101);
                barRect[0] = gsCoordX((((s32)gTargetPanelAlt.gaugeX) + gTargetPanelAlt.gaugeSpan / 4));
                barRect[1] = gsCoordY((s32)gTargetPanelAlt.gaugeY);
                barRect[2] = gsCoordX((((s32)gTargetPanelAlt.gaugeX) + gTargetPanelAlt.gaugeSpan / 2));
                barRect[3] = gsCoordY((s32)gTargetPanelAlt.gaugeY + 22);
                x3_fontQueueRectTwoColors(barRect, 0x40000000, 0x40000000, 0x101);
                markerRect[0] = gsCoordX((((s32)gTargetPanelAlt.markerX) - gTargetPanelAlt.gaugeSpan / 2));
                markerRect[1] = gsCoordY((s32)gTargetPanelAlt.markerY);
                markerRect[2] = gsCoordX((((s32)gTargetPanelAlt.markerX) - gTargetPanelAlt.gaugeSpan / 4));
                markerRect[3] = gsCoordY((s32)gTargetPanelAlt.markerY + 22);
                x3_fontQueueRectTwoColors(markerRect, 0x40000000, 0x40000000, 0x101);
                markerRect[0] = gsCoordX((((s32)gTargetPanelAlt.markerX) - gTargetPanelAlt.gaugeSpan / 4));
                markerRect[1] = gsCoordY((s32)gTargetPanelAlt.markerY);
                markerRect[2] = gsCoordX(((s32)gTargetPanelAlt.markerX));
                markerRect[3] = gsCoordY((s32)gTargetPanelAlt.markerY + 22);
                x3_fontQueueRectTwoColors(markerRect, 0x40000000, 0, 0x101);
                x3_njStringSetLineText(x3_gTargetPanel[0].text, x3_gTargetPanel[0].pairFirst);
                x3_njStringDraw(x3_gTargetPanel[0].text);
                x3_njPlaneDrawGlyph(&x3_gTargetPanel[0].unk_188[0x328], 0x7B, 0);
                x3_njPlaneDrawGlyph(&x3_gTargetPanel[0].unk_188[0x268], 0x7B, 0);
            }
        }
        break;
    case 1:
        if (gTargetPanelAlt.enabledA != 0 && gTargetPanelAlt.enabledB != 0) {
            s32 colour;
            s32 barIndex;
            s32 barX;
            s32 labelAlpha;
            s32 labelWidth;
            s32 halfWidth;
            s32 quarterWidth;
            u8 *labelText;
            if (x3_gTargetPanel[0].displayMode >= 2) {
                x3_hudGaugeBarDraw(x3_gTargetPanel[0].label);
            }
            x3_njPlaneDrawGlyph(&x3_gTargetPanel[0].unk_188[0x3E8], 0x7A, 0);
            x3_njPlaneDrawGlyph(&x3_gTargetPanel[0].unk_188[0x4A8], 0x7A, 0);
            x3_njPlaneDrawGlyph(&x3_gTargetPanel[0].unk_188[0x568], 0x7A, 0);
            x3_njPlaneDrawGlyph(&x3_gTargetPanel[0].unk_188[0x628], 0x7A, 0);
            x3_njPlaneDrawGlyph(&x3_gTargetPanel[0].unk_188[0x6E8], 0x7A, 0);
            x3_xglFontBindAtlas();
            x3_njPlaneInit(&planeBuffer.plane);
            x3_njPlaneSetMode(&planeBuffer.plane, 2);
            barIndex = 0;
            x3_njPlaneSetTint(&planeBuffer.plane, 196.0f, 196.0f, 196.0f);
            barRowY = (s32)(x3_gTargetPanel[0].home_y + 3.0f);
            do {
                barX = (s32)(x3_gTargetPanel[0].home_x - 62.0f + (f32)(barIndex * 24));
                colour = (s32)(((long long)gTargetPanelAlt.levels[barIndex] << 24) | 0x808080);
                x3_fontQueueColorState(colour);
                if ((unsigned int)(barIndex - 1) < 2U) {
                    x3_fontDrawAtlasCell(((barX * 16) + 0x70A8) & 0xFFF8, (unsigned short)gsCoordY(barRowY + 2), barIndex);
                } else {
                    x3_fontDrawAtlasCell(((barX * 16) + 0x70C8) & 0xFFF8, (unsigned short)gsCoordY(barRowY + 2), barIndex);
                }
                x3_njPlaneSetOffset(&planeBuffer.plane, (f32)(barX + 2), (f32)(barRowY + 18));
                x3_njPlaneSetLevel(&planeBuffer.plane, (f32)gTargetPanelAlt.levels[barIndex]);
                if (gTargetPanelAlt.shade[barIndex] != 0) {
                    x3_njPlaneDrawGlyph(&planeBuffer.plane, gTargetPanelAlt.shade[barIndex] + 117, 0);
                }
                barIndex++;
            } while (barIndex < 5);
            if (x3_gTargetPanel[0].displayMode >= 3) {
                labelText = gTargetPanelAlt.labelText;
                labelWidth = x3_njStringLayoutAll(labelText);
                labelAlpha = gTargetPanelAlt.alphaCount;
                if (labelAlpha >= 65) {
                    labelAlpha = 64;
                }
                colour = labelAlpha << 24;
                halfWidth = labelWidth / 2;
                quarterWidth = labelWidth / 4;
                barRect[0] = gsCoordX((s32)x3_gTargetPanel[0].x - halfWidth);
                barRect[1] = gsCoordY((s32)gTargetPanelAlt.labelRowY);
                barRect[2] = gsCoordX((s32)x3_gTargetPanel[0].x - quarterWidth);
                barRect[3] = gsCoordY((s32)gTargetPanelAlt.labelRowY + 22);
                x3_fontQueueRectTwoColors(barRect, 0, colour, 0x101);
                barRect[0] = gsCoordX((s32)x3_gTargetPanel[0].x - quarterWidth);
                barRect[1] = gsCoordY((s32)gTargetPanelAlt.labelRowY);
                barRect[2] = gsCoordX(((s32)x3_gTargetPanel[0].x));
                barRect[3] = gsCoordY((s32)gTargetPanelAlt.labelRowY + 22);
                x3_fontQueueRectTwoColors(barRect, colour, colour, 0x101);
                barRect[0] = gsCoordX(((s32)x3_gTargetPanel[0].x));
                barRect[1] = gsCoordY((s32)gTargetPanelAlt.labelRowY);
                barRect[2] = gsCoordX((s32)x3_gTargetPanel[0].x + quarterWidth);
                barRect[3] = gsCoordY((s32)gTargetPanelAlt.labelRowY + 22);
                x3_fontQueueRectTwoColors(barRect, colour, colour, 0x101);
                barRect[0] = gsCoordX((s32)x3_gTargetPanel[0].x + quarterWidth);
                barRect[1] = gsCoordY((s32)gTargetPanelAlt.labelRowY);
                barRect[2] = gsCoordX((s32)x3_gTargetPanel[0].x + halfWidth);
                barRect[3] = gsCoordY((s32)gTargetPanelAlt.labelRowY + 22);
                x3_fontQueueRectTwoColors(barRect, colour, 0, 0x101);
                x3_njStringDraw(labelText);
            }
            if ((s8)x3_gTargetPanel[0].displayMode > 0) {
                barRect[0] = gsCoordX(((s32)gTargetPanelAlt.gaugeX));
                barRect[1] = gsCoordY((s32)gTargetPanelAlt.gaugeY);
                barRect[2] = gsCoordX((((s32)gTargetPanelAlt.gaugeX) + gTargetPanelAlt.gaugeSpan / 4));
                barRect[3] = gsCoordY((s32)gTargetPanelAlt.gaugeY + 22);
                x3_fontQueueRectTwoColors(barRect, 0, 0x40000000, 0x101);
                barRect[0] = gsCoordX((((s32)gTargetPanelAlt.gaugeX) + gTargetPanelAlt.gaugeSpan / 4));
                barRect[1] = gsCoordY((s32)gTargetPanelAlt.gaugeY);
                barRect[2] = gsCoordX((((s32)gTargetPanelAlt.gaugeX) + gTargetPanelAlt.gaugeSpan / 2));
                barRect[3] = gsCoordY((s32)gTargetPanelAlt.gaugeY + 22);
                x3_fontQueueRectTwoColors(barRect, 0x40000000, 0x40000000, 0x101);
                markerRect[0] = gsCoordX((((s32)gTargetPanelAlt.markerX) - gTargetPanelAlt.gaugeSpan / 2));
                markerRect[1] = gsCoordY((s32)gTargetPanelAlt.markerY);
                markerRect[2] = gsCoordX((((s32)gTargetPanelAlt.markerX) - gTargetPanelAlt.gaugeSpan / 4));
                markerRect[3] = gsCoordY((s32)gTargetPanelAlt.markerY + 22);
                x3_fontQueueRectTwoColors(markerRect, 0x40000000, 0x40000000, 0x101);
                markerRect[0] = gsCoordX((((s32)gTargetPanelAlt.markerX) - gTargetPanelAlt.gaugeSpan / 4));
                markerRect[1] = gsCoordY((s32)gTargetPanelAlt.markerY);
                markerRect[2] = gsCoordX(((s32)gTargetPanelAlt.markerX));
                markerRect[3] = gsCoordY((s32)gTargetPanelAlt.markerY + 22);
                x3_fontQueueRectTwoColors(markerRect, 0x40000000, 0, 0x101);
                x3_njStringSetLineText(x3_gTargetPanel[0].text, x3_gTargetPanel[0].pairFirst);
                x3_njStringDraw(x3_gTargetPanel[0].text);
                x3_njPlaneDrawGlyph(&x3_gTargetPanel[0].unk_188[0x328], 0x7B, 0);
                x3_njPlaneDrawGlyph(&x3_gTargetPanel[0].unk_188[0x268], 0x7B, 0);
            }
        }
        break;
    }
    gTargetPanelAlt.lastMode = (u8)x3_gTargetPanel[0].displayMode;
    x3_fontQueueColorState(savedStateMask);
    x3_xglFontSetDepthIndex(savedColourIndex);
}

void x3_njStringReset(void *text);
void x3_drawEntryReset(void *drawEntry);
void x3_drawEntrySetFlag(void *drawEntry, s32 flag);
s32 x3_drawEntrySetLength(void *, s32);
void x3_njStringSetZoom(void *, s32, s32);
void x3_njStringSetFlags(void *, s32);

/* Resets one SlotRecordLocal: clears it, initialises its planes, draw entries and label string, and zeroes the
   words the other slot functions read. */
void x3_slotRecordReinit(SlotRecordLocal *slot) {
    f32 zeroFloat;

    memset(slot, 0, sizeof(SlotRecordLocal));
    x3_njStringReset(slot->text);
    x3_njPlaneInit(&slot->plane_c);
    x3_njPlaneInit(&slot->plane_d);
    x3_njPlaneInit(&slot->plane_a);
    x3_njPlaneInit(&slot->plane_b);
    x3_drawEntryReset(slot->label);
    x3_drawEntrySetLength(slot->label, 65);
    x3_drawEntrySetFlag(slot->label, 1);
    x3_drawEntryReset(slot->labelEntryB);
    x3_drawEntrySetLength(slot->labelEntryB, 54);
    x3_drawEntrySetFlag(slot->labelEntryB, 2);
    x3_drawEntryReset(slot->labelEntryC);
    x3_drawEntrySetLength(slot->labelEntryC, 54);
    x3_drawEntrySetFlag(slot->labelEntryC, 3);
    x3_njStringReset(slot->labelString);
    x3_njStringSetZoom(slot->labelString, 15, 15);
    x3_njStringSetFlags(slot->labelString, 2060);
    slot->pairASecond = 0;
    slot->pairAFirst = 0;
    zeroFloat = 0.0f;
    slot->slotFloat1A4 = zeroFloat;
    slot->slotFloat1A0 = zeroFloat;
    slot->slotFloat194 = zeroFloat;
    slot->slotFloat190 = zeroFloat;
    slot->anchor_y = zeroFloat;
    slot->anchor_x = zeroFloat;
    slot->label_y = zeroFloat;
    slot->label_x = zeroFloat;
    slot->slotFloat164 = zeroFloat;
    slot->slotFloat160 = zeroFloat;
    slot->slotWord134 = 0;
    slot->slotWord130 = 0;
    slot->pairBSecond = 0;
    slot->pairBFirst = 0;
    slot->slotWord140 = 0;
    slot->labelWordCB0 = 0;
    slot->labelWordCB4 = 0;
    slot->labelWordCC0 = 0;
    slot->labelWordCB8 = 0;
    slot->labelWordCC8 = 0;
    memset(slot->unk_CE2, 0, 5);
    memset(slot->unk_C10, 0, 40);
    slot->resetByteB = -1;
    slot->resetByteA = 0;
    slot->resetHalfB = 0;
    slot->resetByteE = 0;
    slot->draw_count = 0;
    slot->resetByteD = 0;
    slot->resetByteC = 0;
    slot->displayMode = 0;
    slot->textTail = 0;
}

/* Stores level in levelSlot->level, clamped to 0..128. */
void x3_slotSetLevel(SlotRecord *levelSlot, f32 level) {
    f32 clampedLevel;

    clampedLevel = level;
    if (clampedLevel > 128.0f) {
        clampedLevel = 128.0f;
    }
    if (clampedLevel < 0.0f) {
        clampedLevel = 0.0f;
    }
    levelSlot->level = (s16)clampedLevel;
}

/* Sets displayMode on the three slots at gLayoutSlotRecords. */
void x3_slotSetDisplayModeAll(s8 displayMode) {
    SlotRecord *visibleSlots = x3_gLayoutSlotRecords;

    visibleSlots[0].displayMode = displayMode;
    visibleSlots[1].displayMode = displayMode;
    visibleSlots[2].displayMode = displayMode;
}

void x3_drawEntrySetAlpha(void *drawEntry, s32 alpha);

/* Resets the label record that starts 0x10 bytes before gLabelRecordBuffer (the planes, draw entries and label string).
 */
void x3_labelRecordReset(void) {
    SlotRecordLocal *slot;
    f32 zero;

    slot = (SlotRecordLocal *)((u8 *)gLabelRecordBuffer - 0x10);
    x3_njStringReset(slot->text);
    x3_njPlaneInit(&slot->plane_c);
    x3_njPlaneInit(&slot->plane_d);
    x3_njPlaneInit(&slot->plane_e);
    x3_njPlaneInit(&slot->plane_f);
    x3_njPlaneInit(&slot->plane_g);
    x3_njPlaneInit(&slot->plane_h);
    x3_njPlaneInit(&slot->plane_i);
    x3_njPlaneInit(&slot->plane_j);
    x3_njPlaneInit(&slot->plane_k);
    x3_njPlaneSetMode(&slot->plane_f, 2);
    x3_njPlaneSetMode(&slot->plane_e, 2);
    x3_njPlaneSetMode(&slot->plane_g, 2);
    x3_njPlaneSetMode(&slot->plane_h, 2);
    x3_njPlaneSetMode(&slot->plane_i, 2);
    x3_njPlaneSetMode(&slot->plane_j, 2);
    x3_njPlaneSetMode(&slot->plane_k, 2);
    x3_njStringReset(slot->labelString);
    x3_njStringSetZoom(slot->labelString, 15, 15);
    x3_njStringSetFlags(slot->labelString, 2188);
    slot->resetHalfCD8 = 0;
    slot->resetHalfCD6 = 0;
    slot->resetHalfCDA = 100;
    slot->resetHalfCD4 = 0;
    slot->resetHalfCD2 = 0;
    slot->resetHalfCD0 = 0;
    x3_drawEntryReset(slot->label);
    x3_drawEntrySetLength(slot->label, 60);
    x3_drawEntrySetFlag(slot->label, 1);
    x3_drawEntrySetAlpha(slot->label, 128);
    x3_drawEntryReset(slot->labelEntryB);
    x3_drawEntrySetLength(slot->labelEntryB, 60);
    x3_drawEntrySetFlag(slot->labelEntryB, 2);
    x3_drawEntrySetAlpha(slot->labelEntryB, 128);
    x3_drawEntryReset(slot->labelEntryC);
    x3_drawEntrySetLength(slot->labelEntryC, 60);
    x3_drawEntrySetFlag(slot->labelEntryC, 3);
    x3_drawEntrySetAlpha(slot->labelEntryC, 128);
    slot->pairASecond = 0;
    zero = 0.0f;
    slot->pairAFirst = 0;
    slot->anchor_y = zero;
    slot->anchor_x = zero;
    slot->label_y = zero;
    slot->label_x = zero;
    slot->slotFloat164 = zero;
    slot->slotFloat160 = zero;
    slot->slotWord134 = 0;
    slot->slotWord130 = 0;
    slot->pairBSecond = 0;
    slot->pairBFirst = 0;
    slot->displayMode = 0;
    slot->labelWordCB0 = 0;
    slot->labelWordCB4 = 0;
    slot->labelWordCC0 = 0;
    slot->labelWordCB8 = 0;
    memset(slot->unk_CE2, 0, 5);
    memset(slot->unk_C10, 0, 40);
    slot->resetByteB = -1;
    slot->resetByteA = 0;
    slot->resetHalfB = 0;
    slot->resetByteE = 0;
    slot->draw_count = 0;
    slot->resetByteD = 0;
    slot->resetByteC = 0;
    slot->displayMode = 0;
    slot->resetHalf = 0;
}

/* Stores storedByte in gTargetPanelInfoLevel (the byte at 0xCE0 of the target panel record). */
void x3_targetPanelSetInfoLevel(s32 storedByte) {
    gTargetPanelInfoLevel[0] = storedByte;
}

s32 x3_drawEntrySetPosition(void *, s32, s32);
s32 x3_njStringSetPosition(void *, f32, f32);
s32 x3_njStringSetColor(void *, s32, s32, s32);

/* Places one visible slot at (x, y): sets its home and position, the label, the text and the two planes. */
void x3_slotSetHomePosition(SlotRecord *slot, f32 x, f32 y) {
    slot->x = x;
    slot->y = y;
    slot->home_x = x;
    slot->home_y = y;
    x3_drawEntrySetLength(slot->label, 65);
    x3_drawEntrySetPosition(&slot->label[0x38], (s32)(slot->x + (f32)x3_gSlotLayoutTableA[14]),
                         (s32)(slot->y + (f32)x3_gSlotLayoutTableA[15]));
    x3_njStringSetPosition(slot->text, slot->x + (f32)x3_gSlotLayoutTableA[16], slot->y - 1.0f);
    x3_njStringSetZoom(slot->text, 14, 14);
    x3_njStringSetColor(slot->text, 196, 196, 196);
    x3_njStringSetFlags(slot->text, 0xA0C);
    x3_njPlaneSetMode(&slot->plane_a, 2);
    x3_njPlaneSetMode(&slot->plane_b, 2);
}

/* Sets the slot's position and home, the label position (plus table B offsets), the text
   position, zoom, colour and flags, and the mode of both planes. */
void x3_slotSetPosition(SlotRecord *positionedSlot, f32 x, f32 y) {
    f32 labelX;
    f32 labelY;

    positionedSlot->x = x;
    positionedSlot->y = y;
    positionedSlot->home_x = x;
    positionedSlot->home_y = y;
    labelX = x + (f32)x3_gSlotLayoutTableB[6];
    labelY = y + (f32)x3_gSlotLayoutTableB[7];
    positionedSlot->label_x = labelX;
    positionedSlot->label_y = labelY;
    x3_drawEntrySetLength(positionedSlot->label, 0x4E);
    x3_drawEntrySetPosition(positionedSlot->label, (s32)(positionedSlot->x + (f32)x3_gSlotLayoutTableB[8]),
                         (s32)(positionedSlot->y + (f32)x3_gSlotLayoutTableB[9]));
    x3_njStringSetPosition(positionedSlot->text, positionedSlot->x + (f32)x3_gSlotLayoutTableB[12], positionedSlot->y);
    x3_njStringSetZoom(positionedSlot->text, 0xE, 0xE);
    x3_njStringSetColor(positionedSlot->text, 0xC4, 0xC4, 0xC4);
    x3_njStringSetFlags(positionedSlot->text, 0xA0C);
    x3_njPlaneSetMode(&positionedSlot->plane_a, 2);
    x3_njPlaneSetMode(&positionedSlot->plane_b, 2);
}

typedef struct SlotRecordOther {
    f32 x;                   /* 0x000 */
    f32 y;                   /* 0x004 */
    s32 pairFirst;           /* 0x008 */
    s32 pairSecond;          /* 0x00C */
    u8 text[0x100];          /* 0x010, njString object handle */
    f32 bubble_left;         /* 0x110 */
    f32 bubble_top;          /* 0x114 */
    f32 bubble_right;        /* 0x118 */
    f32 bubble_bottom;       /* 0x11C */
    s32 bubble_width;        /* 0x120 */
    u8 unk_124[0x4];         /* 0x124 */
    s32 pairAFirst;          /* 0x128 */
    s32 pairASecond;         /* 0x12C */
    u8 unk_130[0x8];         /* 0x130 */
    s32 pairBFirst;          /* 0x138 */
    s32 pairBSecond;         /* 0x13C */
    u8 unk_140[0x10];        /* 0x140 */
    f32 home_x;              /* 0x150 */
    f32 home_y;              /* 0x154 */
    u8 unk_158[0x18];        /* 0x158 */
    f32 label_x;             /* 0x170 */
    f32 label_y;             /* 0x174 */
    u8 unk_178[0x8];         /* 0x178 */
    f32 anchor_x;            /* 0x180 */
    f32 anchor_y;            /* 0x184 */
    u8 unk_188[0x3E8];       /* 0x188 */
    u8 plane_strip[5][0xC0]; /* 0x570, five NjPlane records of stride 0xC0 */
    u8 plane_a[0x80];        /* 0x930, NjPlane (main/njPlane.h) */
    u8 unk_9B0[0x40];        /* 0x9B0 */
    u8 plane_b[0x80];        /* 0x9F0, NjPlane (main/njPlane.h) */
    u8 unk_A70[0x48];        /* 0xA70 */
    u8 label[0x1FC];         /* 0xAB8, second string object handle */
    s32 on_screen;           /* 0xCB4 */
    u8 unk_CB8[0x14];        /* 0xCB8 */
    s16 resetHalf;           /* 0xCCC */
    s16 level;               /* 0xCCE, clamped to 0..128 */
    u8 unk_CD0[0xC];         /* 0xCD0 */
    s16 draw_count;          /* 0xCDC */
    u8 unk_CDE[0x2];         /* 0xCDE */
    s8 displayMode;          /* 0xCE0 */
    u8 unk_CE1[0x6];         /* 0xCE1 */
    s8 resetByteA;           /* 0xCE7 */
    s8 resetByteB;           /* 0xCE8 */
    u8 unk_CE9[0x7];         /* 0xCE9 */
} SlotRecordOther;

extern f32 x3_gFallbackBubbleOffsets[];

/* Places the target panel record at (x, y): its on-screen flag, home position, text, bubble box and
   the five plane strips. */
void x3_targetPanelLayout(f32 x, f32 y) {
    s32 planeIndex;

    x3_gTargetPanel->x = x;
    x3_gTargetPanel->y = y;
    if (x < 0.0f || x > 512.0f || y < 0.0f || y > 448.0f) {
        ((SlotRecordOther *)&x3_gTargetPanel)->on_screen = 0;
    } else {
        ((SlotRecordOther *)&x3_gTargetPanel)->on_screen = 1;
    }
    x3_gTargetPanel->home_x = x3_gTargetPanel->x;
    x3_gTargetPanel->home_y = x3_gTargetPanel->y + 34.0f;
    if (x3_gTargetPanel->home_y > 258.0f) {
        x3_gTargetPanel->home_x = x3_gTargetPanel->x + 100.0f;
        x3_gTargetPanel->home_y = x3_gTargetPanel->y - 32.0f;
        if (x3_gTargetPanel->home_x > 390.0f) {
            x3_gTargetPanel->home_x = x3_gTargetPanel->x - 100.0f;
        }
    }
    if (x3_gTargetPanel->home_x > 450.0f) {
        x3_gTargetPanel->home_x = 440.0f;
    }
    if (x3_gTargetPanel->home_x < 72.0f) {
        x3_gTargetPanel->home_x = 72.0f;
    }
    x3_njStringSetZoom(x3_gTargetPanel->text, 14, 14);
    x3_njStringSetTint(x3_gTargetPanel->text, 0x80626262);
    x3_njStringSetLineText(x3_gTargetPanel->text, x3_gTargetPanel->pairFirst);
    if (x3_gTargetPanel->x - (f32)(x3_njStringLayoutAll(x3_gTargetPanel->text) / 2 + 20) < 0.0f) {
        ((SlotRecordOther *)&x3_gTargetPanel)->bubble_left = 10.0f;
        ((SlotRecordOther *)&x3_gTargetPanel)->bubble_right =
            ((SlotRecordOther *)&x3_gTargetPanel)->bubble_left + (f32)x3_njStringLayoutAll(x3_gTargetPanel->text) + 20.0f;
        x3_njStringSetPosition(x3_gTargetPanel->text, ((SlotRecordOther *)&x3_gTargetPanel)->bubble_left + 10.0f,
                            x3_gTargetPanel->y + x3_gFallbackBubbleOffsets[1]);
        x3_njStringSetFlags(x3_gTargetPanel->text, 0x80C);
    } else if (x3_gTargetPanel->x + (f32)(x3_njStringLayoutAll(x3_gTargetPanel->text) / 2 + 20) > 512.0f) {
        ((SlotRecordOther *)&x3_gTargetPanel)->bubble_left = (f32)(472 - x3_njStringLayoutAll(x3_gTargetPanel->text));
        ((SlotRecordOther *)&x3_gTargetPanel)->bubble_right =
            ((SlotRecordOther *)&x3_gTargetPanel)->bubble_left + (f32)x3_njStringLayoutAll(x3_gTargetPanel->text) + 20.0f;
        x3_njStringSetPosition(x3_gTargetPanel->text, ((SlotRecordOther *)&x3_gTargetPanel)->bubble_left + 10.0f,
                            x3_gTargetPanel->y + x3_gFallbackBubbleOffsets[1]);
        x3_njStringSetFlags(x3_gTargetPanel->text, 0x80C);
    } else {
        ((SlotRecordOther *)&x3_gTargetPanel)->bubble_left =
            x3_gTargetPanel->x - (f32)(x3_njStringLayoutAll(x3_gTargetPanel->text) / 2) - 10.0f;
        ((SlotRecordOther *)&x3_gTargetPanel)->bubble_right =
            x3_gTargetPanel->x + (f32)(x3_njStringLayoutAll(x3_gTargetPanel->text) / 2) + 10.0f;
        x3_njStringSetPosition(x3_gTargetPanel->text, x3_gTargetPanel->x, x3_gTargetPanel->y + x3_gFallbackBubbleOffsets[1]);
        x3_njStringSetFlags(x3_gTargetPanel->text, 0x88C);
    }
    ((SlotRecordOther *)&x3_gTargetPanel)->bubble_bottom = x3_gTargetPanel->y + x3_gFallbackBubbleOffsets[1];
    ((SlotRecordOther *)&x3_gTargetPanel)->bubble_top = x3_gTargetPanel->y + x3_gFallbackBubbleOffsets[1];
    ((SlotRecordOther *)&x3_gTargetPanel)->bubble_width =
        (s32)(((SlotRecordOther *)&x3_gTargetPanel)->bubble_right - ((SlotRecordOther *)&x3_gTargetPanel)->bubble_left);
    for (planeIndex = 0; planeIndex < 5; planeIndex++) {
        x3_njPlaneSetOffset((NjPlane *)((SlotRecordOther *)&x3_gTargetPanel)->plane_strip[planeIndex],
                         x3_gTargetPanel->home_x - 62.0f + (f32)(planeIndex * 24), x3_gTargetPanel->home_y);
    }
}

s32 x3_drawEntrySetScale(void *, s32);
void x3_njStringSetAlpha(void *, s32);
s32 x3_sineWaveFastGet();
s32 x3_njPlaneSetTintWord(void *, u64);
char *x3_battlePairEntryTextGet(s32, s32, s32);
char *x3_stringTableGet(s32);

/* Gauge length of value out of limit, scaled by scale: 0 when limit is 0, otherwise raised to at least 1 and
 * floored to 0 at or below zero. */
static inline s32 gaugeScale(f32 value, f32 limit, f32 scale) {
    f32 ratio;

    ratio = limit;
    if (ratio == 0.0f) {
        ratio = 0.0f;
    } else {
        ratio = value / ratio * scale;
        if (ratio < 1.0f) {
            ratio = 1.0f;
        }
        if (ratio <= 0.0f) {
            ratio = 0.0f;
        }
    }
    return (s32)ratio;
}

/* Per-frame update of one HUD slot (SlotRecordSecond): slides it in and out, places its labels,
 * planes and string, collects the effect ids from the mask bits and sets the three gauge scales. */
void x3_hudSlotSecondUpdate(SlotRecordSecond *slot) {
    Vector4 labelPos;
    Vector4 pairPos;
    Vector4 stringPos;
    s32 effectCount;
    s32 i;
    s32 alpha;

    if (slot->flagCE1 == 0) {
        if (slot->displayMode > 0) {
            slot->slideStep = 0;
            slot->slideTimer = 0;
            slot->resetByteA = 0;
        }
    }
    if (slot->flagCE1 > 0 && slot->displayMode == 0) {
        slot->slideTimer = 3;
    }
    if (slot->prevMaskA != slot->maskA || slot->prevMaskB != slot->maskB) {
        slot->resetByteA = 0;
        slot->resetByteB = 0;
    }
    if (slot->displayMode > 0) {
        slot->slideStep++;
        if (slot->slideStep >= 5) {
            slot->slideStep = 4;
        }
        if (slot->resetByteB >= 0) {
            slot->slideTimer++;
            if (slot->slideTimer >= 31) {
                if (slot->resetByteB > 0) {
                    slot->slideTimer = 0;
                    slot->resetByteA++;
                    if (slot->resetByteB < slot->resetByteA) {
                        slot->resetByteA = 0;
                    }
                } else {
                    slot->slideTimer = 30;
                }
            }
        }
    } else {
        slot->slideStep--;
        if (slot->slideStep < 0) {
            slot->slideStep = 0;
        }
        slot->slideTimer--;
        if (slot->slideTimer < 0) {
            slot->slideTimer = 0;
        }
    }
    labelPos.x = slot->x + x3_gSlotLayoutTableA[8] + (slot->slideStep * 6);
    labelPos.y = slot->y + x3_gSlotLayoutTableA[9];
    pairPos.x = slot->x + x3_gSlotLayoutTableA[12] + (slot->slideStep * 6);
    pairPos.y = slot->y + x3_gSlotLayoutTableA[13];
    x3_drawEntrySetPosition(slot->label, (s32)labelPos.x, (s32)labelPos.y);
    x3_drawEntrySetPosition(slot->pairLabel, (s32)pairPos.x, (s32)pairPos.y);
    if (slot->slideTimer < 4) {
        stringPos.x = slot->x + x3_gSlotLayoutTableA[8] + ((3 - slot->slideTimer) * 6);
    } else {
        stringPos.x = slot->x + x3_gSlotLayoutTableA[8];
    }
    stringPos.y = slot->y;
    x3_njStringSetPosition(slot->string, stringPos.x, stringPos.y);
    slot->label_x = slot->x + x3_gSlotLayoutTableA[6] + (slot->slideStep * 6);
    slot->label_y = slot->y + x3_gSlotLayoutTableA[7];
    slot->anchor_x = slot->x + x3_gSlotLayoutTableA[10] + (slot->slideStep * 6);
    slot->anchor_y = slot->y + x3_gSlotLayoutTableA[11];
    slot->plane_c_x = slot->x + x3_gSlotLayoutTableA[20] + (slot->slideStep * 6);
    slot->plane_c_y = slot->y;
    slot->plane_d_x = slot->x + x3_gSlotLayoutTableA[22] + (slot->slideStep * 6);
    slot->plane_d_y = slot->y;
    x3_njPlaneSetOffset((NjPlane *)slot->plane_a, slot->x + x3_gSlotLayoutTableA[18] + (slot->slideStep * 6), slot->y);
    x3_njPlaneSetOffset((NjPlane *)slot->plane_b, slot->x + x3_gSlotLayoutTableA[18] + (slot->slideStep * 6),
                     slot->y + x3_gSlotLayoutTableA[19]);
    effectCount = 0;
    for (i = 0; i < 24; i++) {
        if ((slot->maskA >> i) & 1) {
            slot->effects[effectCount++] = x3_battlePairEntryTextGet(1, i, 0);
        }
    }
    if (slot->maskA != 0) {
        x3_njPlaneSetTintWord(slot->plane_a, (u64)(x3_sineWaveFastGet() * 2 + 64) << 24 | 0x808080);
    } else {
        x3_njPlaneSetTintWord(slot->plane_a, 0x808080);
    }
    for (i = 0; i < 16; i++) {
        if ((slot->maskB >> i) & 1) {
            slot->effects[effectCount++] = x3_battlePairEntryTextGet(0, i, 0);
        }
    }
    slot->resetByteB = effectCount - 1;
    if (effectCount <= 0 && slot->pairAFirst > 0) {
        slot->effects[0] = x3_stringTableGet(65);
        slot->resetByteB = 0;
    }
    if (slot->pairAFirst == 0) {
        slot->effects[0] = x3_stringTableGet(104);
        slot->resetByteB = 0;
    }
    if (slot->maskB != 0) {
        x3_njPlaneSetTintWord(slot->plane_b, (u64)(x3_sineWaveFastGet() * 2 + 64) << 24 | 0x808080);
    } else {
        x3_njPlaneSetTintWord(slot->plane_b, 0x808080);
    }
    if (slot->resetByteB >= 0) {
        x3_njStringSetLineText(slot->string, slot->effects[slot->resetByteA]);
    } else {
        x3_njStringSetLineText(slot->string, 0);
    }
    if (slot->gaugesShown != 0) {
        x3_drawEntrySetScale(slot->label, gaugeScale(slot->pairAFirst, slot->pairASecond, 65.0f));
        x3_drawEntrySetScale(slot->pairLabel, gaugeScale(slot->pairCFirst, slot->pairCSecond, 54.0f));
        x3_drawEntrySetScale(slot->gaugeLabel, gaugeScale(slot->pairBFirst, slot->pairBSecond, 54.0f));
    }
    x3_njStringSetAlpha(slot->text, slot->level);
    for (i = 0; i < 10; i++) {
        x3_njPlaneSetLevel(&slot->planes[i].plane, slot->level);
    }
    slot->draw_count = 128 - slot->slideStep * 42;
    if (slot->draw_count >= 128) {
        slot->draw_count = 128;
    }
    if (slot->draw_count <= 0) {
        slot->draw_count = 0;
    }
    slot->stringAlpha = slot->slideTimer * 42;
    if (slot->stringAlpha >= 128) {
        slot->stringAlpha = 128;
    }
    if (slot->stringAlpha <= 0) {
        slot->stringAlpha = 0;
    }
    if (slot->displayMode == 0 && slot->slideStep == 0) {
        alpha = slot->level;
    } else {
        alpha = slot->draw_count;
    }
    x3_drawEntrySetAlpha(slot->label, alpha);
    x3_drawEntrySetAlpha(slot->pairLabel, alpha);
    x3_drawEntrySetAlpha(slot->gaugeLabel, slot->level);
    x3_njStringSetAlpha(slot->string, slot->stringAlpha);
    slot->prevMaskA = slot->maskA;
    slot->prevMaskB = slot->maskB;
}

typedef struct SlotRecordThird {
    f32 x;             /* 0x000 */
    f32 y;             /* 0x004 */
    s32 pairFirst;     /* 0x008 */
    s32 pairSecond;    /* 0x00C */
    u8 text[0x118];    /* 0x010, njString object handle */
    s32 pairAFirst;    /* 0x128 */
    s32 pairASecond;   /* 0x12C */
    u8 unk_130[0x8];   /* 0x130 */
    s32 pairBFirst;    /* 0x138 */
    s32 pairBSecond;   /* 0x13C */
    s32 planeIndex;    /* 0x140 */
    u8 unk_144[0x4];   /* 0x144 */
    s32 planeCount;    /* 0x148 */
    u8 unk_14C[0x4];   /* 0x14C */
    f32 home_x;        /* 0x150 */
    f32 home_y;        /* 0x154 */
    u8 unk_158[0x18];  /* 0x158 */
    f32 label_x;       /* 0x170 */
    f32 label_y;       /* 0x174 */
    u8 unk_178[0x8];   /* 0x178 */
    f32 anchor_x;      /* 0x180 */
    f32 anchor_y;      /* 0x184 */
    u8 unk_188[0x7A8]; /* 0x188 */
    u8 plane_a[0x80];  /* 0x930, NjPlane (main/njPlane.h) */
    u8 unk_9B0[0x40];  /* 0x9B0 */
    u8 plane_b[0x80];  /* 0x9F0, NjPlane (main/njPlane.h) */
    u8 unk_A70[0x48];  /* 0xA70 */
    u8 label[0x214];   /* 0xAB8, second string object handle */
    s16 resetHalf;     /* 0xCCC */
    s16 level;         /* 0xCCE, clamped to 0..128 */
    u8 unk_CD0[0xC];   /* 0xCD0 */
    s16 draw_count;    /* 0xCDC */
    u8 unk_CDE[0x2];   /* 0xCDE */
    s8 displayMode;    /* 0xCE0 */
    u8 unk_CE1[0x6];   /* 0xCE1 */
    s8 resetByteA;     /* 0xCE7 */
    s8 resetByteB;     /* 0xCE8 */
    u8 unk_CE9[0x7];   /* 0xCE9 */
} SlotRecordThird;

u8 x3_sineWaveMidGet(void);

/* Draws the eight-plane ring around a HUD slot at its anchor, only when the slot is the last one of the plane
 * index and its draw count is positive. Each plane is placed from the offset pairs in gHudRingOffsets and drawn at
 * frame + 33. */
void x3_hudSlotThirdDrawRing(SlotRecordThird *slot) {
    s32 ringPlaneWords[0x30];
    s32 anchorX;
    s32 anchorY;
    s32 frameIndex;
    s32 ringIndex;

    anchorX = (s32)slot->anchor_x;
    anchorY = (s32)slot->anchor_y;
    frameIndex = slot->planeIndex - 1;
    if (frameIndex < 0) {
        frameIndex = 0;
    }
    if (slot->planeCount == slot->planeIndex && slot->planeCount > 0 && slot->draw_count > 0) {
        for (ringIndex = 0; ringIndex < 8; ringIndex++) {
            x3_njPlaneInit((NjPlane *)ringPlaneWords);
            x3_njPlaneSetTint((NjPlane *)ringPlaneWords, 128.0f, 128.0f, 128.0f);
            x3_njPlaneSetLevel((NjPlane *)ringPlaneWords, (f32)((x3_sineWaveMidGet() >> 1) & 0xff));
            x3_njPlaneSetMode((NjPlane *)ringPlaneWords, 0x22);
            x3_njPlaneSetOffset((NjPlane *)ringPlaneWords, (f32)(anchorX + x3_gHudRingOffsets[ringIndex * 2]),
                             (f32)(anchorY + x3_gHudRingOffsets[ringIndex * 2 + 1]));
            x3_njPlaneDrawGlyph(ringPlaneWords, frameIndex + 33, 0);
        }
    }
}

void x3_njPlaneSetSize(NjPlane *, f32, f32);
void x3_njPlaneSetBounds(NjPlane *, s32, s32, s32, s32);

/* Per-frame update of the fourth HUD slot (SlotRecordFourth): slides it, places its labels, planes and
 * string, collects the effect ids from the mask bits, sets the gauge scales of the bar planes and the
 * draw levels. */
void x3_hudSlotFourthUpdate(SlotRecordFourth *slot) {
    FloatPair labelPos;
    FloatPair stringPos;
    f32 gaugeRatio;
    f32 gaugeValue;
    f32 gaugeLimit;
    f32 gaugeFull;
    s32 alpha;
    s32 i;
    s32 planeIndex;
    s32 effectCount;
    s32 mask;

    slot->barCount = slot->pairBFirst / 100;
    slot->barMax = slot->pairBSecond / 100;
    if (slot->modeFlag == 0) {
        if (slot->displayMode > 0) {
            slot->slideA = 0;
            slot->slideB = 0;
            slot->resetByteA = 0;
        }
    }
    if (slot->modeFlag > 0 && slot->displayMode == 0) {
        slot->slideB = 3;
    }
    if (slot->prevMaskA != slot->maskA || slot->prevMaskB != slot->maskB) {
        slot->resetByteA = 0;
        slot->resetByteB = 0;
    }
    if (slot->displayMode > 0) {
        slot->slideA++;
        if (slot->slideA >= 5) {
            slot->slideA = 4;
        }
        if (slot->resetByteB >= 0) {
            slot->slideB++;
            if (slot->slideB >= 31) {
                if (slot->resetByteB > 0) {
                    slot->slideB = 0;
                    slot->resetByteA++;
                    if (slot->resetByteB < slot->resetByteA) {
                        slot->resetByteA = 0;
                    }
                } else {
                    slot->slideB = 30;
                }
            }
        }
    } else {
        slot->slideA--;
        if (slot->slideA < 0) {
            slot->slideA = 0;
        }
        slot->slideB--;
        if (slot->slideB < 0) {
            slot->slideB = 0;
        }
    }
    labelPos.x = slot->x + x3_gSlotLayoutTableB[8] + (slot->slideA * 6);
    labelPos.y = slot->y + x3_gSlotLayoutTableB[9];
    x3_drawEntrySetPosition(slot->label, (s32)labelPos.x, (s32)labelPos.y);
    if (slot->slideB < 4) {
        stringPos.x = slot->x + x3_gSlotLayoutTableB[8] + ((3 - slot->slideB) * 6);
    } else {
        stringPos.x = slot->x + x3_gSlotLayoutTableB[8];
    }
    stringPos.y = slot->y;
    x3_njStringSetPosition(slot->string2, stringPos.x, stringPos.y);
    slot->label_x = slot->x + x3_gSlotLayoutTableB[6] + (slot->slideA * 6);
    slot->label_y = slot->y + x3_gSlotLayoutTableB[7];
    slot->anchor_x = slot->x + x3_gSlotLayoutTableB[10] + (slot->slideA * 6);
    slot->anchor_y = slot->y + x3_gSlotLayoutTableB[11];
    slot->trail_x = slot->x + x3_gSlotLayoutTableB[16] + (slot->slideA * 6);
    slot->trail_y = slot->y;
    effectCount = 0;
    for (i = 0; i < 24; i++) {
        if ((slot->maskA >> i) & 1) {
            slot->list[effectCount++] = x3_battlePairEntryTextGet(1, i, 0);
        }
    }
    if (slot->maskA != 0) {
        x3_njPlaneSetTintWord((NjPlane *)slot->plane_a, (u64)(x3_sineWaveFastGet() * 2 + 64) << 24 | 0x808080);
    } else {
        x3_njPlaneSetTintWord((NjPlane *)slot->plane_a, 0x808080);
    }
    for (i = 0; i < 16; i++) {
        mask = slot->maskB;
        if (i != 0 && ((mask >> i) & 1)) {
            slot->list[effectCount++] = x3_battlePairEntryTextGet(0, i, 0);
        }
    }
    slot->resetByteB = effectCount - 1;
    if (effectCount <= 0) {
        if (slot->pairAFirst > 0) {
            slot->list[0] = x3_stringTableGet(65);
            slot->resetByteB = 0;
        }
    }
    if (slot->pairAFirst == 0) {
        slot->list[0] = x3_stringTableGet(104);
        slot->resetByteB = 0;
    }
    if (slot->maskB & -2) {
        x3_njPlaneSetTintWord((NjPlane *)slot->plane_b, (u64)(x3_sineWaveFastGet() * 2 + 64) << 24 | 0x808080);
    } else {
        x3_njPlaneSetTintWord((NjPlane *)slot->plane_b, 0x808080);
    }
    if (slot->resetByteB >= 0) {
        x3_njStringSetLineText(slot->string2, slot->list[slot->resetByteA]);
    } else {
        x3_njStringSetLineText(slot->string2, 0);
    }
    x3_njPlaneSetOffset((NjPlane *)slot->plane_a, slot->x + x3_gSlotLayoutTableB[14] + (slot->slideA * 6), slot->y);
    x3_njPlaneSetOffset((NjPlane *)slot->plane_b, slot->x + x3_gSlotLayoutTableB[14] + (slot->slideA * 6),
                     slot->y + x3_gSlotLayoutTableB[15]);
    if (slot->flag3248 != 0) {
        gaugeValue = (f32)slot->pairAFirst;
        gaugeLimit = (f32)slot->pairASecond;
        if (gaugeLimit == 0.0f) {
            gaugeRatio = 0.0f;
        } else {
            gaugeRatio = gaugeValue / gaugeLimit * 78.0f;
            if (gaugeRatio < 1.0f) {
                gaugeRatio = 1.0f;
            }
            if (gaugeRatio <= 0.0f) {
                gaugeRatio = 0.0f;
            }
        }
        x3_drawEntrySetScale(slot->label, (s32)gaugeRatio);
        gaugeValue = (f32)slot->pairCFirst;
        gaugeLimit = (f32)slot->pairCSecond;
        if (gaugeLimit == 0.0f) {
            gaugeRatio = 0.0f;
        } else {
            gaugeRatio = gaugeValue / gaugeLimit * 54.0f;
            if (gaugeRatio < 1.0f) {
                gaugeRatio = 1.0f;
            }
            if (gaugeRatio <= 0.0f) {
                gaugeRatio = 0.0f;
            }
        }
        x3_drawEntrySetScale(slot->labelB, (s32)gaugeRatio);
        gaugeValue = (f32)(slot->pairBFirst % 100);
        gaugeFull = 100.0f;
        if (slot->barMax == slot->barCount) {
            gaugeValue = gaugeFull;
        }
        if (gaugeFull == 0.0f) {
            gaugeRatio = 0.0f;
        } else {
            gaugeRatio = gaugeValue / gaugeFull * 47.0f;
            if (gaugeRatio < 1.0f) {
                gaugeRatio = 1.0f;
            }
            if (gaugeRatio <= 0.0f) {
                gaugeRatio = 0.0f;
            }
        }
        x3_njPlaneSetMode(&slot->planes[1].plane, 16);
        x3_njPlaneSetTint(&slot->planes[1].plane, 128.0f, 128.0f, 128.0f);
        x3_njPlaneSetLevel(&slot->planes[1].plane, 96.0f);
        x3_njPlaneSetSize(&slot->planes[1].plane, gaugeRatio, 15.0f);
        x3_njPlaneSetBounds(&slot->planes[1].plane, 0, 0, (s32)gaugeRatio, 15);
    }
    x3_njStringSetAlpha(slot->text, slot->level);
    for (planeIndex = 0; planeIndex < 10; planeIndex++) {
        x3_njPlaneSetLevel(&slot->planes[planeIndex].plane, slot->level);
    }
    slot->draw_count = 128 - slot->slideA * 42;
    if (slot->draw_count >= 128) {
        slot->draw_count = 128;
    }
    if (slot->draw_count <= 0) {
        slot->draw_count = 0;
    }
    slot->trailLevel = slot->slideB * 42;
    if (slot->trailLevel >= 128) {
        slot->trailLevel = 128;
    }
    if (slot->trailLevel <= 0) {
        slot->trailLevel = 0;
    }
    if (slot->displayMode == 0 && slot->slideA == 0) {
        alpha = slot->level;
    } else {
        alpha = slot->draw_count;
    }
    x3_drawEntrySetAlpha(slot->label, alpha);
    x3_drawEntrySetAlpha(slot->labelB, alpha);
    x3_drawEntrySetAlpha(slot->labelC, slot->level);
    /* kept: alpha is selected a second time here; removing this block changes the emitted order. */
    x3_njStringSetAlpha(slot->string2, slot->trailLevel);
    if (slot->displayMode == 0 && slot->slideA == 0) {
        alpha = slot->level;
    } else {
        alpha = slot->draw_count;
    }
    if (slot->barDecay != 0 && slot->pairAFirst > 0) {
        slot->barCount = slot->barCount - slot->barDecay;
        if (slot->barCount <= 0) {
            slot->barCount = 0;
        }
        x3_njPlaneSetOffset(&slot->planes[2].plane, slot->x + x3_gSlotLayoutTableB[22] + (slot->slideA * 6),
                         slot->y + x3_gSlotLayoutTableB[23]);
        x3_njPlaneSetMode(&slot->planes[2].plane, 2);
        x3_njPlaneSetTint(&slot->planes[2].plane, 128.0f, 128.0f, 128.0f);
        x3_njPlaneSetLevel(&slot->planes[2].plane, (f32)alpha);
        x3_njPlaneSetOffset(&slot->planes[0].plane, slot->anchor_x, slot->anchor_y);
        x3_njPlaneSetMode(&slot->planes[0].plane, 2);
        x3_njPlaneSetLevel(&slot->planes[0].plane, (f32)alpha);
        x3_njPlaneSetOffset(&slot->planes[1].plane,
                         slot->x + x3_gSlotLayoutTableB[20] + (4.0f - gPulseScale * 2.0f) + (slot->slideA * 6),
                         slot->y - x3_gSlotLayoutTableB[21] + (4.0f - gPulseScale * 2.0f));
        x3_njPlaneSetMode(&slot->planes[1].plane, 32);
        x3_njPlaneSetSize(&slot->planes[1].plane, gPulseScale * 4.0f + 24.0f, gPulseScale * 4.0f + 24.0f);
        x3_njPlaneSetTint(&slot->planes[1].plane, 95.0f, 255.0f, 227.0f);
        x3_njPlaneSetLevel(&slot->planes[1].plane, gPlaneLevel);
    } else {
        slot->anchor_x = slot->x + x3_gSlotLayoutTableB[10] + (slot->slideA * 6);
        slot->anchor_y = slot->y + 4.0f;
        x3_njPlaneSetOffset(&slot->planes[0].plane, slot->anchor_x, slot->anchor_y);
        x3_njPlaneSetMode(&slot->planes[0].plane, 2);
        x3_njPlaneSetLevel(&slot->planes[0].plane, (f32)alpha);
        x3_njPlaneSetOffset(&slot->planes[1].plane, slot->anchor_x, slot->anchor_y);
        x3_njPlaneSetMode(&slot->planes[1].plane, 16);
        x3_njPlaneSetTint(&slot->planes[1].plane, 128.0f, 128.0f, 128.0f);
        x3_njPlaneSetLevel(&slot->planes[1].plane, (f32)alpha);
        if (alpha > 96) {
            alpha = 96;
        }
        if (slot->barCount > 0) {
            x3_njPlaneSetOffset(&slot->planes[2].plane, slot->anchor_x, slot->anchor_y);
            x3_njPlaneSetMode(&slot->planes[2].plane, 2);
            x3_njPlaneSetTint(&slot->planes[2].plane, 96.0f, 96.0f, 96.0f);
            x3_njPlaneSetLevel(&slot->planes[2].plane, (f32)alpha);
        }
    }
    slot->badge_x = slot->x + x3_gSlotLayoutTableB[18] + (slot->slideA * 6);
    slot->badge_y = slot->y + x3_gSlotLayoutTableB[19];
    slot->prevMaskA = slot->maskA;
    slot->prevMaskB = slot->maskB;
}

typedef struct SlotRecordFifth {
    f32 x;                   /* 0x000 */
    f32 y;                   /* 0x004 */
    s32 pairFirst;           /* 0x008 */
    s32 pairSecond;          /* 0x00C */
    u8 text[0x100];          /* 0x010, njString object handle */
    f32 bubble_left;         /* 0x110 */
    f32 bubble_top;          /* 0x114 */
    f32 bubble_right;        /* 0x118 */
    f32 bubble_bottom;       /* 0x11C */
    s32 bubble_width;        /* 0x120 */
    u8 unk_124[0x4];         /* 0x124 */
    s32 pairAFirst;          /* 0x128 */
    s32 pairASecond;         /* 0x12C */
    s32 pairCFirst;          /* 0x130 */
    s32 pairCSecond;         /* 0x134 */
    s32 pairBFirst;          /* 0x138 */
    s32 pairBSecond;         /* 0x13C */
    s32 pairBFirstPercent;   /* 0x140 */
    u8 unk_144[0x4];         /* 0x144 */
    s32 pairBSecondPercent;  /* 0x148 */
    u8 unk_14C[0x4];         /* 0x14C */
    f32 home_x;              /* 0x150 */
    f32 home_y;              /* 0x154 */
    u8 unk_158[0x18];        /* 0x158 */
    f32 label_x;             /* 0x170 */
    f32 label_y;             /* 0x174 */
    u8 unk_178[0x8];         /* 0x178 */
    f32 anchor_x;            /* 0x180 */
    f32 anchor_y;            /* 0x184 */
    u8 unk_188[0x268];       /* 0x188 */
    u8 plane_right[0xC0];    /* 0x3F0, NjPlane */
    u8 plane_left[0xC0];     /* 0x4B0, NjPlane */
    u8 plane_strip[5][0xC0]; /* 0x570, five NjPlane records of stride 0xC0 */
    u8 plane_a[0x80];        /* 0x930, NjPlane (main/njPlane.h) */
    u8 unk_9B0[0x40];        /* 0x9B0 */
    u8 plane_b[0x80];        /* 0x9F0, NjPlane (main/njPlane.h) */
    u8 unk_A70[0x48];        /* 0xA70 */
    u8 label[0x58];          /* 0xAB8, draw entries of 0x1C bytes */
    u8 text2[0x100];         /* 0xB10, second string object handle */
    u8 *queue[40];           /* 0xC10 */
    u8 unk_CB0[0x4];         /* 0xCB0 */
    s32 on_screen;           /* 0xCB4 */
    s32 maskA;               /* 0xCB8 */
    s32 prevMaskA;           /* 0xCBC */
    s32 maskB;               /* 0xCC0 */
    s32 prevMaskB;           /* 0xCC4 */
    u8 unk_CC8[0x4];         /* 0xCC8 */
    s16 resetHalf;           /* 0xCCC */
    s16 level;               /* 0xCCE, clamped to 0..128 */
    s16 fade[5];             /* 0xCD0 */
    s16 modeTimer;           /* 0xCDA */
    s16 draw_count;          /* 0xCDC */
    s16 alpha;               /* 0xCDE */
    union {
        u16 modeWord; /* 0xCE0 */
        struct {
            s8 displayMode; /* 0xCE0 */
            s8 subMode;     /* 0xCE1 */
        };
    };
    u8 unk_CE2[0x5]; /* 0xCE2 */
    s8 resetByteA;   /* 0xCE7 */
    s8 resetByteB;   /* 0xCE8 */
    s8 blinkA;       /* 0xCE9 */
    s8 blinkB;       /* 0xCEA */
    u8 unk_CEB[0x5]; /* 0xCEB */
} SlotRecordFifth;

/* Target panel record as the SlotRecordFifth view used by targetPanelUpdate and its neighbours. */
#define gTargetPanelFifth (*(SlotRecordFifth *)&x3_gTargetPanel)

/* Scales current/maximum to a 60-step gauge length; values below 1.0 are raised to 1. */
static inline s32 gaugeScaleView(f32 current, s32 maximum) {
    f32 scale;

    scale = current / (f32)maximum * 60.0f;
    if (scale < 1.0f) {
        scale = 1.0f;
    }
    if (scale <= 0.0f) {
        scale = 0.0f;
    }
    return (s32)scale;
}

/* Per-frame update of the target panel (gTargetPanel, read through the SlotRecordFifth view):
 * blink counters, the label and gauge draws (compact when the flag is set), the effect queue from the mask bits,
 * the bubble planes and the reset counter. */
void x3_targetPanelUpdate(s8 compactLayout) {
    s32 i;
    s32 effectCount;
    s32 bubbleAlpha;
    s32 bubbleSteps;
    s32 fadeLevel;
    x3_u64 modeWord;
    f32 gaugeValue;

    gTargetPanelFifth.pairBFirstPercent = gTargetPanelFifth.pairBFirst / 100;
    gTargetPanelFifth.pairBSecondPercent = gTargetPanelFifth.pairBSecond / 100;
    modeWord = gTargetPanelFifth.modeWord;
    if (modeWord == 3) {
        gTargetPanelFifth.blinkA = 0;
        gTargetPanelFifth.blinkB = 0;
        gTargetPanelFifth.resetByteA = 0;
    }
    if (gTargetPanelFifth.subMode > 0 && gTargetPanelFifth.displayMode == 0) {
        gTargetPanelFifth.blinkB = 3;
    }
    if (gTargetPanelFifth.prevMaskA != gTargetPanelFifth.maskA ||
        gTargetPanelFifth.prevMaskB != gTargetPanelFifth.maskB) {
        gTargetPanelFifth.resetByteA = 0;
        gTargetPanelFifth.resetByteB = 0;
    }
    if (gTargetPanelFifth.displayMode == 3) {
        gTargetPanelFifth.blinkA += 1;
        if (gTargetPanelFifth.blinkA >= 4) {
            gTargetPanelFifth.blinkA = 3;
        }
        if (gTargetPanelFifth.resetByteB >= 0) {
            gTargetPanelFifth.blinkB += 1;
            if (gTargetPanelFifth.blinkB >= 31) {
                if (gTargetPanelFifth.resetByteB > 0) {
                    gTargetPanelFifth.blinkB = 0;
                    gTargetPanelFifth.resetByteA += 1;
                    if (gTargetPanelFifth.resetByteB < gTargetPanelFifth.resetByteA) {
                        gTargetPanelFifth.resetByteA = 0;
                    }
                } else {
                    gTargetPanelFifth.blinkB = 30;
                }
            }
        }
    } else {
        gTargetPanelFifth.blinkA -= 1;
        if (gTargetPanelFifth.blinkA < 0) {
            gTargetPanelFifth.blinkA = 0;
        }
        gTargetPanelFifth.blinkB -= 1;
        if (gTargetPanelFifth.blinkB < 0) {
            gTargetPanelFifth.blinkB = 0;
        }
    }
    if (compactLayout != 0) {
        x3_drawEntrySetLength(gTargetPanelFifth.label, 60);
        x3_drawEntrySetPosition(gTargetPanelFifth.label, (s32)(gTargetPanelFifth.x - 30.0f),
                             (s32)(gTargetPanelFifth.y - 45.0f));
        gaugeValue = (f32)gTargetPanelFifth.pairAFirst;
        x3_drawEntrySetScale(gTargetPanelFifth.label, gaugeScaleView(gaugeValue, gTargetPanelFifth.pairASecond));
        gaugeValue = (f32)gTargetPanelFifth.pairCFirst;
        x3_drawEntrySetScale(&gTargetPanelFifth.label[0x1C], gaugeScaleView(gaugeValue, gTargetPanelFifth.pairCSecond));
    } else {
        x3_drawEntrySetLength(gTargetPanelFifth.label, 60);
        x3_drawEntrySetPosition(gTargetPanelFifth.label, (s32)(gTargetPanelFifth.x - 30.0f),
                             (s32)(gTargetPanelFifth.y - 50.0f));
        gaugeValue = (f32)gTargetPanelFifth.pairAFirst;
        x3_drawEntrySetScale(gTargetPanelFifth.label, gaugeScaleView(gaugeValue, gTargetPanelFifth.pairASecond));
        gaugeValue = (f32)gTargetPanelFifth.pairCFirst;
        x3_drawEntrySetScale(&gTargetPanelFifth.label[0x1C], gaugeScaleView(gaugeValue, gTargetPanelFifth.pairCSecond));
        x3_drawEntrySetLength(&gTargetPanelFifth.label[0x38], 60);
        x3_drawEntrySetPosition(&gTargetPanelFifth.label[0x38], (s32)(gTargetPanelFifth.x - 30.0f),
                             (s32)(gTargetPanelFifth.y - 40.0f));
        gaugeValue = (f32)gTargetPanelFifth.pairBFirst;
        x3_drawEntrySetScale(&gTargetPanelFifth.label[0x38], gaugeScaleView(gaugeValue, gTargetPanelFifth.pairBSecond));
    }
    gTargetPanelFifth.alpha = gTargetPanelFifth.blinkB * 42;
    if (gTargetPanelFifth.alpha >= 128) {
        gTargetPanelFifth.alpha = 128;
    }
    if (gTargetPanelFifth.alpha <= 0) {
        gTargetPanelFifth.alpha = 0;
    }
    x3_njStringSetAlpha(gTargetPanelFifth.text2, gTargetPanelFifth.alpha);
    effectCount = 0;
    for (i = 0; i < 24; i++) {
        if ((gTargetPanelFifth.maskA >> i) & 1) {
            gTargetPanelFifth.queue[effectCount++] = x3_battlePairEntryTextGet(1, i, 0);
        }
    }
    for (i = 0; i < 16; i++) {
        if ((gTargetPanelFifth.maskB >> i) & 1) {
            gTargetPanelFifth.queue[effectCount++] = x3_battlePairEntryTextGet(0, i, 0);
        }
    }
    gTargetPanelFifth.resetByteB = effectCount - 1;
    if (effectCount <= 0 && gTargetPanelFifth.pairAFirst > 0) {
        gTargetPanelFifth.queue[0] = x3_stringTableGet(65);
        gTargetPanelFifth.resetByteB = 0;
    }
    ((void (*)(void *, f32, f32))x3_njStringSetPosition)(
        gTargetPanelFifth.text2, gTargetPanelFifth.home_x + (f32)((3 - gTargetPanelFifth.blinkA) * 6),
        gTargetPanelFifth.home_y + 80.0f - 34.0f);
    if (gTargetPanelFifth.resetByteB >= 0) {
        x3_njStringSetLineText(gTargetPanelFifth.text2, (s32)gTargetPanelFifth.queue[gTargetPanelFifth.resetByteA]);
    } else {
        x3_njStringSetLineText(gTargetPanelFifth.text2, 0);
    }
    bubbleAlpha = gTargetPanelFifth.resetHalf * 16;
    bubbleSteps = gTargetPanelFifth.resetHalf;
    if (bubbleAlpha > 128) {
        bubbleAlpha = 128;
    }
    if (gTargetPanelFifth.resetHalf >= 7) {
        bubbleSteps = 6;
    }
    if (bubbleAlpha < 0) {
        bubbleAlpha = 0;
    }
    if (gTargetPanelFifth.subMode == 3 && gTargetPanelFifth.displayMode < 2) {
        gTargetPanelFifth.modeTimer = 0;
    }
    for (i = 0; i < 5; i++) {
        if (gTargetPanelFifth.displayMode < 3) {
            gTargetPanelFifth.fade[i] = 0;
        } else {
            gTargetPanelFifth.fade[i] = 96;
        }
        if (gTargetPanelFifth.fade[i] > 96) {
            gTargetPanelFifth.fade[i] = 96;
        }
        if (gTargetPanelFifth.fade[i] < 0) {
            gTargetPanelFifth.fade[i] = 0;
        }
        fadeLevel = gTargetPanelFifth.fade[i];
        if (fadeLevel > 64) {
            fadeLevel = 64;
        }
        x3_njPlaneSetTint((NjPlane *)gTargetPanelFifth.plane_strip[i], 128.0f, 128.0f, 128.0f);
        x3_njPlaneSetLevel((NjPlane *)gTargetPanelFifth.plane_strip[i], (f32)fadeLevel);
    }
    x3_njPlaneSetOffset((NjPlane *)gTargetPanelFifth.plane_left,
                     gTargetPanelFifth.bubble_left - 8.0f - (f32)(6 - bubbleSteps),
                     gTargetPanelFifth.bubble_top - 1.0f);
    x3_njPlaneSetTint((NjPlane *)gTargetPanelFifth.plane_left, 128.0f, 128.0f, 128.0f);
    x3_njPlaneSetLevel((NjPlane *)gTargetPanelFifth.plane_left, (f32)bubbleAlpha);
    x3_njPlaneSetOffset((NjPlane *)gTargetPanelFifth.plane_right,
                     gTargetPanelFifth.bubble_right - 8.0f + (f32)(6 - bubbleSteps),
                     gTargetPanelFifth.bubble_bottom - 1.0f);
    x3_njPlaneSetTint((NjPlane *)gTargetPanelFifth.plane_right, 128.0f, 128.0f, 128.0f);
    x3_njPlaneSetLevel((NjPlane *)gTargetPanelFifth.plane_right, (f32)bubbleAlpha);
    gTargetPanelFifth.resetHalf += 1;
    if (gTargetPanelFifth.displayMode < 2) {
        gTargetPanelFifth.modeTimer += 1;
    }
    if (gTargetPanelFifth.modeTimer >= 101) {
        gTargetPanelFifth.modeTimer = 100;
    }
    if (gTargetPanelFifth.resetHalf >= 101) {
        gTargetPanelFifth.resetHalf = 100;
    }
    gTargetPanelFifth.prevMaskA = gTargetPanelFifth.maskA;
    gTargetPanelFifth.prevMaskB = gTargetPanelFifth.maskB;
}

/* Clears the target panel's reset half and bytes, calls targetPanelUpdate(0), then zeroes 40
   words of its label. */
void x3_targetPanelReset(void) {
    SlotRecord *targetPanel;
    s32 *cursor;
    s32 clearedWordCount;

    targetPanel = x3_gTargetPanel;
    targetPanel->resetHalf = 0;
    x3_targetPanelUpdate(0);
    targetPanel->resetByteA = 0;
    targetPanel->resetByteB = 0;
    cursor = &((s32 *)targetPanel->label)[0x7D];
    for (clearedWordCount = 0; clearedWordCount < 40; clearedWordCount++) {
        *cursor = 0;
        cursor -= 1;
    }
}

s32 x3_gSlotLayoutTableA[24] = {248, 341, 248, 366, 248, 391, 109, 3,  108, 13, 180, 3,
                             179, 13,  48,  13,  100, 0,   240, 11, 172, 0,  232, 0};

s32 x3_gSlotLayoutTableB[24] = {220, 341, 220, 366, 220, 391, 121, 3, 120, 13, 201, 4,
                             112, 0,   272, 11,  193, 0,   252, 3, 225, 5,  208, 2};

/* ---- head of former main/tu364.c ---- */
typedef unsigned short u16;

/* State A of the package (gMrPackStateBlock): the words the package code reads and clears. Its ten 0x18-byte entries
 * start at +0x750. */
typedef struct CommandListAState {
    unsigned char unmodeled_0000[0x840];
    s32 pendingValue;       /* +0x840: returned by commandListGetPendingValue while enabled */
    s32 frameCounter;       /* +0x844 */
    s32 stageCounter;       /* +0x848 */
    s32 currentEntryNumber; /* +0x84C: index of the current entry (0x18-byte entries from +0) */
    s32 enabled;            /* +0x850 */
} CommandListAState;

/* Nj plane registry (gNjPlaneRegistryStorage), the package mode B state. Its 0x18-byte entries start at +0x103F0. */
typedef struct CommandListBRegistry {
    unsigned char unmodeled_0000[0x103F0];
    unsigned char packEntries[0xC00]; /* +0x103F0: cleared by commandListArmModeA with memset */
    unsigned char unmodeled_10ff0[0x11690 - 0x10FF0];
    s32 pendingValue;    /* +0x11690: returned by commandListGetPendingValue while enabled */
    s32 unmodeled_11694; /* +0x11694: cleared by the state reset */
    s32 unmodeled_11698; /* +0x11698: cleared by the state reset */
    s32 unmodeled_1169C; /* +0x1169C: cleared by the state reset */
    s32 unk_116A0;
    s32 enabled; /* +0x116A4 */
} CommandListBRegistry;

extern s32 mrPackModeAActive[];
extern s32 x3_gMrPackPendingRequests[3];
extern s32 mrPackStatusLatch[];
extern s32 x3_mrPackModeBActive[];
extern u16 gPadDirectionPressed[];
extern s32 x3_gNjPlaneRegistryStorage[];

#define gCommandListAState (*(CommandListAState *)x3_gMrPackStateBlock)
#define gCommandListBRegistry (*(CommandListBRegistry *)x3_gNjPlaneRegistryStorage)

void x3_commandListStateAInit(void);
/* merge: prototype of the definition below */
void x3_njPlaneBlockInit(void);
void x3_njPlaneNoopStep(void);
/* merge: prototype of the definition below */
s32 x3_hudTextLoad();

/* ---- former main/tu364.c ---- */
void x3_commandListSystemInit(void) {
    x3_hudTextLoad();
    x3_commandListStateAInit();
    x3_njPlaneBlockInit();
    x3_njPlaneNoopStep();
}

void x3_commandListModeALayout(void);
/* merge: prototype of the definition below */
void x3_commandListModeBLayout(void);

/* merge: prototype of the definition below */
void x3_commandListUpdateModes(void) {
    if (mrPackModeAActive[0] != 0) {
        x3_commandListModeALayout();
    }
    if (x3_mrPackModeBActive[0] != 0) {
        x3_commandListModeBLayout();
    }
}

void x3_commandListModeBFadeOut(void);

/* merge: prototype of the definition below */
void x3_commandListTickModeBOff(void) {
    if (x3_mrPackModeBActive[0] == 0) {
        x3_commandListModeBFadeOut();
    }
}

void x3_commandListModeBDraw(void);

/* Draws mode B when it is active. */
void x3_commandListTickModeB(void) {
    if (x3_mrPackModeBActive[0] != 0) {
        x3_commandListModeBDraw();
    }
}

/* Clears the command list pending flag byte (gMrPackPendingRequests). */
void x3_commandListClearPendingFlag(void) {
    x3_gMrPackPendingRequests[0] = 0;
}

typedef struct CommandListAEntry {
    s32 word0;
    const char *sheetText; /* +0x04: the text commandListCurrentValue returns for the current entry */
    s32 word2;
    s32 word3;
    s32 word4;
    s32 word5;
} CommandListAEntry;

typedef struct CommandListAStateView {
    unsigned char unmodeled_0000[0x750];
    CommandListAEntry entries[10];
    s32 pendingValue;       /* +0x840: returned by commandListGetPendingValue while enabled */
    s32 unmodeled_844;      /* +0x844: cleared by the state reset */
    s32 unmodeled_848;      /* +0x848: cleared by the state reset */
    s32 currentEntryNumber; /* +0x84C: index of the current entry (0x18-byte entries from +0) */
    s32 enabled;            /* +0x850 */
} CommandListAStateView;

#define gCommandListAStateView (*(CommandListAStateView *)x3_gMrPackStateBlock)

/* Appends one 0x18-byte entry to the mode A pack list (gCommandListAStateView.entries) while fewer than 10 are
 * pending; word2 and word3 are written as 0 and the pending count grows by one. */
void x3_commandListModeAAppendEntry(s32 *packSourceWords) {
    s32 packEntryHeadWord;
    s32 packEntryTailWord;
    s32 packEntryIndex = gCommandListAStateView.pendingValue;

    if (packEntryIndex < 10) {
        packEntryHeadWord = packSourceWords[0];
        packEntryTailWord = packSourceWords[4];
        gCommandListAStateView.entries[packEntryIndex].word2 = 0;
        gCommandListAStateView.entries[packEntryIndex].word0 = packEntryHeadWord;
        gCommandListAStateView.entries[packEntryIndex].sheetText = (void *)packSourceWords[1];
        /* kept: each field write rereads pendingValue in its own block; one shared read changes the emitted order. */
        {
            s32 pendingEntryIndexA = gCommandListAStateView.pendingValue;
            gCommandListAStateView.entries[pendingEntryIndexA].word3 = 0;
        }
        {
            s32 pendingEntryIndexB = gCommandListAStateView.pendingValue;
            gCommandListAStateView.entries[pendingEntryIndexB].word5 = packSourceWords[5];
            gCommandListAStateView.entries[pendingEntryIndexB].word4 = packEntryTailWord;
        }
        {
            s32 nextPendingValue = gCommandListAStateView.pendingValue;
            gCommandListAStateView.pendingValue = nextPendingValue + 1;
        }
    }
}

/* Clears the command list status latch byte (mrPackStatusLatch). */
void x3_commandListClearStatusLatch(void) {
    mrPackStatusLatch[0] = 0;
}

typedef struct CommandListAEntryView {
    void *word0;
    /* +0x04: the text commandListCurrentValue returns for the current entry. Typed const char *,
     * commandListModeBAppendEntry copies the entry words in another order. */
    void *sheetText;
    s32 word2;
    s32 word3;
    void *word4;
    s32 word5;
} CommandListAEntryView;

typedef struct CommandListBRegistryView {
    unsigned char unmodeled_0000[0x103F0];
    CommandListAEntryView packEntries[128]; /* +0x103F0: cleared by commandListArmModeA with memset */
    unsigned char unmodeled_10ff0[0x11690 - 0x10FF0];
    s32 pendingValue;    /* +0x11690: returned by commandListGetPendingValue while enabled */
    s32 unmodeled_11694; /* +0x11694: cleared by the state reset */
    s32 unmodeled_11698; /* +0x11698: cleared by the state reset */
    s32 unmodeled_1169C; /* +0x1169C: cleared by the state reset */
    unsigned char unmodeled_116a0[0x116A4 - 0x116A0];
    s32 enabled; /* +0x116A4 */
} CommandListBRegistryView;

#define gCommandListBRegistryView (*(CommandListBRegistryView *)x3_gNjPlaneRegistryStorage)

/* Appends one entry (word0..word5) of the package source to the mode B list (gCommandListBRegistryView.packEntries)
 * while fewer than 128 are pending. */
void x3_commandListModeBAppendEntry(CommandListAEntryView *packSourceEntry) {
    void *packEntryHeadPointer;
    s32 packEntryFlagWord;
    void *packEntryTailPointer;
    s32 packEntryIndex = gCommandListBRegistryView.pendingValue;

    if (packEntryIndex < 128) {
        packEntryFlagWord = packSourceEntry->word2;
        packEntryHeadPointer = packSourceEntry->word0;
        gCommandListBRegistryView.packEntries[packEntryIndex].word2 = packEntryFlagWord;
        gCommandListBRegistryView.packEntries[packEntryIndex].word0 = packEntryHeadPointer;
        packEntryTailPointer = packSourceEntry->word4;
        gCommandListBRegistryView.packEntries[packEntryIndex].sheetText = packSourceEntry->sheetText;
        /* kept: each field write rereads pendingValue in its own block; one shared read changes the emitted order. */
        {
            s32 pendingEntryIndexA = gCommandListBRegistryView.pendingValue;
            gCommandListBRegistryView.packEntries[pendingEntryIndexA].word3 = packSourceEntry->word3;
        }
        {
            s32 pendingEntryIndexB = gCommandListBRegistryView.pendingValue;
            gCommandListBRegistryView.packEntries[pendingEntryIndexB].word5 = packSourceEntry->word5;
            gCommandListBRegistryView.packEntries[pendingEntryIndexB].word4 = packEntryTailPointer;
        }
        {
            s32 nextPendingValue = gCommandListBRegistryView.pendingValue;
            gCommandListBRegistryView.pendingValue = nextPendingValue + 1;
        }
    }
}

/* Arms pack mode B the first time it is called while disabled: enables the registry, clears its three state
 * words and deactivates mode A. */
void x3_commandListArmModeB(void) {
    if (gCommandListBRegistry.enabled == 0) {
        /* kept: the local pointer and the do/while(0) decide the emitted order. */
        s32 *modeAActive = mrPackModeAActive;

        gCommandListBRegistry.enabled = 1;
        do {
            gCommandListBRegistry.unmodeled_1169C = 0;
            gCommandListBRegistry.unmodeled_11698 = 0;
            gCommandListBRegistry.unmodeled_11694 = 0;
        } while (0);
        *modeAActive = 0;
    }
}


/* Arms mode A: when the njPlane registry is enabled, disables it, sets mode A active and
   clears its 0xC00-byte pack entries. */
void x3_commandListArmModeA(void) {
    if (gCommandListBRegistry.enabled != 0) {
        gCommandListBRegistry.enabled = 0;
        mrPackModeAActive[0] = 1;
        memset(gCommandListBRegistry.packEntries, 0, 0xC00);
    }
}

s32 x3_commandListStateAIndexGet();
s32 x3_njPlaneCurrentGet();

/* Returns the current pack value: mode A's table entry when mode A is enabled, else the
   njPlane registry entry when enabled, else 0. */
const char *x3_commandListCurrentValue(void) {
    const char *currentPackValue;

    currentPackValue = 0;
    if (gCommandListAState.enabled != 0) {
        currentPackValue = gCommandListAStateView.entries[x3_commandListStateAIndexGet()].sheetText;
    } else {
        if (gCommandListBRegistry.enabled != 0) {
            currentPackValue = gCommandListBRegistryView.packEntries[x3_njPlaneCurrentGet()].sheetText;
        }
    }
    return currentPackValue;
}

void x3_commandListStateASeek(s32 requestedValue);
void x3_commandListModeBSplitWindow(s32 limit);

/* Seeks mode A to requestedValue, or splits mode B's window at requestedValue when mode B is
   active. */
void x3_commandListStepCurrent(s32 requestedValue) {
    if (mrPackModeAActive[0] != 0) {
        x3_commandListStateASeek(requestedValue);
        return;
    }
    if (!(x3_mrPackModeBActive[0] != 0)) {
        return;
    }
    {
        x3_commandListModeBSplitWindow(requestedValue);
    }
}

/* Returns the current pack id: the mode A state index, or the njPlane current value in mode B,
   else 0. */
s32 x3_commandListGetCurrentId(void) {
    s32 currentPackId;

    currentPackId = 0;
    if (mrPackModeAActive[0] != 0) {
        currentPackId = x3_commandListStateAIndexGet();
    } else if (x3_mrPackModeBActive[0] != 0) {
        currentPackId = x3_njPlaneCurrentGet();
    }
    return currentPackId;
}

s32 x3_stateATailValueGet();
s32 x3_commandListModeBSelectedValue();

/* Returns the current pack field: the mode A tail value, or the mode B selected value, else 0. */
s32 x3_commandListGetCurrentField(void) {
    s32 currentPackField;

    currentPackField = 0;
    if (mrPackModeAActive[0] != 0) {
        currentPackField = x3_stateATailValueGet();
    } else if (x3_mrPackModeBActive[0] != 0) {
        currentPackField = x3_commandListModeBSelectedValue();
    }
    return currentPackField;
}

/* Clears mode A's current entry, stage and frame counters and the three njPlane registry words
   at 0x11694..0x1169C. */
void x3_commandListClearStates(void) {
    gCommandListAState.currentEntryNumber = 0;
    gCommandListAState.stageCounter = 0;
    gCommandListAState.frameCounter = 0;
    gCommandListBRegistry.unmodeled_1169C = 0;
    gCommandListBRegistry.unmodeled_11698 = 0;
    gCommandListBRegistry.unmodeled_11694 = 0;
}

/* Clears mode A's current entry, stage and frame counters. */
void x3_commandListClearStateA(void) {
    gCommandListAState.currentEntryNumber = 0;
    gCommandListAState.stageCounter = 0;
    gCommandListAState.frameCounter = 0;
}

/* Clears the three njPlane registry words at 0x11694..0x1169C. */
void x3_commandListClearStateB(void) {
    gCommandListBRegistry.unmodeled_1169C = 0;
    gCommandListBRegistry.unmodeled_11698 = 0;
    gCommandListBRegistry.unmodeled_11694 = 0;
}

void x3_commandListStateAStepStage(void);
/* merge: prototype of the definition below */
void x3_commandListModeBClampWindow(void);

/* merge: prototype of the definition below */
void x3_commandListFinishCurrent(void) {
    if (mrPackModeAActive[0] != 0) {
        x3_commandListStateAStepStage();
        return;
    }
    if (!(x3_mrPackModeBActive[0] != 0)) {
        return;
    }
    {
        x3_commandListModeBClampWindow();
    }
}

s32 x3_commandListStateAStepBack();
void x3_commandListModeBShrinkWindow(void);

/* merge: prototype of the definition below */
void x3_commandListFlushCurrent(void) {
    if (mrPackModeAActive[0] != 0) {
        x3_commandListStateAStepBack();
        return;
    }
    if (!(x3_mrPackModeBActive[0] != 0)) {
        return;
    }
    {
        x3_commandListModeBShrinkWindow();
    }
}

typedef struct CommandListAEntryAlt {
    s32 word0;
    const char *sheetText; /* +0x04: the text commandListCurrentValue returns for the current entry */
    s32 word2;
    s32 word3;
    s32 word4;
    s32 word5;
} CommandListAEntryAlt;

typedef struct CommandListAStateAlt {
    unsigned char unmodeled_0000[0x750];
    CommandListAEntryAlt entries[10];
    s32 pendingValue;       /* +0x840: returned by commandListGetPendingValue while enabled */
    s32 unmodeled_844;      /* +0x844: cleared by the state reset */
    s32 unmodeled_848;      /* +0x848: cleared by the state reset */
    s32 currentEntryNumber; /* +0x84C: index of the current entry (0x18-byte entries from +0) */
    s32 enabled;            /* +0x850 */
} CommandListAStateAlt;

typedef struct CommandListBRegistryAlt {
    unsigned char unmodeled_0000[0x103F0];
    CommandListAEntryAlt packEntries[128]; /* +0x103F0: cleared by commandListArmModeA with memset */
    unsigned char unmodeled_10ff0[0x11690 - 0x10FF0];
    s32 pendingValue;    /* +0x11690: returned by commandListGetPendingValue while enabled */
    s32 unmodeled_11694; /* +0x11694: cleared by the state reset */
    s32 unmodeled_11698; /* +0x11698: cleared by the state reset */
    s32 unmodeled_1169C; /* +0x1169C: cleared by the state reset */
    unsigned char unmodeled_116a0[0x116A4 - 0x116A0];
    s32 enabled; /* +0x116A4 */
} CommandListBRegistryAlt;

#define gCommandListAStateAlt (*(CommandListAStateAlt *)x3_gMrPackStateBlock)
#define gCommandListBRegistryAlt (*(CommandListBRegistryAlt *)x3_gNjPlaneRegistryStorage)

void x3_commandListModeBResetWindow(void);
void x3_commandListTickStateA(void);

/* Mode A step: while mode A is enabled it writes the state A words 0x844..0x84C from the pending count and
 * clears the three registry mode B words; otherwise it calls commandListModeBResetWindow while mode B is active. */
void x3_commandListTickStateA(void) {
    s32 pendingValue;

    if (gCommandListAStateAlt.enabled != 0) {
        s32 nextStageCounter;

        pendingValue = gCommandListAStateAlt.pendingValue;
        nextStageCounter = pendingValue - 3;
        gCommandListAStateAlt.unmodeled_844 = 2;
        gCommandListAStateAlt.unmodeled_848 = nextStageCounter;
        gCommandListAStateAlt.currentEntryNumber = pendingValue - 1;
        gCommandListBRegistryAlt.unmodeled_1169C = 0;
        gCommandListBRegistryAlt.unmodeled_11698 = 0;
        gCommandListBRegistryAlt.unmodeled_11694 = 0;
    } else if (x3_mrPackModeBActive[0] != 0) {
        x3_commandListModeBResetWindow();
    }
}

s32 x3_commandListGetCurrentId(void);
s32 x3_commandListModeACountdown();
void x3_commandListModeBStep(void);

/* merge: prototype of the definition below */
void x3_commandListUpdateByState(void) {
    if (x3_commandListGetCurrentId() == 0) {
        if (gPadDirectionPressed[0] & 0x1000) {
            x3_commandListTickStateA();
            return;
        }
        return;
    }
    if (mrPackModeAActive[0] != 0) {
        x3_commandListModeACountdown();
        return;
    }
    if (x3_mrPackModeBActive[0] == 0) {
        return;
    }
    x3_commandListModeBStep();
}

#define gCommandListAStateLocal (*(CommandListAStateAlt *)x3_gMrPackStateBlock)
#define gCommandListBRegistryLocal (*(CommandListBRegistryAlt *)x3_gNjPlaneRegistryStorage)

void x3_commandListModeAAdvance(void);
void x3_commandListModeBAdvance(void);

/* Per-frame check of the active pack mode (A, else B): when the current id is the last pending entry and pad
 * bit 0x4000 of gPadDirectionPressed[0] is set the state is cleared, otherwise the mode advances. */
void x3_commandListCheckCurrentEntry(void) {
    if (gCommandListAStateLocal.enabled != 0) {
        if (x3_commandListGetCurrentId() == gCommandListAStateLocal.pendingValue - 1) {
            if (gPadDirectionPressed[0] & 0x4000) {
                x3_commandListClearStateA();
            }
        } else {
            x3_commandListModeAAdvance();
        }
    } else if (gCommandListBRegistryLocal.enabled != 0) {
        if (x3_commandListGetCurrentId() == gCommandListBRegistryLocal.pendingValue - 1) {
            if (gPadDirectionPressed[0] & 0x4000) {
                x3_commandListClearStateB();
            }
        } else {
            x3_commandListModeBAdvance();
        }
    }
}

void x3_commandListModeBUpdateSteps(void);

/* Runs the mode B update steps when mode B is active. */
void x3_commandListUpdateModeB(void) {
    if (x3_mrPackModeBActive[0] != 0) {
        x3_commandListModeBUpdateSteps();
    }
}

void x3_commandListModeBRefreshSteps(void);

/* Runs the mode B refresh steps when mode B is active. */
void x3_commandListRefreshModeB(void) {
    if (x3_mrPackModeBActive[0] != 0) {
        x3_commandListModeBRefreshSteps();
    }
}

/* Returns mode A's pending value when mode A is enabled, else the njPlane registry pending
   value when enabled, else 0. */
s32 x3_commandListGetPendingValue(void) {
    if (gCommandListAState.enabled != 0) {
        return gCommandListAState.pendingValue;
    }
    if (!(gCommandListBRegistry.enabled != 0)) {
        return 0;
    }
    return gCommandListBRegistry.pendingValue;
}

extern s32 mrPackModeAActive[1];
extern s32 x3_gStateSlotLevels[7];
extern s32 x3_gNjPlaneRegistryStorage[12];
extern s32 x3_gNjPlaneBlockStorage[192];

/* ---- head of former main/tu365.c ---- */
typedef struct CommandListATimers {
    s32 unmodeled_0000;       /* +0x000 */
    float unmodeledFloat0004; /* +0x004: set to 321.0 by the state reset */
    unsigned char unmodeled_0008[0x840 - 8];
    s32 pendingValue;       /* +0x840 */
    s32 frameCounter;       /* +0x844 */
    s32 stageCounter;       /* +0x848 */
    s32 currentEntryNumber; /* +0x84C */
    s32 enabled;            /* +0x850 */
    s32 unmodeled_0854;     /* +0x854 */
    s32 unmodeled_0858;     /* +0x858 */
    s32 unmodeled_085C;     /* +0x85C */
    s32 unmodeled_0860;     /* +0x860 */
} CommandListATimers;

extern s32 x3_gMrPackStateAPlanes[88];
extern s32 x3_gMrPackStateAResetBlock[60];
/* merge: declared above: s32 njPlaneInit(); */
/* merge: declared above: s32 njPlaneSetMode(); */
s32 x3_subHostInit();

/* ---- former main/tu365.c ---- */
/* Initialises pack state A: the three plane records of the timers block, the offset plane and the
 * state words (enabled, the 321.0 float, the counters and the reset words). */
void x3_commandListStateAInit(void) {
    s32 *entryPlane;
    s32 entryPlanesLeft;
    CommandListATimers *packStateA;

    x3_njPlaneInit(x3_gMrPackStateAPlanes);
    entryPlane = x3_gMrPackStateAPlanes + 96;
    entryPlanesLeft = 2;
    do {
        x3_subHostInit(entryPlane, 14);
        entryPlane = entryPlane + 120;
        entryPlanesLeft -= 1;
    } while (entryPlanesLeft >= 0);
    memset(x3_gMrPackStateAResetBlock, 0, 240);
    x3_njPlaneSetMode(x3_gMrPackStateAResetBlock - 456, 2);
    packStateA = (CommandListATimers *)((unsigned char *)x3_gMrPackStateAResetBlock - 1872);
    packStateA->enabled = 1;
    packStateA->unmodeledFloat0004 = 321.0f;
    packStateA->pendingValue = 0;
    packStateA->frameCounter = 0;
    packStateA->stageCounter = 0;
    packStateA->currentEntryNumber = 0;
    packStateA->unmodeled_0000 = 0;
    packStateA->unmodeled_0854 = 0;
    packStateA->unmodeled_0858 = 0;
    packStateA->unmodeled_085C = 0;
    packStateA->unmodeled_0860 = 0;
}

typedef struct CommandListEntry {
    s32 textId; /* +0x00 */
    unsigned char unmodeled_04[0x0C];
    s32 highlighted; /* +0x10 */
    s32 value;       /* +0x14 */
} CommandListEntry;

typedef struct CommandListATimersView {
    float originX; /* +0x000 */
    float originY; /* +0x004 */
    unsigned char unmodeled_0008[0x10 - 8];
    float slotPosition[4][2];     /* +0x010: x, y of the offset plane and of the three entry planes */
    s32 offsetPlane[96];          /* +0x030 */
    s32 entryPlanes[3][120];      /* +0x1B0: 0x1E0 bytes each */
    CommandListEntry entries[10]; /* +0x750 */
    s32 pendingValue;             /* +0x840 */
    s32 frameCounter;             /* +0x844 */
    s32 stageCounter;             /* +0x848 */
    s32 currentEntryNumber;       /* +0x84C */
    s32 enabled;                  /* +0x850 */
    s32 resetWord0854;            /* +0x854 */
    s32 resetWord0858;            /* +0x858 */
    s32 resetWord085C;            /* +0x85C */
    s32 resetWord0860;            /* +0x860 */
} CommandListATimersView;

#define gCommandListATimers (*(CommandListATimersView *)x3_gMrPackStateBlock)

/* Stores origin + offset for slot index, clamping offset to the limits gHudOffsetLimits[index]; returns 1 when the
 * clamped offset sits exactly on both limits. */
s32 x3_hudSlotOffsetClamp(s32 index, FloatPair offset) {
    if (offset.x > x3_gHudOffsetLimits[index * 2]) {
        offset.x = x3_gHudOffsetLimits[index * 2];
    }
    if (offset.y > x3_gHudOffsetLimits[index * 2 + 1]) {
        offset.y = x3_gHudOffsetLimits[index * 2 + 1];
    }
    gCommandListATimers.slotPosition[index][0] = gCommandListATimers.originX + offset.x;
    gCommandListATimers.slotPosition[index][1] = gCommandListATimers.originY + offset.y;
    if (offset.x == x3_gHudOffsetLimits[index * 2] && offset.y == x3_gHudOffsetLimits[index * 2 + 1]) {
        return 1;
    }
    return 0;
}

extern s32 x3_gStateSlotLevels[];

/* Stores value clamped to 0..0x80 in slot index; returns 1 when it was above 0x80. */
s32 x3_stateSlotStoreClamped(s32 index, s32 unclampedValue) {
    s32 overflowed;
    s32 clampedValue;

    clampedValue = unclampedValue;
    overflowed = 0;
    if (clampedValue >= 0x81) {
        clampedValue = 0x80;
        overflowed = 1;
    }
    if (clampedValue < 0) {
        clampedValue = 0;
        overflowed = 0;
    }
    x3_gStateSlotLevels[index] = clampedValue;
    return overflowed;
}

typedef struct CommandListATimersAlt {
    s32 resetWord0000;    /* +0x000: cleared by the state reset */
    float resetFloat0004; /* +0x004: set to 321.0 by the state reset */
    unsigned char unmodeled_0008[0x840 - 8];
    s32 pendingValue;       /* +0x840 */
    s32 frameCounter;       /* +0x844 */
    s32 stageCounter;       /* +0x848 */
    s32 currentEntryNumber; /* +0x84C */
    s32 enabled;            /* +0x850 */
    s32 resetWord0854;      /* +0x854 */
    s32 resetWord0858;      /* +0x858 */
    s32 resetWord085C;      /* +0x85C */
    s32 resetWord0860;      /* +0x860 */
} CommandListATimersAlt;

#define gCommandListATimersView (*(CommandListATimersAlt *)x3_gMrPackStateBlock)

/* Seeks state A to requestedValue, clamped to the last pending entry: the stage counter takes up to
 * pending - 3 and the frame counter the rest; the current entry number is their sum. */
void x3_commandListStateASeek(s32 requestedValue) {
    if (gCommandListATimersView.pendingValue - 1 < requestedValue) {
        requestedValue = gCommandListATimersView.pendingValue - 1;
    }
    if (gCommandListATimersView.pendingValue < 4) {
        gCommandListATimersView.frameCounter = requestedValue;
        gCommandListATimersView.stageCounter = 0;
    } else if (requestedValue < gCommandListATimersView.pendingValue - 3) {
        gCommandListATimersView.stageCounter = requestedValue;
        gCommandListATimersView.frameCounter = 0;
    } else {
        gCommandListATimersView.stageCounter = gCommandListATimersView.pendingValue - 3;
        gCommandListATimersView.frameCounter = requestedValue - (gCommandListATimersView.pendingValue - 3);
    }
    gCommandListATimersView.currentEntryNumber =
        gCommandListATimersView.stageCounter + gCommandListATimersView.frameCounter;
}

extern s32 gMrPackStateAIndex[];

/* Returns the mode A state index (gMrPackStateAIndex[0]). */
s32 x3_commandListStateAIndexGet(void) {
    return gMrPackStateAIndex[0];
}

/* The state A block at gMrPackStateBlock is an array of 32-bit words; its 0x18-byte slots are six words each. */
#define STATE_A_TAIL_INDEX_WORD 0x213 /* byte 0x84C */
#define STATE_A_SLOT_WORDS 6
#define STATE_A_VALUE_WORD 0x1D9 /* byte 0x764 inside a slot */

/* Reads field +0x764 of the table entry picked by the index stored at +0x84C. */
s32 x3_stateATailValueGet(void) {
    s32 selectedEntry;

    selectedEntry = x3_gMrPackStateBlock[STATE_A_TAIL_INDEX_WORD];
    return x3_gMrPackStateBlock[selectedEntry * STATE_A_SLOT_WORDS + STATE_A_VALUE_WORD];
}

typedef struct CommandListATimersLocal {
    float originX; /* +0x000 */
    float originY; /* +0x004 */
    unsigned char unmodeled_0008[0x10 - 8];
    float slotPosition[4][2];     /* +0x010: x, y of the offset plane and of the three entry planes */
    s32 offsetPlane[96];          /* +0x030 */
    s32 entryPlanes[3][120];      /* +0x1B0: 0x1E0 bytes each */
    CommandListEntry entries[10]; /* +0x750 */
    s32 pendingValue;             /* +0x840 */
    s32 frameCounter;             /* +0x844 */
    s32 stageCounter;             /* +0x848 */
    s32 currentEntryNumber;       /* +0x84C */
    s32 enabled;                  /* +0x850 */
    s32 resetWord0854;            /* +0x854 */
    s32 resetWord0858;            /* +0x858 */
    s32 resetWord085C;            /* +0x85C */
    s32 resetWord0860;            /* +0x860 */
} CommandListATimersLocal;

#define gCommandListATimersAlt (*(CommandListATimersLocal *)x3_gMrPackStateBlock)

/* Steps the state A stage counter by three, clamped to the last pending stage, and recomputes the current
 * entry number as stage + frame. */
void x3_commandListStateAStepStage(void) {
    if (gCommandListATimersAlt.enabled != 0) {
        s32 pending = gCommandListATimersAlt.pendingValue;
        s32 limit = pending - 3;
        if (gCommandListATimersAlt.stageCounter >= limit) {
            gCommandListATimersAlt.stageCounter = limit;
            gCommandListATimersAlt.frameCounter = pending - limit - 1;
        } else {
            s32 nextStage = gCommandListATimersAlt.stageCounter + 3;
            gCommandListATimersAlt.stageCounter = nextStage;
            if (pending < 3) {
                gCommandListATimersAlt.stageCounter = 0;
            } else if (limit < nextStage) {
                gCommandListATimersAlt.stageCounter = limit;
            }
        }
    }
    gCommandListATimersAlt.currentEntryNumber =
        gCommandListATimersAlt.stageCounter + gCommandListATimersAlt.frameCounter;
}

typedef struct CommandListATimersOther {
    s32 resetWord0000;    /* +0x000: cleared by the state reset */
    float resetFloat0004; /* +0x004: set to 321.0 by the state reset */
    unsigned char unmodeled_0008[0x840 - 8];
    s32 pendingValue;       /* +0x840 */
    s32 frameCounter;       /* +0x844 */
    s32 stageCounter;       /* +0x848 */
    s32 currentEntryNumber; /* +0x84C */
    s32 enabled;            /* +0x850 */
    s32 resetWord0854;      /* +0x854 */
    s32 resetWord0858;      /* +0x858 */
    s32 resetWord085C;      /* +0x85C */
    s32 resetWord0860;      /* +0x860 */
} CommandListATimersOther;

#define gCommandListATimersLocal (*(CommandListATimersOther *)x3_gMrPackStateBlock)

/* Steps the state A stage counter back by three (to zero at the start), recomputes the current entry
 * number as stage + frame and returns it. */
s32 x3_commandListStateAStepBack(void) {
    if (gCommandListATimersLocal.enabled != 0) {
        s32 previousStage = gCommandListATimersLocal.stageCounter - 3;
        if (gCommandListATimersLocal.stageCounter == 0) {
            gCommandListATimersLocal.stageCounter = 0;
            gCommandListATimersLocal.frameCounter = 0;
        } else {
            gCommandListATimersLocal.stageCounter = previousStage;
            if (gCommandListATimersLocal.pendingValue < 3 || previousStage < 0) {
                gCommandListATimersLocal.stageCounter = 0;
            }
        }
    }
    gCommandListATimersLocal.currentEntryNumber =
        gCommandListATimersLocal.stageCounter + gCommandListATimersLocal.frameCounter;
    return gCommandListATimersLocal.currentEntryNumber;
}

/* Mode A countdown (commandListUpdateByState while mode A is active): counts the frame down, then the stage,
 * and returns their sum as the current entry number. */
s32 x3_commandListModeACountdown(void) {
    if (gCommandListAState.enabled != 0) {
        gCommandListAState.frameCounter -= 1;
        if (gCommandListAState.frameCounter < 0) {
            gCommandListAState.frameCounter = 0;
            gCommandListAState.stageCounter -= 1;
            if (gCommandListAState.stageCounter < 0) {
                gCommandListAState.stageCounter = 0;
            }
        }
    }
    gCommandListAState.currentEntryNumber = gCommandListAState.stageCounter + gCommandListAState.frameCounter;
    return gCommandListAState.currentEntryNumber;
}

typedef struct CommandListATimersSecond {
    float originX; /* +0x000 */
    float originY; /* +0x004 */
    unsigned char unmodeled_0008[0x10 - 8];
    float slotPosition[4][2];     /* +0x010: x, y of the offset plane and of the three entry planes */
    s32 offsetPlane[96];          /* +0x030 */
    s32 entryPlanes[3][120];      /* +0x1B0: 0x1E0 bytes each */
    CommandListEntry entries[10]; /* +0x750 */
    s32 pendingValue;             /* +0x840 */
    s32 frameCounter;             /* +0x844 */
    s32 stageCounter;             /* +0x848 */
    s32 currentEntryNumber;       /* +0x84C */
    s32 enabled;                  /* +0x850 */
    s32 resetWord0854;            /* +0x854 */
    s32 resetWord0858;            /* +0x858 */
    s32 resetWord085C;            /* +0x85C */
    s32 resetWord0860;            /* +0x860 */
} CommandListATimersSecond;

#define gCommandListATimersOther (*(CommandListATimersSecond *)x3_gMrPackStateBlock)

/* Mode A step (commandListCheckCurrentEntry) while the current entry is not the last one: advances the frame and
 * stage counters towards the pending value, then stores their sum as the current entry number. */
void x3_commandListModeAAdvance(void) {
    if (gCommandListATimersOther.enabled != 0) {
        s32 pendingValue = gCommandListATimersOther.pendingValue;
        if (pendingValue != 0) {
            s32 newFrameCounter = gCommandListATimersOther.frameCounter + 1;
            gCommandListATimersOther.frameCounter = newFrameCounter;
            if (pendingValue >= 4) {
                if (newFrameCounter >= 3) {
                    s32 newStageCounter = gCommandListATimersOther.stageCounter + 1;
                    gCommandListATimersOther.frameCounter = 2;
                    gCommandListATimersOther.stageCounter = newStageCounter;
                    if (pendingValue - 3 < newStageCounter) {
                        gCommandListATimersOther.stageCounter = pendingValue - 3;
                    }
                }
            } else if (pendingValue - 1 < newFrameCounter) {
                gCommandListATimersOther.frameCounter = pendingValue - 1;
            }
        }
    }
    gCommandListATimersOther.currentEntryNumber =
        gCommandListATimersOther.stageCounter + gCommandListATimersOther.frameCounter;
}

typedef struct CommandListATimersThird {
    s32 resetWord0000;    /* +0x000: cleared by the state reset */
    float resetFloat0004; /* +0x004: set to 321.0 by the state reset */
    unsigned char unmodeled_0008[0x10 - 8];
    float slotPosition[4][2];     /* +0x010: x, y of the offset plane and of the three entry planes */
    s32 offsetPlane[96];          /* +0x030 */
    s32 entryPlanes[3][120];      /* +0x1B0: 0x1E0 bytes each */
    CommandListEntry entries[10]; /* +0x750 */
    s32 pendingValue;             /* +0x840 */
    s32 frameCounter;             /* +0x844 */
    s32 stageCounter;             /* +0x848 */
    s32 currentEntryNumber;       /* +0x84C */
    s32 enabled;                  /* +0x850 */
    s32 resetWord0854;            /* +0x854 */
    s32 resetWord0858;            /* +0x858 */
    s32 resetWord085C;            /* +0x85C */
    s32 resetWord0860;            /* +0x860 */
} CommandListATimersThird;

#define gCommandListATimersSecond (*(CommandListATimersThird *)x3_gMrPackStateBlock)

s32 x3_njPlaneSetPlacement(s32 *plane, s32 a, s32 b, float x, float y);
void x3_subHostSetTextOffset(s32 *plane, float x, float y, s32 a, s32 b);
s32 x3_subHostSetText(s32 *object, s32 value);
s32 x3_subHostSetFrameLevel(s32 *object, s32 mode);
s32 x3_subHostSetTint(s32 *object, unsigned long long style);

/* Mode A layout (commandListUpdateModes while mode A is active): places the offset and the three entry planes,
 * sets each visible entry text, and gives the cursor entry its highlight style. */
void x3_commandListModeALayout(void) {
    s32 packEntryIndex;
    s32 *entryPlane;

    x3_njPlaneSetOffset(gCommandListATimersSecond.offsetPlane, gCommandListATimersSecond.slotPosition[0][0],
                     gCommandListATimersSecond.slotPosition[0][1]);
    x3_njPlaneSetPlacement(gCommandListATimersSecond.entryPlanes[0], 144, 25, gCommandListATimersSecond.slotPosition[1][0],
                        gCommandListATimersSecond.slotPosition[1][1]);
    x3_subHostSetTextOffset(gCommandListATimersSecond.entryPlanes[0], 7.0f, 1.0f, 16, 16);
    x3_njPlaneSetPlacement(gCommandListATimersSecond.entryPlanes[1], 144, 25, gCommandListATimersSecond.slotPosition[2][0],
                        gCommandListATimersSecond.slotPosition[2][1]);
    x3_subHostSetTextOffset(gCommandListATimersSecond.entryPlanes[1], 7.0f, 1.0f, 16, 16);
    x3_njPlaneSetPlacement(gCommandListATimersSecond.entryPlanes[2], 144, 25, gCommandListATimersSecond.slotPosition[3][0],
                        gCommandListATimersSecond.slotPosition[3][1]);
    x3_subHostSetTextOffset(gCommandListATimersSecond.entryPlanes[2], 7.0f, 1.0f, 16, 16);
    gCommandListATimersSecond.currentEntryNumber =
        gCommandListATimersSecond.stageCounter + gCommandListATimersSecond.frameCounter;

    entryPlane = gCommandListATimersSecond.entryPlanes[0];
    for (packEntryIndex = 0; packEntryIndex < 3; packEntryIndex++, entryPlane += 120) {
        x3_subHostSetText(
            entryPlane,
            gCommandListATimersSecond.entries[gCommandListATimersSecond.stageCounter + packEntryIndex].textId);
        if (gCommandListATimersSecond.entries[gCommandListATimersSecond.stageCounter + packEntryIndex].highlighted !=
            0) {
            if (packEntryIndex == gCommandListATimersSecond.frameCounter) {
                x3_subHostSetFrameLevel(entryPlane, x3_sineWaveFastGet() + 42);
                x3_subHostSetTint(entryPlane, 0x80767b5dULL);
            } else {
                x3_subHostSetFrameLevel(entryPlane, 0);
                x3_subHostSetTint(entryPlane, 0x80656565ULL);
            }
        } else {
            if (packEntryIndex == gCommandListATimersSecond.frameCounter) {
                x3_subHostSetFrameLevel(entryPlane, x3_sineWaveFastGet() + 42);
            } else {
                x3_subHostSetFrameLevel(entryPlane, 0);
            }
            x3_subHostSetTint(entryPlane, 0x80323232ULL);
        }
    }
}

typedef struct CommandListATimersFourth {
    float originX; /* +0x000 */
    float originY; /* +0x004 */
    unsigned char unmodeled_0008[0x10 - 8];
    float slotPosition[4][2];     /* +0x010: x, y of the offset plane and of the three entry planes */
    s32 offsetPlane[96];          /* +0x030 */
    s32 entryPlanes[3][120];      /* +0x1B0: 0x1E0 bytes each */
    CommandListEntry entries[10]; /* +0x750 */
    s32 pendingValue;             /* +0x840 */
    s32 frameCounter;             /* +0x844 */
    s32 stageCounter;             /* +0x848 */
    s32 currentEntryNumber;       /* +0x84C */
    s32 enabled;                  /* +0x850 */
    s32 resetWord0854;            /* +0x854 */
    s32 resetWord0858;            /* +0x858 */
    s32 resetWord085C;            /* +0x85C */
    s32 resetWord0860;            /* +0x860 */
} CommandListATimersFourth;

extern s32 x3_gMrPackModeBPlanes[360];
s32 x3_xglFontGetAlphaScale(void);
void x3_njPlaneSetLevelInt(s32 *plane, s32 level);
void x3_subHostSetAlpha(s32 *plane, s32 alpha);
void x3_njPlaneDrawGlyph(s32 *plane, s32 a, s32 b);
void x3_hudShadowRuleDraw(s32 x, s32 y, s32 a, s32 b);
void x3_xglFontSetAlphaScale(s32 alphaScale);
void x3_scrollBarDraw(short *rect, s32 a, s32 b, s32 c);
void x3_subHostDrawFrame(s32 *plane);
void x3_subHostPlaceString(s32 *plane);

/* Mode B fade-out (commandListTickModeBOff while mode B is inactive): draws the three planes and the box at
 * the fade level, then restores the font colour and alpha saved on entry. */
void x3_commandListModeBFadeOut(void) {
    s32 savedAlphaScale;
    s32 savedColorIndex;
    s32 savedAlphaByte;
    short boxRect[4];
    s32 originY;
    s32 originX;
    CommandListATimersFourth *planeState;

    savedAlphaScale = x3_xglFontGetAlphaScale();
    savedColorIndex = x3_xglFontGetDepthIndex();
    x3_fontQueueDepthTest(0);
    savedAlphaByte = savedAlphaScale & 0xff;
    planeState = (CommandListATimersFourth *)(x3_gMrPackModeBPlanes - 108);

    x3_njPlaneSetLevelInt(x3_gMrPackModeBPlanes, planeState->resetWord0854);
    x3_subHostSetAlpha(x3_gMrPackModeBPlanes, planeState->resetWord0854);
    x3_njPlaneSetLevelInt((x3_gMrPackModeBPlanes + 120), planeState->resetWord0858);
    x3_subHostSetAlpha((x3_gMrPackModeBPlanes + 120), planeState->resetWord0858);
    x3_njPlaneSetLevelInt((x3_gMrPackModeBPlanes + 240), planeState->resetWord085C);
    x3_subHostSetAlpha((x3_gMrPackModeBPlanes + 240), planeState->resetWord085C);

    originX = (s32)planeState->originX;
    originY = (s32)planeState->originY;
    boxRect[0] = ((originX + 0x6FF) << 4) + 8;
    boxRect[1] = ((originY + 0x732) << 4) + 8;
    boxRect[2] = ((originX + 0x714) << 4) + 8;
    boxRect[3] = (originY << 4) + 0x77D8;
    x3_njPlaneSetLevel((x3_gMrPackModeBPlanes - 96), planeState->resetWord0854);
    x3_njPlaneDrawGlyph((x3_gMrPackModeBPlanes - 96), 20, 0);
    x3_hudShadowRuleDraw((s32)planeState->originX, (s32)(planeState->originY + 16.0f), 165, planeState->resetWord0854);

    if (planeState->pendingValue < 3) {
        planeState->pendingValue = 3;
    }
    x3_xglFontSetDepthIndex(0x00ffff01);
    /* kept: the u8 cast is needed for the match (without it the copy is NOTSTRICT) */
    x3_xglFontSetAlphaScale((unsigned char)planeState->resetWord0860);
    x3_scrollBarDraw(boxRect, planeState->pendingValue, 3, planeState->stageCounter);
    x3_xglFontSetAlphaScale(savedAlphaByte);
    x3_subHostDrawFrame(x3_gMrPackModeBPlanes);
    x3_subHostDrawFrame((x3_gMrPackModeBPlanes + 120));
    x3_subHostDrawFrame((x3_gMrPackModeBPlanes + 240));
    x3_subHostPlaceString(x3_gMrPackModeBPlanes);
    x3_subHostPlaceString((x3_gMrPackModeBPlanes + 120));
    x3_subHostPlaceString((x3_gMrPackModeBPlanes + 240));
    x3_xglFontSetDepthIndex(savedColorIndex);
    x3_xglFontSetAlphaScale(savedAlphaByte);
}

extern unsigned char x3_gNjPlaneWorkBuffer[3072];
/* State block at gNjPlaneRegistryStorage; the words at 0x11690..0x116A4 are cleared by njPlaneBlockInit. */
void x3_reservePanelReset();
void x3_njStateNoOp();

/* Plane slot at gNjPlaneBlockStorage: an NjPlane at +0x00, slots are 0xC0 bytes apart. */

/* Block at gNjPlaneBlockStorage: five plane slots, then 0x80 primary and 0x80 secondary 0x100-byte string buffers. */
typedef struct NjPlaneBlock {
    SlotPlane planeSlots[5];
    u8 primary[0x80][0x100];
    u8 secondary[0x80][0x100];
} NjPlaneBlock;

#define gNjPlaneBlock (*(NjPlaneBlock *)x3_gNjPlaneBlockStorage)

void x3_njStringReset();
void x3_njStringSetZoom();
void x3_njStringSetFlags();

/* Initialises the njPlane block: the five slot planes (the last one tinted and levelled), 128
   primary and secondary strings, the work buffer and the registry fields. */
void x3_njPlaneBlockInit(void) {
    s32 stringIndex;
    NjPlane *lastSlotPlane;
    u8 *primaryText;
    u8 *secondaryText;
    x3_njPlaneInit(&gNjPlaneBlock.planeSlots[0]);
    lastSlotPlane = &gNjPlaneBlock.planeSlots[4].plane;
    x3_njPlaneInit(&gNjPlaneBlock.planeSlots[1]);
    x3_njPlaneInit(&gNjPlaneBlock.planeSlots[2]);
    x3_njPlaneInit(&gNjPlaneBlock.planeSlots[3]);
    x3_njPlaneInit(lastSlotPlane);
    stringIndex = 0;
    x3_njPlaneSetTint(lastSlotPlane, 95.0f, 255.0f, 227.0f);
    x3_njPlaneSetLevel(lastSlotPlane, 90.0f);
    do {
        primaryText = gNjPlaneBlock.primary[stringIndex];
        secondaryText = gNjPlaneBlock.secondary[stringIndex];
        stringIndex += 1;
        x3_njStringReset(primaryText);
        x3_njStringSetFlags(primaryText, 0x80C);
        x3_njStringReset(secondaryText);
        x3_njStringSetFlags(secondaryText, 0xA0C);
        x3_njStringSetZoom(secondaryText, 0x10, 0x10);
    } while (stringIndex < 0x80);
    memset(x3_gNjPlaneWorkBuffer, 0, 0xC00);
    x3_reservePanelReset();
    x3_njStateNoOp();
    gCommandListBRegistry.pendingValue = 0;
    gCommandListBRegistry.unmodeled_11694 = 0;
    gCommandListBRegistry.unmodeled_11698 = 0;
    gCommandListBRegistry.unmodeled_1169C = 0;
    gCommandListBRegistry.enabled = 0;
    gCommandListBRegistry.unk_116A0 = 0;
}

/* Intentionally empty step hook. */
void x3_njPlaneNoopStep(void) {}

extern unsigned char gNjPlanePendingStorage[];

#define gCommandListBPendingMode (*(s32 *)gNjPlanePendingStorage)

/* Stores pendingValue in gCommandListBPendingMode. */
void x3_njPlanePendingSet(s32 pendingValue) {
    gCommandListBPendingMode = pendingValue;
}

/* Mode B window split (commandListStepCurrent): splits the requested row limit into the selected entry and the
 * scroll base for the current mode. */
void x3_commandListModeBSplitWindow(s32 rowLimit) {
    if (gCommandListBRegistry.pendingValue - 1 < rowLimit) {
        rowLimit = gCommandListBRegistry.pendingValue - 1;
    }
    switch (gCommandListBRegistry.unk_116A0) {
    case 1:
    case 8:
    case 9:
        if (gCommandListBRegistry.pendingValue >= 4) {
            if (gCommandListBRegistry.pendingValue - 3 < rowLimit) {
                gCommandListBRegistry.unmodeled_11698 = gCommandListBRegistry.pendingValue - 3;
                gCommandListBRegistry.unmodeled_11694 = rowLimit - gCommandListBRegistry.pendingValue + 3;
            } else {
                gCommandListBRegistry.unmodeled_11694 = rowLimit;
                gCommandListBRegistry.unmodeled_11698 = 0;
            }
        } else {
            gCommandListBRegistry.unmodeled_11694 = rowLimit;
            gCommandListBRegistry.unmodeled_11698 = 0;
        }
        break;
    case 6:
        if (gCommandListBRegistry.pendingValue < 8) {
            gCommandListBRegistry.unmodeled_11694 = rowLimit;
            gCommandListBRegistry.unmodeled_11698 = 0;
        } else if (rowLimit <= gCommandListBRegistry.pendingValue - 7) {
            gCommandListBRegistry.unmodeled_11698 = rowLimit;
            gCommandListBRegistry.unmodeled_11694 = 0;
        } else {
            gCommandListBRegistry.unmodeled_11698 = gCommandListBRegistry.pendingValue - 7;
            gCommandListBRegistry.unmodeled_11694 = rowLimit - gCommandListBRegistry.pendingValue + 7;
        }
        break;
    case 2:
    case 3:
    case 4:
        if (gCommandListBRegistry.pendingValue < 15) {
            gCommandListBRegistry.unmodeled_11694 = rowLimit;
            gCommandListBRegistry.unmodeled_11698 = 0;
        } else if (rowLimit & 1) {
            if (rowLimit - 1 <= gCommandListBRegistry.pendingValue - 14) {
                gCommandListBRegistry.unmodeled_11698 = rowLimit - 1;
                gCommandListBRegistry.unmodeled_11694 = 1;
            } else if (gCommandListBRegistry.pendingValue & 1) {
                gCommandListBRegistry.unmodeled_11698 = gCommandListBRegistry.pendingValue - 13;
                gCommandListBRegistry.unmodeled_11694 = rowLimit - gCommandListBRegistry.pendingValue + 13;
            } else {
                gCommandListBRegistry.unmodeled_11698 = gCommandListBRegistry.pendingValue - 14;
                gCommandListBRegistry.unmodeled_11694 = rowLimit - gCommandListBRegistry.pendingValue + 14;
            }
        } else {
            if (rowLimit <= gCommandListBRegistry.pendingValue - 14) {
                gCommandListBRegistry.unmodeled_11698 = rowLimit;
                gCommandListBRegistry.unmodeled_11694 = 0;
            } else if (gCommandListBRegistry.pendingValue & 1) {
                gCommandListBRegistry.unmodeled_11698 = gCommandListBRegistry.pendingValue - 13;
                gCommandListBRegistry.unmodeled_11694 = rowLimit - gCommandListBRegistry.pendingValue + 13;
            } else {
                gCommandListBRegistry.unmodeled_11698 = gCommandListBRegistry.pendingValue - 14;
                gCommandListBRegistry.unmodeled_11694 = rowLimit - gCommandListBRegistry.pendingValue + 14;
            }
        }
        break;
    case 5:
    case 10:
        gCommandListBRegistry.unmodeled_11694 = rowLimit;
        gCommandListBRegistry.unmodeled_11698 = 0;
        break;
    case 0:
    case 7:
    default: break;
    }
    gCommandListBRegistry.unmodeled_1169C =
        gCommandListBRegistry.unmodeled_11698 + gCommandListBRegistry.unmodeled_11694;
}

extern unsigned char gNjPlaneCurrentStorage[];

#define gNjPlaneCurrent (*(s32 *)gNjPlaneCurrentStorage)

/* Returns the current njPlane value (gNjPlaneCurrent). */
s32 x3_njPlaneCurrentGet(void) {
    return gNjPlaneCurrent;
}

typedef struct CommandListBEntry {
    s32 value;
    u8 unk_04[0x14];
} CommandListBEntry;

typedef struct CommandListBRegistryOther {
    u8 unk_00[0x10404];
    CommandListBEntry entries[197];
    u8 unk_1167C[0x14];
    s32 packEntryCount;
    s32 selectedEntry;
    s32 scrollBase;
    s32 selectedRow;
    s32 layoutMode;
    s32 enabled;
} CommandListBRegistryOther;

#define gCommandListBRegistryOther (*(CommandListBRegistryOther *)x3_gNjPlaneRegistryStorage)

/* Mode B selected value (commandListGetCurrentField): the value of the entry at the selected row. */
s32 x3_commandListModeBSelectedValue(void) {
    return gCommandListBRegistryOther.entries[gCommandListBRegistryOther.selectedRow].value;
}

typedef struct CommandListBRegistrySecond {
    u8 unk_00[0x10404];
    CommandListBEntry entries[197];
    u8 unk_1167C[0x14];
    s32 packEntryCount;
    s32 selectedEntry;
    s32 scrollBase;
    s32 selectedRow;
    s32 layoutMode;
    s32 enabled;
} CommandListBRegistrySecond;

#define gCommandListBRegistrySecond (*(CommandListBRegistrySecond *)x3_gNjPlaneRegistryStorage)

/* Mode B window reset (commandListTickStateA, mode B setup): recomputes the selected entry and scroll base from the
 * entry count and the mode, then the selected row. */
void x3_commandListModeBResetWindow(void) {
    switch (gCommandListBRegistrySecond.layoutMode) {
    case 0:
    case 7: break;
    case 1:
    case 6:
    case 8:
    case 9:
        gCommandListBRegistrySecond.selectedEntry = 6;
        if (gCommandListBRegistrySecond.packEntryCount < 7) {
            gCommandListBRegistrySecond.selectedEntry = gCommandListBRegistrySecond.packEntryCount - 1;
        }
        gCommandListBRegistrySecond.scrollBase = gCommandListBRegistrySecond.packEntryCount - 7;
        if (gCommandListBRegistrySecond.scrollBase < 0) {
            gCommandListBRegistrySecond.scrollBase = 0;
        }
        break;
    case 2:
    case 3:
    case 4:
        if (gCommandListBRegistrySecond.packEntryCount & 1) {
            gCommandListBRegistrySecond.scrollBase = gCommandListBRegistrySecond.packEntryCount - 13;
            if (gCommandListBRegistrySecond.scrollBase < 0) {
                gCommandListBRegistrySecond.scrollBase = 0;
            }
            gCommandListBRegistrySecond.selectedEntry =
                gCommandListBRegistrySecond.packEntryCount - gCommandListBRegistrySecond.scrollBase - 1;
        } else {
            gCommandListBRegistrySecond.selectedEntry = 13;
            if (gCommandListBRegistrySecond.packEntryCount < 14) {
                gCommandListBRegistrySecond.selectedEntry = gCommandListBRegistrySecond.packEntryCount - 1;
            }
            gCommandListBRegistrySecond.scrollBase = gCommandListBRegistrySecond.packEntryCount - 14;
            if (gCommandListBRegistrySecond.scrollBase < 0) {
                gCommandListBRegistrySecond.scrollBase = 0;
            }
        }
        break;
    case 5:
    case 10:
        gCommandListBRegistrySecond.scrollBase = 0;
        gCommandListBRegistrySecond.selectedEntry = gCommandListBRegistrySecond.packEntryCount - 1;
        break;
    }
    gCommandListBRegistrySecond.selectedRow =
        gCommandListBRegistrySecond.scrollBase + gCommandListBRegistrySecond.selectedEntry;
}

typedef struct CommandListBRegistryThird {
    u8 unk_00[0x10404];
    CommandListBEntry entries[197];
    u8 unk_1167C[0x14];
    s32 packEntryCount;
    s32 selectedEntry;
    s32 scrollBase;
    s32 selectedRow;
    s32 layoutMode;
    s32 enabled;
} CommandListBRegistryThird;

#define gCommandListBRegistryThird (*(CommandListBRegistryThird *)x3_gNjPlaneRegistryStorage)

/* Mode B window clamp (commandListFinishCurrent): keeps the selected entry and scroll base inside the
 * entry count for the current mode. */
void x3_commandListModeBClampWindow(void) {
    switch (gCommandListBRegistryThird.layoutMode) {
    case 0:
    case 1: break;
    case 2:
    case 3:
    case 4:
        if (gCommandListBRegistryThird.scrollBase >= gCommandListBRegistryThird.packEntryCount - 14) {
            gCommandListBRegistryThird.selectedEntry =
                gCommandListBRegistryThird.packEntryCount - gCommandListBRegistryThird.scrollBase - 1;
        } else {
            gCommandListBRegistryThird.scrollBase += 14;
            if (gCommandListBRegistryThird.packEntryCount < 14) {
                gCommandListBRegistryThird.scrollBase = 0;
            } else if (gCommandListBRegistryThird.packEntryCount - 14 < gCommandListBRegistryThird.scrollBase) {
                if (gCommandListBRegistryThird.packEntryCount & 1) {
                    gCommandListBRegistryThird.scrollBase = gCommandListBRegistryThird.packEntryCount - 13;
                } else {
                    gCommandListBRegistryThird.scrollBase = gCommandListBRegistryThird.packEntryCount - 14;
                }
            }
            if (!(gCommandListBRegistryThird.selectedEntry <
                  gCommandListBRegistryThird.packEntryCount - gCommandListBRegistryThird.scrollBase)) {
                gCommandListBRegistryThird.selectedEntry =
                    gCommandListBRegistryThird.packEntryCount - gCommandListBRegistryThird.scrollBase - 1;
            }
        }
        break;
    case 5:
    case 6:
    case 7:
    case 8:
    case 9:
    case 10: break;
    }
    gCommandListBRegistryThird.selectedRow =
        gCommandListBRegistryThird.scrollBase + gCommandListBRegistryThird.selectedEntry;
}

typedef struct CommandListBRegistryFourth {
    u8 unk_00[0x10404];
    CommandListBEntry entries[197];
    u8 unk_1167C[0x14];
    s32 packEntryCount;
    s32 selectedEntry;
    s32 scrollBase;
    s32 selectedRow;
    s32 layoutMode;
    s32 enabled;
} CommandListBRegistryFourth;

#define gCommandListBRegistryFourth (*(CommandListBRegistryFourth *)x3_gNjPlaneRegistryStorage)

/* Mode B window shrink (commandListFlushCurrent): for modes 2-4 moves the scroll base back by one step and
 * clears the selected entry. */
void x3_commandListModeBShrinkWindow(void) {
    switch (gCommandListBRegistryFourth.layoutMode) {
    case 0:
    case 1: break;
    case 2:
    case 3:
    case 4:
        gCommandListBRegistryFourth.scrollBase -= 14;
        if (gCommandListBRegistryFourth.packEntryCount < 14 || gCommandListBRegistryFourth.scrollBase < 0) {
            gCommandListBRegistryFourth.scrollBase = 0;
        }
        gCommandListBRegistryFourth.selectedEntry = 0;
        break;
    case 5:
    case 6:
    case 7:
    case 8:
    case 9:
    case 10: break;
    }
    gCommandListBRegistryFourth.selectedRow =
        gCommandListBRegistryFourth.scrollBase + gCommandListBRegistryFourth.selectedEntry;
}

typedef struct CommandListBEntryView {
    s32 value;
    u8 unmodeled_04[0x10];
    s32 *channel;
} CommandListBEntryView;

typedef struct CommandListBRegistryFifth {
    u8 unk_00[0x10404];
    CommandListBEntryView entries[197];
    u8 unmodeled_1167C[0x14];
    s32 packEntryCount;
    s32 selectedEntry;
    s32 scrollBase;
    s32 selectedRow;
    s32 layoutMode;
    s32 enabled;
} CommandListBRegistryFifth;

#define gCommandListBRegistryFifth (*(CommandListBRegistryFifth *)x3_gNjPlaneRegistryStorage)

/* Mode B step (commandListUpdateByState while mode B is active): per mode, moves the selected entry and
 * the scroll base by one or two rows, with the idle check of entry 196 in mode 10. */
void x3_commandListModeBStep(void) {
    s32 selectedBefore;
    s32 isIdle;

    if (gCommandListBRegistryFifth.packEntryCount > 0) {
        switch (gCommandListBRegistryFifth.layoutMode) {
        case 0:
        case 7: break;
        case 1:
        case 5:
        case 6:
        case 8:
        case 9:
            gCommandListBRegistryFifth.selectedEntry -= 1;
            if (gCommandListBRegistryFifth.selectedEntry < 0) {
                gCommandListBRegistryFifth.selectedEntry = 0;
                gCommandListBRegistryFifth.scrollBase -= 1;
                if (gCommandListBRegistryFifth.scrollBase < 0) {
                    gCommandListBRegistryFifth.scrollBase = 0;
                }
            }
            break;
        case 10:
            isIdle = gCommandListBRegistryFifth.entries[196].channel[1] == 0;
            selectedBefore = gCommandListBRegistryFifth.selectedEntry;
            gCommandListBRegistryFifth.selectedEntry = selectedBefore - 1;
            if (isIdle && gCommandListBRegistryFifth.selectedEntry == 1) {
                gCommandListBRegistryFifth.selectedEntry = selectedBefore - 2;
            }
            if (gCommandListBRegistryFifth.selectedEntry < 0) {
                gCommandListBRegistryFifth.selectedEntry = 0;
                gCommandListBRegistryFifth.scrollBase -= 1;
                if (gCommandListBRegistryFifth.scrollBase < 0) {
                    gCommandListBRegistryFifth.scrollBase = 0;
                }
            }
            break;
        case 2:
        case 3:
        case 4:
            gCommandListBRegistryFifth.selectedEntry -= 2;
            if (gCommandListBRegistryFifth.selectedEntry & 1) {
                if (gCommandListBRegistryFifth.selectedEntry < 0) {
                    gCommandListBRegistryFifth.selectedEntry = 1;
                    if (gCommandListBRegistryFifth.scrollBase > 0) {
                        gCommandListBRegistryFifth.scrollBase -= 2;
                        if (gCommandListBRegistryFifth.scrollBase < 0) {
                            gCommandListBRegistryFifth.scrollBase = 0;
                        }
                    }
                }
            } else {
                if (gCommandListBRegistryFifth.selectedEntry < 0) {
                    gCommandListBRegistryFifth.selectedEntry = 0;
                    if (gCommandListBRegistryFifth.scrollBase > 0) {
                        gCommandListBRegistryFifth.scrollBase -= 2;
                        if (gCommandListBRegistryFifth.scrollBase < 0) {
                            gCommandListBRegistryFifth.scrollBase = 0;
                        }
                    }
                }
            }
            break;
        }
    }
    gCommandListBRegistryFifth.selectedRow =
        gCommandListBRegistryFifth.selectedEntry + gCommandListBRegistryFifth.scrollBase;
}

typedef struct CommandListBEntryAlt {
    s32 value;
    u8 unmodeled_04[0x10];
    s32 *channel;
} CommandListBEntryAlt;

typedef struct CommandListBRegistrySixth {
    u8 unk_00[0x10404];
    CommandListBEntryAlt entries[197];
    u8 unmodeled_1167C[0x14];
    s32 packEntryCount;
    s32 selectedEntry;
    s32 scrollBase;
    s32 selectedRow;
    s32 layoutMode;
    s32 enabled;
} CommandListBRegistrySixth;

#define gCommandListBRegistrySixth (*(CommandListBRegistrySixth *)x3_gNjPlaneRegistryStorage)

/* Mode B step (commandListCheckCurrentEntry) while the current entry is not the last one: moves the selected entry and
 * the scroll base forward, keeping the window inside the entry count. */
void x3_commandListModeBAdvance(void) {
    s32 selectedNext;
    s32 scrollLimit;
    s32 isIdle;

    if (gCommandListBRegistrySixth.packEntryCount > 0) {
        switch (gCommandListBRegistrySixth.layoutMode) {
        case 0:
        case 7: break;
        case 1:
        case 5:
        case 6:
        case 8:
        case 9:
            gCommandListBRegistrySixth.selectedEntry += 1;
            if (gCommandListBRegistrySixth.packEntryCount >= 8 && gCommandListBRegistrySixth.selectedEntry >= 7) {
                gCommandListBRegistrySixth.selectedEntry = 6;
                gCommandListBRegistrySixth.scrollBase += 1;
                if (gCommandListBRegistrySixth.packEntryCount - 7 < gCommandListBRegistrySixth.scrollBase) {
                    gCommandListBRegistrySixth.scrollBase = gCommandListBRegistrySixth.packEntryCount - 7;
                }
            } else if (gCommandListBRegistrySixth.packEntryCount < 8) {
                if (gCommandListBRegistrySixth.packEntryCount - 1 < gCommandListBRegistrySixth.selectedEntry) {
                    gCommandListBRegistrySixth.selectedEntry = gCommandListBRegistrySixth.packEntryCount - 1;
                }
                gCommandListBRegistrySixth.scrollBase = 0;
            }
            break;
        case 10:
            isIdle = gCommandListBRegistrySixth.entries[196].channel[1] == 0;
            gCommandListBRegistrySixth.selectedEntry += 1;
            if (isIdle && gCommandListBRegistrySixth.selectedEntry == 1) {
                gCommandListBRegistrySixth.selectedEntry = 0;
            }
            if (gCommandListBRegistrySixth.packEntryCount - 1 < gCommandListBRegistrySixth.selectedEntry) {
                gCommandListBRegistrySixth.selectedEntry = gCommandListBRegistrySixth.packEntryCount - 1;
            }
            gCommandListBRegistrySixth.scrollBase = 0;
            break;
        case 2:
        case 3:
        case 4:
            gCommandListBRegistrySixth.selectedEntry += 2;
            selectedNext = gCommandListBRegistrySixth.selectedEntry;
            if ((gCommandListBRegistrySixth.packEntryCount & 1) != 0) {
                if ((selectedNext & 1) != 0) {
                    if (selectedNext >= 14) {
                        gCommandListBRegistrySixth.scrollBase += 2;
                        gCommandListBRegistrySixth.selectedEntry = 13;
                        scrollLimit = 2 * ((gCommandListBRegistrySixth.packEntryCount + 1) / 2) - 14;
                        if (scrollLimit < gCommandListBRegistrySixth.scrollBase) {
                            gCommandListBRegistrySixth.scrollBase = scrollLimit;
                        }
                    }
                    if (gCommandListBRegistrySixth.packEntryCount - gCommandListBRegistrySixth.scrollBase - 1 <
                        gCommandListBRegistrySixth.selectedEntry) {
                        gCommandListBRegistrySixth.selectedEntry =
                            gCommandListBRegistrySixth.packEntryCount - gCommandListBRegistrySixth.scrollBase - 1;
                    }
                } else {
                    if (gCommandListBRegistrySixth.packEntryCount < 15) {
                        if (gCommandListBRegistrySixth.packEntryCount - 1 < selectedNext) {
                            gCommandListBRegistrySixth.selectedEntry = gCommandListBRegistrySixth.packEntryCount - 1;
                        }
                    } else if (selectedNext >= 13) {
                        gCommandListBRegistrySixth.scrollBase += 2;
                        gCommandListBRegistrySixth.selectedEntry = 12;
                        scrollLimit = 2 * ((gCommandListBRegistrySixth.packEntryCount + 1) / 2) - 14;
                        if (scrollLimit < gCommandListBRegistrySixth.scrollBase) {
                            gCommandListBRegistrySixth.scrollBase = scrollLimit;
                        }
                    }
                }
            } else {
                if ((selectedNext & 1) != 0) {
                    if (gCommandListBRegistrySixth.packEntryCount >= 15) {
                        if (selectedNext >= 14) {
                            gCommandListBRegistrySixth.scrollBase += 2;
                            gCommandListBRegistrySixth.selectedEntry = 13;
                            if (gCommandListBRegistrySixth.packEntryCount - 14 <
                                gCommandListBRegistrySixth.scrollBase) {
                                gCommandListBRegistrySixth.scrollBase = gCommandListBRegistrySixth.packEntryCount - 14;
                            }
                        }
                    } else {
                        if (gCommandListBRegistrySixth.packEntryCount - 1 < selectedNext) {
                            gCommandListBRegistrySixth.selectedEntry = gCommandListBRegistrySixth.packEntryCount - 1;
                        }
                    }
                } else {
                    if (gCommandListBRegistrySixth.packEntryCount >= 15) {
                        if (selectedNext >= 13) {
                            gCommandListBRegistrySixth.scrollBase += 2;
                            gCommandListBRegistrySixth.selectedEntry = 12;
                            if (gCommandListBRegistrySixth.packEntryCount - 14 <
                                gCommandListBRegistrySixth.scrollBase) {
                                gCommandListBRegistrySixth.scrollBase = gCommandListBRegistrySixth.packEntryCount - 14;
                            }
                        }
                    } else {
                        if (gCommandListBRegistrySixth.packEntryCount - 1 < selectedNext) {
                            gCommandListBRegistrySixth.selectedEntry = gCommandListBRegistrySixth.packEntryCount - 2;
                        }
                    }
                }
            }
            break;
        }
    }
    gCommandListBRegistrySixth.selectedRow =
        gCommandListBRegistrySixth.selectedEntry + gCommandListBRegistrySixth.scrollBase;
}

typedef struct CommandListBRegistryLocal {
    u8 unk_00[0x11678];
    s32 *valueTable;
    s32 stepCounts[5];
    s32 packEntryCount;
    s32 selectedEntry;
    s32 scrollBase;
    s32 selectedRow;
    s32 layoutMode;
    s32 enabled;
} CommandListBRegistryLocal;

#define gCommandListBStepsView (*(CommandListBRegistryLocal *)x3_gNjPlaneRegistryStorage)

/* Mode B step counters (commandListUpdateModeB): counts the selected entry in its step table and sets the
 * value table cell when the entry is below 2. */
void x3_commandListModeBUpdateSteps(void) {
    s32 packEntryCount;

    switch (gCommandListBStepsView.layoutMode) {
    case 0:
    case 1:
    case 5:
    case 6:
    case 7:
    case 8:
    case 9:
    default: break;
    case 10:
        gCommandListBStepsView.stepCounts[gCommandListBStepsView.selectedEntry] += 1;
        if (gCommandListBStepsView.stepCounts[gCommandListBStepsView.selectedEntry] >= 4) {
            gCommandListBStepsView.stepCounts[gCommandListBStepsView.selectedEntry] = 3;
        }
        if (gCommandListBStepsView.selectedEntry < 2) {
            gCommandListBStepsView.valueTable[gCommandListBStepsView.selectedEntry + 16] =
                gCommandListBStepsView
                    .valueTable[gCommandListBStepsView.stepCounts[gCommandListBStepsView.selectedEntry] + 10];
        }
        break;
    case 2:
    case 3:
    case 4:
        packEntryCount = gCommandListBStepsView.packEntryCount;
        if (packEntryCount > 0) {
            gCommandListBStepsView.selectedEntry += 1;
            if (packEntryCount - 1 < gCommandListBStepsView.selectedEntry + gCommandListBStepsView.scrollBase) {
                gCommandListBStepsView.selectedEntry = packEntryCount - gCommandListBStepsView.scrollBase - 1;
            } else if (gCommandListBStepsView.selectedEntry >= 14) {
                gCommandListBStepsView.selectedEntry = 12;
                gCommandListBStepsView.scrollBase += 2;
            }
        }
        break;
    }
    gCommandListBStepsView.selectedRow = gCommandListBStepsView.selectedEntry + gCommandListBStepsView.scrollBase;
}

typedef struct CommandListBRefreshView {
    u8 unk_00[0x11678];
    s32 *valueTable;
    s32 stepCounts[5];
    s32 packEntryCount;
    s32 selectedEntry;
    s32 scrollBase;
    s32 selectedRow;
    s32 layoutMode;
    s32 enabled;
} CommandListBRefreshView;

#define gCommandListBRefreshView (*(CommandListBRefreshView *)x3_gNjPlaneRegistryStorage)

/* Mode B refresh (commandListRefreshModeB): steps the selected entry down and keeps the scroll base inside the
 * range. */
void x3_commandListModeBRefreshSteps(void) {
    s32 packEntryCount;
    s32 scrollLimit;

    switch (gCommandListBRefreshView.layoutMode) {
    case 0:
    case 1:
    case 5:
    case 6:
    case 7:
    case 8:
    case 9:
    default: break;
    case 10:
        gCommandListBRefreshView.stepCounts[gCommandListBRefreshView.selectedEntry] -= 1;
        if (gCommandListBRefreshView.stepCounts[gCommandListBRefreshView.selectedEntry] < 0) {
            gCommandListBRefreshView.stepCounts[gCommandListBRefreshView.selectedEntry] = 0;
        }
        if (gCommandListBRefreshView.selectedEntry < 2) {
            gCommandListBRefreshView.valueTable[gCommandListBRefreshView.selectedEntry + 16] =
                gCommandListBRefreshView
                    .valueTable[gCommandListBRefreshView.stepCounts[gCommandListBRefreshView.selectedEntry] + 10];
        }
        break;
    case 2:
    case 3:
    case 4:
        packEntryCount = gCommandListBRefreshView.packEntryCount;
        if (packEntryCount > 0) {
            gCommandListBRefreshView.selectedEntry -= 1;
            if (gCommandListBRefreshView.scrollBase == 0) {
                if (gCommandListBRefreshView.selectedEntry < 0) {
                    gCommandListBRefreshView.selectedEntry = 0;
                }
            } else if (gCommandListBRefreshView.selectedEntry < 0) {
                gCommandListBRefreshView.selectedEntry = 1;
                scrollLimit = gCommandListBRefreshView.scrollBase - 2;
                if (scrollLimit < 0) {
                    scrollLimit = 0;
                }
                gCommandListBRefreshView.scrollBase = scrollLimit;
            }
        }
        break;
    }
    gCommandListBRefreshView.selectedRow = gCommandListBRefreshView.selectedEntry + gCommandListBRefreshView.scrollBase;
}

typedef struct CommandListBRegistryEntry {
    s32 counter;
    u8 unmodeled_04[0xC];
    s32 present;
    u8 unmodeled_14[4];
} CommandListBRegistryEntry;

typedef struct CommandListBLayoutView {
    f32 offsetX;
    f32 offsetY;
    u8 unmodeled_08[8];
    f32 width;
    f32 height;
    s32 linkEntryA;
    s32 linkEntryB;
    u8 unmodeled_20[0x10];
    NjPlaneBlock block;
    CommandListBRegistryEntry entries[0x80];
    s32 modeLinkA;
    s32 modeLinkB;
    u8 unmodeled_10FF8[4];
    s8 unk_10FFC;
    s8 unk_10FFD;
    s8 unk_10FFE;
    u8 unmodeled_10FFF[1];
    short unk_11000;
    short unk_11002;
    short unk_11004;
    short unk_11006;
    u8 unmodeled_11008[2];
    short unk_1100A;
    short unk_1100C;
    u8 unmodeled_1100E[0x12];
    u8 panels[4][0x190];
    u8 unmodeled_11660[0x30];
    s32 packEntryCount;
    s32 selectedEntry;
    s32 scrollBase;
    s32 selectedRow;
    s32 layoutMode;
    s32 enabled;
} CommandListBLayoutView;

#define gCommandListBLayoutView (*(CommandListBLayoutView *)x3_gNjPlaneRegistryStorage)

void x3_njPlaneSetCurrentOffset(f32, f32);
void x3_njStringSetLineText();
void x3_drawObjectSetPosition(u8 *, f32, f32);
void x3_reservePanelUpdate(void);
void x3_esChoicePanelLayout(void);
extern s32 x3_gEsChoicePanelPosition[2];

/* Mode B layout (commandListUpdateModes while mode B is active): panel geometry per mode, entry rows,
 * cursor plane and scene links for the mode, then the highlight colours. */
void x3_commandListModeBLayout(void) {
    s32 packEntryIndex;
    f32 cursorX;
    f32 cursorY;

    switch (gCommandListBLayoutView.layoutMode) {
    case 1:
    case 9:
        gCommandListBLayoutView.offsetX = 21.0f;
        gCommandListBLayoutView.offsetY = 325.0f;
        gCommandListBLayoutView.width = 198.0f;
        gCommandListBLayoutView.height = 90.0f;
        x3_njPlaneSetTint(&gCommandListBLayoutView.block.planeSlots[0].plane, 29.0f, 30.0f, 34.0f);
        x3_njPlaneSetLevel(&gCommandListBLayoutView.block.planeSlots[0].plane, 115.0f);
        x3_njPlaneSetOffset(&gCommandListBLayoutView.block.planeSlots[0].plane, gCommandListBLayoutView.offsetX,
                         gCommandListBLayoutView.offsetY);
        x3_njPlaneSetSize(&gCommandListBLayoutView.block.planeSlots[0].plane, 163.0f, gCommandListBLayoutView.height);
        x3_njPlaneSetTint(&gCommandListBLayoutView.block.planeSlots[1].plane, 29.0f, 30.0f, 34.0f);
        x3_njPlaneSetLevel(&gCommandListBLayoutView.block.planeSlots[1].plane, 115.0f);
        x3_njPlaneSetOffset(&gCommandListBLayoutView.block.planeSlots[1].plane, gCommandListBLayoutView.offsetX + 163.0f,
                         gCommandListBLayoutView.offsetY);
        x3_njPlaneSetSize(&gCommandListBLayoutView.block.planeSlots[1].plane, 35.0f, gCommandListBLayoutView.height);
        cursorX = gCommandListBLayoutView.offsetX + 3.0f;
        cursorY = gCommandListBLayoutView.offsetY + 14.0f + gCommandListBLayoutView.selectedEntry * 25.0f;
        x3_njPlaneSetSize(&gCommandListBLayoutView.block.planeSlots[4].plane, gCommandListBLayoutView.width - 8.0f, 24.0f);
        x3_njPlaneSetOffset(&gCommandListBLayoutView.block.planeSlots[4].plane, cursorX, cursorY);
        for (packEntryIndex = 0; packEntryIndex < gCommandListBLayoutView.packEntryCount; packEntryIndex++) {
            x3_njStringSetPosition(gCommandListBLayoutView.block.primary[packEntryIndex],
                                gCommandListBLayoutView.offsetX + 8.0f,
                                gCommandListBLayoutView.offsetY + 14.0f + packEntryIndex * 25.0f);
            x3_njStringSetFlags(gCommandListBLayoutView.block.primary[packEntryIndex], 0x80C);
            x3_njStringSetLineText(gCommandListBLayoutView.block.primary[packEntryIndex],
                                gCommandListBLayoutView.entries[packEntryIndex].counter);
            x3_njStringSetPosition(gCommandListBLayoutView.block.secondary[packEntryIndex],
                                gCommandListBLayoutView.offsetX + 194.0f,
                                gCommandListBLayoutView.offsetY + 18.0f + packEntryIndex * 25.0f);
            x3_njStringSetZoom(gCommandListBLayoutView.block.secondary[packEntryIndex], 13, 16);
        }
        break;
    case 8:
        gCommandListBLayoutView.offsetX = 21.0f;
        gCommandListBLayoutView.offsetY = 325.0f;
        gCommandListBLayoutView.width = 198.0f;
        gCommandListBLayoutView.height = 90.0f;
        x3_njPlaneSetTint(&gCommandListBLayoutView.block.planeSlots[0].plane, 29.0f, 30.0f, 34.0f);
        x3_njPlaneSetLevel(&gCommandListBLayoutView.block.planeSlots[0].plane, 115.0f);
        x3_njPlaneSetOffset(&gCommandListBLayoutView.block.planeSlots[0].plane, gCommandListBLayoutView.offsetX,
                         gCommandListBLayoutView.offsetY);
        x3_njPlaneSetSize(&gCommandListBLayoutView.block.planeSlots[0].plane, gCommandListBLayoutView.width,
                       gCommandListBLayoutView.height);
        cursorX = gCommandListBLayoutView.offsetX + 3.0f;
        cursorY = gCommandListBLayoutView.offsetY + 14.0f + gCommandListBLayoutView.selectedEntry * 25.0f;
        x3_njPlaneSetSize(&gCommandListBLayoutView.block.planeSlots[4].plane, gCommandListBLayoutView.width - 8.0f, 24.0f);
        x3_njPlaneSetOffset(&gCommandListBLayoutView.block.planeSlots[4].plane, cursorX, cursorY);
        for (packEntryIndex = 0; packEntryIndex < gCommandListBLayoutView.packEntryCount; packEntryIndex++) {
            x3_njStringSetPosition(gCommandListBLayoutView.block.primary[packEntryIndex],
                                gCommandListBLayoutView.offsetX + 8.0f,
                                gCommandListBLayoutView.offsetY + 14.0f + packEntryIndex * 25.0f);
            x3_njStringSetFlags(gCommandListBLayoutView.block.primary[packEntryIndex], 0x80C);
            x3_njStringSetLineText(gCommandListBLayoutView.block.primary[packEntryIndex],
                                gCommandListBLayoutView.entries[packEntryIndex].counter);
        }
        break;
    case 2:
    case 3:
    case 4:
        gCommandListBLayoutView.offsetX = 48.0f;
        gCommandListBLayoutView.offsetY = 101.0f;
        gCommandListBLayoutView.unk_11000 = 0x72F8;
        gCommandListBLayoutView.unk_11002 = 0x7848;
        gCommandListBLayoutView.unk_11004 = 0xA00;
        gCommandListBLayoutView.unk_11006 = 0x280;
        gCommandListBLayoutView.unk_1100A = gCommandListBLayoutView.packEntryCount;
        gCommandListBLayoutView.unk_10FFD = 7;
        gCommandListBLayoutView.unk_10FFC = 2;
        gCommandListBLayoutView.unk_10FFE = 2;
        gCommandListBLayoutView.unk_1100C = gCommandListBLayoutView.scrollBase;
        break;
    case 5:
        gCommandListBLayoutView.offsetX = 89.0f;
        gCommandListBLayoutView.offsetY = 156.0f;
        x3_drawObjectSetPosition(gCommandListBLayoutView.panels[0], 85.0f, 172.0f);
        x3_drawObjectSetPosition(gCommandListBLayoutView.panels[1], 85.0f, 194.0f);
        x3_drawObjectSetPosition(gCommandListBLayoutView.panels[2], 85.0f, 216.0f);
        x3_drawObjectSetPosition(gCommandListBLayoutView.panels[3], 85.0f, 238.0f);
        x3_reservePanelUpdate();
        cursorX = gCommandListBLayoutView.offsetX + 3.0f;
        cursorY = gCommandListBLayoutView.offsetY + 15.0f + gCommandListBLayoutView.selectedEntry * 22.0f;
        x3_njPlaneSetSize(&gCommandListBLayoutView.block.planeSlots[4].plane, 325.0f, 22.0f);
        x3_njPlaneSetOffset(&gCommandListBLayoutView.block.planeSlots[4].plane, cursorX, cursorY);
        break;
    case 6:
        gCommandListBLayoutView.offsetX = 48.0f;
        gCommandListBLayoutView.offsetY = 101.0f;
        cursorY = gCommandListBLayoutView.selectedEntry * 22.0f + 116.0f;
        x3_njPlaneSetSize(&gCommandListBLayoutView.block.planeSlots[4].plane, 394.0f, 22.0f);
        x3_njPlaneSetOffset(&gCommandListBLayoutView.block.planeSlots[4].plane, 51.0f, cursorY);
        for (packEntryIndex = 0; packEntryIndex < 7; packEntryIndex++) {
            x3_njStringSetPosition(gCommandListBLayoutView.block.primary[packEntryIndex],
                                gCommandListBLayoutView.offsetX + 16.0f,
                                gCommandListBLayoutView.offsetY + 15.0f + packEntryIndex * 22.0f);
            x3_njStringSetLineText(
                gCommandListBLayoutView.block.primary[packEntryIndex],
                gCommandListBLayoutView.entries[gCommandListBLayoutView.scrollBase + packEntryIndex].counter);
        }
        break;
    case 10:
        x3_njPlaneSetCurrentOffset(x3_gEsChoicePanelPosition[0], x3_gEsChoicePanelPosition[1]);
        x3_esChoicePanelLayout();
        break;
    case 0:
    case 7: break;
    }
    switch (gCommandListBLayoutView.layoutMode) {
    case 0:
    case 5:
    case 7: break;
    case 8:
        gCommandListBLayoutView.linkEntryA = x3_hudTextLookup(6);
        gCommandListBLayoutView.linkEntryB = x3_hudTextLookup(4);
        break;
    case 9:
        gCommandListBLayoutView.linkEntryA = x3_hudTextLookup(11);
        gCommandListBLayoutView.linkEntryB = x3_hudTextLookup(4);
        break;
    case 1:
    case 10:
        gCommandListBLayoutView.linkEntryA = x3_hudTextLookup(13);
        gCommandListBLayoutView.linkEntryB = x3_hudTextLookup(3);
        break;
    case 2:
        gCommandListBLayoutView.modeLinkA = x3_hudTextLookup(10);
        gCommandListBLayoutView.modeLinkB = x3_hudTextLookup(5);
        break;
    case 3:
        gCommandListBLayoutView.modeLinkA = x3_hudTextLookup(9);
        gCommandListBLayoutView.modeLinkB = x3_hudTextLookup(1);
        break;
    case 4:
        gCommandListBLayoutView.modeLinkA = x3_hudTextLookup(8);
        gCommandListBLayoutView.modeLinkB = x3_hudTextLookup(1);
        break;
    case 6:
        gCommandListBLayoutView.modeLinkA = x3_hudTextLookup(11);
        gCommandListBLayoutView.modeLinkB = x3_hudTextLookup(7);
        break;
    }
    if (gCommandListBLayoutView.layoutMode != 10) {
        for (packEntryIndex = 0; packEntryIndex < gCommandListBLayoutView.packEntryCount; packEntryIndex++) {
            if (gCommandListBLayoutView.entries[packEntryIndex].present != 0) {
                if (packEntryIndex == gCommandListBLayoutView.selectedEntry) {
                    x3_njStringSetTint(gCommandListBLayoutView.block.primary[packEntryIndex], 0x80767B5D);
                    x3_njStringSetTint(gCommandListBLayoutView.block.secondary[packEntryIndex], 0x80767B5D);
                } else {
                    x3_njStringSetTint(gCommandListBLayoutView.block.primary[packEntryIndex], 0x80656565);
                    x3_njStringSetTint(gCommandListBLayoutView.block.secondary[packEntryIndex], 0x80656565);
                }
            } else {
                x3_njStringSetTint(gCommandListBLayoutView.block.primary[packEntryIndex], 0x80323232);
                x3_njStringSetTint(gCommandListBLayoutView.block.secondary[packEntryIndex], 0x80323232);
            }
        }
    }
    gCommandListBLayoutView.selectedRow = gCommandListBLayoutView.selectedEntry + gCommandListBLayoutView.scrollBase;
}

typedef unsigned int u32;

typedef signed short s16;

typedef unsigned long long u64;

typedef struct CommandListBEntryLocal {
    s32 text;   /* 0x00 */
    s32 unk_04; /* 0x04 */
    s32 value;  /* 0x08 */
    s32 value2; /* 0x0C */
    s32 flag;   /* 0x10 */
    s32 unk_14; /* 0x14 */
} CommandListBEntryLocal;

typedef struct NjPlaneText {
    f32 pos[2]; /* 0x00 */
    u8 unmodeled_08[0xF8];
} NjPlaneText;

typedef struct NjPlaneSheetBox {
    u8 unmodeled_00[0x1A];
    s16 rowCount;  /* 0x1A */
    s16 scrollRow; /* 0x1C */
    u8 unmodeled_1E[0x12];
} NjPlaneSheetBox;

typedef struct NjPlaneObject {
    u8 unmodeled_00[0x10];
    u8 sub[0x180];
} NjPlaneObject;

typedef struct CommandListBDrawView {
    f32 headerX;                          /* 0x00 */
    f32 headerY;                          /* 0x04 */
    u8 unk_08[0x10];                      /* 0x08 */
    s32 headerText0;                      /* 0x18 */
    s32 headerText1;                      /* 0x1C */
    u8 unk_20[0x10];                      /* 0x20 */
    SlotPlane planeSlots[5];              /* 0x30: the block at gNjPlaneBlockStorage */
    NjPlaneText text[2][0x80];            /* 0x3F0: primary strings, then secondary strings */
    CommandListBEntryLocal entries[0x80]; /* 0x103F0 */
    NjPlaneSheetBox sheetBox;             /* 0x10FF0 */
    NjPlaneObject objects[4];             /* 0x11020 */
    s32 objectActive[4];                  /* 0x11660 */
    u8 unmodeled_11670[0x20];             /* 0x11670 */
    s32 packEntryCount;                   /* 0x11690 */
    s32 selectedEntry;                    /* 0x11694 */
    s32 scrollBase;                       /* 0x11698 */
    s32 selectedRow;                      /* 0x1169C */
    u32 layoutMode;                       /* 0x116A0 */
    s32 enabled;                          /* 0x116A4 */
} CommandListBDrawView;

#define gCommandListBDrawView (*(CommandListBDrawView *)x3_gNjPlaneRegistryStorage)

typedef union NjRowTransform {
    f32 words[12];
    u64 pairs[6];
} NjRowTransform;

extern s32 x3_gMrPackSheet[12];
void x3_scrollBarDraw(s16 *rect, s32 count, s32 b, s32 c);
void x3_sheetFrameDrawGrid(s32 *sheet);
void x3_reservePanelFrameDraw(s32 a, s32 b);
void x3_drawThreeColumnPanel(s32 a, s32 b);
void x3_esChoicePanelDraw(void);
void x3_njPlaneTintVectorSetRgba(NjRowTransform *transform, s32 a, s32 b, s32 c, s32 d);
void x3_xglDirectQueueLineScaled(u64 start, u64 end, NjRowTransform *transform);
void x3_njPlaneDrawBoxBlend(NjPlane *plane, s32 a, u32 b, s32 c);
void x3_njPlaneDrawRectTwoColors(NjPlane *plane);
s32 x3_xglFontDrawDigitsLower(s32 x, s32 y, s32 value, s32 digits);
void x3_sheetFrameDrawText(s32 *sheet, s32 row, u32 colour, s32 text);
void x3_sheetFrameDrawValue(s32 *sheet, s32 row, u32 colour, s32 value);
void x3_sheetFrameSetCellAlpha(s32 *sheet, s32 row, s32 alpha);
void x3_sheetFrameDrawBox(void *box);
void x3_drawObjectRefresh(void *object);

/* Mode B draw (commandListTickModeB): frame, header and entry rows for the current layoutMode.
 * Modes 2-4 draw the sheet, mode 5 the object list and mode 6 the numbered rows. */
void x3_commandListModeBDraw(void) {
    NjRowTransform transform;
    s16 rect[4];
    s32 rectLeft;
    s32 rectTop;
    s32 rectRight;
    s32 rectBottom;
    s32 stateMask;
    s32 colorIndex;
    s32 i;
    s32 waveValue;

    stateMask = x3_xglFontGetStateMask();
    colorIndex = x3_xglFontGetDepthIndex();
    if (gCommandListBDrawView.enabled != 0) {
        switch (gCommandListBDrawView.layoutMode) {
        case 1:
        case 9:
            x3_njPlaneDrawBoxBlend(&gCommandListBDrawView.planeSlots[0].plane, 0x11, 0x73312A29, 1);
            x3_njPlaneDrawBoxBlend(&gCommandListBDrawView.planeSlots[1].plane, 0x11, 0x73312A29, 1);
            x3_njPlaneTintVectorSetRgba(&transform, 50, 55, 66, 128);
            for (i = 0; i < gCommandListBDrawView.packEntryCount; i++) {
                transform.words[4] = gCommandListBDrawView.planeSlots[0].plane.offset_x + 3.0f;
                transform.words[8] = gCommandListBDrawView.planeSlots[0].plane.offset_x +
                                     gCommandListBDrawView.planeSlots[0].plane.width - 3.0f;
                transform.words[5] = transform.words[9] = gCommandListBDrawView.headerY + 14.0f + i * 25.0f;
                x3_xglDirectQueueLineScaled(transform.pairs[2], transform.pairs[4], &transform);
                transform.words[4] = gCommandListBDrawView.planeSlots[1].plane.offset_x + 3.0f;
                transform.words[8] = gCommandListBDrawView.planeSlots[1].plane.offset_x +
                                     gCommandListBDrawView.planeSlots[1].plane.width - 3.0f;
                transform.words[5] = transform.words[9] = gCommandListBDrawView.headerY + 14.0f + i * 25.0f;
                x3_xglDirectQueueLineScaled(transform.pairs[2], transform.pairs[4], &transform);
            }
            x3_fontQueueColorState(0x80562E2D);
            x3_xglFontDrawStringScaled(((s32)gCommandListBDrawView.headerX * 16 + 0x70E8) & 0xFFF8,
                                    ((s32)gCommandListBDrawView.headerY * 16 + 0x7218) & 0xFFF8,
                                    gCommandListBDrawView.headerText0, 13);
            x3_xglFontDrawStringScaled(((s32)gCommandListBDrawView.headerX * 16 + 0x7AB8) & 0xFFF8,
                                    ((s32)gCommandListBDrawView.headerY * 16 + 0x7218) & 0xFFF8,
                                    gCommandListBDrawView.headerText1, 13);
            waveValue = x3_sineWaveFastGet();
            x3_njPlaneSetLevel(&gCommandListBDrawView.planeSlots[4].plane, (waveValue + 42));
            x3_njPlaneDrawRectTwoColors(&gCommandListBDrawView.planeSlots[4].plane);
            rectLeft = rectRight = ((s32)((f32 *)x3_gMrPackStateBlock)[0]) * 16;
            rectTop = rectBottom = (s32)((f32 *)x3_gMrPackStateBlock)[1] * 16;
            rectRight += 0x7148;
            rectBottom += 0x77D8;
            rect[0] = rectLeft + 0x6FF8;
            rect[1] = rectTop + 0x7328;
            rect[2] = rectRight;
            rect[3] = rectBottom;
            x3_scrollBarDraw(rect, 3, 3, 0);
            for (i = 0; i < gCommandListBDrawView.packEntryCount; i++) {
                x3_njStringDraw(&gCommandListBDrawView.text[0][i]);
                if (gCommandListBDrawView.entries[i].flag != 0) {
                    if (i == gCommandListBDrawView.selectedEntry) {
                        x3_njStringSetTint(&gCommandListBDrawView.text[0][i], 0x80767B5DULL);
                        x3_fontQueueColorState(0x80767B5D);
                    } else {
                        x3_njStringSetTint(&gCommandListBDrawView.text[0][i], 0x80656565ULL);
                        x3_fontQueueColorState(0x80656565);
                    }
                } else {
                    x3_njStringSetTint(&gCommandListBDrawView.text[0][i], 0x80323232ULL);
                    x3_fontQueueColorState(0x80323232);
                }
                rect[0] = (s16)((s32)gCommandListBDrawView.text[1][i].pos[0] * 16 + 0x6FF8);
                rect[1] = (s16)((s32)gCommandListBDrawView.text[1][i].pos[1] * 16 + 0x71F8);
                /* kept: the u16 casts of the rect words are needed for the match */
                x3_xglFontDrawDigitsLower((u16)rect[0], (u16)rect[1], gCommandListBDrawView.entries[i].value, 16);
            }
            break;
        case 8:
            x3_njPlaneDrawBoxBlend(&gCommandListBDrawView.planeSlots[0].plane, 0x11, 0x73312A29, 1);
            x3_njPlaneTintVectorSetRgba(&transform, 50, 55, 66, 128);
            for (i = 0; i < gCommandListBDrawView.packEntryCount; i++) {
                transform.words[4] = gCommandListBDrawView.planeSlots[0].plane.offset_x + 3.0f;
                transform.words[8] = gCommandListBDrawView.planeSlots[0].plane.offset_x +
                                     gCommandListBDrawView.planeSlots[0].plane.width - 3.0f;
                transform.words[5] = transform.words[9] = gCommandListBDrawView.headerY + 14.0f + i * 25.0f;
                x3_xglDirectQueueLineScaled(transform.pairs[2], transform.pairs[4], &transform);
                transform.words[4] = gCommandListBDrawView.planeSlots[1].plane.offset_x + 3.0f;
                transform.words[8] = gCommandListBDrawView.planeSlots[1].plane.offset_x +
                                     gCommandListBDrawView.planeSlots[1].plane.width - 3.0f;
                transform.words[5] = transform.words[9] = gCommandListBDrawView.headerY + 14.0f + i * 25.0f;
                x3_xglDirectQueueLineScaled(transform.pairs[2], transform.pairs[4], &transform);
            }
            x3_fontQueueColorState(0x80562E2D);
            x3_xglFontDrawStringScaled(((s32)gCommandListBDrawView.headerX * 16 + 0x70E8) & 0xFFF8,
                                    ((s32)gCommandListBDrawView.headerY * 16 + 0x7218) & 0xFFF8,
                                    gCommandListBDrawView.headerText0, 13);
            waveValue = x3_sineWaveFastGet();
            x3_njPlaneSetLevel(&gCommandListBDrawView.planeSlots[4].plane, (waveValue + 42));
            x3_njPlaneDrawRectTwoColors(&gCommandListBDrawView.planeSlots[4].plane);
            rectLeft = rectRight = ((s32)((f32 *)x3_gMrPackStateBlock)[0]) * 16;
            rectTop = rectBottom = (s32)((f32 *)x3_gMrPackStateBlock)[1] * 16;
            rectRight += 0x7148;
            rectBottom += 0x77D8;
            rect[0] = rectLeft + 0x6FF8;
            rect[1] = rectTop + 0x7328;
            rect[2] = rectRight;
            rect[3] = rectBottom;
            x3_scrollBarDraw(rect, 3, 3, 0);
            for (i = 0; i < gCommandListBDrawView.packEntryCount; i++) {
                x3_njStringDraw(&gCommandListBDrawView.text[0][i]);
                if (gCommandListBDrawView.entries[i].flag != 0) {
                    if (i == gCommandListBDrawView.selectedEntry) {
                        x3_njStringSetTint(&gCommandListBDrawView.text[0][i], 0x80767B5DULL);
                        x3_fontQueueColorState(0x80767B5D);
                    } else {
                        x3_njStringSetTint(&gCommandListBDrawView.text[0][i], 0x80656565ULL);
                        x3_fontQueueColorState(0x80656565);
                    }
                } else {
                    x3_njStringSetTint(&gCommandListBDrawView.text[0][i], 0x80323232ULL);
                    x3_fontQueueColorState(0x80323232);
                }
            }
            break;
        case 2:
        case 3:
        case 4:
            x3_xglFontSetDepthIndex(0xFFFFF1);
            x3_sheetFrameDrawGrid(x3_gMrPackSheet);
            waveValue = x3_sineWaveFastGet();
            x3_sheetFrameSetCellAlpha(x3_gMrPackSheet, gCommandListBDrawView.selectedRow, (waveValue + 42) & 0xFF);
            for (i = 0; i < 14; i++) {
                if (gCommandListBDrawView.entries[gCommandListBDrawView.scrollBase + i].text != 0) {
                    if (gCommandListBDrawView.entries[gCommandListBDrawView.scrollBase + i].flag != 0) {
                        if (gCommandListBDrawView.selectedRow == gCommandListBDrawView.scrollBase + i) {
                            x3_sheetFrameDrawText(
                                x3_gMrPackSheet, gCommandListBDrawView.scrollBase + i, 0x80767B5D,
                                gCommandListBDrawView.entries[gCommandListBDrawView.scrollBase + i].text);
                            x3_sheetFrameDrawValue(
                                x3_gMrPackSheet, gCommandListBDrawView.scrollBase + i, 0x80767B5D,
                                gCommandListBDrawView.entries[gCommandListBDrawView.scrollBase + i].value);
                        } else {
                            x3_sheetFrameDrawText(
                                x3_gMrPackSheet, gCommandListBDrawView.scrollBase + i, 0x80656565,
                                gCommandListBDrawView.entries[gCommandListBDrawView.scrollBase + i].text);
                            x3_sheetFrameDrawValue(
                                x3_gMrPackSheet, gCommandListBDrawView.scrollBase + i, 0x80656565,
                                gCommandListBDrawView.entries[gCommandListBDrawView.scrollBase + i].value);
                        }
                    } else {
                        x3_sheetFrameDrawText(x3_gMrPackSheet, gCommandListBDrawView.scrollBase + i, 0x80323232,
                                           gCommandListBDrawView.entries[gCommandListBDrawView.scrollBase + i].text);
                        x3_sheetFrameDrawValue(x3_gMrPackSheet, gCommandListBDrawView.scrollBase + i, 0x80323232,
                                            gCommandListBDrawView.entries[gCommandListBDrawView.scrollBase + i].value);
                    }
                }
            }
            gCommandListBDrawView.sheetBox.rowCount = (gCommandListBDrawView.packEntryCount + 1) / 2;
            gCommandListBDrawView.sheetBox.scrollRow = gCommandListBDrawView.scrollBase / 2;
            x3_sheetFrameDrawBox(&gCommandListBDrawView.sheetBox);
            break;
        case 5:
            x3_xglFontSetDepthIndex(0xFFFFF1);
            x3_reservePanelFrameDraw(85, 156);
            waveValue = x3_sineWaveFastGet();
            x3_njPlaneSetLevel(&gCommandListBDrawView.planeSlots[4].plane, (waveValue + 42));
            x3_njPlaneDrawRectTwoColors(&gCommandListBDrawView.planeSlots[4].plane);
            for (i = 0; i < gCommandListBDrawView.packEntryCount; i++) {
                if (gCommandListBDrawView.selectedRow == i) {
                    x3_njStringSetTint(gCommandListBDrawView.objects[i].sub, 0x80767B5DULL);
                } else {
                    x3_njStringSetTint(gCommandListBDrawView.objects[i].sub, 0x80656565ULL);
                }
            }
            if (gCommandListBDrawView.objectActive[0] != 0) {
                x3_drawObjectRefresh(&gCommandListBDrawView.objects[0]);
            }
            if (gCommandListBDrawView.objectActive[1] != 0) {
                x3_drawObjectRefresh(&gCommandListBDrawView.objects[1]);
            }
            if (gCommandListBDrawView.objectActive[2] != 0) {
                x3_drawObjectRefresh(&gCommandListBDrawView.objects[2]);
            }
            if (gCommandListBDrawView.objectActive[3] != 0) {
                x3_drawObjectRefresh(&gCommandListBDrawView.objects[3]);
            }
            break;
        case 6:
            x3_drawThreeColumnPanel(48, 101);
            rect[0] = -29704;
            rect[1] = 30792;
            rect[2] = -29448;
            rect[3] = -31800;
            x3_scrollBarDraw(rect, gCommandListBDrawView.packEntryCount, 7, gCommandListBDrawView.scrollBase);
            waveValue = x3_sineWaveFastGet();
            x3_njPlaneSetLevel(&gCommandListBDrawView.planeSlots[4].plane, (waveValue + 42));
            x3_njPlaneDrawRectTwoColors(&gCommandListBDrawView.planeSlots[4].plane);
            for (i = 0; i < 7; i++) {
                if (gCommandListBDrawView.entries[gCommandListBDrawView.scrollBase + i].flag != 0) {
                    if (i == gCommandListBDrawView.selectedEntry) {
                        x3_njStringSetTint(&gCommandListBDrawView.text[0][i], 0x80767B5DULL);
                        x3_fontQueueColorState(0x80767B5D);
                    } else {
                        x3_njStringSetTint(&gCommandListBDrawView.text[0][i], 0x80656565ULL);
                        x3_fontQueueColorState(0x80656565);
                    }
                } else {
                    x3_njStringSetTint(&gCommandListBDrawView.text[0][i], 0x80323232ULL);
                    x3_fontQueueColorState(0x80323232);
                }
                if (gCommandListBDrawView.entries[gCommandListBDrawView.scrollBase + i].text != 0) {
                    rect[0] = (s16)((s32)(gCommandListBDrawView.headerX + 314.0f) * 16 + 0x6FF8);
                    rect[1] = (s16)((s32)(gCommandListBDrawView.headerY + 18.0f + i * 22.0f) * 16 + 0x71F8);
                    x3_xglFontDrawDigitsLower((u16)rect[0], (u16)rect[1],
                                           gCommandListBDrawView.entries[gCommandListBDrawView.scrollBase + i].value2,
                                           16);
                    rect[0] = (s16)((s32)(gCommandListBDrawView.headerX + 376.0f) * 16 + 0x6FF8);
                    rect[1] = (s16)((s32)(gCommandListBDrawView.headerY + 18.0f + i * 22.0f) * 16 + 0x71F8);
                    x3_xglFontDrawDigitsLower((u16)rect[0], (u16)rect[1],
                                           gCommandListBDrawView.entries[gCommandListBDrawView.scrollBase + i].value,
                                           16);
                }
                x3_njStringDraw(&gCommandListBDrawView.text[0][i]);
            }
            break;
        case 10: x3_esChoicePanelDraw(); break;
        case 0:
        case 7:
        default: break;
        }
    }
    x3_fontQueueColorState(stateMask);
    x3_xglFontSetDepthIndex(colorIndex);
}

/* ---- head of former main/tu367.c ---- */
extern const s32 x3_gEquipPosToJointTable[20];

typedef struct BattleEntry {
    u8 unmodeled_00[0x1A];
    unsigned short kind;
    u8 unmodeled_1C[0x38 - 0x1C];
} BattleEntry;

BattleEntry *x3_batUnitRecordGet(s32 index);

/* ---- former main/tu367.c ---- */
/* For equipPosition 18..194 returns 15, 16 or 17 by the low two bits of the record batUnitRecordGet gives;
   otherwise returns gEquipPosToJointTable[equipPosition]. */
s32 x3_unitPortraitGlyph(s32 equipPosition) {
    BattleEntry *characterInfo;

    if ((equipPosition - 18) < 177U) {
        characterInfo = x3_batUnitRecordGet(equipPosition);
        if ((characterInfo->kind & 3) == 0) {
            return 15;
        }
        if ((characterInfo->kind & 3) == 1) {
            return 17;
        }
        if ((characterInfo->kind & 3) == 2) {
            return 16;
        }
    }
    return x3_gEquipPosToJointTable[equipPosition];
}

/* The 20-entry word table read by unitPortraitGlyph (its .rodata). */
const s32 x3_gEquipPosToJointTable[20] = {0, 1, 7, 4, 5, 2, 6, 3, 9, 10, 8, 0, 0, 11, 12, 13, 14, 0, 0, 0};

extern s32 gSlotUsedFlags[35];

/* One 0x370-byte record: the first word is the only field the code in this unit touches. */
typedef struct SceneRecord {
    s32 sceneFlag;
    u8 unk_04[0x370 - 0x04];
} SceneRecord;

/* Stores value into the 32-bit slot of gSlotUsedFlags at index (negative indices are ignored). */
void x3_slotUsedFlagSet(s32 slotNumber, s32 usedFlag) {
    if (slotNumber >= 0) {
        gSlotUsedFlags[slotNumber] = usedFlag;
    }
}

extern SceneRecord gSceneRecords[];

/* Stores value into the first word of the 0x370-byte record selected by index (only records 0 and 1 exist). */
void x3_sceneRecordFlagWordSet(u32 sceneRecordNumber, s32 sceneFlagValue) {
    if (sceneRecordNumber < 2U) {
        gSceneRecords[sceneRecordNumber].sceneFlag = sceneFlagValue;
    }
}

/* .bss, autobss: the uninitialized data of this file, in address order. */
extern SceneRecord gSceneRecords[3];
extern s32 gScenePlanePassRecords[2656];
extern s32 gSceneQueueWords[32];
extern s32 gSceneValueWords[32];
extern s32 gCounterCells[12];
extern s8 gSceneLaneMode[];

/* ---- head of former main/tu368.c ---- */
#include "gs.h"
#include "main/xgl_direct_queue.h"
#include "main/xgl_2.h"
#include "main/xenoActor.h"

/* Slot record, stride 0x370: the slots of the state block gTurnOrderLane and of gSceneSlots / gSceneFlagSlots. */
typedef struct SceneSlot {
    s32 activityMode; /* 0x00 */
    s32 unk_04;       /* 0x04 */
    s32 flagPositive; /* 0x08 */
    s32 enabled;      /* 0x0C */
    u8 unk_10[0x360];
} SceneSlot;

/* Cell array of the plane group: 0xC0-byte cells from +0x140 on, passed to the cell helpers by address. */
typedef struct PlaneCellArray {
    u8 unk_000[0x140];
    u8 cells[14][0xC0];
} PlaneCellArray;

/* Object of the plane group: three NjPlane records plus the words this TU reads and writes. */
#include "main/sceneStateBlock.h"

/* ---- former main/tu368.c ---- */
void x3_planeGroupInit(PlaneGroup *planeGroup) {
    NjPlane *plane;

    plane = &planeGroup->plane_f0;
    x3_njPlaneInit(plane);
    x3_njPlaneInit(&planeGroup->plane_1b0);
    x3_njPlaneInit(&planeGroup->plane_270);
    x3_njPlaneSetTint(plane, 13.0f, 13.0f, 24.0f);
}

typedef struct PlaneGroupView {
    f32 posX; /* 0x00 */
    f32 posY; /* 0x04 */
    u8 unk_08[0x08];
    f32 unk_10; /* 0x10 */
    f32 unk_14; /* 0x14 */
    u8 unk_18[0x08];
    f32 level;  /* 0x20 */
    f32 unk_24; /* 0x24 */
    u8 unk_28[0xF0 - 0x28];
    NjPlane plane_f0; /* 0xF0 */
    u8 unk_170[0x40];
    NjPlane plane_1b0; /* 0x1B0 */
    u8 unk_230[0x40];
    NjPlane plane_270; /* 0x270 */
    u8 unk_2F0[0x50];
    f32 alpha; /* 0x340 */
    u8 unk_344[0x0C];
    f32 unk_350; /* 0x350 */
    f32 unk_354; /* 0x354 */
    f32 unk_358; /* 0x358 */
    f32 unk_35C; /* 0x35C */
    u8 unk_360[0x08];
    s32 highlightFlag; /* 0x368 */
} PlaneGroupView;

/* Sets the origin of plane_f0 to (originX, originY); plane_1b0 and plane_270 get (originX - 4, 2), clamped at 0. */
void x3_planeGroupSetOrigins(PlaneGroupView *planeGroup, s32 originX, s32 originY) {
    s32 leftX;

    leftX = originX - 4;
    if (leftX < 0) {
        leftX = 0;
    }
    x3_njPlaneSetSize(&planeGroup->plane_f0, originX, originY);
    x3_njPlaneSetSize(&planeGroup->plane_1b0, leftX, 2.0f);
    x3_njPlaneSetSize(&planeGroup->plane_270, leftX, 2.0f);
}

/* Positions the three planes of the group: plane_f0 at (x, y), the two tinted planes at x + 2
   and y + 2 (the third one relative to plane_f0's origin_y). */
void x3_planeGroupSetOffset(PlaneGroup *planeGroup, f32 x, f32 y) {
    f32 shiftedX;

    x3_njPlaneSetOffset(&planeGroup->plane_f0, x, y);
    shiftedX = x + 2.0f;
    x3_njPlaneSetOffset(&planeGroup->plane_1b0, shiftedX, y + 2.0f);
    x3_njPlaneSetOffset(&planeGroup->plane_270, shiftedX, (y + planeGroup->plane_f0.height) - 4.0f);
}

/* Sets the tint of the two tinted planes (plane_1b0, plane_270) from integer r, g, b. */
void x3_planeGroupSetTint(PlaneGroup *planeGroup, s32 x, s32 y, s32 z) {
    f32 tintR;
    f32 tintG;
    f32 tintB;

    tintR = x;
    tintG = y;
    tintB = z;
    x3_njPlaneSetTint(&planeGroup->plane_1b0, tintR, tintG, tintB);
    x3_njPlaneSetTint(&planeGroup->plane_270, tintR, tintG, tintB);
}

/* Tints the two highlight planes red when highlightFlag is set, then submits the three planes
   of the group. */
void x3_planeGroupRefresh(PlaneGroup *planeGroup) {
    extern s32 x3_njPlaneSubmitGsRecords();
    NjPlane *tintedPlaneA;
    NjPlane *tintedPlaneB;

    tintedPlaneA = &planeGroup->plane_1b0;
    tintedPlaneB = &planeGroup->plane_270;
    if (planeGroup->highlightFlag != 0) {
        x3_njPlaneSetTint(tintedPlaneA, 255.0f, 0.0f, 0.0f);
        x3_njPlaneSetTint(tintedPlaneB, 255.0f, 0.0f, 0.0f);
    }
    x3_njPlaneSubmitGsRecords(&planeGroup->plane_f0);
    x3_njPlaneSubmitGsRecords(tintedPlaneA);
    x3_njPlaneSubmitGsRecords(tintedPlaneB);
}

typedef enum GroupState { GROUP_STATE_NONE } GroupState;

typedef struct PlaneGroupAlt {
    f32 posX; /* 0x00 */
    f32 posY; /* 0x04 */
    u8 unk_008[8];
    s32 stateC; /* 0x10 */
    s32 stateD; /* 0x14 */
    u8 unk_018[8];
    f32 anchorX; /* 0x20 */
    f32 anchorY; /* 0x24 */
    u8 unk_028[8];
    NjPlane plane_30; /* 0x30 */
    u8 unk_0B0[0x40];
    NjPlane plane_f0; /* 0xF0 */
    u8 unk_170[0x40];
    NjPlane plane_1b0; /* 0x1B0 */
    u8 unk_230[0x40];
    NjPlane plane_270; /* 0x270 */
    u8 unk_2F0[0x40];
    s32 layoutX;             /* 0x330 */
    s32 layoutY;             /* 0x334 */
    GroupState activityMode; /* 0x338 */
    u8 unk_33C[4];
    f32 alpha;   /* 0x340 */
    s32 enabled; /* 0x344 */
    u8 unk_348[8];
    s32 stateG[4];     /* 0x350 */
    s32 stateH;        /* 0x360 */
    s32 stateI;        /* 0x364 */
    s32 highlightFlag; /* 0x368 */
    s32 stateJ;        /* 0x36C */
} PlaneGroupAlt;

extern s32 x3_gSceneOriginTable[6];

/* Resets a PlaneGroupAlt: plane_30 is placed at (26, 45), the planes are initialized, and the layout and state fields
 * are set. */
void x3_planeGroupReset(PlaneGroupAlt *planeGroup) {
    x3_njPlaneInit(&planeGroup->plane_30);
    x3_njPlaneSetSize(&planeGroup->plane_30, 26.0f, 45.0f);
    x3_planeGroupInit(planeGroup);
    planeGroup->enabled = 0;
    planeGroup->layoutX = 30;
    planeGroup->layoutY = 57;
    planeGroup->anchorX = x3_gSceneOriginTable[0];
    planeGroup->activityMode = 5;
    planeGroup->posX = 0;
    planeGroup->posY = 0;
    planeGroup->stateH = 0;
    planeGroup->stateC = 0;
    planeGroup->stateD = 0;
    planeGroup->anchorY = 0;
    planeGroup->stateG[0] = 0;
    planeGroup->stateG[1] = 0;
    planeGroup->stateG[2] = 0;
    planeGroup->stateG[3] = 0;
    planeGroup->stateI = 0;
    planeGroup->stateJ = 0;
    planeGroup->highlightFlag = 0;
}

typedef struct PlaneGroupLocal {
    f32 posX; /* 0x00 */
    f32 posY; /* 0x04 */
    u8 unk_08[0x08];
    f32 unk_10; /* 0x10 */
    f32 unk_14; /* 0x14 */
    u8 unk_18[0x08];
    f32 level;  /* 0x20 */
    f32 unk_24; /* 0x24 */
    u8 unk_28[0xF0 - 0x28];
    NjPlane plane_f0; /* 0xF0 */
    u8 unk_170[0x40];
    NjPlane plane_1b0; /* 0x1B0 */
    u8 unk_230[0x40];
    NjPlane plane_270; /* 0x270 */
    u8 unk_2F0[0x50];
    f32 alpha; /* 0x340 */
    u8 unk_344[0x0C];
    f32 unk_350; /* 0x350 */
    f32 unk_354; /* 0x354 */
    f32 unk_358; /* 0x358 */
    f32 unk_35C; /* 0x35C */
    u8 unk_360[0x08];
    s32 highlightFlag; /* 0x368 */
} PlaneGroupLocal;

/* Sets the position (posX, posY), the level from gSceneOriginTable[0], alpha 128 and clears the remaining fields. */
void x3_planeGroupSetPosition(PlaneGroupLocal *planeGroup, f32 posX, f32 posY) {
    planeGroup->level = x3_gSceneOriginTable[0];
    planeGroup->alpha = 128.0f;
    planeGroup->posY = posY;
    planeGroup->unk_350 = 0;
    planeGroup->unk_354 = 0;
    planeGroup->unk_358 = 0;
    planeGroup->unk_35C = 0;
    planeGroup->unk_10 = 0;
    planeGroup->unk_14 = 0;
    planeGroup->unk_24 = 0;
    planeGroup->posX = posX;
}

extern s32 gSceneQueueWords[];

/* Stores value at tableIndex of gTurnOrderLane.queue when wrapped is set (indices from wrapLimit on are
   shifted up by wrapLimit), otherwise in gSceneQueueWords. */
void x3_sceneWordTableStore(s32 tableIndex, s32 value, s32 wrapped) {
    if (wrapped != 0) {
        if (tableIndex < x3_gTurnOrderLane.currentIndex) {
            x3_gTurnOrderLane.queue[tableIndex] = value;
        } else {
            x3_gTurnOrderLane.queue[tableIndex + x3_gTurnOrderLane.currentIndex] = value;
        }
    } else {
        gSceneQueueWords[tableIndex] = value;
    }
}

extern s32 gSceneValueWords[];

/* Writes tableValue into gSceneValueWords at tableIndex. */
void x3_valueTableSet(s32 tableIndex, s32 tableValue) {
    gSceneValueWords[tableIndex] = tableValue;
}

/* Stores alpha in the plane group. */
void x3_planeGroupSetAlpha(PlaneGroup *planeGroup, s32 alpha) {
    planeGroup->alpha = alpha;
}

typedef struct PlaneGroupOther {
    f32 originX; /* 0x00 */
    f32 originY; /* 0x04 */
    u8 unk_08[0x0C];
    f32 pulse14; /* 0x14 */
    u8 unk_18[0x0C];
    f32 pulse24; /* 0x24 */
    u8 unk_28[0x08];
    NjPlane plane_30; /* 0x30 */
    u8 unk_B0[0x40];
    NjPlane plane_f0; /* 0xF0 */
    u8 unk_170[0x40];
    NjPlane plane_1b0; /* 0x1B0 */
    u8 unk_230[0x40];
    NjPlane plane_270; /* 0x270 */
    u8 unk_2F0[0x40];
    s32 posA;  /* 0x330 */
    s32 posB;  /* 0x334 */
    s32 stage; /* 0x338 */
    u8 unk_33C[0x04];
    f32 alpha; /* 0x340 */
    u8 unk_344[0x0C];
    f32 planeOffsetX; /* 0x350 */
    f32 planeOffsetY; /* 0x354 */
    f32 planeTintX;   /* 0x358 */
    f32 planeTintY;   /* 0x35C */
    s32 counter;      /* 0x360 */
    u8 unk_364[0x04];
    s32 highlightFlag; /* 0x368 */
} PlaneGroupOther;

/* Runs one frame of the PlaneGroupOther animation, selected by stage: 2 resets, 3 steps the slide (counter 0..8), 4
 * pulses, 5 and 1/6 reset the group. */
void x3_planeGroupStageStep(PlaneGroupOther *planeGroup) {
    NjPlane *activePlane;
    s32 advancedCounter;
    f32 counterAsFloat;
    s32 planeOriginX;
    s32 planeOriginY;

    switch (planeGroup->stage) {
    case 2:
        activePlane = &planeGroup->plane_30;
        x3_njPlaneSetSize(activePlane, 26.0f, 45.0f);
        planeGroup->planeOffsetX = 0.0f;
        planeGroup->planeOffsetY = 0.0f;
        planeGroup->planeTintX = 0.0f;
        planeGroup->planeTintY = 0.0f;
        x3_njPlaneSetTint(activePlane, 77.0f, 77.0f, 77.0f);
        planeGroup->posA = 30;
        planeGroup->posB = 57;
        x3_planeGroupSetOrigins((PlaneGroup *)planeGroup, 30, 57);
        x3_planeGroupSetTint((PlaneGroup *)planeGroup, 9, 10, 11);
        break;
    case 3:
        if (planeGroup->counter < 9) {
            activePlane = &planeGroup->plane_30;
            advancedCounter = planeGroup->counter + 1;
            planeGroup->counter = advancedCounter;
            counterAsFloat = advancedCounter;
            x3_njPlaneSetSize(activePlane, 26.0f - counterAsFloat * 2.6f, 45.0f - counterAsFloat * 4.5f);
            planeGroup->planeOffsetX = planeGroup->planeOffsetX + 1.3f;
            planeGroup->planeOffsetY = planeGroup->planeOffsetY + 2.25f;
            x3_njPlaneSetTint(activePlane, 128.0f, 128.0f, 128.0f);
            planeGroup->alpha = 128.0f;
            planeOriginX = (30.0f - planeGroup->counter * 3.0f);
            planeOriginY = (57.0f - planeGroup->counter * 5.7f);
            planeGroup->planeTintX = planeGroup->planeTintX + 1.5f;
            planeGroup->planeTintY = planeGroup->planeTintY + 2.85f;
            x3_planeGroupSetOrigins((PlaneGroup *)planeGroup, planeOriginX, planeOriginY);
            x3_planeGroupSetTint((PlaneGroup *)planeGroup, 9, 10, 11);
            break;
        }
        planeGroup->alpha = 0.0f;
        activePlane = &planeGroup->plane_30;
        break;
    case 4:
        if (planeGroup->counter == 0) {
            planeGroup->pulse14 = 3.5f;
        } else if (planeGroup->counter < 8) {
            planeGroup->pulse24 = 448.0f;
            planeGroup->pulse14 = planeGroup->pulse14 + 2.0f;
        }
        x3_planeGroupSlideToLabelY((PlaneGroup *)planeGroup);
        activePlane = &planeGroup->plane_30;
        planeGroup->counter = planeGroup->counter + 1;
        break;
    case 5:
        activePlane = &planeGroup->plane_30;
        planeGroup->counter = 0;
        planeGroup->planeOffsetX = 0.0f;
        planeGroup->planeOffsetY = 0.0f;
        planeGroup->planeTintX = 0.0f;
        planeGroup->planeTintY = 0.0f;
        x3_njPlaneSetSize(activePlane, 26.0f, 45.0f);
        x3_njPlaneSetTint(activePlane, 128.0f, 128.0f, 128.0f);
        planeGroup->alpha = 0.0f;
        planeGroup->posA = 30;
        planeGroup->posB = 57;
        x3_planeGroupSetOrigins((PlaneGroup *)planeGroup, 30, 57);
        x3_planeGroupSetOffset((PlaneGroup *)planeGroup, planeGroup->originX, planeGroup->originY);
        x3_planeGroupSetTint((PlaneGroup *)planeGroup, 105, 179, 168);
        break;
    case 1:
    case 6:
        activePlane = &planeGroup->plane_30;
        planeGroup->counter = 0;
        planeGroup->planeOffsetX = 0.0f;
        planeGroup->planeOffsetY = 0.0f;
        planeGroup->planeTintX = 0.0f;
        planeGroup->planeTintY = 0.0f;
        x3_njPlaneSetSize(activePlane, 26.0f, 45.0f);
        x3_njPlaneSetTint(activePlane, 128.0f, 128.0f, 128.0f);
        planeGroup->posA = 30;
        planeGroup->posB = 57;
        x3_planeGroupSetOrigins((PlaneGroup *)planeGroup, 30, 57);
        x3_planeGroupSetOffset((PlaneGroup *)planeGroup, planeGroup->originX, planeGroup->originY);
        x3_planeGroupSetTint((PlaneGroup *)planeGroup, 105, 179, 168);
        if (planeGroup->highlightFlag != 0) {
            x3_planeGroupSetTint((PlaneGroup *)planeGroup, 255, 0, 0);
        }
        break;
    case 0:
    default: activePlane = &planeGroup->plane_30; break;
    }
    x3_njPlaneSetOffset(activePlane, (planeGroup->originX + 2.0f) + planeGroup->planeOffsetX,
                     (planeGroup->originY + 6.0f) + planeGroup->planeOffsetY);
    x3_planeGroupSetOffset((PlaneGroup *)planeGroup, planeGroup->originX + planeGroup->planeTintX,
                        planeGroup->originY + planeGroup->planeTintY);
}

typedef struct PlaneGroupSecond {
    f32 posX; /* 0x00 */
    f32 posY; /* 0x04 */
    u8 unk_08[0x08];
    f32 unk_10; /* 0x10 */
    f32 unk_14; /* 0x14 */
    u8 unk_18[0x08];
    f32 level;  /* 0x20 */
    f32 unk_24; /* 0x24 */
    u8 unk_28[0x30 - 0x28];
    NjPlane plane_30; /* 0x30 */
    u8 unk_B0[0xF0 - 0xB0];
    NjPlane plane_f0; /* 0xF0 */
    u8 unk_170[0x40];
    NjPlane plane_1b0; /* 0x1B0 */
    u8 unk_230[0x40];
    NjPlane plane_270; /* 0x270 */
    u8 unk_2F0[0x48];
    s32 unk_338; /* 0x338: flag tested by planeGroupSecondUpdate */
    u8 unk_33C[0x04];
    f32 alpha;   /* 0x340 */
    s32 unk_344; /* 0x344: argument of unitPortraitGlyph */
    u8 unk_348[0x08];
    f32 unk_350; /* 0x350 */
    f32 unk_354; /* 0x354 */
    f32 unk_358; /* 0x358 */
    f32 unk_35C; /* 0x35C */
    u8 unk_360[0x08];
    s32 highlightFlag; /* 0x368 */
} PlaneGroupSecond;

s32 x3_unitPortraitGlyph(s32 arg0);

/* When unitPortraitGlyph(unk_344) gives a nonzero jointId and unk_338 is set: levels all four planes, refreshes and
 * calls njPlaneDrawGlyph with jointId. */
void x3_planeGroupSecondUpdate(PlaneGroupSecond *planeGroup) {
    s32 jointId;

    jointId = x3_unitPortraitGlyph(planeGroup->unk_344);
    if (jointId != 0) {
        if (planeGroup->unk_338 != 0) {
            x3_njPlaneSetLevel(&planeGroup->plane_30, planeGroup->alpha);
            x3_njPlaneSetLevel(&planeGroup->plane_f0, planeGroup->alpha);
            x3_njPlaneSetLevel(&planeGroup->plane_1b0, planeGroup->alpha);
            x3_njPlaneSetLevel(&planeGroup->plane_270, planeGroup->alpha);
            x3_planeGroupRefresh(planeGroup);
            x3_njPlaneDrawGlyph((u8 *)&planeGroup->plane_30, jointId, 0);
        }
    }
}

typedef struct PlaneGifRecord {
    u64 value;
    u64 address;
} PlaneGifRecord;

#define PLANE_GIF_PUT(gifCursor, registerValue, registerAddress)                                                       \
    (gifCursor)->value = (registerValue);                                                                              \
    (gifCursor)->address = (registerAddress);                                                                          \
    (gifCursor)++
#define PLANE_GS_X(x) (((x) + 1792.0f) * 16.0f)
#define PLANE_GS_Y(y) (((y) + 1824.0f) * 16.0f)

extern u16 gRenderDepthBase[];
extern XglDirectQueueEntry *x3_xglDirectQueueBuffer;
extern int x3_xglDirectQueueCount;
void x3_xglDirectQueueSubmitRef(void);
void x3_nmlPacketGsInit(void);

/* Draws the plane group's framed quad indicator as a direct GS GIF packet using plane_30's offset and level. */
void x3_planeGroupFrameIndicatorDraw(PlaneGroup *planeGroup) {
    PlaneGifRecord *packetStart;
    PlaneGifRecord *packetCursor;

    x3_nmlPacketGsInit();
    packetStart = packetCursor = (PlaneGifRecord *)&x3_xglDirectQueueBuffer[QUEUE_COUNT];
    PLANE_GIF_PUT(packetCursor, ((u64)0x80 << 32) | 0x44, GS_ALPHA_1);
    PLANE_GIF_PUT(packetCursor, GS_SET_SCISSOR(0, 0x1FF, 0, 0x1BF), GS_SCISSOR_1);
    PLANE_GIF_PUT(packetCursor, 5, GS_CLAMP_1);
    PLANE_GIF_PUT(packetCursor, 0x70003, GS_TEST_1);
    PLANE_GIF_PUT(packetCursor, (u32)gRenderDepthBase[0] | 0x1000000, GS_ZBUF_1);
    PLANE_GIF_PUT(packetCursor, GS_SET_PRIM(4, 0, 0, 0, 1, 0, 0, 0, 0), GS_PRIM);
    PLANE_GIF_PUT(packetCursor, GS_SET_RGBAQ(0, 0, 0, 0, 1), GS_RGBAQ);
    PLANE_GIF_PUT(
        packetCursor,
        GS_SET_XYZ(PLANE_GS_X(planeGroup->plane_30.offset_x), PLANE_GS_Y(planeGroup->plane_30.offset_y), 0x00FFFF04),
        0x0D);
    PLANE_GIF_PUT(packetCursor,
                  GS_SET_XYZ(PLANE_GS_X(planeGroup->plane_30.offset_x),
                             PLANE_GS_Y(planeGroup->plane_30.offset_y + 45.0f), 0x00FFFF04),
                  0x0D);
    PLANE_GIF_PUT(packetCursor,
                  GS_SET_XYZ(PLANE_GS_X(planeGroup->plane_30.offset_x + 26.0f),
                             PLANE_GS_Y(planeGroup->plane_30.offset_y), 0x00FFFF04),
                  GS_XYZ2);
    PLANE_GIF_PUT(packetCursor,
                  GS_SET_XYZ(PLANE_GS_X(planeGroup->plane_30.offset_x + 26.0f),
                             PLANE_GS_Y(planeGroup->plane_30.offset_y + 45.0f), 0x00FFFF04),
                  GS_XYZ2);
    PLANE_GIF_PUT(packetCursor, GS_SET_RGBAQ(0, 0, 0, planeGroup->plane_30.level, 1), GS_RGBAQ);
    PLANE_GIF_PUT(packetCursor,
                  GS_SET_XYZ(PLANE_GS_X(planeGroup->plane_30.offset_x - 5.0f),
                             PLANE_GS_Y(planeGroup->plane_30.offset_y - 6.0f), 0x00FFFF01),
                  0x0D);
    PLANE_GIF_PUT(packetCursor,
                  GS_SET_XYZ(PLANE_GS_X(planeGroup->plane_30.offset_x - 5.0f),
                             PLANE_GS_Y(planeGroup->plane_30.offset_y + 51.0f), 0x00FFFF01),
                  0x0D);
    PLANE_GIF_PUT(packetCursor,
                  GS_SET_XYZ(PLANE_GS_X(planeGroup->plane_30.offset_x + 31.0f),
                             PLANE_GS_Y(planeGroup->plane_30.offset_y - 6.0f), 0x00FFFF01),
                  GS_XYZ2);
    PLANE_GIF_PUT(packetCursor,
                  GS_SET_XYZ(PLANE_GS_X(planeGroup->plane_30.offset_x + 31.0f),
                             PLANE_GS_Y(planeGroup->plane_30.offset_y + 51.0f), 0x00FFFF01),
                  GS_XYZ2);
    PLANE_GIF_PUT(packetCursor, GS_SET_RGBAQ(0xFF, 0xFF, 0xFF, planeGroup->plane_30.level, 1), GS_RGBAQ);
    PLANE_GIF_PUT(packetCursor,
                  GS_SET_XYZ(PLANE_GS_X(planeGroup->plane_30.offset_x - 3.0f),
                             PLANE_GS_Y(planeGroup->plane_30.offset_y - 4.0f), 0x00FFFF02),
                  0x0D);
    PLANE_GIF_PUT(packetCursor,
                  GS_SET_XYZ(PLANE_GS_X(planeGroup->plane_30.offset_x - 3.0f),
                             PLANE_GS_Y(planeGroup->plane_30.offset_y + 49.0f), 0x00FFFF02),
                  0x0D);
    PLANE_GIF_PUT(packetCursor,
                  GS_SET_XYZ(PLANE_GS_X(planeGroup->plane_30.offset_x + 29.0f),
                             PLANE_GS_Y(planeGroup->plane_30.offset_y - 4.0f), 0x00FFFF02),
                  GS_XYZ2);
    PLANE_GIF_PUT(packetCursor,
                  GS_SET_XYZ(PLANE_GS_X(planeGroup->plane_30.offset_x + 29.0f),
                             PLANE_GS_Y(planeGroup->plane_30.offset_y + 49.0f), 0x00FFFF02),
                  GS_XYZ2);
    PLANE_GIF_PUT(packetCursor, GS_SET_RGBAQ(0, 0, 0, planeGroup->plane_30.level, 1), GS_RGBAQ);
    PLANE_GIF_PUT(packetCursor,
                  GS_SET_XYZ(PLANE_GS_X(planeGroup->plane_30.offset_x - 2.0f),
                             PLANE_GS_Y(planeGroup->plane_30.offset_y - 2.0f), 0x00FFFF03),
                  0x0D);
    PLANE_GIF_PUT(packetCursor,
                  GS_SET_XYZ(PLANE_GS_X(planeGroup->plane_30.offset_x - 2.0f),
                             PLANE_GS_Y(planeGroup->plane_30.offset_y + 47.0f), 0x00FFFF03),
                  0x0D);
    PLANE_GIF_PUT(packetCursor,
                  GS_SET_XYZ(PLANE_GS_X(planeGroup->plane_30.offset_x + 28.0f),
                             PLANE_GS_Y(planeGroup->plane_30.offset_y - 2.0f), 0x00FFFF03),
                  GS_XYZ2);
    PLANE_GIF_PUT(packetCursor,
                  GS_SET_XYZ(PLANE_GS_X(planeGroup->plane_30.offset_x + 28.0f),
                             PLANE_GS_Y(planeGroup->plane_30.offset_y + 47.0f), 0x00FFFF03),
                  GS_XYZ2);
    PLANE_GIF_PUT(packetCursor, 0x30003, GS_TEST_1);
    x3_xglDirectQueueCount = QUEUE_COUNT + (((u32)packetCursor - (u32)packetStart) >> 4);
    x3_xglDirectQueueSubmitRef();
}

typedef struct GifRecord {
    u64 value;
    u64 address;
} GifRecord;

#define GIF_PUT(gifCursor, registerValue, registerAddress)                                                             \
    (gifCursor)->value = (registerValue);                                                                              \
    (gifCursor)->address = (registerAddress);                                                                          \
    (gifCursor)++
#define GS_XYZF3 0x0D

/* Draws the level indicator: one tinted plane, then a GIF packet of GS primitives at the gSceneOriginTable origin (1/16
 * units), submitted to the direct queue. */
void x3_levelIndicatorDraw(s32 level) {
    SlotPlane levelPlaneSlot;
    GifRecord *packetStart;
    GifRecord *packetCursor;
    s32 baseX16;
    s32 baseY16;
    u64 levelAlphaBits;

    x3_njPlaneInit(&levelPlaneSlot.plane);
    x3_njPlaneSetOffset(&levelPlaneSlot.plane, (x3_gSceneOriginTable[0] - 7), (x3_gSceneOriginTable[1] + 55));
    x3_njPlaneSetTint(&levelPlaneSlot.plane, 128.0f, 128.0f, 128.0f);
    x3_njPlaneSetLevel(&levelPlaneSlot.plane, level);
    x3_njPlaneSetMode(&levelPlaneSlot.plane, 2);
    x3_njPlaneDrawGlyph((u8 *)&levelPlaneSlot.plane, 127, 0);
    x3_nmlPacketGsInit();
    levelAlphaBits = (u64)level << 24;
    baseX16 = x3_gSceneOriginTable[0] << 4;
    baseY16 = x3_gSceneOriginTable[1] << 4;
    packetStart = packetCursor = (GifRecord *)&x3_xglDirectQueueBuffer[x3_xglDirectQueueCount];
    GIF_PUT(packetCursor, ((u64)0x80 << 32) | 0x44, GS_ALPHA_1);
    GIF_PUT(packetCursor, GS_SET_SCISSOR(0, 0x1FF, 0, 0x1BF), GS_SCISSOR_1);
    GIF_PUT(packetCursor, 5, GS_CLAMP_1);
    GIF_PUT(packetCursor, 0x70003, GS_TEST_1);
    GIF_PUT(packetCursor, (u32)gRenderDepthBase[0] | 0x1000000, GS_ZBUF_1);
    GIF_PUT(packetCursor, GS_SET_PRIM(4, 0, 0, 0, 1, 0, 0, 0, 0), GS_PRIM);
    GIF_PUT(packetCursor, GS_SET_RGBAQ(0, 0, 0, 0, 1), GS_RGBAQ);
    GIF_PUT(packetCursor, GS_SET_XYZ((baseX16 + (0x702 << 4)), (baseY16 + (0x726 << 4)), 0x00FFFF04), GS_XYZF3);
    GIF_PUT(packetCursor, GS_SET_XYZ((baseX16 + (0x702 << 4)), (baseY16 + (0x753 << 4)), 0x00FFFF04), GS_XYZF3);
    GIF_PUT(packetCursor, GS_SET_XYZ((baseX16 + (0x71C << 4)), (baseY16 + (0x726 << 4)), 0x00FFFF04), GS_XYZ2);
    GIF_PUT(packetCursor, GS_SET_XYZ((baseX16 + (0x71C << 4)), (baseY16 + (0x753 << 4)), 0x00FFFF04), GS_XYZ2);
    GIF_PUT(packetCursor, levelAlphaBits | GS_SET_RGBAQ(0, 0, 0, 0, 1), GS_RGBAQ);
    GIF_PUT(packetCursor, GS_SET_XYZ((baseX16 + (0x6FD << 4)), (baseY16 + (0x720 << 4)), 0x00FFFF01), GS_XYZF3);
    GIF_PUT(packetCursor, GS_SET_XYZ((baseX16 + (0x6FD << 4)), (baseY16 + (0x759 << 4)), 0x00FFFF01), GS_XYZF3);
    GIF_PUT(packetCursor, GS_SET_XYZ((baseX16 + (0x721 << 4)), (baseY16 + (0x720 << 4)), 0x00FFFF01), GS_XYZ2);
    GIF_PUT(packetCursor, GS_SET_XYZ((baseX16 + (0x721 << 4)), (baseY16 + (0x759 << 4)), 0x00FFFF01), GS_XYZ2);
    GIF_PUT(packetCursor, levelAlphaBits | 0x100FFFFFF, GS_RGBAQ);
    GIF_PUT(packetCursor, GS_SET_XYZ((baseX16 + (0x6FF << 4)), (baseY16 + (0x722 << 4)), 0x00FFFF02), GS_XYZF3);
    GIF_PUT(packetCursor, GS_SET_XYZ((baseX16 + (0x6FF << 4)), (baseY16 + (0x757 << 4)), 0x00FFFF02), GS_XYZF3);
    GIF_PUT(packetCursor, GS_SET_XYZ((baseX16 + (0x71F << 4)), (baseY16 + (0x722 << 4)), 0x00FFFF02), GS_XYZ2);
    GIF_PUT(packetCursor, GS_SET_XYZ((baseX16 + (0x71F << 4)), (baseY16 + (0x757 << 4)), 0x00FFFF02), GS_XYZ2);
    GIF_PUT(packetCursor, levelAlphaBits | GS_SET_RGBAQ(0, 0, 0, 0, 1), GS_RGBAQ);
    GIF_PUT(packetCursor, GS_SET_XYZ((baseX16 + (0x700 << 4)), (baseY16 + (0x724 << 4)), 0x00FFFF03), GS_XYZF3);
    GIF_PUT(packetCursor, GS_SET_XYZ((baseX16 + (0x700 << 4)), (baseY16 + (0x755 << 4)), 0x00FFFF03), GS_XYZF3);
    GIF_PUT(packetCursor, GS_SET_XYZ((baseX16 + (0x71E << 4)), (baseY16 + (0x724 << 4)), 0x00FFFF03), GS_XYZ2);
    GIF_PUT(packetCursor, GS_SET_XYZ((baseX16 + (0x71E << 4)), (baseY16 + (0x755 << 4)), 0x00FFFF03), GS_XYZ2);
    GIF_PUT(packetCursor, 0x30003, GS_TEST_1);
    x3_xglDirectQueueCount += ((u32)packetCursor - (u32)packetStart) >> 4;
    x3_xglDirectQueueSubmitRef();
}

typedef struct PlaneOffsetPair {
    s32 x;
    s32 y;
} PlaneOffsetPair;

typedef struct PlaneOffsetTable {
    PlaneOffsetPair pairs[8];
} PlaneOffsetTable;

extern const s32 x3_gLevelMarkerOffsets[4][4];

/* Draws the level marker once per entry of the 8-entry offset table read from gLevelMarkerOffsets, offset from
 * gSceneOriginTable. */
void x3_levelMarkersDraw(s32 level) {
    SlotPlane levelRecord;
    PlaneOffsetTable markerDeltas;
    s32 originX;
    s32 originY;
    s32 markerIndex;
    PlaneOffsetPair *markerDelta;

    originX = x3_gSceneOriginTable[0] - 7;
    markerDeltas = *(PlaneOffsetTable *)((const s32(*)[4]) & x3_gLevelMarkerOffsets);
    originY = x3_gSceneOriginTable[1] + 55;
    x3_njPlaneInit(&levelRecord.plane);
    x3_njPlaneSetTint(&levelRecord.plane, 128.0f, 128.0f, 128.0f);
    x3_njPlaneSetLevel(&levelRecord.plane, level);
    x3_njPlaneSetMode(&levelRecord.plane, 34);
    markerDelta = markerDeltas.pairs;
    for (markerIndex = 0; markerIndex < 8; markerIndex++, markerDelta++) {
        x3_njPlaneSetOffset(&levelRecord.plane, originX + markerDelta->x, originY + markerDelta->y);
        x3_njPlaneDrawGlyph((u8 *)&levelRecord.plane, 127, 0);
    }
}

/* Intentionally empty sync hook. */
void x3_planeGroupNoopSync(void) {}

/* Intentionally empty reset hook. */
void x3_planeGroupNoopReset(void) {}

typedef enum SceneQueueState { SCENE_QUEUE_IDLE, SCENE_QUEUE_PENDING } SceneQueueState;

typedef enum SceneActivityMode {
    SCENE_ACTIVITY_0,
    SCENE_ACTIVITY_1,
    SCENE_ACTIVITY_2,
    SCENE_ACTIVITY_3,
    SCENE_ACTIVITY_4,
    SCENE_ACTIVITY_5,
    SCENE_ACTIVITY_6
} SceneActivityMode;

typedef struct SceneSlotSyncView {
    SceneActivityMode activityMode; /* 0x00 */
    u8 unmodeled_04[8];
    s32 enabled; /* 0x0C */
    u8 unmodeled_10[0x34 - 0x10];
    SceneQueueState queued; /* 0x34 */
    u8 unmodeled_38[0x370 - 0x38];
} SceneSlotSyncView;

typedef struct SceneSlotBlockSyncView {
    u8 unmodeled_0000[0x338];
    SceneSlotSyncView slots[16]; /* slots[0] at 0x338, slots[4] at 0x10F8 */
} SceneSlotBlockSyncView;

typedef struct SceneStateSyncView {
    u8 unmodeled_0000[0x3740];
    s32 queue[32];
    s32 table_37C0[32];
    SceneQueueState table_3840[32];
    u8 unmodeled_38C0[0x38CC - 0x38C0];
    s32 queueTail;
    u8 unmodeled_38D0[4];
    s32 headMark;
    s32 windowCursor;
    s32 prevWindowCursor;
    u8 unmodeled_38E0[0x38E8 - 0x38E0];
    s32 flagAccepted;
    s32 flagDone;
    u8 unmodeled_38F0[0x38FD - 0x38F0];
    s8 statusFlag;
} SceneStateSyncView;

#define gSceneStateSyncView (*(SceneStateSyncView *)&x3_gTurnOrderLane)
#define gSceneSlotBlockSyncView (*(SceneSlotBlockSyncView *)&x3_gTurnOrderLane)

/* Synchronizes window plane groups 4..15 from the queue tables (or shifts by queueTail when useQueueTables is zero). */
void x3_sceneWindowSlotsSync(s8 useQueueTables) {
    s32 i;
    s32 blocked = 0;

    if (useQueueTables != 0) {
        for (i = 0; i < 12; i++) {
            if (gSceneStateSyncView.queue[i] != 0 && !blocked) {
                if (gSceneStateSyncView.table_37C0[i] == 6 && gSceneSlotBlockSyncView.slots[i + 4].activityMode == 1) {
                    gSceneStateSyncView.table_37C0[i] = gSceneSlotBlockSyncView.slots[i + 4].activityMode;
                }
                gSceneSlotBlockSyncView.slots[i + 4].enabled = gSceneStateSyncView.queue[i];
                {
                    s32 activityMode = gSceneStateSyncView.table_37C0[i];
                    s32 queued = gSceneStateSyncView.table_3840[i];

                    gSceneSlotBlockSyncView.slots[i + 4].queued = queued;
                    gSceneSlotBlockSyncView.slots[i + 4].activityMode = activityMode;
                }
            } else {
                gSceneSlotBlockSyncView.slots[i + 4].enabled = 0;
                blocked = 1;
                gSceneSlotBlockSyncView.slots[i + 4].activityMode = 0;
                gSceneSlotBlockSyncView.slots[i + 4].queued = 0;
            }
        }
    } else {
        for (i = 0; i < 12; i++) {
            s32 firstWindowSlot = gSceneStateSyncView.prevWindowCursor < 0 ? 0 : gSceneStateSyncView.prevWindowCursor;

            if (i == firstWindowSlot) {
                gSceneSlotBlockSyncView.slots[i + 4].enabled = gSceneStateSyncView.queue[gSceneStateSyncView.headMark];
                {
                    s32 activityMode = gSceneStateSyncView.table_37C0[gSceneStateSyncView.headMark];
                    s32 queued = gSceneStateSyncView.table_3840[gSceneStateSyncView.headMark];

                    gSceneSlotBlockSyncView.slots[i + 4].queued = queued;
                    gSceneSlotBlockSyncView.slots[i + 4].activityMode = activityMode;
                }
            } else if (i >= gSceneStateSyncView.windowCursor) {
                s32 queueIndex = gSceneStateSyncView.queueTail + (i - gSceneStateSyncView.windowCursor);

                gSceneSlotBlockSyncView.slots[i + 4].enabled = gSceneStateSyncView.queue[queueIndex];
                {
                    s32 activityMode = gSceneStateSyncView.table_37C0[queueIndex];
                    s32 queued = gSceneStateSyncView.table_3840[queueIndex];

                    gSceneSlotBlockSyncView.slots[i + 4].queued = queued;
                    gSceneSlotBlockSyncView.slots[i + 4].activityMode = activityMode;
                }
            } else {
                gSceneSlotBlockSyncView.slots[i + 4].enabled = gSceneStateSyncView.queue[i];
                gSceneSlotBlockSyncView.slots[i + 4].activityMode = gSceneStateSyncView.table_37C0[i];
                gSceneSlotBlockSyncView.slots[i + 4].queued = gSceneStateSyncView.table_3840[i];
            }
        }
        if (gSceneStateSyncView.flagAccepted != 0 && gSceneStateSyncView.flagDone != 0 &&
            gSceneStateSyncView.statusFlag >= 0) {
            s32 windowCursorIndex = gSceneStateSyncView.windowCursor;

            gSceneStateSyncView.flagDone = 0;
            gSceneStateSyncView.flagAccepted = 0;
            gSceneSlotBlockSyncView.slots[0].enabled = gSceneSlotBlockSyncView.slots[windowCursorIndex + 4].enabled;
        }
    }
}

typedef enum SlotModeView {
    SLOT_MODE_0View,
    SLOT_MODE_1View,
    SLOT_MODE_2View,
    SLOT_MODE_3View,
    SLOT_MODE_4View,
    SLOT_MODE_5View,
    SLOT_MODE_6
} SlotModeView;

typedef struct PlaneGroupThird {
    f32 anchorX; /* 0x000 */
    u8 unk_004[0x0C];
    f32 depth; /* 0x010 */
    u8 unk_014[0x2F0 - 0x14];
    AlignedVector4 unk_2F0[4];
    u8 unk_330[8];
    SlotModeView mode; /* 0x338 */
    u8 unk_33C[0x370 - 0x33C];
} PlaneGroupThird;

typedef struct PlaneGroupArrayView {
    PlaneGroupThird groups[16];
} PlaneGroupArrayView;

typedef struct SlotView {
    AlignedVector4 unk_000[0x33];
    u8 unk_330[8];
    SlotModeView targetA; /* 0x338 */
    u8 unk_33C[0x370 - 0x33C];
} SlotView;

typedef struct SlotViewArray {
    SlotView records[16];
} SlotViewArray;

/* kept: sceneSlotAvoidOverlap reads the groups through these two views; with PlaneGroup a store moves into another
 * delay slot. */
#define gScenePlaneGroupsView (*(PlaneGroupArrayView *)&x3_gTurnOrderLane)
#define gSceneSlotViews (*(SlotViewArray *)&x3_gTurnOrderLane)

/* Keeps slot slotNumber clear of the earlier slots down to windowCursor: a slot in mode 1 pushes anchorX to 28 past its
 * anchor, otherwise the depth is set (-17.5 or -3.5). */
void x3_sceneSlotAvoidOverlap(s32 slotNumber) {
    s32 previousSlot;

    if (slotNumber == 0) {
        return;
    }
    if (gScenePlaneGroupsView.groups[slotNumber + 4].mode == 6) {
        for (previousSlot = slotNumber - 1; previousSlot >= x3_gTurnOrderLane.windowCursor; previousSlot--) {
            if (previousSlot >= 0) {
                PlaneGroupThird *scanGroup = &gScenePlaneGroupsView.groups[previousSlot];
                s32 scanActivityMode = scanGroup[4].mode;

                if (scanActivityMode == 1) {
                    f32 minAnchorX = gScenePlaneGroupsView.groups[previousSlot + 4].anchorX + 28.0f;

                    if (gScenePlaneGroupsView.groups[slotNumber + 4].anchorX < minAnchorX) {
                        gScenePlaneGroupsView.groups[slotNumber + 4].anchorX = minAnchorX;
                        gScenePlaneGroupsView.groups[slotNumber + 4].depth = 0.0f;
                        gScenePlaneGroupsView.groups[slotNumber + 4].mode = scanActivityMode;
                        x3_gTurnOrderLane.kinds[slotNumber] = scanActivityMode;
                    } else {
                        gScenePlaneGroupsView.groups[slotNumber + 4].depth = -17.5f;
                    }
                }
            }
        }
    } else {
        for (previousSlot = slotNumber - 1; previousSlot >= x3_gTurnOrderLane.windowCursor; previousSlot--) {
            if (previousSlot >= 0) {
                s32 scanActivityMode = gSceneSlotViews.records[previousSlot + 4].targetA;

                if (scanActivityMode == 1 || scanActivityMode == 5) {
                    PlaneGroupThird *scanGroup = &gScenePlaneGroupsView.groups[previousSlot];
                    f32 minAnchorX = scanGroup[4].anchorX + 28.0f;

                    if (gScenePlaneGroupsView.groups[slotNumber + 4].anchorX < minAnchorX) {
                        gScenePlaneGroupsView.groups[slotNumber + 4].anchorX = minAnchorX;
                        gScenePlaneGroupsView.groups[slotNumber + 4].depth = 0.0f;
                        if (scanActivityMode == 6) {
                            gSceneSlotViews.records[previousSlot + 4].targetA = 1;
                        }
                    } else {
                        gScenePlaneGroupsView.groups[slotNumber + 4].depth = -3.5f;
                    }
                }
            }
        }
    }
}

extern s32 gCounterCells[];

/* Stores counterValue in gCounterCells[0]. */
void x3_counterSet(s32 counterValue) {
    gCounterCells[0] = counterValue;
}

/* Zeroes 32 cells of the scene queue and table_37C0 in the scene state block. */
void x3_sceneWordTablesClear(void) {
    s32 tableCellIndex;

    for (tableCellIndex = 0; tableCellIndex < 32; tableCellIndex++) {
        x3_gTurnOrderLane.queue[tableCellIndex] = 0;
        x3_gTurnOrderLane.kinds[tableCellIndex] = 0;
    }
}

/* Address of the f32 member at groupByteOffset + memberByteOffset inside gTurnOrderLane (raw byte-offset access). */
static __inline__ f32 *groupFloatAt(s32 groupByteOffset, s32 memberByteOffset) {
    return (f32 *)((u8 *)&x3_gTurnOrderLane + groupByteOffset + memberByteOffset);
}

/* Clears all 16 plane groups of gTurnOrderLane, seeds active slots 0..11 from queue/table_37C0 (setting mode 5 on
 * inactive slots), and resets the state cursors. */
void x3_sceneSlotGroupsReset(void) {
    s32 slotIndex;
    s32 initialAlpha = 0;

    memset(&x3_gTurnOrderLane.groups[4], 0, 12 * sizeof(PlaneGroup));
    memset(&x3_gTurnOrderLane.groups[0], 0, 4 * sizeof(PlaneGroup));
    for (slotIndex = 0; slotIndex < 32; slotIndex++) {
        if (slotIndex < 12 && x3_gTurnOrderLane.queue[slotIndex] != 0 && x3_gTurnOrderLane.kinds[slotIndex] != 0) {
            f32 anchorX = (f32)x3_gSceneOriginTable[0] + slotIndex * 28.0f;
            f32 anchorY = (f32)x3_gSceneOriginTable[1];
            s32 activityMode;

            x3_gTurnOrderLane.groups[slotIndex + 4].enabled = x3_gTurnOrderLane.queue[slotIndex];
            *groupFloatAt(slotIndex * sizeof(PlaneGroup), 4 * sizeof(PlaneGroup) + (s32) & ((PlaneGroup *)0)->x) =
                anchorX + 38.0f;
            *groupFloatAt(slotIndex * sizeof(PlaneGroup), 4 * sizeof(PlaneGroup) + (s32) & ((PlaneGroup *)0)->y) =
                anchorY;
            *groupFloatAt(slotIndex * sizeof(PlaneGroup), 4 * sizeof(PlaneGroup) + (s32) & ((PlaneGroup *)0)->labelX) =
                anchorX;
            *groupFloatAt(slotIndex * sizeof(PlaneGroup), 4 * sizeof(PlaneGroup) + (s32) & ((PlaneGroup *)0)->labelY) =
                anchorY;
            *groupFloatAt(slotIndex * sizeof(PlaneGroup), 4 * sizeof(PlaneGroup) + (s32) & ((PlaneGroup *)0)->depth) =
                -19.0f / 3.0f;
            activityMode = x3_gTurnOrderLane.kinds[slotIndex];
            x3_gTurnOrderLane.levels[slotIndex] = 0;
            x3_gTurnOrderLane.groups[slotIndex + 4].pendingMode = activityMode;
            x3_gTurnOrderLane.groups[slotIndex + 4].rowValue = 0;
            x3_gTurnOrderLane.groups[slotIndex + 4].activityMode = activityMode;
            x3_gTurnOrderLane.groups[slotIndex + 4].alpha = initialAlpha;
        } else {
            x3_gTurnOrderLane.queue[slotIndex] = 0;
            x3_gTurnOrderLane.kinds[slotIndex] = 5;
            x3_gTurnOrderLane.table_3840[slotIndex] = 0;
        }
    }
    x3_gTurnOrderLane.laneMode = 1;
    x3_gTurnOrderLane.currentIndex = 0;
    x3_gTurnOrderLane.queueHead = 0;
    x3_gTurnOrderLane.headMark = 0;
    x3_gTurnOrderLane.windowCursor = 0;
    x3_gTurnOrderLane.activeSlot = 0;
    x3_gTurnOrderLane.resetCounter = 0;
    x3_gTurnOrderLane.modeChangePending = 0;
    x3_gTurnOrderLane.flagDone = 0;
    x3_gTurnOrderLane.prevWindowCursor = 0;
}

typedef struct PlaneGroupFourth {
    f32 anchorX; /* 0x000 */
    f32 anchorY; /* 0x004 */
    u8 unk_008[0x08];
    f32 depth; /* 0x010 */
    f32 scale; /* 0x014 */
    u8 unk_018[0x08];
    f32 labelX; /* 0x020 */
    f32 labelY; /* 0x024 */
    u8 unk_028[0xF0 - 0x28];
    NjPlane plane_f0; /* 0xF0 */
    u8 unk_170[0x40];
    NjPlane plane_1b0; /* 0x1B0 */
    u8 unk_230[0x40];
    NjPlane plane_270; /* 0x270 */
    u8 unk_2F0[0x330 - 0x2F0];
    union {
        AlignedVector4 slotVector;
        s32 slotWords[4]; /* 0x330: [2] is the mode, [3] its target */
    };
    f32 alpha; /* 0x340 */
    s32 owner; /* 0x344 */
    u8 unk_348[0x360 - 0x348];
    s32 phase;         /* 0x360 */
    s32 pending;       /* 0x364 */
    s32 highlightFlag; /* 0x368 */
    s32 queued;        /* 0x36C */
} PlaneGroupFourth;

void x3_axisStepToLimit(PlaneGroupFourth *planeGroup);

/* Per frame: fades in the groups 4..15 that resetCounter selects, runs their stage, counts the owned groups, then sets
 * the alpha of groups 0..3 from their slot mode. */
void x3_sceneGroupsFrameUpdate(void) {
    s32 i;
    s32 ownedGroupCount = 0;

    for (i = 0; i < 12; i++) {
        if (i < x3_gTurnOrderLane.resetCounter / 2) {
            x3_axisStepToLimit(&x3_gTurnOrderLane.groups[i + 4]);
            x3_gTurnOrderLane.levels[i] = (x3_gTurnOrderLane.levels[i] + 64.0f / 3.0f);
            if (x3_gTurnOrderLane.levels[i] > 128.0f) {
                x3_gTurnOrderLane.levels[i] = 128;
            }
            x3_planeGroupSetAlpha(&x3_gTurnOrderLane.groups[i + 4], x3_gTurnOrderLane.levels[i]);
            x3_gTurnOrderLane.groups[i + 4].rowValue++;
        }
        if (x3_gTurnOrderLane.groups[i + 4].enabled != 0) {
            ownedGroupCount++;
        }
        x3_planeGroupStageStep((PlaneGroupOther *)&x3_gTurnOrderLane.groups[i + 4]);
    }
    for (i = 0; i < 4; i++) {
        u32 slotActivityMode = x3_gTurnOrderLane.groups[i].activityMode;

        switch (slotActivityMode) {
        case 4:
            x3_gTurnOrderLane.levels[12 + i] = (x3_gTurnOrderLane.levels[12 + i] - 16.0f);
            if (x3_gTurnOrderLane.levels[12 + i] < 0.0f) {
                x3_gTurnOrderLane.levels[12 + i] = 0;
            }
            break;
        case 3: {
            s32 slotQueueTarget = x3_gTurnOrderLane.groups[i].pendingMode;

            if (slotQueueTarget == 2 || slotQueueTarget == 4) {
                x3_gTurnOrderLane.levels[12 + i] = 0;
                x3_gTurnOrderLane.groups[i].activityMode = slotQueueTarget;
                x3_gTurnOrderLane.groups[i].phase = 9;
            }
        } break;
        case 1: x3_gTurnOrderLane.levels[12 + i] = 128; break;
        default: x3_gTurnOrderLane.levels[12 + i] = 128; break;
        }
        x3_planeGroupSetAlpha(&x3_gTurnOrderLane.groups[i], x3_gTurnOrderLane.levels[12 + i]);
        x3_planeGroupStageStep((PlaneGroupOther *)&x3_gTurnOrderLane.groups[i]);
    }
    x3_gTurnOrderLane.resetCounter++;
    if (x3_gTurnOrderLane.groups[ownedGroupCount + 3].rowValue >= 13) {
        x3_gTurnOrderLane.flagDone = 0;
        x3_gTurnOrderLane.modeChangePending = 1;
    }
}

/* Returns 1 when the scene status flag is 1. */
s32 x3_turnLaneIsOpening(void) {
    return gSceneLaneMode[0] == 1;
}

/* Enables slot (clamped to 0..1) with enabled as its 0x344 word, unless it is already enabled in state 1. Sets both
 * group origins from gSceneOriginTable[2..5]; returns 0 when refused, else 1. */
s32 x3_sceneSlotEnable(s32 slotNumber, s32 enabled) {
    s32 *anchorValues;

    if (slotNumber >= 2) {
        slotNumber = 1;
    }
    if (x3_gTurnOrderLane.groups[slotNumber].enabled != 0 && x3_gTurnOrderLane.groups[slotNumber].activityMode == 1) {
        return 0;
    }
    {
        x3_gTurnOrderLane.groups[slotNumber].enabled = enabled;
        x3_gTurnOrderLane.groups[slotNumber].activityMode = 1;
        x3_planeGroupSetAlpha((PlaneGroup *)&x3_gTurnOrderLane.groups[slotNumber], 128);
        anchorValues = &x3_gSceneOriginTable[2];
        x3_gTurnOrderLane.groups[0].x = anchorValues[0];
        x3_gTurnOrderLane.groups[0].y = anchorValues[1];
        x3_gTurnOrderLane.groups[1].x = anchorValues[2];
        x3_gTurnOrderLane.groups[1].y = anchorValues[3];
        x3_gTurnOrderLane.groups[0].labelX = anchorValues[0];
        x3_gTurnOrderLane.groups[0].labelY = anchorValues[1];
        x3_gTurnOrderLane.groups[1].labelX = anchorValues[2];
        x3_gTurnOrderLane.groups[1].labelY = anchorValues[3];
    }
    return 1;
}

extern SceneSlot gSceneSlots[];

/* Sets the activity mode of scene slot slotNumber unless the new mode is 1 (the active value). */
void x3_slotActivityModeSet(s32 slotNumber, s32 newActivityMode) {
    if (newActivityMode != 1) {
        gSceneSlots[slotNumber].activityMode = newActivityMode;
    }
}

extern SceneSlot gSceneFlagSlots[];

/* Sets the flagPositive of scene flag slot slotNumber to 1 when amount is positive, else 0. */
void x3_slotSetFlagPositive(s32 slotNumber, s32 amount) {
    SceneSlot *flaggedSlot;

    flaggedSlot = &gSceneFlagSlots[slotNumber];
    flaggedSlot->flagPositive = 0;
    if (amount > 0) {
        flaggedSlot->flagPositive = 1;
    }
}

typedef enum SceneMode {
    SCENE_MODE_0,
    SCENE_MODE_1,
    SCENE_MODE_2,
    SCENE_MODE_3,
    SCENE_MODE_4,
    SCENE_MODE_5,
    SCENE_MODE_6
} SceneMode;

typedef struct PlaneGroupSixth {
    f32 anchorX; /* 0x000 */
    f32 anchorY; /* 0x004 */
    u8 unk_008[0x08];
    f32 depth; /* 0x010 */
    f32 scale; /* 0x014 */
    u8 unk_018[0x08];
    f32 labelX; /* 0x020 */
    f32 labelY; /* 0x024 */
    u8 unk_028[0xF0 - 0x28];
    NjPlane plane_f0; /* 0xF0 */
    u8 unk_170[0x40];
    NjPlane plane_1b0; /* 0x1B0 */
    u8 unk_230[0x40];
    NjPlane plane_270; /* 0x270 */
    AlignedVector4 unk_2F0[4];
    u8 unk_330[8];
    SceneMode mode; /* 0x338 */
    s32 target;     /* 0x33C */
    f32 alpha;      /* 0x340 */
    s32 owner;      /* 0x344 */
    u8 unk_348[0x360 - 0x348];
    s32 phase;           /* 0x360 */
    s32 pending;         /* 0x364 */
    void *highlightFlag; /* 0x368 */
    s32 queued;          /* 0x36C */
} PlaneGroupSixth;

typedef struct SlotQ {
    u8 unk_00[8];
    SceneMode targetA; /* 0x338 of the record */
    SceneMode targetB; /* 0x33C */
    f32 fade;          /* 0x340 */
    s32 owner;         /* 0x344 */
    u8 unk_18[8];
} __attribute__((aligned(16))) SlotQ;

typedef struct SlotQueueRecord {
    u8 unk_000[0x330];
    SlotQ slot;
    u8 unk_350[0x370 - 0x350];
} SlotQueueRecord;

typedef struct PlaneGroupArrayAlt {
    PlaneGroupSixth groups[16];
} PlaneGroupArrayAlt;

typedef struct SlotRecordArray {
    SlotQueueRecord records[16];
} SlotRecordArray;

/* kept: sceneSlotQueuePop copies a whole group through these two views; with PlaneGroup the copy loop takes other
 * registers. */
#define gSceneSlotRecords (*(SlotRecordArray *)&x3_gTurnOrderLane)
#define gScenePlaneGroupsAlt (*(PlaneGroupArrayAlt *)&x3_gTurnOrderLane)

extern s32 gSceneSlotHomeTable[];

/* Address of the f32 member at byteOffset + memberOffset from gTurnOrderLane (used for PlaneGroupSixth members). */
static __inline__ f32 *sceneFloatAt(s32 sceneBytePos, s32 memberOffset) {
    return (f32 *)((u8 *)&x3_gTurnOrderLane + sceneBytePos + memberOffset);
}

/* Address of the SceneMode member at byteOffset + memberOffset from gTurnOrderLane. */
static __inline__ SceneMode *sceneModeAt(s32 sceneBytePos, s32 memberOffset) {
    return (SceneMode *)((u8 *)&x3_gTurnOrderLane + sceneBytePos + memberOffset);
}

/* Pops the slot queue: shifts the 0x3740 queue, moves a slot that has an owner into group 3, then sets up the active
 * group (word_38C8 + 4) and the tail group from the queue. */
void x3_sceneSlotQueuePop(s32 slotNumber) {
    s32 shiftIndex;
    f32 slotHomeX;
    f32 slotHomeY;
    f32 homeX;
    f32 homeY;
    s32 tailByteOffset;

    gScenePlaneGroupsAlt.groups[3].owner = 0;
    x3_gTurnOrderLane.cursor = x3_gTurnOrderLane.currentIndex;
    x3_gTurnOrderLane.activeSlot = x3_gTurnOrderLane.windowCursor;
    for (shiftIndex = 31; shiftIndex > x3_gTurnOrderLane.currentIndex; shiftIndex--) {
        if (shiftIndex > 0) {
            x3_gTurnOrderLane.queue[shiftIndex] = x3_gTurnOrderLane.queue[shiftIndex - 1];
        }
    }
    if (gSceneSlotRecords.records[slotNumber].slot.targetA == 3 ||
        gSceneSlotRecords.records[slotNumber].slot.targetA == 4) {
        x3_gTurnOrderLane.queue[x3_gTurnOrderLane.currentIndex + 1] = gScenePlaneGroupsAlt.groups[slotNumber].owner;
        x3_gTurnOrderLane.word_38C4 = slotNumber + 1;
    }
    if (gScenePlaneGroupsAlt.groups[slotNumber].owner != 0) {
        gScenePlaneGroupsAlt.groups[3] = gScenePlaneGroupsAlt.groups[slotNumber];
        slotHomeX = gSceneSlotHomeTable[slotNumber * 2];
        slotHomeY = gSceneSlotHomeTable[slotNumber * 2 + 1];
        gScenePlaneGroupsAlt.groups[3].owner = gScenePlaneGroupsAlt.groups[slotNumber].owner;
        gSceneSlotRecords.records[3].slot.targetA = gSceneSlotRecords.records[slotNumber].slot.targetA;
        gScenePlaneGroupsAlt.groups[3].anchorY = slotHomeY;
        gScenePlaneGroupsAlt.groups[3].anchorX = slotHomeX;
        gScenePlaneGroupsAlt.groups[3].labelX = slotHomeX;
        gScenePlaneGroupsAlt.groups[3].labelY = 448.0f;
        gScenePlaneGroupsAlt.groups[3].scale = 6.0f;
        gScenePlaneGroupsAlt.groups[3].depth = 0.0f;
        gScenePlaneGroupsAlt.groups[slotNumber].owner = 0;
        gSceneSlotRecords.records[slotNumber].slot.targetA = 0;
        gScenePlaneGroupsAlt.groups[slotNumber].highlightFlag = 0;
    }
    gScenePlaneGroupsAlt.groups[x3_gTurnOrderLane.activeSlot + 4].owner =
        x3_gTurnOrderLane.queue[x3_gTurnOrderLane.currentIndex];
    {
        s32 activeGroupOffset = x3_gTurnOrderLane.activeSlot * sizeof(PlaneGroupSixth);
        f32 newGroupX = x3_gSceneOriginTable[0];
        s32 queuedMode = x3_gTurnOrderLane.kinds[x3_gTurnOrderLane.currentIndex];

        x3_gTurnOrderLane.levels[x3_gTurnOrderLane.activeSlot] = 128;
        *sceneModeAt(activeGroupOffset, 4 * sizeof(PlaneGroupSixth) + (s32) & ((PlaneGroupSixth *)0)->mode) =
            (SceneMode)queuedMode;
        *sceneFloatAt(activeGroupOffset, 4 * sizeof(PlaneGroupSixth) + (s32) & ((PlaneGroupSixth *)0)->anchorX) =
            newGroupX;
        *sceneFloatAt(activeGroupOffset, 4 * sizeof(PlaneGroupSixth) + (s32) & ((PlaneGroupSixth *)0)->anchorY) =
            x3_gSceneOriginTable[1];
    }
    x3_planeGroupSetAlpha(&gScenePlaneGroupsAlt.groups[x3_gTurnOrderLane.activeSlot + 4],
                       x3_gTurnOrderLane.levels[x3_gTurnOrderLane.activeSlot]);
    for (shiftIndex = 0; shiftIndex < 12; shiftIndex++) {
        x3_planeGroupStageStep((PlaneGroupOther *)&gScenePlaneGroupsAlt.groups[shiftIndex + 4]);
    }
    homeX = x3_gSceneOriginTable[0];
    homeY = x3_gSceneOriginTable[1];
    gSceneSlotRecords.records[x3_gTurnOrderLane.activeSlot + 4].slot.targetA = x3_gTurnOrderLane.kinds[x3_gTurnOrderLane.cursor];
    x3_gTurnOrderLane.laneMode = 2;
    tailByteOffset = x3_gTurnOrderLane.windowCursor * sizeof(PlaneGroupSixth);
    gScenePlaneGroupsAlt.groups[x3_gTurnOrderLane.word_38C4 - 1].owner = 0;
    gScenePlaneGroupsAlt.groups[x3_gTurnOrderLane.windowCursor + 4].owner = x3_gTurnOrderLane.queue[x3_gTurnOrderLane.cursor];
    *sceneFloatAt(tailByteOffset, 4 * sizeof(PlaneGroupSixth) + (s32) & ((PlaneGroupSixth *)0)->anchorX) = homeX;
    *sceneFloatAt(tailByteOffset, 4 * sizeof(PlaneGroupSixth) + (s32) & ((PlaneGroupSixth *)0)->anchorY) = homeY;
    *sceneFloatAt(tailByteOffset, 4 * sizeof(PlaneGroupSixth) + (s32) & ((PlaneGroupSixth *)0)->labelX) = homeX;
    {
        s32 queuedMode = x3_gTurnOrderLane.kinds[x3_gTurnOrderLane.cursor];

        gSceneSlotRecords.records[x3_gTurnOrderLane.windowCursor + 4].slot.targetA = queuedMode;
        x3_gTurnOrderLane.queue[x3_gTurnOrderLane.cursor + 1] = x3_gTurnOrderLane.queue[x3_gTurnOrderLane.cursor];
        *sceneFloatAt(tailByteOffset, 4 * sizeof(PlaneGroupSixth) + (s32) & ((PlaneGroupSixth *)0)->labelY) = homeY;
        *sceneFloatAt(tailByteOffset, 4 * sizeof(PlaneGroupSixth) + (s32) & ((PlaneGroupSixth *)0)->depth) = 0.0f;
        x3_gTurnOrderLane.kinds[x3_gTurnOrderLane.cursor + 1] = x3_gTurnOrderLane.kinds[x3_gTurnOrderLane.cursor];
    }
    x3_gTurnOrderLane.windowCursor = x3_gTurnOrderLane.activeSlot;
    if (gScenePlaneGroupsAlt.groups[0].owner != 0 || gScenePlaneGroupsAlt.groups[1].owner != 0) {
        x3_gTurnOrderLane.modeChangePending = 0;
        x3_gTurnOrderLane.laneMode = 4;
    }
}

typedef enum SlotMode {
    SLOT_MODE_0,
    SLOT_MODE_1,
    SLOT_MODE_2,
    SLOT_MODE_3,
    SLOT_MODE_4,
    SLOT_MODE_5,
    SLOT_MODE_9 = 9
} SlotMode;

/* Address of byteOffset bytes into gTurnOrderLane. Also used by functions outside this region. */
static inline u8 *sceneByte(s32 byteOffset) {
    return (u8 *)&x3_gTurnOrderLane + byteOffset;
}

/* Activates the queued slot slotNumber (slots 0 and 1 move into group 2 unless their mode is 3 or 4), then sets the
 * active slot from the queue and runs the 12 group stages. */
void x3_sceneSlotActivate(s32 slotNumber) {
    s32 loopIndex;
    SlotMode queuedMode;

    x3_gTurnOrderLane.activeSlot = x3_gTurnOrderLane.windowCursor;
    x3_gTurnOrderLane.cursor = x3_gTurnOrderLane.currentIndex;
    if (*(s32 *)sceneByte(slotNumber * 0x370 + 836) != 0) {
        if (*(SlotMode *)sceneByte(slotNumber * 0x370 + 824) != SLOT_MODE_4 &&
            *(SlotMode *)sceneByte(slotNumber * 0x370 + 824) != SLOT_MODE_3) {
            x3_gTurnOrderLane.groups[2].enabled = 0;
            /* kept: one loop counter for both loops; two counters change the register allocation. */
            for (loopIndex = 31; loopIndex > x3_gTurnOrderLane.currentIndex; loopIndex--) {
                if (loopIndex > 0) {
                    x3_gTurnOrderLane.queue[loopIndex] = x3_gTurnOrderLane.queue[loopIndex - 1];
                }
            }
            x3_gTurnOrderLane.queue[x3_gTurnOrderLane.currentIndex + 1] = *(s32 *)sceneByte(slotNumber * 0x370 + 836);
            switch (slotNumber) {
            case 0:
                if (x3_gTurnOrderLane.groups[0].enabled != 0) {
                    x3_gTurnOrderLane.groups[2].activityMode = x3_gTurnOrderLane.groups[0].activityMode;
                    x3_gTurnOrderLane.groups[2] = x3_gTurnOrderLane.groups[0];
                    x3_gTurnOrderLane.groups[2].depth = 6.0f;
                    x3_gTurnOrderLane.groups[2].x = gSceneSlotHomeTable[0];
                    x3_gTurnOrderLane.groups[2].labelX = x3_gSceneOriginTable[0];
                    x3_gTurnOrderLane.groups[2].y = gSceneSlotHomeTable[1];
                    x3_gTurnOrderLane.groups[2].labelY = x3_gSceneOriginTable[1];
                    x3_gTurnOrderLane.groups[0].highlightFlag = 0;
                    x3_gTurnOrderLane.groups[2].scale = 0;
                    x3_gTurnOrderLane.groups[0].activityMode = 0;
                    x3_gTurnOrderLane.groups[0].enabled = 0;
                }
                break;
            case 1:
                if (x3_gTurnOrderLane.groups[1].enabled != 0) {
                    x3_gTurnOrderLane.groups[2].activityMode = x3_gTurnOrderLane.groups[1].activityMode;
                    x3_gTurnOrderLane.groups[2] = x3_gTurnOrderLane.groups[1];
                    x3_gTurnOrderLane.groups[2].depth = 6.0f;
                    x3_gTurnOrderLane.groups[2].x = gSceneSlotHomeTable[2];
                    x3_gTurnOrderLane.groups[2].labelX = x3_gSceneOriginTable[0];
                    x3_gTurnOrderLane.groups[2].y = gSceneSlotHomeTable[3];
                    x3_gTurnOrderLane.groups[2].labelY = x3_gSceneOriginTable[1];
                    x3_gTurnOrderLane.groups[1].highlightFlag = 0;
                    x3_gTurnOrderLane.groups[2].scale = 0;
                    x3_gTurnOrderLane.groups[1].activityMode = 0;
                    x3_gTurnOrderLane.groups[1].enabled = 0;
                }
                break;
            }
        }
    }
    x3_gTurnOrderLane.groups[x3_gTurnOrderLane.activeSlot + 4].enabled = x3_gTurnOrderLane.queue[x3_gTurnOrderLane.currentIndex];
    queuedMode = x3_gTurnOrderLane.kinds[x3_gTurnOrderLane.currentIndex];
    if (queuedMode == 1) {
        x3_gTurnOrderLane.groups[x3_gTurnOrderLane.activeSlot + 4].activityMode = queuedMode;
    } else {
        x3_gTurnOrderLane.groups[x3_gTurnOrderLane.activeSlot + 4].activityMode = SLOT_MODE_5;
    }
    *(f32 *)sceneByte(x3_gTurnOrderLane.activeSlot * 0x370 + 3520) = x3_gSceneOriginTable[0];
    *(f32 *)sceneByte(x3_gTurnOrderLane.activeSlot * 0x370 + 3524) = x3_gSceneOriginTable[1];
    x3_gTurnOrderLane.levels[x3_gTurnOrderLane.activeSlot] = 128;
    x3_planeGroupSetAlpha(&x3_gTurnOrderLane.groups[x3_gTurnOrderLane.activeSlot + 4],
                       x3_gTurnOrderLane.levels[x3_gTurnOrderLane.activeSlot]);
    for (loopIndex = 0; loopIndex < 12; loopIndex++) {
        x3_planeGroupStageStep((PlaneGroupOther *)&x3_gTurnOrderLane.groups[loopIndex + 4]);
    }
    x3_gTurnOrderLane.laneMode = 4;
    x3_gTurnOrderLane.modeChangePending = 0;
    x3_gTurnOrderLane.resetCounter = 0;
}

typedef struct PlaneGroupFifth {
    f32 slideX; /* 0x00 */
    f32 slideY; /* 0x04 */
    u8 unk_008[0x08];
    f32 shiftZ; /* 0x10 */
    f32 shiftW; /* 0x14 */
    u8 unk_018[0x08];
    f32 restX; /* 0x20 */
    f32 restY; /* 0x24 */
    u8 unk_028[0xF0 - 0x28];
    NjPlane plane_f0; /* 0xF0 */
    u8 unk_170[0x40];
    NjPlane plane_1b0; /* 0x1B0 */
    u8 unk_230[0x40];
    NjPlane plane_270; /* 0x270 */
    u8 unk_2F0[0x48];
    SlotMode activityMode; /* 0x338 */
    s32 pendingMode;       /* 0x33C */
    f32 alpha;             /* 0x340 */
    s32 enabled;           /* 0x344 */
    u8 unk_348[0x18];
    s32 stage; /* 0x360 */
    u8 unk_364[4];
    s32 highlightFlag; /* 0x368 */
    u8 unk_36C[4];
} PlaneGroupFifth;

/* Per frame: while slot 2 is enabled, steps the active slot (mode, position, level fade) and the four groups, and sets
 * flagF8 when group 2 reports done. */
void x3_sceneSlotStep(void) {
    s32 groupTwoFinished;
    s32 cursorMode;

    if (x3_gTurnOrderLane.groups[2].enabled != 0) {
        cursorMode = x3_gTurnOrderLane.kinds[x3_gTurnOrderLane.cursor];
        *(SlotMode *)sceneByte(x3_gTurnOrderLane.activeSlot * 0x370 + 0x10F8) = cursorMode;
        *(f32 *)sceneByte(x3_gTurnOrderLane.activeSlot * 0x370 + 3552) = x3_gSceneOriginTable[0] - 28.0f;
        *(f32 *)sceneByte(x3_gTurnOrderLane.activeSlot * 0x370 + 3556) = x3_gSceneOriginTable[1];
        *(f32 *)sceneByte(x3_gTurnOrderLane.activeSlot * 0x370 + 3536) = -3.5f;
        if (cursorMode == 2) {
            x3_axisStepToLimit(&x3_gTurnOrderLane.groups[x3_gTurnOrderLane.activeSlot + 4]);
        }
        x3_gTurnOrderLane.levels[x3_gTurnOrderLane.activeSlot] -= 16.0f;
        if (x3_gTurnOrderLane.levels[x3_gTurnOrderLane.activeSlot] < 0.0f) {
            x3_gTurnOrderLane.levels[x3_gTurnOrderLane.activeSlot] = 0;
        }
        x3_planeGroupSetAlpha(&x3_gTurnOrderLane.groups[x3_gTurnOrderLane.activeSlot + 4],
                           x3_gTurnOrderLane.levels[x3_gTurnOrderLane.activeSlot]);
        x3_planeGroupStageStep((PlaneGroupOther *)&x3_gTurnOrderLane.groups[x3_gTurnOrderLane.activeSlot + 4]);
        groupTwoFinished = ((s32 (*)(PlaneGroupFifth *group))x3_axisStepToLimit)(&x3_gTurnOrderLane.groups[2]);
        x3_planeGroupSetAlpha(&x3_gTurnOrderLane.groups[2], 128);
        x3_planeGroupStageStep((PlaneGroupOther *)&x3_gTurnOrderLane.groups[0]);
        x3_planeGroupStageStep((PlaneGroupOther *)&x3_gTurnOrderLane.groups[1]);
        x3_planeGroupStageStep((PlaneGroupOther *)&x3_gTurnOrderLane.groups[2]);
        x3_planeGroupStageStep((PlaneGroupOther *)&x3_gTurnOrderLane.groups[3]);
        x3_gTurnOrderLane.resetCounter++;
        if (groupTwoFinished != 0) {
            x3_gTurnOrderLane.modeChangePending = 1;
        }
    }
}

typedef enum SceneWindowSlot { SCENE_WINDOW_SLOT_0 = 0 } SceneWindowSlot;

typedef struct SceneCursorView {
    u8 unmodeled_0000[0x38D8];
    SceneWindowSlot windowCursor;
} SceneCursorView;

/* Address of the s32 member at sceneByteOffset + memberByteOffset inside gTurnOrderLane (raw byte-offset access). */
static __inline__ s32 *sceneIntAt(s32 sceneByteOffset, s32 memberByteOffset) {
    return (s32 *)((u8 *)&x3_gTurnOrderLane + sceneByteOffset + memberByteOffset);
}

/* Advances the active window slot when group 2 is enabled: copies origin/highlight/mode into the tail group, resets
 * modeChangePending and updates windowCursor, headMark, queueHead and groups 2/3. */
void x3_sceneWindowAdvance(void) {
    s32 tailByteOffset;
    s32 tailSlot;
    s32 nextSlot;
    void *highlightValue;
    f32 homeX;
    f32 homeY;
    SceneStateBlock *state;
    s32 *highlightDst;

    if (gScenePlaneGroupsAlt.groups[2].owner != 0) {
        state = &x3_gTurnOrderLane;
        x3_gTurnOrderLane.laneMode = 2;
        tailByteOffset = x3_gTurnOrderLane.windowCursor * sizeof(PlaneGroupSixth);
        homeX = x3_gSceneOriginTable[0];
        homeY = x3_gSceneOriginTable[1];
        highlightValue = gScenePlaneGroupsAlt.groups[2].highlightFlag;
        *sceneFloatAt(tailByteOffset, 4 * sizeof(PlaneGroupSixth) + (s32) & ((PlaneGroupSixth *)0)->anchorX) = homeX;
        *sceneFloatAt(tailByteOffset, 4 * sizeof(PlaneGroupSixth) + (s32) & ((PlaneGroupSixth *)0)->anchorY) = homeY;
        *sceneFloatAt(tailByteOffset, 4 * sizeof(PlaneGroupSixth) + (s32) & ((PlaneGroupSixth *)0)->labelX) = homeX;
        *sceneFloatAt(tailByteOffset, 4 * sizeof(PlaneGroupSixth) + (s32) & ((PlaneGroupSixth *)0)->labelY) = homeY;
        *sceneFloatAt(tailByteOffset, 4 * sizeof(PlaneGroupSixth) + (s32) & ((PlaneGroupSixth *)0)->depth) = 0.0f;
        highlightDst =
            sceneIntAt(tailByteOffset, 4 * sizeof(PlaneGroupSixth) + (s32) & ((PlaneGroupSixth *)0)->highlightFlag);
        gScenePlaneGroupsAlt.groups[x3_gTurnOrderLane.windowCursor + 4].owner =
            x3_gTurnOrderLane.queue[x3_gTurnOrderLane.currentIndex];
        tailSlot = x3_gTurnOrderLane.currentIndex;
        nextSlot = x3_gTurnOrderLane.activeSlot;
        gSceneSlotRecords.records[x3_gTurnOrderLane.windowCursor + 4].slot.targetA = x3_gTurnOrderLane.kinds[tailSlot];
        x3_gTurnOrderLane.modeChangePending = 0;
        *highlightDst = (s32)highlightValue;
        ((SceneCursorView *)&x3_gTurnOrderLane)->windowCursor = nextSlot;
        if (nextSlot == 0) {
            x3_gTurnOrderLane.headMark = tailSlot;
        } else {
            x3_gTurnOrderLane.headMark = tailSlot - 1;
        }
        state->queueHead = tailSlot;
        gScenePlaneGroupsAlt.groups[2].owner = 0;
        gScenePlaneGroupsAlt.groups[3].owner = 0;
    }
}

/* Fills the records after the enabled ones from values: each value > 0 enables one record and places it, the rest get x
 * 540; then runs the stage of all 12 records. */
void x3_sceneRecordsFill(s32 *queuedValues, s32 queuedRecordCount) {
    s32 recordCursor;
    s32 enabledRecordCount;
    s32 queuedFillEnd;
    s32 *queuedValueCursor;
    s32 queuedValue;

    enabledRecordCount = 0;
    for (recordCursor = 0; recordCursor < 12; recordCursor++) {
        if (x3_gTurnOrderLane.groups[4 + recordCursor].enabled != 0) {
            enabledRecordCount += 1;
        }
    }
    recordCursor = enabledRecordCount;
    if (recordCursor < 12) {
        queuedFillEnd = recordCursor + queuedRecordCount;
        queuedValueCursor = queuedValues;
        for (; recordCursor < 12; recordCursor++) {
            if (recordCursor < queuedFillEnd) {
                queuedValue = *queuedValueCursor;
                if (queuedValue > 0) {
                    x3_gTurnOrderLane.kinds[recordCursor] = 6;
                    x3_gTurnOrderLane.queue[recordCursor] = queuedValue;
                    queuedValueCursor++;
                    x3_gTurnOrderLane.groups[4 + recordCursor].x = (recordCursor * 38.0f) + 512.0f;
                    x3_gTurnOrderLane.groups[4 + recordCursor].depth = -17.5f;
                    x3_gTurnOrderLane.groups[4 + recordCursor].enabled = queuedValue;
                    x3_gTurnOrderLane.groups[4 + recordCursor].y = x3_gSceneOriginTable[1];
                    x3_gTurnOrderLane.groups[4 + recordCursor].labelY = x3_gSceneOriginTable[1];
                    x3_gTurnOrderLane.groups[4 + recordCursor].labelX = x3_gSceneOriginTable[0];
                    x3_gTurnOrderLane.groups[4 + recordCursor].activityMode = x3_gTurnOrderLane.kinds[recordCursor];
                } else {
                    x3_gTurnOrderLane.groups[4 + recordCursor].x = 540.0f;
                }
            } else {
                x3_gTurnOrderLane.groups[4 + recordCursor].x = 540.0f;
            }
        }
    }
    for (recordCursor = 0; recordCursor < 12; recordCursor++) {
        x3_planeGroupStageStep((PlaneGroupOther *)&x3_gTurnOrderLane.groups[4 + recordCursor]);
    }
}

/* Counts the consecutive scene slots from group 4 (up to 12) whose activityMode is not 1,
   stopping at the first active one. */
s32 x3_slotCountIdle(void) {
    s32 scanOffset;
    s32 idleSlotCount;
    SceneSlot *slotCursor;

    idleSlotCount = 0;
    scanOffset = 0;
    if (x3_gTurnOrderLane.groups[4].activityMode != 1) {
        slotCursor = (SceneSlot *)&x3_gTurnOrderLane.groups[4].activityMode;
        idleSlotCount = 1;
        for (;;) {
            scanOffset += 1;
            slotCursor += 1;
            if ((scanOffset < 0xC) && (slotCursor->activityMode != 1)) {
                idleSlotCount += 1;
                continue;
            }
            break;
        }
    }
    return idleSlotCount;
}

/* Synchronizes window plane groups 4..15 from the queue tables (or shifts by queueTail when fromTables is zero). */
void x3_sceneWindowSlotsSync(s8 fromTables);
extern void x3_sceneSlotAvoidOverlap(s32 index);

const s32 x3_gLevelMarkerOffsets[4][4] = {{-2, 0, -1, -1}, {0, -2, 1, -1}, {2, 0, 1, 1}, {0, 2, -1, 1}};

/* Scene window update: the window cursor steps forward when the queue moved (jumpToTail moves it to the queue
   tail), the groups 4..15 get their level step and mode transition, then the groups 0..3 do the same. Ends with
   counterLimit = 2. */
void x3_sceneWindowUpdate(s8 jumpToTail) {
    s32 groupIndex;
    s32 pendingMode;

    x3_sceneWindowSlotsSync(jumpToTail);
    if (x3_gTurnOrderLane.currentIndex != x3_gTurnOrderLane.queueHead) {
        x3_gTurnOrderLane.windowCount = 0;
        x3_gTurnOrderLane.prevWindowCursor = x3_gTurnOrderLane.windowCursor;
        x3_gTurnOrderLane.windowCursor = x3_gTurnOrderLane.windowCursor + 1;
    }
    if (jumpToTail != 0) {
        x3_gTurnOrderLane.prevWindowCursor = x3_gTurnOrderLane.windowCursor;
        x3_gTurnOrderLane.windowCursor = x3_gTurnOrderLane.currentIndex;
    }
    x3_gTurnOrderLane.windowCount++;
    if (x3_gTurnOrderLane.windowCount > 16.0f) {
        x3_gTurnOrderLane.windowCount = 16;
    }
    x3_sceneWindowSlotsSync(jumpToTail);
    for (groupIndex = 11; groupIndex >= 0; groupIndex--) {
        switch ((SlotMode)x3_gTurnOrderLane.groups[groupIndex + 4].activityMode) {
        case SLOT_MODE_6:
            x3_gTurnOrderLane.levels[groupIndex] += 8.0f;
            if (x3_gTurnOrderLane.levels[groupIndex] > 128.0f) {
                x3_gTurnOrderLane.levels[groupIndex] = 128;
            }
            x3_gTurnOrderLane.groups[groupIndex + 4].depth = -17.5f;
            x3_axisStepToLimit(&x3_gTurnOrderLane.groups[groupIndex + 4]);
            break;
        /* kept: the group field writes stay byte-offset writes; the field form changes the address arithmetic. */
        case SLOT_MODE_1:
        case SLOT_MODE_5:
            *(f32 *)sceneByte(groupIndex * 0x370 + 3524) = x3_gSceneOriginTable[1];
            *(f32 *)sceneByte(groupIndex * 0x370 + 3556) = x3_gSceneOriginTable[1];
            *(f32 *)sceneByte(groupIndex * 0x370 + 3540) = 0;
            *(f32 *)sceneByte(groupIndex * 0x370 + 3552) = x3_gSceneOriginTable[0];
            *(f32 *)sceneByte(groupIndex * 0x370 + 3536) = -3.5f;
            x3_gTurnOrderLane.levels[groupIndex] = 128;
            x3_axisStepToLimit(&x3_gTurnOrderLane.groups[groupIndex + 4]);
            break;
        case SLOT_MODE_2:
            if (x3_gTurnOrderLane.groups[groupIndex + 4].pendingMode != 3) {
                x3_gTurnOrderLane.levels[groupIndex] -= 16.0f;
                x3_gTurnOrderLane.groups[groupIndex + 4].labelX = x3_gSceneOriginTable[0] - 28.0f;
                x3_gTurnOrderLane.groups[groupIndex + 4].depth = -3.5f;
                if (x3_gTurnOrderLane.levels[groupIndex] < 0.0f) {
                    x3_gTurnOrderLane.levels[groupIndex] = 0;
                }
                x3_gTurnOrderLane.groups[groupIndex + 4].labelX = x3_gSceneOriginTable[0] - 28.0f;
                x3_axisStepToLimit(&x3_gTurnOrderLane.groups[groupIndex + 4]);
            } else {
                x3_gTurnOrderLane.groups[groupIndex + 4].activityMode = SLOT_MODE_3;
            }
            break;
        case SLOT_MODE_4:
            if (x3_gTurnOrderLane.groups[groupIndex + 4].pendingMode == 3) {
                x3_gTurnOrderLane.levels[groupIndex] = 0;
            } else {
                x3_gTurnOrderLane.levels[groupIndex] -= 16.0f;
                if (x3_gTurnOrderLane.levels[groupIndex] < 0.0f) {
                    x3_gTurnOrderLane.levels[groupIndex] = 0;
                    *(f32 *)sceneByte(groupIndex * 0x370 + 3524) = x3_gSceneOriginTable[1];
                    *(f32 *)sceneByte(groupIndex * 0x370 + 3556) = x3_gSceneOriginTable[1];
                    *(f32 *)sceneByte(groupIndex * 0x370 + 3540) = 0;
                    *(f32 *)sceneByte(groupIndex * 0x370 + 3536) = -3.5f;
                    x3_axisStepToLimit(&x3_gTurnOrderLane.groups[groupIndex + 4]);
                }
            }
            break;
        case SLOT_MODE_3:
            pendingMode = x3_gTurnOrderLane.groups[groupIndex + 4].pendingMode;
            if (pendingMode == 2 || pendingMode == 4) {
                x3_gTurnOrderLane.levels[groupIndex] = 0;
                x3_gTurnOrderLane.groups[groupIndex + 4].activityMode = pendingMode;
                x3_gTurnOrderLane.groups[groupIndex + 4].phase = 9;
            }
            break;
        }
        x3_planeGroupSetAlpha(&x3_gTurnOrderLane.groups[groupIndex + 4], x3_gTurnOrderLane.levels[groupIndex]);
        x3_sceneSlotAvoidOverlap(groupIndex);
        x3_planeGroupStageStep((PlaneGroupOther *)&x3_gTurnOrderLane.groups[groupIndex + 4]);
        x3_gTurnOrderLane.groups[groupIndex + 4].pendingMode = x3_gTurnOrderLane.groups[groupIndex + 4].activityMode;
    }
    for (groupIndex = 0; groupIndex < 4; groupIndex++) {
        switch ((SlotMode)x3_gTurnOrderLane.groups[groupIndex].activityMode) {
        case 4:
            x3_gTurnOrderLane.levels[12 + groupIndex] -= 16.0f;
            if (x3_gTurnOrderLane.levels[12 + groupIndex] < 0.0f) {
                x3_gTurnOrderLane.levels[12 + groupIndex] = 0;
            }
            break;
        case 3: {
            s32 next = x3_gTurnOrderLane.groups[groupIndex].pendingMode;
            if (next == 2 || next == 4) {
                x3_gTurnOrderLane.levels[12 + groupIndex] = 0;
                x3_gTurnOrderLane.groups[groupIndex].activityMode = next;
                x3_gTurnOrderLane.groups[groupIndex].phase = 9;
            }
        } break;
        case 1: x3_gTurnOrderLane.levels[12 + groupIndex] = 128; break;
        default: x3_gTurnOrderLane.levels[12 + groupIndex] = 128; break;
        }
        x3_planeGroupSetAlpha(&x3_gTurnOrderLane.groups[groupIndex], x3_gTurnOrderLane.levels[12 + groupIndex]);
        x3_planeGroupStageStep((PlaneGroupOther *)&x3_gTurnOrderLane.groups[groupIndex]);
    }
    x3_gTurnOrderLane.laneMode = 2;
}

/* Returns the scene status flag byte. */
s8 x3_sceneStatusFlagGet(void) {
    return gSceneLaneMode[0];
}

/* Returns 1 when group 0 or group 1 is enabled and active (activityMode 1), else 0. */
s32 x3_slotPairActive(void) {
    if (((x3_gTurnOrderLane.groups[0].enabled != 0) && (x3_gTurnOrderLane.groups[0].activityMode == 1)) ||
        ((x3_gTurnOrderLane.groups[1].enabled != 0) && (x3_gTurnOrderLane.groups[1].activityMode == 1))) {
        return 1;
    }
    return 0;
}

/* Sets flagDone when flagRequested is set, then syncs the window slots (sceneWindowSlotsSync(0)). */
void x3_sceneFlagRequestAcknowledge(void) {
    if (x3_gTurnOrderLane.flagRequested != 0) {
        x3_gTurnOrderLane.flagDone = 1;
    }
    x3_sceneWindowSlotsSync(0);
}

/* Clears the whole scene state block (0x3900 bytes). */
void x3_sceneStateBlockClear(void) {
    memset(&x3_gTurnOrderLane, 0, 0x3900);
}

extern s32 x3_gSceneStatePrevWord;
extern s32 x3_gSelectedPanelIndex[1];
extern void x3_slotSelectCurrent(s32 state);
extern s32 x3_slotGetWordE(s32 visibleSlotIndex);
extern void x3_damageMarkerAClear(void);

/* The scene state word gSelectedPanelIndex[0] (current state) and its previous copy gSceneStatePrevWord. */
static inline void sceneStateWordSet(s32 state) {
    x3_gSelectedPanelIndex[0] = state;
}

/* Returns the scene state word (gSelectedPanelIndex[0]). */
static inline s32 sceneStateWordGet(void) {
    return x3_gSelectedPanelIndex[0];
}

/* Slot-pair scene update: flags the requests while a slot is not idle, runs the counterLimit step (1, 2 or 4), then
   looks up the visible slot index of the window group, sets the state word (the selected panel index, 4 when no panel
   matches) and sets gSelectedPanelChanged when it changed. */
void x3_sceneSlotPairUpdate(s8 jumpToTail) {
    s32 visibleSlotIndex;

    if (x3_gTurnOrderLane.queueHead != x3_gTurnOrderLane.currentIndex) {
        x3_gTurnOrderLane.headMark = x3_gTurnOrderLane.queueHead;
    }
    if ((x3_gTurnOrderLane.groups[0].enabled != 0 && x3_gTurnOrderLane.groups[0].activityMode != SLOT_MODE_4) ||
        (x3_gTurnOrderLane.groups[1].enabled != 0 && x3_gTurnOrderLane.groups[1].activityMode != SLOT_MODE_4)) {
        x3_gTurnOrderLane.flagRequested = 1;
    } else {
        x3_gTurnOrderLane.flagRequested = 0;
        x3_gTurnOrderLane.flagF0 = 0;
    }
    if (x3_gTurnOrderLane.flagRequested != 0) {
        if (x3_gTurnOrderLane.kinds[x3_gTurnOrderLane.currentIndex] == 4) {
            x3_gTurnOrderLane.flagF0 = 1;
        }
    }
    switch (x3_gTurnOrderLane.laneMode) {
    case 1: x3_sceneGroupsFrameUpdate(); break;
    case 2:
        if (x3_gTurnOrderLane.flagF0 == 0) {
            x3_sceneWindowUpdate(jumpToTail);
        }
        x3_gTurnOrderLane.queueHead = x3_gTurnOrderLane.currentIndex;
        break;
    case 4: x3_sceneSlotStep(); break;
    }
    if (x3_gTurnOrderLane.groups[0].enabled == x3_gTurnOrderLane.groups[x3_gTurnOrderLane.windowCursor + 4].enabled) {
        x3_gTurnOrderLane.statusFlag = 0;
        x3_gTurnOrderLane.flagAccepted = 1;
    } else {
        x3_gTurnOrderLane.flagAccepted = 0;
    }
    sceneStateWordSet(4);
    for (visibleSlotIndex = 0; visibleSlotIndex < 3; visibleSlotIndex++) {
        if (x3_gTurnOrderLane.groups[x3_gTurnOrderLane.windowCursor + 4].enabled == x3_slotGetWordE(visibleSlotIndex)) {
            x3_gSelectedPanelIndex[0] = visibleSlotIndex;
            break;
        }
    }
    x3_slotSelectCurrent(sceneStateWordGet());
    if (sceneStateWordGet() != x3_gSceneStatePrevWord) {
        gSelectedPanelChanged = 1;
        x3_stateTailClear(sceneStateWordGet());
        x3_damageMarkerAClear();
    } else {
        gSelectedPanelChanged = 0;
    }
    x3_gSceneStatePrevWord = sceneStateWordGet();
}

extern const char x3_gSceneModeNamePhase[8];
extern const char x3_gSceneModeNameNormal[8];
extern const char x3_gSceneModeNameBoost[8];
extern const char x3_gSceneDebugFormatMode[16];
extern const char x3_gSceneDebugFormatCounters[40];
extern const char x3_gSceneDebugFormatRow[24];
void x3_xglFontDebugPrintf();

/* Debug text overlay: prints the counterLimit mode name (PHASE, NORMAL or BOOST) with flagRequested, the four debug
   counters and the 12 debug rows (debugTable with each slot's debugRowValue). */
void x3_sceneDebugTextOverlay(void) {
    u8 modeName[0x14];
    s32 rowIndex;

    memset(modeName, 0, 0x14);
    switch (x3_gTurnOrderLane.laneMode) {
    case 1:
        *(s32 *)modeName = *(const s32 *)x3_gSceneModeNamePhase;
        *(unsigned short *)(modeName + 4) = *(const unsigned short *)(x3_gSceneModeNamePhase + 4);
        break;
    case 2:
        *(s32 *)modeName = *(const s32 *)x3_gSceneModeNameNormal;
        *(unsigned short *)(modeName + 4) = *(const unsigned short *)(x3_gSceneModeNameNormal + 4);
        *(modeName + 6) = *(const u8 *)(x3_gSceneModeNameNormal + 6);
        break;
    case 4:
        *(s32 *)modeName = *(const s32 *)x3_gSceneModeNameBoost;
        *(unsigned short *)(modeName + 4) = *(const unsigned short *)(x3_gSceneModeNameBoost + 4);
        break;
    }
    x3_xglFontDebugPrintf(0, 0, x3_gSceneDebugFormatMode, modeName, x3_gTurnOrderLane.flagRequested);
    x3_xglFontDebugPrintf(0, 10, x3_gSceneDebugFormatCounters, x3_gTurnOrderLane.currentIndex, x3_gTurnOrderLane.windowCursor,
                       x3_gTurnOrderLane.queueHead, x3_gTurnOrderLane.headMark);
    for (rowIndex = 0; rowIndex < 12; rowIndex++) {
        x3_xglFontDebugPrintf(0, 0x28 + rowIndex * 10, x3_gSceneDebugFormatRow, rowIndex, x3_gTurnOrderLane.table_3840[rowIndex],
                           x3_gTurnOrderLane.groups[4 + rowIndex].queued);
    }
}

/* Scene plane pass: runs planeGroupSecondUpdate on the groups 4..15 (from debugValue on) and 0..3, then sets up one
   NjPlane per group 4..15 (offset, origin, tint, mode) and gives the rows 7..12 that are active their level. */
void x3_scenePlanePassSubmit(void) {
    NjPlaneBuffer planes[12];
    s32 rowIndex;
    extern s32 x3_njPlaneSubmitGsRecords();

    for (rowIndex = x3_gTurnOrderLane.windowCursor; rowIndex < 12; rowIndex++) {
        x3_planeGroupSecondUpdate(&x3_gTurnOrderLane.groups[4 + rowIndex]);
    }
    for (rowIndex = 0; rowIndex < 4; rowIndex++) {
        x3_planeGroupSecondUpdate(&x3_gTurnOrderLane.groups[rowIndex]);
    }
    for (rowIndex = 0; rowIndex < 12; rowIndex++) {
        x3_njPlaneInit(&planes[rowIndex].plane);
        x3_njPlaneSetOffset(&planes[rowIndex].plane, x3_gTurnOrderLane.groups[4 + rowIndex].x,
                         x3_gTurnOrderLane.groups[4 + rowIndex].y);
        x3_njPlaneSetSize(&planes[rowIndex].plane, x3_gTurnOrderLane.groups[4 + rowIndex].originX,
                       x3_gTurnOrderLane.groups[4 + rowIndex].originY);
        x3_njPlaneSetTint(&planes[rowIndex].plane, 64.0f, 128.0f, 128.0f);
        x3_njPlaneSetMode(&planes[rowIndex].plane, 32);
        if (x3_gTurnOrderLane.groups[4 + rowIndex].enabled != 0) {
            if (x3_gTurnOrderLane.groups[4 + rowIndex].activityMode == 1 ||
                x3_gTurnOrderLane.groups[4 + rowIndex].activityMode == 3) {
                if ((unsigned)(x3_gTurnOrderLane.groups[4 + rowIndex].rowValue - 7) < 6) {
                    x3_njPlaneSetLevel(&planes[rowIndex].plane,
                                    (12 - x3_gTurnOrderLane.groups[4 + rowIndex].rowValue) * 25.6f);
                    x3_njPlaneSubmitGsRecords(&planes[rowIndex].plane);
                }
            }
        }
    }
}

float x3_xglSin(float angle);

typedef struct SceneGroupTagView {
    s32 originX;
    s32 originY;
    s32 activityMode;
    u8 unk_0C[0x3C - 0x0C];
    s32 debugRowValue;
} SceneGroupTagView;

/* Marker pass over the scene groups: runs planeGroupSecondUpdate on the groups 4..15 and 0..3, draws a marker plane for
   each group with debugRowValue set and activityMode 1 or 6 (x/y offset, origin, tint, level sineWaveFastGet() + 16),
   then levelIndicatorDraw(128) and levelMarkersDraw with the sine of the wave counter. */
void x3_sceneMarkerPass(void) {
    NjPlaneBuffer plane;
    s32 i;
    SceneGroupTagView *tag;
    s32 tagOffset;
    /* kept: the assignments inside the y offsets decide the emitted order. */
    f32 markerShiftYA = 0.0f;
    f32 markerShiftYB = 0.0f;
    extern s32 x3_njPlaneSubmitGsRecords();

    for (i = 0; i < 12; i++) {
        x3_planeGroupSecondUpdate(&x3_gTurnOrderLane.groups[4 + i]);
    }
    for (i = 0; i < 4; i++) {
        x3_planeGroupSecondUpdate(&x3_gTurnOrderLane.groups[i]);
    }
    for (i = 0; i < 12; i++) {
        tagOffset = (4 + i) * 0x370 + 0x330;
        tag = (SceneGroupTagView *)((u8 *)&x3_gTurnOrderLane + tagOffset);
        if (tag->debugRowValue != 0) {
            if (tag->activityMode == 1 || tag->activityMode == 6) {
                x3_njPlaneInit(&plane.plane);
                x3_njPlaneSetSize(&plane.plane, tag->originX - 2, tag->originY - 8);
                x3_njPlaneSetOffset(&plane.plane, ((f32 *)tag)[-204] + 1.0f, ((f32 *)tag)[-203] + (markerShiftYA = 4.0f));
                x3_njPlaneSetTint(&plane.plane, 128.0f, 128.0f, 128.0f);
                x3_njPlaneSetLevel(&plane.plane, x3_sineWaveFastGet() + 16);
                x3_njPlaneSetMode(&plane.plane, 32);
                x3_njPlaneSubmitGsRecords(&plane.plane);
            }
        }
    }
    for (i = 0; i < 4; i++) {
        tagOffset = i * 0x370 + 0x330;
        tag = (SceneGroupTagView *)((u8 *)&x3_gTurnOrderLane + tagOffset);
        if (tag->debugRowValue != 0) {
            if (tag->activityMode == 1 || tag->activityMode == 6) {
                x3_njPlaneInit(&plane.plane);
                x3_njPlaneSetSize(&plane.plane, tag->originX - 2, tag->originY - 8);
                x3_njPlaneSetOffset(&plane.plane, ((f32 *)tag)[-204] + 1.0f, ((f32 *)tag)[-203] + (markerShiftYB = 4.0f));
                x3_njPlaneSetTint(&plane.plane, 128.0f, 128.0f, 128.0f);
                x3_njPlaneSetLevel(&plane.plane, x3_sineWaveFastGet() + 16);
                x3_njPlaneSetMode(&plane.plane, 32);
                x3_njPlaneSubmitGsRecords(&plane.plane);
            }
        }
    }
    x3_levelIndicatorDraw(128);
    x3_levelMarkersDraw((s32)(x3_xglSin(x3_gTurnOrderLane.windowCount * 0.19634955f) * 16.0f));
}

typedef struct SceneGroupPlaneView {
    f32 posX; /* 0x00 */
    f32 posY; /* 0x04 */
    u8 unk_08[0x08];
    f32 unk_10; /* 0x10 */
    f32 unk_14; /* 0x14 */
    u8 unk_18[0x08];
    f32 level;  /* 0x20 */
    f32 unk_24; /* 0x24 */
    u8 unk_28[0x30 - 0x28];
    NjPlane plane_30; /* 0x30 */
    u8 unk_B0[0xF0 - 0xB0];
    NjPlane plane_f0; /* 0xF0 */
    u8 unk_170[0x40];
    NjPlane plane_1b0; /* 0x1B0 */
    u8 unk_230[0x40];
    NjPlane plane_270; /* 0x270 */
    u8 unk_2F0[0x48];
    s32 unk_338; /* 0x338: flag tested by planeGroupSecondUpdate */
    u8 unk_33C[0x04];
    f32 alpha;   /* 0x340 */
    s32 unk_344; /* 0x344: argument of unitPortraitGlyph */
    u8 unk_348[0x08];
    f32 unk_350; /* 0x350 */
    f32 unk_354; /* 0x354 */
    f32 unk_358; /* 0x358 */
    f32 unk_35C; /* 0x35C */
    u8 unk_360[0x08];
    s32 highlightFlag; /* 0x368 */
} SceneGroupPlaneView;

/* Plane pass: planeGroupSecondUpdate on the 12 records of gScenePlanePassRecords in address order (0x370 apart), then
   on the first 4 scene groups of gTurnOrderLane, then levelIndicatorDraw(0x80). */
void x3_scenePlanePassRecords(void) {
    SceneGroupPlaneView *group;
    SceneGroupPlaneView *sceneGroup;
    s32 i;

    group = (SceneGroupPlaneView *)gScenePlanePassRecords;
    for (i = 11; i >= 0; i--) {
        x3_planeGroupSecondUpdate(group);
        group = (SceneGroupPlaneView *)((u8 *)group + 0x370);
    }
    sceneGroup = (SceneGroupPlaneView *)&x3_gTurnOrderLane;
    for (i = 3; i >= 0; i--) {
        x3_planeGroupSecondUpdate(sceneGroup);
        sceneGroup = (SceneGroupPlaneView *)((u8 *)sceneGroup + 0x370);
    }
    x3_levelIndicatorDraw(0x80);
}

/* Sets the scene counter limit to 8 and clears the reset counter. */
void x3_sceneCounterLimitReset(void) {
    x3_gTurnOrderLane.laneMode = 8;
    x3_gTurnOrderLane.resetCounter = 0;
}

/* Fade pass: resetCounter counts up to 5, alpha = 128 - 32 * resetCounter (not below 0); every group 4..15 and 0..3
   whose activityMode is 1 gets that alpha and planeGroupSecondUpdate, then levelIndicatorDraw(alpha). */
void x3_sceneFadePass(void) {
    s32 alpha;
    s32 groupIndex;

    x3_gTurnOrderLane.resetCounter++;
    if (x3_gTurnOrderLane.resetCounter >= 6) {
        x3_gTurnOrderLane.resetCounter = 5;
    }
    alpha = 128 - x3_gTurnOrderLane.resetCounter * 32;
    if (alpha < 0) {
        alpha = 0;
    }
    for (groupIndex = 4; groupIndex < 16; groupIndex++) {
        if (x3_gTurnOrderLane.groups[groupIndex].activityMode == 1) {
            x3_planeGroupSetAlpha(&x3_gTurnOrderLane.groups[groupIndex], alpha);
            x3_planeGroupSecondUpdate(&x3_gTurnOrderLane.groups[groupIndex]);
        }
    }
    for (groupIndex = 0; groupIndex < 4; groupIndex++) {
        if (x3_gTurnOrderLane.groups[groupIndex].activityMode == 1) {
            x3_planeGroupSetAlpha(&x3_gTurnOrderLane.groups[groupIndex], alpha);
            x3_planeGroupSecondUpdate(&x3_gTurnOrderLane.groups[groupIndex]);
        }
    }
    x3_levelIndicatorDraw(alpha);
}

/* Advances the active window slot when group 2 is enabled: copies origin/highlight/mode into the tail group, resets
 * modeChangePending and updates windowCursor, headMark, queueHead and groups 2/3. */ void x3_sceneWindowAdvance(void);

/* Dispatches the group update of the current counterLimit: 1 runs scenePlanePassSubmit (modeChangePending moves it to
   2), 2 runs sceneMarkerPass, 4 runs scenePlanePassRecords (and sceneWindowAdvance when modeChangePending), 8 runs
   sceneFadePass. Clears flagDone. */
void x3_sceneDispatchGroupUpdate(void) {
    switch (x3_gTurnOrderLane.laneMode) {
    case 1:
        x3_scenePlanePassSubmit();
        if (x3_gTurnOrderLane.modeChangePending != 0) {
            x3_gTurnOrderLane.laneMode = 2;
            x3_gTurnOrderLane.modeChangePending = 0;
        }
        break;
    case 2: x3_sceneMarkerPass(); break;
    case 4:
        x3_scenePlanePassRecords();
        if (x3_gTurnOrderLane.modeChangePending != 0) {
            x3_sceneWindowAdvance();
        }
        break;
    case 8: x3_sceneFadePass(); break;
    }
    x3_gTurnOrderLane.flagDone = 0;
}

XglCamera *x3_xglStudioGetActiveCamera(void);
void x3_xenoActorTransformJointPoint(XenoActor *actor, s32 jointIndex, Vector4 *jointPosition);
void x3__CurMatrixSet(Matrix4 *matrix);
void x3__CurSetViewScaleTrans(Vector4 *scale, Vector4 *translation);
s32 x3__CurRotTransPersClipScreen(ScreenVector4 *screenOut, const Vector4 *point);
extern s32 x3_gJointPointY;

/* 16-byte copy through $8 (t0): lq then sq; the "=m" outputs are the original operand list, kept as is. */
static inline void alignedVectorCopyT0(AlignedVector4 *destination, const Vector4 *source) {
    __asm__ __volatile__("lq $8,0(%5)\n\tsq $8,0(%4)"
                         : "=m"(destination->x), "=m"(destination->y), "=m"(destination->z), "=m"(destination->w)
                         : "r"(destination), "r"(source)
                         : "$8", "memory");
}

/* Joint point of an actor: transforms joint 1 into jointPoint. copyOnly == 0 also stores its y in gJointPointY and,
   when the projected y moved more than 30 from result->w, replaces result with the actor position and that y.
   copyOnly != 0 copies the joint point into result (alignedVectorCopyT0). kept: the cast on gJointPointY is the float
   store. */
void x3_xenoActorJointPointTransform(XenoActor *actor, AlignedVector4 *result, s8 copyOnly) {
    AlignedVector4 jointPoint;
    ScreenVector4 screenPoint;
    XglCamera *camera;
    f32 jointY;
    f32 screenY;
    f32 screenDelta;

    if (copyOnly == 0) {
        x3_xenoActorTransformJointPoint(actor, 1, &jointPoint);
        jointPoint.x = actor->position.x;
        jointPoint.z = actor->position.z;
        jointY = jointPoint.y;
        (*(f32 *)&x3_gJointPointY) = jointY;
        camera = x3_xglStudioGetActiveCamera();
        x3__CurMatrixSet(&camera->volume[0].viewMatrix);
        x3__CurSetViewScaleTrans(&camera->screen.screenScale, &camera->screen.screenOffset);
        x3__CurRotTransPersClipScreen(&screenPoint, &jointPoint);
        screenY = screenPoint.y / 16 - 0x720;
        screenDelta = screenY - result->w;
        if (screenDelta < 0) {
            screenDelta = -screenDelta;
        }
        if (screenDelta > 30.0f) {
            result->x = actor->position.x;
            result->y = jointY;
            result->z = actor->position.z;
            result->w = screenY;
        }
    } else {
        x3_xenoActorTransformJointPoint(actor, 1, &jointPoint);
        alignedVectorCopyT0(result, &jointPoint);
    }
}

static f32 sReticleSpinA;
static f32 sReticleSpinB;
void x3_reticleInit(ReticleRecord *reticle);

/* Initialises the eight reticles with reticleInit and clears the reticle spin angles
   sReticleSpinA and sReticleSpinB. */
void x3_reticlesInit(void) {
    s32 reticleIndex;
    ReticleRecord *reticle;

    reticle = x3_gEffectPool;
    for (reticleIndex = 0; reticleIndex < 8; reticleIndex++) {
        x3_reticleInit(reticle);
        reticle++;
    }

    sReticleSpinA = 0;
    sReticleSpinB = 0;
}

/* kept: `gEffectPool - -7` keeps the record base add separate from the symbol. Walks the records from index 7 down. */
void x3_effectPoolClearTails(void) {
    s32 reticleIndex;
    s32 *tailWordPtr;
    ReticleRecord *reticle;

    reticle = x3_gEffectPool - -7;
    tailWordPtr = &reticle->tailWordA;
    for (reticleIndex = 0; reticleIndex < 8; reticleIndex++) {
        *tailWordPtr = 0;
        tailWordPtr -= sizeof(ReticleRecord) / sizeof(s32);
    }
}

void x3_reticleSetActor();

/* Address of the s32 member at reticleByteOffset + memberByteOffset from gEffectPool. */
static __inline__ s32 *effectPoolIntAt(s32 reticleByteOffset, s32 memberByteOffset) {
    return (s32 *)((u8 *)x3_gEffectPool + reticleByteOffset + memberByteOffset);
}

/* Updates the 8 reticles of the pool: mode 0 clears every record's head, otherwise sets mode on records whose tailWordA
 * is 0. */
void x3_reticleAssignActor(s32 mode) {
    s32 reticleIndex;

    for (reticleIndex = 0; reticleIndex < 8; reticleIndex++) {
        if (mode == 0) {
            x3_reticleSetActor(&x3_gEffectPool[reticleIndex], 0);
        } else if (*effectPoolIntAt(reticleIndex * sizeof(ReticleRecord), (s32) & ((ReticleRecord *)0)->tailWordA) ==
                   0) {
            x3_reticleSetActor(&x3_gEffectPool[reticleIndex], mode);
        }
    }
}

typedef struct ReticleObject {
    s32 curHead;  /* 0x00 */
    s32 prevHead; /* 0x04 */
    u8 unk_08[0x10 - 0x08];
    Vector4 viewVector; /* 0x10 */
    u8 unk_20[0x24 - 0x20];
    s32 refreshFlag; /* 0x24 */
    s32 projected;   /* 0x28 */
    s32 changed;     /* 0x2C */
    s32 mode;        /* 0x30 */
    s32 counter;     /* 0x34 */
    u8 unk_38[0x40 - 0x38];
    f32 offsetX0; /* 0x40 */
    f32 offsetY0; /* 0x44 */
    u8 unk_48[0x80 - 0x48];
    f32 offsetX1; /* 0x80 */
    f32 offsetY1; /* 0x84 */
    u8 unk_88[0xC0 - 0x88];
    f32 offsetX2; /* 0xC0 */
    f32 offsetY2; /* 0xC4 */
    u8 unk_C8[0x100 - 0xC8];
    f32 offsetX3; /* 0x100 */
    f32 offsetY3; /* 0x104 */
    u8 unk_108[0x140 - 0x108];
    u8 cells[14][0xC0]; /* 0x140: plane cells, 0xC0 bytes each */
    u8 unk_BC0[0xBC0 - 0xBC0];
} ReticleObject;

void x3_reticleUpdate(ReticleObject *obj);

/* Reticle tick: sReticleSpinB rises and sReticleSpinA falls by 3 degrees per call (wrapped to 0..2pi). Records with
   tailWordA and headWordA set run reticleUpdate, the others get resetWord = 0. */
void x3_reticlesTick(void) {
    s32 reticleIndex;

    sReticleSpinB = sReticleSpinB + 0.05235987902f;
    if (sReticleSpinB > 6.283185482f) {
        sReticleSpinB = 0;
    }
    sReticleSpinA = sReticleSpinA - 0.05235987902f;
    if (sReticleSpinA < 0) {
        sReticleSpinA = 6.283185482f;
    }
    for (reticleIndex = 0; reticleIndex < 8; reticleIndex++) {
        if (x3_gEffectPool[reticleIndex].tailWordA != 0 && x3_gEffectPool[reticleIndex].actor != 0) {
            x3_reticleUpdate(&x3_gEffectPool[reticleIndex]);
        } else {
            x3_gEffectPool[reticleIndex].resetWord = 0;
        }
    }
}

typedef struct ReticleRecordView {
    s32 headWordA;
    s32 headWordB;
    u8 unk_08[0x24 - 0x08];
    s32 tailWordA;
    s32 tailWordC;
    s32 tailWordD;
    s32 tailWordB;
    u8 unk_34[0xE40 - 0x34];
} ReticleRecordView;

typedef struct ReticleReadyView {
    s32 unk_00;
    s32 readyA;
    s32 readyB;
    s32 readyC;
} ReticleReadyView;

void x3_reticleDraw(PlaneCellArray *cells);

/* Plane pass over the reticles of gEffectPool, from the last record (index 7) down: a record whose readyA, readyB and
   readyC words are all set gets reticleDraw on its cell array (recordOffset from the pool base). */
void x3_effectPoolPlanePass(void) {
    s32 reticleIndex;
    u8 *poolBase = (u8 *)x3_gEffectPool;
    ReticleReadyView *tailRecord = (ReticleReadyView *)(poolBase + 0x20);
    u8 *recordOffset = 0;

    for (reticleIndex = 7; reticleIndex >= 0; reticleIndex--) {
        if (tailRecord->readyA != 0 && tailRecord->readyB != 0 && tailRecord->readyC != 0) {
            x3_reticleDraw((PlaneCellArray *)(recordOffset + (s32)poolBase));
        }
        tailRecord = (ReticleReadyView *)((u8 *)tailRecord + sizeof(ReticleRecordView));
        recordOffset += sizeof(ReticleRecordView);
    }
}

/* Clears headWordA and headWordB of the eight reticles. */
void x3_reticlesClearActors(void) {
    s32 reticleIndex;
    ReticleRecord *reticle;

    reticle = x3_gEffectPool;
    for (reticleIndex = 0; reticleIndex < 8; reticleIndex++) {
        reticle->actor = 0;
        reticle->headWordB = 0;
        reticle++;
    }
}

/* kept: `gEffectPool - -7` keeps the record base add separate from the symbol. Walks the records from index 7 down. */
void x3_reticleSetColourSet(s32 tailValue) {
    s32 reticleIndex;
    s32 *tailWordPtr;
    ReticleRecord *reticle;

    reticle = x3_gEffectPool - -7;
    tailWordPtr = &reticle->tailWordB;
    for (reticleIndex = 0; reticleIndex < 8; reticleIndex++) {
        *tailWordPtr = tailValue;
        tailWordPtr -= sizeof(ReticleRecord) / sizeof(s32);
    }
}

/* Initialises one reticle: NjPlane init and origin for the eight plane cells at +0x140..+0xB00 (modes 4, 8, 12
   on some), sixteen corner pairs at +0x40..+0x137 (cornerNeg, cornerHalf, cornerNegHalf, cornerPos), then clears the
   head, tail and reset words. */
void x3_reticleInit(ReticleRecord *reticle) {
    u8 *recordBytes;
    f32 cornerNeg;
    f32 cornerHalf;
    f32 cornerNegHalf;
    f32 cornerPos;

    recordBytes = (u8 *)reticle;
    x3_njPlaneInit((NjPlane *)(recordBytes + 0x140));
    x3_njPlaneSetSize((NjPlane *)(recordBytes + 0x140), 40.0f, 40.0f);
    x3_njPlaneInit((NjPlane *)(recordBytes + 0x200));
    x3_njPlaneSetSize((NjPlane *)(recordBytes + 0x200), 40.0f, 40.0f);
    x3_njPlaneSetMode((NjPlane *)(recordBytes + 0x200), 4);
    x3_njPlaneInit((NjPlane *)(recordBytes + 0x2C0));
    x3_njPlaneSetSize((NjPlane *)(recordBytes + 0x2C0), 40.0f, 40.0f);
    x3_njPlaneSetMode((NjPlane *)(recordBytes + 0x2C0), 8);
    x3_njPlaneInit((NjPlane *)(recordBytes + 0x380));
    x3_njPlaneSetSize((NjPlane *)(recordBytes + 0x380), 40.0f, 40.0f);
    x3_njPlaneSetMode((NjPlane *)(recordBytes + 0x380), 12);
    x3_njPlaneInit((NjPlane *)(recordBytes + 0x440));
    x3_njPlaneSetSize((NjPlane *)(recordBytes + 0x440), 40.0f, 40.0f);
    x3_njPlaneInit((NjPlane *)(recordBytes + 0x500));
    x3_njPlaneSetSize((NjPlane *)(recordBytes + 0x500), 40.0f, 40.0f);
    x3_njPlaneSetMode((NjPlane *)(recordBytes + 0x500), 4);
    x3_njPlaneInit((NjPlane *)(recordBytes + 0x5C0));
    x3_njPlaneSetSize((NjPlane *)(recordBytes + 0x5C0), 40.0f, 40.0f);
    x3_njPlaneSetMode((NjPlane *)(recordBytes + 0x5C0), 8);
    x3_njPlaneInit((NjPlane *)(recordBytes + 0x680));
    x3_njPlaneSetSize((NjPlane *)(recordBytes + 0x680), 40.0f, 40.0f);
    x3_njPlaneSetMode((NjPlane *)(recordBytes + 0x680), 12);
    x3_njPlaneInit((NjPlane *)(recordBytes + 0x740));
    x3_njPlaneSetSize((NjPlane *)(recordBytes + 0x740), 40.0f, 40.0f);
    x3_njPlaneSetMode((NjPlane *)(recordBytes + 0x740), 4);
    x3_njPlaneInit((NjPlane *)(recordBytes + 0x800));
    x3_njPlaneSetSize((NjPlane *)(recordBytes + 0x800), 40.0f, 40.0f);
    x3_njPlaneSetMode((NjPlane *)(recordBytes + 0x800), 8);
    x3_njPlaneInit((NjPlane *)(recordBytes + 0x8C0));
    x3_njPlaneSetSize((NjPlane *)(recordBytes + 0x8C0), 68.0f, 2.0f);
    x3_njPlaneInit((NjPlane *)(recordBytes + 0x980));
    x3_njPlaneSetSize((NjPlane *)(recordBytes + 0x980), 2.0f, 68.0f);
    x3_njPlaneInit((NjPlane *)(recordBytes + 0xA40));
    x3_njPlaneSetSize((NjPlane *)(recordBytes + 0xA40), 12.0f, 2.0f);
    x3_njPlaneInit((NjPlane *)(recordBytes + 0xB00));
    x3_njPlaneSetSize((NjPlane *)(recordBytes + 0xB00), 2.0f, 14.0f);
    cornerNeg = -39.5f;
    cornerHalf = 0.5f;
    cornerNegHalf = -0.5f;
    cornerPos = 39.5f;
    *(f32 *)(recordBytes + 64) = cornerNeg;
    *(f32 *)(recordBytes + 68) = cornerNeg;
    *(f32 *)(recordBytes + 80) = cornerNeg;
    *(f32 *)(recordBytes + 84) = cornerHalf;
    *(f32 *)(recordBytes + 96) = cornerHalf;
    *(f32 *)(recordBytes + 100) = cornerNeg;
    *(f32 *)(recordBytes + 112) = cornerHalf;
    *(f32 *)(recordBytes + 116) = cornerHalf;
    *(f32 *)(recordBytes + 128) = cornerNegHalf;
    *(f32 *)(recordBytes + 132) = cornerNeg;
    *(f32 *)(recordBytes + 144) = cornerNegHalf;
    *(f32 *)(recordBytes + 148) = cornerHalf;
    *(f32 *)(recordBytes + 160) = cornerPos;
    *(f32 *)(recordBytes + 164) = cornerNeg;
    *(f32 *)(recordBytes + 176) = cornerPos;
    *(f32 *)(recordBytes + 180) = cornerHalf;
    *(f32 *)(recordBytes + 192) = cornerNeg;
    *(f32 *)(recordBytes + 196) = cornerNegHalf;
    *(f32 *)(recordBytes + 208) = cornerNeg;
    *(f32 *)(recordBytes + 212) = cornerPos;
    *(f32 *)(recordBytes + 224) = cornerHalf;
    *(f32 *)(recordBytes + 228) = cornerNegHalf;
    *(f32 *)(recordBytes + 240) = cornerHalf;
    *(f32 *)(recordBytes + 244) = cornerPos;
    *(f32 *)(recordBytes + 256) = cornerNegHalf;
    *(f32 *)(recordBytes + 260) = cornerNegHalf;
    *(f32 *)(recordBytes + 272) = cornerNegHalf;
    *(f32 *)(recordBytes + 276) = cornerPos;
    *(f32 *)(recordBytes + 288) = cornerPos;
    *(f32 *)(recordBytes + 292) = cornerNegHalf;
    *(f32 *)(recordBytes + 304) = cornerPos;
    *(f32 *)(recordBytes + 308) = cornerPos;
    *(s32 *)(recordBytes + 32) = 0;
    reticle->actor = 0;
    reticle->headWordB = 0;
    reticle->tailWordA = 0;
    reticle->tailWordC = 0;
    reticle->tailWordD = 0;
    reticle->tailWordB = 0;
    reticle->resetWord = 0;
}

typedef struct EffectTailWords {
    s32 unk_00;
    s32 tailWordA;
    s32 tailWordC;
    s32 tailWordD;
} EffectTailWords;

typedef struct ReticleRecordVectorView {
    s32 headWordA;
    s32 headWordB;
    u8 unk_08[0x10 - 0x08];
    Vector4 vector;
    EffectTailWords tails;
    s32 tailWordB;
    s32 stateWord;
    u8 unk_38[0xE40 - 0x38];
} ReticleRecordVectorView;

/* Head bookkeeping of one reticle for the value (a head id): 0 clears its tails.tailWordA; a value that another
   active record already heads sets tails.tailWordD; otherwise the record takes it as headWordA, zeroes its vector and
   stateWord when the head changed, and sets tails.tailWordA. */
void x3_reticleSetActor(ReticleRecordVectorView *reticle, s32 value) {
    s32 recordIndex;
    s32 alreadyHeaded;
    f32 zeroValue;

    alreadyHeaded = 0;
    if (value == 0) {
        reticle->tails.tailWordA = 0;
        return;
    }
    reticle->tails.tailWordD = 0;
    for (recordIndex = 0; recordIndex < 8; recordIndex++) {
        if (((ReticleRecordVectorView *)&x3_gEffectPool)[recordIndex].tails.tailWordA != 0 &&
            x3_gEffectPool[recordIndex].actor == value) {
            alreadyHeaded = 1;
        }
    }
    if (alreadyHeaded != 0) {
        reticle->tails.tailWordD = 1;
        return;
    }
    reticle->headWordA = value;
    if (value != reticle->headWordB) {
        zeroValue = 0.0f;
        reticle->stateWord = 0;
        reticle->vector.w = zeroValue;
        reticle->vector.z = zeroValue;
        reticle->vector.y = zeroValue;
        reticle->vector.x = zeroValue;
    }
    reticle->tails.tailWordA = 1;
}

typedef struct ScreenPoint {
    s32 x;
    s32 y;
} ScreenPoint;

void x3_xglMatrixRotZ(Matrix4 destination, Matrix4 source, f32 angle);
void x3_xglVectorMulMat(Vector4 *destination, Matrix4 matrix, Vector4 *source);
void x3_njPlaneSetMatrix(NjPlane *plane, void *source);
void x3_targetPanelLayout(f32 x, f32 y);
void x3_targetPanelReset(void);

/* Per-tick update of one reticle (ReticleObject view): advances its counter (capped at 0x1E) and the
   fade clamp, re-reads the head camera view when refreshFlag is set, spins two 4x4 matrices by the pool angles
   sReticleSpinA / sReticleSpinB, moves the corner vectors and the plane cell offsets to the projected screen point,
   then sets the cell tints for mode 0..2 and calls targetPanelLayout when the record changed. */
void x3_reticleUpdate(ReticleObject *effect) {
    ScreenVector4 screenPoint;
    ScreenPoint screenCopy;
    Vector4 *viewVector;
    struct XglCamera *camera;
    Matrix4 *spinMatrixA;
    Matrix4 *spinMatrixB;
    u8 *effectBytes;
    u8 *startBytes;
    f32 *pairCursor;
    f32 *spinAVec0;
    f32 *spinAVec1;
    f32 *spinAVec2;
    f32 *spinAVec3;
    f32 *spinBVec0;
    f32 *spinBVec1;
    f32 *spinBVec2;
    f32 *spinBVec3;
    s32 blockIndex;
    s32 fadeLevel;

    effect->counter = effect->counter + 1;
    if (effect->counter >= 0x1F) {
        effect->counter = 0x1E;
    }
    fadeLevel = effect->counter * 8 - 0x78;
    if (fadeLevel < 0) {
        fadeLevel = 0;
    }
    if (fadeLevel >= 0x81) {
        fadeLevel = 0x80;
    }
    if (effect->prevHead != effect->curHead) {
        x3_targetPanelReset();
    }
    effect->changed = 0;
    if (effect->refreshFlag != 0) {
        if ((effect->curHead != 0 && effect->curHead == effect->prevHead) || effect->prevHead == 0) {
            if (*(s32 *)gTargetPanelCopyOnlyWord == 0) {
                x3_xenoActorJointPointTransform(effect->curHead, &effect->viewVector, 1);
            } else {
                x3_xenoActorJointPointTransform(effect->curHead, &effect->viewVector, 0);
            }
            effect->changed = 1;
        }
    }
    camera = ((struct XglCamera * (*)(void)) x3_xglStudioGetActiveCamera)();
    x3__CurMatrixSet(camera->volume[0].viewMatrix);
    x3__CurSetViewScaleTrans(&camera->screen.screenScale, &camera->screen.screenOffset);
    viewVector = &effect->viewVector;
    x3__CurRotTransPersClipScreen(&screenPoint, viewVector);

    effectBytes = (u8 *)effect;
    startBytes = (u8 *)effect;
    pairCursor = (f32 *)(effectBytes + 0xBF4);
    blockIndex = 3;
    do {
        pairCursor[-13] = pairCursor[51] = pairCursor[-749];
        pairCursor[-12] = pairCursor[52] = pairCursor[-748];
        pairCursor[-9] = pairCursor[55] = pairCursor[-745];
        pairCursor[-8] = pairCursor[56] = pairCursor[-744];
        pairCursor[-5] = pairCursor[59] = pairCursor[-741];
        pairCursor[-4] = pairCursor[60] = pairCursor[-740];
        pairCursor[-1] = pairCursor[63] = pairCursor[-737];
        pairCursor[0] = pairCursor[64] = pairCursor[-736];
        pairCursor += 16;
        blockIndex--;
    } while (blockIndex >= 0);

    spinMatrixA = (Matrix4 *)(effectBytes + 0xDC0);
    x3_xglMatrixUnit(*spinMatrixA);
    x3_xglMatrixRotZ(*spinMatrixA, *spinMatrixA, sReticleSpinA);
    spinMatrixB = (Matrix4 *)(effectBytes + 0xE00);
    x3_xglMatrixUnit(*spinMatrixB);
    x3_xglMatrixRotZ(*spinMatrixB, *spinMatrixB, sReticleSpinB);

    effectBytes = startBytes;
    spinBVec3 = (f32 *)(effectBytes + 0xCF0);
    spinBVec2 = (f32 *)(effectBytes + 0xCE0);
    spinBVec1 = (f32 *)(effectBytes + 0xCD0);
    spinBVec0 = (f32 *)(effectBytes + 0xCC0);
    spinAVec3 = (f32 *)(effectBytes + 0xBF0);
    spinAVec2 = (f32 *)(effectBytes + 0xBE0);
    spinAVec1 = (f32 *)(effectBytes + 0xBD0);
    spinAVec0 = (f32 *)(effectBytes + 0xBC0);
    blockIndex = 3;
    do {
        x3_xglVectorMulMat((Vector4 *)spinAVec0, (*(Matrix4 *)(effectBytes + 0xDC0)), (Vector4 *)spinAVec0);
        x3_xglVectorMulMat((Vector4 *)spinAVec1, (*(Matrix4 *)(effectBytes + 0xDC0)), (Vector4 *)spinAVec1);
        x3_xglVectorMulMat((Vector4 *)spinAVec2, (*(Matrix4 *)(effectBytes + 0xDC0)), (Vector4 *)spinAVec2);
        x3_xglVectorMulMat((Vector4 *)spinAVec3, (*(Matrix4 *)(effectBytes + 0xDC0)), (Vector4 *)spinAVec3);
        spinBVec3[-76] = spinBVec3[-76] + (f32)(screenPoint.x / 16 - 0x700);
        spinBVec3[-75] = spinBVec3[-75] + (f32)(screenPoint.y / 16 - 0x720);
        spinBVec3[-72] = spinBVec3[-72] + (f32)(screenPoint.x / 16 - 0x700);
        spinBVec3[-71] = spinBVec3[-71] + (f32)(screenPoint.y / 16 - 0x720);
        spinBVec3[-68] = spinBVec3[-68] + (f32)(screenPoint.x / 16 - 0x700);
        spinBVec3[-67] = spinBVec3[-67] + (f32)(screenPoint.y / 16 - 0x720);
        spinBVec3[-64] = spinBVec3[-64] + (f32)(screenPoint.x / 16 - 0x700);
        spinBVec3[-63] = spinBVec3[-63] + (f32)(screenPoint.y / 16 - 0x720);
        x3_xglVectorMulMat((Vector4 *)spinBVec0, (*(Matrix4 *)(effectBytes + 0xE00)), (Vector4 *)spinBVec0);
        x3_xglVectorMulMat((Vector4 *)spinBVec1, (*(Matrix4 *)(effectBytes + 0xE00)), (Vector4 *)spinBVec1);
        x3_xglVectorMulMat((Vector4 *)spinBVec2, (*(Matrix4 *)(effectBytes + 0xE00)), (Vector4 *)spinBVec2);
        x3_xglVectorMulMat((Vector4 *)spinBVec3, (*(Matrix4 *)(effectBytes + 0xE00)), (Vector4 *)spinBVec3);
        spinBVec3[-12] = spinBVec3[-12] + (f32)(screenPoint.x / 16 - 0x700);
        spinBVec3[-11] = spinBVec3[-11] + (f32)(screenPoint.y / 16 - 0x720);
        spinBVec3[-8] = spinBVec3[-8] + (f32)(screenPoint.x / 16 - 0x700);
        spinBVec3[-7] = spinBVec3[-7] + (f32)(screenPoint.y / 16 - 0x720);
        spinBVec3[-4] = spinBVec3[-4] + (f32)(screenPoint.x / 16 - 0x700);
        spinBVec3[-3] = spinBVec3[-3] + (f32)(screenPoint.y / 16 - 0x720);
        spinBVec3[0] = spinBVec3[0] + (f32)(screenPoint.x / 16 - 0x700);
        spinBVec3[1] = spinBVec3[1] + (f32)(screenPoint.y / 16 - 0x720);
        spinAVec0 += 16;
        spinAVec1 += 16;
        spinAVec2 += 16;
        spinAVec3 += 16;
        spinBVec0 += 16;
        spinBVec1 += 16;
        spinBVec2 += 16;
        spinBVec3 += 16;
        blockIndex--;
    } while (blockIndex >= 0);

    x3_njPlaneSetMatrix((NjPlane *)(effectBytes + 0x440), effectBytes + 0xBC0);
    x3_njPlaneSetMatrix((NjPlane *)(effectBytes + 0x500), effectBytes + 0xC00);
    x3_njPlaneSetMatrix((NjPlane *)(effectBytes + 0x5C0), effectBytes + 0xC40);
    x3_njPlaneSetMatrix((NjPlane *)(effectBytes + 0x680), effectBytes + 0xC80);
    x3_njPlaneSetMatrix((NjPlane *)(effectBytes + 0x740), effectBytes + 0xD00);
    x3_njPlaneSetMatrix((NjPlane *)(effectBytes + 0x800), effectBytes + 0xD40);

    x3_njPlaneSetOffset((NjPlane *)(effectBytes + 0x8C0), (f32)(screenPoint.x / 16 - 0x700) - 34.0f,
                     (f32)(screenPoint.y / 16 - 0x720) - 1.0f);
    x3_njPlaneSetOffset((NjPlane *)(effectBytes + 0x980), (f32)(screenPoint.x / 16 - 0x700) - 1.0f,
                     (f32)(screenPoint.y / 16 - 0x720) - 34.0f);
    x3_njPlaneSetOffset((NjPlane *)(effectBytes + 0xA40), (f32)(screenPoint.x / 16 - 0x700) - 6.0f,
                     (f32)(screenPoint.y / 16 - 0x720) - 1.0f);
    x3_njPlaneSetOffset((NjPlane *)(effectBytes + 0xB00), (f32)(screenPoint.x / 16 - 0x700) - 1.0f,
                     (f32)(screenPoint.y / 16 - 0x720) - 7.0f);
    x3_njPlaneSetOffset((NjPlane *)(effectBytes + 0x140), (f32)(screenPoint.x / 16 - 0x700) + effect->offsetX0,
                     (f32)(screenPoint.y / 16 - 0x720) + effect->offsetY0);
    x3_njPlaneSetOffset((NjPlane *)(effectBytes + 0x200), (f32)(screenPoint.x / 16 - 0x700) + effect->offsetX1,
                     (f32)(screenPoint.y / 16 - 0x720) + effect->offsetY1);
    x3_njPlaneSetOffset((NjPlane *)(effectBytes + 0x2C0), (f32)(screenPoint.x / 16 - 0x700) + effect->offsetX2,
                     (f32)(screenPoint.y / 16 - 0x720) + effect->offsetY2);
    x3_njPlaneSetOffset((NjPlane *)(effectBytes + 0x380), (f32)(screenPoint.x / 16 - 0x700) + effect->offsetX3,
                     (f32)(screenPoint.y / 16 - 0x720) + effect->offsetY3);

    switch (effect->mode) {
    case 1:
        x3_njPlaneSetTintWord((NjPlane *)(effectBytes + 0x140), 0x731FA3BF);
        x3_njPlaneSetTintWord((NjPlane *)(effectBytes + 0x200), 0x731FA3BF);
        x3_njPlaneSetTintWord((NjPlane *)(effectBytes + 0x2C0), 0x731FA3BF);
        x3_njPlaneSetTintWord((NjPlane *)(effectBytes + 0x380), 0x731FA3BF);
        x3_njPlaneSetTintWord((NjPlane *)(effectBytes + 0x440), 0x731FA3BF);
        x3_njPlaneSetTintWord((NjPlane *)(effectBytes + 0x500), 0x731FA3BF);
        x3_njPlaneSetTintWord((NjPlane *)(effectBytes + 0x5C0), 0x731FA3BF);
        x3_njPlaneSetTintWord((NjPlane *)(effectBytes + 0x680), 0x731FA3BF);
        x3_njPlaneSetTintWord((NjPlane *)(effectBytes + 0x740), (((long long)fadeLevel << 24) | 0x1FA3BF));
        x3_njPlaneSetTintWord((NjPlane *)(effectBytes + 0x800), (((long long)fadeLevel << 24) | 0x1FA3BF));
        x3_njPlaneSetTintWord((NjPlane *)(effectBytes + 0x8C0), 0x1A5FE3FF);
        x3_njPlaneSetTintWord((NjPlane *)(effectBytes + 0x980), 0x1A5FE3FF);
        x3_njPlaneSetTintWord((NjPlane *)(effectBytes + 0xA40), 0x335FE3FF);
        x3_njPlaneSetTintWord((NjPlane *)(effectBytes + 0xB00), 0x335FE3FF);
        break;
    case 2:
        x3_njPlaneSetTintWord((NjPlane *)(effectBytes + 0x140), 0x73BF401F);
        x3_njPlaneSetTintWord((NjPlane *)(effectBytes + 0x200), 0x73BF401F);
        x3_njPlaneSetTintWord((NjPlane *)(effectBytes + 0x2C0), 0x73BF401F);
        x3_njPlaneSetTintWord((NjPlane *)(effectBytes + 0x380), 0x73BF401F);
        x3_njPlaneSetTintWord((NjPlane *)(effectBytes + 0x440), 0x73BF401F);
        x3_njPlaneSetTintWord((NjPlane *)(effectBytes + 0x500), 0x73BF401F);
        x3_njPlaneSetTintWord((NjPlane *)(effectBytes + 0x5C0), 0x73BF401F);
        x3_njPlaneSetTintWord((NjPlane *)(effectBytes + 0x680), 0x73BF401F);
        x3_njPlaneSetTintWord((NjPlane *)(effectBytes + 0x740), (((long long)fadeLevel << 24) | 0xBF401F));
        x3_njPlaneSetTintWord((NjPlane *)(effectBytes + 0x800), (((long long)fadeLevel << 24) | 0xBF401F));
        x3_njPlaneSetTintWord((NjPlane *)(effectBytes + 0x8C0), 0x1AFF805F);
        x3_njPlaneSetTintWord((NjPlane *)(effectBytes + 0x980), 0x1AFF805F);
        x3_njPlaneSetTintWord((NjPlane *)(effectBytes + 0xA40), 0x33FF805F);
        x3_njPlaneSetTintWord((NjPlane *)(effectBytes + 0xB00), 0x33FF805F);
        break;
    case 0:
    default:
        x3_njPlaneSetTintWord((NjPlane *)(effectBytes + 0x140), 0x73A3BF1F);
        x3_njPlaneSetTintWord((NjPlane *)(effectBytes + 0x200), 0x73A3BF1F);
        x3_njPlaneSetTintWord((NjPlane *)(effectBytes + 0x2C0), 0x73A3BF1F);
        x3_njPlaneSetTintWord((NjPlane *)(effectBytes + 0x380), 0x73A3BF1F);
        x3_njPlaneSetTintWord((NjPlane *)(effectBytes + 0x440), 0x73A3BF1F);
        x3_njPlaneSetTintWord((NjPlane *)(effectBytes + 0x500), 0x73A3BF1F);
        x3_njPlaneSetTintWord((NjPlane *)(effectBytes + 0x5C0), 0x73A3BF1F);
        x3_njPlaneSetTintWord((NjPlane *)(effectBytes + 0x680), 0x73A3BF1F);
        x3_njPlaneSetTintWord((NjPlane *)(effectBytes + 0x740), (((long long)fadeLevel << 24) | 0xA3BF1F));
        x3_njPlaneSetTintWord((NjPlane *)(effectBytes + 0x800), (((long long)fadeLevel << 24) | 0xA3BF1F));
        x3_njPlaneSetTintWord((NjPlane *)(effectBytes + 0x8C0), 0x1AE3FF5F);
        x3_njPlaneSetTintWord((NjPlane *)(effectBytes + 0x980), 0x1AE3FF5F);
        x3_njPlaneSetTintWord((NjPlane *)(effectBytes + 0xA40), 0x33E3FF5F);
        x3_njPlaneSetTintWord((NjPlane *)(effectBytes + 0xB00), 0x33E3FF5F);
        break;
    }

    effect->projected = 1;
    effect->prevHead = effect->curHead;
    screenCopy.x = screenPoint.x;
    screenCopy.y = screenPoint.y;
    if (effect->refreshFlag != 0) {
        if (effect->curHead != 0 && effect->changed != 0) {
            x3_targetPanelLayout((f32)(screenPoint.x / 16 - 0x700), (f32)(screenPoint.y / 16 - 0x720));
        }
    }
}

s32 x3_njPlaneDrawFontCellQuad(u8 *cell, s32 kind, s32 flag);

/* Draws the 14 cells of a plane cell array: four glyphs (0x25), six font cell quads (0x26,
   0x27) and four GS record submissions. */
void x3_reticleDraw(PlaneCellArray *cells) {
    extern s32 x3_njPlaneSubmitGsRecords(u8 *);

    x3_njPlaneDrawGlyph(cells->cells[0], 0x25, 0);
    x3_njPlaneDrawGlyph(cells->cells[1], 0x25, 0);
    x3_njPlaneDrawGlyph(cells->cells[2], 0x25, 0);
    x3_njPlaneDrawGlyph(cells->cells[3], 0x25, 0);
    x3_njPlaneDrawFontCellQuad(cells->cells[4], 0x26, 0);
    x3_njPlaneDrawFontCellQuad(cells->cells[5], 0x26, 0);
    x3_njPlaneDrawFontCellQuad(cells->cells[6], 0x26, 0);
    x3_njPlaneDrawFontCellQuad(cells->cells[7], 0x26, 0);
    x3_njPlaneDrawFontCellQuad(cells->cells[8], 0x27, 0);
    x3_njPlaneDrawFontCellQuad(cells->cells[9], 0x27, 0);
    x3_njPlaneSubmitGsRecords(cells->cells[10]);
    x3_njPlaneSubmitGsRecords(cells->cells[11]);
    x3_njPlaneSubmitGsRecords(cells->cells[12]);
    x3_njPlaneSubmitGsRecords(cells->cells[13]);
}

typedef struct DamageMarkerA {
    XenoActor *actor; /* 0x00 */
    u8 unk_04[0x0C];
    AlignedVector4 position; /* 0x10 */
    f32 screenX;             /* 0x20 */
    f32 screenY;             /* 0x24 */
    f32 timer[3];            /* 0x28: per-channel fade level */
    s32 active;              /* 0x34 */
    s8 count[3];             /* 0x38: per-channel step count */
    s8 flags;                /* 0x3B: channel mask */
    u8 unk_3C[4];
} DamageMarkerA;

extern DamageMarkerA x3_gDamageMarkerTableA[5];

/* Registers an actor in the 5-slot damage marker table A gDamageMarkerTableA (DamageMarkerA): nothing when the actor is
   already there; otherwise the first inactive slot takes it when channelMask is non-zero: flags = channelMask, the
   joint point, and a 128 timer with count 0 for each channel bit (4 -> channel 0, 2 -> channel 1, 1 -> channel 2). */
void x3_damageMarkerARegisterActor(XenoActor *actor, s32 channelMask) {
    s32 slot;

    for (slot = 0; slot < 5; slot++) {
        if (x3_gDamageMarkerTableA[slot].actor == actor) {
            break;
        }
    }
    if (slot != 5) {
        return;
    }
    for (slot = 0; slot < 5; slot++) {
        if (x3_gDamageMarkerTableA[slot].active == 0 && channelMask > 0) {
            x3_gDamageMarkerTableA[slot].flags = channelMask;
            x3_gDamageMarkerTableA[slot].actor = actor;
            x3_xenoActorJointPointTransform(actor, &x3_gDamageMarkerTableA[slot].position, 0);
            if (x3_gDamageMarkerTableA[slot].flags & 4) {
                x3_gDamageMarkerTableA[slot].timer[0] = 128.0f;
                x3_gDamageMarkerTableA[slot].count[0] = 0;
            }
            if (x3_gDamageMarkerTableA[slot].flags & 2) {
                x3_gDamageMarkerTableA[slot].timer[1] = 128.0f;
                x3_gDamageMarkerTableA[slot].count[1] = 0;
            }
            if (x3_gDamageMarkerTableA[slot].flags & 1) {
                x3_gDamageMarkerTableA[slot].timer[2] = 128.0f;
                x3_gDamageMarkerTableA[slot].count[2] = 0;
            }
            x3_gDamageMarkerTableA[slot].active = 1;
            break;
        }
    }
}

/* Clears the 0x140-byte damage marker table A (gDamageMarkerTableA). */
void x3_damageMarkerAClear(void) {
    memset(x3_gDamageMarkerTableA, 0, 0x140);
}

/* Damage marker table A tick: an active slot whose channels all have timer 0 (lowestLiveChannel == 3) is cleared;
   otherwise the channels with a timer fade by 8 (count saturates at 0x7F) and the slot takes the projected screen point
   of its position. An inactive slot is cleared (memset 0x40). */
void x3_damageMarkerATick(void) {
    struct XglCamera *camera;
    ScreenVector4 screenPoint;
    ScreenPoint screenPixel;
    DamageMarkerA *damageMarkersA;
    f32 *screenWords;
    s32 lowestLiveChannel;
    s32 slotIndex;
    s32 channelIndex;

    damageMarkersA = x3_gDamageMarkerTableA;
    for (slotIndex = 0; slotIndex < 5; slotIndex++) {
        if (damageMarkersA[slotIndex].active != 0) {
            lowestLiveChannel = 3;
            for (channelIndex = 2; channelIndex >= 0; channelIndex--) {
                if (x3_gDamageMarkerTableA[slotIndex].timer[channelIndex] > 0.0f) {
                    lowestLiveChannel = channelIndex;
                }
            }
            if (lowestLiveChannel == 3) {
                memset(&x3_gDamageMarkerTableA[slotIndex], 0, 0x40);
            } else {
                for (channelIndex = 2; channelIndex >= 0; channelIndex--) {
                    if (x3_gDamageMarkerTableA[slotIndex].timer[channelIndex] != 0.0f) {
                        if (x3_gDamageMarkerTableA[slotIndex].count[channelIndex] >= 4) {
                            x3_gDamageMarkerTableA[slotIndex].timer[channelIndex] =
                                x3_gDamageMarkerTableA[slotIndex].timer[channelIndex] - 8.0f;
                        }
                        x3_gDamageMarkerTableA[slotIndex].count[channelIndex]++;
                        if (x3_gDamageMarkerTableA[slotIndex].count[channelIndex] >= 0x7F) {
                            x3_gDamageMarkerTableA[slotIndex].count[channelIndex] = 0x7F;
                        }
                        if (x3_gDamageMarkerTableA[slotIndex].timer[channelIndex] < 0.0f) {
                            x3_gDamageMarkerTableA[slotIndex].timer[channelIndex] = 0.0f;
                        }
                        if (x3_gDamageMarkerTableA[slotIndex].count[channelIndex] < 8) {
                            break;
                        }
                    }
                }
                camera = ((struct XglCamera * (*)(void)) x3_xglStudioGetActiveCamera)();
                x3__CurMatrixSet(&camera->volume[0].viewMatrix);
                x3__CurSetViewScaleTrans(&camera->screen.screenScale, &camera->screen.screenOffset);
                if (x3__CurRotTransPersClipScreen(&screenPoint, &x3_gDamageMarkerTableA[slotIndex].position) != 0) {
                    return;
                }
                screenWords = &damageMarkersA[slotIndex].screenY;
                screenPixel.x = screenPoint.x / 16 - 0x700;
                screenPixel.y = screenPoint.y / 16 - 0x720;
                screenWords[-1] = (f32)screenPixel.x;
                screenWords[0] = (f32)(screenPixel.y - 16) - 1.0f;
            }
        } else {
            memset(&x3_gDamageMarkerTableA[slotIndex], 0, 0x40);
        }
    }
}

typedef struct MarkerText {
    s32 x;        /* +0x00 */
    s32 y;        /* +0x04 */
    s32 z;        /* +0x08 */
    s32 priority; /* +0x0C */
    u8 unk_10[0x20 - 0x10];
    f32 value; /* +0x20 */
    s32 kind;  /* +0x24 */
} MarkerText;

void x3_hudLabelDraw(MarkerText text);

/* Damage marker texts of table A: for each active slot, one hudLabelDraw call per channel bit whose count is non-zero
   (4 -> channel 0, kind 6; 2 -> channel 1, kind 4; 1 -> channel 2, kind 3), at (markerX, markerY - count * 2 - 16),
   priority 18, value = the channel timer. */
void x3_damageMarkerATexts(void) {
    MarkerText text;
    s32 slotIndex;
    s32 markerX;
    s32 markerY;

    for (slotIndex = 0; slotIndex < 5; slotIndex++) {
        if (x3_gDamageMarkerTableA[slotIndex].active != 0) {
            markerX = x3_gDamageMarkerTableA[slotIndex].screenX;
            markerY = x3_gDamageMarkerTableA[slotIndex].screenY;
            if ((x3_gDamageMarkerTableA[slotIndex].flags & 4) && x3_gDamageMarkerTableA[slotIndex].count[0] != 0) {
                text.x = markerX;
                text.y = markerY - x3_gDamageMarkerTableA[slotIndex].count[0] * 2 - 16;
                text.z = 0;
                text.priority = 18;
                text.value = x3_gDamageMarkerTableA[slotIndex].timer[0];
                text.kind = 6;
                x3_hudLabelDraw(text);
            }
            if ((x3_gDamageMarkerTableA[slotIndex].flags & 2) && x3_gDamageMarkerTableA[slotIndex].count[1] != 0) {
                text.x = markerX;
                text.y = markerY - x3_gDamageMarkerTableA[slotIndex].count[1] * 2 - 16;
                text.z = 0;
                text.priority = 18;
                text.value = x3_gDamageMarkerTableA[slotIndex].timer[1];
                text.kind = 4;
                x3_hudLabelDraw(text);
            }
            if ((x3_gDamageMarkerTableA[slotIndex].flags & 1) && x3_gDamageMarkerTableA[slotIndex].count[2] != 0) {
                text.x = markerX;
                text.y = markerY - x3_gDamageMarkerTableA[slotIndex].count[2] * 2 - 16;
                text.z = 0;
                text.priority = 18;
                text.value = x3_gDamageMarkerTableA[slotIndex].timer[2];
                text.kind = 3;
                x3_hudLabelDraw(text);
            }
        }
    }
}

typedef struct DamageMarkerB {
    s32 actor; /* +0x00 */
    u8 unk_04[0x10 - 0x04];
    AlignedVector4 position; /* +0x10: filled by XenoActorMulVector */
    f32 screenX;             /* +0x20 */
    f32 screenY;             /* +0x24 */
    f32 timer[3];            /* +0x28 */
    union {
        f32 timer3;
        s32 active; /* non-zero while the slot is in use */
    } last;         /* +0x34 */
    s8 count[3];    /* +0x38 */
    s8 flags;       /* +0x3B */
} DamageMarkerB;

extern DamageMarkerB x3_gDamageMarkerSetB[5];
extern s32 x3_XenoActorMulVector(s32 actor, s32 value, void *out, s32 count);

/* Registers an actor in damage marker table B (gDamageMarkerSetB) (DamageMarkerB) unless it is there: the first free
   slot takes it, flags = channelMask and the joint point (XenoActorMulVector). Bit 2 sets last.timer3 = 128 and clears
   flags, bit 4 / 8 / 0x10 restart channel 2 / 1 / 0 (timer 128, count 0). Then last.active = 1. */
void x3_damageMarkerBRegisterActor(s32 actor, s32 channelMask) {
    s32 slotIndex;

    for (slotIndex = 0; slotIndex < 5; slotIndex++) {
        if (x3_gDamageMarkerSetB[slotIndex].actor == actor) {
            break;
        }
    }
    if (slotIndex == 5) {
        for (slotIndex = 0; slotIndex < 5; slotIndex++) {
            if (x3_gDamageMarkerSetB[slotIndex].last.active == 0) {
                x3_gDamageMarkerSetB[slotIndex].flags = channelMask;
                x3_gDamageMarkerSetB[slotIndex].actor = actor;
                x3_XenoActorMulVector(actor, 2, &x3_gDamageMarkerSetB[slotIndex].position, 1);
                if (x3_gDamageMarkerSetB[slotIndex].flags & 2) {
                    x3_gDamageMarkerSetB[slotIndex].last.timer3 = 128.0f;
                    x3_gDamageMarkerSetB[slotIndex].flags = 0;
                }
                if (x3_gDamageMarkerSetB[slotIndex].flags & 4) {
                    x3_gDamageMarkerSetB[slotIndex].timer[2] = 128.0f;
                    x3_gDamageMarkerSetB[slotIndex].count[2] = 0;
                }
                if (x3_gDamageMarkerSetB[slotIndex].flags & 8) {
                    x3_gDamageMarkerSetB[slotIndex].timer[1] = 128.0f;
                    x3_gDamageMarkerSetB[slotIndex].count[1] = 0;
                }
                if (x3_gDamageMarkerSetB[slotIndex].flags & 0x10) {
                    x3_gDamageMarkerSetB[slotIndex].timer[0] = 128.0f;
                    x3_gDamageMarkerSetB[slotIndex].count[0] = 0;
                }
                x3_gDamageMarkerSetB[slotIndex].last.active = 1;
                break;
            }
        }
    }
}

/* Clears the 0x140-byte damage marker table B (gDamageMarkerSetB). */
void x3_damageMarkerBClear(void) {
    memset(x3_gDamageMarkerSetB, 0, 0x140);
}

typedef struct MarkerPoint {
    s32 x;
    s32 y;
} MarkerPoint;

/* Damage marker table B tick over gDamageMarkerSetB: an active slot with no live timer (firstLiveChannel == 4) clears
   itself and ends the pass; otherwise its timers fade like damageMarkerATick and it takes the projected point (screenX,
   screenY - 1). An inactive slot is cleared. kept: the memset addresses are the scaled slot index. */
void x3_damageMarkerBTick(void) {
    ScreenVector4 screenPoint;
    MarkerPoint screenPixel;
    XglCamera *camera;
    DamageMarkerB *damageMarkersB = x3_gDamageMarkerSetB;
    f32 *timerCursor;
    f32 *timerWord;
    DamageMarkerB *slot;
    f32 *screenYField;
    s8 *countCursor;
    s32 slotIndex;
    s32 channelIndex;
    s32 firstLiveChannel;
    s32 slotWordBase;

    for (slotIndex = 0, slotWordBase = 0; slotIndex < 5; slotIndex++, slotWordBase += 16) {
        if (x3_gDamageMarkerSetB[slotIndex].last.active != 0) {
            timerWord = (f32 *)&x3_gDamageMarkerSetB[slotIndex];
            timerWord += 13;
            firstLiveChannel = 4;
            for (channelIndex = 3; channelIndex >= 0; channelIndex--, timerWord--) {
                if (*timerWord > 0.0f) {
                    firstLiveChannel = channelIndex;
                }
            }
            if (firstLiveChannel == 4) {
                memset((void *)(slotIndex * sizeof(DamageMarkerB) + (u32)damageMarkersB), 0, 0x40);
                return;
            }
            timerWord = (f32 *)x3_gDamageMarkerSetB + slotWordBase;
            slot = &x3_gDamageMarkerSetB[slotIndex];
            countCursor = (s8 *)slot + 59;
            timerCursor = timerWord + 13;
            for (channelIndex = 3; channelIndex >= 0; channelIndex--, countCursor--, timerCursor--) {
                if (*timerCursor == 0.0f) {
                    continue;
                }
                if (*countCursor >= 4) {
                    *timerCursor -= 8.0f;
                }
                *countCursor += 1;
                if (*countCursor >= 127) {
                    *countCursor = 127;
                }
                if (*timerCursor < 0.0f) {
                    *timerCursor = 0.0f;
                }
                if (*countCursor < 8) {
                    break;
                }
            }
            camera = ((struct XglCamera * (*)(void)) x3_xglStudioGetActiveCamera)();
            x3__CurMatrixSet(&camera->volume[0].viewMatrix);
            x3__CurSetViewScaleTrans(&camera->screen.screenScale, &camera->screen.screenOffset);
            if (x3__CurRotTransPersClipScreen(&screenPoint, &x3_gDamageMarkerSetB[slotIndex].position) != 0) {
                return;
            }
            screenPixel.x = screenPoint.x / 16 - 1792;
            screenPixel.y = screenPoint.y / 16 - 1824;
            x3_gDamageMarkerSetB[slotIndex].screenX = screenPixel.x;
            screenYField = &x3_gDamageMarkerSetB[slotIndex].screenY;
            *screenYField = screenPixel.y - 1.0f;
        } else {
            memset((void *)(slotIndex * sizeof(DamageMarkerB) + (u32)damageMarkersB), 0, 0x40);
        }
    }
}

/* Damage marker texts of table B (gDamageMarkerSetB): for each active slot, one hudLabelDraw call per channel bit, at
   (markerX, markerY - n * 2 - 16) with priority 18: bit 2 uses last.timer3 and kind 12 (n = flags), bit 4 channel 2
   (kind 13), bit 8 channel 1 (kind 14), bit 0x10 channel 0 (kind 15). */
void x3_damageMarkerBTexts(void) {
    MarkerText text;
    DamageMarkerB *slot;
    s32 slotIndex;
    s32 markerX;
    s32 markerY;

    for (slotIndex = 0; slotIndex < 5; slotIndex++) {
        if (x3_gDamageMarkerSetB[slotIndex].last.active != 0) {
            slot = &x3_gDamageMarkerSetB[slotIndex];
            markerX = slot->screenX;
            markerY = slot->screenY;
            if ((x3_gDamageMarkerSetB[slotIndex].flags & 2) && x3_gDamageMarkerSetB[slotIndex].flags != 0) {
                text.x = markerX;
                text.y = markerY - x3_gDamageMarkerSetB[slotIndex].flags * 2 - 16;
                text.z = 0;
                text.priority = 18;
                text.value = x3_gDamageMarkerSetB[slotIndex].last.timer3;
                text.kind = 12;
                x3_hudLabelDraw(text);
            }
            if ((x3_gDamageMarkerSetB[slotIndex].flags & 4) && x3_gDamageMarkerSetB[slotIndex].count[2] != 0) {
                text.x = markerX;
                text.y = markerY - x3_gDamageMarkerSetB[slotIndex].count[2] * 2 - 16;
                text.z = 0;
                text.priority = 18;
                text.value = x3_gDamageMarkerSetB[slotIndex].timer[2];
                text.kind = 13;
                x3_hudLabelDraw(text);
            }
            if ((x3_gDamageMarkerSetB[slotIndex].flags & 8) && x3_gDamageMarkerSetB[slotIndex].count[1] != 0) {
                text.x = markerX;
                text.y = markerY - x3_gDamageMarkerSetB[slotIndex].count[1] * 2 - 16;
                text.z = 0;
                text.priority = 18;
                text.value = x3_gDamageMarkerSetB[slotIndex].timer[1];
                text.kind = 14;
                x3_hudLabelDraw(text);
            }
            if ((x3_gDamageMarkerSetB[slotIndex].flags & 0x10) && x3_gDamageMarkerSetB[slotIndex].count[0] != 0) {
                text.x = markerX;
                text.y = markerY - x3_gDamageMarkerSetB[slotIndex].count[0] * 2 - 16;
                text.z = 0;
                text.priority = 18;
                text.value = x3_gDamageMarkerSetB[slotIndex].timer[0];
                text.kind = 15;
                x3_hudLabelDraw(text);
            }
        }
    }
}

typedef struct ScreenProbe {
    u8 unk_00[0x20];
    Vector4 position;
} ScreenProbe;

/* Projects probe->position through the active camera: returns 1 when the point is not clipped and lies in the 512x448
 * window, 0 otherwise. */
s32 x3_screenProbeIsOnScreen(ScreenProbe *probe) {
    XglCamera *camera;
    ScreenVector4 screen;
    ScreenPoint pt;
    s32 isOnScreen;

    camera = x3_xglStudioGetActiveCamera();
    x3__CurMatrixSet(&camera->volume[0].viewMatrix);
    x3__CurSetViewScaleTrans(&camera->screen.screenScale, &camera->screen.screenOffset);
    if (x3__CurRotTransPersClipScreen(&screen, &probe->position) != 0) {
        return 0;
    }
    pt.x = screen.x / 16 - 0x700;
    pt.y = screen.y / 16 - 0x720;
    isOnScreen = pt.x <= 512;
    if (pt.x < 0) {
        isOnScreen = 0;
    }
    if (pt.y < 0) {
        isOnScreen = 0;
    } else if (pt.y > 448) {
        isOnScreen = 0;
    }
    return isOnScreen;
}

s32 x3_gJointPointY = 0;

s32 x3_gSceneStatePrevWord = 0;

s32 x3_gSelectedPanelIndex[1] = {4};

const char x3_gSceneModeNamePhase[8] = "PHASE";

const char x3_gSceneModeNameNormal[8] = "NORMAL";

const char x3_gSceneModeNameBoost[8] = "BOOST";

const char x3_gSceneDebugFormatMode[16] = "\x0d"
                                       "\x00"
                                       "%s,%02d";

const char x3_gSceneDebugFormatCounters[40] = "\x0d"
                                           "\x00"
                                           "c:%02d,v:%02d, o:%02d, o2:%02d";

const char x3_gSceneDebugFormatRow[24] = "\x0d"
                                      "\x00"
                                      "X:[%02d]:%d,%d";

extern s32 x3_gMrPackStateBlock[12];

/* .bss/.sbss, autobss: the uninitialized data of this file, in address order. */
static s32 gSelectedPanelChanged;
