/*
 * Original TU 93: 0x00ab2f40..0x00ab3200 (8 functions)
 */
#include "common.h"
#include "ov02/robo_param.h"
#include "ov02/robo_res.h"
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
#include "shared.h"
#include "main/battle_shared.h"
#include "ov02/robo.h"
#include "ov02/robo_map.h"
#include "ov02/robo_battle.h"
#include "main/sb_vm.h"
#include "main/sb_natives.h"

typedef int s32;

typedef float f32;

typedef unsigned char u8;

/* VM native menuCtrl: runs the menu command (second argument) on the battle unit named by the first argument. */
int x3_roboScriptNativeMenuCtrl(SbThread *thread, int *status) {
    BattleActor *battleUnit;
    s32 unitId;
    s32 valueToSet;

    unitId = x3_vmArgGet(thread, 1);
    battleUnit = x3_roboCurrentBattleUnitGet(unitId);
    valueToSet = x3_vmArgGet(thread, 2);
    x3_battleMenuCommandRun(battleUnit, valueToSet);
    return 1;
}

/* VM native tutorial: the current thread slot of gBattleRequest, or -1 when the slot is not saved. */
int x3_roboScriptNativeTutorial(SbThread *thread, int *status) {
    if (!(x3_gBattleRequest.battleFlags & BATTLE_REQUEST_SLOT_SAVED)) {
        return -1;
    }
    return x3_gBattleRequest.enemySlot;
}

#include "main/battleHudWidgets.h"

/* VM native showCursor: sets the message window origin from arguments 1 (x) and 2 (y) and turns the cursor on. */
int x3_roboScriptNativeShowCursor(SbThread *thread, int *status) {
    PointerRingOrigin position;
    s32 x = x3_vmArgGet(thread, 1);
    s32 y = x3_vmArgGet(thread, 2);

    position.y = y;
    position.x = x;
    x3_pointerRingSetOrigin(position);
    x3_pointerRingSetActive(1);
    return 1;
}

/* VM native hideCursor: turns the cursor off. */
int x3_roboScriptNativeHideCursor(SbThread *thread, int *status) {
    x3_pointerRingSetActive(0);
    return 0;
}

/* VM native mapRotXY: sets the rotation of the battle map from two arguments given in hundredths of a degree. */
int x3_roboScriptNativeMapRotXY(SbThread *thread, int *status) {
    f32 yawArg;
    f32 pitchArg;
    float unitsPerDegree;
    RoboBattleState *battleState;

    yawArg = x3_vmArgGet(thread, 1);
    pitchArg = x3_vmArgGet(thread, 2);
    unitsPerDegree = 100.0f;
    battleState = x3_roboBattleStateBlockGet();
    x3_roboMapSetAngles(battleState, ((zgs_console_div(yawArg, unitsPerDegree)) / 180.0f) * PI_F,
                        ((pitchArg / 100.0f) / 180.0f) * PI_F);
    return 0;
}

/* VM native specialFlag: writes the first argument into the special flag word of the battle (no unit is selected). */
int x3_roboScriptNativeSpecialFlag(SbThread *thread, int *status) {
    s32 specialFlags;

    specialFlags = x3_vmArgGet(thread, 1);
    x3_roboSpecialFlagsSet(specialFlags);
    return 0;
}

/* VM native isManual: 1 when the unit named by the first argument is under manual control (or the leader), else 0. */
int x3_roboScriptNativeIsManual(SbThread *thread, int *status) {
    s32 unitId;
    BattleActor *battleUnit;

    unitId = x3_vmArgGet(thread, 1);
    battleUnit = x3_roboCurrentBattleUnitGet(unitId);
    return x3_roboActorIsManual(battleUnit) != 0;
}

/* VM native setAlpha: sets the opacity (current and target) of the unit named by the first argument from a percent
 * (second argument). */
int x3_roboScriptNativeSetAlpha(SbThread *thread, int *status) {
    f32 alpha;
    s32 unitId;
    s32 percent;
    BattleActor *actor;

    unitId = x3_vmArgGet(thread, 1);
    percent = x3_vmArgGet(thread, 2);
    actor = x3_roboCurrentBattleUnitGet(unitId);
    if (x3_battleActorHasUnitHandle(actor) != 0) {
        alpha = percent / 100.0f;
        actor->targetAlpha = alpha;
        actor->alpha = alpha;
    }
    return 1;
}
