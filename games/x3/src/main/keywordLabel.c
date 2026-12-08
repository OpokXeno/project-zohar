#include "common.h"
#include "x3_original_defect.h"
#include "main/messageControl.h"
#include "main/textStep.h"
#include "main/windowFrame.h"
#include "main/xgl_font.h"
#include "main/xgl_thread.h"
#include "shared.h"
#include "vu0_macro.h"
#include "x3_ui2d.h"
#include "zohar/zstep.h"

/* Port: the label text that the original built in the effect scratchpad is a static buffer, the owner is the real
 * TextStep (the original read it through a view of its 32-bit layout) and the keyword text is a real pointer. The
 * deferred callback that drew the button picture queues no packets now, it draws at once (windowFrame.c). */

typedef struct Doubleword {
    u8 bytes[8];
} Doubleword;

typedef union FollowOffset {
    Doubleword bytes;
    struct {
        f32 x;
        f32 y;
    } xy;
} FollowOffset;

/* The first and the second control code head of the label text (little endian words 0x61447C0C and 0x6030A00C) and the
 * three bytes after each head (0x1440F and 0x1480F). The byte after them is the alpha, then the tag value follows. */
static const u8 sLabelHead[7] = {0x0C, 0x7C, 0x44, 0x61, 0x0F, 0x44, 0x01};
static const u8 sGlowHead[7] = {0x0C, 0xA0, 0x30, 0x60, 0x0F, 0x48, 0x01};

/* One keyword label slot of the 8-slot table gKeywordLabels: a highlighted keyword of a text step. The corners of the
 * label lie in source (left, top, right, bottom). */
typedef struct FollowSlot {
    const char *keywordText; /* the keyword tag text, nonzero while the slot is in use */
    TextStep *owner;
    union {
        Doubleword raw[2]; /* 16 bytes copied from the caller */
        f32 value[4];
    } source;
    FollowOffset anchorOffset;
    s8 active;
    f32 blend;                /* 1.0 when the slot is set up */
    AlignedVector4 screenPosition; /* the anchor plus the camera plane offset */
} FollowSlot;

#define KEYWORD_LABEL_COUNT 8
/* The room of the label text: the control codes, the alpha byte and the tag value. */
#define KEYWORD_LABEL_TEXT_SIZE 0x100

FollowSlot x3_gKeywordLabels[KEYWORD_LABEL_COUNT];
static f32 sFollowTagScaledPosition[4];
static s32 sFollowTagGsPosition[8];
static char sLabelText[KEYWORD_LABEL_TEXT_SIZE];

/* PORT: snapshot of FollowSlot.blend before/after each logic frame step for smooth high-FPS
 * interpolation across the -3.5f wrap. */
static f32 sKeywordBlendBefore[KEYWORD_LABEL_COUNT];
static f32 sKeywordBlendAfter[KEYWORD_LABEL_COUNT];
static const char *sKeywordBlendKey[KEYWORD_LABEL_COUNT];
static u8 sKeywordBlendValid[KEYWORD_LABEL_COUNT];
static uint64_t sKeywordBlendLogic = ~(uint64_t)0;

FollowSlot *x3_keywordLabelFindByText(const char *keywordText);
void x3_blendWeightSetFull(f32 *value);
s32 x3_talkPartnerGet(void);
s32 x3_rgDispModelSetBalloonAnchor(s32 key, AlignedVector4 *src);
void x3_xglStudioCameraPlaneOffset(Vector4 *point, f32 x, f32 y);
s32 x3_xglStringCompareUntilEnd(signed char *leftName, signed char *rightName);
void x3_followBlendStep(f32 *blendWeight);
s32 x3_fractionSquareTo30(f32 *value);
s32 x3_fractionInvSquareTo128(f32 *fraction);
s32 x3_followBlendPulse(f32 *blendWeight);
s32 x3_textCopyKTag(char *tagBodyOut, const char *tagSource);
void x3_buttonPictureQueueAlphaTest(void *tagPosition);

/* Clears the whole 8-slot keyword label table, so every slot becomes free. */
void x3_keywordLabelsClear(void) {
    memset(x3_gKeywordLabels, 0, sizeof(x3_gKeywordLabels));
    memset(sKeywordBlendValid, 0, sizeof(sKeywordBlendValid));
    sKeywordBlendLogic = ~(uint64_t)0;
}

static f32 keywordLabelShownBlend(const FollowSlot *slot) {
    s32 index = (s32)(slot - x3_gKeywordLabels);

    if (zstep_active() && x3_StepShown < 1.0f && sKeywordBlendLogic == x3_xglStepPictureLogicFrame() && index >= 0 &&
        index < KEYWORD_LABEL_COUNT && sKeywordBlendValid[index] && sKeywordBlendKey[index] == slot->keywordText &&
        sKeywordBlendAfter[index] == slot->blend) {
        const f32 before = sKeywordBlendBefore[index];
        const f32 after = sKeywordBlendAfter[index];
        const f32 target = after > before ? (after - 3.5f) : after;
        f32 shown = before + (target - before) * x3_StepShown;

        if (shown < -3.5f) {
            shown += 3.5f;
        }
        return shown;
    }
    return slot->blend;
}

