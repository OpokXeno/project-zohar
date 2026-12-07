#include "common.h"

#include "shared.h"
#include "quadword.h"
#include "main/sefEffectRuntime.h"
#include "main/xenoActor.h"
typedef int s32;

typedef struct KeyedWordEntry {
    s32 key;
    s32 keyedValue;
} KeyedWordEntry;

extern KeyedWordEntry x3_gKeyedWordTablePrimary[];
extern KeyedWordEntry x3_gKeyedWordTableSecondary[];

/* Looks searchKey up in one of the two key/value tables (a tableSelector of 3 picks the primary table, anything else
 * the secondary); returns its value or 0. Called by playerActionEffectStart with the character id. */
s32 x3_trapShotTableFind(s32 searchKey, s32 tableSelector) {
    KeyedWordEntry *keyedEntry;

    if (tableSelector == 3) {
        keyedEntry = x3_gKeyedWordTablePrimary;
    } else {
        keyedEntry = x3_gKeyedWordTableSecondary;
    }
    while (keyedEntry->key >= 0) {
        if (keyedEntry->key == searchKey) {
            return keyedEntry->keyedValue;
        }
        keyedEntry++;
    }
    return 0;
}

extern s32 x3_gCrateEffectNumberTable[];

/* Returns entry entryNumber of gCrateEffectNumberTable, the effect numbers of the crates (no range check). */
s32 x3_crateEffectNumberGet(s32 entryNumber) {
    return x3_gCrateEffectNumberTable[entryNumber];
}

/* The block at +0x150 of a display-model record; storedValue is its slot +0x210 (+0xC0 here). */
typedef struct RgDispModelTail {
    unsigned char unmodeled_00[0xC0];
    s32 storedValue;     /* +0xC0 (slot +0x210) */
    s32 countdownFrames; /* +0xC4 (slot +0x214): set to 300 by rgDispModelSetTurnToward */
} RgDispModelTail;

/* One display-model record as this TU reads it (the fields of its three views merged; include/main/pickupHandlers.h
   publishes another view of the same slot, kept apart: its field types differ). */
typedef struct RgDispModelRecord {
    s32 modelFlags; /* +0x00 */
    unsigned char unmodeled_04[0x24 - 0x04];
    s32 actorId; /* +0x24 */
    unsigned char unmodeled_28[0x40 - 0x28];
    AlignedVector4 position; /* +0x40 */
    unsigned char unmodeled_50[0xB0 - 0x50];
    AlignedVector4 vectorB0; /* +0xB0 */
    unsigned char unmodeled_C0[0x150 - 0xC0];
    RgDispModelTail tailBlock; /* +0x150 */
} RgDispModelRecord;

RgDispModelRecord *x3_RgDispModelFindByKey();

/* Returns the actor of the player unit (key 0) through RgDispModelFindByKey, or 0 when there is none. */
s32 x3_rgDispModelGetActorId(void) {
    RgDispModelRecord *dispModel;
    s32 actorId;

    dispModel = x3_RgDispModelFindByKey();
    actorId = 0;
    if (dispModel != 0) {
        actorId = dispModel->actorId;
    }
    return actorId;
}

/* Copies one 16-byte vector with an lq/sq pair through $8 (the copy keeps the aligned load and store). */
static inline void CopyVectorMem(AlignedVector4 *dstVector, const AlignedVector4 *srcVector) {
    __asm__ __volatile__("lq $8, 0(%5)\n\tsq $8, 0(%4)"
                         : "=m"(dstVector->x), "=m"(dstVector->y), "=m"(dstVector->z), "=m"(dstVector->w)
                         : "r"(dstVector), "r"(srcVector), "m"(srcVector->x), "m"(srcVector->y), "m"(srcVector->z),
                           "m"(srcVector->w)
                         : "$8");
}

/* Sets flag 0x04000000 of the unit with the key and stores auxVector in its vectorB0 (the point where the balloon of a
 * person the talk system may choose is anchored), or clears the flag when auxVector is 0. */
s32 x3_rgDispModelSetBalloonAnchor(s32 key, AlignedVector4 *auxVector) {
    RgDispModelRecord *model;

    model = x3_RgDispModelFindByKey(key);
    if (model == 0) {
        return 0;
    }
    if (auxVector == 0) {
        model->modelFlags &= ~0x04000000;
    } else {
        model->modelFlags |= 0x04000000;
        CopyVectorMem(&model->vectorB0, auxVector);
    }
    return 1;
}

extern u16 gPad0HeldButtons[];
s32 *x3_interactTargetFind(s32 key, s32 mode);

/* Returns the key of the chosen talk partner: the low 24 bits of the entry of the target at +0x210 (it needs bit
 * 0x20000000 and must be in the examine list), or -1 when there is none or while loop flag 0x20 and bit 2 of the movie
 * auto-select flags are set. */
s32 x3_rgDispModelTalkPartnerKey(void) {
    u16 autoSelectFlags;
    RgDispModelRecord *model;
    s32 *matchedEntry;

    autoSelectFlags = gPad0HeldButtons[0];
    model = x3_RgDispModelFindByKey(0);
    if (model == 0) {
        return -1;
    }
    if ((x3_gGameLoopRuntimeStorage.flags & 0x20) != 0 && (autoSelectFlags & 0x2) != 0) {
        return -1;
    }
    if ((model->tailBlock.storedValue & 0x20000000) == 0) {
        return -1;
    }
    matchedEntry = x3_interactTargetFind(model->tailBlock.storedValue, 0);
    if (matchedEntry == 0) {
        return -1;
    }
    return *matchedEntry & 0x00FFFFFF;
}

extern f32 x3_MMathCalcDir(const Vector4 *fromPoint, const Vector4 *toPoint);

/* Sets loop flag 0x800, turns the player toward the unit with targetKey and starts the 300-frame countdown at +0x214,
 * or only clears loop flag 0x800 when isEnabled is 0. */
void x3_rgDispModelSetTurnToward(s32 isEnabled, s32 targetKey) {
    RgDispModelRecord *sourceModel;
    RgDispModelRecord *targetModel;
    RgDispModelTail *tail;

    sourceModel = x3_RgDispModelFindByKey(0);
    if (isEnabled != 0) {
        x3_gGameLoopRuntimeStorage.flags |= 0x800;
        if (sourceModel != 0) {
            tail = &sourceModel->tailBlock;
            targetModel = x3_RgDispModelFindByKey(targetKey);
            if (targetModel != 0) {
                ((XenoActor *)sourceModel->actorId)->rotation.y =
                    x3_MMathCalcDir(&sourceModel->position, &targetModel->position);
            }
            tail->countdownFrames = 300;
        }
    } else {
        x3_gGameLoopRuntimeStorage.flags &= ~0x800;
    }
}

KeyedWordEntry x3_gKeyedWordTablePrimary[12] = {
    {1, 0x10140001}, {2, 0x10145001},  {3, 0x10144001},  {4, 0x10141001},  {5, 0x10142001},  {6, 0x10146001},
    {7, 0x10143001}, {13, 0x1014D001}, {14, 0x1014B001}, {15, 0x1014A001}, {16, 0x1014C001}, {-1, 0x00000000},
};

KeyedWordEntry x3_gKeyedWordTableSecondary[12] = {
    {1, 0x10140002}, {2, 0x10145002},  {3, 0x10144002},  {4, 0x10141002},  {5, 0x10142002},  {6, 0x10146002},
    {7, 0x10143002}, {13, 0x1014D002}, {14, 0x1014B002}, {15, 0x1014A002}, {16, 0x1014C002}, {-1, 0x00000000},
};
