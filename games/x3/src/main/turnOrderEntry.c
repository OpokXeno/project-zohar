#include "common.h"
#include "main/hudSceneCalls.h"
#include "main/hudPanels.h"

typedef float f32;

typedef signed char s8;

typedef unsigned char u8;

typedef int s32;

f32 x3_xglSin(f32);
extern f32 x3_gHudTimer;
static f32 gBreakGlowRingLevel;

/* Draws the eight-plane break glow ring around scene plane record `panelIndex`.
 * Slots 0..2 use the left anchor (+48, +13); the others use (-30, -40) and
 * draw the ring only in display mode 2 and up. The ring pulses with gHudTimer
 * and is red when the gauge is full, grey at 80 percent or more. */
void x3_breakGlowDraw(s32 panelIndex) {
    NjPlaneWithTail ringPlanes[8];
    SlotRecord *panel;
    s32 isLeftSide;
    s32 i;

    isLeftSide = panelIndex < 3;
    gBreakGlowRingLevel = (x3_xglSin(x3_gHudTimer) + 2.0f) * 4.0f;
    for (i = 0; i < 8; i++) {
        x3_njPlaneInit(&ringPlanes[i].plane);
        x3_njPlaneSetTint(&ringPlanes[i].plane, 128.0f, 0.0f, 0.0f);
        x3_njPlaneSetLevel(&ringPlanes[i].plane, gBreakGlowRingLevel);
        x3_njPlaneSetMode(&ringPlanes[i].plane, 0x20);
        if (isLeftSide) {
            x3_njPlaneSetSize(&ringPlanes[i].plane, 54.0f, 8.0f);
        } else {
            x3_njPlaneSetSize(&ringPlanes[i].plane, 60.0f, 8.0f);
        }
    }
    panel = x3_slotRecordFetch(panelIndex);
    if (isLeftSide) {
        x3_njPlaneSetOffset(&ringPlanes[0].plane, panel->x + 48.0f - 2.0f, panel->y + 13.0f);
        x3_njPlaneSetOffset(&ringPlanes[1].plane, panel->x + 48.0f, panel->y + 13.0f - 2.0f);
        x3_njPlaneSetOffset(&ringPlanes[2].plane, panel->x + 48.0f + 2.0f, panel->y + 13.0f);
        x3_njPlaneSetOffset(&ringPlanes[3].plane, panel->x + 48.0f, panel->y + 13.0f + 2.0f);
        x3_njPlaneSetOffset(&ringPlanes[4].plane, panel->x + 48.0f - 1.0f, panel->y + 13.0f - 1.0f);
        x3_njPlaneSetOffset(&ringPlanes[5].plane, panel->x + 48.0f + 1.0f, panel->y + 13.0f - 1.0f);
        x3_njPlaneSetOffset(&ringPlanes[6].plane, panel->x + 48.0f + 1.0f, panel->y + 13.0f + 1.0f);
        x3_njPlaneSetOffset(&ringPlanes[7].plane, panel->x + 48.0f - 1.0f, panel->y + 13.0f + 1.0f);
        /* kept: the int-to-float conversions compare the gauge as float */
        if (panel->pairBFirst == panel->pairBSecond) {
            for (i = 0; i < 8; i++) {
                x3_njPlaneSetTint(&ringPlanes[i].plane, 128.0f, 0.0f, 0.0f);
                x3_njPlaneSubmitGsRecords(&ringPlanes[i].plane);
            }
        } else if ((f32)panel->pairBSecond * 0.8f <= (f32)panel->pairBFirst) {
            for (i = 0; i < 8; i++) {
                x3_njPlaneSetTint(&ringPlanes[i].plane, 64.0f, 64.0f, 64.0f);
                x3_njPlaneSubmitGsRecords(&ringPlanes[i].plane);
            }
        }
    } else {
        x3_njPlaneSetOffset(&ringPlanes[0].plane, panel->x - 30.0f - 2.0f, panel->y - 40.0f);
        x3_njPlaneSetOffset(&ringPlanes[1].plane, panel->x - 30.0f, panel->y - 40.0f - 2.0f);
        x3_njPlaneSetOffset(&ringPlanes[2].plane, panel->x - 30.0f + 2.0f, panel->y - 40.0f);
        x3_njPlaneSetOffset(&ringPlanes[3].plane, panel->x - 30.0f, panel->y - 40.0f + 2.0f);
        x3_njPlaneSetOffset(&ringPlanes[4].plane, panel->x - 30.0f - 1.0f, panel->y - 40.0f - 1.0f);
        x3_njPlaneSetOffset(&ringPlanes[5].plane, panel->x - 30.0f + 1.0f, panel->y - 40.0f - 1.0f);
        x3_njPlaneSetOffset(&ringPlanes[6].plane, panel->x - 30.0f + 1.0f, panel->y - 40.0f + 1.0f);
        x3_njPlaneSetOffset(&ringPlanes[7].plane, panel->x - 30.0f - 1.0f, panel->y - 40.0f + 1.0f);
        if (panel->displayMode >= 2) {
            if (panel->pairBFirst == panel->pairBSecond) {
                for (i = 0; i < 8; i++) {
                    x3_njPlaneSetTint(&ringPlanes[i].plane, 128.0f, 0.0f, 0.0f);
                    x3_njPlaneSubmitGsRecords(&ringPlanes[i].plane);
                }
            } else if ((f32)panel->pairBSecond * 0.8f <= (f32)panel->pairBFirst) {
                for (i = 0; i < 8; i++) {
                    x3_njPlaneSetTint(&ringPlanes[i].plane, 64.0f, 64.0f, 64.0f);
                    x3_njPlaneSubmitGsRecords(&ringPlanes[i].plane);
                }
            }
        }
    }
}


