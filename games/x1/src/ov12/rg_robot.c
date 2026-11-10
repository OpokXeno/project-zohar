/*
 * OV12 original TU 4: 0x00a02510..0x00a09480 (153 functions)
 */
#include "common.h"
#include "shared.h"
#include "rg_robot.h"
#include "ov12/assert_prog.h"
#include "ov12/rg_actor_motid.h"
#include "ov12/rg_robot_effect.h"
#include "ov12/rg_equip_type.h"
#include "ov12/rg_geom_point.h"
#include "ov12/rg_weapon.h"
#include "ov12/rg_shot_thread.h"
#include "ov12/xrg_actor.h"
#include "ov12/xrg_rand_int.h"
#include "ov12/xrg_sound.h"
#include "ov12/rg_robot_subcon.h"
#include "ov12/create_rg.h"
#include "ov12/rg_drop_weapon.h"
#include "ov12/rg_dull_flag.h"
#include "ov12/rg_error.h"
#include "ov12/rg_geom.h"
#include "ov12/rg_geom_ball.h"
#include "ov12/rg_geom_robot.h"
#include "ov12/rg_heap.h"
#include "ov12/rg_hissatu.h"
#include "ov12/rg_motion_info_db.h"
#include "ov12/rg_robot_spec.h"
#include "ov12/rg_shot.h"
#include "ov12/xrg_v_log.h"
#include "ov12/rg_robot.h"

/* _AllowAllCmdInMoving supplies mode 1; _InitTargettingStatus tests this
 * mode as zero/nonzero and reads the actual target from body separately.
 * Its result is the 0x100 command-processing mask bit, not a command id. */
#define RG_CMD_RESULT_TARGETTING 0x100

/* RgShotThread is defined in tu011 and stays opaque at this call site. */
struct RgShotThread;

struct RgShot;
extern const char x1_robotUnknownShieldStatusFormat[];
extern const char x1_robotCannotTransitVrDashModeFormat[];
extern const char x1_robotUnknownDashStatusFormat[];
extern const char x1_robotUnknownDashModeFormat[];
extern const char x1_robotUnknownVrDashCmdModeFormat[];
extern const char x1_robotUnknownVrDashModeFormat[];
/* One priority level per command type (s_anCmdLevel, 0x3c bytes). */
#define RG_CMD_TYPE_NUM 15
static int s_anCmdLevel[15];
extern const char x1_robotEmptyEquipDatabaseName[];
extern const char x1_robotAssertEquipPosValid[];
extern const char x1_robotAssertJointIdValid[];
extern const char x1_robotCheckPakaPakaLog[];
extern const char x1_robotCheckPakaPakaEndLog[];
extern const char x1_robotNoLockOnLog[];
static RgRobotSpec s_inDefSpec_0;

static int _ExecAccelarateCmd(RgRobotStatus *status, RgBody *body, RgCmd *command);
static int _ExecRotateCmd(RgRobotStatus *status, RgBody *body, RgCmd *command);
static int _ExecShotOrAttackCmd(RgRobotStatus *status, RgBody *body, RgCmd *command);
static int _ExecTargettingCmd(RgRobotStatus *status, RgBody *body, RgCmd *command, int targettingMode);
static int _ExecBreakCmd(RgRobotStatus *status, RgBody *body, void *command);
static int _ExecDashCmd(RgRobotStatus *status, RgBody *body, RgCmd *command);
static int _ExecDashContinueCmd(RgRobotStatus *status, RgBody *body, RgCmd *command);
static int _ExecDropWeaponCmd(RgRobotStatus *status, RgBody *body, RgCmd *command);
static int _ExecDamageCmd(RgRobotStatus *status, RgBody *body, RgCmd *command);
static int _ExecWeakDamageCmd(RgRobotStatus *status, RgBody *body, RgCmd *command);
static int _ExecHitByBody(RgRobotStatus *status, RgBody *body, RgCmd *command);
static void _BodyPlayMotionLoop(RgBody *body, int motion);
static void _BodyPlayMotion(RgBody *body, int motion);
static int _AllowAllCmdInMoving(RgRobotStatus *status, RgBody *body, RgCmd *command);
static int _MovingPassTime(RgRobotStatus *status, RgBody *body, float deltaTime);
static RgRobotStatus *_InitAttackStatus(RgRobotStatus *status, RgBody *body, int motion, RgWeapon *weapon, int eSide);
static int _IsBackWeaponReady(RgBody *body, unsigned int eType);
static void _BodyAdvanceForAttack(RgBody *body, float attackPower, float attackFactor);
static void _StartHomingThread(RgHomingThread *thread, RgGeomPoint *geometry, RgGeomPoint *target, float actionTime);
static void _PassTimeHomingThread(RgHomingThread *thread, float deltaTime);
static float _CalcMaxSpeed(RgBody *body, float baseSpeed);
static int _StatusPassTime(RgRobotStatus *status, RgBody *body, float dt);
static void _BodyGeomPassTime(RgBody *body, float deltaTime);
static int _EyeGeomPassTime(RgBody *body, float deltaTime);
static void _AdvanceGeomPassTime(RgBody *body, float deltaTime);
static void _PassTimeRobot(RgStatus *pRobot, float deltaTime);
static int _ExecCmdInAttack(RgRobotStatus *status, RgBody *body, RgCmd *command);
static int _AllowDamageCmd(RgRobotStatus *status, RgBody *body, RgCmd *command);
static int _HissatuPassTime(RgRobotStatus *status, RgBody *body, float deltaTime);
static int _ShieldPassTime(RgRobotStatus *status, RgBody *body, float deltaTime);
static int _ExecCmdInShield(RgRobotStatus *status, RgBody *body, RgCmd *command);
static int _TargettingPassTime(RgRobotStatus *status, RgBody *body, float deltaTime);
static int _InitDashVRStatus(RgRobotStatus *status, RgBody *body, RgVector direction);
static void _InitShieldStatus(RgRobotStatus *status, RgBody *body, int motion, RgWeapon *shieldWeapon, int scratch2Arg);
static int _DashExecCmd(RgRobotStatus *status, RgBody *body, RgCmd *command);
static int _DashPassTime(RgRobotStatus *status, RgBody *body, float deltaTime);
static int _ExecCmdInTargetting(RgRobotStatus *status, RgBody *body, RgCmd *command);
static int _AllowDamageCmdNotVRDashHit(RgRobotStatus *status, RgBody *body, RgCmd *command);
static int _GetDropMotion(int eSide);
static int _InitDropStatus(RgRobotStatus *status, RgBody *body, int motion, int eSide);
static void _InitMovingStatus(RgRobotStatus *status, RgBody *body);
static void _BodySetSound(RgBody *body, XrgSound *sound);
static int _BodyDropWeapon(RgBody *body, unsigned int eType);
static void _BodyAutoHomingPassTime(RgBody *body, float deltaTime);
static void _InitBody(RgBody *body);
static void _DestructBody(RgBody *body);
static int _DashVRExecCmd(RgRobotStatus *status, RgBody *body, RgCmd *command);
static int _DashVRPassTime(RgRobotStatus *status, RgBody *body, float deltaTime);
static void _InitStatusHissatu(RgRobotStatus *status, RgBody *body);
static void _InitTargettingStatus(RgRobotStatus *status, RgBody *body, int jump);
static int _BodyExecCmd(RgRobotStatus *robotStatus, RgBody *body, RgCmd *command);
static int _BodyPassTime(RgRobotStatus *robotStatus, RgBody *body, float deltaTime);
static void _ClearCmdQueue(RgCmdQueue *cmdQueue);
static void _PassTimeRobot(RgStatus *pRobot, float deltaTime);
static int _ExecCmdInAttack(RgRobotStatus *status, RgBody *body, RgCmd *command);
static int _AllowDamageCmd(RgRobotStatus *status, RgBody *body, RgCmd *command);
static int _HissatuPassTime(RgRobotStatus *status, RgBody *body, float deltaTime);
static int _ShieldPassTime(RgRobotStatus *status, RgBody *body, float deltaTime);
static int _ExecCmdInShield(RgRobotStatus *status, RgBody *body, RgCmd *command);
static int _TargettingPassTime(RgRobotStatus *status, RgBody *body, float deltaTime);
static int _InitDashVRStatus(RgRobotStatus *status, RgBody *body, RgVector direction);
static void _InitShieldStatus(RgRobotStatus *status, RgBody *body, int motion, RgWeapon *shieldWeapon, int scratch2Arg);
static int _DashExecCmd(RgRobotStatus *status, RgBody *body, RgCmd *command);
static int _DashPassTime(RgRobotStatus *status, RgBody *body, float deltaTime);
static int _ExecCmdInTargetting(RgRobotStatus *status, RgBody *body, RgCmd *command);
static int _AllowDamageCmdNotVRDashHit(RgRobotStatus *status, RgBody *body, RgCmd *command);
static int _GetDropMotion(int eSide);
static int _InitDropStatus(RgRobotStatus *status, RgBody *body, int motion, int eSide);
static void _InitMovingStatus(RgRobotStatus *status, RgBody *body);
static void _BodySetSound(RgBody *body, XrgSound *sound);
static int _BodyDropWeapon(RgBody *body, unsigned int eType);
static void _BodyAutoHomingPassTime(RgBody *body, float deltaTime);
static void _InitBody(RgBody *body);
static void _DestructBody(RgBody *body);
static int _DashVRExecCmd(RgRobotStatus *status, RgBody *body, RgCmd *command);
static int _DashVRPassTime(RgRobotStatus *status, RgBody *body, float deltaTime);
static void _InitStatusHissatu(RgRobotStatus *status, RgBody *body);
static void _InitTargettingStatus(RgRobotStatus *status, RgBody *body, int jump);
static int _BodyExecCmd(RgRobotStatus *robotStatus, RgBody *body, RgCmd *command);
static int _BodyPassTime(RgRobotStatus *robotStatus, RgBody *body, float deltaTime);
static void _ClearCmdQueue(RgCmdQueue *cmdQueue);
static void _DullFlagsPassTime(RgStatus *pRobot, float deltaTime);
static void _InitRobot(RgStatus *pRobot);
static void _DestructRobot(RgStatus *pRobot);
static void _DispRobot(RgStatus *pRobot);
static void _BodySetSpec(RgBody *body, RgRobotSpec *spec);
static void _BodySetGeom(RgBody *body, RgGeomPoint *geometry);
static void _BodySetEyeGeom(RgBody *body, RgGeomPoint *eyeGeometry);
static void _BodySetAdvanceGeom(RgBody *body, RgGeomPoint *advanceGeometry);
static void _BodySetActor(RgBody *body, XrgActorEssence *actorSpec);

const char x1_robotAssertThreadNotNil[] = "pThread != NIL";

const char x1_robotSourcePath[] = "../rg_robot.euc.c";

const char x1_robotAssertBaseSpeedPositive[] = "fBaseSpeed > RG_FCONST(0.0)";

const char x1_robotAssertStatusNotNil[] = "pStatus != NIL";

const char x1_robotAssertCmdQueueNotNil[] = "pQ != NIL";

const char x1_robotAssertBodyNotNil[] = "pBody != NIL";

const char x1_robotAssertGeomNotNil[] = "pGeom != NIL";

const char x1_robotAssertEquipTypeInRange[] = "RG_EQUIP_TYPE_MIN <= (eType) && (eType) < RG_EQUIP_TYPE_NUM";

const char x1_robotAssertCmdNotNil[] = "pCmd != NIL";

const char x1_robotAlreadyDisposedBodyFormat[] = "already disposed body %p";

const char x1_robotUnknownDropWeaponEquipTypeFormat[] = "unknown equip type (drop weapon) %d";

const char x1_robotHitEffectName[] = "eff06.ptcl";

const char x1_robotAssertRobotNotNil[] = "pRobot != NIL";

const char x1_robotAlreadyDisposedRobotFormat[] = "already disposed robot %p\n";

const char x1_robotAssertEquipSideInRange[] = "RG_EQUIP_TYPE_MIN <= (eSide) && (eSide) < RG_EQUIP_TYPE_NUM";

static void _InitHomingThread(RgHomingThread *thread) {
    if (thread == 0) {
        x1_assert_prog(x1_robotAssertThreadNotNil, x1_robotSourcePath, 73);
    }
    thread->geometry = 0;
    thread->target = 0;
    thread->actionTime = 0;
    thread->sleepTime = 0;
    thread->homingSpeed = RG_ROBOT_HOMING_TURN_SPEED;
    thread->state = 0;
}

static RgHomingThread *_CreateHomingThread(void) {
    RgHomingThread *thread;

    thread = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), sizeof(RgHomingThread), x1_robotSourcePath, 85);
    _InitHomingThread(thread);
    return thread;
}

static void _DisposeHomingThread(RgHomingThread *thread) {
    if (thread == 0) {
        x1_assert_prog(x1_robotAssertThreadNotNil, x1_robotSourcePath, 93);
    }
    x1_RgHeapFree(x1_InstanceOfRgHeap(), thread, x1_robotSourcePath, 94);
}

/* Arms the thread to steer geometry toward target; a null geometry leaves it idle. */
static void _StartHomingThread(RgHomingThread *thread, RgGeomPoint *geometry, RgGeomPoint *target, float actionTime) {
    if (thread == 0) {
        x1_assert_prog(x1_robotAssertThreadNotNil, x1_robotSourcePath, 100);
    }
    thread->actionTime = actionTime;
    thread->target = target;
    thread->geometry = geometry;
    thread->sleepTime = 0;
    if (geometry == 0) {
        thread->state = 0;
        return;
    }
    thread->state = 1;
}

static void _StopHomingThread(RgHomingThread *thread) {
    if (thread == 0) {
        x1_assert_prog(x1_robotAssertThreadNotNil, x1_robotSourcePath, 114);
    }
    if (thread->state == 1) {
        thread->sleepTime = 0;
        thread->state = 2;
    }
}

static int _GetStatHomingThread(RgHomingThread *thread) {
    if (thread == 0) {
        x1_assert_prog(x1_robotAssertThreadNotNil, x1_robotSourcePath, 124);
    }
    return thread->state;
}

static float _GetSleepTimeHomingThread(RgHomingThread *thread) {
    float sleepTime;

    if (thread == 0) {
        x1_assert_prog(x1_robotAssertThreadNotNil, x1_robotSourcePath, 131);
    }
    sleepTime = 99999.9f;
    if (thread->state == 2) {
        sleepTime = thread->sleepTime;
    }
    return sleepTime;
}

/* Steers toward the target until actionTime runs out, then sleeps and counts sleepTime. */
static void _PassTimeHomingThread(RgHomingThread *thread, float deltaTime) {
    float actionTime;

    if (thread == 0) {
        x1_assert_prog(x1_robotAssertThreadNotNil, x1_robotSourcePath, 141);
    }
    switch (thread->state) {
    case 1:
        actionTime = thread->actionTime - deltaTime;
        thread->actionTime = actionTime;
        if (actionTime <= 0.0f) {
            thread->actionTime = 0.0f;
            thread->state = 2;
        }
        x1_RgRobSubHoming(thread->geometry, thread->target, thread->homingSpeed, deltaTime);
        break;
    case 2: thread->sleepTime += deltaTime; break;
    }
}

/* Scales baseSpeed by the spec weight and divides it by the geometry weight. */
static float _CalcMaxSpeed(RgBody *body, float baseSpeed) {
    float specWeight;
    float geomWeight;

    specWeight = body->spec->weight;
    geomWeight = x1_RgGeomPointGetWeight(body->geometry);
    if (!(baseSpeed > 0.0f)) {
        x1_assert_prog(x1_robotAssertBaseSpeedPositive, x1_robotSourcePath, 247);
    }
    return (baseSpeed * specWeight) / geomWeight;
}

static void _StopAllShotThread(RgBody *body) {
    unsigned int eSide;

    for (eSide = 0; eSide < RG_EQUIP_TYPE_NUM; eSide++) {
        x1_RgShotThreadSleep(body->shotThread[eSide]);
    }
}

/* Marks the body grounded; the landing sound plays on the frame it touches down. */
static void _BodyOnGround(RgBody *body) {
    if (body->grounded == 0) {
        x1_XrgSoundRing(body->landingSound, 0x32);
    }
    body->grounded = 1;
}

static void _InitStatus(RgRobotStatus *status) {
    if (status == 0) {
        x1_assert_prog(x1_robotAssertStatusNotNil, x1_robotSourcePath, 611);
    }
    status->type = 0;
    status->elapsedTime = 0;
    status->execCmdMethod = 0;
    status->passTimeMethod = 0;
    status->dispMethod = 0;
    status->exitMethod = 0;
}

static RgRobotStatus *_CreateStatue(void) {
    RgRobotStatus *status;

    status = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), 0x60U, x1_robotSourcePath, 624);
    _InitStatus(status);
    return status;
}

/* Runs the current status's exit method, then resets the status and sets its type. */
static void _SetStatus(RgRobotStatus *status, int type, RgBody *body) {
    RgStatusExitFunc exitMethod;

    if (status == 0) {
        x1_assert_prog(x1_robotAssertStatusNotNil, x1_robotSourcePath, 633);
    }
    exitMethod = status->exitMethod;
    if (exitMethod != 0) {
        exitMethod(status, body);
    }
    _InitStatus(status);
    status->type = type;
}

static void _DisposeStatus(RgRobotStatus *status) {
    if (status == 0) {
        x1_assert_prog(x1_robotAssertStatusNotNil, x1_robotSourcePath, 647);
    }
    x1_RgHeapFree(x1_InstanceOfRgHeap(), status, x1_robotSourcePath, 648);
}

