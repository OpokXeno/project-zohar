/*
 * Battle TU 85: 0x00aad248..0x00ab06c8 (67 functions). The entry records, the source table and the entry text
 * templates.
 */
#include "common.h"
#include "ov02/battle_data_records.h"
#include "ov02/robo_menu.h"
#include "main/assert_fail.h"
#include "ov02/robo.h"
#include "ov02/robo_battle.h"
#include "ov02/robo_res.h"
#include "ov02/sound_effect.h"
#include "main/runtime.h"
#include "main/xgl_pad.h"
#include "ov02/robo_cmd.h"
#include "ov02/robo_order.h"

typedef int s32;

typedef unsigned char u8;

typedef signed char s8;

typedef unsigned int u32;

/* Table sizes: the array lengths of the source table and the source id list (offsets in the structs below). */
#define BATTLE_SOURCE_ACTIVE_MAX 11
#define ENTRY_SOURCE_ID_MAX 13
/* Words in one unit snapshot (filled by battleUnitSnapshotFill). */
#define UNIT_SNAPSHOT_WORDS 0x10
/* Bounds checked by the asserts of setBattleEntryRecord and setEntryRecordFromTemplate. */
#define BATTLE_TEXT_RECORD_COUNT 0x40
#define ENTRY_TEMPLATE_COUNT 0x18U

typedef struct EntryOwner {
    u8 unmodeled_00[0x2B0];
    BattleStats *stats;   /* +0x2B0 */
    s32 battleUnitHandle; /* +0x2B4 */
} EntryOwner;

typedef struct EntryActor {
    u8 unmodeled_00[0xA0];
    EntryOwner *owner; /* +0xA0 */
    u8 unmodeled_A4[0xB8 - 0xA4];
    const char *messageParam; /* +0xB8: the actor name its log and assert messages print */
    u8 unmodeled_BC[0xE4 - 0xBC];
    s32 entryId; /* +0xE4 */
    u8 unmodeled_E8[0x238 - 0xE8];
    s32 mode4Requested; /* +0x238 */
    s32 mode1Requested; /* +0x23C */
    u8 unmodeled_240[0x600 - 0x240];
    s32 textRecordCount; /* +0x600: the recordCount of a BattleTextRecordTable that lies past this actor (the actor is
                            0x2F0 bytes) */
    s32 textListKind;    /* +0x604: which list of that table is built (0: list A, else list B) */
} EntryActor;

/* The hooks at BattleSourceTable.callbacks: onActorEnter takes the current actor, onActorSecond the actor and a pad
 * pointer. */
typedef struct BattleSourceCallbacks {
    u8 unmodeled_00[0x04];
    void (*onActorEnter)(BattleActor *actor);             /* +0x04 */
    void (*onActorSecond)(BattleActor *actor, void *pad); /* +0x08 */
} BattleSourceCallbacks;

/* The per-entry command block at BattleSourceTable.entryInfo (0xBC bytes): the unit's energy, the command queue and its
 * slots. */
typedef struct BattleEntrySlot {
    const char *name; /* +0x00 */
    s32 cost;         /* +0x04 */
} BattleEntrySlot;

typedef struct BattleEntryInfo {
    s32 ep;                    /* +0x00: the unit's EP */
    s32 maxEp;                 /* +0x04: the unit's maximum EP */
    s32 one;                   /* +0x08 */
    s32 commandCount;          /* +0x0C */
    s32 commandIndex;          /* +0x10 */
    BattleEntrySlot slots[20]; /* +0x14: one per command of the queue (commands[20]) */
    const char *lastName;      /* +0x34: the name of the command of the entry */
    s32 lastCost;              /* +0x38 */
} BattleEntryInfo;

typedef struct BattleSourceTable {
    BattleActor *currentActor;                                         /* +0x00 */
    s32 entryEnabled;                                                  /* +0x04 */
    s32 actorSettled;                                                  /* +0x08 */
    s32 actorEntryStarted;                                             /* +0x0C */
    BattleSourceCallbacks *callbacks;                                  /* +0x10 */
    s32 textRecordIndex;                                               /* +0x14: -1 when no text record is set */
    BattleSourceRecord *activeSourceRecords[BATTLE_SOURCE_ACTIVE_MAX]; /* +0x18 */
    s32 activeSourceIds[BATTLE_SOURCE_ACTIVE_MAX];                     /* +0x44 */
    s32 activeRecordCount;                                             /* +0x70 */
    s32 actionStarted;                                                 /* +0x74: set to 1 when an action starts */
    s32 currentActionKind;                                             /* +0x78 */
    s32 currentActiveIndex;                                            /* +0x7C */
    BattleEntryInfo entryInfo;                                         /* +0x80 */
} BattleSourceTable;

typedef struct EntrySourceIdList {
    s32 sourceIds[ENTRY_SOURCE_ID_MAX]; /* +0x00 */
    s32 sourceIdCount;                  /* +0x34 */
} EntrySourceIdList;

typedef struct BattleTextRecord { /* 0x18-byte entries indexed by setBattleEntryRecord */
    const char *firstText;        /* +0x00 */
    const char *secondText;       /* +0x04 */
    s32 thirdValue;               /* +0x08 */
    u8 unmodeled_0C[0x10 - 0x0C];
    s32 usesFlagValue; /* +0x10 */
    s32 selectedValue; /* +0x14 */
} BattleTextRecord;

/* A record table: BATTLE_TEXT_RECORD_COUNT entries, then the count of filled entries. */
typedef struct BattleTextRecordTable {
    BattleTextRecord records[BATTLE_TEXT_RECORD_COUNT];
    s32 recordCount; /* +0x600 */
} BattleTextRecordTable;

s32 x3_battleTextRecordAppend(BattleTextRecordTable *table, const char *firstText, const char *secondText, s32 thirdValue,
                           s32 flaggedValue, s32 fallbackValue, s32 usesFlagValue);
s32 x3_battleEntryStateFlush(EntryActor *actor);
s32 x3_battleTextRecordAppendTemplate(BattleTextRecordTable *table, u32 templateIndex, s32 usesFlagValue);
void x3_battleEntryHandlerSelect(s32 index);

/* 0xC-byte entries of gEntryTemplateTable (the table really has 24 rows: gEntryFrameTable follows it as its last
 * three). */
typedef struct EntryTemplate {
    s32 firstTextIndex;  /* +0x00: a string table index */
    s32 secondTextIndex; /* +0x04 */
    s32 flaggedValue;    /* +0x08 */
} EntryTemplate;

/* .rodata: the named data of this file in address order: the tables and strings that the asm functions read. */
const EntryTemplate x3_gEntryTemplateTable[21] = {
    {-1, -1, 0},  {-1, -1, 1},  {-1, -1, 2},  {-1, -1, 3},  {32, 33, 4},  {34, 35, 5},  {-1, -1, 6},
    {-1, -1, 7},  {-1, -1, 8},  {-1, -1, 9},  {-1, -1, 10}, {-1, -1, 11}, {25, 26, 12}, {27, 28, 13},
    {29, 30, 14}, {-1, -1, 15}, {-1, -1, 16}, {-1, -1, 17}, {-1, -1, 18}, {15, 16, 19}, {17, 18, 20}};

const int x3_gEntryFrameTable[9] = {19, 20, 21, 21, 22, 22, 23, 24, 23};

const char x3_gEntryPadName[8] = "pPad";

const char x3_gBattleEntrySourceFile[16] = "robo_menu.euc.c";

const char x3_gEntryMenuInputExpr[32] = "pInput->pMenuState->input";

const char x3_gEntryThinkName[8] = "think";

const char x3_gEntryDefenderName[16] = "pDefender";

const char x3_gEntryRoboName[8] = "pRobo";

/* JP: メニューが開いていないのに、メニュー操作をしようとしました %s mode:%d
 * EN: Tried to operate the menu although no menu is open: %s mode:%d */
const char x3_gEntryMenuNotOpenFormat[72] = "\xa5"
                                         "\xe1"
                                         "\xa5"
                                         "\xcb"
                                         "\xa5"
                                         "\xe5"
                                         "\xa1"
                                         "\xbc"
                                         "\xa4"
                                         "\xac"
                                         "\xb3"
                                         "\xab"
                                         "\xa4"
                                         "\xa4"
                                         "\xa4"
                                         "\xc6"
                                         "\xa4"
                                         "\xa4"
                                         "\xa4"
                                         "\xca"
                                         "\xa4"
                                         "\xa4"
                                         "\xa4"
                                         "\xce"
                                         "\xa4"
                                         "\xcb"
                                         "\xa1"
                                         "\xa2"
                                         "\xa5"
                                         "\xe1"
                                         "\xa5"
                                         "\xcb"
                                         "\xa5"
                                         "\xe5"
                                         "\xa1"
                                         "\xbc"
                                         "\xc1"
                                         "\xe0"
                                         "\xba"
                                         "\xee"
                                         "\xa4"
                                         "\xf2"
                                         "\xa4"
                                         "\xb7"
                                         "\xa4"
                                         "\xe8"
                                         "\xa4"
                                         "\xa6"
                                         "\xa4"
                                         "\xc8"
                                         "\xa4"
                                         "\xb7"
                                         "\xa4"
                                         "\xde"
                                         "\xa4"
                                         "\xb7"
                                         "\xa4"
                                         "\xbf"
                                         " %s mode:%d";

const char x3_gEntryFaceCountAssert[56] = "pInput->nFaceNum < (int)NUM_OF(pInput->anFaceList)";

const int x3_gEntryQueueDefaultBlock[6] = {5, 0, 0, 0, 128, 0};

const int x3_gEntryQueuePrimaryBlock[6] = {7, 0, 0, 0, 128, 0};

const int x3_gEntryQueueAlternateBlock[6] = {0, 0, 0, 0, 128, 0};

s32 x3_sceneEnter();

/* Clears the battle source table, then runs battleEntryHandlerSelect(0) and sceneEnter. */
void x3_battleSourceTableInit(void) {
    extern BattleSourceTable x3_gBattleSourceTable;
    memset(&x3_gBattleSourceTable, 0, sizeof(BattleSourceTable));
    x3_battleEntryHandlerSelect(0);
    x3_sceneEnter();
}

s32 x3_mainCallbackHookClear();

/* Clears the battle source table, then clears the main callback hook. */
void x3_battleSourceTableInitWithCallback(void) {
    extern BattleSourceTable x3_gBattleSourceTable;
    memset(&x3_gBattleSourceTable, 0, sizeof(BattleSourceTable));
    x3_mainCallbackHookClear();
}

/* Runs the battle source callbacks for the pad record padState: the enter hook, then the second hook once the actor is
 * settled. */
void x3_battleSourceCallbacksRun(void *padState) {
    extern BattleSourceTable x3_gBattleSourceTable;
    extern s32 x3_roboActorIsManual(BattleActor * actor);
    extern s32 x3_seReleaseIfReady(void);
    extern s32 x3_faceCutInsAllFree(void);
    extern s32 x3_mainGetStatusB(void);

    if (x3_gBattleSourceTable.entryEnabled == 0) {
        return;
    }
    if (padState == 0) {
        x3_assertFailed(x3_gEntryPadName, x3_gBattleEntrySourceFile, 210);
    }
    if (x3_gBattleSourceTable.currentActor == 0) {
        return;
    }
    if (x3_roboActorIsManual(x3_gBattleSourceTable.currentActor) == 0) {
        return;
    }
    if (x3_gBattleSourceTable.callbacks->onActorEnter != 0) {
        x3_gBattleSourceTable.callbacks->onActorEnter(x3_gBattleSourceTable.currentActor);
    }
    if (x3_gBattleSourceTable.callbacks->onActorSecond == 0) {
        x3_assertFailed(x3_gEntryMenuInputExpr, x3_gBattleEntrySourceFile, 237);
    }
    if (x3_gBattleSourceTable.currentActor->execRequested != 0) {
        return;
    }
    if (x3_seReleaseIfReady() == 0) {
        return;
    }
    if (x3_faceCutInsAllFree() == 0) {
        return;
    }
    if (x3_mainGetStatusB() == 0) {
        return;
    }
    x3_gBattleSourceTable.callbacks->onActorSecond(x3_gBattleSourceTable.currentActor, padState);
}

s32 x3_padPressedAll();
s32 x3_padHeldAll();
s32 x3_battleMessageIsOpen();
s32 x3_battleMessageAdvance();
s32 x3_partyPanelsSetDisplayMode();
s32 x3_roboOrderCursorKey();

/* Reads the pad record of the message window text (the seVoice name is a leftover label: no voice plays here): while
 * the message is enabled, a press of the 0x800, 0x20 or 0x40 buttons advances the text. The playback flag is set while
 * the held buttons 4 or 1 are down. */
