/*
 * OV12 original TU 15: 0x00a10618..0x00a10f20 (17 functions)
 */
#include "common.h"
#include "shared.h"
#include "ov12/assert_prog.h"
#include "ov12/rg_camera.h"
#include "ov12/rg_draw.h"
#include "ov12/rg_equip_type.h"
#include "ov12/rg_geom_ball.h"
#include "ov12/rg_geom_group.h"
#include "ov12/rg_geom_point.h"
#include "ov12/rg_geom_robot.h"
#include "ov12/rg_heap.h"
#include "ov12/rg_player.h"
#include "ov12/rg_robot.h"
#include "ov12/rg_robot_control.h"
#include "ov12/rg_weapon.h"
#include "ov12/xrg_actor.h"
#include "ov12/xrg_rand_int.h"
#include "ov12/xrg_sound.h"

/* Sound set and volume the player's robot is given. */
#define RG_PLAYER_SOUND_TYPE 1
#define RG_PLAYER_SOUND_VOLUME 1.0f

/* Radius of the ball that detects what lies in the robot's advance direction. */
#define RG_PLAYER_ADVANCE_RADIUS 0.1f

/* RgRobotIsAcceptedCommand command numbers the camera actions follow. */
#define RG_PLAYER_CMD_ADVANCE 0
#define RG_PLAYER_CMD_ROLL 1
#define RG_PLAYER_CMD_ATTACK 3

/* RgRobotGetStatusFlags bits the camera actions follow. */
#define RG_PLAYER_STATUS_SEE_TARGET 1
#define RG_PLAYER_STATUS_LOCKED_ON 2
#define RG_PLAYER_STATUS_DASH 4

/*
 * Partial view of RgWeaponCreateInfo (its third member is an int id there, and
 * storing the shot geometry group pointer through it reorders the stores): the
 * player's robot, the equip side, and the geometry groups of its shots and attacks.
 */
typedef struct RgWeaponCreateInfoPlayerView {
    RgStatus *robot;
    int side;
    RgGeomGroup *shotGeoms;
    RgGeomGroup *atkGeoms;
} RgWeaponCreateInfoPlayerView;

/*
 * RgGeomGroupCreateRobot is defined void (its body ends in a tail jump), but
 * the result register still holds the geometry it created and this caller
 * passes it on, so only this caller declares the pointer return.
 */
extern RgGeomPoint *x1_RgGeomGroupCreateRobot(RgGeomGroup *pGroup, void *parent);

static void _InitRgPlayer(RgPlayer *pPlayer, RgPlayerEssence *pDat);
static void _PlayerSetFromEssence(RgPlayer *pPlayer, RgPlayerEssence *pDat);

const char x1_playerAssertDatNotNil[16] = "pDat != NIL";
const char x1_playerSourcePath[24] = "../rg_player.euc.c";
const char x1_playerAssertPlayerAndDatNotNil[32] = "pPlayer != NIL && pDat != NIL";
const char x1_playerAssertPlayerNotNil[16] = "pPlayer != NIL";

/* Resets a player essence: zero position, direction -Z, no spec, actor id -1 and no weapons. */
void x1_InitRgPlayerEssence(RgPlayerEssence *pDat) {
    int i;

    if (pDat == 0) {
        x1_assert_prog(x1_playerAssertDatNotNil, x1_playerSourcePath, 41);
    }
    x1_XrgClearVector(pDat->position);
    x1_XrgClearVector(pDat->direction);
    pDat->direction[2] = -1.0f;
    pDat->spec = 0;
    pDat->actorID = -1;
    for (i = RG_EQUIP_TYPE_NUM - 1; i >= 0; i--) {
        pDat->weaponEssence[RG_EQUIP_TYPE_NUM - 1 - i] = 0;
        pDat->spareWeaponEssence[RG_EQUIP_TYPE_NUM - 1 - i] = 0;
    }
}

/*
 * Applies the essence to the player's robot: its position and direction, a fresh null
 * control, and the main and spare weapon of each equip side.
 */