static int _StatusExecCmd(RgRobotStatus *status, RgCmd *command, RgBody *body) {
    RgStatusExecCmdFunc execCmdMethod;

    if (status == 0) {
        x1_assert_prog(x1_robotAssertStatusNotNil, x1_robotSourcePath, 657);
    }
    execCmdMethod = status->execCmdMethod;
    if (execCmdMethod != 0) {
        return execCmdMethod(status, body, command);
    }
    return 0;
}

/* Runs the status's pass-time method and adds dt to elapsedTime. */
static int _StatusPassTime(RgRobotStatus *status, RgBody *body, float dt) {
    RgStatusPassTimeFunc passTimeMethod;
    int result;

    result = 0;
    if (status == 0) {
        x1_assert_prog(x1_robotAssertStatusNotNil, x1_robotSourcePath, 668);
    }
    passTimeMethod = status->passTimeMethod;
    if (passTimeMethod != 0) {
        result = passTimeMethod(status, body, dt);
    }
    status->elapsedTime += dt;
    return result;
}

static void _StatusDisp(RgRobotStatus *status, RgBody *body) {
    RgStatusDispFunc dispMethod;

    if (status == 0) {
        x1_assert_prog(x1_robotAssertStatusNotNil, x1_robotSourcePath, 678);
    }
    dispMethod = status->dispMethod;
    if (dispMethod != 0) {
        dispMethod(status, body);
    }
}

static int _AllowAllCmdInMoving(RgRobotStatus *status, RgBody *body, RgCmd *command) {
    int result;

    result = 0;
    switch ((unsigned int)command->type) {
    case RG_CMD_ACCELARATE: result = _ExecAccelarateCmd(status, body, command); break;
    case RG_CMD_ACCELARATE_ROTATE: result = _ExecRotateCmd(status, body, command); break;
    case RG_CMD_SHOT: result = _ExecShotOrAttackCmd(status, body, command); break;
    case RG_CMD_TARGETTING: result = _ExecTargettingCmd(status, body, command, 1); break;
    case RG_CMD_BREAK: result = _ExecBreakCmd(status, body, command); break;
    case RG_CMD_DASH: result = _ExecDashCmd(status, body, command); break;
    case RG_CMD_DASH_CONTINUE: result = _ExecDashContinueCmd(status, body, command); break;
    case RG_CMD_DROP_WEAPON: result = _ExecDropWeaponCmd(status, body, command); break;
    case RG_CMD_DAMAGE: result = _ExecDamageCmd(status, body, command); break;
    case RG_CMD_WEAK_DAMAGE: result = _ExecWeakDamageCmd(status, body, command); break;
    case RG_CMD_HIT_BY_BODY: result = _ExecHitByBody(status, body, command); break;
    }
    return result;
}

/*
 * Dispatches damage, weak damage and hit-by-body commands. The original
 * range-checks the command type with sltiu before splitting the cases, which
 * GCC only emits for an unsigned switch operand.
 */
static int _AllowDamageCmd(RgRobotStatus *status, RgBody *body, RgCmd *command) {
    int result;

    result = 0;
    switch ((unsigned int)command->type) {
    case RG_CMD_DAMAGE: result = _ExecDamageCmd(status, body, command); break;
    case RG_CMD_WEAK_DAMAGE: result = _ExecWeakDamageCmd(status, body, command); break;
    case RG_CMD_HIT_BY_BODY: result = _ExecHitByBody(status, body, command); break;
    }
    return result;
}

/* Dispatches only damage and weak damage commands. */
static int _AllowDamageCmdNotVRDashHit(RgRobotStatus *status, RgBody *body, RgCmd *command) {
    int result;

    result = 0;
    switch (command->type) {
    case RG_CMD_DAMAGE: result = _ExecDamageCmd(status, body, command); break;
    case RG_CMD_WEAK_DAMAGE: result = _ExecWeakDamageCmd(status, body, command); break;
    }
    return result;
}

/* Subtracts the damage from life, clamped at zero; returns 0x80 for damage and weak damage. */
static int _AllowDamageCmdNotPetrify(RgRobotStatus *status, RgBody *body, RgCmd *command) {
    int result;
    float life;

    (void)status;
    result = 0;
    if (command->type != RG_CMD_DAMAGE) {
        if (command->type == RG_CMD_WEAK_DAMAGE) {
            goto damage;
        }
    } else {
    damage:
        life = body->life - command->scratch0;
        body->life = life;
        if (life < 0.0f) {
            body->life = 0.0f;
        }
        result = 0x80;
    }
    return result;
}

const char x1_robotAssertMotionInfoNotNil[] = "pMotInfo != NIL";

/* Picks the locomotion motion from the speed and turn rate, and recovers dash time. */
static int _MovingPassTime(RgRobotStatus *status, RgBody *body, float deltaTime) {
    RgVector velocity;
    RgRobotSpec *spec;
    float speed;
    float rotVel;
    int advanceMot;
    int rollMot;
    int motion;

    spec = body->spec;
    x1_RgGeomPointGetVel(body->geometry, velocity);
    speed = __builtin_sqrtf(velocity[0] * velocity[0] + velocity[2] * velocity[2]);
    rotVel = x1_RgGeomRobotGetRotVel(&body->geometry->geom);
    if (rotVel < 0.0f) {
        rotVel = -rotVel;
    }
    advanceMot = x1_RgRobSubGetAdvanceMot(body->geometry, 0);
    rollMot = x1_RgRobSubGetRollMotion(body->geometry);
    if (5.0f < speed && advanceMot != RG_MOT_NONE) {
        motion = advanceMot;
    } else if (0.39269908f < rotVel && rollMot != RG_MOT_NONE) {
        motion = rollMot;
    } else {
        motion = RG_MOT_STAND;
    }
    if (motion != status->scratch0) {
        status->scratch0 = motion;
        if (motion == RG_MOT_STAND) {
            _BodyPlayMotionLoop(body, RG_MOT_STAND);
        } else {
            _BodyPlayMotion(body, motion);
        }
    }
    if (body->dashTime < spec->dashTime) {
        body->dashTime = body->dashTime + deltaTime;
        if (spec->dashTime < body->dashTime) {
            body->dashTime = spec->dashTime;
        }
    }
    return 0;
}

static void _InitMovingStatus(RgRobotStatus *status, RgBody *body) {
    _SetStatus(status, RG_STATUS_MOVING, body);
    status->execCmdMethod = _AllowAllCmdInMoving;
    status->passTimeMethod = _MovingPassTime;
    status->scratch0 = RG_MOT_NONE;
}

/* Handles a command during an attack; a weapon hit may chain into the next attack motion. */
static int _ExecCmdInAttack(RgRobotStatus *status, RgBody *body, RgCmd *command) {
    RgRobotStatus *nextStatus;
    RgMotionAction *action;
    RgMotionShotInfo *motionInfo;
    float elapsedTime;
    int result;

    nextStatus = status;
    result = _AllowDamageCmd(status, body, command);
    elapsedTime = status->elapsedTime;
    motionInfo = status->attackMotionInfo;
    if (result == 0 && command->type == RG_CMD_HIT_WEAPON_ATTACK) {
        action = x1_RgMotionInfoGetActionInTime(motionInfo, 1, elapsedTime);
        if (action == 0)
            return 0;
        if (action->shiftMotionNo == -1)
            return 0;
        if (status->attackWeapon != command->weapon)
            return 0;
        nextStatus = _InitAttackStatus(status, body, action->shiftMotionNo, status->attackWeapon, status->eSide);
        if (nextStatus != 0) {
            nextStatus->scratch4 = 0;
            x1_RgWeaponPlayMotion(command->weapon, action->weaponMotionNo);
        }
        result = 1024;
    }
    if (command->type == RG_CMD_SHOT && nextStatus->eSide != RG_EQUIP_TYPE_BACK &&
        _IsBackWeaponReady(body, command->param) && nextStatus->attackActive != 0) {
        result |= _ExecShotOrAttackCmd(status, body, command);
    }
    return result;
}

/* Fires the attack weapon at the motion's shot action and returns to moving when the motion ends. */
static int _AttackPassTime(RgRobotStatus *status, RgBody *body, float deltaTime) {
    RgWeapon *weapon;
    RgMotionShotInfo *motionInfo;
    float elapsedTime;
    int controlFlag;

    weapon = status->attackWeapon;
    elapsedTime = status->elapsedTime;
    motionInfo = status->attackMotionInfo;
    if (weapon != 0) {
        controlFlag = x1_RgWeaponGetControlFlag(weapon);
    } else {
        controlFlag = 0;
    }
    if (x1_RgMotionInfoGetActionInTime(motionInfo, 0, elapsedTime) != 0) {
        if (weapon != 0)
            x1_RgWeaponShot(weapon);
        status->motionInfo = 0;
        _StopHomingThread(body->homingThread);
    } else if (x1_XrgActorIsEndOfMotion(body->x1_actor)) {
        if (weapon != 0)
            x1_RgWeaponShotStop(weapon);
        _InitMovingStatus(status, body);
    } else if (status->motionInfo != 0) {
        if (status->scratch4 != 0 && (controlFlag & RG_WEAPON_CONTROL_ADV) != 0) {
            _BodyAdvanceForAttack(body, deltaTime, 1.0f);
        }
    } else {
        if (weapon != 0)
            x1_RgWeaponShotStop(weapon);
        _StopHomingThread(body->homingThread);
    }
    return 32;
}

/* Stops the attack's shot and homing, then plays the weapon's end motion. */
static void _AttackExit(RgRobotStatus *status, RgBody *body) {
    RgWeapon *shotWeapon;
    RgWeapon *motionWeapon;
    RgWeaponEssence *ess;

    shotWeapon = status->attackWeapon;
    if (shotWeapon != 0) {
        x1_RgWeaponShotStop(shotWeapon);
    }
    _StopHomingThread(body->homingThread);
    motionWeapon = status->attackWeapon;
    if (motionWeapon != 0) {
        ess = x1_RgWeaponGetEss(motionWeapon);
        if (ess != 0) {
            x1_RgWeaponPlayMotion(motionWeapon, ess->shotEndMotionTable[body->charID][status->eSide]);
        }
    }
    if (status->attackLockonWeapon != 0) {
        x1_RgWeaponRestartLockon(status->attackLockonWeapon);
    }
}

/* Switches to the attack status for motion and weapon; returns 0 when the body has no actor. */
static RgRobotStatus *_InitAttackStatus(RgRobotStatus *status, RgBody *body, int motion, RgWeapon *weapon, int eSide) {
    RgMotionShotInfo *motionInfo;
    RgMotionAction *action;

    motionInfo = x1_RgMotionInfoDBGet(x1_InstanceOfRgMotionInfoDB(), motion, body->charID);
    if (motionInfo == 0)
        x1_assert_prog(x1_robotAssertMotionInfoNotNil, x1_robotSourcePath, 1009);
    _StopAllShotThread(body);
    if (body->x1_actor == 0)
        return 0;
    _SetStatus(status, RG_STATUS_ATTACK, body);
    status->execCmdMethod = _ExecCmdInAttack;
    status->passTimeMethod = _AttackPassTime;
    status->exitMethod = _AttackExit;
    status->attackMotionInfo = motionInfo;
    status->attackWeapon = weapon;
    status->attackActive = 1;
    status->scratch4 = 1;
    status->eSide = eSide;
    switch (eSide) {
    case 0: status->attackLockonWeapon = body->weapon[RG_EQUIP_TYPE_RIGHT]; break;
    case 1: status->attackLockonWeapon = body->weapon[RG_EQUIP_TYPE_LEFT]; break;
    default: status->attackLockonWeapon = 0; break;
    }
    if (status->attackLockonWeapon != 0) {
        x1_RgWeaponStopLockon(status->attackLockonWeapon);
    }
    _BodyPlayMotion(body, motion);
    if (weapon != 0) {
        x1_RgWeaponPlayShotMotion(weapon);
        if ((x1_RgWeaponGetControlFlag(weapon) & RG_WEAPON_CONTROL_TARGET_MASK) == RG_WEAPON_CONTROL_TARGET_WTH &&
            x1_RgWeaponIsTargetting(weapon)) {
            action = x1_RgMotionInfoGetActionInTime(motionInfo, 0, RG_ROBOT_TIME_UNLIMITED);
            if (action != 0) {
                _StartHomingThread(body->homingThread, body->geometry, body->target, action->startTime);
            }
        }
    }
    return status;
}

static int _ExecCmdInHissatu(RgRobotStatus *status, RgBody *body, RgCmd *command) {
    return _AllowDamageCmd(status, body, command);
}

/* Advances a hissatu special attack; the body's charID selects its boost, homing and shot sequence. */
static int _HissatuPassTime(RgRobotStatus *status, RgBody *body, float deltaTime) {
    RgRobotSpec *spec;
    RgMotionShotInfo *motionInfo;
    RgMotionShotInfo *nextMotionInfo;
    RgWeapon *weapon0;
    RgWeapon *weapon1;
    float moveMaxSpeed;
    float dashMaxSpeed;
    float elapsedTime;
    struct RgShot *shots[16];
    unsigned int shotCount;
    unsigned int i;
    int hit;
    int result;
    struct RgMotionAction *action;
    void *shotThread;

    spec = body->spec;
    motionInfo = status->hissatuMotionInfo;
    result = 0;
    elapsedTime = status->elapsedTime;
    moveMaxSpeed = _CalcMaxSpeed(body, spec->moveSpeedMax);
    dashMaxSpeed = _CalcMaxSpeed(body, spec->dashSpeedMax);
    weapon0 = body->weapon[RG_EQUIP_TYPE_LEFT];
    weapon1 = body->weapon[RG_EQUIP_TYPE_RIGHT];
    if (body->x1_actor == 0 || x1_XrgActorIsEndOfMotion(body->x1_actor)) {
        _InitMovingStatus(status, body);
        return 0;
    }
    if (motionInfo == 0) {
        return 0x200;
    }
    action = x1_RgMotionInfoGetActionInTime(motionInfo, 0, elapsedTime);
    if (action != status->currentAction && action != 0) {
        status->currentAction = action;
        status->scratch0 += 1;
        status->boosting = 0;
    }

    /* Each case is one character's hissatu sequence. */
    switch (body->charID) {
    case 0:
        if (status->boosting != 0) {
            _BodyAdvanceForAttack(body, deltaTime, 1.0f);
            x1_RgGeomPointSetMaxXYSpd(body->geometry, dashMaxSpeed * 1.5f);
            if (status->effectStarted == 0) {
                x1_RgRobotEffectStartDash(body->effect, 0.5f);
                status->effectStarted = 1;
            }
        } else {
            x1_RgGeomPointSetMaxXYSpd(body->geometry, moveMaxSpeed);
        }
        if (x1_RgWeaponIsTargetting(weapon0) != 0 || x1_RgWeaponIsTargetting(weapon1) != 0) {
            x1_RgRobSubHoming(body->geometry, body->target, RG_ROBOT_HOMING_TURN_SPEED, deltaTime);
            body->flags |= RG_BODY_FLAG_FREE_TURN;
        }
        if (action != 0) {
            switch (status->scratch0) {
            case 1: result = 1024; break;
            case 2: x1_RgWeaponShot(weapon1); break;
            }
        } else {
            x1_RgWeaponShotStop(weapon1);
        }
        break;

    case 2:
        x1_RgWeaponStopLockon(weapon1);
        x1_RgWeaponStopLockon(weapon0);
        if (x1_RgWeaponIsTargetting(weapon0) != 0 || x1_RgWeaponIsTargetting(weapon1) != 0) {
            x1_RgRobSubHoming(body->geometry, body->target, RG_ROBOT_HOMING_TURN_SPEED, deltaTime);
            body->flags |= RG_BODY_FLAG_FREE_TURN;
        }
        if (action != 0) {
            if ((status->shotCounter & 3) == 0) {
                x1_RgWeaponShot(weapon1);
            } else if ((status->shotCounter & 3) == 2) {
                x1_RgWeaponShot(weapon0);
            }
            x1_RgWeaponSetFree(weapon1);
            x1_RgWeaponSetFree(weapon0);
            status->shotCounter++;
        } else {
            x1_RgWeaponShotStop(weapon0);
            x1_RgWeaponShotStop(weapon1);
        }
        break;

    case 4:
        if (status->shotPending != 0) {
            shotThread = body->shotThread[RG_EQUIP_TYPE_RIGHT];
            if (weapon1 != 0 && shotThread != 0) {
                x1_RgShotThreadSleep(shotThread);
                x1_RgWeaponShotStop(weapon1);
            }
        }
        if (status->boosting != 0) {
            _BodyAdvanceForAttack(body, deltaTime, 1.0f);
            if (x1_RgWeaponIsTargetting(weapon0) != 0 || x1_RgWeaponIsTargetting(weapon1) != 0) {
                x1_RgRobSubHoming(body->geometry, body->target, RG_ROBOT_HOMING_TURN_SPEED, deltaTime);
                body->flags |= RG_BODY_FLAG_FREE_TURN;
            }
        } else {
            shotCount = x1_RgWeaponGetAttachedShot(weapon0, shots);
            hit = 0;
            for (i = 0; i < shotCount; i++) {
                if (x1_RgShotGetHitRobNum(shots[i]) != 0) {
                    hit = 1;
                }
            }
            if (status->scratch1 == RG_MOT_HISSATU && hit != 0) {
                nextMotionInfo = x1_RgMotionInfoDBGet(x1_InstanceOfRgMotionInfoDB(), RG_MOT_HISSATU_VX06_HIT, body->charID);
                if (nextMotionInfo != 0) {
                    status->hissatuMotionInfo = nextMotionInfo;
                    status->scratch1 = RG_MOT_HISSATU_VX06_HIT;
                    status->elapsedTime = 0.0f;
                    _BodyPlayMotion(body, RG_MOT_HISSATU_VX06_HIT);
                }
            }
        }
        if (action != 0) {
            switch ((unsigned int)status->scratch0) {
            case 1: x1_RgWeaponShot(weapon0); break;
            case 2:
            case 3:
            case 4:
                x1_RgWeaponShot(weapon1);
                x1_RgWeaponSetFree(weapon1);
                break;
            case 5: result = 1024; break;
            }
        } else {
            x1_RgWeaponShotStop(weapon0);
            x1_RgWeaponShotStop(weapon1);
            x1_RgWeaponSetFree(weapon1);
        }
        break;

    case 5:
        if (status->shotPending != 0) {
            if (weapon1 != 0) {
                x1_RgWeaponPlayMotion(weapon1, 2132);
            }
            if (weapon0 != 0) {
                x1_RgWeaponStopLockon(weapon0);
            }
        }
        if (status->boosting != 0) {
            _BodyAdvanceForAttack(body, deltaTime, 1.0f);
            if (x1_RgWeaponIsTargetting(weapon0) != 0 || x1_RgWeaponIsTargetting(weapon1) != 0) {
                x1_RgRobSubHoming(body->geometry, body->target, RG_ROBOT_HOMING_TURN_SPEED, deltaTime);
                body->flags |= RG_BODY_FLAG_FREE_TURN;
            }
        }
        if (action != 0) {
            switch ((unsigned int)status->scratch0) {
            case 1:
            case 2: x1_RgWeaponShot(weapon1); break;
            case 3: x1_RgWeaponShot(weapon0); break;
            }
        } else {
            x1_RgWeaponShotStop(weapon0);
            x1_RgWeaponShotStop(weapon1);
            if (status->scratch0 == 2) {
                x1_RgWeaponRestartLockon(weapon0);
            }
        }
        break;

    case 3:
        _BodyAdvanceForAttack(body, deltaTime, 1.0f);
        x1_RgGeomPointSetMaxXYSpd(body->geometry, dashMaxSpeed);
        if (status->effectStarted == 0) {
            x1_RgRobotEffectStartDash(body->effect, 0.8f);
            x1_RgRobotEffectStartJet(body->effect, 0.8f);
            status->effectStarted = 1;
        }
        if (x1_RgWeaponIsTargetting(weapon0) != 0 || x1_RgWeaponIsTargetting(weapon1) != 0) {
            x1_RgRobSubHoming(body->geometry, body->target, RG_ROBOT_HOMING_TURN_SPEED, deltaTime);
            body->flags |= RG_BODY_FLAG_FREE_TURN;
        }
        if (action != 0) {
            result = 1024;
        }
        break;

    case 1:
        _BodyAdvanceForAttack(body, deltaTime, 1.0f);
        if (status->boosting != 0 && (x1_RgWeaponIsTargetting(weapon0) != 0 || x1_RgWeaponIsTargetting(weapon1) != 0)) {
            x1_RgRobSubHoming(body->geometry, body->target, RG_ROBOT_HOMING_TURN_SPEED, deltaTime);
            body->flags |= RG_BODY_FLAG_FREE_TURN;
        }
        if (action != 0) {
            switch ((unsigned int)status->scratch0) {
            case 1: x1_RgWeaponShot(weapon0); break;
            case 3: x1_RgWeaponShot(weapon0);
            case 2: x1_RgWeaponShot(weapon1); break;
            }
        } else {
            x1_RgWeaponShotStop(weapon0);
            x1_RgWeaponShotStop(weapon1);
        }
        break;

    default: break;
    }
    /* Clears the pending shot and returns the accumulated result with the 0x200 bit set. */
    status->shotPending = 0;
    return result | 0x200;
}