void x3_battleMessageUpdateFlags(s32 padButtonsRecord) {
    s32 voiceUnitSlot;
    voiceUnitSlot = x3_roboOrderCursorKey();
    x3_roboBattleUnitGet(voiceUnitSlot, x3_gBattleEntrySourceFile, 0x107);
    if (padButtonsRecord == 0) {
        return;
    }
    if (x3_battleMessageIsOpen() != 0) {
        if ((x3_padPressedAll(padButtonsRecord, 0x800) != 0) || (x3_padPressedAll(padButtonsRecord, 0x20) != 0) ||
            (x3_padPressedAll(padButtonsRecord, 0x40) != 0)) {
            x3_battleMessageAdvance();
        }
    }
    if ((x3_padHeldAll(padButtonsRecord, 4) != 0) || (x3_padHeldAll(padButtonsRecord, 1) != 0)) {
        x3_partyPanelsSetDisplayMode(1);
        return;
    }
    x3_partyPanelsSetDisplayMode(0);
}

s32 x3_mainFrameUpdate();

/* Calls mainFrameUpdate. */
void x3_entryCancelCurrent(void) {
    x3_mainFrameUpdate();
}

/* Enters a battle actor as the current actor. A settled actor is bound to its unit and handler 1 runs; otherwise the
 * think routine takes it and handler 0 runs. */
void x3_roboActorStartEntry(BattleActor *actor) {
    extern BattleSourceTable x3_gBattleSourceTable;
    extern s32 x3_targetPanelInfoLevelSet(s32 mode);
    extern s32 x3_partyPanelsSetDisplayMode(s32 flag);
    extern void x3_mainClearPackStateA(void);
    extern void x3_mainSequenceStart(void);
    extern s32 x3_unitGetCommandUnitIndex(BattleActor * actor);
    extern s32 x3_battleSlotHasUnitHandle(s32 unitIndex);
    extern s32 x3_battleActorFirstOpponentSlot(BattleActor * actor);
    extern s32 x3_battleCameraShotSet(s32, BattleActor *, void *, const char *, s32);
    extern void x3_roboScriptEnqueueRequest(const char *text, s32 mode, BattleActor *target, s32 firstArg, s32 secondArg);
    void *battleUnit;

    x3_gBattleSourceTable.currentActor = actor;
    x3_gBattleSourceTable.entryEnabled = 1;
    x3_gBattleSourceTable.actorSettled = 0;
    x3_gBattleSourceTable.actorEntryStarted = 0;
    x3_publishMaskSet(1);
    x3_targetPanelInfoLevelSet(2);
    x3_partyPanelsSetDisplayMode(0);
    x3_esHudSetDamageNumbersLayer(1);
    if (x3_roboActorIsManual(actor) != 0) {
        x3_gBattleSourceTable.actorSettled = 1;
        x3_mainClearPackStateA();
        x3_mainSequenceStart();
        actor->targetSlot = x3_unitGetCommandUnitIndex(actor);
        if (x3_battleSlotHasUnitHandle(actor->targetSlot) == 0) {
            x3_battleActorStoreAndRefresh(actor, x3_battleActorFirstOpponentSlot(actor));
        }
        battleUnit = x3_roboBattleUnitGet(actor->targetSlot, x3_gBattleEntrySourceFile, 337);
        x3_battleCameraShotSet(1, actor, battleUnit, x3_gBattleEntrySourceFile, 337);
        x3_battleEntryHandlerSelect(1);
    } else {
        x3_roboScriptEnqueueRequest(x3_gEntryThinkName, 1, x3_gBattleSourceTable.currentActor, 0, 0);
        x3_battleEntryHandlerSelect(0);
    }
}

/* Ends the battle entry: clears the playback, the entry sub-states and the actor flags of the source table, then
 * selects handler 0. */
void x3_battleSourceEntryEnd(void) {
    extern BattleSourceTable x3_gBattleSourceTable;
    BattleSourceTable *sourceTable;
    extern void x3_targetPanelInfoLevelSet(s32);
    extern void x3_mainActorPrepare(void);
    extern void x3_esHudSetCommandListLayer(s32);
    extern void x3_esHudSetGaugeLayer(s32);
    extern void x3_esHudSetEffectPoolLayer(s32);
    extern void x3_esHudSetKeyGuideLayer(s32);
    extern void x3_esHudSetSheetFrameLayer(s32);
    extern void x3_esHudSetUnitPanelLayer(s32, s32);
    extern void x3_battleEntryHandlerSelect(s32);

    x3_targetPanelInfoLevelSet(0);
    sourceTable = &x3_gBattleSourceTable;
    x3_partyPanelsSetDisplayMode(0);
    x3_mainActorPrepare();
    x3_esHudSetCommandListLayer(0);
    x3_esHudSetEffectPoolLayer(0);
    x3_esHudSetKeyGuideLayer(0);
    x3_esHudSetSheetFrameLayer(0);
    x3_esHudSetGaugeLayer(0);
    x3_esHudSetUnitPanelLayer(5, 0);
    sourceTable->currentActor = 0;
    sourceTable->entryEnabled = 0;
    sourceTable->actorSettled = 0;
    sourceTable->actionStarted = 0;
    x3_battleEntryHandlerSelect(0);
}

void x3_publishEntryRecords(void);
s32 x3_counterBoxReset();

/* Publishes the entry records, then runs counterBoxReset. */
void x3_publishEntryRecordsAndSync(void) {
    x3_publishEntryRecords();
    x3_counterBoxReset();
}

void x3_entryTeardown(void);
s32 x3_effectPoolResetCounters();

/* Resets the effect pool counters, then tears the entry down. */
void x3_entryDrainThenTeardown(void) {
    x3_effectPoolResetCounters();
    x3_entryTeardown();
}

/* 1 when the battle menu is open: the source entry is enabled and its actor has settled, else 0. */
s32 x3_battleMenuIsOpen(void) {
    extern BattleSourceTable x3_gBattleSourceTable;
    BattleSourceTable *sourceTable = &x3_gBattleSourceTable;

    if (sourceTable->entryEnabled != 0) {
        if (sourceTable->actorSettled != 0) {
            return 1;
        }
    }
    return 0;
}

s32 x3_publishMaskSet();

/* Calls publishMaskSet. */
void x3_entryStopWait(void) {
    x3_publishMaskSet();
}

void x3_battleSlotsAndVoiceClear(void);
s32 x3_entryCaptionHide();
s32 x3_entryLabelSlotsReset();

/* Clears the battle slots and the voice, resets the voice slots and stops the current scene entry. */
void x3_entryTeardown(void) {
    x3_battleSlotsAndVoiceClear();
    x3_entryLabelSlotsReset();
    x3_entryCaptionHide();
}

s32 x3_entryCaptionShow();

/* Starts the entry with the text. sideMode is 2 for a player actor, 1 for an enemy actor and 0 without an actor. */
void x3_battleEntryStartWithMode(const char *text, BattleActor *actor, s32 actionFlags) {
    s32 sideMode;

    sideMode = 0;
    if (actor != 0) {
        sideMode = 2;
        if (x3_roboCurrentIsPlayer(actor) == 0) {
            sideMode = 1;
        }
    }
    x3_entryCaptionShow(text, actionFlags, sideMode);
}

/* Starts the entry with the text and no actor. */
void x3_battleEntryStartDefault(const char *text) {
    x3_battleEntryStartWithMode(text, 0, 0);
}

s32 x3_labelSlotBindActor(s32);

/* For an enemy actor, passes its owner's battle unit handle (0 without an owner) to labelSlotBindActor. */
void x3_notifyOwnerHandle(EntryActor *actor) {
    s32 ownerHandle;
    EntryOwner *owner;

    if (x3_roboCurrentIsEnemy((BattleActor *)actor) == 0) {
        return;
    }
    owner = actor->owner;
    ownerHandle = 0;
    if (owner != 0) {
        ownerHandle = owner->battleUnitHandle;
    }
    x3_labelSlotBindActor(ownerHandle);
}

s32 x3_hitReadoutShowTotal();
s32 x3_hitReadoutSetTotal(s32, s32, s32);

/* Sets up the record queue and submits the queued amount and value. */
void x3_battleUnitSubmitQueuedValue(s32 unused, s32 queuedAmount, s32 queuedValue) {
    x3_hitReadoutShowTotal();
    x3_hitReadoutSetTotal(queuedAmount, queuedValue, 0);
}

/* Submits the damage and recovery numbers of actor (the motion submit) at the given rate: a non-negative rate submits
 * it plain and services the queue, a negative rate submits a release. A queued count of at least 1 is submitted last.
 */
void x3_battleActorDamageNumberSubmit(BattleActor *actor, s32 modeMask, s32 queuedCount, s32 queuedValue,
                                   s32 queueSetupRequest, s32 submitRate, s32 serviceLimit) {
    extern s32 x3_damageNumberSubmitPlain(struct XenoActor * motion, s32 rate, s32 mode);
    extern s32 x3_hitReadoutSetPair(s32 delta, s32 limit);
    extern s32 x3_damageNumberSubmitTeal(struct XenoActor * motion, s32 rate, s32 mode, s32 ticks);
    s32 submitMode;
    struct XenoActor *motionActor;

    if (actor == 0) {
        x3_assertFailed(x3_gEntryDefenderName, x3_gBattleEntrySourceFile, 460);
    }
    submitMode = 0;
    if (modeMask & 4) {
        submitMode = 4;
    } else if (modeMask & 2) {
        submitMode = 2;
    }
    if (queueSetupRequest == 0) {
        x3_hitReadoutShowTotal();
    }
    if (submitRate >= 0) {
        motionActor = actor->battleUnit != 0 ? actor->battleUnit->motionActor : 0;
        x3_damageNumberSubmitPlain(motionActor, submitRate, submitMode);
        x3_hitReadoutSetPair(submitRate - serviceLimit, serviceLimit);
        if (queuedCount >= 1) {
            x3_hitReadoutSetTotal(queuedCount, queuedValue, 0);
        }
    } else {
        submitRate = submitRate < 0 ? -submitRate : submitRate;
        motionActor = actor->battleUnit != 0 ? actor->battleUnit->motionActor : 0;
        x3_damageNumberSubmitTeal(motionActor, submitRate, submitMode, 4);
        if (queuedCount >= 1) {
            x3_hitReadoutSetTotal(queuedCount, queuedValue, 0);
        }
    }
}

s32 x3_ownerModeRequest(s32, s32);

/* Asks the owner for mode 1 once per actor (the mode1Requested flag); returns the flag. */
s32 x3_requestOwnerMode1(EntryActor *actor) {
    s32 requestDone;
    s32 ownerHandle;
    EntryOwner *owner;

    requestDone = actor->mode1Requested;
    if (requestDone == 0) {
        owner = actor->owner;
        ownerHandle = 0;
        if (owner != 0) {
            ownerHandle = owner->battleUnitHandle;
        }
        x3_ownerModeRequest(ownerHandle, 1);
        requestDone = 1;
        actor->mode1Requested = 1;
    }
    return requestDone;
}

/* Asks the owner for mode 4 once per actor (the mode4Requested flag); returns the flag. */
s32 x3_requestOwnerMode4(EntryActor *actor) {
    s32 requestDone;
    s32 ownerHandle;
    EntryOwner *owner;

    requestDone = actor->mode4Requested;
    if (requestDone == 0) {
        owner = actor->owner;
        ownerHandle = 0;
        if (owner != 0) {
            ownerHandle = owner->battleUnitHandle;
        }
        x3_ownerModeRequest(ownerHandle, 4);
        requestDone = 1;
        actor->mode4Requested = 1;
    }
    return requestDone;
}

s32 x3_damageNumberSubmitTeal(s32);

/* Releases the owner's battle unit handle (0 without an owner). */
void x3_actorOwnerHandleRelease(EntryActor *actor) {
    s32 ownerHandle;
    EntryOwner *owner;

    owner = actor->owner;
    ownerHandle = 0;
    if (owner != 0) {
        ownerHandle = owner->battleUnitHandle;
    }
    x3_damageNumberSubmitTeal(ownerHandle);
}

s32 planeRingSetFlag2000();

/* Runs planeRingSetFlag2000 (shows the battle caption box). */
void x3_battleCaptionBoxShow(void) {
    planeRingSetFlag2000();
}

s32 x3_esHudSetDamageNumbersLayer(s32);
s32 x3_hitReadoutHide();

