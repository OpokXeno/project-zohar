/*
 * OV02 original TU 74: 0x00aa52f8..0x00aa6348 (11 functions)
 */
#include "common.h"
#include "ov02/robo_param.h"
#include "ov02/robo_res.h"
#include "ov02/robo_map.h"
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
#include "ov02/robo.h"
#include "ov02/robo_motion.h"
#include "ov02/robo_battle.h"
#include "main/assert_fail.h"
#include "main/xenoActor.h"
#include "main/xgl_matrix_stack.h"
#include "main/xeno_actor_motion.h"

typedef int s32;

/* The actor state of each motion script motion, 0 for none. */
const int x3_gMoveScriptActorStates[8] = {2, 7, 10, 8, 9, 7, 10, 0};

s32 x3_battleActorStartMotionLoop(BattleActor *actor, s32 mode, float channelValue, const char *callerFile,
                               int callerLine);

/* The actor's motion actor, or 0 without a unit. */
static inline XenoActor *battleActorMotionActor(BattleActor *actor) {
    return actor->battleUnit != 0 ? actor->battleUnit->motionActor : 0;
}

/* When the current motion is done, does what endAction says: hold, change to chainMotion, or restart the motion. */
void x3_battleActorHandleMotionEnd(BattleActor *actor) {
    int slotStartFrame;
    int slotEndFrame;
    float doneFrame;

    x3_XenoActorGetSlotRange(battleActorMotionActor(actor), battleActorMotionActor(actor)->currentMotionTable,
                          battleActorMotionActor(actor)->currentMotionSlot, &slotStartFrame, &slotEndFrame);
    doneFrame = (float)(slotEndFrame - actor->motionEndMargin);
    if (doneFrame <= battleActorMotionActor(actor)->frame || x3_XenoActorIsDone(battleActorMotionActor(actor))) {
        if (actor->endAction & BATTLE_MOTION_END_HOLD) {
            x3_unitSetStatusBits(actor, 1);
            actor->motionEnded = 1;
        } else if (actor->endAction & BATTLE_MOTION_END_CHAIN) {
            x3_battleActorStateSet(actor, actor->chainMotion, 0, 0);
            actor->chainMotion = 0;
            actor->motionEnded = 1;
        } else {
            x3_battleActorStartMotionLoop(actor, battleActorMotionActor(actor)->currentMotionSlot, 0.0f,
                                       "robo_motion.euc.c", 0x59);
            actor->motionEnded = 0;
        }
    }
}

/* Clears the bits of mask in the motion actor's resetFlags and in the resetFlags of every weapon in members. */
void x3_unitClearStatusBits(BattleActor *actor, s32 mask) {
    s32 memberIndex;
    XenoActor **memberSlot;
    BattleUnitSide *motionUnit;
    XenoActor *member;
    XenoActor *motionActorCopy;
    XenoActor *motionActor;
    if (actor == 0 || (motionUnit = actor->battleUnit) == 0 || (motionUnit->motionActor) == 0) {
        x3_assertFailed("pRobo && RACTOR(pRobo)", "robo_motion.euc.c", 0x64);
    }
    motionActor = 0;
    if (actor->battleUnit != 0) {
        motionActor = actor->battleUnit->motionActor;
    }
    motionActorCopy = 0;
    if (actor->battleUnit != 0) {
        motionActorCopy = actor->battleUnit->motionActor;
    }
    memberSlot = actor->members;
    motionActor->resetFlags = motionActorCopy->resetFlags & mask;
    for (memberIndex = 0; memberIndex < WPN_EQU_MAX; memberIndex++) {
        member = *memberSlot;
        memberSlot = memberSlot + 1;
        if (member != 0) {
            member->resetFlags &= mask;
        }
    }
}