/* Restores the lock-on, shot and speed state and ends the dash and jet effects. */
static void _HissatuExit(RgRobotStatus *status, RgBody *body) {
    float maxSpeed;
    void *weapon0;
    void *weapon1;

    (void)status;
    weapon0 = body->weapon[RG_EQUIP_TYPE_LEFT];
    weapon1 = body->weapon[RG_EQUIP_TYPE_RIGHT];
    maxSpeed = _CalcMaxSpeed(body, body->spec->moveSpeedMax);
    if (weapon0 != 0) {
        x1_RgWeaponRestartLockon(weapon0);
        x1_RgWeaponShotStop(weapon0);
    }
    if (weapon1 != 0) {
        x1_RgWeaponRestartLockon(weapon1);
        x1_RgWeaponShotStop(weapon1);
    }
    _StopHomingThread(body->homingThread);
    x1_RgGeomPointSetMaxXYSpd(body->geometry, maxSpeed);
    x1_RgRobotEffectTermDash(body->effect);
    x1_RgRobotEffectTermJet(body->effect);
}

/* Enters the hissatu status and starts its motion. */
static void _InitStatusHissatu(RgRobotStatus *status, RgBody *body) {
    RgMotionShotInfo *motionInfo;
    int motion;

    motion = RG_MOT_HISSATU;
    motionInfo = x1_RgMotionInfoDBGet(x1_InstanceOfRgMotionInfoDB(), motion, body->charID);
    _SetStatus(status, RG_STATUS_HISSATU, body);
    status->execCmdMethod = _ExecCmdInHissatu;
    status->scratch1 = motion;
    status->passTimeMethod = _HissatuPassTime;
    status->exitMethod = _HissatuExit;
    status->scratch0 = 0;
    status->scratchTimer = 0.0f;
    status->scratch10 = 0;
    status->scratch4 = 1;
    status->eSide = 1;
    status->scratch5 = 0;
    status->hissatuMotionInfo = motionInfo;
    _BodyPlayMotion(body, RG_MOT_HISSATU);
}

/* Handles a command while the shield is up; damage is applied first. */
static int _ExecCmdInShield(RgRobotStatus *status, RgBody *body, RgCmd *command) {
    int result;
    int type;
    x1_s64 kind;
    void *weapon;

    result = _AllowDamageCmd(status, body, command);
    if (result != 0) {
        return result;
    }
    type = command->type;
    kind = type;
    if (type == RG_CMD_SHOT) {
        if (status->scratch2 == command->param) {
            if (status->scratch0 != type) {
                status->scratch1 = 1;
            }
        }
    }
    if (kind == RG_CMD_INVALID_ATTACK) {
        weapon = *(void **)&status->scratchTimer;
        if (weapon != 0) {
            x1_RgWeaponSubShotNum(weapon, command->scratch0);
        }
        status->scratch4 = 1;
        result |= 0x400;
        x1_XrgCopyVector((float *)&status->dashMotionPlayed, command->vector);
        type = command->type;
    }
    if (type == RG_CMD_SHOT) {
        if (status->scratch2 != 2) {
            if (status->scratch0 == 0) {
                if (_IsBackWeaponReady(body, command->param)) {
                    result |= _ExecShotOrAttackCmd(status, body, command);
                }
            }
        }
    }
    return result;
}

static int _ShieldPassTime(RgRobotStatus *status, RgBody *body, float deltaTime) {
    void *x1_actor;
    RgMatrix localFrame;
    struct RgMotionAction *action;
    RgWeapon *weapon;
    RgMotionShotInfo *motionInfo;
    float weight;
    unsigned int state;

    x1_actor = body->x1_actor;
    weapon = status->shieldWeapon;
    motionInfo = status->motionInfo;
    if (status->scratch4 != 0) {
        RgVector force;
        weight = x1_RgGeomPointGetWeight(body->geometry);
        status->scratch4 = 0;
        action = x1_RgMotionInfoGetActionInTime(motionInfo, 3, RG_ROBOT_TIME_UNLIMITED);
        x1_XrgScaleVector(force, (float *)&status->dashMotionPlayed, -weight * 7.0f / deltaTime);
        x1_RgGeomPointAddForce(body->geometry, force);
        if (action != 0) {
            _BodyPlayMotion(body, action->shiftMotionNo);
        }
    }
    /* Shield states: 0 waits for the start motion, 1 holds the shield up, 2 waits for the end motion. */
    {
        state = *(unsigned int *)&status->scratch0;
        switch (state) {
        case 0:
            if (x1_actor == 0) {
                status->scratch0 = 1;
            } else if (x1_XrgActorIsEndOfMotion(x1_actor)) {
                status->scratch0 = 1;
            }
            break;
        case 1:
            body->shieldActive = 1;
            x1_RgGeomRobotCalcLocal(&body->geometry->geom, localFrame);
            x1_XrgNegateVector(body->shieldDirection, &localFrame[8]);
            body->shieldDirection[1] = 0.0f;
            if (!status->scratch1 || x1_RgWeaponGetShotNum(weapon) <= 0.0f) {
                action = x1_RgMotionInfoGetActionInTime(motionInfo, 2, RG_ROBOT_TIME_UNLIMITED);
                if (action != 0) {
                    _BodyPlayMotion(body, action->shiftMotionNo);
                    if (weapon != 0) {
                        x1_RgWeaponPlayMotion(weapon, action->weaponMotionNo);
                    }
                }
                status->scratch0 = 2;
            }
            break;
        case 2:
            body->shieldActive = 0;
            if (x1_actor == 0 || x1_XrgActorIsEndOfMotion(x1_actor)) {
                _InitMovingStatus(status, body);
            }
            break;
        default: x1_RgError(x1_robotUnknownShieldStatusFormat, x1_robotSourcePath, 0x63C, state); break;
        }
    }
    status->scratch1 = 0;
    return 0x80;
}

static void _ShieldExit(RgRobotStatus *status, RgBody *body) {
    void *weapon;

    (void)status;
    body->shieldActive = 0;
    weapon = body->weapon[RG_EQUIP_TYPE_LEFT];
    if (weapon != 0) {
        x1_RgWeaponRestartLockon(weapon);
    }
    weapon = body->weapon[RG_EQUIP_TYPE_RIGHT];
    if (weapon != 0) {
        x1_RgWeaponRestartLockon(weapon);
    }
}

/* Enters the shield status with motion and the shield weapon, and stops the lock-ons. */
static void _InitShieldStatus(RgRobotStatus *status, RgBody *body, int motion, RgWeapon *shieldWeapon,
                              int scratch2Arg) {
    RgMotionShotInfo *motionInfo;
    void *x1_actor;

    motionInfo = x1_RgMotionInfoDBGet(x1_InstanceOfRgMotionInfoDB(), motion, body->charID);
    if (motionInfo == 0) {
        x1_assert_prog(x1_robotAssertMotionInfoNotNil, x1_robotSourcePath, 1629);
    }
    _StopAllShotThread(body);
    _SetStatus(status, RG_STATUS_SHIELD, body);
    status->execCmdMethod = _ExecCmdInShield;
    status->passTimeMethod = _ShieldPassTime;
    status->exitMethod = _ShieldExit;
    x1_actor = body->x1_actor;
    status->shieldWeapon = shieldWeapon;
    *(int *)&status->scratch1 = 1;
    *(int *)&status->scratch2 = scratch2Arg;
    *(RgMotionShotInfo **)&status->motionInfo = motionInfo;
    *(int *)&status->scratch0 = 0;
    *(int *)&status->scratch4 = 0;
    if (x1_actor != 0) {
        _BodyPlayMotion(body, motion);
    }
    if (body->weapon[RG_EQUIP_TYPE_LEFT] != 0) {
        x1_RgWeaponStopLockon(body->weapon[RG_EQUIP_TYPE_LEFT]);
    }
    if (body->weapon[RG_EQUIP_TYPE_RIGHT] != 0) {
        x1_RgWeaponStopLockon(body->weapon[RG_EQUIP_TYPE_RIGHT]);
    }
}

/* Damage is always applied; movement commands pass through only once the targetting time has elapsed. */
static int _ExecCmdInTargetting(RgRobotStatus *status, RgBody *body, RgCmd *command) {
    int mask;
    float elapsedTime;
    RgWeapon *weapon;

    elapsedTime = status->elapsedTime;
    mask = _AllowDamageCmd(status, body, command);
    if (status->scratch1AsFloat <= elapsedTime) {
        switch (command->type) {
        case RG_CMD_ACCELARATE_ROTATE:
            mask |= _AllowAllCmdInMoving(status, body, command);
            _StopHomingThread(body->homingThread);
            break;
        case RG_CMD_SHOT:
            weapon = body->weapon[command->param];
            if (weapon != 0 && x1_RgWeaponGetShotNum(weapon) > 0.0f &&
                (x1_RgWeaponGetControlFlag(weapon) & RG_WEAPON_CONTROL_KIND_MASK) == 0) {
                mask |= _AllowAllCmdInMoving(status, body, command);
            }
            break;
        case RG_CMD_ACCELARATE:
        case RG_CMD_BREAK:
        case RG_CMD_DASH: mask |= _AllowAllCmdInMoving(status, body, command); break;
        }
    }
    return mask;
}

/* Advances targetting; returns to moving once the targetting time has passed. */
static int _TargettingPassTime(RgRobotStatus *status, RgBody *body, float deltaTime) {
    float elapsedTime;
    int result;

    elapsedTime = status->elapsedTime;
    result = 0;
    if (_GetStatHomingThread(body->homingThread) == 1) {
        body->flags |= RG_BODY_FLAG_FREE_TURN | RG_BODY_FLAG_NO_AUTO_HOMING;
        result = 8;
    }
    if (elapsedTime < *(float *)&status->scratch2) {
        if (status->scratch0 == 0) {
            if (*(float *)&status->scratch2 - elapsedTime < 0.2f) {
                _BodyPlayMotion(body, RG_MOT_JUMP_END);
                status->scratch0 = 1;
            }
        }
    } else {
        x1_RgRobSubBreak(body->geometry, 0.3f, 0.3f);
        status->exitMethod = 0;
        _InitMovingStatus(status, body);
        x1_RgRobotEffectTermJet(body->effect);
        x1_RgRobotEffectSetJetInertia(body->effect, 1);
    }
    return result;
}

static void _ExitTargettingStatus(RgRobotStatus *status, RgBody *body) {
    /*
     * The original frame is 0x20 bytes with a 16-byte local area below the
     * saved $16/$31, and the last call is a jal, not a sibling jump. An
     * unreferenced 16-byte local reproduces both; its original role is not
     * evidenced.
     */
    Vector4 unused;

    (void)status;
    x1_RgRobotEffectTermJet(body->effect);
    x1_RgRobotEffectSetJetInertia(body->effect, 1);
}

/*
 * Enters the targetting status. A jump launches the body upward and starts
 * its jet; homing starts unless the target is missing, the body is confused
 * or the eye geometry's event flag is set.
 */
static void _InitTargettingStatus(RgRobotStatus *status, RgBody *body, int jump) {
    RgVector velocity;
    RgVector position;
    RgGeomPoint *geometry;
    RgGeomPoint *target;
    float gravity;
    XrgSound *sound;
    int startHoming;

    target = body->target;
    if (status == 0) {
        x1_assert_prog(x1_robotAssertStatusNotNil, x1_robotSourcePath, 0x6F2);
    }
    _StopAllShotThread(body);
    startHoming = x1_RgGeomGetEventFlag(&body->eyeGeometry->geom) == 0;
    if (target == 0) {
        startHoming = 0;
    }
    if (body->confuse > 0.0f) {
        startHoming = 0;
    }
    _SetStatus(status, RG_STATUS_TARGETTING, body);
    status->execCmdMethod = _ExecCmdInTargetting;
    status->passTimeMethod = _TargettingPassTime;
    status->exitMethod = _ExitTargettingStatus;
    if (jump != 0) {
        geometry = body->geometry;
        x1_RgGeomPointGetVel(geometry, velocity);
        x1___RgGeomPointGetPos(geometry, position, x1_robotSourcePath, 0x70D);
        gravity = x1_RgGetGeomGravity();
        if (0.0f < 7.5f - position[1]) {
            velocity[1] = __builtin_sqrtf((gravity + gravity) * (7.5f - position[1]));
        }
        x1_RgGeomPointSetVel(geometry, velocity);
        gravity = x1_RgGetGeomGravity();
        sound = body->landingSound;
        status->scratch2AsFloat = (velocity[1] + velocity[1]) / gravity;
        x1_XrgSoundRingStopMoving(sound);
        x1_XrgSoundRingMoving(body->landingSound, 1, status->scratch2AsFloat);
        x1_RgRobotEffectStartJet(body->effect, status->scratch2AsFloat * 0.4f);
        x1_RgRobotEffectSetJetInertia(body->effect, 0);
        body->grounded = 0;
    } else {
        status->scratch2AsFloat = 0.8f;
    }
    status->scratch1AsFloat = status->scratch2AsFloat * 0.2f;
    if (startHoming) {
        _StartHomingThread(body->homingThread, body->geometry, body->target, status->scratch1AsFloat);
    }
    _BodyPlayMotion(body, RG_MOT_JUMP);
    status->scratch0 = 0;
}

/* Applies a rotate command during braking as a rotation force. */
static int _ExecCmdInBreaking(RgRobotStatus *status, RgBody *body, RgCmd *command) {
    int mask;
    float delta;
    int rotateSign;

    mask = _AllowDamageCmd(status, body, command);
    if (command->type == RG_CMD_ACCELARATE_ROTATE) {
        delta = command->rotate;
        if (delta > 0.0f) {
            rotateSign = 1;
        } else if (delta < 0.0f) {
            rotateSign = -1;
        } else {
            rotateSign = 0;
        }
        x1_RgGeomRobotAddRotForce(&body->geometry->geom, (float)rotateSign * body->spec->rotateForce * 0.1f);
        body->flags |= RG_BODY_FLAG_NO_AUTO_HOMING;
    }
    return mask;
}

static int _BreakingPassTime(RgRobotStatus *status, RgBody *body, float deltaTime) {
    float remaining;

    remaining = status->scratch0AsFloat - deltaTime;
    status->scratch0AsFloat = remaining;
    if (remaining < 0.0f) {
        _InitMovingStatus(status, body);
    }
    return 0;
}

