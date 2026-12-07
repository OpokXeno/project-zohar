/*
 * Original TU 91: 0x00ab1a40..0x00ab2f40 (35 functions)
 */
#include "common.h"
#include "ov02/battle_stat_flags.h"
#include "ov02/robo_param.h"
#include "ov02/robo_res.h"
#include "ov02/robo_map.h"
#include "ov02/robo_motion.h"
#include "ov02/robo_order.h"
#include "ov02/robo_deadseq.h"
#include "ov02/robo_history.h"
#include "ov02/robo_kaogura.h"
#include "ov02/robo_pos.h"
#include "ov02/robo_script.h"
#include "ov02/robo_state.h"
#include "ov02/robo_think.h"
#include "ov02/robo_attackseq.h"
#include "ov02/robo_attackseq_state.h"
#include "ov02/robo_unit_natives.h"
#include "ov02/roboFacing.h"
#include "ov02/robo.h"
#include "ov02/robo_cmd.h"
#include "main/assert_fail.h"
#include "ov02/kaogura.h"
#include "ov02/robo_menu.h"
#include "ov02/robo_battle.h"
#include "main/sb_vm.h"
#include "main/sb_natives.h"
#include "main/battleHudWidgets.h"

typedef int s32;

typedef signed char s8;

typedef unsigned char u8;

unsigned char *x3_sbNativeBufferGet(s32 nativeBufferId);
void x3_sbRunThreads(void);
int x3_sbImageLinkImports(struct SbImageHeader *image, struct SbImageHeader *library);
void x3_sbStartImage(struct SbImageHeader *image);

/* Returns the native buffer 1, which holds the robo script image. */
struct SbImageHeader *x3_roboScriptLoadImage(void) {
    return (struct SbImageHeader *)x3_sbNativeBufferGet(1);
}

/* Links the image's imports, starts the image and runs its threads; a failed link asserts. */
void x3_roboScriptStart(void) {
    extern const char x3_gRoboScriptSourceFile[];
    struct SbImageHeader *imageId;

    imageId = x3_roboScriptLoadImage();
    if (x3_sbImageLinkImports(imageId, 0) == 0) {
        x3_assertFailed("bSuccess", x3_gRoboScriptSourceFile, 0x3B);
    }
    x3_sbStartImage(imageId);
    x3_sbRunThreads();
}

/* Runs the robo script threads. */
void x3_roboScriptRunThreads(void) {
    x3_sbRunThreads();
}

void x3_sbThreadsRelease(struct SbImageHeader *key);

/* Releases the threads of the robo script image. */
void x3_roboScriptReleaseThreads(void) {
    struct SbImageHeader *imageId;

    imageId = x3_roboScriptLoadImage();
    x3_sbThreadsRelease(imageId);
}

/* Strings of the robo script: source file name, the assert text and the sound and unit format strings. */
const char x3_gRoboScriptSourceFile[24] = "robo_script.euc.c";

const char x3_gRoboScriptRoboName[8] = "pRobo";

/* JP: uno:%d インスタンス取得に失敗しました
 * EN: uno:%d failed to get the instance */
const char x3_gRoboScriptUnitMissingFormat[40] = "uno:%d "
                                              "\245\244\245\363\245\271\245\277\245\363\245\271\274\350\306\300\244\313"
                                              "\274\272\307\324\244\267\244\336\244\267\244\277";

/* JP: インスタンス取得に失敗しました
 * EN: Failed to get the instance */
const char x3_gRoboScriptInstanceMissingMessage[32] = "\245\244\245\363\245\271\245\277\245\363\245\271\274\350\306\300"
                                                   "\244\313\274\272\307\324\244\267\244\336\244\267\244\277";

/* JP: 検索に失敗 group:%d type:%d
 * EN: Search failed: group:%d type:%d */
const char x3_gRoboScriptSearchFailedFormat[40] = "\270\241\272\367\244\313\274\272\307\324 group:%d type:%d";


/* Enqueues a request for the thread named threadName on the robo script image. request[2] holds the unit slot of actor
 * (0 without an actor); in mode requestMode 2 extraByte is packed above it and extraWord goes to request[3]. */
void x3_roboScriptEnqueueRequest(const char *threadName, int requestMode, BattleActor *actor, int extraByte,
                              int extraWord) {
    SbMessage request;
    s32 unitSlot;
    u8 unitSlotByte;
    struct SbImageHeader *imageId;

    unitSlot = 0;
    if (actor != 0) {
        unitSlot = x3_roboUnitTblIndexFind(actor);
    }
    unitSlotByte = unitSlot;
    request.kind = requestMode;
    request.args[0] = unitSlotByte;
    if (requestMode == 2) {
        request.args[1] = extraWord;
        request.args[0] = unitSlotByte | ((extraByte & 0xFF) << 8);
    }
    imageId = x3_roboScriptLoadImage();
    x3_sbThreadEnqueueByName(imageId, threadName, &request);
}

