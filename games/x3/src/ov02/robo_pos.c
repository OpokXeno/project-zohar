/*
 * Battle TU 87: 0x00ab0868..0x00ab12b8 (9 functions). The word shuffle and six hand-written functions still in asm.
 */
#include "common.h"
#include "main/assert_fail.h"
#include "ov02/robo_param.h"
#include "ov02/robo_res.h"
#include "ov02/robo_map.h"
#include "ov02/robo_motion.h"
#include "ov02/robo_order.h"
#include "ov02/robo_cmd.h"
#include "ov02/robo_deadseq.h"
#include "ov02/robo_history.h"
#include "ov02/robo_kaogura.h"
#include "ov02/robo_menu.h"
#include "ov02/robo_pos.h"
#include "ov02/robo_script.h"
#include "ov02/robo_state.h"
#include "ov02/robo_think.h"
#include "ov02/robo_attackseq.h"
#include "ov02/robo_attackseq_state.h"
#include "ov02/robo_unit_natives.h"
#include "ov02/roboFacing.h"
#include "quadword.h"
#include "ov02/robo.h"
#include "ov02/robo_battle.h"

typedef int s32;

typedef unsigned int u32;

extern const char x3_gRoboPosListNumAssertMessage[16];
extern const char x3_gRoboPosSourceFile[16];

/* Places count (below 5) actors in a row centred on x = 0 at depth z: each one gets the x of its running place, the
 * height of the current order flags and rotation rotY, turned by PI when it faces away. spread and scale size the gaps.
 */
void x3_roboPosPlaceRow(BattleActor **actors, s32 count, f32 z, f32 spread, f32 scale, f32 rotY) {
    f32 xCursor;
    f32 widthShare;
    BattleActor *actor;
    BattleActor *measuredActor;
    s32 i;

    xCursor = (spread * scale) * (f32)(count - 1);
    if (count >= 5) {
        x3_assertFailed(x3_gRoboPosListNumAssertMessage, x3_gRoboPosSourceFile, 104);
    }
    if (count == 0) {
        return;
    }
    for (i = 0; i < count; i++) {
        measuredActor = actors[i];
        widthShare = ((f32)ROBO_ACTOR_STATS(measuredActor)->percent / 100.0f) * scale;
        xCursor += widthShare + widthShare;
    }
    xCursor = -(xCursor * 0.5f);
    for (i = 0; i < count; i++) {
        actor = actors[i];
        {
            DoublewordAlignedVector4 position = {0.0f, x3_roboPosActorHeight(actor), z, 1.0f};
            DoublewordAlignedVector4 rotation = {0.0f, rotY, 0.0f, 1.0f};
            xCursor += ((f32)ROBO_ACTOR_STATS(actor)->percent / 100.0f) * scale;
            position.x = xCursor;
            if ((x3_roboSpecialFlagsGet() & 0x8) != 0) {
                position.y = 0.0f;
            }
            if ((x3_roboSpecialFlagsGet() & 0x10) != 0) {
                position.y = 10.0f;
            }
            if ((x3_roboSpecialFlagsGet() & 0x20) != 0) {
                position.y = 15.0f;
            }
            if ((x3_roboSpecialFlagsGet() & 0x2) != 0) {
                position.y = 30.0f;
            }
            if ((actor->battleUnit->targetingFlags & BATTLE_UNIT_FACING_AWAY) != 0) {
                rotation.y = rotation.y + PI_F;
            }
            x3_battleActorSetPosition(actor, &position);
            x3_battleActorSetRotation(actor, &rotation);
        }
        xCursor += ((f32)ROBO_ACTOR_STATS(actor)->percent / 100.0f + spread) * scale;
    }
}

extern const float x3_gRoboPosHeights[4];
unsigned short x3_xglSRand(void);

/* Rolls one of the four flying heights with the weights (a cumulative table, one xglSRand roll) and returns its
 * gRoboPosHeights value (a height, written to the unit's y).
 * kept: the byte-offset accesses decide the emitted addressing; weights[i] and cumulative[i] differ. */