static void _BreakingExit(RgRobotStatus *status, RgBody *body) {
    (void)status;
    _BodyPlayMotion(body, RG_MOT_STAND);
}

static void _InitBreakingStatus(RgRobotStatus *status, RgBody *body) {
    _StopAllShotThread(body);
    _SetStatus(status, RG_STATUS_BREAKING, body);
    status->execCmdMethod = _ExecCmdInBreaking;
    status->passTimeMethod = _BreakingPassTime;
    status->exitMethod = _BreakingExit;
    status->scratch0AsFloat = 0.3f;
    _BodyPlayMotion(body, RG_MOT_BREAK);
}

/* Handles a command during a dash; a continue command may switch to dash VR. */
static int _DashExecCmd(RgRobotStatus *status, RgBody *body, RgCmd *command) {
    RgVector vector;
    int result;

    result = _AllowDamageCmd(status, body, command);
    if (status->dashVRAllowed != 0) {
        if (command->type == RG_CMD_DASH_CONTINUE) {
            x1_XrgCopyVector(vector, (float *)&status->scratch10);
            if (_InitDashVRStatus(status, body, vector)) {
                result |= 4;
            }
        }
    }
    if (command->type == RG_CMD_SHOT) {
        result = _ExecShotOrAttackCmd(status, body, command);
        if (result != 0) {
            return result;
        }
    }
    return result;
}

/*
 * Advances a dash. Phase 0 accelerates until its time runs out, then either
 * switches to dash VR or enters phase 1, which returns to moving after 0.3 s.
 */
static int _DashPassTime(RgRobotStatus *status, RgBody *body, float deltaTime) {
    RgRobotSpec *spec;
    float tmpVector[3];
    float maxSpeed;
    float accel;
    int ret;
    int next;
    int cmdMask;

    ret = 0;
    spec = body->spec;
    cmdMask = body->cmdMask;
    maxSpeed = _CalcMaxSpeed(body, spec->dashSpeedMax);
    switch (status->scratch0) {
    case 0:
        body->dashTime = body->dashTime - deltaTime;
        if (body->dashTime < 0.0f) {
            body->dashTime = 0.0f;
        }
        status->dashTimeStart = status->dashTimeStart - deltaTime;
        if (status->dashTimeStart < 0.0f) {
            status->dashTimeStart = 0.0f;
        }
        ret = 4;
        accel = spec->enginePower * spec->dashPower;
        x1_RgGeomPointSetMaxXYSpd(body->geometry, maxSpeed);
        x1_RgRobSubAcceralate(body->geometry, (float *)&status->motionInfo, accel);
        if (status->dashMotionPlayed == 0) {
            _BodyPlayMotion(body, x1_RgRobSubGetAdvanceMot(body->geometry, 1));
            status->dashMotionPlayed = 1;
        }
        next = 0;
        if (status->dashTimeStart <= 0.0f) {
            next = 1;
            if (cmdMask & 0x40) {
                if (status->dashLimited != 0) {
                    next = 2;
                }
            }
        }
        if (x1_RgGeomGetEventFlag(&body->advanceGeometry->geom) != 0) {
            next = 1;
        }
        if (next == 2) {
            x1_XrgCopyVector(tmpVector, (float *)&status->motionInfo);
            _InitDashVRStatus(status, body, tmpVector);
        } else if (next == 1) {
            status->scratch0 = next;
            status->dashPhaseTimer = 0.3f;
        }
        break;
    case 1:
        if (status->dashMotionPlayed != 0) {
            _BodyPlayMotionLoop(body, x1_RgRobSubGetAdvanceMot(body->geometry, 0));
            status->dashMotionPlayed = 0;
            x1_RgRobotEffectTermJet(body->effect);
            x1_RgRobotEffectTermDash(body->effect);
        }
        status->dashPhaseTimer = status->dashPhaseTimer - deltaTime;
        if (status->dashPhaseTimer < 0.0f) {
            _InitMovingStatus(status, body);
        }
        break;
    default: x1_RgError(x1_robotUnknownDashStatusFormat, x1_robotSourcePath, 0x7FE, ((int *)&status->scratch0)[0]); break;
    }
    return ret;
}

static void _DashExit(RgRobotStatus *status, RgBody *body) {
    RgRobotSpec *spec;

    spec = body->spec;
    x1_RgGeomPointSetMaxXYSpd(body->geometry, _CalcMaxSpeed(body, spec->moveSpeedMax));
    x1_RgRobotEffectTermJet(body->effect);
    x1_RgRobotEffectTermDash(body->effect);
    if (status->restoreDashTime != 0) {
        body->dashTime = spec->dashTime;
    }
    x1_XrgSoundRingStopMoving(body->landingSound);
}

/* Enters the dash status for the spec's dash mode and direction; returns 0 when the dash is refused. */
static int _InitDashStatus(RgRobotStatus *status, RgBody *body, RgVector direction) {
    RgRobotSpec *spec;
    float limit;
    float dashTime;

    spec = body->spec;
    if (status == 0) {
        x1_assert_prog(x1_robotAssertStatusNotNil, x1_robotSourcePath, 0x81E);
    }
    if (spec->type == RG_DASH_MODE_VR) {
        return 0;
    }
    if (spec->type != RG_DASH_MODE_NORMAL) {
        if ((unsigned int)spec->type < RG_DASH_MODE_NUM) {
            limit = spec->dashTime * 0.2f;
            if (body->dashTime < limit) {
                return 0;
            }
            body->dashTime = body->dashTime - limit * 0.1f;
        }
    }
    _StopAllShotThread(body);
    _SetStatus(status, RG_STATUS_DASH, body);
    status->execCmdMethod = _DashExecCmd;
    status->passTimeMethod = _DashPassTime;
    status->exitMethod = _DashExit;
    status->scratch0 = 0;
    status->dashMotionPlayed = 0;
    x1_XrgCopyVector((float *)&status->motionInfo, direction);
    status->dashVRAllowed = 0;
    switch (spec->type) {
    case RG_DASH_MODE_NORMAL:
    case RG_DASH_MODE_VR:
        status->restoreDashTime = 1;
        status->dashTimeStart = body->dashTime;
        status->dashLimited = 0;
        break;
    case RG_DASH_MODE_NEO:
        status->dashLimited = 1;
        dashTime = body->dashTime;
        if (!(dashTime < 0.5f)) {
            dashTime = 0.5f;
        }
        status->dashTimeStart = dashTime;
        status->restoreDashTime = 0;
        break;
    case RG_DASH_MODE_NEO2:
    case RG_DASH_MODE_NEO3:
        status->dashLimited = 1;
        dashTime = body->dashTime;
        dashTime = (dashTime < 0.5f) ? dashTime : 0.5f;
        status->dashTimeStart = dashTime;
        status->dashVRAllowed = 1;
        status->restoreDashTime = 0;
        break;
    default: x1_RgError(x1_robotUnknownDashModeFormat, x1_robotSourcePath, 0x85D, spec->type); break;
    }
    x1_RgRobotEffectStartJet(body->effect, spec->dashTime);
    x1_RgRobotEffectStartDash(body->effect, spec->dashTime);
    x1_XrgSoundRingMoving(body->landingSound, 1, RG_ROBOT_TIME_UNLIMITED);
    return 1;
}

/*
 * Sets DashVR's own scratch0/scratchTimer (see RgRobotStatus): scratch0 is
 * the follow-state tag _DashVRPassTime compares against 1/2, and scratchTimer
 * is a countdown _DashVRPassTime subtracts deltaTime from every frame.
 */
static void _DashVRMainToFollow(RgRobotStatus *status, RgBody *body) {
    status->scratch0 = 1;
    status->scratchTimer = 0.1f;
    _BodyPlayMotion(body, RG_MOT_STAND);
}

/*
 * Clamp value into [min, max] as one ternary chain, the same compare and
 * select shape as _ClampStiffTime.
 */
static inline float _ClampFloat(float value, float min, float max) {
    return value < min ? min : (value > max ? max : value);
}

/* Handles a command during dash VR: turns the heading toward the command direction and forwards shots. */
static int _DashVRExecCmd(RgRobotStatus *status, RgBody *body, RgCmd *command) {
    int result;
    int flag;
    int sign;
    int type;
    float angle;
    float diff;
    float value;
    float step;
    float dot;
    RgWeapon *weapon;
    RgVector vec;
    RgVector scaled;

    result = _AllowDamageCmdNotPetrify(status, body, command);
    type = command->type;
    angle = ((float *)&status->scratch1)[0];
    if (type == RG_CMD_TARGETTING) {
        _InitTargettingStatus(status, body, 1);
        return result | 0x100;
    }
    if (type == RG_CMD_ACCELARATE_ROTATE) {
        if (command->vector[0] > 0.0f) {
            sign = 1;
        } else if (command->vector[0] < 0.0f) {
            sign = -1;
        } else {
            sign = 0;
        }
        value = status->scratch1AsFloat + (float)sign * 1.5707964f;
        if (3.1415927f < value) {
            value -= 6.2831855f;
            while (3.1415927f < value) {
                value -= 6.2831855f;
            }
        }
        if (value < -3.1415927f) {
            value += 6.2831855f;
            while (value < -3.1415927f) {
                value += 6.2831855f;
            }
        }
        angle = value;
    }
    if (type == RG_CMD_ACCELARATE) {
        angle = atan2f(command->vector[0], command->vector[2]);
    }
    type = command->type;
    if (type == RG_CMD_SHOT) {
        weapon = body->weapon[command->param];
        if (weapon != 0) {
            flag = x1_RgWeaponGetControlFlag(weapon) & RG_WEAPON_CONTROL_KIND_MASK;
            if ((flag == type || flag == 4) && x1_RgWeaponGetShotNum(weapon) > 0.0f) {
                result = _ExecShotOrAttackCmd(status, body, command);
                if (result != 0) {
                    return result;
                }
            } else if (status->scratch0 == 0) {
                _DashVRMainToFollow(status, body);
            }
        }
        type = command->type;
    }
    if (type == RG_CMD_HIT_BG) {
        vec[0] = sinf(status->scratch1AsFloat);
        vec[1] = 0.0f;
        vec[2] = cosf(status->scratch1AsFloat);
        dot = vec[0] * command->vector[0] + vec[1] * command->vector[1] + vec[2] * command->vector[2];
        x1_XrgScaleVector(scaled, command->vector, -dot);
        x1_XrgAddVector(vec, vec, scaled);
        angle = atan2f(vec[0], vec[2]);
        status->scratch1AsFloat = angle;
    }
    diff = angle - status->scratch1AsFloat;
    if (3.1415927f < diff) {
        diff -= 6.2831855f;
        while (3.1415927f < diff) {
            diff -= 6.2831855f;
        }
    }
    if (diff < -3.1415927f) {
        diff += 6.2831855f;
        while (diff < -3.1415927f) {
            diff += 6.2831855f;
        }
    }
    step = diff / 0.2f;
    step = _ClampFloat(step, -RG_ROBOT_HOMING_TURN_SPEED, RG_ROBOT_HOMING_TURN_SPEED);
    ((float *)&status->scratch2)[0] += step;
    return result;
}

/*
 * Advances dash VR. Phase 0 turns and drives along the heading until the dash
 * ends; phase 1 hands over to phase 2, which follows the target and returns to
 * moving when its timer expires.
 */
static int _DashVRPassTime(RgRobotStatus *status, RgBody *body, float deltaTime) {
    RgRobotSpec *spec;
    RgGeomPoint *geometry;
    RgVector vel;
    RgVector pos;
    float maxSpeed;
    float angle;
    int cmdMask;
    int ret;
    int flag;
    int rollMotion;

    ret = 4;
    flag = 0;
    geometry = body->geometry;
    spec = body->spec;
    cmdMask = body->cmdMask;
    maxSpeed = _CalcMaxSpeed(body, spec->dashSpeedMax);
    status->scratchTimer = status->scratchTimer - deltaTime;
    switch ((unsigned int)status->scratch0) {
    case 0:
        angle = status->scratch1AsFloat + ((float *)&status->scratch2)[0] * deltaTime;
        if (3.1415927f < angle) {
            angle -= 6.2831855f;
            while (3.1415927f < angle) {
                angle -= 6.2831855f;
            }
        }
        if (angle < -3.1415927f) {
            angle += 6.2831855f;
            while (angle < -3.1415927f) {
                angle += 6.2831855f;
            }
        }
        status->scratch1AsFloat = angle;
        x1_RgGeomRobotSetRotate(&geometry->geom, angle);
        ((float *)&status->scratch2)[0] = ((float *)&status->scratch2)[0] * (deltaTime * 0.7f);
        x1_RgGeomPointGetVel(geometry, vel);
        vel[0] = sinf(status->scratch1AsFloat) * maxSpeed;
        vel[2] = cosf(status->scratch1AsFloat) * maxSpeed;
        x1_RgGeomPointSetVel(geometry, vel);
        body->dashTime = body->dashTime - deltaTime;
        if (body->dashTime <= 0.0f) {
            body->dashTime = 0.0f;
            flag = 1;
        }
        switch (status->dashVRMode) {
        case 0:
            if ((cmdMask & 0x40) == 0) {
                flag = 1;
            }
            break;
        case 1:
            if ((cmdMask & 0x10) != 0) {
                flag = 1;
            }
            break;
        default: x1_RgError(x1_robotUnknownVrDashCmdModeFormat, x1_robotSourcePath, 0x900, status->dashVRMode);
        }
        if (flag != 0) {
            _DashVRMainToFollow(status, body);
        }
        ret = 260;
        break;
    case 1:
        x1_RgRobotEffectTermJet(body->effect);
        x1_RgRobotEffectTermDash(body->effect);
        if (status->scratchTimer < 0.0f) {
            status->scratch0 = 2;
            status->dashMotionPlayed = -1;
            status->scratchTimer = 0.2f;
        }
        /* falls through */
    case 2:
        if (status->scratchTimer < 0.0f) {
            _InitMovingStatus(status, body);
        } else {
            x1___RgGeomPointGetPos(body->geometry, pos, x1_robotSourcePath, 0x920);
            x1_XrgAddVector(pos, pos, (float *)&status->motionInfo);
            x1_RgRobSubTargetting(body->geometry, pos, RG_ROBOT_HOMING_TURN_SPEED, deltaTime);
            body->flags |= RG_BODY_FLAG_FREE_TURN | RG_BODY_FLAG_NO_AUTO_HOMING;
        }
        rollMotion = x1_RgRobSubGetRollMotion(body->geometry);
        if (rollMotion != status->dashMotionPlayed) {
            status->dashMotionPlayed = rollMotion;
            _BodyPlayMotion(body, rollMotion);
        }
        break;
    default: x1_RgError(x1_robotUnknownVrDashModeFormat, x1_robotSourcePath, 0x931, ((int *)&status->scratch0)[0]);
    }
    return ret;
}

static void _DashVRExit(RgRobotStatus *status, RgBody *body) {
    (void)status;
    x1_RgGeomPointSetMaxXYSpd(body->geometry, _CalcMaxSpeed(body, body->spec->moveSpeedMax));
    x1_RgRobotEffectTermJet(body->effect);
    x1_RgRobotEffectTermDash(body->effect);
    x1_XrgSoundRingStopMoving(body->landingSound);
}

/* Enters the dash VR status toward direction; returns 0 when less than 20% of the dash time is left. */
static int _InitDashVRStatus(RgRobotStatus *status, RgBody *body, RgVector direction) {
    RgRobotSpec *spec;
    RgGeomPoint *geometry;
    unsigned int type;
    float angle;
    float rotate;

    spec = body->spec;
    if (status == 0) {
        x1_assert_prog(x1_robotAssertStatusNotNil, x1_robotSourcePath, 0x94D);
    }
    _StopAllShotThread(body);
    if (body->dashTime < spec->dashTime * 0.2f) {
        return 0;
    }
    _SetStatus(status, RG_STATUS_DASH_VR, body);
    status->execCmdMethod = _DashVRExecCmd;
    status->passTimeMethod = _DashVRPassTime;
    status->exitMethod = _DashVRExit;
    *(int *)&status->scratch0 = 0;
    angle = atan2f(direction[0], direction[2]);
    status->scratch2 = 0;
    geometry = body->geometry;
    status->scratch1AsFloat = angle;
    rotate = x1_RgGeomRobotGetRotate(&geometry->geom);
    ((float *)&status->motionInfo)[0] = sinf(rotate) * 50.0f;
    status->scratch4 = 0;
    ((float *)&status->motionInfo)[2] = cosf(rotate) * 50.0f;
    type = spec->type;
    switch (type) {
    case RG_DASH_MODE_NEO2: status->dashVRMode = 1; break;
    case RG_DASH_MODE_NEO:
    case RG_DASH_MODE_NEO3: status->dashVRMode = 0; break;
    default: x1_RgError(x1_robotCannotTransitVrDashModeFormat, x1_robotSourcePath, 0x971, type); break;
    }
    x1_RgRobotEffectStartJet(body->effect, spec->dashTime);
    x1_RgRobotEffectStartDash(body->effect, spec->dashTime);
    x1_RgGeomPointSetMaxXYSpd(body->geometry, _CalcMaxSpeed(body, spec->dashSpeedMax));
    _BodyPlayMotion(body, 0x32);
    x1_XrgSoundRingMoving(body->landingSound, 1, RG_ROBOT_TIME_UNLIMITED);
    return 1;
}

/*
 * Damage status's own scratch1 (see RgRobotStatus) is nonzero while a
 * dash-escape is still allowed, gating whether command type 5 (dash) is
 * forwarded to _ExecDashCmd.
 */
