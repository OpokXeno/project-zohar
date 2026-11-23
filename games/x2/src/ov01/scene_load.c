/*
 * Battle step chain (each step sets its successor with ov01StepSetNext; a
 * wait step pushes ov01StepAwaitLoads as the fallback): ov01StepChainStart starts it;
 * ov01StepSceneScript -> ov01StepLoadBattleFiles -> ov01StepStartBlockLoad -> ov01StepAwaitBlockLoad ->
 * ov01StepOpenHandles -> ov01StepBindAndShow -> ov01StepLoadPartyIds (party ids) -> ov01StepSpawnPartyMember
 * (spawn party member) -> ov01StepLoadPartyMember -> ov01StepAwaitPartyLoad -> ov01StepNextPartyMember
 * (next member) -> ov01StepStartEnemies -> ov01StepSpawnEnemy (spawn enemy) -> ov01StepLoadEnemy
 * -> ov01StepAwaitEnemyLoad -> ov01StepNextEnemy (next enemy or battle start) -> ov01StepBattle
 * (scene_finish.c).
 */
#include "common.h"
#include "main/gifState.h"
#include "main/sef.h"
#include "ov01/obj_slot.h"
#include "ov01/data_file_load.h"
#include "ov01/data_unit_org_get.h"
#include "ov01/unit_cmd.h"
#include "ov01/mons_slot.h"
#include "ov01/battle_init.h"
#include "ov01/choice_menu.h"
#include "ov01/scene.h"
#include "ov01/scene_load.h"
#include "ov01/scene_finish.h"
#include "ov01/scene_script.h"
#include "ov01/effect_pos.h"
#include "zohar/zlog.h"
#include "zohar/zrt.h"
#include "zohar/zgame.h"
#include "ov01/sb_vm.h"
#include "ov01/sb_natives.h"
#include "ov01/sb_natives_unit.h"
#include "ov01/menu.h"
#include "ov01/act_step_icon.h"
#include "ov01/menu_wep_sp_panel.h"
#include "ov01/menu_unit_panel.h"
#include "ov01/menu_icon_list.h"
#include "ov01/menu_combo_panel.h"
#include "ov01/menu_panel.h"
#include "ov01/handle_state.h"
#include "ov01/snd_play.h"
#include "ov01/think_dispatch.h"
#include "ov01/mons_slot_show.h"
#include "main/pt_member.h"

/* Handles of the battle setup: the stream buffer and the sound/monster slot handle (ov01StepOpenHandles). */
static struct DataStreamEntry *ov01StreamBuffer[1] = {0};
static struct MonsSlot *monsSlotHandle = 0;
/* The unit being spawned and its data slot (dataUnitFileLoad), kept between the spawn, load and await steps. */
static struct DataSlot *ov01CurSlot = 0;
static BattleUnit *ov01CurUnit = 0;
/* Party and enemy spawn cursors and their record lists (ov01PartyListGet, monsTblGet; both lists hold TgtSlot spawn
 * records). */
static int ov01PartyIndex = 0;
static int ov01EnemyIndex = 0;
static TgtSlot *ov01EnemyList = 0;
static TgtSlot *ov01PartyList = 0;
/* Load-done flag and owner of the pending load (ov01LoadBlockStart, ov01LoadRequest). */
static int ov01LoadDone;
static struct DataSlot *ov01LoadOwner;
void x2_ov01LoadBlockStart(void);
void x2_ov01StepLoadPartyMember(struct SaveStack *context);
void x2_ov01StepNextEnemy(struct SaveStack *context);
void x2_ov01StepStartBlockLoad(struct SaveStack *context);
void x2_ov01StepAwaitBlockLoad(struct SaveStack *context);
void x2_ov01StepOpenHandles(struct SaveStack *context);
void x2_ov01StepBindAndShow(struct SaveStack *context);
void x2_ov01StepLoadPartyIds(struct SaveStack *context);
void x2_ov01StepSpawnPartyMember(struct SaveStack *context);
void x2_ov01StepNextPartyMember(struct SaveStack *context);
void x2_ov01StepStartEnemies(struct SaveStack *context);
void x2_ov01StepSpawnEnemy(struct SaveStack *context);
void x2_ov01StepLoadEnemy(struct SaveStack *context);
void x2_ov01StepAwaitEnemyLoad(struct SaveStack *context);
void x2_ov01StepAwaitLoads(struct SaveStack *context);

/*
 * The loads. The original ran each one on a thread of the console's kernel (priority 8, a 0x1000-byte stack of its
 * own) that ended itself when the load was done, while the step chain polled ov01LoadDone. The game runs on one
 * thread here: the load entry runs to its end inside the call that starts it, and the wait steps find the load done.
 */
