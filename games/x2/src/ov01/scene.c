#include "common.h"
#include "main/TiWindBase.h"
#include "main/gifState.h"
#include "main/nml_model_set.h"
#include "main/pad.h"
#include "main/face_point.h"
#include "main/sef.h"
#include "main/game_camera.h"
#include "main/xgl_cd_arena.h"
#include "main/gr_screen.h"
#include "main/text_window.h"
#include "main/choice_menu.h"
#include "main/text_marker.h"
#include "main/msg_state.h"
#include "main/sef_light_set.h"
#include "main/xenoActor.h"
#include "main/xgl_light.h"
#include "main/xgl_render.h"
#include "ov01/obj_slot.h"
#include "ov01/data_file_load.h"
#include "ov01/unit_cmd.h"
#include "ov01/unit_tbl.h"
#include "ov01/mons_slot.h"
#include "ov01/battle_init.h"
#include "ov01/calc.h"
#include "ov01/cmd_exec.h"
#include "ov01/tgt_select.h"
#include "ov01/choice_menu.h"
#include "ov01/scene_script.h"
#include "ov01/scene.h"
#include "ov01/data_record_get.h"
#include "ov01/think_dispatch.h"
#include "ov01/sb_vm.h"
#include "ov01/sb_natives_unit.h"
#include "ov01/menu.h"
#include "ov01/m_gs.h"
#include "ov01/handle_table.h"
#include "ov01/scene_load.h"
#include "main/game_snap_shot.h"
#include "main/xgl_thread.h"
#include "main/xgl_studio.h"
#include "main/game_data.h"
#include "x2_battle_tools.h"
#include "x2_detectors.h"
#include "x2_frame.h"

/* Cleared when the scene loop starts; no code of the overlay reads it. */
static int sceneLoopState;

/* Frames run by the scene loop (counted by ov01SceneLoop). */
static int ov01SceneFrames;

/* Scene init: runs the reset chain of the battle systems, makes the light block the default light set of xgl and
 * sef_light_set.c, resets the menus and text systems, clears the frame counter ov01SceneFrames and sets the draw
 * hook (sRender.battle_draw_callback) to ov01DrawAll. The light block is the 0x180-byte light set (see initLight,
 * sb_natives_unit.c). */
void x2_ov01SceneInit(void) {
    x2_ov01ResetAll();
    x2_dataFileInit();
    x2_battleWorkTablesReset();
    x2_ov01SceneInitDummy();
    x2_monsSlotReset();
    x2_unitInit();
    x2_dataVPadReset();
    x2_msgReset();
    x2_cmdSystemInit();
    x2_tgtSelectInit();
    x2_dataStateReset();
    x2_menuPanelRowsReset();
    x2_handleTableInit();
    x2_ov01SceneStateReset();
    x2_cameraInit();
    x2_xglLightSetDefault((XglLightSet *)x2_lightBlockGet());
    x2_sefLightSetsApply((XglLightSet *)x2_lightBlockGet());
    x2_choiceMenuResetAll();
    x2_textEntryPoolReset();
    x2_analyzePanelClear();
    x2_textWindowReset();
    x2_tiWindClearTables();
    ov01SceneFrames = 0;
    x2_sRender.battle_draw_callback = x2_ov01DrawAll;
}

/* Scene entry: culling ignore on, scene init, then the battle step chain. */
void x2_ov01SceneEnter(void) {
    /* PORT: the battle tools: the party and level arguments, the battle section of the run report. */
    x2_battle_tools_begin();
    x2_xglCullingIgnore();
    x2_ov01SceneInit();
    x2_ov01StepChainStart();
}

int x2_pauseProc(void);
int x2_ov01SceneIsDone(void);

/*
 * PORT: a frame that holds no start of a logic frame draws the battle again as the logic frame
 * before it left it, with no time gone by (x2_StepDrawRun), as the field's loop does: the cameras
 * and the actors at the part of the logic frame that the picture shows, the settings of the model
 * library's frame that the logic frame gave, the effects' hooks, and in the render step what the
 * logic frame's hooks and text drew.
 */
static void ov01SceneDrawRun(void) {
    x2_StepDrawRun = 1;
    x2_StepShown = x2_StepReached;
    x2_xglStudioStepShow(x2_StepReached);
    x2_pxyFrameSettingsAgain();
    x2_XenoActorDrawAgainBegin();
    x2_XenoActorDisp();
    x2_sefExecEffect();
    x2_xglSleepFrame();
    x2_StepDrawRun = 0;
}