static int _DamageExecCmd(RgRobotStatus *status, RgBody *body, RgCmd *command) {
    int result;

    result = _AllowDamageCmdNotVRDashHit(status, body, command);
    if (result == 0) {
        if (status->scratch1 != 0 && command->type == RG_CMD_DASH) {
            result = _ExecDashCmd(status, body, command);
        }
        return result;
    }
}

static int _DamagePassTime(RgRobotStatus *status, RgBody *body, float deltaTime) {
    (void)deltaTime;
    if (status->elapsedTime >= status->scratch0AsFloat) {
        _InitMovingStatus(status, body);
    }
    return 0x10;
}

/*
 * stiffScale scales the spec's damage-stiff-time, clamped to 0.1..10 s
 * through the inline helper (the original keeps the bound in $f1, as
 * with RgDispLifeSetWin's clamp); a positive stiffTime overrides it, and
 * dashEscape becomes the Damage status's scratch1.
 *
 * The float argument comes before the flag: _ExecDamageCmd loads the
 * flag (lw $7) ahead of the float (lwc1 $f12 in the jal delay slot), which
 * GCC only schedules that way for this order.
 */
static inline float _ClampStiffTime(float time, float min, float max) {
    return time < min ? min : (time > max ? max : time);
}

/* Enters the damage status; a positive stiffTime overrides the scaled damage stiff time. */
static void _InitDamageStatus(RgRobotStatus *status, RgBody *body, RgCmd *command, float stiffScale, int dashEscape,
                              float stiffTime) {
    RgRobotSpec *spec;
    float time;

    spec = body->spec;
    if (status == 0) {
        x1_assert_prog(x1_robotAssertStatusNotNil, x1_robotSourcePath, 2478);
    }
    _StopAllShotThread(body);
    _SetStatus(status, RG_STATUS_DAMAGE, body);
    body->weakHitAccum = 0.0f;
    body->weakHitWindow = 0.0f;
    status->execCmdMethod = _DamageExecCmd;
    status->passTimeMethod = _DamagePassTime;
    status->scratch0AsFloat = _ClampStiffTime(stiffScale * spec->damageStiffTime, 0.1f, 10.0f);
    status->scratch1 = dashEscape;
    if (stiffTime > 0.0f) {
        status->scratch0AsFloat = stiffTime;
    }
    _BodyPlayMotion(body, x1_RgRobSubGetDamageMotion(body->geometry, command->vector));
}

/*
 * Drop status's own scratch0/scratch2 (see RgRobotStatus): scratch0 is the
 * equip side already being dropped and scratch2 is nonzero while that
 * side's spare weapon still needs removing (see _DropPassTime, which also
 * reads and clears it).
 */
static int _ExecCmdInDrop(RgRobotStatus *status, RgBody *body, RgCmd *command) {
    int mask;

    mask = _AllowDamageCmd(status, body, command);
    if (command->type == RG_CMD_DROP_WEAPON && command->param != status->scratch0 && command->param == 2 &&
        status->scratch2 != 0) {
        mask |= 0x200;
        _InitDropStatus(status, body, _GetDropMotion(2), 2);
    }
    return mask;
}

/*
 * Drop status update. scratch0 is the equip side and scratch2 the pending
 * flag. Once the drop motion's timed removal point is reached, hands the
 * body's spare weapon at that side to _BodyEquipWeapon and clears it. Returns
 * to the moving status 0.15 s after the flag clears.
 */
static int _DropPassTime(RgRobotStatus *status, RgBody *body, float deltaTime) {
    float elapsedTime;
    int side;

    (void)deltaTime;
    elapsedTime = status->elapsedTime;
    if (x1_RgMotionInfoGetActionInTime(status->dropMotionInfo, 0, elapsedTime) != 0 && status->scratch2 != 0) {
        side = status->scratch0;
        _BodyEquipWeapon(body, side, body->spareWeapon[side]);
        body->spareWeapon[side] = 0;
        status->scratch2 = 0;
    }
    if (status->scratch2 == 0 && elapsedTime > 0.15f) {
        _InitMovingStatus(status, body);
    }
    return 0;
}

/* Enters the drop status for the equip side eSide; returns 0 when no weapon there can be dropped. */
static int _InitDropStatus(RgRobotStatus *status, RgBody *body, int motion, int eSide) {
    RgMotionShotInfo *motionInfo;

    motionInfo = x1_RgMotionInfoDBGet(x1_InstanceOfRgMotionInfoDB(), motion, body->charID);
    if (body->weapon[eSide] == 0) {
        return 0;
    }
    if (motionInfo == 0) {
        return 0;
    }
    if ((x1_RgWeaponGetControlFlag(body->weapon[eSide]) & RG_WEAPON_CONTROL_KIND_MASK) == RG_WEAPON_CONTROL_KIND_UNARMED) {
        return 0;
    }
    if (x1_RgWeaponIsAttachedShot(body->weapon[eSide]) != 0) {
        return 0;
    }
    _SetStatus(status, RG_STATUS_DROP, body);
    status->execCmdMethod = _ExecCmdInDrop;
    status->passTimeMethod = _DropPassTime;
    status->scratch0 = eSide;
    status->dropMotionInfo = motionInfo;
    status->scratch2 = 1;
    _BodyPlayMotion(body, motion);
    return 1;
}

/*
 * Returns a new queue slot for cmdType, or 0 when the queue is full or the
 * level check refuses it. A command whose level is above the queued one's
 * clears the queue first.
 */
static RgCmd *_EntryCmdQueue(void *cmdQueue, int cmdType) {
    RgCmdQueue *pQ = cmdQueue;
    int level;
    int diff;
    RgCmd *command;

    if (pQ == 0) {
        x1_assert_prog(x1_robotAssertCmdQueueNotNil, x1_robotSourcePath, 0xA41);
    }
    if (pQ->count >= RG_CMD_QUEUE_CAPACITY) {
        return 0;
    }
    if ((unsigned int)cmdType >= RG_CMD_TYPE_NUM) {
        return 0;
    }
    pQ->entryCount++;
    level = s_anCmdLevel[cmdType];
    if (pQ->count != 0) {
        diff = s_anCmdLevel[pQ->cmd[0].type] - level;
    } else {
        diff = 0;
    }
    if (diff > 0) {
        return 0;
    }
    if (diff < 0) {
        pQ->count = 0;
    }
    command = &pQ->cmd[pQ->count++];
    command->type = cmdType;
    return command;
}

static void _InitCmdQueue(RgCmdQueue *cmdQueue) {
    if (cmdQueue == 0) {
        x1_assert_prog(x1_robotAssertCmdQueueNotNil, x1_robotSourcePath, 2673);
    }
    cmdQueue->count = 0;
    cmdQueue->entryCount = 0;
}

static void _ClearCmdQueue(RgCmdQueue *cmdQueue) {
    if (cmdQueue == 0) {
        x1_assert_prog(x1_robotAssertCmdQueueNotNil, x1_robotSourcePath, 2681);
    }
    cmdQueue->count = 0;
}

static RgCmdQueue *_CreateCmdQueue(void) {
    RgCmdQueue *cmdQueue;

    cmdQueue = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), sizeof(RgCmdQueue), x1_robotSourcePath, 2689);
    _InitCmdQueue(cmdQueue);
    return cmdQueue;
}

static void _DisposeCmdQueue(RgCmdQueue *cmdQueue) {
    if (cmdQueue == 0) {
        x1_assert_prog(x1_robotAssertCmdQueueNotNil, x1_robotSourcePath, 2697);
    }
    x1_RgHeapFree(x1_InstanceOfRgHeap(), cmdQueue, x1_robotSourcePath, 2698);
}

static void _BodyPlayMotion(RgBody *body, int motion) {
    XrgActor *x1_actor;

    x1_actor = body->x1_actor;
    if (x1_actor != 0) {
        if (body->smoothSuppressed != 0) {
            x1_XrgActorSetSmoothPlay(x1_actor, 0);
        } else {
            x1_XrgActorSetSmoothPlay(x1_actor, body->motSmooth);
        }
        x1_XrgActorSetMotion(x1_actor, motion);
    }
}

static void _BodyPlayMotionLoop(RgBody *body, int motion) {
    XrgActor *x1_actor;

    x1_actor = body->x1_actor;
    if (x1_actor != 0) {
        if (body->smoothSuppressed != 0) {
            x1_XrgActorSetSmoothPlay(x1_actor, 0);
        } else {
            x1_XrgActorSetSmoothPlay(x1_actor, body->motSmooth);
        }
        x1_XrgActorSetLoopPlay(x1_actor, 1);
        x1_XrgActorSetMotion(x1_actor, motion);
    }
}

static void _BodyAdvanceForAttack(RgBody *body, float attackPower, float attackFactor) {
    RgGeomPoint *geometry;
    RgRobotSpec *spec;
    RgVector direction;
    RgMatrix localFrame;

    geometry = body->geometry;
    spec = body->spec;
    x1_RgGeomRobotCalcLocal(&geometry->geom, localFrame);
    /* row 2 of the local frame: the body's forward (z) axis */
    x1_XrgNegateVector(direction, &localFrame[8]);
    x1_RgRobSubAcceralate(geometry, direction, spec->enginePower * spec->dashPower * 0.3f * attackFactor);
}

static int _BodyGetTargetPos(RgBody *body, RgVector position) {
    if (body == 0) {
        x1_assert_prog(x1_robotAssertBodyNotNil, x1_robotSourcePath, 2758);
    }
    if (body->target != 0) {
        x1___RgGeomPointGetPos(body->target, position, x1_robotSourcePath, 2760);
        return 1;
    }
    return 0;
}

static void _BodySetSpec(RgBody *body, RgRobotSpec *spec) {
    float life;

    if (body == 0) {
        x1_assert_prog(x1_robotAssertBodyNotNil, x1_robotSourcePath, 2773);
    }
    if (spec != 0) {
        body->spec = spec;
        body->dashTime = spec->dashTime;
        body->lifeMax = body->life = spec->life;
        x1_RgGeomPointSetMaxXYSpd(body->geometry, _CalcMaxSpeed(body, spec->moveSpeedMax));
        x1_RgRobotEffectSetJetPtclName(body->effect, spec->jetEffect);
        x1_RgRobotEffectSetDashPtclName(body->effect, spec->dashEffect);
    }
}

/* Installs geometry as the body's geometry, frees the old one and applies the spec's weight and resistance. */
static void _BodySetGeom(RgBody *body, RgGeomPoint *geometry) {
    RgGeomPoint *oldGeometry;
    RgRobotSpec *spec;

    if (body == 0) {
        x1_assert_prog(x1_robotAssertBodyNotNil, x1_robotSourcePath, 0xAEA);
    }
    if (geometry == 0) {
        x1_assert_prog(x1_robotAssertGeomNotNil, x1_robotSourcePath, 0xAEB);
    }
    oldGeometry = body->geometry;
    if (geometry != oldGeometry) {
        x1_RgGeomFree(&oldGeometry->geom);
    }
    spec = body->spec;
    body->geometry = geometry;
    x1_RgGeomPointSetWeight(geometry, spec->weight);
    x1_RgGeomPointSetMoveResist(geometry, spec->moveResist);
    x1_RgGeomRobotSetRotResist(&geometry->geom, spec->rotResist);
    body->rotate = x1_RgGeomRobotGetRotate(&geometry->geom);
    x1_RgRobotEffectSetGeom(body->effect, geometry);
    x1_RgGeomPointSetMaxXYSpd(body->geometry, _CalcMaxSpeed(body, spec->moveSpeedMax));
}

static void _BodySetEyeGeom(RgBody *body, RgGeomPoint *eyeGeometry) {
    RgGeomPoint *oldEyeGeometry;

    if (body == 0) {
        x1_assert_prog(x1_robotAssertBodyNotNil, x1_robotSourcePath, 2816);
    }
    oldEyeGeometry = body->eyeGeometry;
    if (oldEyeGeometry != 0 && oldEyeGeometry != eyeGeometry) {
        x1_RgGeomFree(&oldEyeGeometry->geom);
    }
    body->eyeGeometry = eyeGeometry;
}

static void _BodySetAdvanceGeom(RgBody *body, RgGeomPoint *advanceGeometry) {
    RgGeomPoint *oldAdvanceGeometry;

    if (body == 0) {
        x1_assert_prog(x1_robotAssertBodyNotNil, x1_robotSourcePath, 2826);
    }
    if (advanceGeometry == 0) {
        x1_assert_prog(x1_robotAssertGeomNotNil, x1_robotSourcePath, 2827);
    }
    oldAdvanceGeometry = body->advanceGeometry;
    if (oldAdvanceGeometry != 0 && oldAdvanceGeometry != advanceGeometry) {
        x1_RgGeomFree(&oldAdvanceGeometry->geom);
    }
    body->advanceGeometry = advanceGeometry;
}

/* Sets the landing sound and passes it to every equipped and spare weapon. */
static void _BodySetSound(RgBody *body, XrgSound *sound) {
    unsigned int eSide;
    RgWeapon *weapon;

    if (body->landingSound != 0 && body->landingSound != sound) {
        x1_DisposeXrgSound(body->landingSound);
    }
    body->landingSound = sound;
    eSide = 0;
    while (eSide < RG_EQUIP_TYPE_NUM) {
        if ((weapon = body->weapon[eSide]) != 0) {
            x1_RgWeaponSetSound(weapon, body->landingSound);
        }
        if ((weapon = body->spareWeapon[eSide]) != 0) {
            x1_RgWeaponSetSound(weapon, body->landingSound);
        }
        eSide++;
    }
}

/* Replaces the body's actor, records its character id and starts the standing loop. */
static void _BodySetActor(RgBody *body, XrgActorEssence *actorSpec) {
    XrgActor *oldActor;
    XrgActor *x1_actor;

    if (body == 0) {
        x1_assert_prog(x1_robotAssertBodyNotNil, x1_robotSourcePath, 0xB2A);
    }
    oldActor = body->x1_actor;
    if (oldActor != 0) {
        x1_DisposeXrgActor(oldActor);
    }
    body->x1_actor = 0;
    if (actorSpec != 0) {
        x1_actor = x1_CreateXrgActor(actorSpec);
        body->x1_actor = x1_actor;
        body->charID = actorSpec->actorID;
        x1_RgRobotEffectSetActor(body->effect, x1_actor);
        _BodyPlayMotionLoop(body, RG_MOT_STAND);
    }
}

static void _BodySetTarget(RgBody *body, RgGeomPoint *target) {
    if (body == 0) {
        x1_assert_prog(x1_robotAssertBodyNotNil, x1_robotSourcePath, 2890);
    }
    body->target = target;
}

/* Detaches the weapon in slot eType, removes its weight and hands it to a drop object. */
static int _BodyDropWeapon(RgBody *body, unsigned int eType) {
    RgWeapon *weapon;
    XrgActor *x1_actor;
    XrgActor *weaponActor;
    RgGeomPoint *geometry;
    float geomWeight;

    if (body == 0) {
        x1_assert_prog(x1_robotAssertBodyNotNil, x1_robotSourcePath, 2900);
    }
    if (eType >= RG_EQUIP_TYPE_NUM) {
        x1_assert_prog(x1_robotAssertEquipTypeInRange, x1_robotSourcePath, 2901);
    }
    weapon = body->weapon[eType];
    if (weapon != 0) {
        geometry = body->geometry;
        geomWeight = x1_RgGeomPointGetWeight(geometry);
        x1_RgGeomPointSetWeight(geometry, geomWeight - x1_RgWeaponGetWeight(weapon));
        x1_actor = body->x1_actor;
        weaponActor = x1_RgWeaponGetActor(weapon);
        if (x1_actor != 0 && weaponActor != 0) {
            x1_XrgActorDettachChild(x1_actor, weaponActor);
        }
        x1_RgWeaponShotStop(weapon);
        x1_RgWeaponSetFree(weapon);
        x1_RgWeaponDisposeLockon(weapon);
        x1_RgWeaponSetdown(weapon);
        x1_CreateRgDropWeapon(x1_DisposeRgWeaponNotActor(weapon));
        body->weapon[eType] = 0;
        x1_RgShotThreadInit(body->shotThread[eType], 0, -1, 0);
    }
    return 0;
}

/*
 * Equips weapon in slot side: drops the weapon already there, attaches the
 * weapon's actor to its mount joint and sets up the slot's shot thread.
 * Returns the drop result.
 */