/* Sets the bits of mask in the motion actor's resetFlags and in the resetFlags of every weapon in members. */
void x3_unitSetStatusBits(BattleActor *actor, s32 mask) {
    s32 memberIndex;
    XenoActor **memberSlot;
    BattleUnitSide *motionUnit;
    XenoActor *member;
    XenoActor *motionActorCopy;
    XenoActor *motionActor;
    if (actor == 0 || (motionUnit = actor->battleUnit) == 0 || (motionUnit->motionActor) == 0) {
        x3_assertFailed("pRobo && RACTOR(pRobo)", "robo_motion.euc.c", 0x73);
    }
    motionActor = 0;
    if (actor->battleUnit != 0) {
        motionActor = actor->battleUnit->motionActor;
    }
    motionActorCopy = 0;
    if (actor->battleUnit != 0) {
        motionActorCopy = actor->battleUnit->motionActor;
    }
    memberSlot = actor->members;
    motionActor->resetFlags = motionActorCopy->resetFlags | mask;
    for (memberIndex = 0; memberIndex < WPN_EQU_MAX; memberIndex++) {
        member = *memberSlot;
        memberSlot = memberSlot + 1;
        if (member != 0) {
            member->resetFlags |= mask;
        }
    }
}

/* Starts the motion on the actor's motion actor and on those weapons in members that have
 * rsrc[XAct_Rsrc_XAP], then sets the end action and the chain motion. The float must be the third parameter: with it
 * last the wrappers below swap two saved registers (12 words). Codegen device: motionEndMargin is cleared before
 * motionEnded; the other order differed by 2 words. */
s32 x3_battleActorStartMotion(BattleActor *actor, s32 mode, float channelValue, s32 chainMotion, s32 endAction,
                           const char *callerFile, int callerLine) {
    int memberIndex;

    if (actor->battleUnit == 0 || actor->battleUnit->motionActor == 0) {
        x3_assertFailedWithFormat("RACTOR(pRobo)", "robo_motion.euc.c", 0x82, "%s:%d", callerFile, callerLine);
    }
    x3_unitClearStatusBits(actor, -2);
    x3_unitSetStatusBits(actor, 2);
    if (battleActorMotionActor(actor)->rsrc[XAct_Rsrc_XHR] == 0) {
        /* JP: 緊急事態＞XHRが無い!! %d bic:%d name:%s
         * EN: Emergency: XHR is missing!! %d bic:%d name:%s */
        x3_assertFailedWithFormat(
            "RACTOR(pRobo)->rsrc[XAct_Rsrc_XHR]", "robo_motion.euc.c", 0x8C,
            "\266\333\265\336\273\366\302\326\241\344XHR\244\254\314\265\244\244!! %d bic:%d name:%s",
            x3_roboBattleUnitSlot(actor), actor->battleKey, actor->name);
    }
    x3_XenoActorSetBlendFrames(battleActorMotionActor(actor), channelValue);
    x3_XenoActorRequestLocalBlend(battleActorMotionActor(actor));
    x3_XenoActorSetMode(battleActorMotionActor(actor), mode);
    for (memberIndex = 0; memberIndex < WPN_EQU_MAX; memberIndex++) {
        if (actor->members[memberIndex] != 0 && actor->members[memberIndex]->rsrc[XAct_Rsrc_XAP] != 0) {
            if (actor->members[memberIndex]->rsrc[XAct_Rsrc_XHR] == 0) {
                /* JP: XAPはあるのにXHRが無い!! %d bic:%d name:%s
                 * EN: XAP is present but XHR is missing!! %d bic:%d name:%s */
                x3_assertFailedWithFormat(
                    "RWEAPON(pRobo,i)->rsrc[XAct_Rsrc_XHR]", "robo_motion.euc.c", 0x94,
                    "XAP\244\317\244\242\244\353\244\316\244\313XHR\244\254\314\265\244\244!! %d bic:%d name:%s",
                    x3_roboBattleUnitSlot(actor), actor->battleKey, actor->name);
            }
            x3_XenoActorSetMode(actor->members[memberIndex], mode);
        }
    }
    actor->endAction = endAction;
    actor->chainMotion = chainMotion;
    actor->motionEndMargin = 0;
    actor->motionEnded = 0;
    return 1;
}