static void _PlayerSetFromEssence(RgPlayer *pPlayer, RgPlayerEssence *pDat) {
    RgWeaponCreateInfoPlayerView weaponInfo;
    void *geometry;
    RgWeaponEssence *weaponEssence;
    int side;

    if (pPlayer == 0 || pDat == 0) {
        x1_assert_prog(x1_playerAssertPlayerAndDatNotNil, x1_playerSourcePath, 64);
    }
    geometry = x1_RgRobotGetGeom(pPlayer->robot);
    x1_RgGeomPointSetPos(geometry, pDat->position);
    x1_RgGeomRobotSetDir(geometry, pDat->direction);
    if (pPlayer->control != 0) {
        x1_DisposeRgRobotControl(pPlayer->control);
        pPlayer->control = 0;
    }
    pPlayer->traceCamera = 0;
    side = 0;
    pPlayer->control = x1_CreateRgRobotControlNul(pPlayer->robot);
    do {
        weaponInfo.robot = pPlayer->robot;
        weaponInfo.shotGeoms = pPlayer->shotGeoms;
        weaponInfo.atkGeoms = pPlayer->atkGeoms;
        weaponEssence = pDat->weaponEssence[side];
        weaponInfo.side = side;
        if (weaponEssence != 0 && (side != RG_EQUIP_TYPE_BACK || x1_RgWeaponEssCastToUnArmed(weaponEssence) == 0)) {
            x1_RgRobotSetWeapon(pPlayer->robot, side,
                             x1_CreateRgWeaponFromEssence(weaponEssence, (RgWeaponCreateInfo *)&weaponInfo));
        }
        weaponEssence = pDat->spareWeaponEssence[side];
        if (weaponEssence != 0 && (side != RG_EQUIP_TYPE_BACK || x1_RgWeaponEssCastToUnArmed(weaponEssence) == 0)) {
            x1_RgRobotSetSpareWeapon(pPlayer->robot, side,
                                  x1_CreateRgWeaponFromEssence(weaponEssence, (RgWeaponCreateInfo *)&weaponInfo));
        }
        side++;
    } while (side < RG_EQUIP_TYPE_NUM);
}

/*
 * Creates the robot and its geometry groups, applies the spec, actor and sound, then
 * sets the player from the essence.
 */
static void _InitRgPlayer(RgPlayer *pPlayer, RgPlayerEssence *pDat) {
    XrgActorEssence actorEssence;
    RgStatus *pRobot;
    RgGeomGroup *bodyGeoms;
    RgGeomGroup *shotGeoms;
    RgGeomGroup *atkGeoms;
    RgGeomGroup *eyeGeoms;
    RgGeomGroup *advGeoms;
    void *advanceGeom;
    void *spec;
    void *sound;

    if (pPlayer == 0) {
        x1_assert_prog(x1_playerAssertPlayerNotNil, x1_playerSourcePath, 123);
    }
    if (pDat == 0) {
        x1_assert_prog(x1_playerAssertDatNotNil, x1_playerSourcePath, 124);
    }
    pRobot = x1_CreateRgRobot();
    pPlayer->control = 0;
    pPlayer->robot = pRobot;
    bodyGeoms = x1_CreateRgGeomGroup();
    pPlayer->bodyGeoms = bodyGeoms;
    shotGeoms = x1_CreateRgGeomGroup();
    pPlayer->shotGeoms = shotGeoms;
    atkGeoms = x1_CreateRgGeomGroup();
    pPlayer->atkGeoms = atkGeoms;
    eyeGeoms = x1_CreateRgGeomGroup();
    pPlayer->eyeGeoms = eyeGeoms;
    advGeoms = x1_CreateRgGeomGroup();
    spec = pDat->spec;
    pPlayer->advGeoms = advGeoms;
    if (spec != 0) {
        x1_RgRobotSetSpec(pPlayer->robot, spec);
    }
    x1_RgRobotSetGeom(pPlayer->robot, x1_RgGeomGroupCreateRobot(pPlayer->bodyGeoms, pPlayer->robot));
    x1_RgRobotSetEyeGeom(pPlayer->robot, &x1_RgGeomGroupCreateBall(pPlayer->eyeGeoms, pPlayer->robot)->point);
    advanceGeom = x1_RgGeomGroupCreateBall(pPlayer->advGeoms, pPlayer->robot);
    x1_RgGeomBallSetRadius(advanceGeom, RG_PLAYER_ADVANCE_RADIUS);
    x1_RgRobotSetAdvanceGeom(pPlayer->robot, advanceGeom);
    x1_InitXrgActorEssence(&actorEssence, pDat->actorID);
    x1_RgRobotSetActor(pPlayer->robot, &actorEssence);
    sound = x1_CreateXrgSound(RG_PLAYER_SOUND_TYPE, x1_RgRobotGetCharID(pPlayer->robot));
    x1_XrgSoundSetVolume(sound, RG_PLAYER_SOUND_VOLUME);
    x1_RgRobotSetSoundDriver(pPlayer->robot, sound);
    _PlayerSetFromEssence(pPlayer, pDat);
}