/*
 * Scene frame loop: each frame runs the update and draw passes (scripts, objects, camera, actors, effects, text
 * and messages) unless the wait hook pauseProc holds it, counts ov01SceneFrames, and ends when the scene is
 * done or the soft-reset combination is pressed (ov01SoftResetPressed; that sets CONTROL_SOFT_RESET and stops the
 * gif effect).
 *
 * PORT: a frame shorter than a logic frame advances in pieces (zstep.h). The battle runs its logic frame on
 * the piece that starts one, and a frame that holds no start of a logic frame runs the battle's draw code
 * again (ov01SceneDrawRun). The encounter's break effect, which draws the picture before into the next, is drawn
 * at the part of the logic frame of every picture (x2_gifStateEffectDraw).
 */
void x2_ov01SceneLoop(void) {
    sceneLoopState = 0;
    x2_xglRenderClearSkipOn();
    for (;;) {
        if (!x2_GameStepFrameBegin()) {
            ov01SceneDrawRun();
            continue;
        }
        x2_StepShown = x2_StepReached;
        if (x2_ov01SoftResetPressed()) {
            x2_gameWork.control |= CONTROL_SOFT_RESET;
            x2_gifStateDisableEffect();
            break;
        }
        x2_pxySetMode4Flag();
        if (x2_gifStateEffectReady() == 1) {
            x2_pxyRequestOverlayPass();
        }
        if (!x2_pauseProc()) {
            /* PORT: the battle tools' frame: the switches and the effect probe. */
            x2_battle_tools_frame();
            x2_sbRunAll();
            x2_ov01UpdateAll();
            x2_cameraApplyView();
            x2_tiWindAdvanceAll();
            x2_XenoActorDoit();
            /* PORT: keep and apply the picture camera before XenoActorDisp so model/map culling
             * matches the camera pxyFlush draws with, then restore the logic camera before
             * x2_sefExecEffect and the scene-done check. */
            x2_xglStudioStepKeep(x2_xglStepLogicFrame());
            if (x2_xglStudioStepCut(0)) {
                x2_frame_camera_cut();
            }
            x2_xglStudioStepShow(x2_StepReached);
            x2_XenoActorDisp();
            x2_xglStudioStepRestore();
            x2_ov01EffectPauseSet(0);
            x2_sefExecEffect();
            x2_textUpdate();
            x2_msgUpdateTimed();
            x2_msgQueueClose();
            if (x2_ov01SceneIsDone() == 1) {
                break;
            }
            ov01SceneFrames++;
        }
        x2_GameSnapShotCheck();
        /* PORT: what the logic frame set in the model library and the cameras it left, for the
         * pictures of the rest of the logic frame, and the cameras of this picture. */
        x2_pxyFrameSettingsKeep();
        x2_xglStudioStepKeep(x2_xglStepLogicFrame());
        x2_xglStudioStepShow(x2_StepReached);
        x2_xglSleepFrame();
    }
    x2_StepShown = 1.0f;
    x2_xglRenderClearSkipOff();
}

/* 1 when START is pressed on pad 0 while L1, L2, R1, R2 and SELECT are held (the soft reset). */
int x2_ov01SoftResetPressed(void) {
    PadRecord *pad = &x2_PadData[0];
    /* 64-bit (codegen): keeps the mask in one register for the and and the compare; an int gives andi. */
    u64 held;

    if (pad->pressed & PAD_START) {
        held = pad->directionHeld;
        if ((held & PAD_SOFT_RESET_HELD) == PAD_SOFT_RESET_HELD) {
            return 1;
        }
    }
    return 0;
}

/* Wait hook polled by the frame loop; it never reports a wait. */
int x2_pauseProc(void) {
    return 0;
}

/* Scene end: release the scene, reset the tables, clear the draw hook (sRender.battle_draw_callback). */
void x2_ov01SceneEnd(void) {
    /* PORT: the battle's status is final: the end of the report's battle section. */
    x2_battle_tools_end();
    /* Detector hook: the battle is over, its last turn is no longer waited for. */
    x2_detect_battle_end();
    x2_ov01SceneRelease();
    x2_ov01ResetAll();
    x2_sRender.battle_draw_callback = 0;
    x2_xglCdArenaClose();
}

/* Scene release: culling ignore off, counters cleared, records of the scene key
 * released (sbThreadsRelease), actors released, tables cleared. */

