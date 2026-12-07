#include "common.h"
#include "shared.h"
#include "gs.h"
#include "main/xgl_direct_queue.h"
#include "vu0_macro.h"

/* One value of the scratchpad block at 0x70000000 (the effect work area). */
#define SEF_SCRATCHPAD(type, offset) (*(type *)(0x70000000 + (offset)))

/* Doubleword constants read by keywordLabelsDraw (asm). */
const x3_u64 x3_gFollowTagFirstWord = 0x61447C0CUL;

const x3_u64 x3_gFollowTagSecondWord = 0x6030A00CUL;

typedef int s32;

typedef signed char s8;

typedef float f32;

typedef unsigned char u8;

typedef unsigned int u32;

typedef struct {
    unsigned char bytes[8];
} Doubleword;

/* The text step (balloon or window) a keyword label follows; it is the TextStep record. Only the fields these functions
 * touch are named. */
typedef struct FollowedTextStep {
    u8 unk_00[0x34];
    f32 visibility; /* 0x34: visibility of the text step; below 1.0 the slot is only released */
    u8 unk_38[0x18];
    u32 pageStart; /* 0x50: start of the page text (windowStart) */
    u8 unk_54[4];
    u32 pageEnd; /* 0x58: end of the page text (windowEnd) */
    s32 handle;  /* 0x5C: passed to rgDispModelSetBalloonAnchor */
    u8 unk_60[0x10];
    AlignedVector4 position; /* 0x70 */
    f32 planeSizeX;          /* 0x80: size of the balloon on the camera plane */
    f32 planeSizeY;          /* 0x84 */
} FollowedTextStep;

typedef struct FollowCorner {
    f32 x;
    f32 y;
} FollowCorner;

typedef struct FollowSlotQuery {
    u8 unk_00[4];
    FollowedTextStep *followedObject;
    u8 unk_08[8];
    FollowCorner corner[2];
} FollowSlotQuery;

typedef union FollowOffset {
    Doubleword bytes;
    struct {
        f32 x;
        f32 y;
    } xy;
} FollowOffset;

/* One keyword label slot of the 8-slot table gKeywordLabels (0x40 bytes each): a highlighted keyword of a text step. */
typedef struct FollowSlot {
    u32 keywordText;         /* 0x00: pointer to the keyword tag text; nonzero while the slot is in use */
    FollowedTextStep *owner; /* 0x04 */
    u8 unk_08[8];
    Doubleword source[2];      /* 0x10: 16 bytes copied from the caller */
    FollowOffset anchorOffset; /* 0x20 */
    s8 active;                 /* 0x28 */
    u8 unk_29[3];
    f32 blend;             /* 0x2C: 1.0 when the slot is set up */
    f32 screenPosition[4]; /* 0x30: written by the VU0 add */
} FollowSlot;

extern FollowSlot x3_gKeywordLabels[];
FollowSlot *x3_keywordLabelFindByText(s32 key);
void x3_blendWeightSetFull(f32 *value);

/* Clears the whole 8-slot keyword label table, so every slot becomes free. */
void x3_keywordLabelsClear(void) {
    memset(x3_gKeywordLabels, 0, 0x200);
}

s32 x3_rgDispModelSetBalloonAnchor(s32 key, AlignedVector4 *src);
void x3_xglStudioCameraPlaneOffset(f32 *point, f32 x, f32 y);
void x3_followBlendStep(f32 *blendWeight);

/* Per-frame update of the follow slots: steps the blend of every bound, active slot. While the owner's
 * visibility is below 1.0 its aux vector is cleared; otherwise the slot's screen position is the owner
 * position plus the camera-plane offset, and that position is the aux vector. */