/* Per-frame update of the follow slots: steps the blend of every bound, active slot. While the owner's
 * visibility is below 1.0 its aux vector is cleared, otherwise the slot's screen position is the owner
 * position plus the camera-plane offset, and that position is the aux vector. */
void x3_keywordLabelsUpdate(void) {
    Vector4 scaledOffset;
    FollowSlot *followSlot;
    s32 followSlotNumber;
    TextStep *followedObject;

    sKeywordBlendLogic = x3_xglStepLogicFrame();
    followSlot = x3_gKeywordLabels;
    for (followSlotNumber = 0; followSlotNumber < KEYWORD_LABEL_COUNT; followSlotNumber++) {
        if ((followSlot->keywordText != 0) && (followSlot->active != 0)) {
            followedObject = followSlot->owner;
            sKeywordBlendBefore[followSlotNumber] = followSlot->blend;
            x3_followBlendStep(&followSlot->blend);
            sKeywordBlendAfter[followSlotNumber] = followSlot->blend;
            sKeywordBlendKey[followSlotNumber] = followSlot->keywordText;
            sKeywordBlendValid[followSlotNumber] = 1;
            if (followedObject->visibility < 1.0f) {
                x3_rgDispModelSetBalloonAnchor(followedObject->auxValue, 0);
            } else {
                x3_xglStudioCameraPlaneOffset(&scaledOffset, followedObject->planeOffset[0] * followSlot->anchorOffset.xy.x,
                                              -(followedObject->planeOffset[1] * followSlot->anchorOffset.xy.y));
                Vu0AddVector(&followSlot->screenPosition, &followedObject->anchor, &scaledOffset);
                x3_rgDispModelSetBalloonAnchor(followedObject->auxValue, &followSlot->screenPosition);
            }
        } else {
            sKeywordBlendValid[followSlotNumber] = 0;
        }
        followSlot++;
    }
}

/* Copies the value of the text tag into tagValueOut, zero terminated. The value starts 2 bytes into the tag and ends
 * before the next '>'. */
static void textCopyTagValue(char *tagValueOut, const char *tag) {
    const char *tagBody;
    const char *tagEnd;
    s32 valueLength;

    tagBody = tag + 2;
    tagEnd = strchr(tagBody, '>');
    /* B9: a tag without a closing bracket made the original copy from a null end pointer, the copy now stops at the end of the text and at the room of the buffer */
    if (tagEnd == 0) {
        X3_ORIGINAL_DEFECT(B9, "a keyword tag has no closing bracket");
        tagEnd = tagBody + strlen(tagBody);
    }
    valueLength = (s32)(tagEnd - tagBody);
    if (valueLength > KEYWORD_LABEL_TEXT_SIZE - 9) {
        valueLength = KEYWORD_LABEL_TEXT_SIZE - 9;
    }
    memcpy(tagValueOut, tagBody, valueLength);
    tagValueOut[valueLength] = 0;
}

/* Draws the keyword label of every bound slot whose keyword text lies in [firstText, lastText] (the page range of its
 * text step): the label at the slot's position and, for the speaker the player talks to, the glow behind it. */