/* Reads the tech and affordable flags of weapon command commandIndex of the unit in battleSlot into *hasTechOut and
 * *affordableOut; both stay 0 without a unit or for an index outside the weapon commands. Logs when the unit is
 * missing. */
void x3_roboScriptWeaponCommandFlags(s32 battleSlot, s32 commandIndex, s32 *hasTechOut, s32 *affordableOut) {
    RoboCommandInfo commandInfo;
    BattleActor *battleUnit;
    s32 hasTech;
    s32 affordable;

    hasTech = 0;
    affordable = 0;
    battleUnit = x3_roboCurrentBattleUnitGet(battleSlot);
    if (battleUnit == 0) {
        x3_assertWarnFormatted(x3_gRoboScriptRoboName, x3_gRoboScriptSourceFile, 153, x3_gRoboScriptUnitMissingFormat, battleSlot);
    } else {
        if (commandIndex >= 0) {
            if (commandIndex < ROBO_COMMAND_WEAPON_COUNT) {
                x3_queueGetCommandInfo(battleUnit, commandIndex + ROBO_COMMAND_WEAPON_FIRST, &commandInfo);
                hasTech = commandInfo.hasTech;
                affordable = commandInfo.affordable;
            }
        }
    }
    if (hasTechOut != 0) {
        *hasTechOut = hasTech;
    }
    if (affordableOut != 0) {
        *affordableOut = affordable;
    }
}


/* Runs roboThinkActor for the actor of unit and returns 0 (roboThinkActor gives no value, and the caller ignores the result). Logs when no actor has the unit. */
s32 x3_roboThinkForUnit(struct BattleUnit *unit) {
    struct BattleActor *actor = x3_roboBattleActorFindByUnit(unit);

    if (actor == 0) {
        x3_assertWarnFormatted(x3_gRoboScriptRoboName, x3_gRoboScriptSourceFile, 0xAC, x3_gRoboScriptInstanceMissingMessage);
    } else {
        x3_roboThinkActor(actor);
    }
    return 0;
}

/* 1 when the actor has a unit handle and its stats have hp above 0; 0 otherwise. */
s32 x3_roboActorIsAlive(BattleActor *actor) {
    s32 result;

    result = 0;
    if (x3_battleActorHasUnitHandle(actor)) {
        result = 0 < ROBO_ACTOR_STATS(actor)->hp;
    }
    return result;
}

/* Sort comparator of two battle actors by hp (not by turn order): -1 when the first has less hp, 1 when it has more,
 * else 0. The stats are read a second time after the first test (kept: the reload decides the emitted code). */
s32 x3_roboActorCompareHp(const void *firstSlotPointer, const void *secondSlotPointer) {
    BattleActor *const *firstBattleUnitSlot = firstSlotPointer;
    BattleActor *const *secondBattleUnitSlot = secondSlotPointer;
    BattleUnitSide *secondUnitSide;
    BattleUnitSide *firstUnitSide;
    BattleStats *secondStatsReloaded;
    BattleActor *secondBattleUnit;
    s32 firstHp;
    BattleStats *firstStats;
    BattleStats *firstStatsReloaded;
    BattleStats *secondStats;
    firstStats = 0;
    secondBattleUnit = *secondBattleUnitSlot;
    firstUnitSide = (*firstBattleUnitSlot)->battleUnit;
    if (firstUnitSide != 0) {
        firstStats = firstUnitSide->stats;
    }
    secondUnitSide = secondBattleUnit->battleUnit;
    secondStats = 0;
    if (secondUnitSide != 0) {
        secondStats = secondUnitSide->stats;
    }
    if (!(firstStats->hp >= secondStats->hp)) {
        return -1;
    }
    firstStatsReloaded = 0;
    if (firstUnitSide != 0) {
        firstStatsReloaded = firstUnitSide->stats;
    }
    secondStatsReloaded = 0;
    if (secondUnitSide != 0) {
        secondStatsReloaded = secondUnitSide->stats;
    }
    firstHp = firstStatsReloaded->hp;
    return secondStatsReloaded->hp < firstHp;
}

/* Sort comparator of two battle actors by activeMode of their unit stats: -1 when the first is lower, 1 when it is
 * higher, 0 when equal. Both stats are read again after the first check (kept: the reload decides the emitted code). */