static int _BodyEquipWeapon(RgBody *body, int side, RgWeapon *weapon) {
    RgWeaponEssence *ess;
    RgEquip *equip;
    int mountPos;
    int jointID;
    XrgActor *weaponActor;
    XrgActor *lockonActor;
    RgWeapon *otherWeapon;
    RgShotThread *shotThread;
    float geomWeight;
    int result;

    if (body == 0) {
        x1_assert_prog(x1_robotAssertBodyNotNil, x1_robotSourcePath, 0xBA9);
    }
    if ((unsigned int)side >= RG_EQUIP_TYPE_NUM) {
        x1_assert_prog(x1_robotAssertEquipTypeInRange, x1_robotSourcePath, 0xBAA);
    }
    result = _BodyDropWeapon(body, side);
    if (weapon == 0) {
        return result;
    }
    ess = x1_RgWeaponGetEss(weapon);
    if (ess != 0) {
        equip = x1_RgWeaponGetEquip(weapon);
        mountPos = x1_RgEquipMountPos(equip, side, body->charID, ess->databaseName);
    } else {
        equip = x1_RgWeaponGetEquip(weapon);
        mountPos = x1_RgEquipMountPos(equip, side, body->charID, x1_robotEmptyEquipDatabaseName);
    }
    body->weapon[side] = weapon;
    geomWeight = x1_RgGeomPointGetWeight(body->geometry);
    x1_RgGeomPointSetWeight(body->geometry, geomWeight + x1_RgWeaponGetWeight(weapon));
    /* Attach the weapon actor to its mount joint, then run the lock-on checks for its slot. */
    if (x1_RgWeaponGetActor(weapon) != 0 && body->x1_actor != 0) {
        lockonActor = 0;
        x1_RgWeaponGetActor(weapon);
        jointID = x1_RgEquipPosToJntID(mountPos);
        if (body->weapon[RG_EQUIP_TYPE_BACK] != 0) {
            lockonActor = x1_RgWeaponGetActor(body->weapon[RG_EQUIP_TYPE_BACK]);
        }
        if (mountPos == -1) {
            x1_assert_prog(x1_robotAssertEquipPosValid, x1_robotSourcePath, 0xBE3);
        }
        weaponActor = x1_RgWeaponGetActor(weapon);
        x1_XrgActorDeriveMotion(weaponActor, body->x1_actor);
        if (jointID == -1) {
            x1_assert_prog(x1_robotAssertJointIdValid, x1_robotSourcePath, 0xBEA);
        }
        x1_XrgActorAttachChild(body->x1_actor, weaponActor, jointID);

        if (side == 0 && lockonActor != 0) {
            if (x1_RgWeaponIsActiveLockOnSys(weapon)) {
                if (x1_XrgActorGetAttachedJoint(lockonActor) == 4) {
                    x1_XrgActorCheckPakaPaka(lockonActor);
                }
            }
        } else if (side == 1 && lockonActor != 0) {
            if (x1_RgWeaponIsActiveLockOnSys(weapon)) {
                if (x1_XrgActorGetAttachedJoint(lockonActor) == 5) {
                    x1_XrgActorCheckPakaPaka(lockonActor);
                }
            }
        } else if (side == RG_EQUIP_TYPE_BACK) {
            otherWeapon = 0;
            if (jointID == 4) {
                otherWeapon = body->weapon[RG_EQUIP_TYPE_LEFT];
            } else if (jointID == 5) {
                otherWeapon = body->weapon[RG_EQUIP_TYPE_RIGHT];
            }
            if (otherWeapon != 0 && x1_RgWeaponIsActiveLockOnSys(otherWeapon) &&
                (x1_RgWeaponGetControlFlag(otherWeapon) & RG_WEAPON_CONTROL_LOCKON)) {
                x1_XrgLog(x1_robotCheckPakaPakaLog, x1_robotSourcePath, 0xC0E);
                x1_XrgActorCheckPakaPaka(weaponActor);
                x1_XrgLog(x1_robotCheckPakaPakaEndLog, x1_robotSourcePath, 0xC10);
            } else {
                x1_XrgLog(x1_robotNoLockOnLog, x1_robotSourcePath, 0xC12);
            }
        }
    }

    if ((x1_RgWeaponGetControlFlag(weapon) & RG_WEAPON_CONTROL_KIND_MASK) == 0) {
        x1_RgShotThreadInit(body->shotThread[side], weapon, side, body->x1_actor);
    } else {
        x1_RgShotThreadInit(body->shotThread[side], 0, -1, 0);
    }
    if (mountPos == 2 || mountPos == 5) {
        x1_RgWeaponDisposeLockon(weapon);
        shotThread = body->shotThread[side];
        if (shotThread != 0) {
            x1_RgShotThreadMotOff(shotThread);
        }
    }
    if ((unsigned int)(mountPos - 6) < 2) {
        x1_RgWeaponDisposeLockon(weapon);
        shotThread = body->shotThread[side];
        if (shotThread != 0) {
            x1_RgShotThreadMotOff(shotThread);
        }
    }
    _BodySetSound(body, body->landingSound);
    return result;
}

static void _BodySetSpareWeapon(RgBody *body, int eSide, RgWeapon *weapon) {
    if (body == 0) {
        x1_assert_prog(x1_robotAssertBodyNotNil, x1_robotSourcePath, 0xC3B);
    }
    if ((unsigned int)eSide >= RG_EQUIP_TYPE_NUM) {
        x1_assert_prog(x1_robotAssertEquipTypeInRange, x1_robotSourcePath, 0xC3C);
    }
    if (body->spareWeapon[eSide] != 0 && body->spareWeapon[eSide] != weapon) {
        x1_DisposeRgWeapon(body->spareWeapon[eSide]);
    }
    body->spareWeapon[eSide] = weapon;
}

static void _BodySetAutoHomingEnv(RgBody *body, int autoHomingEnv) {
    if (body == 0) {
        x1_assert_prog(x1_robotAssertBodyNotNil, x1_robotSourcePath, 3142);
    }
    body->autoHomingEnv = autoHomingEnv;
}

/* Records the command type in cmdMask and passes the command to the status's execution method. */
static int _BodyExecCmd(RgRobotStatus *robotStatus, RgBody *body, RgCmd *command) {
    if (body == 0) {
        x1_assert_prog(x1_robotAssertBodyNotNil, x1_robotSourcePath, 3152);
    }
    if (command == 0) {
        x1_assert_prog(x1_robotAssertCmdNotNil, x1_robotSourcePath, 3153);
    }
    body->cmdMask |= 1 << command->type;
    return _StatusExecCmd(robotStatus, command, body);
}

/* Lowers the max turn rate as the body nears its top speed, unless it is turning freely this frame. */
static void _BodyGeomPassTime(RgBody *body, float deltaTime) {
    RgGeomPoint *geometry;
    RgRobotSpec *spec;
    float speed;
    float maxSpeed;
    float rotVelScale;

    geometry = body->geometry;
    spec = body->spec;
    speed = x1_RgGeomPointGetSpeed(geometry);
    maxSpeed = _CalcMaxSpeed(body, spec->moveSpeedMax);
    if (!(body->flags & RG_BODY_FLAG_FREE_TURN)) {
        rotVelScale = (maxSpeed - speed) / maxSpeed;
        if (!(rotVelScale > 0.5f)) {
            rotVelScale = 0.5f;
        }
        x1_RgGeomRobotSetMaxRotVel(&geometry->geom, spec->turnRate * rotVelScale);
    } else {
        x1_RgGeomRobotSetMaxRotVel(&geometry->geom, RG_ROBOT_ROT_VEL_UNLIMITED);
    }
    body->flags &= ~RG_BODY_FLAG_FREE_TURN;
    x1_RgGeomPassTime(&geometry->geom, deltaTime);
}

/* Advances the eye geometry, moves it to the body and the target, and returns its event flag. */
static int _EyeGeomPassTime(RgBody *body, float deltaTime) {
    RgGeomPoint *eyeGeom;
    int eventFlag;
    RgVector position;

    eyeGeom = body->eyeGeometry;
    eventFlag = x1_RgGeomGetEventFlag(&eyeGeom->geom);
    x1_RgGeomPassTime(&eyeGeom->geom, deltaTime);
    x1___RgGeomPointGetPos(body->geometry, position, x1_robotSourcePath, 0xC79);
    x1_RgGeomPointSetPos(eyeGeom, position);
    if (body->target != 0) {
        x1___RgGeomPointGetPos(body->target, position, x1_robotSourcePath, 0xC7E);
        x1_RgGeomPointMovePos(eyeGeom, position);
    }
    return eventFlag;
}

/* Advances the advance geometry, placing it ahead of the body by half its velocity. */
static void _AdvanceGeomPassTime(RgBody *body, float deltaTime) {
    RgGeomPoint *advanceGeom;
    RgGeomPoint *geometry;
    RgVector position;
    RgVector velocity;

    advanceGeom = body->advanceGeometry;
    geometry = body->geometry;
    x1_RgGeomPassTime(&advanceGeom->geom, deltaTime);
    x1___RgGeomPointGetPos(geometry, position, x1_robotSourcePath, 3213);
    x1_RgGeomPointSetPos(advanceGeom, position);
    x1_RgGeomPointGetVel(geometry, velocity);
    x1_XrgScaleVector(velocity, velocity, 0.5f);
    x1_XrgAddVector(position, position, velocity);
    x1_RgGeomPointMovePos(advanceGeom, position);
}

/* Steers toward the target for each enabled auto-homing entry; a set no-auto-homing flag only clears itself. */
static void _BodyAutoHomingPassTime(RgBody *body, float deltaTime) {
    RgRobotSpec *spec;
    RgGeomPoint *geometry;
    unsigned int i;
    unsigned int flags;
    unsigned int homingFlags;

    if (body == 0) {
        x1_assert_prog(x1_robotAssertBodyNotNil, x1_robotSourcePath, 3230);
    }
    flags = body->flags;
    spec = body->spec;
    geometry = body->geometry;
    if ((flags & RG_BODY_FLAG_NO_AUTO_HOMING) != 0) {
        body->flags = flags & ~RG_BODY_FLAG_NO_AUTO_HOMING;
        return;
    }
    for (i = 0; i < RG_AUTO_HOMING_ENTRY_NUM; i++) {
        homingFlags = spec->m_aAutoHoming[i].flags;
        if (0.0f < spec->m_aAutoHoming[i].value) {
            if (homingFlags != 0 && (body->autoHomingEnv & homingFlags) == homingFlags) {
                x1_RgRobSubHoming(geometry, body->target, spec->m_aAutoHoming[i].value, deltaTime);
                body->flags |= RG_BODY_FLAG_FREE_TURN;
            }
        }
    }
}

/* Advances the body one frame, runs its status and sub-systems, and returns the status flags. */
static int _BodyPassTime(RgRobotStatus *robotStatus, RgBody *body, float deltaTime) {
    unsigned int i;
    float frameTime = deltaTime;
    float passTime;
    int flags;

    flags = 0;
    passTime = frameTime;
    if (body == 0) {
        x1_assert_prog(x1_robotAssertBodyNotNil, x1_robotSourcePath, 0xCBD);
    }
    body->landingSoundTime += passTime;
    x1_XrgSoundPassTime(body->landingSound, passTime);
    if (body->confuse > 0.0f) {
        body->confuse = body->confuse - passTime;
    }
    if (!(robotStatus->type == RG_STATUS_DASH_VR || robotStatus->type == RG_STATUS_DASH)) {
        body->rotate = x1_RgGeomRobotGetRotate(&body->geometry->geom);
    }
    x1_RgRobotEffectPassTime(body->effect, frameTime);
    if (body->weakHitMotion > 0.0f) {
        body->weakHitMotion = body->weakHitMotion - frameTime;
        flags = 0x10;
        passTime = frameTime * body->weakHitPower;
    }
    flags |= _StatusPassTime(robotStatus, body, passTime);
    for (i = 0; i < RG_EQUIP_TYPE_NUM; i++) {
        x1_RgShotThreadPassTime(body->shotThread[i], passTime);
    }
    _PassTimeHomingThread(body->homingThread, passTime);
    if (_GetStatHomingThread(body->homingThread) == 1) {
        body->flags |= RG_BODY_FLAG_FREE_TURN;
    }
    _BodyAutoHomingPassTime(body, passTime);
    _BodyGeomPassTime(body, passTime);
    if (body->x1_actor != 0) {
        x1_XrgActorPassTime(body->x1_actor, passTime);
    }
    for (i = 0; i < RG_EQUIP_TYPE_NUM; i++) {
        if (body->weapon[i] != 0) {
            x1_RgWeaponPassTime(body->weapon[i], passTime);
            if (x1_RgWeaponIsLockedOn(body->weapon[i])) {
                flags |= 2;
            }
        }
    }
    if (_EyeGeomPassTime(body, passTime) == 0) {
        if (0.1f < body->landingSoundTime) {
            flags |= 1;
        }
    }
    _AdvanceGeomPassTime(body, passTime);
    body->smoothSuppressed = 0;
    return flags;
}

static void _BodyDisp(RgRobotStatus *robotStatus, RgBody *body) {
    RgMatrix localFrame;
    unsigned int eSide;

    if (body == 0) {
        x1_assert_prog(x1_robotAssertBodyNotNil, x1_robotSourcePath, 0xD0E);
    }
    _StatusDisp(robotStatus, body);
    x1_RgGeomRobotCalcLocal(&body->geometry->geom, localFrame);
    if (body->x1_actor != 0) {
        x1_XrgActorSetLocal(body->x1_actor, localFrame);
        x1_XrgActorDraw(body->x1_actor);
    }
    for (eSide = 0; eSide < RG_EQUIP_TYPE_NUM; eSide++) {
        if (body->weapon[eSide] != 0) {
            x1_RgWeaponDisp(body->weapon[eSide]);
        }
    }
    x1_RgRobotEffectDisp(body->effect);
}

/* Sets the body to its default state and creates its geometries, shot threads and effect. */
static void _InitBody(RgBody *body) {
    unsigned int eType;

    x1_InitRgRobotSpec(&s_inDefSpec_0);
    if (body == 0) {
        x1_assert_prog(x1_robotAssertBodyNotNil, x1_robotSourcePath, 0xD37);
    }
    body->charID = -1;
    body->life = 100.0f;
    body->lifeMax = 100.0f;
    body->spec = &s_inDefSpec_0;
    body->grounded = 1;
    body->flags = 0;
    body->autoHomingEnv = 0;
    body->cmdMask = 0;
    body->prevCmdMask = 0;
    body->weakHitMotion = 0.0f;
    body->weakHitPower = 1.0f;
    body->weakHitAccum = 0.0f;
    body->weakHitWindow = 0.0f;
    body->shieldActive = 0;
    body->target = 0;
    body->x1_actor = 0;
    body->geometry = (RgGeomPoint *)x1_CreateRgGeomRobot();
    body->eyeGeometry = &x1_CreateRgGeomBall(1.0f, 1.0f)->point;
    body->advanceGeometry = &x1_CreateRgGeomBall(0.3f, 0.3f)->point;
    x1_RgGeomPointSetMaxXYSpd(body->geometry, _CalcMaxSpeed(body, body->spec->moveSpeedMax));
    body->dashTime = body->spec->dashTime;
    for (eType = 0; eType < RG_EQUIP_TYPE_NUM; eType++) {
        body->weapon[eType] = 0;
        body->spareWeapon[eType] = 0;
        body->shotThread[eType] = x1_CreateRgShotThread();
    }
    body->homingThread = _CreateHomingThread();
    body->effect = x1_CreateRgRobotEffect();
    x1_RgRobotEffectSetGeom(body->effect, body->geometry);
    do {
        body->smoothSuppressed = 1;
        body->landingSoundTime = 0.0f;
    } while (0);
    do {
        body->motSmooth = 1;
        body->landingSound = 0;
        body->confuse = 0.0f;
    } while (0);
}

/* Frees the body's geometries, weapons, shot threads, effect, actor and landing sound. */
static void _DestructBody(RgBody *body) {
    unsigned int i;

    if (body == 0) {
        x1_assert_prog(x1_robotAssertBodyNotNil, x1_robotSourcePath, 3454);
    }
    x1_RgGeomFree(&body->geometry->geom);
    if (body->eyeGeometry != 0) {
        x1_RgGeomFree(&body->eyeGeometry->geom);
    }
    if (body->advanceGeometry != 0) {
        x1_RgGeomFree(&body->advanceGeometry->geom);
    }
    for (i = 0; i < RG_EQUIP_TYPE_NUM; i++) {
        if (body->weapon[i] != 0) {
            x1_DisposeRgWeapon(body->weapon[i]);
        }
        if (body->spareWeapon[i] != 0) {
            x1_DisposeRgWeapon(body->spareWeapon[i]);
        }
        x1_DisposeRgShotThread(body->shotThread[i]);
    }
    _DisposeHomingThread(body->homingThread);
    x1_DisposeRgRobotEffect(body->effect);
    if (body->x1_actor != 0) {
        x1_DisposeXrgActor(body->x1_actor);
    }
    if (body->landingSound != 0) {
        x1_DisposeXrgSound(body->landingSound);
    }
}

static RgBody *_CreateBody(void) {
    RgBody *body;

    body = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), sizeof(RgBody), x1_robotSourcePath, 3482);
    _InitBody(body);
    return body;
}

static void _DisposeBody(RgBody *body) {
    if (body == 0) {
        x1_assert_prog(x1_robotAssertBodyNotNil, x1_robotSourcePath, 3490);
    }
    if (x1_RgHeapIsInvalidMemory(x1_InstanceOfRgHeap(), body) != 0) {
        x1_RgError(x1_robotAlreadyDisposedBodyFormat, x1_robotSourcePath, 3492, body);
    }
    _DestructBody(body);
    x1_RgHeapFree(x1_InstanceOfRgHeap(), body, x1_robotSourcePath, 3494);
}

static int _ExecAccelarateCmd(RgRobotStatus *status, RgBody *body, RgCmd *command) {
    RgRobotSpec *spec;
    RgGeomPoint *geometry;

    spec = body->spec;
    geometry = body->geometry;
    x1_RgGeomPointSetMaxXYSpd(geometry, _CalcMaxSpeed(body, spec->moveSpeedMax));
    x1_RgRobSubAcceralate(geometry, command->vector, spec->enginePower);
    x1_XrgSoundRingMoving(body->landingSound, 0, 0.2f);
    return 1;
}

/*
 * The queued command reuses its own +0x00 slot (RgCmd.param) as a plain
 * float rotate delta for this command type (see RgCmd's own doc on that
 * reuse); only its sign is used.
 */
static int _ExecRotateCmd(RgRobotStatus *status, RgBody *body, RgCmd *command) {
    float delta;
    int rotateSign;

    delta = command->rotate;
    if (delta > 0.0f) {
        rotateSign = 1;
    } else if (delta < 0.0f) {
        rotateSign = -1;
    } else {
        rotateSign = 0;
    }
    if ((float)rotateSign == 0.0f) {
        return 0;
    }
    x1_RgGeomRobotAddRotForce(&body->geometry->geom, (float)rotateSign * body->spec->rotateForce);
    body->flags |= RG_BODY_FLAG_NO_AUTO_HOMING;
    x1_XrgSoundRingMoving(body->landingSound, 0, 0.2f);
    return 2;
}