RgPlayer *x1_CreateRgPlayer(RgPlayerEssence *pDat) {
    RgPlayer *pPlayer;

    pPlayer = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), sizeof(RgPlayer), x1_playerSourcePath, 173);
    if (pPlayer == 0) {
        x1_assert_prog(x1_playerAssertPlayerNotNil, x1_playerSourcePath, 174);
    }
    _InitRgPlayer(pPlayer, pDat);
    return pPlayer;
}

void x1_DisposeRgPlayer(RgPlayer *pPlayer) {
    RgRobotControl *pControl;

    if (pPlayer == 0) {
        x1_assert_prog(x1_playerAssertPlayerNotNil, x1_playerSourcePath, 184);
    }
    if (pPlayer->robot != 0) {
        x1_DisposeRgRobot(pPlayer->robot);
    }
    pControl = pPlayer->control;
    pPlayer->robot = 0;
    if (pControl != 0) {
        x1_DisposeRgRobotControl(pControl);
    }
    pPlayer->control = 0;
    x1_DisposeRgGeomGroup(pPlayer->bodyGeoms);
    x1_DisposeRgGeomGroup(pPlayer->shotGeoms);
    x1_DisposeRgGeomGroup(pPlayer->atkGeoms);
    x1_DisposeRgGeomGroup(pPlayer->eyeGeoms);
    x1_DisposeRgGeomGroup(pPlayer->advGeoms);
    x1_RgHeapFree(x1_InstanceOfRgHeap(), pPlayer, x1_playerSourcePath, 200);
}

void x1_RgPlayerSetControl(RgPlayer *pPlayer, RgRobotControl *pControl) {
    if (pPlayer == 0) {
        x1_assert_prog(x1_playerAssertPlayerNotNil, x1_playerSourcePath, 211);
    }
    if (pPlayer->control != 0) {
        x1_DisposeRgRobotControl(pPlayer->control);
    }
    pPlayer->control = pControl;
}

void x1_RgPlayerSetTraceCamera(RgPlayer *pPlayer, RgCamera *pCamera) {
    void *sound;

    if (pPlayer == 0) {
        x1_assert_prog(x1_playerAssertPlayerNotNil, x1_playerSourcePath, 222);
    }
    pPlayer->traceCamera = pCamera;
    sound = x1_CreateXrgSound(RG_PLAYER_SOUND_TYPE, x1_RgRobotGetCharID(pPlayer->robot));
    x1_XrgSoundSetVolume(sound, RG_PLAYER_SOUND_VOLUME);
    x1_RgRobotSetSoundDriver(pPlayer->robot, sound);
}

void x1_RgPlayerSetLightCost(RgPlayer *pPlayer) {
    RgStatus *pRobot;
    XrgActor *pActor;

    if (pPlayer == 0) {
        x1_assert_prog(x1_playerAssertPlayerNotNil, x1_playerSourcePath, 234);
    }
    pRobot = pPlayer->robot;
    if (pRobot != 0) {
        pActor = x1_RgRobotGetActor(pRobot);
        if (pActor != 0) {
            x1_XrgActorSetLightCost(pActor);
        }
    }
}