/* Runs esHudSetDamageNumbersLayer for entry slot sets 0 and 1, then clears the voice state. */
void x3_battleSlotsAndVoiceClear(void) {
    x3_esHudSetDamageNumbersLayer(0);
    x3_esHudSetDamageNumbersLayer(1);
    x3_hitReadoutHide();
}

/* Publishes the record of one battle unit slot that holds a handle, as record 5. */
void x3_publishEntryRecord(s32 battleUnitSlot) {
    extern s32 x3_sceneSlotRecordApply();
    extern s32 x3_esHudSetUnitPanelLayer();
    extern s32 x3_battleUnitSnapshotFill();
    s32 unitSnapshot[UNIT_SNAPSHOT_WORDS];
    BattleActor *battleUnitHandle;

    if (battleUnitSlot != -1) {
        battleUnitHandle = x3_roboBattleUnitGet(battleUnitSlot, x3_gBattleEntrySourceFile, 0x219);
        if (x3_battleActorHasUnitHandle(battleUnitHandle) != 0) {
            x3_battleUnitSnapshotFill(&unitSnapshot[0], battleUnitHandle);
            x3_sceneSlotRecordApply(5, &unitSnapshot[0]);
            x3_esHudSetUnitPanelLayer(5, 1);
        }
    }
}

void x3_esHudSetCounterBoxLayer();
void x3_publishedCountSet();
s32 x3_roboRemainingEnemiesGet();
s32 x3_roboUnitTblIndexFind();

/* Publishes the records of the four battle unit slots that hold a handle, then the remaining enemy count. */
void x3_publishEntryRecords(void) {
    extern void x3_sceneSlotRecordApply();
    extern void x3_esHudSetUnitPanelLayer();
    extern void x3_battleUnitSnapshotFill();
    s32 unitSnapshot[UNIT_SNAPSHOT_WORDS];
    s32 unitSlotCursor;
    s32 battleUnitSlot;
    BattleActor *battleUnitHandle;
    s32 unitActorSlot;
    s32 recordId;
    s32 publishedCount;

    unitSlotCursor = 0;
    do {
        battleUnitSlot = unitSlotCursor;
        unitSlotCursor += 1;
        battleUnitHandle = x3_roboBattleUnitGet(battleUnitSlot, x3_gBattleEntrySourceFile, 0x22C);
        if (x3_battleActorHasUnitHandle(battleUnitHandle) != 0) {
            unitActorSlot = x3_roboUnitTblIndexFind(battleUnitHandle);
            x3_battleUnitSnapshotFill(&unitSnapshot[0], battleUnitHandle);
            recordId = unitActorSlot + 1;
            x3_sceneSlotRecordApply(recordId, &unitSnapshot[0]);
            x3_esHudSetUnitPanelLayer(recordId, 1);
        }
    } while (unitSlotCursor < 4);
    x3_esHudSetCounterBoxLayer(1);
    publishedCount = x3_roboRemainingEnemiesGet();
    x3_publishedCountSet(publishedCount);
}

/* Fills the entry info block of the battle source table from the owner's EP and maximum EP, clears the rest, then calls
 * esEnGaugeSetup. */
void x3_battleEntryInfoFromOwner(EntryActor *actor) {
    extern BattleSourceTable x3_gBattleSourceTable;
    extern const char x3_gEntryRoboName[];
    extern void x3_esEnGaugeSetup(s32 *);
    BattleSourceTable *sourceTable = &x3_gBattleSourceTable;
    s32 *entryInfoWords = (s32 *)&sourceTable->entryInfo;
    EntryOwner *owner;
    /* kept: the unused scratchBuffer sets the frame size of this function. */
    unsigned char scratchBuffer[32];

    if (actor == 0) {
        x3_assertFailed(x3_gEntryRoboName, x3_gBattleEntrySourceFile, 582);
    }
    memset(entryInfoWords, 0, sizeof(x3_gBattleSourceTable.entryInfo));
    owner = actor->owner;
    entryInfoWords[0] = (owner != 0 ? owner->stats : 0)->ep;
    entryInfoWords[1] = (owner != 0 ? owner->stats : 0)->maxEp;
    entryInfoWords[2] = 0;
    entryInfoWords[4] = 0;
    entryInfoWords[3] = 0;
    x3_esEnGaugeSetup(entryInfoWords);
}

/* Fills the entry info of the battle source table from the actor's unit: EP, the command queue with its names and
 * costs, and the last command commandId. */
void x3_battleEntryInfoFromActor(BattleActor *actor, s32 commandId) {
    extern BattleSourceTable x3_gBattleSourceTable;
    extern void x3_esEnGaugeSetup(BattleEntryInfo * info);
    BattleSourceTable *sourceTable;
    BattleEntryInfo *entryInfo;
    BattleUnitSide *battleUnit;
    RoboCommandInfo commandInfo;
    s32 i;

    sourceTable = &x3_gBattleSourceTable;
    entryInfo = &sourceTable->entryInfo;
    if (actor == 0) {
        x3_assertFailed(x3_gEntryRoboName, x3_gBattleEntrySourceFile, 604);
    }
    memset(entryInfo, 0, sizeof(BattleEntryInfo));
    battleUnit = actor->battleUnit;
    entryInfo->ep = (battleUnit != 0 ? battleUnit->stats : 0)->ep;
    entryInfo->maxEp = (battleUnit != 0 ? battleUnit->stats : 0)->maxEp;
    entryInfo->one = 1;
    entryInfo->commandIndex = actor->commandIndex;
    entryInfo->commandCount = actor->commandCount;
    for (i = 0; i < actor->commandCount; i++) {
        x3_queueGetCommandInfo(actor, actor->commands[i], &commandInfo);
        entryInfo->slots[i].name = commandInfo.name;
        entryInfo->slots[i].cost = commandInfo.cost;
    }
    x3_queueGetCommandInfo(actor, commandId, &commandInfo);
    entryInfo->lastName = commandInfo.name;
    entryInfo->lastCost = commandInfo.cost;
    x3_esEnGaugeSetup(entryInfo);
}

/* Runs a battle menu command for menuMode 0..3: 0 starts the actor entry, 1..3 reset to slots 2..4. Without an open
 * menu it prints the message. */
void x3_battleMenuCommandRun(BattleActor *actor, s32 menuMode) {
    extern void x3_battleResetToSlot(s32 actionSlot);
    extern void x3_startActorEntry(EntryActor * actor);

    if (x3_battleMenuIsOpen() == 0) {
        x3_debugLogSourcePosition(x3_gBattleEntrySourceFile, 631, x3_gEntryMenuNotOpenFormat, actor->name, menuMode);
        return;
    }
    if (menuMode == 0) {
        x3_seStartDefaultVoice(8);
        x3_startActorEntry((EntryActor *)actor);
    } else if (menuMode == 1) {
        x3_seStartDefaultVoice(2);
        x3_battleResetToSlot(2);
    } else if (menuMode == 2) {
        x3_seStartDefaultVoice(2);
        x3_battleResetToSlot(3);
    } else if (menuMode == 3) {
        x3_seStartDefaultVoice(2);
        x3_battleResetToSlot(4);
    }
}

/* Rebuilds the active source records from the robo order list: clears the ids, stores the id and record of every
 * ordered battle unit, then runs esHudSetSceneGroupsLayer(1), valueTableStorePrefix and
 * hudResetSceneGroupsAndDamageNumbers. */
void x3_battleActiveRecordsRebuild(void) {
    extern BattleSourceTable x3_gBattleSourceTable;
    extern const char x3_gEntryFaceCountAssert[56];
    extern s32 x3_roboOrderEntryKey(s32 orderEntryIndex);
    extern void x3_esHudSetSceneGroupsLayer(s32 flag);
    extern void x3_valueTableStorePrefix(s32 * ids);
    extern void x3_hudResetSceneGroupsAndDamageNumbers(void);
    BattleSourceTable *activeSourceTable = &x3_gBattleSourceTable;
    BattleSourceRecord *orderedUnit;
    s32 slotIndex;
    s32 orderEntryKey;
    s32 activeCount;

    activeSourceTable->activeRecordCount = 0;
    slotIndex = 10;
    do {
        activeSourceTable->activeSourceIds[slotIndex] = 0;
        slotIndex -= 1;
    } while (slotIndex >= 0);
    for (slotIndex = 0; slotIndex < x3_roboOrderGetCounter(); slotIndex++) {
        orderEntryKey = x3_roboOrderEntryKey(slotIndex);
        if (orderEntryKey != -1) {
            orderedUnit = x3_roboBattleUnitGet(orderEntryKey, x3_gBattleEntrySourceFile, 670);
            activeCount = activeSourceTable->activeRecordCount;
            if (activeCount >= BATTLE_SOURCE_ACTIVE_MAX) {
                x3_assertFailed(x3_gEntryFaceCountAssert, x3_gBattleEntrySourceFile, 672);
                activeCount = activeSourceTable->activeRecordCount;
            }
            activeSourceTable->activeSourceIds[activeCount] = orderedUnit->sourceId;
            activeSourceTable->activeSourceRecords[activeCount] = orderedUnit;
            activeSourceTable->activeRecordCount += 1;
        }
    }
    x3_esHudSetSceneGroupsLayer(1);
    x3_valueTableStorePrefix(activeSourceTable->activeSourceIds);
    x3_hudResetSceneGroupsAndDamageNumbers();
}

/* Calls pendingValueCommit with the index of every active source sourceRecord that is the given sourceRecord. */
void x3_battleSourceRecordCommitPending(BattleSourceRecord *sourceRecord) {
    extern BattleSourceTable x3_gBattleSourceTable;
    extern void x3_pendingValueCommit(s32);
    BattleSourceTable *sourceTable = &x3_gBattleSourceTable;
    s32 activeIndex;

    for (activeIndex = 0; activeIndex < sourceTable->activeRecordCount; activeIndex++) {
        if (sourceTable->activeSourceRecords[activeIndex] == sourceRecord) {
            x3_pendingValueCommit(activeIndex);
        }
    }
}

/* Marks every active source slot that holds the battle unit at unitSlot as used (slotMarkUsed). */
void x3_battleSourceMarkUnitSlots(s32 unitSlot) {
    extern BattleSourceTable x3_gBattleSourceTable;
    extern const char x3_gBattleEntrySourceFile[16];
    extern void x3_slotMarkUsed(s32);
    extern s32 x3_slotUsedFlagsClearAll(void);
    BattleSourceTable *sourceTable = &x3_gBattleSourceTable;
    void *battleUnit;
    s32 activeIndex;

    activeIndex = 0;
    battleUnit = x3_roboBattleUnitGet(unitSlot, x3_gBattleEntrySourceFile, 704);
    x3_slotUsedFlagsClearAll();
    if (sourceTable->activeRecordCount > 0) {
        do {
            if (sourceTable->activeSourceRecords[activeIndex] == battleUnit) {
                x3_slotMarkUsed(activeIndex);
            }
            activeIndex += 1;
        } while (activeIndex < sourceTable->activeRecordCount);
    }
}

s32 x3_slotEntryClear();

void x3_battleSourceRecordRelease(BattleSourceRecord *releasedRecord) {
    extern BattleSourceTable x3_gBattleSourceTable;
    BattleSourceTable *activeSourceTable = &x3_gBattleSourceTable;
    s32 activeIndex;
    BattleSourceRecord **activeSourceSlot;

    activeIndex = 0;
    if (activeSourceTable->activeRecordCount > 0) {
        activeSourceSlot = activeSourceTable->activeSourceRecords;
        do {
            if (*activeSourceSlot == releasedRecord) {
                x3_slotEntryClear(activeIndex, 4);
                *activeSourceSlot = 0;
            }
            activeIndex += 1;
            activeSourceSlot += 1;
        } while (activeIndex < activeSourceTable->activeRecordCount);
    }
}

/* Calls slotEntryClear(activeIndex, 2) for every active source sourceRecord that is the given sourceRecord. */
void x3_battleSourceRecordClearSlots(BattleSourceRecord *sourceRecord) {
    extern BattleSourceTable x3_gBattleSourceTable;
    BattleSourceTable *sourceTable = &x3_gBattleSourceTable;
    s32 activeIndex;

    for (activeIndex = 0; activeIndex < sourceTable->activeRecordCount; activeIndex++) {
        if (sourceTable->activeSourceRecords[activeIndex] == sourceRecord) {
            x3_slotEntryClear(activeIndex, 2);
        }
    }
}

/* Clears the source id list. */
void x3_battleSourceIdListClear(void) {
    extern EntrySourceIdList x3_gBattleSourceIdList;
    memset(&x3_gBattleSourceIdList, 0, sizeof(EntrySourceIdList));
}