s32 x3_roboActorCompareActiveMode(const void *firstSlotPointer, const void *secondSlotPointer) {
    BattleActor *const *firstBattleUnitSlot = firstSlotPointer;
    BattleActor *const *secondBattleUnitSlot = secondSlotPointer;
    BattleUnitSide *secondUnitSide;
    BattleUnitSide *firstUnitSide;
    BattleStats *secondStatsReloaded;
    BattleActor *secondBattleUnit;
    BattleStats *firstStats;
    BattleStats *firstStatsReloaded;
    BattleStats *secondStats;
    firstStats = 0;
    firstUnitSide = (*firstBattleUnitSlot)->battleUnit;
    secondBattleUnit = *secondBattleUnitSlot;
    if (firstUnitSide != 0) {
        firstStats = firstUnitSide->stats;
    }
    secondUnitSide = secondBattleUnit->battleUnit;
    secondStats = 0;
    if (secondUnitSide != 0) {
        secondStats = secondUnitSide->stats;
    }
    if (!(firstStats->activeMode >= secondStats->activeMode)) {
        return -1;
    }
    firstStatsReloaded = 0;
    if (firstUnitSide != 0) {
        firstStatsReloaded = firstUnitSide->stats;
    }
    secondStatsReloaded = 0;
    if (secondUnitSide != 0) {
        secondStatsReloaded = secondUnitSide->stats;
    }
    return firstStatsReloaded->activeMode > secondStatsReloaded->activeMode;
}

/* Orders two actors by rollBias (the rank): -1 when the first is lower, 1 when it is higher, else 0. */
s32 x3_roboActorCompareRank(const void *firstSlotPointer, const void *secondSlotPointer) {
    BattleActor *const *firstBattleUnitSlot = firstSlotPointer;
    BattleActor *const *secondBattleUnitSlot = secondSlotPointer;
    BattleUnitSide *secondUnitSide;
    BattleUnitSide *firstUnitSide;
    BattleStats *secondStatsReloaded;
    BattleActor *secondBattleUnit;
    BattleStats *firstStats;
    BattleStats *firstStatsReloaded;
    BattleStats *secondStats;
    firstStats = 0;
    firstUnitSide = (*firstBattleUnitSlot)->battleUnit;
    secondBattleUnit = *secondBattleUnitSlot;
    if (firstUnitSide != 0) {
        firstStats = firstUnitSide->stats;
    }
    secondUnitSide = secondBattleUnit->battleUnit;
    secondStats = 0;
    if (secondUnitSide != 0) {
        secondStats = secondUnitSide->stats;
    }
    if (!(firstStats->speed >= secondStats->speed)) {
        return -1;
    }
    firstStatsReloaded = 0;
    if (firstUnitSide != 0) {
        firstStatsReloaded = firstUnitSide->stats;
    }
    secondStatsReloaded = 0;
    if (secondUnitSide != 0) {
        secondStatsReloaded = secondUnitSide->stats;
    }
    return firstStatsReloaded->speed > secondStatsReloaded->speed;
}

/* Sort comparator of two battle actors by hitRate of their unit stats: -1 when the first is lower, 1 when it is higher,
 * 0 when equal. Both stats are read again after the first check (kept: the reload decides the emitted code). */
s32 x3_roboActorCompareHitRate(const void *firstSlotPointer, const void *secondSlotPointer) {
    BattleActor *const *firstBattleUnitSlot = firstSlotPointer;
    BattleActor *const *secondBattleUnitSlot = secondSlotPointer;
    BattleUnitSide *secondUnitSide;
    BattleUnitSide *firstUnitSide;
    BattleStats *secondStatsReloaded;
    BattleActor *secondBattleUnit;
    BattleStats *firstStats;
    BattleStats *firstStatsReloaded;
    BattleStats *secondStats;
    firstStats = 0;
    firstUnitSide = (*firstBattleUnitSlot)->battleUnit;
    secondBattleUnit = *secondBattleUnitSlot;
    if (firstUnitSide != 0) {
        firstStats = firstUnitSide->stats;
    }
    secondUnitSide = secondBattleUnit->battleUnit;
    secondStats = 0;
    if (secondUnitSide != 0) {
        secondStats = secondUnitSide->stats;
    }
    if (!(firstStats->hitRate >= secondStats->hitRate)) {
        return -1;
    }
    firstStatsReloaded = 0;
    if (firstUnitSide != 0) {
        firstStatsReloaded = firstUnitSide->stats;
    }
    secondStatsReloaded = 0;
    if (secondUnitSide != 0) {
        secondStatsReloaded = secondUnitSide->stats;
    }
    return firstStatsReloaded->hitRate > secondStatsReloaded->hitRate;
}

/* Sort comparator of two battle actors by physAttack of their unit stats: -1 when the first is lower, 1 when it is
 * higher, 0 when equal. Both stats are read again after the first check (kept: the reload decides the emitted code). */