/* Sets the channel value and enables the channels of the motion actor and of the weapon in members[3], then ends the
 * motion as HOLD. Codegen device: the store order (motionEnded, motionEndMargin, chainMotion, then endAction) is the
 * one that matches; the plain order (endAction first) differed by 2 rows. */
void x3_battleActorStartExtMotion(BattleActor *actor, const char *callerFile, int callerLine, float channelValue) {
    XenoActor *weapon;

    if (actor->battleUnit == 0 || actor->battleUnit->motionActor == 0) {
        x3_assertFailedWithFormat("RACTOR(pRobo)", "robo_motion.euc.c", 0xA9, "%s:%d", callerFile, callerLine);
    }
    x3_unitClearStatusBits(actor, -2);
    x3_unitSetStatusBits(actor, 2);
    if (battleActorMotionActor(actor)->rsrc[XAct_Rsrc_XHR] == 0) {
        /* JP: 緊急事態＞XHRが無い!! %d bic:%d name:%s
         * EN: Emergency: XHR is missing!! %d bic:%d name:%s */
        x3_assertFailedWithFormat(
            "RACTOR(pRobo)->rsrc[XAct_Rsrc_XHR]", "robo_motion.euc.c", 0xB3,
            "\266\333\265\336\273\366\302\326\241\344XHR\244\254\314\265\244\244!! %d bic:%d name:%s",
            x3_roboBattleUnitSlot(actor), actor->battleKey, actor->name);
    }
    if (battleActorMotionActor(actor)->rsrc[XAct_Rsrc_5] == 0) {
        x3_assertFailedWithFormat("RACTOR(pRobo)->rsrc[XAct_Rsrc_XAP_Ext1]", "robo_motion.euc.c", 0xB4, "bic:%d name:%s",
                               actor->battleKey, actor->name);
    }
    x3_XenoActorSetBlendFrames(battleActorMotionActor(actor), channelValue);
    x3_XenoActorRequestLocalBlend(battleActorMotionActor(actor));
    x3_XenoActorSetModeInSlot(battleActorMotionActor(actor), 1, 0);
    weapon = actor->members[3];
    if (weapon != 0 && weapon->rsrc[XAct_Rsrc_5] != 0) {
        x3_XenoActorSetModeInSlot(weapon, 1, 4);
    }
    actor->motionEnded = 0;
    actor->motionEndMargin = 0;
    actor->chainMotion = 0;
    actor->endAction = BATTLE_MOTION_END_HOLD;
}

/* The three wrappers differ in endAction (stored at BattleActor +0xC8; chainMotion at +0xD4). */
s32 x3_battleActorStartMotionLoop(BattleActor *actor, s32 mode, float channelValue, const char *callerFile,
                               int callerLine) {
    if (actor->battleUnit == 0 || actor->battleUnit->motionActor == 0) {
        x3_assertFailedWithFormat("RACTOR(pRobo)", "robo_motion.euc.c", 0xCA, "%s:%d", callerFile, callerLine);
    }
    return x3_battleActorStartMotion(actor, mode, channelValue, 0, BATTLE_MOTION_END_LOOP, callerFile, callerLine);
}

s32 x3_battleActorStartMotionHold(BattleActor *actor, s32 mode, float channelValue, const char *callerFile,
                               int callerLine) {
    if (actor->battleUnit == 0 || actor->battleUnit->motionActor == 0) {
        x3_assertFailedWithFormat("RACTOR(pRobo)", "robo_motion.euc.c", 0xD2, "%s:%d", callerFile, callerLine);
    }
    return x3_battleActorStartMotion(actor, mode, channelValue, 0, BATTLE_MOTION_END_HOLD, callerFile, callerLine);
}

s32 x3_battleActorStartMotionChain(BattleActor *actor, s32 mode, float channelValue, s32 chainMotion,
                                const char *callerFile, int callerLine) {
    if (actor->battleUnit == 0 || actor->battleUnit->motionActor == 0) {
        x3_assertFailedWithFormat("RACTOR(pRobo)", "robo_motion.euc.c", 0xDA, "%s:%d", callerFile, callerLine);
    }
    return x3_battleActorStartMotion(actor, mode, channelValue, chainMotion, BATTLE_MOTION_END_CHAIN, callerFile,
                                  callerLine);
}