/* Appends the record's source id to the source id list and to the active source table. */
void x3_appendEntryRecord(BattleSourceRecord *battleSourceRecord) {
    extern BattleSourceTable x3_gBattleSourceTable;
    extern EntrySourceIdList x3_gBattleSourceIdList;
    BattleSourceTable *activeSourceTable = &x3_gBattleSourceTable;
    EntrySourceIdList *sourceIdList = &x3_gBattleSourceIdList;
    BattleSourceRecord *appendedRecord = battleSourceRecord;
    s32 *sourceIdCountPtr;
    s32 sourceId;
    s32 newSourceIdCount;
    s32 updatedActiveCount;

    sourceIdCountPtr = &sourceIdList->sourceIdCount;
    sourceId = appendedRecord->sourceId;
    newSourceIdCount = *sourceIdCountPtr + 1;
    sourceIdList->sourceIds[*sourceIdCountPtr] = sourceId;
    *sourceIdCountPtr = newSourceIdCount;
    activeSourceTable->activeSourceRecords[activeSourceTable->activeRecordCount] = appendedRecord;
    activeSourceTable->activeSourceIds[activeSourceTable->activeRecordCount] = appendedRecord->sourceId;
    updatedActiveCount = activeSourceTable->activeRecordCount + 1;
    activeSourceTable->activeRecordCount = updatedActiveCount;
}

s32 x3_recordListFlush(s32 *, s32);

/* Flushes the source id list when it holds entries. */
void x3_flushRecordList(void) {
    extern EntrySourceIdList x3_gBattleSourceIdList;

    if (x3_gBattleSourceIdList.sourceIdCount > 0) {
        x3_recordListFlush(x3_gBattleSourceIdList.sourceIds, x3_gBattleSourceIdList.sourceIdCount);
    }
}

s32 x3_slotGlobalFadeFramesLeft();

/* 1 while slotGlobalFadeFramesLeft is positive. */
s32 x3_entryQueueHasItems(void) {
    return x3_slotGlobalFadeFramesLeft() > 0;
}

s32 x3_filterGlobalFadeInStart(const s32 *);

/* Flushes the default entry queue block. */
void x3_entryQueueFlushDefault(void) {
    x3_filterGlobalFadeInStart(x3_gEntryQueueDefaultBlock);
}

s32 x3_filterGlobalFadeAwayStart(const s32 *);

/* Flushes the alternate block when alternate is nonzero, else the primary block. */
void x3_entryQueueFlushSelected(s32 alternate) {
    if (alternate != 0) {
        x3_filterGlobalFadeAwayStart(x3_gEntryQueueAlternateBlock);
        return;
    }
    x3_filterGlobalFadeAwayStart(x3_gEntryQueuePrimaryBlock);
}

/* An empty hook. */
void x3_entryHookNoop(void) {}

/* Opens the action menu for actor: publishes its records, fills the menu texts of gEntryRecordTableA (19, 20, 21 or 22,
 * 5 and 4) and steps the pack to the state of the linked entry. */
void x3_battleActionMenuOpen(BattleActor *actor) {
    extern BattleSourceTable x3_gBattleSourceTable;
    extern s32 x3_gEntryRecordTableA[0x608 / 4];
    extern void x3_seStartDefaultVoice(s32 voice);
    extern void x3_esHudSetCommandListLayer(s32 flag);
    extern void x3_esHudSetGaugeLayer(s32 flag);
    extern void x3_esHudSetKeyGuideLayer(s32 flag);
    extern void x3_esHudSetSheetFrameLayer(s32 flag);
    extern void x3_battleActorFaceTargetUnit(BattleActor * actor, s32 mode);
    extern void x3_battleActorRequestSlotState(BattleActor * actor);
    extern void x3_setActorState(EntryActor * actor, s32 listKind);
    extern s32 x3_battleAnyItemReady(BattleActor * actor);
    extern s32 x3_battleActorIsSelectable(BattleActor * actor);
    extern s32 x3_unitGetLinkedIndex(BattleActor * actor, s32 entryStarted);
    extern s32 x3_roboModeIsActive(BattleActor * actor, s32 mode);
    extern s32 x3_roboParamCanStartMode(BattleActor * actor, s32 modeNumber);
    extern void x3_mainStepPackCurrent(s32 state);
    BattleSourceTable *activeSourceTable = &x3_gBattleSourceTable;
    BattleUnitSide *battleUnit;
    s32 modeFlag;
    u32 linkedIndex;
    s32 packState;
    s32 modeActive;
    s32 firstValue;

    x3_publishEntryRecords();
    x3_publishEntryRecord(actor->targetSlot);
    x3_battleSourceMarkUnitSlots(actor->targetSlot);
    x3_seStartDefaultVoice(4);
    x3_esHudSetCommandListLayer(1);
    x3_esHudSetKeyGuideLayer(1);
    x3_esHudSetSheetFrameLayer(1);
    x3_esHudSetGaugeLayer(1);
    activeSourceTable->actionStarted = 1;
    x3_battleActorFaceTargetUnit(actor, 0);
    x3_battleActorRequestSlotState(actor);
    x3_setActorState((EntryActor *)x3_gEntryRecordTableA, 0);
    x3_battleTextRecordAppendTemplate(x3_gEntryRecordTableA, 19, 1);
    activeSourceTable->textRecordIndex = -1;
    battleUnit = actor->battleUnit;
    if ((battleUnit != 0 ? battleUnit->stats : 0)->modeNumber > 0) {
        if ((battleUnit != 0 ? battleUnit->stats : 0)->activeMode > 0) {
            modeFlag =
                x3_roboModeIsActive(actor, 1) != 0 || x3_roboModeIsActive(actor, 2) != 0 || x3_roboModeIsActive(actor, 3) != 0;
            x3_battleTextRecordAppendTemplate(x3_gEntryRecordTableA, 22, modeFlag);
        } else {
            modeFlag = x3_roboParamCanStartMode(actor, 1) != 0 || x3_roboParamCanStartMode(actor, 2) != 0 ||
                       x3_roboParamCanStartMode(actor, 3) != 0;
            activeSourceTable->textRecordIndex = x3_battleTextRecordAppendTemplate(x3_gEntryRecordTableA, 21, modeFlag);
        }
    }
    firstValue = x3_battleAnyItemReady(actor);
    x3_battleTextRecordAppendTemplate(x3_gEntryRecordTableA, 20, firstValue);
    x3_battleTextRecordAppendTemplate(x3_gEntryRecordTableA, 5, 1);
    x3_battleTextRecordAppendTemplate(x3_gEntryRecordTableA, 4, x3_battleActorIsSelectable(actor));
    x3_battleEntryStateFlush(x3_gEntryRecordTableA);
    packState = 0;
    linkedIndex = x3_unitGetLinkedIndex(actor, activeSourceTable->actorEntryStarted);
    modeActive = (actor->battleUnit != 0 ? actor->battleUnit->stats : 0)->modeNumber > 0;
    switch (linkedIndex) {
    case 21:
    case 22:
        if ((actor->battleUnit != 0 ? actor->battleUnit->stats : 0)->modeNumber > 0) {
            packState = 1;
        }
        break;
    case 20: packState = modeActive + 1; break;
    case 5: packState = modeActive + 2; break;
    }
    x3_mainStepPackCurrent(packState);
}

/* Updates the action text record of gEntryRecordTableA for actor: the first text from the frame table, the second from
 * string 31 when the points are fixed (else 20), and the uses-flag from the mode checks. */
void x3_battleActionTextRecordUpdate(BattleActor *actor) {
    extern BattleSourceTable x3_gBattleSourceTable;
    extern const int x3_gEntryFrameTable[9];
    extern s32 x3_gEntryRecordTableA[0x608 / 4];
    extern s32 x3_roboParamCanStartMode(BattleActor * actor, s32 modeNumber);
    extern int x3_roboParamPointsAreFixed(BattleActor * actor);
    extern char *x3_stringTableEntryGet(s32 stringIndex);
    extern void x3_setBattleEntryRecord(BattleTextRecord * textRecords, s32 textRecordIndex, const char *firstText,
                                     const char *secondText, s32 thirdValue, s32 flaggedValue, s32 fallbackValue,
                                     s32 usesFlagValue);
    extern void x3_packAppendCallsModeA(BattleTextRecord * textRecords, s32 value);
    BattleSourceTable *activeSourceTable = &x3_gBattleSourceTable;
    BattleTextRecord *textRecords;
    s32 usesFlagValue;
    const char *firstText;
    const char *secondText;
    const int *frameTable;

    if (activeSourceTable->textRecordIndex == -1) {
        return;
    }
    usesFlagValue = 0;
    if (x3_roboParamCanStartMode(actor, 1) != 0 || x3_roboParamCanStartMode(actor, 2) != 0 ||
        x3_roboParamCanStartMode(actor, 3) != 0) {
        usesFlagValue = 1;
    }
    frameTable = x3_gEntryFrameTable;
    if (x3_roboParamPointsAreFixed(actor) != 0) {
        secondText = x3_stringTableEntryGet(31);
    } else {
        secondText = x3_stringTableEntryGet(20);
    }
    firstText = x3_stringTableEntryGet(frameTable[0]);
    textRecords = (BattleTextRecord *)x3_gEntryRecordTableA;
    x3_setBattleEntryRecord(textRecords, activeSourceTable->textRecordIndex, firstText, secondText, 0, frameTable[2], 0,
                         usesFlagValue);
    x3_packAppendCallsModeA(textRecords, x3_gEntryRecordTableA[0x600 / 4]);
}

/* Battle pad step of actor: button 0x40 steps the pack to 0; the group flags 0x80 and 0x20 and the held masks 0x1000
 * and 0x4000 pick a pack step. The unit index then moves within its side (0x8000, 0x2000), and button 0x20 restarts the
 * command chosen by the current pack field. */
void x3_roboTargetSelectByPad(BattleActor *actor, u8 *padRecordBytes) {
    extern s32 x3_padPressedAll(u8 * p, s32 mask);
    extern s32 x3_padDirectionPressedAll(u8 * p, s32 mask);
    extern s32 x3_padDirectionRepeatedAll(u8 * p, s32 mask);
    extern s32 x3_mainReadPackCurrentField(void);
    extern s32 x3_esHudSetEffectPoolLayer(s32 value);
    extern void x3_packDispatchUpdate(s32 step);
    extern s32 x3_battleTargetPickByDirection(s32 kind, s32 unitIndex, s32 lo, s32 hi, s32 unitIndexCopy);
    extern void x3_mainStepPackCurrent(s32 step);
    extern void x3_battleActorSideSlotRange(BattleActor * actor, s32 side, s32 * lo, s32 * hi);
    extern void x3_battleActorStoreAndRefresh(BattleActor * actor, s32 unitIndex);
    extern void x3_queueRestartWithValue(BattleActor * actor, s32 value);
    extern void x3_actorSetOwnerMode(s32 unit, s32 mode);
    extern void x3_unitSetLinkedIndex(BattleActor * actor, s32 linkedIndex);
    s32 sideFirstSlot;
    s32 sideEndSlot;
    s32 unitIndex;
    s32 linkedIndex;
    u16 groupRepeated;

    if (x3_padPressedAll(padRecordBytes, 0x40) != 0) {
        x3_mainStepPackCurrent(0);
        x3_seStartDefaultVoice(1);
    } else {
        groupRepeated = ((PadRecord *)padRecordBytes)->groupRepeated;
        if ((groupRepeated & 0x80) != 0) {
            x3_packDispatchUpdate(6);
            x3_seStartDefaultVoice(1);
        } else if ((groupRepeated & 0x20) != 0) {
            x3_packDispatchUpdate(5);
            x3_seStartDefaultVoice(1);
        } else if (x3_padDirectionRepeatedAll(padRecordBytes, 0x1000) != 0) {
            x3_packDispatchUpdate(1);
            x3_seStartDefaultVoice(1);
        } else if (x3_padDirectionRepeatedAll(padRecordBytes, 0x4000) != 0) {
            x3_packDispatchUpdate(2);
            x3_seStartDefaultVoice(1);
        }
    }
    unitIndex = actor->targetSlot;
    x3_battleActorSideSlotRange(actor, 1, &sideFirstSlot, &sideEndSlot);
    if (x3_padDirectionPressedAll(padRecordBytes, 0x8000)) {
        unitIndex = x3_battleTargetPickByDirection(3, unitIndex, sideFirstSlot, sideEndSlot, unitIndex);
    } else if (x3_padDirectionPressedAll(padRecordBytes, 0x2000)) {
        unitIndex = x3_battleTargetPickByDirection(4, unitIndex, sideFirstSlot, sideEndSlot, unitIndex);
    }
    if (actor->targetSlot != unitIndex) {
        x3_battleActorStoreAndRefresh(actor, unitIndex);
        x3_battleCameraShotSet(1, actor, x3_roboBattleUnitGet(actor->targetSlot, x3_gBattleEntrySourceFile, 1003),
                            x3_gBattleEntrySourceFile, 1003);
        x3_seStartDefaultVoice(1);
        x3_publishEntryRecords();
        x3_publishEntryRecord(actor->targetSlot);
        x3_battleSourceMarkUnitSlots(actor->targetSlot);
    }
    x3_esHudSetEffectPoolLayer(1);
    x3_actorSetOwnerMode(x3_roboBattleUnitGet(actor->targetSlot, x3_gBattleEntrySourceFile, 1013), 0);
    linkedIndex = x3_mainReadPackCurrentField();
    x3_unitSetLinkedIndex(actor, linkedIndex);
    if (x3_padPressedAll(padRecordBytes, 0x20)) {
        switch (linkedIndex) {
        case 19:
            x3_seStartDefaultVoice(2);
            x3_battleResetToSlot(2);
            break;
        case 20:
            x3_seStartDefaultVoice(2);
            x3_battleResetToSlot(5);
            break;
        case 21:
            x3_seStartDefaultVoice(2);
            x3_battleResetToSlot(3);
            break;
        case 22:
            x3_seStartDefaultVoice(2);
            x3_battleResetToSlot(4);
            break;
        case 23:
            x3_seStartDefaultVoice(2);
            x3_battleResetToSlot(7);
            break;
        case 5:
            x3_seStartDefaultVoice(2);
            x3_queueRestartWithValue(actor, 5);
            x3_seStartDefaultVoice(5);
            x3_battleSourceEntryEnd();
            break;
        case 4:
            x3_seStartDefaultVoice(2);
            x3_queueRestartWithValue(actor, 4);
            x3_seStartDefaultVoice(5);
            x3_battleSourceEntryEnd();
            break;
        default: x3_seStartDefaultVoice(3); break;
        }
    }
}