void x3_keywordLabelsUpdate(void) {
    f32 scaledOffset[4];
    FollowSlot *followSlot;
    s32 followSlotNumber;
    FollowedTextStep *followedObject;
    f32 *screenPosition;

    followSlot = x3_gKeywordLabels;
    for (followSlotNumber = 0; followSlotNumber < 8; followSlotNumber++) {
        if ((followSlot->keywordText != 0) && (followSlot->active != 0)) {
            followedObject = followSlot->owner;
            x3_followBlendStep(&followSlot->blend);
            if (followedObject->visibility < 1.0f) {
                x3_rgDispModelSetBalloonAnchor(followedObject->handle, 0);
            } else {
                x3_xglStudioCameraPlaneOffset(&scaledOffset[0], followedObject->planeSizeX * followSlot->anchorOffset.xy.x,
                                           -(followedObject->planeSizeY * followSlot->anchorOffset.xy.y));
                screenPosition = followSlot->screenPosition;
                __asm__ __volatile__("lqc2 vf20, 0(%0)" : : "r"(&followedObject->position) : "memory");
                __asm__ __volatile__("lqc2 vf21, 0(%0)" : : "r"(scaledOffset) : "memory");
                __asm__ __volatile__("vadd.xyzw vf20, vf20, vf21" : : : "memory");
                __asm__ __volatile__("sqc2 vf20, 0(%0)" : : "r"(screenPosition) : "memory");
                /* the original call passes f32 *; the definition is src/main/tu103.c:84 */
                x3_rgDispModelSetBalloonAnchor(followedObject->handle, (AlignedVector4 *)screenPosition);
            }
        }
        followSlot++;
    }
}

typedef struct {
    u8 bytes[4];
} UnalignedWord;

typedef struct {
    u8 bytes[3];
} UnalignedTriple;

extern s32 x3_gFollowTagTripleA[];
extern s32 x3_gFollowTagTripleB[];
extern unsigned char x3_gFollowTagScaledPosition[16];
extern unsigned char x3_gFollowTagGsPosition[32];
s32 x3_talkPartnerGet(void);
s32 x3_fractionSquareTo30(f32 *value);
s32 x3_fractionInvSquareTo128(f32 *fraction);
s32 x3_followBlendPulse(f32 *blendWeight);
void x3_textCopyTagValue(s8 *tagValueOut, s8 **cursor);
void x3_xglFontPrintExtFunc(s32 unused, void *callback, s32 *buffer);
void x3_xglFontPrint(s32 x, s32 y, s32 color, u8 *pad);
void x3_scratchBatchQueueCallback(void (*callback)(void), s32 queuedArg);
extern void x3_keywordGlowSend();
extern void x3_buttonPictureQueueAlphaTest();

typedef union {
    UnalignedWord word;
    UnalignedTriple triple;
} ScratchBytes;

/* Draws the keyword label of every bound slot whose keyword text lies in [firstTime, lastTime] (the page range of its
 * text step): the label at the slot's position and, for the speaker the player talks to, the glow behind it. */
void x3_keywordLabelsDraw(u32 firstTime, u32 lastTime) {
    FollowSlot *followSlot;
    s32 followSlotNumber;
    s32 squareValue;

    followSlot = x3_gKeywordLabels;
    for (followSlotNumber = 7; followSlotNumber >= 0; followSlotNumber--, followSlot++) {
        if ((followSlot->keywordText == 0) || (followSlot->keywordText < firstTime) ||
            (lastTime < followSlot->keywordText) || (followSlot->active == 0)) {
            continue;
        }
        {
            f32 *scaledPosition = (f32 *)x3_gFollowTagScaledPosition;
            s32 *gsPosition = (s32 *)x3_gFollowTagGsPosition;
            u8 *scratch;
            u8 *scratchTriple = &SEF_SCRATCHPAD(u8, 0x4);
            f32 *ownerFloats;
            UnalignedTriple *tripleSource = (UnalignedTriple *)x3_gFollowTagTripleA;
            f32 *blend = &followSlot->blend;
            scratch = &SEF_SCRATCHPAD(u8, 0x0);

            ownerFloats = (f32 *)followSlot->owner;
            scaledPosition[0] = (f32)(s32)(((f32 *)followSlot->source)[0] * ownerFloats[4]);
            gsPosition[0] = (s32)scaledPosition[0];
            scaledPosition[1] = (f32)(s32)(((f32 *)followSlot->source)[1] * ownerFloats[5]);
            gsPosition[1] = (s32)scaledPosition[1];
            squareValue = x3_fractionSquareTo30(blend);
            scratch = &SEF_SCRATCHPAD(u8, 0x0);
            gsPosition[0] = gsPosition[0] + squareValue;
            scaledPosition[1] = scaledPosition[1] + 4.0f;
            ((ScratchBytes *)scratch)->word = *(UnalignedWord *)&x3_gFollowTagFirstWord;
            ((&SEF_SCRATCHPAD(ScratchBytes, 0x4)))->triple = *tripleSource;
            scratch[7] = x3_fractionInvSquareTo128(blend);
            x3_textCopyTagValue(scratch + 8, followSlot);
            if (followSlot->owner->handle == x3_talkPartnerGet()) {
                x3_xglFontPrintExtFunc(0, x3_keywordGlowSend, gsPosition);
            }
            x3_xglFontPrint(gsPosition[0] + 19, gsPosition[1], 0xFFFFFF, scratch);
            x3_scratchBatchQueueCallback(x3_buttonPictureQueueAlphaTest, scaledPosition);
            if (followSlot->owner->handle != x3_talkPartnerGet()) {
                continue;
            }
            {
                u8 *scratch = &SEF_SCRATCHPAD(u8, 0x0);
                u8 *scratchTriple = &SEF_SCRATCHPAD(u8, 0x4);

                *(UnalignedWord *)scratch = *(UnalignedWord *)&x3_gFollowTagSecondWord;
                ((ScratchBytes *)scratchTriple)->triple = *(UnalignedTriple *)x3_gFollowTagTripleB;
                scratch[7] = x3_followBlendPulse(blend);
                x3_xglFontPrint(gsPosition[0] + 19, gsPosition[1], 0xFFFFFF, scratch);
            }
            gsPosition[0] = (gsPosition[0] << 4) + 0x7130;
            gsPosition[1] = (gsPosition[1] << 4) + 0x7200;
            gsPosition[4] = ((s32)(((f32 *)followSlot->source)[2] * ((f32 *)followSlot->owner)[4]) << 4) + 0x7000;
            gsPosition[5] = ((s32)(((f32 *)followSlot->source)[3] * ((f32 *)followSlot->owner)[5]) << 4) + 0x7200;
        }
    }
}