s32 x3_roboPosRollHeight(const s32 *weights) {
    s32 cumulative[4];
    s32 weightTotal;
    s32 randomWeight;
    s32 i;
    s32 byteOffset;

    weightTotal = 0;
    for (i = 0; i < 4; i++) {
        byteOffset = i * 4;
        weightTotal += *(const s32 *)((const char *)weights + byteOffset);
        *(s32 *)((char *)cumulative + byteOffset) = weightTotal;
    }
    randomWeight = x3_xglSRand() % weightTotal;
    for (i = 0; i < 4; i++) {
        if (randomWeight < cumulative[i]) {
            return (s32)x3_gRoboPosHeights[i];
        }
    }
    return 0;
}

extern const s32 x3_gRoboPosHeightWeightsDefault[4];
extern const s32 x3_gRoboPosHeightWeightsForced[4];
extern const s32 x3_gRoboPosHeightWeightsKey13[4];
extern const s32 x3_gRoboPosHeightWeightsKey14[4];
extern const s32 x3_gRoboPosHeightWeightsKey15[4];
extern const s32 x3_gRoboPosHeightWeightsKey16[4];

/* The flying height (as f32) rolled with the weight table of the actor: forced when motionFlags has 0x40, otherwise
 * the table of its battleKey (13..16) or the default table. */
f32 x3_roboPosActorHeight(BattleActor *actor) {
    s32 battleKey;

    if ((ROBO_ACTOR_STATS(actor)->motionFlags & 0x40) != 0) {
        return x3_roboPosRollHeight(x3_gRoboPosHeightWeightsForced);
    }
    battleKey = actor->battleKey;
    if (battleKey == 13) {
        return x3_roboPosRollHeight(x3_gRoboPosHeightWeightsKey13);
    }
    if (battleKey == 14) {
        return x3_roboPosRollHeight(x3_gRoboPosHeightWeightsKey14);
    }
    if (battleKey == 15) {
        return x3_roboPosRollHeight(x3_gRoboPosHeightWeightsKey15);
    }
    if (battleKey == 16) {
        return x3_roboPosRollHeight(x3_gRoboPosHeightWeightsKey16);
    }
    return x3_roboPosRollHeight(x3_gRoboPosHeightWeightsDefault);
}

/* The enemy slot (4..12) whose x is nearest 0, ties broken by z; 4 when no enemy slot has a unit. */
s32 x3_roboPosNearestEnemySlot(void) {
    f32 nearestAbsX;
    f32 nearestAbsZ;
    f32 absX;
    f32 absZ;
    s32 unitSlot;
    s32 nearestSlot;
    BattleActor *actor;

    nearestAbsX = 1000.0f;
    nearestAbsZ = 1000.0f;
    nearestSlot = 4;
    unitSlot = 4;
    do {
        actor = x3_roboBattleUnitGet(unitSlot, x3_gRoboPosSourceFile, 199);
        if (x3_battleActorHasUnitHandle(actor) != 0) {
            absX = __builtin_fabsf(actor->position.x);
            absZ = __builtin_fabsf(actor->position.z);
            if ((absX < nearestAbsX) || ((absX == nearestAbsX) && (absZ < nearestAbsZ))) {
                nearestAbsX = absX;
                nearestAbsZ = absZ;
                nearestSlot = unitSlot;
            }
        }
        unitSlot = unitSlot + 1;
    } while (unitSlot < 13);
    return nearestSlot;
}

/* A placement record: the unit count and scale of the first group and of the second group (after the first). */
typedef struct RoboPosRecord {
    s32 firstCount;
    float firstScale;
    s32 secondCount;
    float secondScale;
} RoboPosRecord;

extern const RoboPosRecord x3_gRoboPosRecordKindOne;
extern const RoboPosRecord x3_gRoboPosRecordKindTwo;
extern const RoboPosRecord x3_gRoboPosRecordSetA[3];
extern const RoboPosRecord x3_gRoboPosRecordSetB[3];
extern const RoboPosRecord x3_gRoboPosRecordSetC[3];
extern const char x3_gRoboPosRecordIndexAssertMessage[24];

/* The placement record for unitCount units (1..5): kinds one and two are fixed, the three sets are picked by one
 * xglSRand roll each unless the current order unit has 0x40 (then the roll is skipped and index 0 is used). */