/* Follows jtbl_00ABB2B0, the jump table of roboTargetSelectByPad. */
const char x3_gEntryAnimaLevelAssert[64] = "0 <= RPARAM(pCurrent)->animaLv && RPARAM(pCurrent)->animaLv < 4";

const int x3_gEntryKindTable[12] = {0, 4, 2, 4, 13, 1, 4, 13, 1, 0, 4, 2};

const char x3_gEntryRoboZeroName[8] = "pRobo0";

/* JP: 作戦設定 %d:%d %d%d
 * EN: Strategy setting %d:%d %d%d */
const char x3_gEntryStrategyFormat[24] = "\xba"
                                      "\xee"
                                      "\xc0"
                                      "\xef"
                                      "\xc0"
                                      "\xdf"
                                      "\xc4"
                                      "\xea"
                                      " %d:%d %d%d";

/* The handlers of the battle menu: read as eight rows of three pointers (open, per frame, pad), see
 * battleEntryHandlerSelect; the [12][2] declaration only fixes the size. */
void x3_entryHookNoop(void);
void x3_entryPublishCurrent(s32 battleUnitHandle);
void x3_battleActionMenuOpen(BattleActor *actor);
void x3_battleActionTextRecordUpdate(BattleActor *actor);
void x3_roboTargetSelectByPad(BattleActor *actor, u8 *slot);
void x3_battleCommandMenuBuild(BattleActor *commandUnit);
void x3_battleCommandMenuPadStep(BattleActor *actor, s32 padButtonsRecord);
void x3_battleAnimaMenuOpen(BattleActor *actor);
void x3_battleRestartMenuPadStep(BattleActor *actor, s32 padButtonsRecord);
void x3_battleSpecialMenuOpen(BattleActor *actor);
void x3_battleQueueRestartPadStep(BattleActor *actor, s32 padButtonsRecord);
void x3_battleItemMenuOpen(BattleActor *actor);
void x3_battleActionKindPadStep(BattleActor *actor, PadRecord *padRecord);
void x3_battleActionTargetPadStep(BattleActor *actor, void *flagBlock);
void x3_battleStrategyMenuBuild(EntryActor *actor);
void x3_battleStrategyPadStep(EntryActor *actor, s32 pad);

void (*const x3_gEntryHandlerTable[12][2])() = {
    {0, 0},
    {x3_entryHookNoop, x3_battleActionMenuOpen},
    {x3_battleActionTextRecordUpdate, x3_roboTargetSelectByPad},
    {x3_battleCommandMenuBuild, 0},
    {x3_battleCommandMenuPadStep, x3_battleAnimaMenuOpen},
    {0, x3_battleRestartMenuPadStep},
    {x3_battleSpecialMenuOpen, 0},
    {x3_battleQueueRestartPadStep, x3_battleItemMenuOpen},
    {0, x3_battleActionKindPadStep},
    {x3_entryPublishCurrent, 0},
    {x3_battleActionTargetPadStep, x3_battleStrategyMenuBuild},
    {0, x3_battleStrategyPadStep},
};

const char x3_gEntryMenuCountAssert[56] = "pConstructor->nNum < (int)NUM_OF(pConstructor->aMenu)";

void x3_setActorState(EntryActor *actor, s32 listKind);
s32 x3_battleTextRecordAppend(BattleTextRecordTable *table, const char *firstText, const char *secondText, s32 thirdValue,
                           s32 flaggedValue, s32 fallbackValue, s32 usesFlagValue);
s32 x3_battleEntryStateFlush(EntryActor *actor);

/* Builds the command menu of commandUnit in gEntryRecordTableB: each command from 6 up to 12 (up to 9 for a player)
 * that has a technique becomes a text record, then the table is finished. */
void x3_battleCommandMenuBuild(BattleActor *commandUnit) {
    extern BattleSourceTable x3_gBattleSourceTable;
    extern s32 x3_gEntryRecordTableB[0x608 / 4];
    BattleSourceTable *activeSourceTable = &x3_gBattleSourceTable;
    RoboCommandInfo commandInfo;
    s32 commandId;
    s32 commandEnd;

    x3_setActorState((EntryActor *)x3_gEntryRecordTableB, 1);
    commandId = 6;
    commandEnd = 0xC;
    if (x3_roboCurrentIsPlayer(activeSourceTable->currentActor) != 0) {
        commandEnd = 9;
    }
    for (; commandId < commandEnd; commandId++) {
        x3_queueGetCommandInfo(commandUnit, commandId, &commandInfo);
        if (commandInfo.hasTech != 0) {
            x3_battleTextRecordAppend(x3_gEntryRecordTableB, commandInfo.name, commandInfo.secondText, commandInfo.cost,
                                   commandId, 0, commandInfo.affordable);
        }
    }
    x3_battleEntryStateFlush((EntryActor *)x3_gEntryRecordTableB);
}

/* Command menu pad step of actor: the masks 0x1000 and 0x4000 pick a pack step; button 0x20 queues the current field's
 * command when a command is affordable; button 0x8 ends the entry; button 0x40 pops the queue, or re-enters the command
 * list when it is empty. */
void x3_battleCommandMenuPadStep(BattleActor *actor, s32 padButtonsRecord) {
    extern void x3_battleEntryHandlerSelect(s32 commandId);
    RoboCommandInfo commandInfo;
    u32 currentPackField;
    s32 commandIndex;
    s32 found;

    currentPackField = x3_mainReadPackCurrentField();
    if (x3_padDirectionRepeatedAll(padButtonsRecord, 0x1000) != 0) {
        x3_packDispatchUpdate(1);
        x3_seStartDefaultVoice(1);
    } else if (x3_padDirectionRepeatedAll(padButtonsRecord, 0x4000) != 0) {
        x3_packDispatchUpdate(2);
        x3_seStartDefaultVoice(1);
    }
    x3_battleEntryInfoFromActor(actor, currentPackField);
    x3_actorSetOwnerMode(x3_roboBattleUnitGet(actor->targetSlot, x3_gBattleEntrySourceFile, 0x45A), 0);
    if (x3_padPressedAll(padButtonsRecord, 0x20) != 0) {
        if (currentPackField == 0) {
            x3_seStartDefaultVoice(3);
            return;
        }
        x3_seStartDefaultVoice(2);
        x3_seStartDefaultVoice(0x26);
        x3_queuePush(actor, currentPackField);
        found = 0;
        for (commandIndex = 6; commandIndex < 0xC; commandIndex++) {
            x3_queueGetCommandInfo(actor, commandIndex, &commandInfo);
            if (commandInfo.affordable != 0) {
                found = 1;
                break;
            }
        }
        if (found == 0) {
            x3_queueAssertNotEmptyAndFlag(actor);
            x3_seStartDefaultVoice(5);
            x3_battleSourceEntryEnd();
            return;
        }
        x3_battleEntryHandlerSelect(2);
        return;
    }
    if (x3_padPressedAll(padButtonsRecord, 0x8) != 0) {
        if (x3_queueIsEmpty(actor) == 0) {
            x3_seStartDefaultVoice(5);
            x3_battleSourceEntryEnd();
            x3_queueAssertNotEmptyAndFlag(actor);
        }
    } else if (x3_padPressedAll(padButtonsRecord, 0x40) != 0) {
        x3_seStartDefaultVoice(8);
        if (x3_queueIsEmpty(actor) == 0) {
            x3_battleEntryInfoFromActor(actor, 0);
            x3_queuePop(actor);
            x3_battleEntryHandlerSelect(2);
            return;
        }
        x3_battleEntryInfoFromOwner(actor);
        x3_mainActorPrepare();
        x3_battleEntryHandlerSelect(1);
    }
}

/* Opens the Anima menu of actor (the mode menu): texts 0xC to 0xE for the modes its owner has, then the table is
 * finished. */
void x3_battleAnimaMenuOpen(BattleActor *actor) {
    extern void x3_battleCameraShotSet(s32, void *, void *, const char *, s32);
    extern u8 x3_gEntryRecordTableB[0x608];
    extern s32 x3_roboParamCanStartMode(BattleActor * actor, s32 mode);
    void *battleUnit;

    battleUnit = x3_roboBattleUnitGet(actor->targetSlot, x3_gBattleEntrySourceFile, 0x4A8);
    x3_battleCameraShotSet(0xE, actor, battleUnit, x3_gBattleEntrySourceFile, 0x4A8);
    x3_battleActorFaceHome(actor, 1);
    x3_battleActorRequestSlotState(actor);
    x3_setActorState((EntryActor *)x3_gEntryRecordTableB, 5);
    if ((((EntryActor *)actor)->owner != 0 ? ((EntryActor *)actor)->owner->stats : 0)->modeNumber > 0) {
        x3_battleTextRecordAppendTemplate(x3_gEntryRecordTableB, 0xC, x3_roboParamCanStartMode(actor, 1));
    }
    if ((((EntryActor *)actor)->owner != 0 ? ((EntryActor *)actor)->owner->stats : 0)->modeNumber >= 2) {
        x3_battleTextRecordAppendTemplate(x3_gEntryRecordTableB, 0xD, x3_roboParamCanStartMode(actor, 2));
    }
    if ((((EntryActor *)actor)->owner != 0 ? ((EntryActor *)actor)->owner->stats : 0)->modeNumber >= 3) {
        x3_battleTextRecordAppendTemplate(x3_gEntryRecordTableB, 0xE, x3_roboParamCanStartMode(actor, 3));
    }
    x3_battleEntryStateFlush((EntryActor *)x3_gEntryRecordTableB);
}

u32 x3_mainReadPackCurrentField(void);
s32 x3_padDirectionRepeatedAll(s32 padButtonsRecord, s32 mask);
void x3_packDispatchUpdate(s32 mode);
void x3_battleSourceEntryEnd(void);
void x3_startActorEntry(EntryActor *actor);

/* Restart menu pad step of actor: 0x1000 and 0x4000 pick a pack step; button 0x20 restarts the queue with the current
 * pack field when it is 0xC to 0xE; button 0x40 starts the actor entry. */
void x3_battleRestartMenuPadStep(BattleActor *actor, s32 padButtonsRecord) {
    u32 currentPackField;

    currentPackField = x3_mainReadPackCurrentField();
    if (x3_padDirectionRepeatedAll(padButtonsRecord, 0x1000) != 0) {
        x3_packDispatchUpdate(1);
        x3_seStartDefaultVoice(1);
        return;
    }
    if (x3_padDirectionRepeatedAll(padButtonsRecord, 0x4000) != 0) {
        x3_packDispatchUpdate(2);
        x3_seStartDefaultVoice(1);
        return;
    }
    if (x3_padPressedAll(padButtonsRecord, 0x20) != 0) {
        if (currentPackField >= 0xF) {
            return;
        }
        if (currentPackField < 0xC) {
            return;
        }
        x3_queueRestartWithValue(actor, currentPackField);
        x3_seStartDefaultVoice(2);
        x3_seStartDefaultVoice(5);
        x3_battleSourceEntryEnd();
        return;
    }
    if (x3_padPressedAll(padButtonsRecord, 0x40) == 0) {
        return;
    }
    x3_seStartDefaultVoice(8);
    x3_startActorEntry((EntryActor *)actor);
}