void x2_ov01LoadComplete(void);
void x2_ov01LoadCompleteForOwner(void);
extern int x2_ov01SceneDone;
void x2_ov01StepSceneScript(struct SaveStack *context);
void x2_ov01StepLoadBattleFiles(struct SaveStack *context);

/* Load entry: uploads the battle sound effects to the sound driver (dataBattleSeUpload) and marks the load done
 * (ov01LoadDone). */
void x2_ov01LoadComplete(void) {
    x2_dataBattleSeUpload();
    ov01LoadDone = 1;
}

/* Starts the load of ov01LoadComplete. */
void x2_ov01LoadBlockStart(void) {
    ov01LoadDone = 0;
    x2_ov01LoadComplete();
}

/* Load entry of ov01LoadRequest: passes the owner (ov01LoadOwner) to dataSlotVoiceUpload, which uploads its
 * voice bank, and marks the load done. */
void x2_ov01LoadCompleteForOwner(void) {
    x2_dataSlotVoiceUpload(ov01LoadOwner);
    ov01LoadDone = 1;
}

/* Load request for an owner object: when handleStateGet reports the data present
 * the load is marked done at once; otherwise the owner is kept in ov01LoadOwner and
 * the load ov01LoadCompleteForOwner runs. */
void x2_ov01LoadRequest(struct DataSlot *owner) {
    if (x2_handleStateGet(owner->handle) != 0) {
        ov01LoadDone = 1;
        return;
    }
    ov01LoadOwner = owner;
    ov01LoadDone = 0;
    x2_ov01LoadCompleteForOwner();
}

/* Load-done flag (ov01LoadDone), polled by the wait steps. */
int x2_ov01LoadIsDone(void) {
    return ov01LoadDone;
}

/* Step-chain start: a new save stack (ov01StackNew), the first step ov01StepSceneScript,
 * and the scene done flag ov01SceneDone cleared. */
void x2_ov01StepChainStart(void) {
    x2_ov01StepSetNext(x2_ov01StackNew(), x2_ov01StepSceneScript);
    x2_ov01SceneDone = 0;
}

/* Wait-and-pop step: once no CD read is pending and no load wait is pending, pops
 * the saved continuation (ov01StackPop, ov01StackPop). */
void x2_ov01StepAwaitLoads(struct SaveStack *context) {
    if ((x2_dataCdSync() == 0) && (x2_sefCheckLoad() == 0)) {
        x2_ov01StackPop(context);
    }
}

/* Scene data step: prepares the scene records (the failure paths of the original
 * spin forever), then continues to ov01StepLoadBattleFiles. */
void x2_ov01StepSceneScript(struct SaveStack *context) {
    struct SbImageHeader *key;

    x2_runtimeInit();
    key = x2_ov01ScriptKeyGet();
    if (x2_sbLibraryLink(key, x2_ov01ScriptImageGet()) == 0) {
        for (;;) {
        }
    }
    x2_sbStartImage(x2_ov01ScriptKeyGet());
    x2_ov01StepSetNext(context, x2_ov01StepLoadBattleFiles);
}

/* Init step: enables the GIF resCmdEffect (gifStateEnableEffect), runs four init calls and
 * continues to ov01StepStartBlockLoad with ov01StepAwaitLoads as the fallback. */
void x2_ov01StepLoadBattleFiles(struct SaveStack *context) {
    x2_gifStateEnableEffect();
    x2_dataFaceFileLoad();
    x2_dataStatFileLoad();
    x2_dataCdArenaOpen();
    x2_dataBattleSeLoad();
    x2_ov01StepSetNext(context, x2_ov01StepStartBlockLoad);
    x2_ov01StackPush(context, x2_ov01StepAwaitLoads);
}

/* Starts the block load (ov01LoadBlockStart) and continues to ov01StepAwaitBlockLoad. */
void x2_ov01StepStartBlockLoad(struct SaveStack *context) {
    x2_ov01LoadBlockStart();
    x2_ov01StepSetNext(context, x2_ov01StepAwaitBlockLoad);
}

/* Waits for the block load, then continues to ov01StepOpenHandles. */
void x2_ov01StepAwaitBlockLoad(struct SaveStack *context) {
    if (x2_ov01LoadIsDone() != 0) {
        x2_ov01StepSetNext(context, x2_ov01StepOpenHandles);
    }
}

/* Opens two handles (monsSlotHandle, ov01StreamBuffer) and continues to ov01StepBindAndShow. */
void x2_ov01StepOpenHandles(struct SaveStack *context) {
    UnitScriptEvent event;

    x2_menuStatPreObjCreate();
    x2_seVoiceStartTagged(2, 4);
    monsSlotHandle = x2_monsSlotCreate();
    ov01StreamBuffer[0] = x2_dataStreamOpen(x2_monsTblMapNoGet(), 0);
    event.unit = 0;
    x2_unitScriptEventSend(6, &event);
    x2_ov01StepSetNext(context, x2_ov01StepBindAndShow);
    x2_ov01StackPush(context, x2_ov01StepAwaitLoads);
}