static int _IsBackWeaponReady(RgBody *body, unsigned int eType) {
    if (eType >= RG_EQUIP_TYPE_NUM) {
        x1_assert_prog(x1_robotAssertEquipTypeInRange, x1_robotSourcePath, 0xDD7);
    }
    if (eType != RG_EQUIP_TYPE_BACK) {
        return 0;
    }
    if (body->weapon[RG_EQUIP_TYPE_BACK] == 0) {
        return 0;
    }
    if (x1_RgWeaponGetShotNum(body->weapon[RG_EQUIP_TYPE_BACK]) <= 0.0f) {
        return 0;
    }
    return 1;
}

/*
 * Fires the weapon in slot command->param: a hissatu check comes first, then a
 * drop when the weapon is out of shots, then a shot thread, or a shield for
 * shot type 3.
 */
static int _ExecShotOrAttackCmd(RgRobotStatus *status, RgBody *body, RgCmd *command) {
    RgShotMotStartInfo startParam;
    RgMotionShotInfo *motionInfo;
    RgMotionAction *action;
    RgWeapon *weapon;
    void *shotThread;
    int eSide;
    int controlFlag;
    int shotType;
    int motion;

    eSide = command->param;
    weapon = body->weapon[eSide];
    shotThread = body->shotThread[eSide];
    if (eSide == RG_EQUIP_TYPE_BACK && x1_RgHissatuCheck(body->charID, body->weapon)) {
        _InitStatusHissatu(status, body);
        return 8;
    }
    if (weapon == 0) {
        return 0;
    }
    if (x1_RgWeaponGetShotNum(weapon) <= 0.0f) {
        motion = _GetDropMotion(eSide);
        if (_InitDropStatus(status, body, motion, eSide) != 0) {
            return 0x200;
        }
        return 0;
    }
    if (x1_RgWeaponIsNotBusy(weapon) == 0 && x1_RgWeaponIsActiveLockOnSys(weapon) == 0) {
        return 0;
    }
    controlFlag = x1_RgWeaponGetControlFlag(weapon);
    motion = x1_RgWeaponRobotShotMotion(weapon, body->charID);
    shotType = controlFlag & RG_WEAPON_CONTROL_KIND_MASK;
    motionInfo = x1_RgMotionInfoDBGet(x1_InstanceOfRgMotionInfoDB(), motion, body->charID);
    if (eSide == RG_EQUIP_TYPE_BACK) {
        x1_RgShotThreadSleep(body->shotThread[RG_EQUIP_TYPE_LEFT]);
        x1_RgShotThreadSleep(body->shotThread[RG_EQUIP_TYPE_RIGHT]);
    }
    if (shotType == 0 && x1_RgShotThreadGetStatus(shotThread) != RG_SHOT_THREAD_DISABLED) {
        action = x1_RgMotionInfoGetActionInTime(motionInfo, 0, RG_ROBOT_TIME_UNLIMITED);
        if ((controlFlag & RG_WEAPON_CONTROL_LOCKON) != 0 || motion == -1) {
            startParam.motion = RG_SHOT_THREAD_NO_MOTION;
            startParam.frame = 0.18f;
            startParam.duration = 0.4f;
        } else {
            startParam.motion = motion;
            if (action == 0) {
                startParam.frame = 0.18f;
                startParam.duration = 0.4f;
            } else {
                startParam.frame = action->startTime;
                startParam.duration = action->endTime;
            }
        }
        x1_RgShotThreadStart(shotThread, &startParam);
        x1_RgWeaponPlayShotMotion(weapon);
        return 8;
    }
    if (shotType == 3) {
        _InitShieldStatus(status, body, motion, weapon, eSide);
        return 0x20;
    }
    _InitAttackStatus(status, body, (motion == -1) ? 0 : motion, weapon, eSide);
    return 0x10;
}

static int _ExecTargettingCmd(RgRobotStatus *status, RgBody *body, RgCmd *command, int targettingMode) {
    (void)command;
    _InitTargettingStatus(status, body, targettingMode);
    return RG_CMD_RESULT_TARGETTING;
}

static int _ExecBreakCmd(RgRobotStatus *status, RgBody *body, void *command) {
    float brake_scale = 0.3f;

    (void)command;
    x1_RgRobSubBreak(body->geometry, brake_scale, brake_scale);
    _InitBreakingStatus(status, body);
    return 0x40;
}

/* Starts a dash for the spec's dash mode: mode 1 is dash VR, modes 0 and 2 to 4 the normal dash. */
static int _ExecDashCmd(RgRobotStatus *status, RgBody *body, RgCmd *command) {
    int result;
    unsigned int type;

    result = 0;
    type = body->spec->type;
    if (type != 1) {
        if (type == 0) {
            goto normal;
        }
        if (type >= 5) {
            goto done;
        }
    normal:
        _InitDashStatus(status, body, command->vector);
        result = 4;
    } else {
        _InitDashVRStatus(status, body, command->vector);
        result = 4;
    }
done:
    return result;
}

/* Starts dash VR for a continue command when the spec's dash mode is VR. */
static int _ExecDashContinueCmd(RgRobotStatus *status, RgBody *body, RgCmd *command) {
    int result;

    result = 0;
    if (body->spec->type == RG_DASH_MODE_VR) {
        /* The original call passes two extra, ignored arguments. */
        ((int (*)())_InitDashVRStatus)(status, body, command->vector, 1, 0);
        result = 4;
    }
    return result;
}

static int _GetDropMotion(int eSide) {
    int motion;

    motion = RG_MOT_STAND;
    switch (eSide) {
    case RG_EQUIP_TYPE_BACK: break;
    case RG_EQUIP_TYPE_LEFT: motion = RG_MOT_DROP_LEFT; break;
    case RG_EQUIP_TYPE_RIGHT: motion = RG_MOT_DROP_RIGHT; break;
    default: x1_RgError(x1_robotUnknownDropWeaponEquipTypeFormat, x1_robotSourcePath, 3752, eSide); break;
    }
    return motion;
}

static int _ExecDropWeaponCmd(RgRobotStatus *status, RgBody *body, RgCmd *command) {
    return (_InitDropStatus(status, body, _GetDropMotion(command->param), command->param) == 0) ? 0 : 0x200;
}

static int _ExecDamageCmd(RgRobotStatus *status, RgBody *body, RgCmd *command) {
    float life;

    life = body->life - command->scratch0;
    body->life = life;
    if (life < 0.0f) {
        body->life = 0.0f;
    }
    _InitDamageStatus(status, body, command, command->scratch0, command->scratch1, 0.0f);
    return 0x80;
}

/* Plays the hit effect, pushes the body along the hit vector, applies damage and starts a damage status. */
static int _ExecHitByBody(RgRobotStatus *status, RgBody *body, RgCmd *command) {
    RgVector force;

    x1_CreateRgHitEffectPosDir(&command->scratch0, command->vector, x1_robotHitEffectName, 0);
    x1_XrgNormalizeVector(force, command->vector);
    x1_XrgScaleVector(force, force, command->scratch5);
    x1_RgGeomPointAddForce(body->geometry, force);
    body->life -= command->scratch4;
    if (body->life < 0.0f) {
        body->life = 0.0f;
    }
    _InitDamageStatus(status, body, command, 0.0f, 1, 0.5f);
    return 0x400;
}

/*
 * Applies weak damage. Hits accumulate inside a time window; once the total
 * reaches the threshold a damage status starts, otherwise a weak-hit motion is set.
 */
static int _ExecWeakDamageCmd(RgRobotStatus *status, RgBody *body, RgCmd *command) {
    float windowSeed;
    float accum;

    body->life -= command->scratch0;
    if (body->life < 0.0f) {
        body->life = 0.0f;
    }
    if (body->weakHitWindow <= 0.0f) {
        windowSeed = command->scratch2;
        body->weakHitAccum = 0.0f;
        body->weakHitWindow = windowSeed;
    }
    accum = body->weakHitAccum + command->scratch0;
    body->weakHitAccum = accum;
    if (*(float *)&command->scratch1 <= accum) {
        _InitDamageStatus(status, body, command, accum, 1, 0.0f);
        body->weakHitWindow = 0.0f;
        body->weakHitAccum = 0.0f;
    } else {
        body->weakHitMotion = command->scratch3;
        body->weakHitPower = command->scratch4;
    }
    return 0x80;
}

/* Updates the dull flags from the status flags and whether the target is in view, then stores the auto-homing
 * environment. */
static void _DullFlagsPassTime(RgStatus *pRobot, float deltaTime) {
    RgVector targetPos;
    unsigned int flags;
    unsigned int mask;

    flags = pRobot->statusFlags;
    mask = pRobot->acceptedCommandMask;
    if ((flags & 1) != 0) {
        x1_RgDullFlagSetFlag(&pRobot->dullFlag0);
    }
    if ((flags & 2) != 0) {
        x1_RgDullFlagSetFlag(&pRobot->dullFlag1);
    }
    if ((mask & 8) != 0) {
        x1_RgDullFlagSetFlag(&pRobot->dullFlag2);
    }
    x1_RgDullFlagPassTime(&pRobot->dullFlag0, deltaTime);
    x1_RgDullFlagPassTime(&pRobot->dullFlag1, deltaTime);
    x1_RgDullFlagPassTime(&pRobot->dullFlag2, deltaTime);

    flags = 0;
    if (x1_RgDullFlagGet(&pRobot->dullFlag2)) {
        flags = 4;
    }
    if (x1_RgDullFlagGet(&pRobot->dullFlag0)) {
        flags |= 1;
    }
    if (x1_RgDullFlagGet(&pRobot->dullFlag1)) {
        flags |= 2;
    }
    if (_BodyGetTargetPos(pRobot->body, targetPos) != 0) {
        if (pRobot->drawView != 0 && x1_RgDrawViewIsPointInView(pRobot->drawView, targetPos, 0.0f)) {
            flags |= 8;
        }
    }
    _BodySetAutoHomingEnv(pRobot->body, flags);
}

/* Runs the queued commands unless the robot is dead, then advances the body and the dull flags. */
static void _PassTimeRobot(RgStatus *pRobot, float deltaTime) {
    RgBody *body;
    RgCmdQueue *cmdQueue;
    unsigned int savedCmdMask;
    unsigned int i;

    cmdQueue = pRobot->cmdQueue;
    body = pRobot->body;
    if (!x1_RgRobotIsDead(pRobot)) {
        pRobot->acceptedCommandMask = 0;
        savedCmdMask = body->cmdMask;
        body->cmdMask = 0;
        body->prevCmdMask = savedCmdMask;
        for (i = 0; i < cmdQueue->count; i++) {
            pRobot->acceptedCommandMask |= _BodyExecCmd(pRobot->robotStatus, body, &cmdQueue->cmd[i]);
        }
    }
    _ClearCmdQueue(cmdQueue);
    pRobot->statusFlags = _BodyPassTime(pRobot->robotStatus, body, deltaTime);
    _DullFlagsPassTime(pRobot, deltaTime);
}

static void _DispRobot(RgStatus *pRobot) {
    if (pRobot == 0) {
        x1_assert_prog(x1_robotAssertRobotNotNil, x1_robotSourcePath, 3976);
    }
    _BodyDisp(pRobot->robotStatus, pRobot->body);
}

static void _DestructRobot(RgStatus *pRobot) {
    if (pRobot == 0) {
        x1_assert_prog(x1_robotAssertRobotNotNil, x1_robotSourcePath, 3985);
    }
    if (x1_RgHeapIsInvalidMemory(x1_InstanceOfRgHeap(), pRobot) != 0) {
        x1_RgError(x1_robotAlreadyDisposedRobotFormat, x1_robotSourcePath, 3987, pRobot);
    }
    _DisposeBody(pRobot->body);
    _DisposeStatus(pRobot->robotStatus);
    _DisposeCmdQueue(pRobot->cmdQueue);
}

/* Creates the body, status and command queue of a new robot and resets its dull flags. */
static void _InitRobot(RgStatus *pRobot) {
    RgRobotStatus *status;
    RgDullFlag *dullFlag0 = &pRobot->dullFlag0;
    RgDullFlag *dullFlag1 = &pRobot->dullFlag1;
    RgDullFlag *dullFlag2 = &pRobot->dullFlag2;

    if (pRobot == 0) {
        x1_assert_prog(x1_robotAssertRobotNotNil, x1_robotSourcePath, 4002);
    }
    pRobot->body = _CreateBody();
    status = _CreateStatue();
    pRobot->robotStatus = status;
    _InitMovingStatus(status, pRobot->body);
    pRobot->cmdQueue = _CreateCmdQueue();
    pRobot->acceptedCommandMask = 0;
    pRobot->statusFlags = 0;
    x1_InitRgDullFlag(dullFlag0);
    x1_InitRgDullFlag(dullFlag1);
    x1_InitRgDullFlag(dullFlag2);
    x1_RgDullFlagSetDullTime(dullFlag0, 0.5f);
    x1_RgDullFlagSetDullTime(dullFlag1, 0.5f);
    x1_RgDullFlagSetDullTime(dullFlag2, 0.4f);
    pRobot->drawView = 0;
    pRobot->passTimePhase = 0;
    pRobot->passTimeTimer = 0.0f;
}

RgStatus *x1_CreateRgRobot(void) {
    RgStatus *pRobot;

    pRobot = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), sizeof(RgStatus), x1_robotSourcePath, 4041);
    _InitRobot(pRobot);
    return pRobot;
}

void x1_DisposeRgRobot(RgStatus *pRobot) {
    if (pRobot == 0) {
        x1_assert_prog(x1_robotAssertRobotNotNil, x1_robotSourcePath, 4049);
    }
    _DestructRobot(pRobot);
    x1_RgHeapFree(x1_InstanceOfRgHeap(), pRobot, x1_robotSourcePath, 4051);
}

/*
 * Advances a robot one frame. When its life reaches zero it returns to moving;
 * for five seconds afterwards it plays hit effects and sounds, then moves to
 * phase 2.
 */
void x1_RgRobotPassTime(RgStatus *pRobot, float deltaTime) {
    RgVector position;
    RgRobotStatus *status;

    if (pRobot == 0) {
        x1_assert_prog(x1_robotAssertRobotNotNil, x1_robotSourcePath, 0xFDC);
    }
    _PassTimeRobot(pRobot, deltaTime);
    if (pRobot->body->life <= 0.0f) {
        status = pRobot->robotStatus;
        if (status->type != RG_STATUS_MOVING) {
            _InitMovingStatus(status, pRobot->body);
        }
    }
    pRobot->passTimeTimer = pRobot->passTimeTimer - deltaTime;
    if (pRobot->passTimePhase != 1) {
        if (pRobot->passTimePhase == 0 && pRobot->body->life <= 0.0f) {
            pRobot->passTimePhase = 1;
            pRobot->passTimeTimer = 5.0f;
        }
    } else {
        if (pRobot->passTimeTimer < 0.0f) {
            pRobot->passTimePhase = 2;
        } else {
            if (((int)(pRobot->passTimeTimer * 15.0f) & 1) == 0) {
                x1___RgGeomPointGetPos(pRobot->body->geometry, position, x1_robotSourcePath, 0xFF7);
                position[0] = position[0] + x1_XrgRand(-1.7f, 1.7f);
                position[1] = position[1] + x1_XrgRand(-1.0f, 3.5f);
                position[2] = position[2] + x1_XrgRand(-1.7f, 1.7f);
                x1_CreateRgHitEffectPos(position, x1_robotHitEffectName, x1_robotHitEffectName);
            }
            if (((int)(pRobot->passTimeTimer * 20.0f) & 1) == 0) {
                x1_XrgSoundRing(pRobot->body->landingSound, 21);
            }
        }
    }
}

void x1_RgRobotDisp(RgStatus *pRobot) {
    if (pRobot == 0) {
        x1_assert_prog(x1_robotAssertRobotNotNil, x1_robotSourcePath, 4109);
    }
    _DispRobot(pRobot);
}

void x1_RgRobotSetSpec(RgStatus *pRobot, RgRobotSpec *spec) {
    if (pRobot == 0) {
        x1_assert_prog(x1_robotAssertRobotNotNil, x1_robotSourcePath, 4124);
    }
    _BodySetSpec(pRobot->body, spec);
}

void x1_RgRobotSetGeom(RgStatus *pRobot, RgGeomPoint *geometry) {
    if (pRobot == 0) {
        x1_assert_prog(x1_robotAssertRobotNotNil, x1_robotSourcePath, 4133);
    }
    _BodySetGeom(pRobot->body, geometry);
}

void x1_RgRobotSetEyeGeom(RgStatus *pRobot, RgGeomPoint *eyeGeometry) {
    if (pRobot == 0) {
        x1_assert_prog(x1_robotAssertRobotNotNil, x1_robotSourcePath, 4142);
    }
    _BodySetEyeGeom(pRobot->body, eyeGeometry);
}

void x1_RgRobotSetAdvanceGeom(RgStatus *pRobot, RgGeomPoint *advanceGeometry) {
    if (pRobot == 0) {
        x1_assert_prog(x1_robotAssertRobotNotNil, x1_robotSourcePath, 4152);
    }
    _BodySetAdvanceGeom(pRobot->body, advanceGeometry);
}

void x1_RgRobotSetSoundDriver(RgStatus *pRobot, XrgSound *sound) {
    if (pRobot == 0) {
        x1_assert_prog(x1_robotAssertRobotNotNil, x1_robotSourcePath, 4161);
    }
    _BodySetSound(pRobot->body, sound);
}