void x3_mainStepPackCurrent(s32 packIndex);

/* Opens the special attack menu of actor (the key menu): the key records (three for a battleKey below 0x12, else one)
 * are appended with their two texts, level and mode-active flag, then the pack steps to the active mode. */
void x3_battleSpecialMenuOpen(BattleActor *actor) {
    extern s32 x3_gEntryRecordTableB[0x608 / 4];
    extern s32 x3_battleCameraShotSet(s32, void *, void *, const char *, s32);
    extern s32 x3_roboKeySpecialTechGet(BattleActor * actor, s32 index);
    extern s32 x3_roboModeIsActive(BattleActor * actor, s32 index);
    extern s32 x3_specialAttackLevelGet(s32 battleKey, s32 record);
    extern s8 *x3_battleSpecialEntryTextGet(s32 record, s32 which);
    BattleStats *stats;
    void *battleUnit;
    s32 keyCount;
    s32 entryIndex;
    s32 keyRecord;
    s32 level;
    s32 modeIsActive;
    s8 *firstText;
    s8 *secondText;
    s32 modeOk;

    keyCount = 1;
    battleUnit = x3_roboBattleUnitGet(actor->targetSlot, x3_gBattleEntrySourceFile, 0x4EE);
    x3_battleCameraShotSet(0xF, actor, battleUnit, x3_gBattleEntrySourceFile, 0x4EE);
    x3_battleActorFaceHome(actor, 1);
    x3_battleActorRequestSlotState(actor);
    stats = 0;
    if (actor->battleUnit != 0) {
        stats = actor->battleUnit->stats;
    }
    modeOk = stats->activeMode >= 0;
    if (modeOk) {
        stats = 0;
        if (actor->battleUnit != 0) {
            stats = actor->battleUnit->stats;
        }
        modeOk = stats->activeMode < 4;
    }
    if (!modeOk) {
        x3_assertFailed(x3_gEntryAnimaLevelAssert, x3_gBattleEntrySourceFile, 0x4F4);
    }
    entryIndex = 0;
    x3_setActorState((EntryActor *)x3_gEntryRecordTableB, 6);
    if (actor->battleKey < 0x12U) {
        keyCount = 3;
    }
    if (keyCount > 0) {
        do {
            keyRecord = x3_roboKeySpecialTechGet(actor, entryIndex);
            if (keyRecord != 0) {
                firstText = x3_battleSpecialEntryTextGet(keyRecord, 0);
                secondText = x3_battleSpecialEntryTextGet(keyRecord, 1);
                level = x3_specialAttackLevelGet(actor->battleKey, keyRecord);
                modeIsActive = x3_roboModeIsActive(actor, entryIndex + 1);
                x3_battleTextRecordAppend(x3_gEntryRecordTableB, firstText, secondText, level, entryIndex + 0xF, 0,
                                       modeIsActive);
            }
            entryIndex += 1;
        } while (entryIndex < keyCount);
    }
    x3_battleEntryStateFlush((EntryActor *)x3_gEntryRecordTableB);
    stats = 0;
    if (actor->battleUnit != 0) {
        stats = actor->battleUnit->stats;
    }
    x3_mainStepPackCurrent(stats->activeMode - 1);
}

/* Queue restart pad step of actor: 0x1000 and 0x4000 pick a pack step; button 0x20 restarts the queue with a non-zero
 * current pack field (else voice 3); button 0x40 starts the actor entry. */
void x3_battleQueueRestartPadStep(BattleActor *actor, s32 padButtonsRecord) {
    u32 currentPackField;

    currentPackField = x3_mainReadPackCurrentField();
    if (x3_padDirectionRepeatedAll(padButtonsRecord, 0x1000) != 0) {
        x3_packDispatchUpdate(1);
        x3_seStartDefaultVoice(1);
        return;
    }
    if (x3_padDirectionRepeatedAll(padButtonsRecord, 0x4000) != 0) {
        x3_packDispatchUpdate(2);
        x3_seStartDefaultVoice(1);
        return;
    }
    if (x3_padPressedAll(padButtonsRecord, 0x20) != 0) {
        if (currentPackField != 0) {
            x3_queueRestartWithValue(actor, currentPackField);
            x3_seStartDefaultVoice(2);
            x3_seStartDefaultVoice(5);
            x3_battleSourceEntryEnd();
            return;
        }
        x3_seStartDefaultVoice(3);
        return;
    }
    if (x3_padPressedAll(padButtonsRecord, 0x40) == 0) {
        return;
    }
    x3_seStartDefaultVoice(8);
    x3_startActorEntry((EntryActor *)actor);
}

void x3_esHudSetCommandListLayer(s32 mode);
void x3_esHudSetSheetFrameLayer(s32 mode);
void x3_esHudSetKeyGuideLayer(s32 mode);
void x3_esHudSetGaugeLayer(s32 mode);

/* Opens the item menu of actor (the ready-slot menu): every ready slot (1 to 0x40) is appended with its two texts, and
 * the pack steps to the row of the current command. */
void x3_battleItemMenuOpen(BattleActor *actor) {
    extern s32 x3_battleCameraShotSet(s32, void *, void *, const char *, s32);
    extern s32 x3_gEntryRecordTableB[0x608 / 4];
    extern s32 x3_esHudSetUnitPanelLayer(s32, s32);
    s32 slot;
    s32 readyValue;
    s32 commandIndex;
    s32 visibleIndex;
    s32 selectedIndex;
    void *battleUnit;
    const char *name;
    const char *secondText;

    visibleIndex = 0;
    selectedIndex = 0;
    commandIndex = x3_unitGetCommandIndex(actor);
    battleUnit = x3_roboBattleUnitGet(actor->targetSlot, x3_gBattleEntrySourceFile, 0x53C);
    x3_battleCameraShotSet(0x10, actor, battleUnit, x3_gBattleEntrySourceFile, 0x53C);
    x3_battleActorFaceHome(actor, 1);
    x3_battleActorRequestSlotState(actor);
    x3_setActorState((EntryActor *)x3_gEntryRecordTableB, 2);
    slot = 1;
    do {
        if (x3_itemReadyCountGet(slot, &readyValue) != 0 && readyValue > 0) {
            name = x3_battleItemRecordTextGet(slot, 0);
            secondText = x3_battleItemRecordTextGet(slot, 1);
            x3_battleTextRecordAppend(x3_gEntryRecordTableB, name, secondText, readyValue, slot, 0, 1);
            if (slot == commandIndex) {
                selectedIndex = visibleIndex;
            }
            visibleIndex += 1;
        }
        slot += 1;
    } while (slot < 0x41);
    x3_battleEntryStateFlush((EntryActor *)x3_gEntryRecordTableB);
    x3_mainStepPackCurrent(selectedIndex);
    x3_esHudSetCommandListLayer(1);
    x3_esHudSetSheetFrameLayer(1);
    x3_esHudSetKeyGuideLayer(1);
    x3_esHudSetGaugeLayer(0);
    x3_esHudSetUnitPanelLayer(5, 0);
    x3_esHudSetEffectPoolLayer(0);
}

/* Action pad step of actor: the group repeat flags 0x80 and 0x20 and the held masks 0x1000, 0x4000, 0x2000 and 0x8000
 * pick a pack step; button 0x40 starts the actor entry. Otherwise the action kind is read from the pack field and kept
 * in the source table; button 0x20 then selects its target. */
void x3_battleActionKindPadStep(BattleActor *actor, PadRecord *padRecord) {
    extern BattleSourceTable x3_gBattleSourceTable;
    extern void x3_esHudSetCommandListLayer(s32 mode);
    extern void x3_battleEntryHandlerSelect(s32 commandId);
    extern void x3_unitSetCommandIndex(BattleActor * actor, s32 index);
    extern s32 x3_unitGetCommandTarget(BattleActor * actor, s32 kind);
    BattleSourceTable *sourceTable;
    s32 actionKind;
    s32 activeIndex;

    sourceTable = &x3_gBattleSourceTable;
    if ((padRecord->groupRepeated & 0x80) != 0) {
        x3_packDispatchUpdate(6);
        x3_seStartDefaultVoice(1);
        return;
    }
    if ((padRecord->groupRepeated & 0x20) != 0) {
        x3_packDispatchUpdate(5);
        x3_seStartDefaultVoice(1);
        return;
    }
    if (x3_padDirectionRepeatedAll((s32)padRecord, 0x1000) != 0) {
        x3_packDispatchUpdate(1);
        x3_seStartDefaultVoice(1);
        return;
    }
    if (x3_padDirectionRepeatedAll((s32)padRecord, 0x4000) != 0) {
        x3_packDispatchUpdate(2);
        x3_seStartDefaultVoice(1);
        return;
    }
    if (x3_padDirectionRepeatedAll((s32)padRecord, 0x2000) != 0) {
        x3_packDispatchUpdate(3);
        x3_seStartDefaultVoice(1);
        return;
    }
    if (x3_padDirectionRepeatedAll((s32)padRecord, 0x8000) != 0) {
        x3_packDispatchUpdate(4);
        x3_seStartDefaultVoice(1);
        return;
    }
    if (x3_padPressedAll(padRecord, 0x40) != 0) {
        x3_seStartDefaultVoice(8);
        x3_startActorEntry((EntryActor *)actor);
        return;
    }
    actionKind = x3_mainReadPackCurrentField();
    sourceTable->currentActionKind = actionKind;
    x3_unitSetCommandIndex(actor, actionKind);
    if (x3_padPressedAll(padRecord, 0x20) == 0) {
        return;
    }
    if (sourceTable->currentActionKind == 0) {
        x3_seStartDefaultVoice(3);
        return;
    }
    x3_seStartDefaultVoice(2);
    activeIndex = x3_unitGetCommandTarget(actor, sourceTable->currentActionKind);
    sourceTable->currentActiveIndex = activeIndex;
    x3_mainActorPrepare();
    x3_esHudSetCommandListLayer(0);
    x3_battleEntryHandlerSelect(6);
}

void x3_publishEntryRecord(s32 unitIndex);
s32 x3_esHudSetEffectPoolLayer(s32);
void x3_battleSourceMarkUnitSlots(s32 index);
s32 x3_battleUnitSetStatValue(s32, s32, s32);

/* Sends the unit action (0x12 for action kind 0x1A, else 0x11), publishes the records and sets the stat value of the
 * current source. */
void x3_entryPublishCurrent(s32 battleUnitHandle) {
    extern BattleSourceTable x3_gBattleSourceTable;
    extern s32 x3_esHudSetUnitPanelLayer(s32, s32);
    extern s32 x3_battleCameraShotSet(s32, s32, s32, s32 *, s32);
    BattleSourceTable *activeSourceTable = &x3_gBattleSourceTable;
    s32 activeIndex;
    CombatCommand *actionStat;

    actionStat = x3_battleItemRecordGet(activeSourceTable->currentActionKind);
    activeIndex = activeSourceTable->currentActiveIndex;
    if (activeSourceTable->currentActionKind == 0x1A) {
        x3_battleCameraShotSet(0x12, battleUnitHandle, 0, &x3_gBattleEntrySourceFile, 0x5BC);
    } else {
        x3_battleCameraShotSet(0x11, battleUnitHandle, 0, &x3_gBattleEntrySourceFile, 0x5BE);
    }
    if (actionStat->flags & ITEM_TARGETS_PARTY) {
        x3_esHudSetUnitPanelLayer(5, 0);
    }
    x3_publishEntryRecords();
    x3_publishEntryRecord(activeIndex);
    x3_battleUnitSetStatValue(battleUnitHandle, activeSourceTable->currentActionKind,
                           activeSourceTable->currentActiveIndex);
    x3_battleSourceMarkUnitSlots(activeIndex);
    x3_esHudSetEffectPoolLayer(1);
}

/* Moves the action target of actor by the pad flag block: a group target (0x8) sets the owner mode of each unit of the
 * entry range; otherwise the target moves within its side (0x8000, 0x2000). Button 0x40 ends the action, button 0x20
 * queues the chosen action. */
