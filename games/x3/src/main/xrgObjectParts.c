#include "common.h"

#include "shared.h"
#include "main/TiMotionSolver.h"
typedef int s32;

/* Hierarchy entry referenced from the owner at 0x50C; partsKindId (a joint count, 30 for the human skeleton) is
 * compared against 0x1E by xrgObjectHasHumanSkeleton. */
typedef struct XrgPartsEntry {
    unsigned char unk_00[0x10];
    s32 partsKindId;
} XrgPartsEntry;

/* Actor whose hierarchy entry pointer sits at 0x50C. */
typedef struct XrgPartsOwner {
    unsigned char unk_000[0x50C];
    XrgPartsEntry *partsDef;
} XrgPartsOwner;

/* kept: TiPartsAnim.c:188 takes three parameters; this call sets a0 and a1 only (a2 is not set here), so the
 * two-argument prototype stays. */
void x3_XrgPartsSetFlags(s32, s32);

/* Sets the parts flags in partsFlagMask on the parts block of the object (self + 0x560). */
void x3_xrgObjectSetPartsFlags(s32 self, s32 partsFlagMask) {
    x3_XrgPartsSetFlags(partsFlagMask, self + 0x560);
}

void x3_XrgPartsClearFlags(s32, s32);

/* Clears the parts flags in partsFlagMask on the parts block of the object (self + 0x560). */
void x3_xrgObjectClearPartsFlags(s32 self, s32 partsFlagMask) {
    x3_XrgPartsClearFlags(partsFlagMask, self + 0x560);
}

void x3_XrgPartsResetFlags(s32, s32);

/* Resets the parts flags in partsFlagMask on the parts block of the object (self + 0x560). */
void x3_xrgObjectResetPartsFlags(s32 self, s32 partsFlagMask) {
    x3_XrgPartsResetFlags(partsFlagMask, self + 0x560);
}

void x3_XrgPartsSetTime(s32, s32);

/* Sets the parts time of the object parts block (self + 0x560). */
void x3_xrgObjectSetPartsTime(s32 self, s32 partsTime) {
    x3_XrgPartsSetTime(partsTime, self + 0x560);
}

void x3_XrgPartsSetWeight(s32, s32);

/* Sets the parts weight of the object parts block (self + 0x560). */
void x3_xrgObjectSetPartsWeight(s32 self, s32 partsWeight) {
    x3_XrgPartsSetWeight(partsWeight, self + 0x560);
}

/* Returns 1 when the owner parts entry (pointer at +0x50C) exists and its partsKindId is 0x1E, else 0. */
s32 x3_xrgObjectHasHumanSkeleton(XrgPartsOwner *self) {
    s32 matchesPartsKind;
    XrgPartsEntry *partsDef;

    matchesPartsKind = 0;
    if (self != 0) {
        partsDef = self->partsDef;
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
} XrgPartsModel;

typedef struct XrgPartsObject {
    unsigned char unmodeled_000[0x90];
    s32 drawFlags; /* +0x90 */
    f32 alpha;     /* +0x94 */
    unsigned char unmodeled_098[0x9C - 0x98];
    s16 shadowKind; /* +0x9C */
    unsigned char unmodeled_09e[0xA0 - 0x9E];
    f32 shadowStrength; /* +0xA0 */
    unsigned char unmodeled_0a4[0xFC - 0xA4];
    f32 sortOffset; /* +0xFC */
    unsigned char unmodeled_100[0x640 - 0x100];
    XrgPartsModel *partsModel; /* +0x640 */
    unsigned char unmodeled_644[0x648 - 0x644];
    s32 partsIndex; /* +0x648 */
} XrgPartsObject;

/* Applies the visual curves of the object animation record to the actor: a 6-value block when partsSelector is 0, else
   a 15-value block, read through tiMotionReadAnimatedValues at the object's partsIndex. They set drawFlags, alpha,
   shadowKind, shadowStrength and sortOffset. */
void x3_xenoActorApplyXstVisuals(XrgPartsObject *self) {
    XrgPartsModel *model;
    f32 sixEntryBlock[6];
    u8 *sixEntryCursor;
    f32 fifteenEntryBlock[15];
    u8 *fifteenEntryCursor;

    model = self->partsModel;
    if (model == 0) {
        return;
    }
    if (model->partsEnabled == 0) {
        return;
    }
    if (model->partsSelector == 0) {
        sixEntryCursor = (u8 *)model + model->partsDataOffset;
        x3_tiMotionReadAnimatedValues(sixEntryBlock, &sixEntryCursor, self->partsIndex, 6);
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
        self->sortOffset = 0.0f;
        self->shadowKind = (s16)sixEntryBlock[3];
        if (self->shadowKind < 0) {
            self->shadowKind = 1;
        }
        self->shadowStrength = sixEntryBlock[4];
        return;
    }
    fifteenEntryCursor = (u8 *)model + model->partsDataOffset;
    x3_tiMotionReadAnimatedValues(fifteenEntryBlock, &fifteenEntryCursor, self->partsIndex, 15);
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
    self->sortOffset = fifteenEntryBlock[7];
    self->shadowKind = (s16)fifteenEntryBlock[3];
    if (self->shadowKind < 0) {
        self->shadowKind = 1;
    }
    self->shadowStrength = fifteenEntryBlock[4];
    if (0.99999f < fifteenEntryBlock[8]) {
        self->drawFlags |= 0x04000000;
    } else {
        self->drawFlags &= ~0x04000000;
    }
}