/* Resets the turn order lane through sceneSlotGroupsReset (it clears the lane block and starts mode 1). */
void x3_turnOrderReset(void) {
    x3_sceneSlotGroupsReset();
}

void x3_sceneFlagRequestAcknowledge(void);

/* Applies a list of 32 turn order keys to the lane: the leading run of non-zero keys is stored with kind 1
 * through sceneWordTableStore, and every entry from the first zero on is cleared. */
void x3_turnOrderApplyKeys(s32 *activeSlotLevels) {
    s32 i;
    s32 prefixEnded;

    prefixEnded = 0;
    for (i = 0; i < 32; i++) {
        if (activeSlotLevels[i] != 0 && prefixEnded == 0) {
            x3_sceneWordTableStore(i, activeSlotLevels[i], 0);
            /* kept: activeSlotLevels[i] is read again after the call, the reload decides the branch */
            if (activeSlotLevels[i] == 0) {
                x3_valueTableSet(i, 0);
            } else {
                x3_valueTableSet(i, 1);
            }
        } else {
            x3_sceneWordTableStore(i, 0, 1);
            prefixEnded = 1;
            x3_valueTableSet(i, 0);
        }
    }
    x3_sceneFlagRequestAcknowledge();
}

/* Sets the kind of one queued unit in the turn order lane through valueTableSet (the original passed its arguments straight
 * through, the entry and the kind). */
void x3_turnOrderSetKind(s32 entry, s32 kind) {
    x3_valueTableSet(entry, kind);
}

s32 x3_sceneSlotEnable(s32 slotNumber, s32 enabled);
void x3_slotSetFlagPositive(s32 slotNumber, s32 amount);

/* Calls sceneSlotEnable, then sets the positive flag of battleSlot to active (the boost wait of the lane); returns the
 * sceneSlotEnable result. */
s32 x3_turnOrderBoostWait(s32 battleSlot, s32 lookupKey, s32 active) {
    s32 enableResult;

    enableResult = x3_sceneSlotEnable(battleSlot, lookupKey);
    x3_slotSetFlagPositive(battleSlot, active);
    return enableResult;
}

void x3_slotActivityModeSet(s32 slotNumber, s32 newActivityMode);
void x3_sceneSlotQueuePop(s32 slotNumber);

/* Clamps side (0 party, 1 enemy) to 0..1 (values of 2 and up become 1), sets activity mode 3 with it, then pops the
 * slot queue. */
void x3_turnOrderBoostEnter(s32 side) {
    s32 clamped;

    clamped = side;
    if (clamped < 0) {
        clamped = 0;
    }
    if (clamped >= 2) {
        clamped = 1;
    }
    x3_slotActivityModeSet(clamped, 3);
    x3_sceneSlotQueuePop(clamped);
}

/* Clamps side to 0..1 like turnOrderBoostEnter and sets activity mode 4 with it. */
void x3_turnOrderBoostDrop(s32 side) {
    s32 clamped;

    clamped = side;
    if (side < 0) {
        clamped = 0;
    }
    if (clamped >= 2) {
        clamped = 1;
    }
    x3_slotActivityModeSet(clamped, 4);
}

void x3_sceneSlotActivate(s32 slotNumber);

/* Clamps side to 0..1 like turnOrderBoostEnter and activates the scene slot of that side. */
void x3_turnOrderBoostCancel(s32 side) {
    s32 clamped;

    clamped = side;
    if (side < 0) {
        clamped = 0;
    }
    if (clamped >= 2) {
        clamped = 1;
    }
    x3_sceneSlotActivate(clamped);
}

/* .sbss, autobss: the uninitialized data of this file, in address order. */
f32 x3_gHudTimer;
