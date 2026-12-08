/*
 * Battle command status application, and the test loop that plays battles one after another and awards the experience
 * of each victory (battle overlay). The loop is reached only through the unused test entry matuzawaTestEntry.
 */
#include "common.h"
#include "main/sceneStateLayout.h"
#include "main/battle_shared.h"
#include "ov02/scene_load.h"
#include "main/xgl_render.h"
#include "ov02/battle_scene.h"
#include "ov02/item_pool_bonus.h"
#include "ov02/battle_model_load.h"
#include "ov02/battle_text.h"
#include "ov02/battle_noop_callbacks.h"
#include "ov02/battleMapRecord.h"
#include "ov02/battle_advance.h"
#include "ov02/calc_hit.h"
#include "ov02/robo.h"
#include "main/partyRoster.h"
#include "shared.h"
#include "main/control_entry.h"
#include "main/poolBlock.h"
#include "ov02/battle_stat_flags.h"
#include "ov02/exp_record.h"
#include "ov02/calc.h"
#include "ov02/battle_drops.h"

void x3_hudDamageMarkersSetVisible(int value);

/* Applies the statuses of the command to the target with one roll for all its bits. */
void x3_calcStatAtk(BattleCombatant *attacker, CombatTarget *hitTarget) {
    int chance;
    int row;
    int mask;
    int bonus;

    chance = attacker->command->chance;
    row = attacker->command->statRow;
    mask = attacker->command->statMask;
    if (attacker->command->handlerKind == 2) {
        return;
    }
    if ((hitTarget->kindWord & 0xFF) == 0) {
        return;
    }
    if (hitTarget->unit->stats->hp == 0) {
        return;
    }
    if (attacker->command->actionKind == 5) {
        if (mask != 0) {
            x3_calcStatReset(hitTarget->unit, row, mask);
        }
        return;
    }
    if (mask == 0) {
        if (attacker->command->kind == 0 && x3_unitPoolBonusGet(attacker->unit, 3, 2, &bonus) != 0) {
            chance = 100;
            row = 0;
            mask = bonus;
        } else if (x3_unitPoolBonusGet(attacker->unit, 3, 4, &bonus) != 0) {
            mask = bonus;
            chance = 100;
            row = 1;
        } else {
            return;
        }
    }
    if (row == 0) {
        if (hitTarget->unit->stats->unk_24 & mask) {
            x3_damageMarkerAdd(hitTarget->unit->motionActor, 1);
            x3_hudDamageMarkersSetVisible(1);
            return;
        }
        if (hitTarget->unit->stats->unk_28 & mask) {
            chance /= 2;
        }
        if (mask == 2) {
            chance -= hitTarget->unit->stats->unk_15;
        }
    }
    if (chance < 0) {
        chance = 0;
    } else {
        chance = (chance > 100) ? 100 : chance;
    }
    if (x3_battleRollPercent(chance) != 0) {
        x3_calcStatSet(hitTarget->unit, row, mask);
        if (row == 0 && mask == 2) {
            hitTarget->unit->stats->linkedUnit = attacker->unit->stats->tblSlot;
        }
    }
}

void x3_xglRenderClearFrame(void);


#include "x3_memory.h"
#include "main/poolBlock.h"
#include "main/mcSaveImage.h" /* the option bytes are bytes of the save image */

extern XglRenderStateBlock x3_gRenderStateBlock;

void x3_xglCdReadQueueClear(void);

void x3_partyCostumesReset(void);

void x3_sefResetEffectSystem(void);

u32 x3_soundWorkBufferSize(u32 count);
void *x3_soundWorkSource(s32 soundSlotNumber, void *packetData, s32 packetSize);

void x3_sbNativeOwnersAddExtra(void);

void x3_cameraRegisterBcamNatives(void);

void x3_sbClearVmTables(void);

unsigned char *x3_XenoActorPoolInitDefault(void);
void x3_soundSetFullVolume(void);

/* Test harness: sets up the memory pools itself and plays one battle after another until battleAlwaysTrue returns 0,
 * awarding experience after each one, then tears the scene down and restores the render state. */