/* Binds the two handles, then continues to ov01StepLoadPartyIds. */
void x2_ov01StepBindAndShow(struct SaveStack *context) {
    x2_monsSlotCopyParams(monsSlotHandle, ov01StreamBuffer[0]);
    x2_monsSlotShow(monsSlotHandle);
    x2_nmlModelEnableSubWindow0();
    x2_ov01StepSetNext(context, x2_ov01StepLoadPartyIds);
}

/* Reads the three party ids (memberIds of ptGetStatusBlock) into ov01PartyList, runs the
 * party setup (posDataGet, effectPosTableSet) and continues to ov01StepSpawnPartyMember. */
void x2_ov01StepLoadPartyIds(struct SaveStack *context) {
    int source_index;
    int entry_index;
    unsigned char *src;
    unsigned char byte;
    struct EffectPosRecord *positions;

    source_index = 0;
    entry_index = 0;
    ov01PartyIndex = 0;
    ov01PartyList = x2_ov01PartyListGet();
    do {
        src = x2_ptGetStatusBlock()->memberIds + source_index;
        source_index += 1;
        byte = *src;
        ov01PartyList[entry_index].charaId = byte;
        entry_index += 1;
    } while (source_index < 3);
    positions = x2_posDataGet();
    if (positions == 0) {
        /* The battle script never chose a position table (posDataSet): the original would read address 0 here. The
         * start of a battle with an enemy group the place does not know (battle=) ends the run with a message. */
        zlog_write(zlog_channel("x2"), ZLOG_ERROR,
                   "the battle script of place %d gave no position table for the enemy group %d: the group does not belong to this place",
                   (int)x2_gameWork.mapId, (int)x2_gameWork.encounterTarget);
        zrt_coop_request_exit(Z_EXIT_ERROR);
        return;
    }
    x2_effectPosTableSet(positions);
    x2_ov01StepSetNext(context, x2_ov01StepSpawnPartyMember);
}

/* Spawns party member ov01PartyIndex with unitPlCreate (unitPlCreate) and sets its
 * fields; a zero id skips to ov01StepNextPartyMember. Continues to ov01StepLoadPartyMember. */
void x2_ov01StepSpawnPartyMember(struct SaveStack *context) {
    int id;
    BattleUnit *object;

    id = ov01PartyList[ov01PartyIndex].charaId;
    if (id == 0) {
        x2_ov01StepSetNext(context, x2_ov01StepNextPartyMember);
        return;
    }
    object = x2_unitPlCreate(id);
    ov01CurUnit = object;
    x2_unitLoadSnapshot(object, ov01PartyList[ov01PartyIndex].position);
    x2_unitSetAngleDegrees(ov01CurUnit, ov01PartyList[ov01PartyIndex].direction);
    ov01CurUnit->stats->spawnArgC = 0;
    ov01CurUnit->stats->spawnArgD = 0;
    ov01CurSlot = x2_dataUnitFileLoad(id);
    x2_unitEffectFilesSetup(id);
    x2_ov01StepSetNext(context, x2_ov01StepLoadPartyMember);
    x2_ov01StackPush(context, x2_ov01StepAwaitLoads);
}

/* Binds the spawned party member and starts its load (ov01LoadRequest); continues
 * to ov01StepAwaitPartyLoad. */
void x2_ov01StepAwaitPartyLoad(struct SaveStack *context);

void x2_ov01StepLoadPartyMember(struct SaveStack *context) {
    Ov01Command command;

    x2_unitBindActors(ov01CurUnit, ov01CurSlot);
    x2_unitFadeIn(ov01CurUnit);
    command.command = UNIT_CMD_FINISH;
    x2_unitCmdSet(ov01CurUnit, &command);
    x2_ov01LoadRequest(ov01CurSlot);
    x2_ov01StepSetNext(context, x2_ov01StepAwaitPartyLoad);
}

/* Waits for the party member's load, then continues to ov01StepNextPartyMember. */
void x2_ov01StepAwaitPartyLoad(struct SaveStack *context) {
    if (x2_ov01LoadIsDone() != 0) {
        x2_ov01StepSetNext(context, x2_ov01StepNextPartyMember);
    }
}

/* Next party member: ov01PartyIndex counts up; below three it goes back to
 * ov01StepSpawnPartyMember, else menuStatRecordsCreate runs and the enemy step starts (ov01StepStartEnemies). */