/* Binds owner to the first free slot (keywordText 0): clears the slot, then stores owner and keywordText.
 * Does nothing when all eight slots are in use. */
void x3_keywordLabelBind(FollowedTextStep *owner, u32 keywordText) {
    FollowSlot *followSlot;

    followSlot = x3_keywordLabelFindByText(0);
    if (followSlot != 0) {
        memset(followSlot, 0, 0x40);
        followSlot->owner = owner;
        followSlot->keywordText = keywordText;
    }
}

/* Activates the slot bound to key: copies the two source doublewords and the anchor offset, marks the
 * slot active and sets its blend to full (blendWeightSetFull). */
void x3_keywordLabelActivate(s32 key, Doubleword *anchorOffset, Doubleword *source) {
    FollowSlot *followSlot;

    followSlot = x3_keywordLabelFindByText(key);
    if (followSlot != 0) {
        followSlot->source[0] = source[0];
        followSlot->source[1] = source[1];
        followSlot->anchorOffset.bytes = *anchorOffset;
        followSlot->active = 1;
        x3_blendWeightSetFull(&followSlot->blend);
    }
}

/* Slot whose keywordText is the given key (keywordLabelActivate looks its slot up this way), or 0. */
FollowSlot *x3_keywordLabelFindByText(s32 keywordText) {
    FollowSlot *followSlot;
    s32 followSlotNumber;

    followSlot = x3_gKeywordLabels;
    for (followSlotNumber = 0; followSlotNumber < 8; followSlotNumber++) {
        if (followSlot->keywordText == keywordText) {
            return followSlot;
        }
        followSlot++;
    }
    return 0;
}

s32 x3_xglStringCompareUntilEnd(signed char *leftName, signed char *rightName);
FollowSlot *x3_followSlotFindByKeyText();
/* First bound slot whose keywordText + 2 matches the key under xglStringCompareUntilEnd (a text
 * compare, 0 when equal); returns the slot's address, or 0. keywordLabelAnyActive calls it
 * with no argument (K&R definition, kept). */
FollowSlot *x3_followSlotFindByKeyText(key)
s32 key;

{
    FollowSlot *followSlot;
    s32 followSlotNumber;

    followSlot = x3_gKeywordLabels;
    for (followSlotNumber = 0; followSlotNumber < 8; followSlotNumber++) {
        if (followSlot->keywordText != 0) {
            /* the original call passes an integer (keywordText + 2) and key; the definition is
             * src/main/gs_packet_setup.c:385 */
            if (x3_xglStringCompareUntilEnd((signed char *)(followSlot->keywordText + 2), (signed char *)key) == 0) {
                return followSlot;
            }
        }
        followSlot++;
    }
    return 0;
}