void x3_battleTestLoop(void) {
    s32 soundBufferSize;

    x3_xglRenderClearFrame();
    x3_gEnvFlags.color.red = 0;
    x3_gEnvFlags.color.green = 0x40;
    x3_gEnvFlags.color.alpha = 0x80;
    x3_gEnvFlags.color.blue = 0;
    x3_poolInit(x3_memUpperAt(X3_UPPER_POOL), X3_MEM_UPPER_SIZE);
    x3_xglCdReadQueueClear();
    x3_partyCostumesReset();
    x3_sefResetEffectSystem();
    soundBufferSize = x3_soundWorkBufferSize(2);
    x3_soundWorkSource(0, x3_poolBlockAlloc(soundBufferSize), soundBufferSize);
    x3_soundWorkSource(1, x3_poolBlockAlloc(soundBufferSize), soundBufferSize);
    x3_battleInit();
    x3_battleModelBlocksAlloc();
    x3_sbNativeOwnersAddExtra();
    x3_cameraRegisterBcamNatives();
    x3_gBattleStatusBlock.statusWords[0] = 1;
    x3_gBattleStatusBlock.statusWords[6] = 1;
    x3_gSubtitlesOption[0] = 1;
    for (;;) {
        x3_battleSceneInit();
        if (x3_battleAlwaysTrue() == 0) {
            break;
        }
        x3_poolBlockWalkReport();
        x3_sceneStartSubsystem();
        x3_battleSceneTeardown();
        x3_battleTestAwardExperience();
        x3_battleCallbackNoOp();
        x3_battleSpoilsSpinWait();
        x3_xglSleep();
    }
    x3_battleSceneTeardown();
    x3_xglRenderClearFrame();
    x3_gRenderStateBlock.finalPacketCallbacks[RENDER_FINAL_CALLBACK_BATTLE] = 0;
    x3_sbClearVmTables();
    x3_XenoActorPoolInitDefault();
    x3_sefResetEffectSystem();
    x3_soundSetFullVolume();
}

/* Experience and skill points awarded to each roster entry: the first three entries get the full share, the others
 * 0x50 percent of it (BATTLE_AWARD_REDUCED_PERCENT). */
#define BATTLE_AWARD_FULL_SHARE_COUNT 3
#define BATTLE_AWARD_REDUCED_PERCENT 0x50

/* Awards the experience and skill points of the battle result record to every roster entry (none after a defeat) and
 * applies the learn tables of every level gained; it awards no items. */
void x3_battleTestAwardExperience(void) {
    s32 entryId;
    s32 levelsGained;
    s32 experienceAward;
    s32 remaining;
    s32 nextLevel;
    s32 awardIndex;
    s32 skillPointAward;
    s32 level;
    s32 startLevel;
    BattleSpoils *spoils;
    LearnGroupEntry *learnedEntry;
    if (x3_advanceBlockGet()->advanceStatus != 2) {
        awardIndex = 0;
        spoils = x3_battleSpoilsGet();
        while (awardIndex < x3_battleCurrentRosterEntryCountGet()) {
            entryId = x3_battleCurrentRosterEntryIdGet(awardIndex);
            startLevel = x3_battleEntrySlot(entryId)->expLevel;
            if (awardIndex >= BATTLE_AWARD_FULL_SHARE_COUNT) {
                experienceAward = (spoils->exp * BATTLE_AWARD_REDUCED_PERCENT) / 100;
                skillPointAward = (spoils->skillPoints * BATTLE_AWARD_REDUCED_PERCENT) / 100;
            } else {
                experienceAward = spoils->exp;
                skillPointAward = spoils->skillPoints;
            }
            x3_skillPointsAdd(entryId, skillPointAward);
            levelsGained = x3_expAdd(entryId, experienceAward);
            if (levelsGained > 0) {
                nextLevel = startLevel + 1;
                remaining = levelsGained;
                do {
                    level = nextLevel;
                    nextLevel += 1;
                    learnedEntry = x3_groupEntryApply(entryId, level);
                    if (learnedEntry != 0) {
                        x3_battleCommandNameByKind(learnedEntry->kind, learnedEntry->id);
                    }
                    remaining -= 1;
                } while (remaining != 0);
            }
            awardIndex += 1;
        }
    }
}