void x1_RgRobotSetActor(RgStatus *pRobot, XrgActorEssence *x1_actor) {
    if (pRobot == 0) {
        x1_assert_prog(x1_robotAssertRobotNotNil, x1_robotSourcePath, 4169);
    }
    _BodySetActor(pRobot->body, x1_actor);
}

void x1_RgRobotSetTarget(RgStatus *pRobot, RgGeomPoint *target) {
    if (pRobot == 0) {
        x1_assert_prog(x1_robotAssertRobotNotNil, x1_robotSourcePath, 4177);
    }
    _BodySetTarget(pRobot->body, target);
}

void x1_RgRobotSetRgDrawView(RgStatus *pRobot, RgDrawView *view) {
    if (pRobot == 0) {
        x1_assert_prog(x1_robotAssertRobotNotNil, x1_robotSourcePath, 4187);
    }
    pRobot->drawView = view;
}

void x1_RgRobotSetMotSmooth(RgStatus *pRobot, int motSmooth) {
    if (pRobot == 0) {
        x1_assert_prog(x1_robotAssertRobotNotNil, x1_robotSourcePath, 4195);
    }
    pRobot->body->motSmooth = motSmooth;
}

void x1_RgRobotSetConfuse(RgStatus *pRobot, float confuse) {
    if (pRobot == 0) {
        x1_assert_prog(x1_robotAssertRobotNotNil, x1_robotSourcePath, 4203);
    }
    pRobot->body->confuse = confuse;
}

void x1_RgRobotSetWeapon(RgStatus *pRobot, int eSide, RgWeapon *weapon) {
    if (pRobot == 0) {
        x1_assert_prog(x1_robotAssertRobotNotNil, x1_robotSourcePath, 4217);
    }
    _BodyEquipWeapon(pRobot->body, eSide, weapon);
}

void x1_RgRobotSetSpareWeapon(RgStatus *pRobot, int eSide, RgWeapon *weapon) {
    if (pRobot == 0) {
        x1_assert_prog(x1_robotAssertRobotNotNil, x1_robotSourcePath, 4227);
    }
    _BodySetSpareWeapon(pRobot->body, eSide, weapon);
}

RgGeomPoint *x1_RgRobotGetGeom(RgStatus *pRobot) {
    if (pRobot == 0) {
        x1_assert_prog(x1_robotAssertRobotNotNil, x1_robotSourcePath, 4239);
    }
    return pRobot->body->geometry;
}

RgWeapon *x1_RgRobotGetWeapon(RgStatus *pRobot, unsigned int eSide) {
    if (pRobot == 0) {
        x1_assert_prog(x1_robotAssertRobotNotNil, x1_robotSourcePath, 4247);
    }
    if (eSide >= RG_EQUIP_TYPE_NUM) {
        x1_assert_prog(x1_robotAssertEquipSideInRange, x1_robotSourcePath, 4248);
    }
    return pRobot->body->weapon[eSide];
}

RgGeomPoint *x1_RgRobotGetTarget(RgStatus *pRobot) {
    if (pRobot == 0) {
        x1_assert_prog(x1_robotAssertRobotNotNil, x1_robotSourcePath, 4256);
    }
    return pRobot->body->target;
}

int x1_RgRobotIsDead(RgStatus *pRobot) {
    if (pRobot == 0) {
        x1_assert_prog(x1_robotAssertRobotNotNil, x1_robotSourcePath, 4264);
    }
    return pRobot->body->life <= 0.0f;
}

float x1_RgRobotGetLife(RgStatus *pRobot) {
    if (pRobot == 0) {
        x1_assert_prog(x1_robotAssertRobotNotNil, x1_robotSourcePath, 4272);
    }
    return pRobot->body->life;
}

float x1_RgRobotGetLifeMax(RgStatus *pRobot) {
    if (pRobot == 0) {
        x1_assert_prog(x1_robotAssertRobotNotNil, x1_robotSourcePath, 4278);
    }
    return pRobot->body->lifeMax;
}

XrgActor *x1_RgRobotGetActor(RgStatus *pRobot) {
    if (pRobot == 0) {
        x1_assert_prog(x1_robotAssertRobotNotNil, x1_robotSourcePath, 4286);
    }
    return pRobot->body->x1_actor;
}

int x1_RgRobotGetCharID(RgStatus *pRobot) {
    if (pRobot == 0) {
        x1_assert_prog(x1_robotAssertRobotNotNil, x1_robotSourcePath, 4294);
    }
    return pRobot->body->charID;
}

/* Returns 1 when a shield is up and the attack direction's dot product with the shield direction is not negative. */
int x1_RgRobotIsInvalidAttack(RgStatus *pRobot, RgVector direction) {
    float *shield;

    if (pRobot == 0) {
        x1_assert_prog(x1_robotAssertRobotNotNil, x1_robotSourcePath, 0x10CF);
    }
    if (pRobot->body->shieldActive != 0) {
        shield = pRobot->body->shieldDirection;
        /* !(x < 0) keeps the original's c.lt.s/bc1f; x >= 0 compiles to c.le.s. */
        if (!(direction[0] * shield[0] + direction[1] * shield[1] + direction[2] * shield[2] < 0.0f)) {
            return 1;
        }
    }
    return 0;
}

float x1_RgRobotGetDashTime(RgStatus *pRobot) {
    if (pRobot == 0) {
        x1_assert_prog(x1_robotAssertRobotNotNil, x1_robotSourcePath, 4321);
    }
    return pRobot->body->dashTime;
}

RgRobotSpec *x1_RgRobotGetSpec(RgStatus *pRobot) {
    if (pRobot == 0) {
        x1_assert_prog(x1_robotAssertRobotNotNil, x1_robotSourcePath, 4329);
    }
    return pRobot->body->spec;
}

int x1_RgRobotIsConfused(RgStatus *pRobot) {
    if (pRobot == 0) {
        x1_assert_prog(x1_robotAssertRobotNotNil, x1_robotSourcePath, 4337);
    }
    if (pRobot->body->confuse > 0.0f)
        return 1;
    return 0;
}

int x1_RgRobotIsAcceptedCommand(RgStatus *pRobot, int command) {
    if (pRobot == 0) {
        x1_assert_prog(x1_robotAssertRobotNotNil, x1_robotSourcePath, 4348);
    }
    return (pRobot->acceptedCommandMask & (1 << command)) != 0;
}

unsigned int x1_RgRobotGetStatusFlags(RgStatus *pRobot) {
    if (pRobot == 0) {
        x1_assert_prog(x1_robotAssertRobotNotNil, x1_robotSourcePath, 4356);
    }
    return pRobot->statusFlags;
}

void x1_RgRobotAccelarate(RgStatus *pRobot, RgVector velocity) {
    RgCmd *command;

    if (pRobot == 0) {
        x1_assert_prog(x1_robotAssertRobotNotNil, x1_robotSourcePath, 4370);
    }
    command = _EntryCmdQueue(pRobot->cmdQueue, RG_CMD_ACCELARATE);
    if (command != 0) {
        x1_XrgCopyVector(command->vector, velocity);
    }
}

void x1_RgRobotAccelarateRotate(RgStatus *pRobot, float rotate) {
    RgCmd *command;

    if (pRobot == 0) {
        x1_assert_prog(x1_robotAssertRobotNotNil, x1_robotSourcePath, 4382);
    }
    command = _EntryCmdQueue(pRobot->cmdQueue, RG_CMD_ACCELARATE_ROTATE);
    if (command != 0) {
        command->rotate = rotate;
    }
}

void x1_RgRobotShot(RgStatus *pRobot, unsigned int eType) {
    RgCmd *command;

    if (pRobot == 0) {
        x1_assert_prog(x1_robotAssertRobotNotNil, x1_robotSourcePath, 4394);
    }
    if (eType >= RG_EQUIP_TYPE_NUM) {
        x1_assert_prog(x1_robotAssertEquipTypeInRange, x1_robotSourcePath, 4395);
    }
    command = _EntryCmdQueue(pRobot->cmdQueue, RG_CMD_SHOT);
    if (command != 0) {
        command->param = eType;
    }
}

void x1_RgRobotTargetting(RgStatus *pRobot) {
    RgCmd *command;

    if (pRobot == 0) {
        x1_assert_prog(x1_robotAssertRobotNotNil, x1_robotSourcePath, 4407);
    }
    command = _EntryCmdQueue(pRobot->cmdQueue, RG_CMD_TARGETTING);
    if (command != 0) {
        command->param = (int)pRobot->body->target;
    }
}

void x1_RgRobotBreak(RgStatus *pRobot) {
    if (pRobot == 0) {
        x1_assert_prog(x1_robotAssertRobotNotNil, x1_robotSourcePath, 4419);
    }
    _EntryCmdQueue(pRobot->cmdQueue, RG_CMD_BREAK);
}

void x1_RgRobotDash(RgStatus *pRobot, RgVector direction) {
    RgCmd *command;

    if (pRobot == 0) {
        x1_assert_prog(x1_robotAssertRobotNotNil, x1_robotSourcePath, 4428);
    }
    command = _EntryCmdQueue(pRobot->cmdQueue, RG_CMD_DASH);
    if (command != 0) {
        x1_XrgCopyVector(command->vector, direction);
    }
}

void x1_RgRobotDashContinue(RgStatus *pRobot) {
    if (pRobot == 0) {
        x1_assert_prog(x1_robotAssertRobotNotNil, x1_robotSourcePath, 4440);
    }
    _EntryCmdQueue(pRobot->cmdQueue, RG_CMD_DASH_CONTINUE);
}

void x1_RgRobotGiveDamage(RgStatus *pRobot, RgVector direction, int damageType, float damage) {
    RgCmd *command;

    if (pRobot == 0) {
        x1_assert_prog(x1_robotAssertRobotNotNil, x1_robotSourcePath, 4449);
    }
    command = _EntryCmdQueue(pRobot->cmdQueue, RG_CMD_DAMAGE);
    if (command != 0) {
        command->scratch0 = damage;
        command->scratch1 = damageType;
        x1_XrgCopyVector(command->vector, direction);
    }
}

void x1_RgRobotGiveWeakDamage(RgStatus *pRobot, RgVector direction, float damage, float threshold, float windowSeed,
                           float weakHitMotion, float weakHitPower) {
    RgCmd *command;

    if (pRobot == 0) {
        x1_assert_prog(x1_robotAssertRobotNotNil, x1_robotSourcePath, 0x117A);
    }
    command = _EntryCmdQueue(pRobot->cmdQueue, RG_CMD_WEAK_DAMAGE);
    if (command != 0) {
        command->scratch0 = damage;
        x1_XrgCopyVector(command->vector, direction);
        *(float *)&command->scratch1 = threshold;
        command->scratch2 = windowSeed;
        command->scratch3 = weakHitMotion;
        command->scratch4 = weakHitPower;
    }
}

void x1_RgRobotHitByBody(RgStatus *pRobot, RgVector direction, RgVector position, float damage, float scale) {
    RgCmd *command;

    if (pRobot == 0) {
        x1_assert_prog(x1_robotAssertRobotNotNil, x1_robotSourcePath, 0x118C);
    }
    command = _EntryCmdQueue(pRobot->cmdQueue, RG_CMD_HIT_BY_BODY);
    if (command != 0) {
        x1_XrgCopyVector(&command->scratch0, direction);
        x1_XrgCopyVector(command->vector, position);
        command->scratch4 = damage;
        command->scratch5 = scale;
    }
}

void x1_RgRobotDropWeapon(RgStatus *pRobot, unsigned int eType) {
    RgCmd *command;

    if (pRobot == 0) {
        x1_assert_prog(x1_robotAssertRobotNotNil, x1_robotSourcePath, 4508);
    }
    if (eType >= RG_EQUIP_TYPE_NUM) {
        x1_assert_prog(x1_robotAssertEquipTypeInRange, x1_robotSourcePath, 4509);
    }
    command = _EntryCmdQueue(pRobot->cmdQueue, RG_CMD_DROP_WEAPON);
    if (command != 0) {
        command->param = eType;
    }
}

void x1_RgRobotHitWeaponAttack(RgStatus *pRobot, int param) {
    RgCmd *command;

    if (pRobot == 0) {
        x1_assert_prog(x1_robotAssertRobotNotNil, x1_robotSourcePath, 4522);
    }
    command = _EntryCmdQueue(pRobot->cmdQueue, RG_CMD_HIT_WEAPON_ATTACK);
    if (command != 0) {
        command->param = param;
    }
}

void x1_RgRobotInvalidAttack(RgStatus *pRobot, RgVector direction, float scale) {
    RgCmd *command;

    if (pRobot == 0) {
        x1_assert_prog(x1_robotAssertRobotNotNil, x1_robotSourcePath, 4536);
    }
    command = _EntryCmdQueue(pRobot->cmdQueue, RG_CMD_INVALID_ATTACK);
    if (command != 0) {
        x1_XrgNormalizeVector(command->vector, direction);
        command->scratch0 = scale;
    }
}

/* Queues a hit-ground command; a nearly upward direction also marks the body grounded. */
void x1_RgRobotHitBG(RgStatus *pRobot, RgVector direction) {
    RgCmd *command;

    if (pRobot == 0) {
        x1_assert_prog(x1_robotAssertRobotNotNil, x1_robotSourcePath, 4550);
    }
    command = _EntryCmdQueue(pRobot->cmdQueue, RG_CMD_HIT_BG);
    if (command != 0) {
        x1_XrgCopyVector(command->vector, direction);
    }
    if (!(direction[1] > 0.9f)) {
        return;
    }
    _BodyOnGround(pRobot->body);
}

void x1_RgRobotNearBG(RgStatus *pRobot, RgVector direction) {
    RgCmd *command;

    if (pRobot == 0) {
        x1_assert_prog(x1_robotAssertRobotNotNil, x1_robotSourcePath, 4568);
    }
    command = _EntryCmdQueue(pRobot->cmdQueue, RG_CMD_NEAR_BG);
    if (command != 0) {
        x1_XrgCopyVector(command->vector, direction);
    }
}

extern const char x1_robotCommandNameAccelarate[];
extern const char x1_robotCommandNameAccelarateRotate[];
extern const char x1_robotCommandNameShot[];
extern const char x1_robotCommandNameTargetting[];
extern const char x1_robotCommandNameBreak[];
extern const char x1_robotCommandNameDash[];
extern const char x1_robotCommandNameDashContinue[];
extern const char x1_robotCommandNameDropWeapon[];
extern const char x1_robotCommandNameDamage[];
extern const char x1_robotCommandNameWeakDamage[];
extern const char x1_robotCommandNameHitWeaponAttack[];
extern const char x1_robotCommandNameInvalidAttack[];
extern const char x1_robotCommandNameHitBg[];
extern const char x1_robotCommandNameNearBg[];
extern const char x1_robotCommandNameHitByBody[];

static const char *s_aszCommandName[15] = {x1_robotCommandNameAccelarate,
                                           x1_robotCommandNameAccelarateRotate,
                                           x1_robotCommandNameShot,
                                           x1_robotCommandNameTargetting,
                                           x1_robotCommandNameBreak,
                                           x1_robotCommandNameDash,
                                           x1_robotCommandNameDashContinue,
                                           x1_robotCommandNameDropWeapon,
                                           x1_robotCommandNameDamage,
                                           x1_robotCommandNameWeakDamage,
                                           x1_robotCommandNameHitWeaponAttack,
                                           x1_robotCommandNameInvalidAttack,
                                           x1_robotCommandNameHitBg,
                                           x1_robotCommandNameNearBg,
                                           x1_robotCommandNameHitByBody};

static int s_anCmdLevel[15] = {1, 1, 1, 1, 1, 1, 1, 2, 3, 3, 2, 1, 1, 1, 2};

const char x1_robotCommandNameHitByBody[8] = "H_BB";

const char x1_robotCommandNameNearBg[8] = "B_NB";

const char x1_robotCommandNameHitBg[8] = "B_HB";

const char x1_robotCommandNameInvalidAttack[8] = "INVA";

const char x1_robotCommandNameHitWeaponAttack[8] = "HITW";

const char x1_robotCommandNameWeakDamage[8] = "WEAK";

const char x1_robotCommandNameDamage[8] = "DMG ";

const char x1_robotCommandNameDropWeapon[8] = "DROP";

const char x1_robotCommandNameDashContinue[8] = "DSHC";

const char x1_robotCommandNameDash[8] = "DASH";

const char x1_robotCommandNameBreak[8] = "BRK ";

const char x1_robotCommandNameTargetting[8] = "TGT ";

const char x1_robotCommandNameShot[8] = "ATK ";

const char x1_robotCommandNameAccelarateRotate[8] = "ROT ";

const char x1_robotCommandNameAccelarate[8] = "ACC ";

const char x1_robotUnknownShieldStatusFormat[40] = "unknown shield status %d";

const char x1_robotUnknownDashStatusFormat[24] = "unknown dash status %d";

const char x1_robotUnknownDashModeFormat[32] = "unknown dash mode %d";

const char x1_robotUnknownVrDashCmdModeFormat[32] = "unknown VRDASH cmd mode %d";

const char x1_robotUnknownVrDashModeFormat[24] = "unknown VR dash mode %d";

const char x1_robotCannotTransitVrDashModeFormat[40] = "cannot transit to VR dash mode %d";

const char x1_robotEmptyEquipDatabaseName[8] = "";

const char x1_robotAssertEquipPosValid[40] = "eEquipPos != RG_EQUIP_POS_INVALID";

const char x1_robotAssertJointIdValid[32] = "eJntID != RG_ACTOR_JNT_NUL";

const char x1_robotCheckPakaPakaLog[16] = "check pakapaka\n";

const char x1_robotCheckPakaPakaEndLog[24] = "check pakapaka end\n";

const char x1_robotNoLockOnLog[8] = "\?\?\?\n";

static RgRobotSpec s_inDefSpec_0;