s32 x3_roboActorComparePhysAttack(const void *firstSlotPointer, const void *secondSlotPointer) {
    BattleActor *const *firstBattleUnitSlot = firstSlotPointer;
    BattleActor *const *secondBattleUnitSlot = secondSlotPointer;
    BattleUnitSide *secondUnitSide;
    BattleUnitSide *firstUnitSide;
    BattleStats *secondStatsReloaded;
    BattleActor *secondBattleUnit;
    BattleStats *firstStats;
    BattleStats *firstStatsReloaded;
    BattleStats *secondStats;
    firstStats = 0;
    firstUnitSide = (*firstBattleUnitSlot)->battleUnit;
    secondBattleUnit = *secondBattleUnitSlot;
    if (firstUnitSide != 0) {
        firstStats = firstUnitSide->stats;
    }
    secondUnitSide = secondBattleUnit->battleUnit;
    secondStats = 0;
    if (secondUnitSide != 0) {
        secondStats = secondUnitSide->stats;
    }
    if (!(firstStats->physAttack >= secondStats->physAttack)) {
        return -1;
    }
    firstStatsReloaded = 0;
    if (firstUnitSide != 0) {
        firstStatsReloaded = firstUnitSide->stats;
    }
    secondStatsReloaded = 0;
    if (secondUnitSide != 0) {
        secondStatsReloaded = secondUnitSide->stats;
    }
    return firstStatsReloaded->physAttack > secondStatsReloaded->physAttack;
}


/* VM native: pushes the value (second argument) onto the unit's queue; asserts when the unit is missing. */
int x3_roboVmObjectSetValue(SbThread *thread, int *status) {
    extern const char x3_gRoboScriptSourceFile[];
    s32 queuedValue;
    s32 unitId;
    BattleActor *battleUnit;

    unitId = x3_vmArgGet(thread, 1);
    queuedValue = x3_vmArgGet(thread, 2);
    battleUnit = x3_roboCurrentBattleUnitGet(unitId);
    if (battleUnit == 0) {
        x3_assertWarnFormatted(x3_gRoboScriptRoboName, x3_gRoboScriptSourceFile, 0x100, x3_gRoboScriptUnitMissingFormat, unitId);
    } else {
        x3_queuePush(battleUnit, queuedValue);
    }
    return 1;
}

/* VM native: asserts that the unit's queue is not empty and flags it; asserts when the unit is missing. */
int x3_roboVmObjectReset(SbThread *thread, int *status) {
    extern const char x3_gRoboScriptSourceFile[];
    s32 unitId;
    BattleActor *battleUnit;

    unitId = x3_vmArgGet(thread, 1);
    battleUnit = x3_roboCurrentBattleUnitGet(unitId);
    if (battleUnit == 0) {
        x3_assertWarnFormatted(x3_gRoboScriptRoboName, x3_gRoboScriptSourceFile, 0x115, x3_gRoboScriptUnitMissingFormat, unitId);
    } else {
        x3_queueAssertNotEmptyAndFlag(battleUnit);
    }
    return 1;
}


/* VM native: calls roboNoOp on the unit named by the first argument; reports through assertWarnFormatted when that unit
 * is missing. Returns 1. */
int x3_roboScriptNativeNoOp(SbThread *thread, int *status) {
    extern const char x3_gRoboScriptSourceFile[];
    s32 unitId;
    BattleActor *battleUnit;

    unitId = x3_vmArgGet(thread, 1);
    battleUnit = x3_roboCurrentBattleUnitGet(unitId);
    if (battleUnit == 0) {
        x3_assertWarnFormatted(x3_gRoboScriptRoboName, x3_gRoboScriptSourceFile, 297, x3_gRoboScriptUnitMissingFormat, unitId);
    } else {
        x3_roboNoOp(battleUnit);
    }
    return 1;
}


/* VM native: adds the second argument, clamped to -300..300, to the current points of the unit in the first argument
 * when its activeMode is 0, then publishes the entry records. */
int x3_roboScriptNativeAddPoints(SbThread *thread, int *status) {
    s32 unitSlot;
    s32 amount;
    s32 clampedAmount;
    BattleActor *battleUnit;
    BattleStats *stats;

    unitSlot = x3_vmArgGet(thread, 1);
    amount = x3_vmArgGet(thread, 2);
    battleUnit = x3_roboCurrentBattleUnitGet(unitSlot);
    if (battleUnit == 0) {
        x3_assertWarnFormatted(x3_gRoboScriptRoboName, x3_gRoboScriptSourceFile, 319, x3_gRoboScriptUnitMissingFormat, unitSlot);
    } else {
        stats = ROBO_ACTOR_STATS(battleUnit);
        if (stats->activeMode == 0) {
            clampedAmount = amount < -300 ? -300 : amount;
            amount = clampedAmount < 301 ? clampedAmount : 300;
            x3_roboParamAdjustCurrent(battleUnit, amount);
            x3_publishEntryRecords();
        }
    }
    return 1;
}


/* VM native: calls roboBattleFlowSetInputActive(1), then entryStopWait with the inverse of the first argument (1 when
 * it is 0). */
int x3_roboScriptNativeStopWait(SbThread *thread, int *status) {
    s32 entryRunFlag;

    entryRunFlag = x3_vmArgGet(thread, 1);
    x3_roboBattleFlowSetInputActive(1);
    x3_entryStopWait((entryRunFlag ^ 1) & 1);
    return 1;
}


/* Wait callback of the eventEnd native: waits while the battle flow phase is not idle; once it is idle it stops the
 * entry wait and switches the battle flow input off. */