void x2_ov01StepNextPartyMember(struct SaveStack *context) {
    int count;
    int more;

    count = ov01PartyIndex + 1;
    more = count < 3;
    ov01PartyIndex = count;
    if (more != 0) {
        x2_ov01StepSetNext(context, x2_ov01StepSpawnPartyMember);
        return;
    }
    x2_menuStatRecordsCreate();
    x2_ov01StepSetNext(context, x2_ov01StepStartEnemies);
}

/* Enemy list start: resets ov01EnemyIndex and takes the enemy list from monsTblGet. */
void x2_ov01StepStartEnemies(struct SaveStack *context) {
    ov01EnemyIndex = 0;
    ov01EnemyList = x2_monsTblGet();
    x2_ov01StepSetNext(context, x2_ov01StepSpawnEnemy);
}

/* Spawns enemy ov01EnemyIndex with unitEnCreate (unitEnCreate) and sets its fields and
 * sub record; continues to ov01StepLoadEnemy. */
void x2_ov01StepSpawnEnemy(struct SaveStack *context) {
    int id;
    BattleUnit *object;

    id = ov01EnemyList[ov01EnemyIndex].charaId;
    object = x2_unitEnCreate(id);
    ov01CurUnit = object;
    x2_unitLoadSnapshot(object, ov01EnemyList[ov01EnemyIndex].position);
    x2_unitSetAngleDegrees(ov01CurUnit, ov01EnemyList[ov01EnemyIndex].direction);
    ov01CurUnit->stats->spawnArgC = ov01EnemyList[ov01EnemyIndex].spawnArgC;
    ov01CurUnit->stats->spawnArgD = ov01EnemyList[ov01EnemyIndex].spawnArgD;
    ov01CurSlot = x2_dataUnitFileLoad(id);
    x2_unitEffectFilesSetup(id);
    x2_ov01StepSetNext(context, x2_ov01StepLoadEnemy);
    x2_ov01StackPush(context, x2_ov01StepAwaitLoads);
}

/* Binds the enemy and starts its load (ov01LoadRequest); continues to ov01StepAwaitEnemyLoad. */
void x2_ov01StepLoadEnemy(struct SaveStack *context) {

    x2_unitBindActors(ov01CurUnit, ov01CurSlot);
    x2_unitFadeIn(ov01CurUnit);
    x2_ov01LoadRequest(ov01CurSlot);
    x2_ov01StepSetNext(context, x2_ov01StepAwaitEnemyLoad);
}

/* Waits for the enemy's load, then continues to ov01StepNextEnemy. */
void x2_ov01StepAwaitEnemyLoad(struct SaveStack *context) {
    if (x2_ov01LoadIsDone() != 0) {
        x2_ov01StepSetNext(context, x2_ov01StepNextEnemy);
    }
}

/* ov01 0x00AA4670, in a part of the overlay that has no C file yet. */

/* Enemies in an enemy list at most; the list ends early at a record with id 0. */
#define OV01_ENEMY_MAX 5
/* streamPlayByKey key of the line a party member says when the battle starts. */
#define BATTLE_START_STREAM 6

/*
 * Next enemy: spawns the next one of the enemy list (ov01StepSpawnEnemy); after the last it builds the battle
 * menus and panels, starts the battle music and the opening line of a party member (selectPL), probes
 * the heap and continues to ov01StepBattle.
 */
void x2_ov01StepNextEnemy(struct SaveStack *context) {
    BattleUnit *speaker;

    ov01EnemyIndex++;
    if (ov01EnemyIndex < OV01_ENEMY_MAX && ov01EnemyList[ov01EnemyIndex].charaId != 0) {
        x2_ov01StepSetNext(context, x2_ov01StepSpawnEnemy);
        return;
    }
    x2_menuStockObjCreate();
    x2_menuBoostObjCreate();
    x2_menuKeyGuideObjCreate();
    x2_menuBoostGaugeCreate();
    x2_actStepIconCreate();
    x2_menuWepSpPanelNew();
    x2_menuTargetListNew();
    x2_menuUnitPanelNew();
    x2_menuIconListNew();
    x2_menuComboPanelNew();
    x2_menuPanelCreate();
    x2_menuTgtStatusNew();
    x2_objEnCurCreateAtOrigin();
    x2_battleStartBonusApply();
    x2_bgmPlayTrack(x2_bgmIndexGet());
    speaker = x2_selectPL(0);
    if (speaker != 0) {
        x2_streamPlayByKey(speaker, BATTLE_START_STREAM);
    }
    x2_cfEventGet();
    x2_ov01HeapProbeLargeAlloc();
    x2_ov01StepSetNext(context, x2_ov01StepBattle);
}
