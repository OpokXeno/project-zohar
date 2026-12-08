/* The steps of a place (gameScene.c) and the frame of play. */
#ifndef INCLUDE_MAIN_GAMESCENE_H
#define INCLUDE_MAIN_GAMESCENE_H

#include "shared.h"
#include "main/gameRoutineStack.h"
#include "main/rg_dispmodel.h"

/* The steps of the session. Each takes the work frame of the step stack. */
void x3_gameRuntimeFullReset(GameRoutineFrame *frame);
void x3_gameResetRuntimeState(GameRoutineFrame *frame);
void x3_gameStopTasks(GameRoutineFrame *frame);
void x3_gameEnterPadRepeatState(GameRoutineFrame *frame);
void x3_debugStageMenuStep(GameRoutineFrame *frame);
void x3_gameStartSelectedMap(GameRoutineFrame *frame);
void x3_gameStartDefaultMap(GameRoutineFrame *frame);
void x3_gameStartSavedPlacement(GameRoutineFrame *frame);
void x3_gameStartRequestedMap(GameRoutineFrame *frame);
void x3_debugPrintValue(GameRoutineFrame *frame);
void x3_gameLoadMapStep(GameRoutineFrame *frame);
void x3_gameWaitSceneLoad(GameRoutineFrame *frame);
void x3_gameSetupSceneMemory(GameRoutineFrame *frame);
void x3_gameInitSceneSubsystems(GameRoutineFrame *frame);
void x3_sceneRecordUpdate(GameRoutineFrame *frame);
void x3_gameSetupSceneNatives(GameRoutineFrame *frame);
void x3_gameStartSbImage(GameRoutineFrame *frame);
void x3_gameSendSceneColor(GameRoutineFrame *frame);
void x3_gameStartPlaceMusic(GameRoutineFrame *frame);
void x3_gameStartSbImageClearColor(GameRoutineFrame *frame);
void x3_gameMainPlayStep(GameRoutineFrame *frame);
void x3_gamePartySwitchStart(GameRoutineFrame *frame);
void x3_gamePartySwitchWait(GameRoutineFrame *frame);
void x3_gameRequestContactBattle(GameRoutineFrame *frame);
void x3_gameRequestScriptedBattle(GameRoutineFrame *frame);
void x3_gameSuspendPlaceScript(GameRoutineFrame *frame);
void x3_gameActorSetupStep(GameRoutineFrame *frame);
void x3_gameRunBattle(GameRoutineFrame *frame);
void x3_gameResetSlotAndResume(GameRoutineFrame *frame);
void x3_gameApplyResumeAction(GameRoutineFrame *frame);
void x3_gameStartWaitFrames(GameRoutineFrame *frame);
void x3_gameSceneEndEnvironment(GameRoutineFrame *frame);
void x3_gameResetFlagsAndAdvance(GameRoutineFrame *frame);
void x3_gameSceneEndShutdown(GameRoutineFrame *frame);
void x3_gameResetFlagsAndWait(GameRoutineFrame *frame);
void x3_gameWaitSceneDone(GameRoutineFrame *frame);
void x3_gameAbortSceneShutdown(GameRoutineFrame *frame);
void x3_gameResetFlagsAndFinish(GameRoutineFrame *frame);
void x3_gameFinishSceneReset(GameRoutineFrame *frame);

/* The probe block of the player's slide move (PlayerKindBlock.probeBlock): entry is the actor the player touched and
 * localX, localZ say on which side, which decides the start of a contact battle. */
static inline SlideProbeHit *x3_gameScenePlayerProbe(RgDispModel *unit) {
    return &unit->block.player.probeBlock;
}

/* The kind of the field enemies' units (RgDispModel.spawnKind) that can start a contact battle. Their block is
 * CastCharacterKindBlock: its sourceId is the bit of the save word table set when the enemy is beaten (0 for none),
 * variantId the battle, playingHandle the script thread (negative for none). */
#define GAME_SCENE_ENEMY_KIND 4

#endif /* INCLUDE_MAIN_GAMESCENE_H */