int x3_roboScriptNativeEventEndWait(SbThread *thread, int *done) {
    if (x3_roboFlowPhaseIsIdle() == 0) {
        *done = 1;
    } else {
        x3_entryStopWait(1);
        x3_roboBattleFlowSetInputActive(0);
    }
    return 1;
}


/* VM native: starts a sound slot with the first, fourth arguments as given and the second and third
 * resolved by roboFacePictureGet and roboVoiceLineGet. */
int x3_roboVmDispatchFourArgs(SbThread *thread, int *status) {
    const FaceCutInImage *appliedSecond;
    s32 thirdArg;
    s32 secondArg;
    s32 fourthArg;
    s32 firstArg;
    const char **appliedThird;

    firstArg = x3_vmArgGet(thread, 1);
    secondArg = x3_vmArgGet(thread, 2);
    thirdArg = x3_vmArgGet(thread, 3);
    fourthArg = x3_vmArgGet(thread, 4);
    appliedSecond = x3_roboFacePictureGet(secondArg);
    appliedThird = x3_roboVoiceLineGet(thirdArg);
    x3_faceCutInStart(firstArg, appliedSecond, appliedThird, fourthArg);
    return 1;
}

extern const char *x3_roboKeyedEntryArg[];

/* VM native: like roboVmDispatchFourArgs, but the third argument is a keyed entry stored in roboKeyedEntryArg. */
int x3_roboVmDispatchKeyed(SbThread *thread, int *status) {
    char *keyedEntry;
    s32 secondArg;
    s32 firstArg;
    s32 fourthArg;
    s32 entryKey;
    const FaceCutInImage *appliedSecond;

    firstArg = x3_vmArgGet(thread, 1);
    secondArg = x3_vmArgGet(thread, 2);
    entryKey = x3_vmArgGet(thread, 3);
    keyedEntry = x3_vmStringGet(thread, entryKey);
    fourthArg = x3_vmArgGet(thread, 4);
    x3_roboKeyedEntryArg[0] = keyedEntry;
    appliedSecond = x3_roboFacePictureGet(secondArg);
    x3_faceCutInStart(firstArg, appliedSecond, x3_roboKeyedEntryArg, fourthArg);
    return 1;
}

s32 x3_eventMessagesEnd();

/* Wait callback of the kaoWait native: waits until every face cut-in is free (faceCutInsAllFree). */
int x3_roboScriptNativeFaceCutInsWait(SbThread *thread, int *done) {
    if (x3_faceCutInsAllFree() == 0) {
        *done = 1;
    }
    return 1;
}


/* VM native: the unit table index of the first unit whose battleKey is the second argument, searched in the enemy slots
 * (4..12) when the first argument is 1 and in the party slots (0..3) otherwise; -1 when none. */
int x3_roboScriptNativeFindByKey(SbThread *thread, int *status) {
    extern const char x3_gRoboScriptSourceFile[];
    BattleActor *battleActor;
    s32 searchRange;
    s32 targetKey;
    s32 firstSlot;
    s32 battleSlot;
    s32 endSlot;

    searchRange = x3_vmArgGet(thread, 1);
    targetKey = x3_vmArgGet(thread, 2);
    endSlot = 4;
    firstSlot = 0;
    if (searchRange == 1) {
        firstSlot = 4;
        endSlot = 13;
    }
    battleSlot = firstSlot;
    if (battleSlot < endSlot) {
        do {
            battleActor = x3_roboBattleUnitGet(battleSlot, x3_gRoboScriptSourceFile, 472);
            battleSlot = battleSlot + 1;
            if (x3_battleActorHasUnitHandle(battleActor) != 0 && battleActor->battleKey == targetKey) {
                return x3_roboUnitTblIndexFind(battleActor);
            }
        } while (battleSlot < endSlot);
    }
    return -1;
}

unsigned short x3_xglSRand(void);

/* VM native: picks one living unit (roboActorIsAlive) of the searched slots (enemy slots 4..12 when the first argument
 * is 1, party slots 0..3 otherwise) by pickMode (the second argument, cases 0..17); returns its unit table index, or -1
 * when none is alive. */