void x3_battleActionTargetPadStep(BattleActor *actor, void *padFlagBlock) {
    extern BattleSourceTable x3_gBattleSourceTable;
    BattleSourceTable *sourceTable;
    extern s32 x3_padDirectionPressedAll(void *flagBlock, s32 mask);
    extern void x3_battleActorSideSlotRange(BattleActor * actor, s32 advance, s32 * sideFirstSlot, s32 * sideEndSlot);
    extern s32 x3_battleTargetPickByDirection(s32 mode, s32 index, s32 firstSlot, s32 endSlot, s32 index2);
    CombatCommand *actionCommand;
    s32 notPlayer;
    const int *entryKindRange;
    s32 side;
    s32 sideFirstSlot;
    s32 sideEndSlot;
    s32 unitIndex;
    s32 activeIndex;
    void *battleUnit;
    EntryActor *target;

    sourceTable = &x3_gBattleSourceTable;
    actionCommand = x3_battleItemRecordGet(sourceTable->currentActionKind);
    notPlayer = x3_roboCurrentIsPlayer(actor) == 0;
    entryKindRange = x3_gEntryKindTable + 6 * notPlayer + 3 * (!(actionCommand->flags & 1));
    if ((actionCommand->flags & 8) != 0) {
        unitIndex = entryKindRange[0];
        while (unitIndex < entryKindRange[1]) {
            battleUnit = x3_roboBattleUnitGet(unitIndex++, x3_gBattleEntrySourceFile, 0x5E1);
            if (x3_battleActorHasUnitHandle(battleUnit) != 0) {
                x3_actorSetOwnerMode(battleUnit, entryKindRange[2]);
            }
        }
    } else {
        activeIndex = sourceTable->currentActiveIndex;
        side = (actionCommand->flags & 2) != 0;
        x3_battleActorSideSlotRange(actor, side, &sideFirstSlot, &sideEndSlot);
        if (x3_padDirectionPressedAll(padFlagBlock, 0x8000) != 0) {
            activeIndex = x3_battleTargetPickByDirection(3, activeIndex, sideFirstSlot, sideEndSlot, activeIndex);
        } else if (x3_padDirectionPressedAll(padFlagBlock, 0x2000) != 0) {
            activeIndex = x3_battleTargetPickByDirection(4, activeIndex, sideFirstSlot, sideEndSlot, activeIndex);
        }
        target = x3_roboBattleUnitGet(activeIndex, x3_gBattleEntrySourceFile, 0x5F8);
        if (sourceTable->currentActiveIndex != activeIndex) {
            x3_seStartDefaultVoice(1);
            x3_publishEntryRecords();
            x3_publishEntryRecord(activeIndex);
            x3_battleUnitSetStatValue((s32)actor, sourceTable->currentActionKind, activeIndex);
            x3_battleSourceMarkUnitSlots(activeIndex);
        }
        sourceTable->currentActiveIndex = activeIndex;
        if (side != 0) {
            x3_actorSetOwnerMode(target, 0);
        } else {
            x3_actorSetOwnerMode(target, 2);
        }
    }
    if (x3_padDirectionPressedAll(padFlagBlock, 0x40) != 0) {
        x3_seStartDefaultVoice(8);
        x3_battleEntryHandlerSelect(5);
    } else if (x3_padDirectionPressedAll(padFlagBlock, 0x20) != 0) {
        x3_seStartDefaultVoice(2);
        x3_queueRestartWithValue(actor, 0x12);
        x3_queueSetPair(actor, sourceTable->currentActionKind, sourceTable->currentActiveIndex);
        x3_seStartDefaultVoice(5);
        x3_battleSourceEntryEnd();
    }
}

s32 x3_battleTextRecordAppendTemplate(BattleTextRecordTable *table, u32 templateIndex, s32 usesFlagValue);
void x3_battleEntryHandlerSelect(s32 index);

typedef enum SnapshotActive { SNAPSHOT_INACTIVE = 0, SNAPSHOT_ACTIVE = 1 } SnapshotActive;

typedef struct UnitSnapshot {
    const char *messageParam; /* +0x00: the actor's messageParam */
    s32 hp;                   /* +0x04: the unit's stats hp */
    s32 maxHp;                /* +0x08 */
    s32 ep;                   /* +0x0C */
    s32 maxEp;                /* +0x10 */
    s32 currentPoints;        /* +0x14 */
    s32 modeCost;             /* +0x18: roboParamCurrentModeCost of the actor */
    s32 activeMode;           /* +0x1C */
    u8 unmodeled_20[0x24 - 0x20];
    s32 battleKey;         /* +0x24 */
    SnapshotActive active; /* +0x28: the actor's active flag */
    s32 statWord24;        /* +0x2C: the stats word at +0x24 */
    s32 rowMask1;          /* +0x30 */
    s32 rowMask0;          /* +0x34 */
    u8 resist[5];          /* +0x38 */
    u8 unmodeled_3D[0x40 - 0x3D];
} UnitSnapshot;

void x3_roboBattleFirstTwoFind(EntryActor **first, EntryActor **second);
s32 x3_packSetModeAndArm(s32 mode);
s32 x3_mainSelectEntry(s32 *table);
extern s32 x3_gEntryStateTable[0x48 / 4];

/* Builds the strategy menu (the state table) of the two entries of actor: their label texts (string table 0x2B to
 * 0x32), their message params, and the slot index of each stat (matched against the owner's unk_8E). Then
 * mainSelectEntry runs and packSetModeAndArm(7) follows. */
void x3_battleStrategyMenuBuild(EntryActor *actor) {
    EntryActor *actors[2];
    BattleStats *stats;
    s32 *cursor;
    s32 *stateSlots;
    s32 *stateTable;
    char **labels;
    s32 battleUnitHandle;
    s32 i;

    battleUnitHandle = x3_roboBattleUnitGet(actor->entryId, x3_gBattleEntrySourceFile, 0x627);
    x3_battleCameraShotSet(0xF, actor, battleUnitHandle, x3_gBattleEntrySourceFile, 0x627);
    x3_battleActorFaceHome(actor, 1);
    x3_battleActorRequestSlotState(actor);
    if ((actor->owner != 0 ? actor->owner->stats : 0)->activeMode < 0 ||
        (actor->owner != 0 ? actor->owner->stats : 0)->activeMode >= 4) {
        x3_assertFailed(x3_gEntryAnimaLevelAssert, x3_gBattleEntrySourceFile, 0x62D);
    }
    x3_roboBattleFirstTwoFind(&actors[0], &actors[1]);
    memset(x3_gEntryStateTable, 0, 0x48);
    labels = (char **)x3_gEntryStateTable;
    if (actors[0] == 0) {
        x3_assertFailed(x3_gEntryRoboZeroName, x3_gBattleEntrySourceFile, 0x634);
    }
    labels[2] = x3_stringTableEntryGet(0x2B);
    labels[6] = x3_stringTableEntryGet(0x2F);
    x3_gEntryStateTable[10] = 0;
    labels[3] = x3_stringTableEntryGet(0x2C);
    labels[7] = x3_stringTableEntryGet(0x30);
    x3_gEntryStateTable[11] = 1;
    labels[4] = x3_stringTableEntryGet(0x2D);
    labels[8] = x3_stringTableEntryGet(0x31);
    x3_gEntryStateTable[12] = 2;
    labels[5] = x3_stringTableEntryGet(0x2E);
    labels[9] = x3_stringTableEntryGet(0x32);
    x3_gEntryStateTable[0] = (s32)actors[0]->messageParam;
    x3_gEntryStateTable[13] = 3;
    cursor = &x3_gEntryStateTable[10];
    for (i = 0; i < 4; i++) {
        stats = actors[0]->owner != 0 ? actors[0]->owner->stats : 0;
        stateTable = x3_gEntryStateTable;
        if (stats->unk_8E == cursor[i]) {
            stateTable[14] = i;
            break;
        }
    }
    if (actors[1] != 0) {
        x3_gEntryStateTable[1] = (s32)actors[1]->messageParam;
        cursor = &x3_gEntryStateTable[10];
        for (i = 0; i < 4; i++) {
            stats = actors[1]->owner != 0 ? actors[1]->owner->stats : 0;
            stateSlots = x3_gEntryStateTable;
            if (stats->unk_8E == cursor[i]) {
                stateSlots[15] = i;
                break;
            }
        }
    }
    x3_mainSelectEntry(x3_gEntryStateTable);
    x3_packSetModeAndArm(7);
}

void x3_roboStrategyLinesPlay(EntryActor *first, EntryActor *second);

/* Strategy pad step of actor: 0x1000, 0x4000, 0x2000 and 0x8000 pick a pack step; button 0x20 stores the chosen
 * strategy in both entries' owners and starts the entry; button 0x40 starts the actor entry. */
void x3_battleStrategyPadStep(EntryActor *actor, s32 padButtonsRecord) {
    EntryActor *actors[2];
    BattleStats *stats;
    EntryActor *first;
    EntryActor *second;

    x3_mainReadPackCurrentField();
    if (x3_padDirectionRepeatedAll(padButtonsRecord, 0x1000)) {
        x3_packDispatchUpdate(1);
        x3_seStartDefaultVoice(1);
    } else if (x3_padDirectionRepeatedAll(padButtonsRecord, 0x4000)) {
        x3_packDispatchUpdate(2);
        x3_seStartDefaultVoice(1);
    } else if (x3_padDirectionRepeatedAll(padButtonsRecord, 0x2000)) {
        x3_packDispatchUpdate(3);
        x3_seStartDefaultVoice(1);
    } else if (x3_padDirectionRepeatedAll(padButtonsRecord, 0x8000)) {
        x3_packDispatchUpdate(4);
        x3_seStartDefaultVoice(1);
    } else if (x3_padPressedAll(padButtonsRecord, 0x20)) {
        x3_roboBattleFirstTwoFind(&actors[0], &actors[1]);
        x3_debugLogSourcePosition(x3_gBattleEntrySourceFile, 0x67A, x3_gEntryStrategyFormat, x3_gEntryStateTable[14],
                               x3_gEntryStateTable[16], x3_gEntryStateTable[15], x3_gEntryStateTable[17]);
        first = actors[0];
        stats = first->owner != 0 ? first->owner->stats : 0;
        stats->unk_8E = x3_gEntryStateTable[16];
        second = actors[1];
        if (second != 0) {
            stats = second->owner != 0 ? second->owner->stats : 0;
            stats->unk_8E = x3_gEntryStateTable[17];
        }
        x3_roboStrategyLinesPlay(first, second);
        x3_startActorEntry(actor);
    } else if (x3_padPressedAll(padButtonsRecord, 0x40)) {
        x3_seStartDefaultVoice(8);
        x3_startActorEntry(actor);
    }
}

typedef void (*EntryHandler)(s32);

/* Stores the slot of gEntryHandlerTable[index] in the battle source table, then calls its handler with the current
 * actor. */
void x3_battleEntryHandlerSelect(s32 index) {
    extern BattleSourceTable x3_gBattleSourceTable;
    EntryHandler *handlerSlot = (EntryHandler *)x3_gEntryHandlerTable + index * 3;

    x3_gBattleSourceTable.callbacks = (BattleSourceCallbacks *)handlerSlot;
    if (*handlerSlot != 0) {
        (*handlerSlot)((s32)x3_gBattleSourceTable.currentActor);
    }
}

s32 x3_mainClearPackStateB();

/* Starts the default voice 4, clears pack state B and resets the action slot. */
void x3_battleResetToSlot(s32 actionSlot) {
    x3_seStartDefaultVoice(4);
    x3_mainClearPackStateB();
    x3_battleEntryHandlerSelect(actionSlot);
}

s32 x3_mainActorPrepare();

/* Starts the actor's entry: prepares it, sends its unit to the entry action and resets slot 1. */
void x3_startActorEntry(EntryActor *actor) {
    extern BattleSourceTable x3_gBattleSourceTable;
    extern s32 x3_battleCameraShotSet(s32, void *, void *, void *, s32);
    void *actorUnitSlot;
    x3_gBattleSourceTable.actorEntryStarted = 1;
    x3_mainActorPrepare();
    actorUnitSlot = x3_roboBattleUnitGet(actor->entryId, x3_gBattleEntrySourceFile, 0x6B8);
    x3_battleCameraShotSet(1, actor, actorUnitSlot, x3_gBattleEntrySourceFile, 0x6B8);
    x3_battleEntryHandlerSelect(1);
}

/* 1 when the slot entry targets through commandArgA. */
s32 x3_entryRecordIsMarked(s32 entryNumber) {
    return (x3_battleItemRecordGet(entryNumber)->flags & BATTLE_SLOT_TARGETS_ARG_A) != 0;
}