void x3_keywordLabelsDraw(const char *firstText, const char *lastText) {
    FollowSlot *followSlot;
    s32 followSlotNumber;
    s32 squareValue;

    followSlot = x3_gKeywordLabels;
    for (followSlotNumber = KEYWORD_LABEL_COUNT - 1; followSlotNumber >= 0; followSlotNumber--, followSlot++) {
        if ((followSlot->keywordText == 0) || (followSlot->keywordText < firstText) ||
            (lastText < followSlot->keywordText) || (followSlot->active == 0)) {
            continue;
        }
        {
            f32 *scaledPosition = sFollowTagScaledPosition;
            s32 *gsPosition = sFollowTagGsPosition;
            char *scratch = sLabelText;
            f32 shownBlend = keywordLabelShownBlend(followSlot);
            f32 *blend = &shownBlend;

            scaledPosition[0] = (f32)(s32)(followSlot->source.value[0] * followSlot->owner->offsetX);
            gsPosition[0] = (s32)scaledPosition[0];
            scaledPosition[1] = (f32)(s32)(followSlot->source.value[1] * followSlot->owner->offsetY);
            gsPosition[1] = (s32)scaledPosition[1];
            squareValue = x3_fractionSquareTo30(blend);
            gsPosition[0] = gsPosition[0] + squareValue;
            scaledPosition[1] = scaledPosition[1] + 4.0f;
            memcpy(scratch, sLabelHead, sizeof(sLabelHead));
            scratch[7] = (char)x3_fractionInvSquareTo128(blend);
            textCopyTagValue(scratch + 8, followSlot->keywordText);
            if (followSlot->owner->auxValue == x3_talkPartnerGet()) {
                x3_xglFontPrintExtFunc(0, x3_keywordGlowSend, gsPosition);
            }
            x3_xglFontPrint(gsPosition[0] + 19, gsPosition[1], 0xFFFFFF, scratch);
            x3_scratchBatchQueueCallback(x3_buttonPictureQueueAlphaTest, scaledPosition);
            if (followSlot->owner->auxValue != x3_talkPartnerGet()) {
                continue;
            }
            memcpy(scratch, sGlowHead, sizeof(sGlowHead));
            scratch[7] = (char)x3_followBlendPulse(blend);
            x3_xglFontPrint(gsPosition[0] + 19, gsPosition[1], 0xFFFFFF, scratch);
            gsPosition[0] = (gsPosition[0] << 4) + 0x7130;
            gsPosition[1] = (gsPosition[1] << 4) + 0x7200;
            gsPosition[4] = ((s32)(followSlot->source.value[2] * followSlot->owner->offsetX) << 4) + 0x7000;
            gsPosition[5] = ((s32)(followSlot->source.value[3] * followSlot->owner->offsetY) << 4) + 0x7200;
        }
    }
}

/* Binds owner to the first free slot (keywordText 0): clears the slot, then stores owner and keywordText.
 * Does nothing when all eight slots are in use. */
void x3_keywordLabelBind(TextStep *owner, const char *keywordText) {
    FollowSlot *followSlot;

    followSlot = x3_keywordLabelFindByText(0);
    if (followSlot != 0) {
        memset(followSlot, 0, sizeof(*followSlot));
        followSlot->owner = owner;
        followSlot->keywordText = keywordText;
    }
}

/* Activates the slot bound to key: copies the two source doublewords and the anchor offset, marks the
 * slot active and sets its blend to full (blendWeightSetFull). */
void x3_keywordLabelActivate(const char *key, Doubleword *anchorOffset, Doubleword *source) {
    FollowSlot *followSlot;

    followSlot = x3_keywordLabelFindByText(key);
    if (followSlot != 0) {
        followSlot->source.raw[0] = source[0];
        followSlot->source.raw[1] = source[1];
        followSlot->anchorOffset.bytes = *anchorOffset;
        followSlot->active = 1;
        x3_blendWeightSetFull(&followSlot->blend);
    }
}

/* Slot whose keywordText is the given key (keywordLabelActivate looks its slot up this way), or 0. */
FollowSlot *x3_keywordLabelFindByText(const char *keywordText) {
    FollowSlot *followSlot;
    s32 followSlotNumber;

    followSlot = x3_gKeywordLabels;
    for (followSlotNumber = 0; followSlotNumber < KEYWORD_LABEL_COUNT; followSlotNumber++) {
        if (followSlot->keywordText == keywordText) {
            return followSlot;
        }
        followSlot++;
    }
    return 0;
}

/* First bound slot whose keywordText + 2 matches the key under xglStringCompareUntilEnd (a text
 * compare, 0 when equal), or 0. */
static FollowSlot *followSlotFindByKeyText(const char *key) {
    FollowSlot *followSlot;
    s32 followSlotNumber;

    followSlot = x3_gKeywordLabels;
    for (followSlotNumber = 0; followSlotNumber < KEYWORD_LABEL_COUNT; followSlotNumber++) {
        if (followSlot->keywordText != 0) {
            if (x3_xglStringCompareUntilEnd((signed char *)(followSlot->keywordText + 2), (signed char *)key) == 0) {
                return followSlot;
            }
        }
        followSlot++;
    }
    return 0;
}

/* Bound slot whose owner has the given handle, or 0. */
static FollowSlot *followSlotFindByOwnerHandle(s32 ownerHandle) {
    FollowSlot *followSlot;
    s32 followSlotNumber;

    followSlot = x3_gKeywordLabels;
    for (followSlotNumber = 0; followSlotNumber < KEYWORD_LABEL_COUNT; followSlotNumber++) {
        if ((followSlot->keywordText != 0) && (followSlot->owner != 0)) {
            if (followSlot->owner->auxValue == ownerHandle) {
                return followSlot;
            }
        }
        followSlot++;
    }
    return 0;
}