int x3_roboMethodSearchTarget(SbThread *thread, int *status) {
    extern const char x3_gRoboScriptSourceFile[];
    BattleActor *candidates[13];
    BattleActor *chosen;
    BattleActor *randomCandidate;
    BattleActor *battleActor;
    s32 searchRange;
    s32 pickMode;
    s32 battleSlot;
    s32 endSlot;
    s32 firstSlot;
    s32 candidateCount;

    searchRange = x3_vmArgGet(thread, 1);
    pickMode = x3_vmArgGet(thread, 2);
    candidateCount = 0;
    chosen = 0;
    endSlot = 4;
    firstSlot = 0;
    if (searchRange == 1) {
        firstSlot = 4;
        endSlot = 13;
    }
    for (battleSlot = firstSlot; battleSlot < endSlot; battleSlot++) {
        battleActor = x3_roboBattleUnitGet(battleSlot, x3_gRoboScriptSourceFile, 507);
        if (x3_roboActorIsAlive(battleActor) != 0) {
            candidates[candidateCount] = battleActor;
            candidateCount++;
        }
    }
    if (candidateCount == 0) {
        return -1;
    }
    switch (pickMode) {
    case 0: chosen = candidates[x3_xglSRand() % candidateCount]; break;
    case 1:
        qsort(candidates, candidateCount, sizeof(BattleActor *), x3_roboActorCompareHp);
        chosen = candidates[0];
        break;
    case 2:
        qsort(candidates, candidateCount, sizeof(BattleActor *), x3_roboActorCompareHp);
        chosen = candidates[candidateCount - 1];
        break;
    case 3:
        qsort(candidates, candidateCount, sizeof(BattleActor *), x3_roboActorCompareActiveMode);
        chosen = candidates[0];
        break;
    case 4:
        qsort(candidates, candidateCount, sizeof(BattleActor *), x3_roboActorCompareActiveMode);
        chosen = candidates[candidateCount - 1];
        break;
    case 5:
        qsort(candidates, candidateCount, sizeof(BattleActor *), x3_roboActorCompareRank);
        chosen = candidates[0];
        break;
    case 6:
        qsort(candidates, candidateCount, sizeof(BattleActor *), x3_roboActorCompareRank);
        chosen = candidates[candidateCount - 1];
        break;
    case 7:
        qsort(candidates, candidateCount, sizeof(BattleActor *), x3_roboActorCompareRank);
        chosen = candidates[x3_xglSRand() % candidateCount];
        {
            s32 i;

            for (i = candidateCount - 1; i >= 0; i--) {
                if (x3_calcStatGet(candidates[i]->battleUnit, 0, 256) == 0) {
                    chosen = candidates[i];
                    break;
                }
            }
        }
        break;
    case 8:
        qsort(candidates, candidateCount, sizeof(BattleActor *), x3_roboActorCompareHitRate);
        chosen = candidates[0];
        break;
    case 9:
        qsort(candidates, candidateCount, sizeof(BattleActor *), x3_roboActorCompareHitRate);
        chosen = candidates[candidateCount - 1];
        break;
    case 10:
        qsort(candidates, candidateCount, sizeof(BattleActor *), x3_roboActorCompareHitRate);
        randomCandidate = candidates[x3_xglSRand() % candidateCount];
        chosen = randomCandidate;
        if (candidateCount >= 2) {
            chosen = candidates[candidateCount - 2];
        }
        break;
    case 11:
        qsort(candidates, candidateCount, sizeof(BattleActor *), x3_roboActorComparePhysAttack);
        chosen = candidates[0];
        break;
    case 12:
        qsort(candidates, candidateCount, sizeof(BattleActor *), x3_roboActorComparePhysAttack);
        chosen = candidates[candidateCount - 1];
        break;
    case 13:
        qsort(candidates, candidateCount, sizeof(BattleActor *), x3_roboActorComparePhysAttack);
        randomCandidate = candidates[x3_xglSRand() % candidateCount];
        chosen = randomCandidate;
        if (candidateCount >= 2) {
            chosen = candidates[candidateCount - 2];
        }
        break;
    case 14:
        qsort(candidates, candidateCount, sizeof(BattleActor *), x3_roboActorCompareHp);
        chosen = candidates[x3_xglSRand() % candidateCount];
        {
            s32 i;

            for (i = candidateCount - 1; i >= 0; i--) {
                if (x3_calcStatGet(candidates[i]->battleUnit, 0, 16) == 0) {
                    chosen = candidates[i];
                    break;
                }
            }
        }
        break;
    case 15:
        qsort(candidates, candidateCount, sizeof(BattleActor *), x3_roboActorCompareHp);
        chosen = candidates[x3_xglSRand() % candidateCount];
        {
            s32 i;

            for (i = candidateCount - 1; i >= 0; i--) {
                if (x3_calcStatGet(candidates[i]->battleUnit, 0, 32) == 0) {
                    chosen = candidates[i];
                    break;
                }
            }
        }
        break;
    case 16:
        qsort(candidates, candidateCount, sizeof(BattleActor *), x3_roboActorCompareHp);
        chosen = candidates[x3_xglSRand() % candidateCount];
        {
            s32 i;

            for (i = candidateCount - 1; i >= 0; i--) {
                if (x3_calcStatGet(candidates[i]->battleUnit, 0, 256) == 0) {
                    chosen = candidates[i];
                    break;
                }
            }
        }
        break;
    case 17:
        qsort(candidates, candidateCount, sizeof(BattleActor *), x3_roboActorCompareHp);
        chosen = candidates[x3_xglSRand() % candidateCount];
        {
            s32 i;

            for (i = candidateCount - 1; i >= 0; i--) {
                if (x3_calcStatGet(candidates[i]->battleUnit, 0, 128) == 0) {
                    chosen = candidates[i];
                    break;
                }
            }
        }
        break;
    }
    if (chosen != 0) {
        return x3_roboUnitTblIndexFind(chosen);
    }
    x3_debugLogSourcePosition(x3_gRoboScriptSourceFile, 653, x3_gRoboScriptSearchFailedFormat, searchRange, pickMode);
    return -1;
}