const RoboPosRecord *x3_roboPosRecordFor(s32 unitCount) {
    u16 recordIndex;

    recordIndex = 0;
    if ((u32)(unitCount - 1) >= 5U) {
        x3_assertFailed(x3_gRoboPosRecordIndexAssertMessage, x3_gRoboPosSourceFile, 221);
    }
    if (unitCount == 1) {
        return &x3_gRoboPosRecordKindOne;
    }
    if (unitCount == 2) {
        if ((x3_roboSpecialFlagsGet() & 0x40) == 0) {
            x3_xglSRand();
        }
        return &x3_gRoboPosRecordKindTwo;
    }
    if (unitCount == 3) {
        if ((x3_roboSpecialFlagsGet() & 0x40) == 0) {
            recordIndex = x3_xglSRand() % 3U;
        }
        return &x3_gRoboPosRecordSetA[recordIndex];
    }
    if (unitCount == 4) {
        if ((x3_roboSpecialFlagsGet() & 0x40) == 0) {
            recordIndex = x3_xglSRand() % 3U;
        }
        return &x3_gRoboPosRecordSetB[recordIndex];
    }
    if ((x3_roboSpecialFlagsGet() & 0x40) == 0) {
        recordIndex = x3_xglSRand() % 3U;
    }
    return &x3_gRoboPosRecordSetC[recordIndex];
}

extern const float x3_gRoboPosBaseDistance[6];
extern const char x3_gRoboPosBaseDistanceAssertMessage[56];

/* Base gap between the units of a row of nNum (0..4) units, from gRoboPosBaseDistance, as s32. */
s32 x3_roboPosBaseDistance(s32 unitCount) {
    if ((u32)unitCount >= 5U) {
        x3_assertFailed(x3_gRoboPosBaseDistanceAssertMessage, x3_gRoboPosSourceFile, 247);
    }
    return (s32)x3_gRoboPosBaseDistance[unitCount];
}

/* Swaps two table entries (unit pointers) at random indices once for each of the shuffleWordCount entries; does nothing for a count of 0 or less.
 */
void x3_shuffleWordTable(void **shuffledWords, s32 shuffleWordCount) {
    s32 firstSwapIndex;
    s32 secondSwapIndex;
    s32 remaining;
    void *swapWord;

    if (shuffleWordCount > 0) {
        remaining = shuffleWordCount;
        do {
            firstSwapIndex = x3_xglSRand() % shuffleWordCount;
            remaining -= 1;
            secondSwapIndex = x3_xglSRand() % shuffleWordCount;
            swapWord = shuffledWords[secondSwapIndex];
            shuffledWords[secondSwapIndex] = shuffledWords[firstSwapIndex];
            shuffledWords[firstSwapIndex] = swapWord;
        } while (remaining != 0);
    }
}

extern const char x3_gRoboPosListBufferAssertMessage[24];

/* Collects the units of the battle slots firstSlot up to endSlot that have a handle into unitList (capacity
 * listCapacity), setting *listCount; returns 1 when at least one was found. */
s32 x3_roboPosCollectUnits(s32 firstSlot, s32 endSlot, void **unitList, s32 listCapacity, s32 *listCount) {
    s32 battleSlot;
    void *unit;

    *listCount = 0;
    battleSlot = firstSlot;
    if (battleSlot < endSlot) {
        do {
            unit = x3_roboBattleUnitGet(battleSlot, x3_gRoboPosSourceFile, 273);
            battleSlot = battleSlot + 1;
            if ((u32)*listCount >= (u32)listCapacity) {
                x3_assertFailed(x3_gRoboPosListBufferAssertMessage, x3_gRoboPosSourceFile, 275);
            }
            if (x3_battleActorHasUnitHandle((BattleActor *)unit) != 0) {
                unitList[*listCount] = unit;
                *listCount = *listCount + 1;
            }
        } while (battleSlot < endSlot);
    }
    return *listCount != 0;
}

/* Lays out the battle: the party (slots 0..3) in a row at the front, the enemies (slots 4..12) by the record of their
 * count, then copies each unit's home position and rotation to its target. */