/* Bound slot whose owner has the given handle, or 0. */
FollowSlot *x3_followSlotFindByOwnerHandle(s32 ownerHandle) {
    FollowSlot *followSlot;
    s32 followSlotNumber;

    followSlot = x3_gKeywordLabels;
    for (followSlotNumber = 0; followSlotNumber < 8; followSlotNumber++) {
        if ((followSlot->keywordText != 0) && (followSlot->owner != 0)) {
            if (followSlot->owner->handle == ownerHandle) {
                return followSlot;
            }
        }
        followSlot++;
    }
    return 0;
}

void x3_keywordLabelRelease(FollowedTextStep *owner) {
    s32 followSlotNumber;
    u32 pageStart;
    u32 pageEnd;
    u32 keywordText;
    FollowSlot *followSlot;

    followSlot = x3_gKeywordLabels;
    for (followSlotNumber = 0; followSlotNumber < 8; followSlotNumber++) {
        if (followSlot->owner == owner) {
            keywordText = followSlot->keywordText;
            pageStart = owner->pageStart;
            if (keywordText >= pageStart) {
                pageEnd = owner->pageEnd;
                if (pageEnd >= keywordText) {
                    if (followSlot->active != 0) {
                        x3_rgDispModelSetBalloonAnchor(owner->handle, 0);
                    }
                    memset(followSlot, 0, 0x40);
                }
            }
        }
        followSlot++;
    }
}

s32 x3_keywordLabelAnyActive(void) {
    return x3_followSlotFindByKeyText() != 0;
}

s32 x3_textCopyKTag(s8 *tagBodyOut, s8 *tagSource);

/* Copies the key text of the active slot bound to the owner handle into keyText (tu277 movie
 * lookup); returns 1 when a key was copied. */
s32 x3_keywordLabelTextCopy(s8 *keyText, s32 ownerHandle) {
    FollowSlot *followSlot;

    followSlot = x3_followSlotFindByOwnerHandle(ownerHandle);
    if (followSlot == 0) {
        return 0;
    }
    if (followSlot->keywordText == 0) {
        return 0;
    }
    if (followSlot->active == 0) {
        return 0;
    }
    /* the original call passes followSlot->keywordText (an integer); the definition is src/main/tu292.c:244 */
    return x3_textCopyKTag(keyText, (s8 *)followSlot->keywordText);
}

void x3_followSlotCornerPositionsSet(AlignedVector4 *cornerPositions, FollowSlotQuery *followQuery);

/* Computes the screen position of the slot's followed object into screenPosition when the
 * slot is bound and active (followSlotCornerPositionsSet, tu275); returns 1 when it did. */
s32 x3_followSlotPositionGet(f32 *screenPosition, s32 ownerHandle) {
    FollowSlot *followSlot;

    followSlot = x3_followSlotFindByOwnerHandle(ownerHandle);
    if (followSlot == 0) {
        return 0;
    }
    if ((followSlot->keywordText == 0) || (followSlot->active == 0)) {
        return 0;
    }
    /* the original call passes f32 * and FollowSlot *; the definition is src/main/tu275.c:71 */
    x3_followSlotCornerPositionsSet((AlignedVector4 *)screenPosition, (struct FollowSlotQuery *)followSlot);
    return 1;
}

/* Items read by keywordLabelsDraw (asm) only. */
s32 x3_gFollowTagTripleA[1] = {0x1440F};

s32 x3_gFollowTagTripleB[1] = {0x1480F};

unsigned char x3_gFollowTagScaledPosition[16];
unsigned char x3_gFollowTagGsPosition[32];

FollowSlot x3_gKeywordLabels[8] = {0};

s8 *textFindCharOrEnd(s8 *, s32);

/*
 * Copies the value of the text tag at *cursor into tagValueOut, zero
 * terminated. The value starts 2 bytes into the tag and ends before the next
 * '>'; *cursor is not moved.
 */
void x3_textCopyTagValue(s8 *tagValueOut, s8 **cursor) {
    s8 *tagBody;
    s32 valueLength;
    s8 *tagValueStart;
    s8 *tagValueEnd;

    tagValueEnd = tagValueOut;
    tagBody = *cursor;
    tagBody += 2;
    tagValueStart = tagValueEnd;
    valueLength = textFindCharOrEnd(tagBody, '>') - tagBody;
    tagValueEnd += valueLength;
    memcpy(tagValueStart, tagBody, valueLength);
    *tagValueEnd = 0;
}

