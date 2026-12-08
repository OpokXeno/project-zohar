#include "common.h"

#include "shared.h"
#include "quadword.h"
#include "main/gameLoop.h"
#include "main/xenoActor.h"
#include "main/rg_dispmodel.h"
#include "main/xgl_pad.h"
#include "main/interactTargets.h"
typedef int s32;

/* Port: the display-model records are the RgDispModel of main/rg_dispmodel.h, the actor a XenoActor pointer and the
 * loop flags those of GameLoopBlock, not views at fixed offsets. */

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

extern const s32 x3_gCrateEffectNumberTable[];

/* Returns entry entryNumber of gCrateEffectNumberTable, the effect numbers of the crates (no range check). */
s32 x3_crateEffectNumberGet(s32 entryNumber) {
    return x3_gCrateEffectNumberTable[entryNumber];
}


/* Returns the actor of the unit with the key through RgDispModelFindByKey, or 0 when there is none. The original
 * passed the key on in the register of its own first argument, so the function takes it as its argument here. */
XenoActor *x3_rgDispModelGetActorId(s32 key) {
    RgDispModel *dispModel;
    XenoActor *actorId;

    dispModel = x3_RgDispModelFindByKey(key);
    actorId = 0;
    if (dispModel != 0) {
        actorId = dispModel->actor;
    }
    return actorId;
}

/* Sets flag 0x04000000 of the unit with the key and stores auxVector in its vectorB0 (the point where the balloon of a
 * person the talk system may choose is anchored), or clears the flag when auxVector is 0. */
s32 x3_rgDispModelSetBalloonAnchor(s32 key, AlignedVector4 *auxVector) {
    RgDispModel *model;

    model = x3_RgDispModelFindByKey(key);
    if (model == 0) {
        return 0;
    }
    if (auxVector == 0) {
        model->modelFlags &= ~0x04000000;
    } else {
        model->modelFlags |= 0x04000000;
        QuadwordCopy(&model->vectorB0, auxVector);
    }
    return 1;
}

/* Returns the key of the chosen talk partner: the low 24 bits of the entry of the target at +0x210 (it needs bit
 * 0x20000000 and must be in the examine list), or -1 when there is none or while loop flag 0x20 and bit 2 of the movie
 * auto-select flags are set. */
s32 x3_rgDispModelTalkPartnerKey(void) {
    u16 autoSelectFlags;
    RgDispModel *model;
    InteractCandidate *matchedEntry;

    autoSelectFlags = x3_padGetPortData(0)->held;
    model = x3_RgDispModelFindByKey(0);
    if (model == 0) {
        return -1;
    }
    if ((GAME_LOOP_BLOCK->loopFlags & 0x20) != 0 && (autoSelectFlags & 0x2) != 0) {
        return -1;
    }
    if ((model->talkEntry & 0x20000000) == 0) {
        return -1;
    }
    matchedEntry = x3_interactTargetFind(model->talkEntry, 0);
    if (matchedEntry == 0) {
        return -1;
    }
    return matchedEntry->slotEventKind & 0x00FFFFFF;
}

extern f32 x3_MMathCalcDir(const AlignedVector4 *fromPoint, const AlignedVector4 *toPoint);

/* Sets loop flag 0x800, turns the player toward the unit with targetKey and starts the 300-frame countdown at +0x214,
 * or only clears loop flag 0x800 when isEnabled is 0. */
void x3_rgDispModelSetTurnToward(s32 isEnabled, s32 targetKey) {
    RgDispModel *sourceModel;
    RgDispModel *targetModel;
    s32 *turnFramesLeft;

    sourceModel = x3_RgDispModelFindByKey(0);
    if (isEnabled != 0) {
        GAME_LOOP_BLOCK->loopFlags |= 0x800;
        if (sourceModel != 0) {
            turnFramesLeft = &sourceModel->turnFramesLeft;
            targetModel = x3_RgDispModelFindByKey(targetKey);
            if (targetModel != 0) {
                sourceModel->actor->rotation.y =
                    x3_MMathCalcDir(&sourceModel->position, &targetModel->position);
            }
            *turnFramesLeft = 300;
        }
    } else {
        GAME_LOOP_BLOCK->loopFlags &= ~0x800;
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