/* Sets actorState to nextActorState and starts that state's motion: states 13..19 hold motion nextActorState+6,
 * states 20..26 chain to motion nextActorState-1; the rest are the cases of the switch. The channel value is 5.0 while
 * the old state is 7..12. */
void x3_battleActorStateSet(BattleActor *actor, int nextActorState, const char *callerFile, int callerLine) {
    float channelValue = (actor->actorState >= 7 && actor->actorState <= 12) ? 5.0f : 0.0f;

    actor->actorState = nextActorState;
    if (nextActorState >= 13 && nextActorState <= 19) {
        x3_battleActorStartMotionHold(actor, nextActorState + 6, 0.0f, callerFile, callerLine);
    } else if (nextActorState >= 20 && nextActorState <= 26) {
        x3_battleActorStartMotionChain(actor, nextActorState - 1, 5.0f, 2, callerFile, callerLine);
    } else if ((unsigned int)nextActorState <= 34) {
        switch (nextActorState) {
        case 1:
            if (x3_battleActorIsReady(actor)) {
                x3_battleActorStartMotionLoop(actor, 1, 0.0f, callerFile, callerLine);
            } else {
                x3_battleActorStartMotionLoop(actor, 0, 0.0f, callerFile, callerLine);
            }
            break;
        case 2:
            if (x3_battleActorIsReady(actor)) {
                x3_battleActorStartMotionLoop(actor, 1, 5.0f, callerFile, callerLine);
            } else {
                x3_battleActorStartMotionLoop(actor, 0, 5.0f, callerFile, callerLine);
            }
            break;
        /* kept: the case bodies stay separate (5, 3 and 11, 12): a merged label changes the emitted switch */
        case 5: x3_battleActorStartMotionChain(actor, 7, 0.0f, 1, callerFile, callerLine); break;
        case 3: x3_battleActorStartMotionChain(actor, 7, 0.0f, 1, callerFile, callerLine); break;
        case 4:
            if (x3_battleActorIsReady(actor)) {
                x3_battleActorStartMotionChain(actor, 8, 0.0f, 2, callerFile, callerLine);
            } else {
                x3_battleActorStartMotionChain(actor, 8, 0.0f, 1, callerFile, callerLine);
            }
            break;
        case 6: x3_battleActorStartMotionHold(actor, 2, 0.0f, callerFile, callerLine); break;
        case 7: x3_battleActorStartMotionHold(actor, 3, channelValue, callerFile, callerLine); break;
        case 8: x3_battleActorStartMotionHold(actor, 4, channelValue, callerFile, callerLine); break;
        case 9: x3_battleActorStartMotionHold(actor, 5, channelValue, callerFile, callerLine); break;
        case 10: x3_battleActorStartMotionHold(actor, 6, channelValue, callerFile, callerLine); break;
        case 11: x3_battleActorStartMotionHold(actor, 3, channelValue, callerFile, callerLine); break;
        case 12: x3_battleActorStartMotionHold(actor, 3, channelValue, callerFile, callerLine); break;
        case 27: x3_battleActorStartExtMotion(actor, callerFile, callerLine, 0.0f); break;
        case 28:
            if (x3_battleActorIsReady(actor)) {
                x3_battleActorStartMotionChain(actor, 10, 0.0f, 2, callerFile, callerLine);
            } else {
                x3_battleActorStartMotionChain(actor, 10, 0.0f, 1, callerFile, callerLine);
            }
            break;
        case 29:
            if (x3_battleActorIsReady(actor)) {
                x3_battleActorStartMotionChain(actor, 14, 0.0f, 1, callerFile, callerLine);
            } else {
                x3_battleActorStartMotionChain(actor, 11, 0.0f, 1, callerFile, callerLine);
            }
            break;
        case 30:
            if (x3_battleActorIsReady(actor)) {
                x3_battleActorStartMotionChain(actor, 15, 0.0f, 1, callerFile, callerLine);
            } else {
                x3_battleActorStartMotionChain(actor, 12, 0.0f, 1, callerFile, callerLine);
            }
            break;
        case 31:
            if (x3_battleActorIsReady(actor)) {
                x3_battleActorStartMotionChain(actor, 16, 0.0f, 1, callerFile, callerLine);
            } else {
                x3_battleActorStartMotionChain(actor, 13, 0.0f, 1, callerFile, callerLine);
            }
            break;
        case 32: x3_battleActorStartMotionHold(actor, 17, 0.0f, callerFile, callerLine); break;
        case 0:
        case 33: break;
        case 34:
            /* kept: the do-while(0) body makes this call a jal with the shared epilogue (sibcall otherwise) */
            do {
                x3_battleActorStartMotionHold(actor, 6, 0.0f, callerFile, callerLine);
            } while (0);
        }
    }
}