void x2_ov01SceneRelease(void) {
    x2_xglCullingIgnoreOff();
    x2_keyBuffClear();
    x2_sbThreadsRelease(x2_ov01ScriptKeyGet());
    x2_XenoActorReleaseAll();
    x2_ov01SceneSystemsShutdown();
    x2_partySnapshotBuild();
    x2_ov01ClearTables();
}

/* Frames run by the scene loop (ov01SceneFrames, counted by ov01SceneLoop). */
int x2_ov01SceneFrameCount(void) {
    return ov01SceneFrames;
}

extern int x2_ov01SceneDone;

/* Scene done flag, set by the last step ov01StepFinish. */
int x2_ov01SceneIsDone(void) {
    return x2_ov01SceneDone;
}

/* Keeps the given unit when it is still valid; otherwise a random valid unit of
 * the player side (unitTblGet side 0) is returned, or 0 when there is none. */
/* Player-side party slots (unitTblGet side 0 returns 3; one spare). */
#define UNIT_SELECT_SLOT_COUNT 4
/* Entry indices below this are player characters. */
#define UNIT_SELECT_PL_INDEX_LIMIT 8

BattleUnit *x2_selectPL(BattleUnit *keep) {
    BattleUnit **table;
    BattleUnit *picked[UNIT_SELECT_SLOT_COUNT];
    int count;
    int i;
    int pickedCount;
    int idx;

    if (keep != 0) {
        if (x2_calcBattleChk(keep) != 0) {
            if (keep->stats->key < UNIT_SELECT_PL_INDEX_LIMIT) {
                return keep;
            }
        }
    }

    if (x2_unitLiveNumGet2(0) == 0) {
        return 0;
    }

    i = 0;
    count = x2_unitTblGet(0, &table);
    pickedCount = 0;
    if (count > 0) {
        for (; i < count; i++) {
            if (table[i] != 0 && x2_calcBattleChk(table[i]) != 0 && table[i]->stats->key < UNIT_SELECT_PL_INDEX_LIMIT) {
                picked[pickedCount] = table[i];
                pickedCount++;
            }
        }
    }

    if (pickedCount == 0) {
        return 0;
    }

    idx = x2_rnd(pickedCount - 1);
    return picked[idx];
}


/* Effect group of the battle start bonus effect; its record is 1 (boost), 2 (party) or 3 (both). */
#define BONUS_EFFECT_GROUP 0x154

/*
 * Battle start bonuses of the cfEvent: CF_EVENT_BOOST_BONUS adds 1..3 stocks to the boost gauge of side 0,
 * CF_EVENT_PARTY_BONUS raises the party units (units with key 11..15 get 100 or 200 current, the others 1..3
 * levels). With any bonus every unit's unitValue is cleared and the bonus effect starts.
 */
void x2_battleStartBonusApply(void) {
    struct EffectRequest request;
    BattleUnit **units;
    BattleUnit **list; /* the second loop walks a copy of units; on units itself it reloads units every pass */
    int count;
    int i;
    int record;

    record = 0;
    if (x2_cfEventGet() & CF_EVENT_BONUSES) {
        count = x2_unitTblGet(0, &units);
        if (x2_cfEventGet() & CF_EVENT_BOOST_BONUS) {
            record = 1;
            x2_boostGaugeAddStock(x2_boostGaugeSelect(0), x2_rnd(2) + 1);
        }
        if (x2_cfEventGet() & CF_EVENT_PARTY_BONUS) {
            for (i = 0; i < count; i++) {
                if (units[i] != 0) {
                    if ((unsigned int)((unsigned short)units[i]->stats->key - 11) < 5) {
                        x2_unitCurrentAdd(units[i], x2_rnd(1) * 100 + 100);
                    } else {
                        x2_unitLevelAdd(units[i], x2_rnd(2) + 1);
                    }
                }
            }
            record = 2;
        }
        if ((x2_cfEventGet() & CF_EVENT_BONUSES) == CF_EVENT_BONUSES) {
            record = 3;
        }
        if (count > 0) {
            list = units;
            i = count;
            do {
                if (*list != 0) {
                    (*list)->stats->waitCounter = 0;
                }
                list++;
            } while (--i != 0);
        }
        memset(&request, 0, sizeof(request));
        request.key = (BONUS_EFFECT_GROUP << 12) | record;
        x2_sefCreateEffect(&request);
    }
}

/* Scene done flag, set by ov01StepFinish and read by the scene steps of scene_load.c and scene_finish.c. */
int x2_ov01SceneDone;