/* VM native: stores the battle slot of the target unit (second argument) into the unit's unitIndex; asserts
 * when the target is missing. */
int x3_roboVmUnitStoreResult(SbThread *thread, int *status) {
    extern const char x3_gRoboScriptSourceFile[];
    s32 unitId;
    s32 targetUnitId;
    s32 targetBattleSlot;
    BattleActor *battleUnit;
    BattleActor *targetBattleUnit;

    unitId = x3_vmArgGet(thread, 1);
    targetUnitId = x3_vmArgGet(thread, 2);
    battleUnit = x3_roboCurrentBattleUnitGet(unitId);
    if (battleUnit != 0) {
        targetBattleUnit = x3_roboCurrentBattleUnitGet(targetUnitId);
        if (targetBattleUnit == 0) {
            /* JP: uno:%d ターゲットが見つかりません
             * EN: uno:%d: target not found (the expression name is "pTarget") */
            x3_assertWarnFormatted("pTarget", x3_gRoboScriptSourceFile, 0x2A4,
                                "uno:%d "
                                "\245\277\241\274\245\262\245\303\245\310\244\254\270\253\244\304\244\253\244\352\244"
                                "\336\244\273\244\363",
                                targetUnitId);
        }
        targetBattleSlot = x3_roboBattleUnitSlot(targetBattleUnit);
        battleUnit->targetSlot = targetBattleSlot;
    }
    return 1;
}

/* VM native: sets unitIndex of the unit in the first argument to the battle slot (0..12) of the first unit whose
 * battleKey is the second argument; asserts when the unit in the first argument is missing. */
int x3_roboScriptNativeSetUnitIndex(SbThread *thread, int *status) {
    extern const char x3_gRoboScriptSourceFile[];
    BattleActor *battleActor;
    BattleActor *currentActor;
    s32 targetKey;
    s32 unitId;
    s32 battleSlot;

    unitId = x3_vmArgGet(thread, 1);
    targetKey = x3_vmArgGet(thread, 2);
    currentActor = x3_roboCurrentBattleUnitGet(unitId);
    if (currentActor == 0) {
        x3_assertFailed(x3_gRoboScriptRoboName, x3_gRoboScriptSourceFile, 699);
    }
    battleSlot = 0;
    while (battleSlot < 13) {
        battleActor = x3_roboBattleUnitGet(battleSlot, x3_gRoboScriptSourceFile, 702);
        if (x3_battleActorHasUnitHandle(battleActor) != 0 && targetKey == battleActor->battleKey) {
            currentActor->targetSlot = battleSlot;
            break;
        }
        battleSlot++;
    }
    return 1;
}

/* VM native: returns the battle slot of the unit; asserts and returns -1 when the unit is missing. */
int x3_roboVmUnitGetValue(SbThread *thread, int *status) {
    extern const char x3_gRoboScriptSourceFile[];
    BattleActor *battleUnit;
    s32 unitId;

    unitId = x3_vmArgGet(thread, 1);
    battleUnit = x3_roboCurrentBattleUnitGet(unitId);
    if (battleUnit != 0) {
        return x3_roboBattleUnitSlot(battleUnit);
    }
    /* JP: インスタンス取得に失敗 uno:%d
     * EN: Failed to get the instance uno:%d */
    x3_debugLogSourcePosition(
        x3_gRoboScriptSourceFile, 0x2D9,
        "\245\244\245\363\245\271\245\277\245\363\245\271\274\350\306\300\244\313\274\272\307\324 uno:%d", unitId);
    return -1;
}

/* VM native: 1 when roboParamCanStartMode allows the mode (second argument) for the unit in the first argument; 0
 * otherwise. Asserts when the unit is missing. */
int x3_roboScriptNativeCanStartMode(SbThread *thread, int *status) {
    extern const char x3_gRoboScriptSourceFile[];
    s32 unitId;
    s32 modeNumber;
    BattleActor *battleUnit;

    unitId = x3_vmArgGet(thread, 1);
    modeNumber = x3_vmArgGet(thread, 2);
    battleUnit = x3_roboCurrentBattleUnitGet(unitId);
    if (battleUnit == 0) {
        x3_assertWarnFormatted(x3_gRoboScriptRoboName, x3_gRoboScriptSourceFile, 748, x3_gRoboScriptUnitMissingFormat, unitId);
    } else {
        return x3_roboParamCanStartMode(battleUnit, modeNumber) != 0;
    }
    return 0;
}