void x3_buttonPictureDraw(XglDirectQueueEntry *packetQueue, s32 *queueCount, f32 *tagPosition, s32 mode);

/*
 * Appends the GS TEST and ALPHA register pairs to the direct queue, then the
 * button picture entries for tagPosition (mode 3). No direct call: keywordLabelsDraw queues it through
 * scratchBatchQueueCallback.
 */
void x3_buttonPictureQueueAlphaTest(XglDirectQueueEntry *packetQueue, s32 *queueCount, f32 *tagPosition) {
    packetQueue[*queueCount].registerAddress = GS_TEST_1;
    packetQueue[*queueCount].registerValue = GS_SET_TEST(1, 0, 0, 3, 0, 0, 1, 1);
    *queueCount += 1;
    packetQueue[*queueCount].registerAddress = GS_ALPHA_1;
    packetQueue[*queueCount].registerValue = GS_SET_ALPHA(0, 1, 0, 1, 0);
    *queueCount += 1;
    x3_buttonPictureDraw(packetQueue, queueCount, tagPosition, 3);
}

/*
 * Writes the two corner positions of a follow slot: each corner is scaled by
 * the followed object scale, offset from its position and stored in
 * cornerPositions[0] and [1].
 */
void x3_followSlotCornerPositionsSet(AlignedVector4 *cornerPositions, FollowSlotQuery *followQuery) {
    FollowedTextStep *followedObject;
    AlignedVector4 cornerOffset;
    f32 scaledCornerY;

    followedObject = followQuery->followedObject;
    scaledCornerY = followedObject->planeSizeY * followQuery->corner[0].y;
    x3_xglStudioCameraPlaneOffset(&cornerOffset, followedObject->planeSizeX * followQuery->corner[0].x, -scaledCornerY);
    Vu0AddVector(&cornerPositions[0], &followedObject->position, &cornerOffset);
    scaledCornerY = followedObject->planeSizeY * followQuery->corner[1].y;
    x3_xglStudioCameraPlaneOffset(&cornerOffset, followedObject->planeSizeX * followQuery->corner[1].x, -scaledCornerY);
    Vu0AddVector(&cornerPositions[1], &followedObject->position, &cornerOffset);
}

/* Sets a follow slot blend weight to full (1.0). Called by keywordLabelActivate (tu274.c) when a slot is activated. */
void x3_blendWeightSetFull(f32 *blendWeight) {
    *blendWeight = 1.0f;
}

/* Steps a follow slot's blend weight down by 0.15 per call and adds 3.5 back
 * once it passes -3.5. Called for each active slot by keywordLabelsUpdate (tu274.c). */
void x3_followBlendStep(f32 *blendWeight) {
    f32 steppedWeight;

    steppedWeight = *blendWeight - 0.15f;
    *blendWeight = steppedWeight;
    if (steppedWeight < -3.5f) {
        *blendWeight = steppedWeight + 3.5f;
    }
}

/* Returns fraction * fraction * 30 truncated to an integer, or 0 when fraction is not positive. Used by
 * keywordLabelsDraw (tu274.c). */
s32 x3_fractionSquareTo30(f32 *fraction) {
    f32 fractionValue;

    fractionValue = *fraction;
    if (fractionValue <= 0.0f) {
        return 0;
    }
    return fractionValue * fractionValue * 30.0f;
}

/* Returns (1 - fraction * fraction) * 128 truncated to an integer, or 0x80 when fraction is not positive. Used by
 * keywordLabelsDraw (tu274.c). */
s32 x3_fractionInvSquareTo128(f32 *fraction) {
    f32 squareComplement;

    if (*fraction <= 0.0f) {
        return 0x80;
    }
    squareComplement = *fraction * *fraction;
    squareComplement = 1.0f - squareComplement;
    return squareComplement * 128.0f;
}


/* Returns a 0..128 pulse while the blend weight is negative, |sin(-weight * 6.28 / 7)| * 128,
 * and 0 otherwise. The constant 0.89714294 is 6.28 / 7 as written in the original. */
s32 x3_followBlendPulse(f32 *blendWeight) {
    if (0.0f <= *blendWeight) {
        return 0;
    }
    return __builtin_fabsf(sinf(-*blendWeight * 0.89714294f)) * 128.0f;
}
