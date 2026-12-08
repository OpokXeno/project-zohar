#include "common.h"

#include "shared.h"
#include "main/TiMotionSolver.h"
#include "main/TiMRPackage.h"
#include "main/xenoActor.h"
typedef int s32;

/* Port: the functions take the actor as a XenoActor pointer, not as an int, and reach its hierarchy (rsrc slot
 * XAct_Rsrc_XHR), its motion package (motionPack) and its xst entry by member, not by byte offset. The parts
 * functions of src/main/TiPartsAnim.c receive the part id, the package and the value as real arguments: the original
 * left the part id and the value in the registers of its caller. */

/* The start of a hierarchy file (.xhr): partsKindId, its joint count (30 for the human skeleton), is compared against
 * 0x1E by xrgObjectHasHumanSkeleton. File data, no pointers. */
typedef struct XrgPartsEntry {
    unsigned char unk_00[0x10];
    s32 partsKindId;
} XrgPartsEntry;

void x3_XrgPartsSetFlags(s32 partId, TiMRPackage *pack, s32 bitsToSet);
void x3_XrgPartsClearFlags(s32 partId, TiMRPackage *pack, s32 bitsToClear);
void x3_XrgPartsResetFlags(s32 partId, TiMRPackage *pack);
void x3_XrgPartsSetTime(s32 partId, TiMRPackage *pack, f32 newTime);
void x3_XrgPartsSetWeight(s32 partId, TiMRPackage *pack, f32 newWeight);

/* Sets the flags bitsToSet of part partId of the motion package of the object. */
void x3_xrgObjectSetPartsFlags(XenoActor *self, s32 partId, s32 bitsToSet) {
    x3_XrgPartsSetFlags(partId, (TiMRPackage *)&self->motionPack, bitsToSet);
}

/* Clears the flags bitsToClear of part partId of the motion package of the object. */
void x3_xrgObjectClearPartsFlags(XenoActor *self, s32 partId, s32 bitsToClear) {
    x3_XrgPartsClearFlags(partId, (TiMRPackage *)&self->motionPack, bitsToClear);
}

/* Resets the flags of part partId of the motion package of the object. */
void x3_xrgObjectResetPartsFlags(XenoActor *self, s32 partId) {
    x3_XrgPartsResetFlags(partId, (TiMRPackage *)&self->motionPack);
}

/* Sets the time of part partId of the motion package of the object. */
void x3_xrgObjectSetPartsTime(XenoActor *self, s32 partId, f32 partsTime) {
    x3_XrgPartsSetTime(partId, (TiMRPackage *)&self->motionPack, partsTime);
}

/* Sets the weight of part partId of the motion package of the object. */
void x3_xrgObjectSetPartsWeight(XenoActor *self, s32 partId, f32 partsWeight) {
    x3_XrgPartsSetWeight(partId, (TiMRPackage *)&self->motionPack, partsWeight);
}

/* Returns 1 when the actor has a hierarchy and its partsKindId is 0x1E, else 0. */
s32 x3_xrgObjectHasHumanSkeleton(XenoActor *self) {
    s32 matchesPartsKind;
    XrgPartsEntry *partsDef;

    matchesPartsKind = 0;
    if (self != 0) {
        partsDef = (XrgPartsEntry *)self->rsrc[XAct_Rsrc_XHR];
        if (partsDef != 0) {
            matchesPartsKind = partsDef->partsKindId == 0x1E;
        }
    }
    return matchesPartsKind;
}

typedef struct XrgPartsModel {
    unsigned char unmodeled_00[0x24];
    s32 partsDataOffset; /* +0x24: the cursor is the model plus this offset */
    s32 partsEnabled;    /* +0x28: nothing is evaluated while 0 */
    unsigned char unmodeled_2c[0x34 - 0x2C];
    s32 partsSelector; /* +0x34: nonzero selects the 15-entry block */
} XrgPartsModel;       /* file data of the xst entry, no pointers */

/* Applies the visual curves of the object animation record to the actor: a 6-value block when partsSelector is 0, else
   a 15-value block, read through tiMotionReadAnimatedValues at the actor's xst entry index. They set drawFlags, alpha,
   shadowKind, the shadow strength (+0xA0) and the sort offset (+0xFC). */
void x3_xenoActorApplyXstVisuals(XenoActor *self) {
    XrgPartsModel *model;
    f32 sixEntryBlock[6];
    u8 *sixEntryCursor;
    f32 fifteenEntryBlock[15];
    u8 *fifteenEntryCursor;

    model = (XrgPartsModel *)self->xstEntry;
    if (model == 0) {
        return;
    }
    if (model->partsEnabled == 0) {
        return;
    }
    if (model->partsSelector == 0) {
        sixEntryCursor = (u8 *)model + model->partsDataOffset;
        x3_tiMotionReadAnimatedValues(sixEntryBlock, &sixEntryCursor, self->xstEntryIndex, 6);
        self->alpha = sixEntryBlock[0];
        if (sixEntryBlock[0] < 0.999f) {
            self->drawFlags |= 0x10000;
        } else {
            self->drawFlags &= ~0x10000;
        }
        if (0.99999f < sixEntryBlock[1]) {
            self->drawFlags |= 0x1000;
        } else {
            self->drawFlags &= ~0x1000;
        }
        self->unmodeled_0fc = 0.0f;
        self->shadowKind = (s16)(int)(sixEntryBlock[3]);
        if (self->shadowKind < 0) {
            self->shadowKind = 1;
        }
        self->unmodeled_0a0 = sixEntryBlock[4];
        return;
    }
    fifteenEntryCursor = (u8 *)model + model->partsDataOffset;
    x3_tiMotionReadAnimatedValues(fifteenEntryBlock, &fifteenEntryCursor, self->xstEntryIndex, 15);
    self->alpha = fifteenEntryBlock[0];
    if (fifteenEntryBlock[0] < 0.999f) {
        self->drawFlags |= 0x10000;
    } else {
        self->drawFlags &= ~0x10000;
    }
    if (0.99999f < fifteenEntryBlock[1]) {
        self->drawFlags |= 0x1000;
    } else {
        self->drawFlags &= ~0x1000;
    }
    if (0.99999f < fifteenEntryBlock[6]) {
        self->drawFlags |= 0x2000;
    } else {
        self->drawFlags &= ~0x2000;
    }
    self->unmodeled_0fc = fifteenEntryBlock[7];
    self->shadowKind = (s16)(int)(fifteenEntryBlock[3]);
    if (self->shadowKind < 0) {
        self->shadowKind = 1;
    }
    self->unmodeled_0a0 = fifteenEntryBlock[4];
    if (0.99999f < fifteenEntryBlock[8]) {
        self->drawFlags |= 0x04000000;
    } else {
        self->drawFlags &= ~0x04000000;
    }
}