/* VM native: 1 when roboModeIsActive holds for the mode (second argument) of the unit in the first argument; 0
 * otherwise. Asserts when the unit is missing. */
int x3_roboScriptNativeModeActive(SbThread *thread, int *status) {
    extern const char x3_gRoboScriptSourceFile[];
    s32 unitId;
    s32 modeNumber;
    BattleActor *battleUnit;

    unitId = x3_vmArgGet(thread, 1);
    modeNumber = x3_vmArgGet(thread, 2);
    battleUnit = x3_roboCurrentBattleUnitGet(unitId);
    if (battleUnit == 0) {
        x3_assertWarnFormatted(x3_gRoboScriptRoboName, x3_gRoboScriptSourceFile, 770, x3_gRoboScriptUnitMissingFormat, unitId);
    } else {
        return x3_roboModeIsActive(battleUnit, modeNumber) != 0;
    }
    return 0;
}

/* VM native: ORs the flags (second argument) into the unit's actorFlags; asserts when the unit is missing. */
int x3_roboVmUnitAddFlags(SbThread *thread, int *status) {
    extern const char x3_gRoboScriptSourceFile[];
    s32 addedFlags;
    s32 unitId;
    s32 combinedFlags;
    BattleActor *battleUnit;

    unitId = x3_vmArgGet(thread, 1);
    addedFlags = x3_vmArgGet(thread, 2);
    battleUnit = x3_roboCurrentBattleUnitGet(unitId);
    if (battleUnit == 0) {
        x3_assertWarnFormatted(x3_gRoboScriptRoboName, x3_gRoboScriptSourceFile, 0x318, x3_gRoboScriptUnitMissingFormat, unitId);
    } else {
        combinedFlags = battleUnit->actorFlags | addedFlags;
        battleUnit->actorFlags = combinedFlags;
    }
    return 1;
}

/* VM native: starts the keyed entry for the unit (-1: no target unit). */
int x3_roboVmStartEntry(SbThread *thread, int *status) {
    char *keyedEntry;
    s32 unitId;
    BattleActor *targetBattleUnit;
    s32 entryKey;

    targetBattleUnit = 0;
    unitId = x3_vmArgGet(thread, 1);
    entryKey = x3_vmArgGet(thread, 2);
    keyedEntry = x3_vmStringGet(thread, entryKey);
    if (unitId != -1) {
        targetBattleUnit = x3_roboCurrentBattleUnitGet(unitId);
    }
    x3_battleEntryStartWithMode(keyedEntry, targetBattleUnit, 0);
    return 1;
}


/* VM native: starts the message window text of the keyed entry (the seVoice names are leftover labels: no voice plays),
 * then enables the message window. The fourth argument is read and ignored (kept: the read is part of the original's
 * sequence). */
int x3_roboVmMessageWindowStart(SbThread *thread, int *status) {
    char *keyedEntry;
    s32 secondArg;
    s32 firstArg;
    s32 entryKey;

    firstArg = x3_vmArgGet(thread, 1);
    secondArg = x3_vmArgGet(thread, 2);
    entryKey = x3_vmArgGet(thread, 3);
    keyedEntry = x3_vmStringGet(thread, entryKey);
    x3_vmArgGet(thread, 4);
    x3_battleMessageStart(firstArg, secondArg, keyedEntry);
    x3_battleMessageOpen();
    return 1;
}


/* Wait callback: done once the message window is enabled. */
int x3_roboWaitMessageWindowEnabled(SbThread *thread, int *done) {
    if (x3_battleMessageIsOpen() != 0) {
        *done = 1;
    }
    return 1;
}


/* VM native: disables the message window. */
int x3_roboVmMessageWindowStop(SbThread *thread, int *status) {
    x3_battleMessageClose();
    return 1;
}

/* The unit table index of the first party slot (0..3) whose unit has a handle, hp above 0 and active set; -1 when none.
 */
int x3_roboScriptFirstLivingPartyIndex(SbThread *thread, int *status) {
    extern const char x3_gRoboScriptSourceFile[];
    BattleActor *battleActor;
    BattleStats *stats;
    s32 partySlot;
    s32 hasHandle;
    s32 result;

    partySlot = 0;
    result = -1;
    do {
        do {
            if (partySlot >= 4) {
                goto done;
            }
            battleActor = x3_roboBattleUnitGet(partySlot, x3_gRoboScriptSourceFile, 882);
            hasHandle = x3_battleActorHasUnitHandle(battleActor);
            stats = 0;
            partySlot = partySlot + 1;
        } while (hasHandle == 0);
        if (battleActor->battleUnit != 0) {
            stats = battleActor->battleUnit->stats;
        }
    } while (stats->hp <= 0 || battleActor->isLeader == 0);
    result = x3_roboUnitTblIndexFind(battleActor);
done:
    return result;
}

/* Keyed entry argument of roboVmDispatchKeyed: two pointers, zero until a keyed call. */
const char *x3_roboKeyedEntryArg[2];