void x3_roboPosLayoutBattle(void) {
    BattleActor *unitList[9];
    s32 unitListCount;
    s32 battleSlot;
    BattleActor *battleActor;
    const RoboPosRecord *distanceRecord;
    s32 unitIndexValue;

    if (x3_roboPosCollectUnits(0, 4, (void **)unitList, 9, &unitListCount) != 0) {
        x3_roboPosPlaceRow(unitList, unitListCount, 40.0f, x3_roboPosBaseDistance(unitListCount), 1.0f, 3.14159265f);
    }
    if (x3_roboPosCollectUnits(4, 13, (void **)unitList, 9, &unitListCount) != 0) {
        distanceRecord = x3_roboPosRecordFor(unitListCount);
        if ((x3_roboSpecialFlagsGet() & 0x40) == 0) {
            x3_shuffleWordTable((void **)unitList, unitListCount);
        }
        x3_roboPosPlaceRow(unitList, distanceRecord->firstCount, -40.0f, x3_roboPosBaseDistance(distanceRecord->firstCount),
                        distanceRecord->firstScale, 0.0f);
        x3_roboPosPlaceRow(&unitList[distanceRecord->firstCount], distanceRecord->secondCount, -60.0f,
                        x3_roboPosBaseDistance(distanceRecord->secondCount), distanceRecord->secondScale, 0.0f);
    }
    for (battleSlot = 0; battleSlot < 13; battleSlot++) {
        battleActor = x3_roboBattleUnitGet(battleSlot, x3_gRoboPosSourceFile, 311);
        if (x3_battleActorHasUnitHandle(battleActor) != 0) {
            unitIndexValue = 0;
            if (battleSlot < 4) {
                unitIndexValue = 4;
            }
            battleActor->targetSlot = unitIndexValue;
            QuadwordCopy(&battleActor->homePosition, &battleActor->targetPosition);
            QuadwordCopy(&battleActor->homeRotation, &battleActor->targetRotation);
        }
    }
}

const float x3_gRoboPosHeights[4] = {0.0f, 8.0f, 16.0f, 24.0f};

const s32 x3_gRoboPosHeightWeightsDefault[4] = {30, 30, 25, 15};

const s32 x3_gRoboPosHeightWeightsForced[4] = {100, 0, 0, 0};

const s32 x3_gRoboPosHeightWeightsKey13[4] = {80, 20, 0, 0};

const s32 x3_gRoboPosHeightWeightsKey14[4] = {20, 40, 30, 10};

const s32 x3_gRoboPosHeightWeightsKey15[4] = {20, 30, 40, 10};

const s32 x3_gRoboPosHeightWeightsKey16[4] = {80, 20, 0, 0};

const float x3_gRoboPosBaseDistance[6] = {24.0f, 24.0f, 24.0f, 14.0f, 8.0f, 0.0f};

const RoboPosRecord x3_gRoboPosRecordKindOne = {1, 1.0f, 0, 1.0f};

const RoboPosRecord x3_gRoboPosRecordKindTwo = {2, 1.0f, 0, 1.0f};

const RoboPosRecord x3_gRoboPosRecordSetA[3] = {{1, 1.0f, 2, 1.39999998f}, {2, 1.39999998f, 1, 1.0f}, {3, 1.0f, 0, 1.0f}};

const RoboPosRecord x3_gRoboPosRecordSetB[3] = {
    {4, 1.0f, 0, 1.0f}, {2, 0.649999976f, 2, 1.85000002f}, {2, 1.85000002f, 2, 0.649999976f}};

const RoboPosRecord x3_gRoboPosRecordSetC[3] = {
    {3, 1.5f, 2, 0.899999976f}, {2, 0.800000012f, 3, 1.5f}, {1, 1.0f, 4, 1.5f}};

const char x3_gRoboPosListNumAssertMessage[16] = "nListNum < 5";

const char x3_gRoboPosSourceFile[16] = "robo_pos.euc.c";

const char x3_gRoboPosRecordIndexAssertMessage[24] = "0 < nNum && nNum <= 5";

const char x3_gRoboPosBaseDistanceAssertMessage[56] = "0 <= nNum && nNum < (int)NUM_OF(s_afBaseDistance)";

const char x3_gRoboPosListBufferAssertMessage[24] = "*pnListNum < nBufSize";