/* Resets the move script player, clears the state event flag and sets the target the actor moves to. */
void x3_battleActorStateReset(BattleActor *actor, const Vector4 *stateTarget) {
    x3_moveScriptPlayerReset(&actor->moveScript);
    actor->stateEventSpawned = 0;
    actor->stateTarget = stateTarget;
    actor->facesScriptTarget = 0;
}

/* Runs the actor's move script: moves and turns the actor by it, changes the actor state with the script's motion and
 * ends states 6..12 when the script has finished; while facesScriptTarget is set, keeps the actor facing the script's
 * target. Codegen device: the two nested ifs on actorState; one && of the two bounds is merged into a single compare
 * (11 words). */
void x3_battleActorUpdateMoveScript(BattleActor *actor) {
    MoveScriptPlayer *player = &actor->moveScript;
    Vector4 scriptPosition;
    Vector4 lookRotation;
    int motionIndex;
    int scriptState;

    if (actor->battleUnit != 0 && actor->battleUnit->motionActor != 0) {
        if (x3_moveScriptIsEnable(player) != 0 && actor->stateTarget != 0) {
            if (x3_moveScriptPositionFromKeys(player, &scriptPosition) != 0) {
                x3_battleActorSetPosition(actor, &scriptPosition);
            }
            x3_moveScriptUpdateVectors(player, &actor->position, &actor->rotation, actor->stateTarget);
            if (x3_moveScriptRotationFromKeys(player, &scriptPosition) != 0) {
                scriptPosition.x = actor->rotation.x;
                x3_battleActorSetRotation(actor, &scriptPosition);
            }
            if (x3_moveScriptIsFinished(player) != 0) {
                if ((unsigned int)actor->actorState < 13) {
                    if ((unsigned int)actor->actorState >= 6) {
                        x3_battleActorStateSet(actor, 2, 0, 0);
                    }
                }
            } else if (x3_moveScriptIsAttackEnded(player) == 0 && x3_moveScriptChooseMotion(player, &motionIndex) != 0) {
                scriptState = x3_gMoveScriptActorStates[motionIndex];
                if (scriptState != 0 && actor->actorState != scriptState) {
                    if (actor->stateEventSpawned == 0 && scriptState < 13 && scriptState >= 7) {
                        x3_battleActorSoundStart(actor, 0x11);
                        x3_battleActorSpawnEvent(actor, actor, ROBO_ACTOR_STATS(actor)->sequenceIndex, 9);
                        actor->stateEventSpawned = 1;
                    }
                    x3_battleActorStateSet(actor, scriptState, 0, 0);
                }
            }
        }
        if (actor->facesScriptTarget != 0 && x3_moveScriptIsEnable(player) != 0) {
            x3_xglVectorLookRotation(&lookRotation, &actor->position, &actor->moveScript.targetPosition);
            lookRotation.y = actor->rotation.y;
            lookRotation.z = 0.0f;
            x3_battleActorSetRotation(actor, &lookRotation);
        }
    }
}
