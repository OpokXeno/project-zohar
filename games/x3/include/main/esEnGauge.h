#ifndef INCLUDE_MAIN_ESENGAUGE_H
#define INCLUDE_MAIN_ESENGAUGE_H

#include "shared.h"

struct XenoActor;

/* A name and cost of the E.S. command queue: the text of the command and its EN cost. */
typedef struct SetupPair {
    const char *name;
    int cost;
} SetupPair;

typedef struct EsGaugeRequest {
    int currentEn;
    int maxEn;
    int mode;
    int queuePosition;
    int esCommandCount;
    SetupPair pairs[22]; /* the queued commands, then the command under the cursor at 20 */
} EsGaugeRequest;

/* Copies an E.S. battle setup request (current and maximum EN, mode, queue position, command count, 22 name and cost
 * pairs) into the EN gauge block. A queue position going from zero to non-zero registers the key guide entries of the
 * command queue; going back to zero registers the single-entry guide. */
void x3_esEnGaugeSetup(EsGaugeRequest *request);

/* Sets or clears one HUD layer flag group of the E.S. battle HUD (the unit panels): flagGroup 1, 2, 3 and 5 are the
 * single bits 0x0200, 0x0400, 0x0800 and 0x1000; group 4 is the three bits 0x0E00. */
void x3_esHudSetUnitPanelLayer(s32 flagGroup, s32 enable);

/* Sets or clears HUD layer flag 0x0020 (the scene groups) of the E.S. battle HUD. */
void x3_esHudSetSceneGroupsLayer(s32 enable);
void x3_esHudSetCaptionBoxLayer(s32 enable);

void x3_slotMarkUsed(s32 usedSlotId);

/* Clears the used flag of the twelve slots. */
void x3_slotUsedFlagsClearAll(void);

void x3_hudResetSceneGroupsAndDamageNumbers(void);

/* Stores the leading run of non-zero slot values and clears every slot from the first zero slot on. */
void x3_valueTableStorePrefix(s32 *slotLevels);

void x3_pendingValueCommit(s32 pendingCounterValue);

void x3_damageNumberSubmitPlain(struct XenoActor *actor, s32 amount, s32 markMask);
void x3_damageNumberSubmitTeal(struct XenoActor *actor, s32 amount, s32 markMask);

void x3_hitReadoutShowTotal(void);
void x3_hitReadoutSetPair(s32 number, s32 secondNumber);
void x3_hitReadoutSetTotal(s32 total, s32 count, s32 colourKind);
void x3_hitReadoutHide(void);
void x3_slotEntryClear(s32 slot, s32 kind);
void x3_recordListFlush(s32 *records, s32 count);
void x3_ownerModeRequest(struct XenoActor *actor, s32 channelMask);
struct XenoActor;
void x3_esReticlePoint(struct XenoActor *actor, s32 colourSet);

void x3_esEnGaugeResetStrings(void);
void x3_esEnGaugeUpdateSpans(void);

#endif /* INCLUDE_MAIN_ESENGAUGE_H */