RgStatus *x1_RgPlayerGetRobot(RgPlayer *pPlayer) {
    if (pPlayer == 0) {
        x1_assert_prog(x1_playerAssertPlayerNotNil, x1_playerSourcePath, 249);
    }
    return pPlayer->robot;
}

RgGeomGroup *x1_RgPlayerGetBodyGeoms(RgPlayer *pPlayer) {
    if (pPlayer == 0) {
        x1_assert_prog(x1_playerAssertPlayerNotNil, x1_playerSourcePath, 256);
    }
    return pPlayer->bodyGeoms;
}

RgGeomGroup *x1_RgPlayerGetShotGeoms(RgPlayer *pPlayer) {
    if (pPlayer == 0) {
        x1_assert_prog(x1_playerAssertPlayerNotNil, x1_playerSourcePath, 263);
    }
    return pPlayer->shotGeoms;
}

RgGeomGroup *x1_RgPlayerGetAtkGeoms(RgPlayer *pPlayer) {
    if (pPlayer == 0) {
        x1_assert_prog(x1_playerAssertPlayerNotNil, x1_playerSourcePath, 270);
    }
    return pPlayer->atkGeoms;
}

RgGeomGroup *x1_RgPlayerGetEyeGeoms(RgPlayer *pPlayer) {
    if (pPlayer == 0) {
        x1_assert_prog(x1_playerAssertPlayerNotNil, x1_playerSourcePath, 277);
    }
    return pPlayer->eyeGeoms;
}

RgGeomGroup *x1_RgPlayerGetAdvGeoms(RgPlayer *pPlayer) {
    if (pPlayer == 0) {
        x1_assert_prog(x1_playerAssertPlayerNotNil, x1_playerSourcePath, 284);
    }
    return pPlayer->advGeoms;
}

/*
 * Runs the robot's control job, then, while a trace camera is attached, forwards the
 * robot's accepted commands and status flags to the camera as its actions.
 */
void x1_RgPlayerControl(RgPlayer *pPlayer) {
    RgStatus *pRobot;
    RgCamera *pCamera;
    unsigned int statusFlags;

    if (pPlayer->control != 0) {
        x1_RgRobotControlJob(pPlayer->control);
    }
    pCamera = pPlayer->traceCamera;
    if (pCamera != 0) {
        pRobot = pPlayer->robot;
        statusFlags = x1_RgRobotGetStatusFlags(pRobot);
        x1_RgRobotSetRgDrawView(pRobot, x1_RgDrawStudioGetView(x1_RgCameraGetStudio(pCamera)));
        if (x1_RgRobotIsAcceptedCommand(pRobot, RG_PLAYER_CMD_ADVANCE) != 0) {
            x1_RgCameraSetActionAdvance(pCamera, 1);
        }
        if (x1_RgRobotIsAcceptedCommand(pRobot, RG_PLAYER_CMD_ROLL) != 0) {
            x1_RgCameraSetActionRoll(pCamera, 1);
        }
        if (x1_RgRobotIsAcceptedCommand(pRobot, RG_PLAYER_CMD_ATTACK) != 0) {
            x1_RgCameraSetActionAttack(pCamera, 1);
        }
        if (statusFlags & RG_PLAYER_STATUS_SEE_TARGET) {
            x1_RgCameraSetActionSeeTarget(pCamera, 1);
        }
        if (statusFlags & RG_PLAYER_STATUS_LOCKED_ON) {
            x1_RgCameraSetActionLockedOn(pCamera, 1);
        }
        if (statusFlags & RG_PLAYER_STATUS_DASH) {
            x1_RgCameraSetActionDash(pCamera, 1);
        }
    }
}

void x1_RgPlayerDisp(RgPlayer *pPlayer) {
    if (pPlayer->robot != 0) {
        x1_RgRobotDisp(pPlayer->robot);
    }
}

void x1_RgPlayerPassTime(RgPlayer *pPlayer, float deltaTime) {
    if (pPlayer->robot != 0) {
        x1_RgRobotPassTime(pPlayer->robot, deltaTime);
    }
}