/* Frees the slots of owner whose keyword text lies in its current page. */
void x3_keywordLabelRelease(TextStep *owner) {
    s32 followSlotNumber;
    const char *pageStart;
    const char *pageEnd;
    const char *keywordText;
    FollowSlot *followSlot;

    followSlot = x3_gKeywordLabels;
    for (followSlotNumber = 0; followSlotNumber < KEYWORD_LABEL_COUNT; followSlotNumber++) {
        if (followSlot->owner == owner) {
            keywordText = followSlot->keywordText;
            pageStart = owner->windowStart;
            if (keywordText >= pageStart) {
                pageEnd = owner->windowEnd;
                if (pageEnd >= keywordText) {
                    if (followSlot->active != 0) {
                        x3_rgDispModelSetBalloonAnchor(owner->auxValue, 0);
                    }
                    memset(followSlot, 0, sizeof(*followSlot));
                }
            }
        }
        followSlot++;
    }
}

/* 1 when a bound slot matches the key (followSlotFindByKeyText). */
s32 x3_keywordLabelAnyActive(const char *key) {
    return followSlotFindByKeyText(key) != 0;
}

/* Copies the key text of the active slot bound to the owner handle into keyText (movie lookup), returns 1 when a key
 * was copied. */
s32 x3_keywordLabelTextCopy(char *keyText, s32 ownerHandle) {
    FollowSlot *followSlot;

    followSlot = followSlotFindByOwnerHandle(ownerHandle);
    if (followSlot == 0) {
        return 0;
    }
    if (followSlot->keywordText == 0) {
        return 0;
    }
    if (followSlot->active == 0) {
        return 0;
    }
    return x3_textCopyKTag(keyText, followSlot->keywordText);
}

/* Writes the two corner positions of a follow slot: each corner is scaled by the followed object's plane size, offset
 * from its anchor and stored in cornerPositions[0] and [1]. */
static void followSlotCornerPositionsSet(AlignedVector4 *cornerPositions, const FollowSlot *followSlot) {
    TextStep *followedObject;
    AlignedVector4 cornerOffset;
    f32 scaledCornerY;

    followedObject = followSlot->owner;
    scaledCornerY = followedObject->planeOffset[1] * followSlot->source.value[1];
    x3_xglStudioCameraPlaneOffset(&cornerOffset, followedObject->planeOffset[0] * followSlot->source.value[0],
                                  -scaledCornerY);
    Vu0AddVector(&cornerPositions[0], &followedObject->anchor, &cornerOffset);
    scaledCornerY = followedObject->planeOffset[1] * followSlot->source.value[3];
    x3_xglStudioCameraPlaneOffset(&cornerOffset, followedObject->planeOffset[0] * followSlot->source.value[2],
                                  -scaledCornerY);
    Vu0AddVector(&cornerPositions[1], &followedObject->anchor, &cornerOffset);
}

/* Computes the screen position of the slot's followed object into screenPosition (two positions) when the slot is bound
 * and active, returns 1 when it did. */
s32 x3_followSlotPositionGet(AlignedVector4 *screenPosition, s32 ownerHandle) {
    FollowSlot *followSlot;

    followSlot = followSlotFindByOwnerHandle(ownerHandle);
    if (followSlot == 0) {
        return 0;
    }
    if ((followSlot->keywordText == 0) || (followSlot->active == 0)) {
        return 0;
    }
    followSlotCornerPositionsSet(screenPosition, followSlot);
    return 1;
}

/* Sets the tests and the blend, then draws the button picture for tagPosition (mode 3). Queued by keywordLabelsDraw
 * through scratchBatchQueueCallback. */
void x3_buttonPictureQueueAlphaTest(void *tagPosition) {
    x3_ui2d_test(1, 0, 0, 3, 0, 0, 1, 1);
    x3_ui2d_blend(0, 1, 0, 1, 0);
    x3_buttonPictureDraw(tagPosition, 3);
}

/* Sets a follow slot blend weight to full (1.0). Called by keywordLabelActivate when a slot is activated. */
void x3_blendWeightSetFull(f32 *blendWeight) {
    *blendWeight = 1.0f;
}

/* Steps a follow slot's blend weight down by 0.15 per call and adds 3.5 back
 * once it passes -3.5. Called for each active slot by keywordLabelsUpdate. */
void x3_followBlendStep(f32 *blendWeight) {
    f32 steppedWeight;

    steppedWeight = *blendWeight - 0.15f;
    *blendWeight = steppedWeight;
    if (steppedWeight < -3.5f) {
        *blendWeight = steppedWeight + 3.5f;
    }
}

/* Returns fraction * fraction * 30 truncated to an integer, or 0 when fraction is not positive. Used by
 * keywordLabelsDraw. */
s32 x3_fractionSquareTo30(f32 *fraction) {
    f32 fractionValue;

    fractionValue = *fraction;
    if (fractionValue <= 0.0f) {
        return 0;
    }
    return fractionValue * fractionValue * 30.0f;
}

/* Returns (1 - fraction * fraction) * 128 truncated to an integer, or 0x80 when fraction is not positive. Used by
 * keywordLabelsDraw. */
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