/* Sets the list kind of the actor's text record table and clears its record count. */
void x3_setActorState(EntryActor *actor, s32 listKind) {
    actor->textRecordCount = 0;
    actor->textListKind = listKind;
}

void x3_setBattleEntryRecord(BattleTextRecord *textRecords, s32 textRecordIndex, const char *firstText,
                          const char *secondText, s32 thirdValue, s32 flaggedValue, s32 fallbackValue,
                          s32 usesFlagValue);

/* Appends a text record to the table and returns its index. */
s32 x3_battleTextRecordAppend(BattleTextRecordTable *recordTable, const char *firstText, const char *secondText,
                           s32 thirdValue, s32 flaggedValue, s32 fallbackValue, s32 usesFlagValue) {
    s32 recordIndex;

    if (recordTable->recordCount >= BATTLE_TEXT_RECORD_COUNT) {
        x3_assertFailed(x3_gEntryMenuCountAssert, x3_gBattleEntrySourceFile, 1746);
    }
    recordIndex = recordTable->recordCount++;
    x3_setBattleEntryRecord(recordTable->records, recordIndex, firstText, secondText, thirdValue, flaggedValue,
                         fallbackValue, usesFlagValue);
    return recordIndex;
}

/* Fills text record textRecordIndex: its two texts, the third value, then the flagged value (usesFlagValue) or the
 * fallback. */
void x3_setBattleEntryRecord(BattleTextRecord *textRecords, s32 textRecordIndex, const char *firstText,
                          const char *secondText, s32 thirdValue, s32 flaggedValue, s32 fallbackValue,
                          s32 usesFlagValue) {
    BattleTextRecord *textRecord;

    if (textRecordIndex >= BATTLE_TEXT_RECORD_COUNT) {
        x3_assertFailed("nRow < (int)NUM_OF(pConstructor->aMenu)", x3_gBattleEntrySourceFile, 0x6DE);
    }
    textRecord = &textRecords[textRecordIndex];
    textRecord->firstText = firstText;
    textRecord->secondText = secondText;
    if (usesFlagValue != 0) {
        textRecord->selectedValue = flaggedValue;
        textRecord->thirdValue = thirdValue;
        textRecord->usesFlagValue = 1;
        return;
    }
    textRecord->thirdValue = thirdValue;
    textRecord->usesFlagValue = 0;
    textRecord->selectedValue = fallbackValue;
}

/* Forwards the text record count and list kind of the actor to the callbacks: a non-zero list kind goes through
 * packAppendCallsModeB first. */
s32 x3_battleEntryStateFlush(EntryActor *actor) {
    extern s32 x3_packAppendCallsModeB(EntryActor *, s32);
    extern s32 x3_packAppendCallsModeA(EntryActor *, s32);
    extern s32 x3_packSetModeAndArm(s32);

    if (actor->textListKind != 0) {
        x3_packAppendCallsModeB(actor, actor->textRecordCount);
        return x3_packSetModeAndArm(actor->textListKind);
    }
    return x3_packAppendCallsModeA(actor, actor->textRecordCount);
}

extern const char x3_gEntryTemplateAssertMessage[16];

/* Appends the text record of entry template templateIndex (its two texts and flagged value, with usesFlagValue) to the
 * table and returns its index. */
s32 x3_battleTextRecordAppendTemplate(BattleTextRecordTable *recordTable, u32 templateIndex, s32 usesFlagValue) {
    const EntryTemplate *templateEntry;
    const char *firstText;
    const char *secondText;
    s32 recordIndex;

    if (templateIndex >= ENTRY_TEMPLATE_COUNT) {
        x3_assertFailed(x3_gEntryTemplateAssertMessage, x3_gBattleEntrySourceFile, 1793);
    }
    templateEntry = &x3_gEntryTemplateTable[templateIndex];
    if (recordTable->recordCount >= BATTLE_TEXT_RECORD_COUNT) {
        x3_assertFailed(x3_gEntryMenuCountAssert, x3_gBattleEntrySourceFile, 1796);
    }
    recordIndex = recordTable->recordCount++;
    firstText = x3_stringTableEntryGet(templateEntry->firstTextIndex);
    secondText = x3_stringTableEntryGet(templateEntry->secondTextIndex);
    x3_setBattleEntryRecord(recordTable->records, recordIndex, firstText, secondText, 0, templateEntry->flaggedValue, 0,
                         usesFlagValue);
    return recordIndex;
}

const char x3_gEntryTemplateAssertMessage[16] = "eCmd < RCMD_NUM";

const char x3_gEntryInfoCountAssert[32] = "nNum <= (int)NUM_OF(aInfo)";

const char x3_gEntryZeroName[8] = "0";

/* Fills text record textRecordIndex from entry template templateIndex, its two texts through stringTableEntryGet. */
void x3_setEntryRecordFromTemplate(BattleTextRecord *textRecords, s32 textRecordIndex, u32 templateIndex,
                                s32 usesFlagValue) {
    const char *firstText;
    const EntryTemplate *templateEntry;
    const char *secondText;

    if (templateIndex >= ENTRY_TEMPLATE_COUNT) {
        x3_assertFailed(x3_gEntryTemplateAssertMessage, x3_gBattleEntrySourceFile, 0x711);
    }
    templateEntry = &x3_gEntryTemplateTable[templateIndex];
    firstText = x3_stringTableEntryGet(templateEntry->firstTextIndex);
    secondText = x3_stringTableEntryGet(templateEntry->secondTextIndex);
    x3_setBattleEntryRecord(textRecords, textRecordIndex, firstText, secondText, 0, templateEntry->flaggedValue, 0,
                         usesFlagValue);
}

s32 x3_roboParamCurrentModeCost(BattleActor *actor);

/* Fills the snapshot of one battle actor: its message, the unit's stats, the row masks, the resist bytes and the mode
 * values. */
void x3_battleUnitSnapshotFill(UnitSnapshot *snapshot, BattleActor *actor) {
    BattleUnitSide *battleUnit;
    BattleStats *modeStats;

    battleUnit = actor->battleUnit;
    memset(snapshot, 0, sizeof(UnitSnapshot));
    snapshot->messageParam = actor->name;
    snapshot->hp = battleUnit->stats->hp;
    snapshot->maxHp = battleUnit->stats->maxHp;
    snapshot->ep = battleUnit->stats->ep;
    snapshot->maxEp = battleUnit->stats->maxEp;
    snapshot->rowMask1 = x3_calcStatRowMask(battleUnit, 1);
    snapshot->rowMask0 = x3_calcStatRowMask(battleUnit, 0);
    snapshot->resist[0] = x3_calcStatGet(battleUnit, 1, 0x1000) == 0 ? battleUnit->stats->resist[0] : 2;
    snapshot->resist[1] = battleUnit->stats->resist[1];
    snapshot->resist[2] = battleUnit->stats->resist[2];
    snapshot->resist[3] = battleUnit->stats->resist[3];
    snapshot->resist[4] = battleUnit->stats->resist[4];
    snapshot->statWord24 = battleUnit->stats->unk_24;
    modeStats = actor->battleUnit != 0 ? actor->battleUnit->stats : 0;
    if (modeStats->modeNumber == 0) {
        snapshot->currentPoints = 0;
        snapshot->modeCost = 0;
    } else {
        snapshot->currentPoints = battleUnit->stats->currentPoints;
        snapshot->modeCost = x3_roboParamCurrentModeCost(actor);
    }
    snapshot->active = actor->isLeader;
    snapshot->activeMode = battleUnit->stats->activeMode;
    snapshot->battleKey = actor->battleKey;
}

s32 x3_targetPanelInfoLevelSet();
s32 x3_esReticlePoint();
s32 x3_roboParamSumMatching();

/* Sets the owner mode of the actor's owner. Mode 0 plays playback mode 3 when roboParamSumMatching is set, else 2;
 * other modes play 0. */
void x3_actorSetOwnerMode(EntryActor *actor, s32 ownerMode) {
    s32 ownerHandle;
    EntryOwner *owner;

    owner = actor->owner;
    ownerHandle = 0;
    if (owner != 0) {
        ownerHandle = owner->battleUnitHandle;
    }
    x3_esReticlePoint(ownerHandle, ownerMode);
    if (ownerMode == 0) {
        if (x3_roboParamSumMatching(0xB, 2, 0) != 0) {
            x3_targetPanelInfoLevelSet(3);
            return;
        }
        x3_targetPanelInfoLevelSet(2);
        return;
    }
    x3_targetPanelInfoLevelSet(0);
}

extern unsigned char x3_entryCompareKey[];
void x3_xglRotTransPersScreen(s32 *out, s32 unused0, void *pos, s32 unused1);

typedef struct PairRecord {
    s32 index;
    f32 delta;
} PairRecord;

/* Picks the unit that the target moves to from startIndex in direction: 5 and 6 step through the range with wrap-around
 * to the next or previous unit with a handle; 1 to 4 pick the nearest unit on screen (1 and 2 compare Y, 3 and 4
 * compare X). Returns fallback when no unit fits. */
s32 x3_battleTargetPickByDirection(u32 direction, s32 startIndex, s32 rangeStart, s32 rangeEnd, s32 fallback) {
    PairRecord candidates[11];
    f32 origin[3];
    s32 screen[3];
    f32 position[3];
    s32 candidateCount;
    s32 i;
    s32 candidateIndex;
    s32 rangeStep;
    s32 pick;
    s32 rangeCount;
    BattleActor *battleUnit;
    f32 delta;

    rangeCount = rangeEnd - rangeStart;
    if (direction == 0) {
        return fallback;
    }
    if (direction == 5 || direction == 6) {
        rangeStep = direction == 5 ? 1 : -1;
        candidateIndex = startIndex;
        for (i = 0; i < rangeCount; i++) {
            candidateIndex += rangeStep;
            if (candidateIndex >= rangeEnd) {
                candidateIndex -= rangeCount;
            }
            if (candidateIndex < rangeStart) {
                candidateIndex += rangeCount;
            }
            if (startIndex != candidateIndex &&
                x3_battleActorHasUnitHandle(x3_roboBattleUnitGet(candidateIndex, x3_gBattleEntrySourceFile, 0x75F)) != 0) {
                return candidateIndex;
            }
        }
    } else {
        candidateCount = 0;
        if (rangeCount >= 0xB) {
            x3_assertFailed(x3_gEntryInfoCountAssert, x3_gBattleEntrySourceFile, 0x76A);
        }
        battleUnit = x3_roboBattleUnitGet(startIndex, x3_gBattleEntrySourceFile, 0x76C);
        x3_xglRotTransPersScreen(screen, 0, (u8 *)battleUnit + 0x20, 0);
        origin[0] = (f32)screen[0];
        origin[1] = (f32)screen[1];
        origin[2] = (f32)screen[2];
        for (i = rangeStart; i < rangeEnd; i++) {
            battleUnit = x3_roboBattleUnitGet(i, x3_gBattleEntrySourceFile, 0x774);
            if (x3_battleActorHasUnitHandle(battleUnit) != 0 && i != startIndex) {
                x3_xglRotTransPersScreen(screen, 0, (u8 *)battleUnit + 0x20, 0);
                position[0] = (f32)screen[0];
                position[1] = (f32)screen[1];
                position[2] = (f32)screen[2];
                delta = 0.0f;
                switch (direction) {
                case 1: delta = -(position[1] - origin[1]); break;
                case 2: delta = position[1] - origin[1]; break;
                case 3: delta = -(position[0] - origin[0]); break;
                case 4: delta = position[0] - origin[0]; break;
                default: x3_assertFailed(x3_gEntryZeroName, x3_gBattleEntrySourceFile, 0x78F); break;
                }
                if (delta != 0.0f) {
                    candidates[candidateCount].index = i;
                    candidates[candidateCount].delta = delta;
                    candidateCount += 1;
                }
            }
        }
        if (candidateCount == 1) {
            return candidates[0].index;
        }
        if (candidateCount >= 2) {
            pick = -1;
            qsort(candidates, candidateCount, 8, x3_entryCompareKey);
            for (i = 0; i < candidateCount; i++) {
                if (candidates[i].delta >= 0.0f) {
                    pick = i;
                    break;
                }
            }
            if (pick == -1) {
                pick = 0;
            }
            return candidates[pick].index;
        }
    }
    return fallback;
}

/* .bss: the uninitialized data of this file, in address order. */
BattleSourceTable x3_gBattleSourceTable;
s32 x3_gEntryRecordTableA[0x608 / 4];
s32 x3_gEntryRecordTableB[0x608 / 4];
s32 x3_gEntryStateTable[0x48 / 4];
EntrySourceIdList x3_gBattleSourceIdList;
