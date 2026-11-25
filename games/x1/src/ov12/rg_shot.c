/*
 * OV12 original TU 23: 0x00a15600..0x00a17c90 (63 functions)
 */
#include "common.h"
#include "shared.h"
#include "ov12/assert_prog.h"
#include "ov12/rg_char.h"
#include "ov12/rg_geom_ball.h"
#include "ov12/rg_geom_point.h"
#include "ov12/rg_particle_effect.h"
#include "ov12/rg_robot.h"
#include "ov12/rg_shot.h"
#include "ov12/xrg_rand_int.h"
#include "ov12/rg_bgobj.h"
#include "ov12/rg_error.h"
#include "ov12/rg_geom_group.h"
#include "ov12/xrg_sound.h"
#include "ov12/create_rg.h"

/* RgChar type of every shot, and the size of each kind of shot. */
#define RG_SHOT_CHAR_TYPE 3
#define RG_NORMAL_SHOT_SIZE sizeof(RgShot)
#define RG_HOMING_SHOT_SIZE sizeof(RgHomingShot)
#define RG_GRENADE_SHOT_SIZE sizeof(RgGrenadeShot)
#define RG_FIRE_SHOT_SIZE sizeof(RgFireShot)
#define RG_BEAM_SHOT_SIZE sizeof(RgBeamShot)

const char x1_shotAssertShotNotNil[16] = "pShot != NIL";

const char x1_shotSourcePath[24] = "../rg_shot.euc.c";

const char x1_shotAssertGeomNotNil[16] = "pGeom != NIL";

const char x1_shotAssertExtInfoNotNil[16] = "pExtInfo != NIL";

const char x1_shotAssertEssenceNotNil[16] = "pEssence != NIL";

const char x1_shotAssertInfoNotNil[16] = "pInfo != NIL";

const char x1_shotAssertBomNotNil[16] = "pBom != NIL";

const char x1_shotGrenadeBomModelName[8] = "tama";

const char x1_shotGrenadeHitEffectName[16] = "eff11.ptcl";

const char x1_shotAssertEssNotNil[16] = "pEss != NIL";

const char x1_shotAssertFireNotNil[16] = "pFire != NIL";

const char x1_shotAssertBeamNotNil[16] = "pBeam != NIL";

const char x1_shotAssertRobNotNil[16] = "pRob != NIL";

const char x1_shotAssertBgObjNotNil[16] = "pBgObj != NIL";

extern const char x1_shotUnknownFireStatusFormat[24];

static RgGeomBall *_CommonGetGeom(RgShot *shot);
static void _ShotCommonPassTime(RgChar *character, float deltaTime);
static void _ShotCommonHitBg(RgShot *shot, struct RgBgObj *bgObject, RgVector position);
static void _ShotCommonHitRobot(RgShot *shot, RgStatus *robot, RgVector position);
static void _InitShotCommonSub(RgShot *shot, struct RgGeomGroup *shotGroup);
static void _InitRgShotEssence(RgShotEssence *essence);
static void _HomingPassTime(RgChar *character, float deltaTime);
static void _InitHoming(RgHomingShot *shot, RgHomingShotEssence *essence, RgShotRequest *info);
static int _GrenadeEntryHistory(RgShot *shot, void *object);
static void _GrenadeBomPassTime(RgChar *character, float deltaTime);
static void _GrenadeSetBom(RgShot *shot);
static void _GrenadeHitRobot(RgShot *shot, RgStatus *robot, RgVector position);
static RgShot *_CreateGrenade(RgShotEssence *essence, RgShotRequest *info);
static void _FireKill(RgShot *shot);
static void _FirePassTime(RgChar *character, float deltaTime);
static void _InitFire(RgFireShot *fire, RgFireEssence *essence, RgShotRequest *info);
static void _InitBeam(RgBeamShot *beam, RgBeamEssence *essence, RgShotRequest *info);

/* Returns the ball geometry of a shot, asserting that the shot and its geometry exist. */
static RgGeomBall *_CommonGetGeom(RgShot *shot) {
    RgGeomBall *geom;

    if (shot == 0) {
        x1_assert_prog(x1_shotAssertShotNotNil, x1_shotSourcePath, 0x58);
    }
    geom = shot->geomTray;
    if (geom == 0) {
        x1_assert_prog(x1_shotAssertGeomNotNil, x1_shotSourcePath, 0x5A);
    }
    return geom;
}

/*
 * Asks the request's position callback for the shot position and aim point.
 * Returns 0 when there is no owner or no callback.
 */
static int _GetShotPos2(RgShotRequest *request, RgVector position, RgVector aimPoint) {
    void *posOwner;

    x1_XrgClearVector(position);
    x1_XrgClearVector(aimPoint);
    posOwner = request->posOwner;
    if (posOwner == 0) {
        return 0;
    }
    if (request->getPos == 0) {
        return 0;
    }
    return request->getPos(posOwner, position, aimPoint);
}

/*
 * Gets the shot position and a normalized direction toward its aim point.
 * Returns 0 when no position is available.
 */
static int _GetShotPosDir(RgShotRequest *request, RgVector position, RgVector direction) {
    RgVector shotPosition;
    RgVector aimPoint;

    x1_XrgClearVector(position);
    x1_XrgClearVector(direction);
    if (_GetShotPos2(request, shotPosition, aimPoint) == 0) {
        return 0;
    }
    x1_XrgCopyVector(position, shotPosition);
    x1_XrgSubVector(direction, aimPoint, shotPosition);
    x1_XrgNormalizeVector(direction, direction);
    return 1;
}

static void _ShotCommonControl(RgChar *pChar) {}

static void _ShotCommonPassTimeGeom(RgShot *shot, float deltaTime) {
    x1_RgGeomPassTime(&_CommonGetGeom(shot)->point.geom, deltaTime);
}

/*
 * Counts down the shot's life. When it runs out, the expire callback runs and the
 * no-life sound plays, or the shot is freed when it has no callback.
 */
static void _ShotCommonPassTimeLife(RgShot *shot, float deltaTime) {
    float remainingLife;

    remainingLife = shot->life;
    if (remainingLife == RG_SHOT_LIFE_INFINITE) {
        return;
    }
    remainingLife -= deltaTime;
    shot->life = remainingLife;
    if (remainingLife < 0.0f) {
        if (shot->expire != 0) {
            shot->expire(shot);
        } else {
            x1_RgCharFree(&shot->base);
            return;
        }
    } else {
        return;
    }
    x1_XrgSoundRingVol(shot->soundDriver, shot->noLifeSoundId, shot->noLifeSoundVolume);
}

/*
 * Moves the shot's effect between the geometry point's old and current positions,
 * then advances it.
 */
static void _ShotCommonPassTimeEffect(RgShot *shot, float deltaTime) {
    RgVector position;
    RgVector oldPosition;

    x1___RgGeomPointGetPos(&_CommonGetGeom(shot)->point, position, x1_shotSourcePath, 161);
    x1___RgGeomPointGetOldPos(&_CommonGetGeom(shot)->point, oldPosition, x1_shotSourcePath, 162);
    x1_RgShotEffectSetPos(shot->effect, oldPosition, position);
    x1_RgShotEffectPassTime(shot->effect, deltaTime);
}

static void _ShotCommonPassTime(RgChar *character, float deltaTime) {
    RgShot *shot = (RgShot *)character;

    _ShotCommonPassTimeGeom(shot, deltaTime);
    _ShotCommonPassTimeLife(shot, deltaTime);
    _ShotCommonPassTimeEffect(shot, deltaTime);
}

static void _ShotCommonDisp(RgChar *character) {
    RgShot *shot = (RgShot *)character;

    x1_RgShotEffectDisp(shot->effect);
}

/* Frees the shot's geometry and effect and stops its hide sound. */
static void _ShotCommonDestruct(RgChar *character) {
    RgShot *shot = (RgShot *)character;

    if (shot->geomTray != 0) {
        x1_RgGeomFree(&shot->geomTray->point.geom);
        shot->geomTray = 0;
    }
    if (shot->effect != 0) {
        x1_DisposeRgShotEffect(shot->effect);
        shot->effect = 0;
    }
    x1_XrgSoundRingStop(shot->soundDriver, shot->hideSoundId);
}

static void _ShotCommonHit(RgShot *shot, RgVector position) {
    x1_RgGeomResetStatus(&shot->geomTray->point.geom, RG_GEOM_STATUS_ACTIVE);
    x1_RgCharFree(&shot->base);
}

static int _ShotCommonIsReleased(RgShot *shot) {
    return 1;
}

const char x1_shotAssertShotGroupNotNil[24] = "pShotGroup != NIL";

/*
 * Sets the common method pointers and default values of a shot and creates its
 * geometry ball (inside shotGroup when given) and its effect.
 */
static void _InitShotCommonSub(RgShot *shot, struct RgGeomGroup *shotGroup) {
    if (shotGroup == 0) {
        x1_assert_prog(x1_shotAssertShotGroupNotNil, x1_shotSourcePath, 242);
    }
    x1_RgCharControlMethod(&shot->base, _ShotCommonControl);
    x1_RgCharDispMethod(&shot->base, _ShotCommonDisp);
    x1_RgCharDestructMethod(&shot->base, _ShotCommonDestruct);
    x1_RgCharPassTimeMethod(&shot->base, _ShotCommonPassTime);
    shot->notifyHit = _ShotCommonHit;
    shot->hitRobot = _ShotCommonHitRobot;
    shot->hitBg = _ShotCommonHitBg;
    shot->isReleased = _ShotCommonIsReleased;
    shot->expire = 0;
    shot->essence = 0;
    shot->life = 0.0f;
    shot->damage = 0.0f;
    shot->hitRobotCount = 0;
    shot->effect = x1_CreateRgShotEffect();
    if (shotGroup != 0) {
        shot->geomTray = x1_RgGeomGroupCreateBall(shotGroup, shot);
    } else {
        shot->geomTray = x1_CreateRgGeomBall(0.5f, 1.0f);
    }
    x1_RgGeomBallSetRadius(shot->geomTray, 0.5f);
    x1_RgGeomResetStatus(&shot->geomTray->point.geom, RG_GEOM_STATUS_PUSH_OUT);
    shot->soundDriver = 0;
    shot->hideSoundId = 0;
    shot->noLifeSoundVolume = RG_SHOT_SOUND_VOLUME_DEFAULT;
    shot->hitSoundId = 0;
    shot->bgHitSoundId = 0;
    shot->noLifeSoundId = 0;
    do {
        shot->hitSoundVolume = RG_SHOT_SOUND_VOLUME_DEFAULT;
        shot->bgHitSoundVolume = RG_SHOT_SOUND_VOLUME_DEFAULT;
    } while (0);
}

/*
 * Initializes the common part of a shot from its essence and request. The geometry
 * takes the request's position and a velocity along the aim direction scaled by speed.
 */
static void _InitShotCommon(RgShot *shot, RgShotEssence *essence, RgShotRequest *extInfo, float speed) {
    RgVector position;
    RgVector direction;

    if (shot == 0) {
        x1_assert_prog(x1_shotAssertShotNotNil, x1_shotSourcePath, 290);
    }
    if (extInfo == 0) {
        x1_assert_prog(x1_shotAssertExtInfoNotNil, x1_shotSourcePath, 291);
    }
    _InitShotCommonSub(shot, extInfo->shotGroup);
    shot->essence = essence;
    shot->life = essence->life;
    shot->damage = essence->damage;
    x1_RgShotEffectSetModel(shot->effect, essence->modelVariant);
    x1_RgShotEffectSetParticle(shot->effect, essence->particleFile);
    x1_RgShotEffectSetTexLine(shot->effect, essence->texLineFile);
    x1_RgShotEffectSetTexLineModelSize(shot->effect, essence->texLineWidth, essence->texLineHeight);
    x1_RgShotEffectSetTexLineModelColor(shot->effect, &essence->texLineColor);
    if (_GetShotPosDir(extInfo, position, direction) != 0) {
        x1_XrgScaleVector(direction, direction, speed);
        x1_RgGeomPointSetPos(&shot->geomTray->point, position);
        x1_RgGeomPointSetVel(&shot->geomTray->point, direction);
        return;
    }
    x1_XrgClearVector(position);
}

/* Resets the common fields of a shot essence to their defaults. */
static void _InitRgShotEssence(RgShotEssence *essence) {
    essence->life = 0.0f;
    essence->texLineWidth = 1.0f;
    essence->modelVariant[0] = '\0';
    essence->particleFile[0] = '\0';
    essence->texLineHeight = 0.2f;
    essence->texLineFile[0] = '\0';
    essence->texLineColor.b = 0x80;
    essence->texLineColor.g = 0x80;
    essence->texLineColor.r = 0x80;
    essence->texLineColor.a = 0x7f;
    essence->damage = 5.0f;
    essence->hitEffectFile[0] = '\0';
    essence->damageParticleFile[0] = '\0';
    essence->notDamLimit = 0.0f;
}

static RgShot *_CreateRgNormalShot(RgShotEssence *essence, RgShotRequest *info) {
    RgShot *shot;

    shot = (RgShot *)x1_RgCharAlloc(RG_NORMAL_SHOT_SIZE, RG_SHOT_CHAR_TYPE);
    if (shot == 0) {
        x1_assert_prog(x1_shotAssertShotNotNil, x1_shotSourcePath, 348);
    }
    _InitShotCommon(shot, essence, info, ((RgNormalShotEssence *)essence)->speed);
    return shot;
}

/* Sets up a normal shot essence with its create function and default speed. */
void x1_InitRgNormalShotEssence(RgNormalShotEssence *essence) {
    if (essence == 0) {
        x1_assert_prog(x1_shotAssertEssenceNotNil, x1_shotSourcePath, 0x164);
    }
    _InitRgShotEssence(&essence->common);
    essence->common.createFunc = _CreateRgNormalShot;
    essence->speed = 45.0f;
}

/*
 * Advances a homing shot. When its delay has run out, it turns its velocity toward
 * the target, with a random offset when the target is confused.
 */
static void _HomingPassTime(RgChar *character, float deltaTime) {
    RgHomingShot *shot = (RgHomingShot *)character;

    RgVector targetPosition;
    RgVector ownPosition;
    RgVector ownVelocity;
    RgVector aimDirection;
    RgMatrix aimBasis;
    float delay;

    if (shot == 0) {
        x1_assert_prog(x1_shotAssertShotNotNil, x1_shotSourcePath, 0x189);
    }
    _ShotCommonPassTime(&shot->common.base, deltaTime);
    delay = shot->delay - deltaTime;
    shot->delay = delay;
    if (delay < 0.0f) {
        x1___RgGeomPointGetPos(&_CommonGetGeom(&shot->common)->point, ownPosition, x1_shotSourcePath, 0x19B);
        x1_RgGeomPointGetVel(&_CommonGetGeom(&shot->common)->point, ownVelocity);
        x1___RgGeomPointGetPos(shot->target, targetPosition, x1_shotSourcePath, 0x19D);
        if (shot->randomTargeting != 0) {
            targetPosition[0] = ownPosition[0] + x1_XrgRand(-50.0f, 50.0f);
            targetPosition[1] = ownPosition[1] + x1_XrgRand(-50.0f, 50.0f);
            targetPosition[2] = ownPosition[2] + x1_XrgRand(-50.0f, 50.0f);
        }
        x1_XrgSubVector(aimDirection, targetPosition, ownPosition);
        x1_XrgCalcMatrixXtoY(aimBasis, ownVelocity, aimDirection);
        if (!(shot->cosThreshold < x1_XrgInnerVector(aimBasis, aimBasis + 4))) {
            x1_XrgRotMatrixZ(aimBasis, aimBasis, shot->turnRate * deltaTime);
            x1_XrgScaleVector(ownVelocity, aimBasis, shot->speed);
            x1_RgGeomPointSetVel(&_CommonGetGeom(&shot->common)->point, ownVelocity);
        }
    }
}

/*
 * Initializes a homing shot's turn rate, cosine threshold, delay, speed and target
 * from its essence and request.
 */
static void _InitHoming(RgHomingShot *shot, RgHomingShotEssence *essence, RgShotRequest *info) {
    float turnRate;
    float cosThreshold;
    float delay;
    float speed;
    RgGeomPoint *target;
    int randomTargeting;

    _InitShotCommon(&shot->common, &essence->common, info, essence->speed);
    x1_RgCharPassTimeMethod(&shot->common.base, _HomingPassTime);
    turnRate = essence->turnRate;
    shot->turnRate = turnRate;
    target = info->target;
    randomTargeting = info->targetConfused;
    cosThreshold = essence->cosThreshold;
    shot->randomTargeting = randomTargeting;
    shot->cosThreshold = cosThreshold;
    shot->target = target;
    delay = essence->delay;
    shot->delay = delay;
    speed = essence->speed;
    shot->speed = speed;
}

/* Allocates and initializes a homing shot. */
static RgShot *_CreateHoming(RgShotEssence *essence, RgShotRequest *info) {
    RgShot *shot;

    shot = (RgShot *)x1_RgCharAlloc(RG_HOMING_SHOT_SIZE, RG_SHOT_CHAR_TYPE);
    if (shot == 0) {
        x1_assert_prog(x1_shotAssertShotNotNil, x1_shotSourcePath, 467);
    }
    if (essence == 0) {
        x1_assert_prog(x1_shotAssertEssenceNotNil, x1_shotSourcePath, 468);
    }
    if (info == 0) {
        x1_assert_prog(x1_shotAssertInfoNotNil, x1_shotSourcePath, 469);
    }
    _InitHoming((RgHomingShot *)shot, (RgHomingShotEssence *)essence, info);
    return shot;
}

/* Sets up a homing shot essence with its create function and default values. */
void x1_InitRgHomingShotEssence(RgHomingShotEssence *essence) {
    float cosThreshold;

    if (essence == 0) {
        x1_assert_prog(x1_shotAssertEssenceNotNil, x1_shotSourcePath, 479);
    }
    _InitRgShotEssence(&essence->common);
    essence->common.createFunc = _CreateHoming;
    essence->common.life = 2.0f;
    essence->speed = 30.0f;
    essence->turnRate = XRG_QUARTER_PI;
    cosThreshold = cosf(0.19634955f);
    essence->cosThreshold = cosThreshold;
    essence->delay = 0.3f;
}

/*
 * Adds object to the grenade's hit history. Returns 1 when it was added, or 0 when
 * it is null, already recorded or the history is full.
 */
static int _GrenadeEntryHistory(RgShot *shot, void *object) {
    RgGrenadeShot *grenade;
    unsigned int i;

    grenade = (RgGrenadeShot *)shot;
    if (shot == 0) {
        x1_assert_prog(x1_shotAssertBomNotNil, x1_shotSourcePath, 522);
    }
    if (object == 0) {
        return 0;
    }
    if (grenade->historyCount >= RG_GRENADE_HISTORY_MAX) {
        return 0;
    }
    for (i = 0; i < grenade->historyCount; i++) {
        if (grenade->hitHistory[i] == object) {
            return 0;
        }
    }
    {
        unsigned int *historyCountPtr;
        unsigned int count;

        historyCountPtr = &grenade->historyCount;
        count = *historyCountPtr;
        *historyCountPtr = count + 1;
        grenade->hitHistory[count] = object;
    }
    return 1;
}

const char x1_shotAssertRobotNotNil[16] = "pRobot != NIL";

const char x1_shotDamageParticleEffectName[16] = "eff06.ptcl";

/*
 * Advances an exploded grenade: its radius grows during the first half of its
 * duration and its effect fades near the end. Once the duration has passed, it
 * sets the shot's life to zero.
 */
static void _GrenadeBomPassTime(RgChar *character, float deltaTime) {
    RgShot *shot = (RgShot *)character;

    RgGrenadeShot *grenade;
    RgGeomBall *geom;
    float twiceElapsed;
    float factor;
    float radius;
    float angle;
    float alpha;
    float fadeWindow;
    float maxTransparency;
    float halfTurn;

    grenade = (RgGrenadeShot *)shot;
    if (shot == 0) {
        x1_assert_prog(x1_shotAssertBomNotNil, x1_shotSourcePath, 542);
    }
    geom = _CommonGetGeom(shot);
    _ShotCommonPassTime(&shot->base, deltaTime);
    grenade->elapsedTime = grenade->elapsedTime + deltaTime;
    if (grenade->duration < grenade->elapsedTime) {
        x1_RgGeomResetStatus(&geom->point.geom, RG_GEOM_STATUS_ACTIVE);
        shot->life = 0.0f;
    } else {
        /* The radius reaches its maximum at half the duration. */
        twiceElapsed = grenade->elapsedTime + grenade->elapsedTime;
        if (twiceElapsed < 0.0f) {
            factor = 0.0f;
        } else if (grenade->duration < twiceElapsed) {
            factor = grenade->duration;
        } else {
            factor = twiceElapsed;
        }
        maxTransparency = 0.9f;
        fadeWindow = 0.5f;
        radius = zgs_console_div(grenade->explosionRadius * factor, grenade->duration);
        x1_RgGeomBallSetRadius(geom, radius);
        x1_RgShotEffectSetScale(shot->effect, radius * 1.5f);

        angle = grenade->spinAngle + 0.19634954f;
        halfTurn = XRG_PI;
        if (halfTurn < angle) {
            do {
                angle -= XRG_TWO_PI;
            } while (halfTurn < angle);
        }
        if (angle < -XRG_PI) {
            do {
                angle += XRG_TWO_PI;
            } while (angle < -XRG_PI);
        }
        grenade->spinAngle = angle;
        x1_RgShotEffectSetYRot(shot->effect, angle);

        /* A confused grenade is made nearly transparent; otherwise it fades out near the end. */
        if (0.0f < (float)grenade->confuseTime) {
            x1_RgShotEffectSetAddAlpha(shot->effect);
            x1_RgShotEffectSetTransparent(shot->effect, 0.1f);
            x1_XrgSoundRingVol(shot->soundDriver, shot->hitSoundId, shot->hitSoundVolume);
        } else {
            x1_RgShotEffectSetAddAlpha(shot->effect);
            if (grenade->duration < grenade->elapsedTime + fadeWindow) {
                alpha = zgs_console_div(grenade->duration - grenade->elapsedTime, fadeWindow) * maxTransparency;
                if (alpha < 0.0f) {
                    alpha = 0.0f;
                } else if (maxTransparency < alpha) {
                    alpha = maxTransparency;
                }
                x1_RgShotEffectSetTransparent(shot->effect, alpha);
            } else {
                x1_RgShotEffectSetTransparent(shot->effect, 0.9f);
            }
        }
    }
}

static void _GrenadeShotZeroLife(RgShot *shot) {
    _GrenadeSetBom(shot);
}

static void _GrenadeHomingHit(RgShot *shot, RgVector position) {
    _GrenadeSetBom(shot);
}

static void _GrenadeBomHit(RgShot *shot, RgVector position) {}

/*
 * Handles a grenade hitting a robot. A grenade with no confuse time damages the
 * robot and pushes it horizontally away; otherwise it confuses the robot.
 */
static void _GrenadeHitRobot(RgShot *shot, RgStatus *robot, RgVector position) {
    RgGrenadeShot *grenade;
    RgGeomPoint *robotGeom;
    RgVector robotPosition;
    RgVector force;

    grenade = (RgGrenadeShot *)shot;
    if (_GrenadeEntryHistory(shot, robot) == 0) {
        return;
    }
    if ((float)grenade->confuseTime <= 0.0f) {
        _ShotCommonHitRobot(shot, robot, position);
        robotGeom = x1_RgRobotGetGeom(robot);
        x1___RgGeomPointGetPos(robotGeom, robotPosition, x1_shotSourcePath, 638);
        x1___RgGeomPointGetPos(&_CommonGetGeom(shot)->point, force, x1_shotSourcePath, 639);
        x1_XrgSubVector(force, robotPosition, force);
        force[1] = 0.0f;
        x1_XrgNormalizeVector(force, force);
        x1_XrgScaleVector(force, force, 1.5e6f);
        x1_RgGeomPointAddForce(robotGeom, force);
    } else {
        if ((x1_RgRobotGetStatusFlags(robot) & 0x80) != 0) {
            return;
        }
        x1_RgRobotSetConfuse(robot, (float)grenade->confuseTime);
    }
}

static void _GrenadeHitBg(RgShot *shot, struct RgBgObj *bgObject, RgVector position) {
    if (_GrenadeEntryHistory(shot, bgObject) != 0) {
        _ShotCommonHitBg(shot, bgObject, position);
    }
}

/*
 * Switches a grenade to its bomb state: it stops moving and its geometry collapses.
 * A hit effect is created at its position when its confuse time is set, and its
 * particle emission is stopped.
 */
static void _GrenadeSetBom(RgShot *shot) {
    RgGrenadeShot *grenade;
    RgGeomBall *geomTray;
    RgVector velocity;
    RgVector position;
    float hitEffectTrigger;
    RgParticleEffect *particleEffect;

    grenade = (RgGrenadeShot *)shot;
    geomTray = shot->geomTray;
    x1_RgCharPassTimeMethod(&shot->base, _GrenadeBomPassTime);
    shot->notifyHit = _GrenadeBomHit;
    shot->life = RG_SHOT_LIFE_INFINITE;
    shot->expire = 0;
    x1_RgGeomBallSetRadius(geomTray, 0.0f);
    x1_XrgClearVector(velocity);
    x1_RgGeomPointSetVel(&geomTray->point, velocity);
    x1_RgShotEffectSetModel(shot->effect, x1_shotGrenadeBomModelName);
    hitEffectTrigger = (float)grenade->confuseTime;
    if (hitEffectTrigger > 0.0f) {
        x1___RgGeomPointGetPos(&geomTray->point, position, x1_shotSourcePath, 693);
        x1_CreateRgHitEffectPos(position, shot->essence->hitEffectFile, x1_shotGrenadeHitEffectName);
        x1_RgShotEffectSetModel(shot->effect, x1_shotGrenadeBomModelName);
    }
    particleEffect = x1_RgShotEffectGetPtclEffect(shot->effect);
    if (particleEffect != 0) {
        x1_RgParticleEffectStopShoot(particleEffect);
    }
}

/*
 * Advances a homing grenade, and switches it to the bomb state once it is within
 * its proximity distance of the target.
 */
static void _GrenadeHomingPassTime(RgChar *character, float deltaTime) {
    RgGrenadeShot *bom = (RgGrenadeShot *)character;

    RgVector targetPosition;
    RgVector diff;
    RgGeomPoint *target;

    if (bom == 0) {
        x1_assert_prog(x1_shotAssertBomNotNil, x1_shotSourcePath, 710);
    }
    _HomingPassTime(&bom->common.common.base, deltaTime);
    if (bom->proximity > 0.0f) {
        target = bom->common.target;
        if (target != 0) {
            x1___RgGeomPointGetPos(target, targetPosition, x1_shotSourcePath, 718);
            x1___RgGeomPointGetPos(&_CommonGetGeom(&bom->common.common)->point, diff, x1_shotSourcePath, 719);
            x1_XrgSubVector(diff, diff, targetPosition);
            if (x1_XrgLengthVector(diff) < bom->proximity) {
                _GrenadeSetBom(&bom->common.common);
            }
        }
    }
}

/*
 * Initializes a grenade's homing base, explosion radius, duration, proximity and
 * confuse time from its essence and request.
 */
static void _InitGrenade(RgGrenadeShot *shot, RgGrenadeEssence *essence, RgShotRequest *info) {
    _InitHoming(&shot->common, &essence->homing, info);
    x1_RgCharPassTimeMethod(&shot->common.common.base, _GrenadeHomingPassTime);
    shot->explosionRadius = essence->explosionRadius;
    shot->proximity = essence->proximity;
    shot->common.common.notifyHit = _GrenadeHomingHit;
    shot->duration = essence->duration;
    shot->elapsedTime = 0.0f;
    shot->spinAngle = 0.0f;
    shot->common.common.hitRobot = _GrenadeHitRobot;
    shot->common.common.hitBg = _GrenadeHitBg;
    shot->common.common.expire = _GrenadeShotZeroLife;
    shot->historyCount = 0;
    shot->confuseTime = (unsigned int)zgs_console_to_uint(essence->confuseTime);
}

/* Allocates and initializes a grenade shot. */
static RgShot *_CreateGrenade(RgShotEssence *essence, RgShotRequest *info) {
    RgShot *bom;

    bom = (RgShot *)x1_RgCharAlloc(RG_GRENADE_SHOT_SIZE, RG_SHOT_CHAR_TYPE);
    if (bom == 0) {
        x1_assert_prog(x1_shotAssertBomNotNil, x1_shotSourcePath, 769);
    }
    if (essence == 0) {
        x1_assert_prog(x1_shotAssertEssNotNil, x1_shotSourcePath, 770);
    }
    if (info == 0) {
        x1_assert_prog(x1_shotAssertInfoNotNil, x1_shotSourcePath, 771);
    }
    _InitGrenade((RgGrenadeShot *)bom, (RgGrenadeEssence *)essence, info);
    return bom;
}

/* Sets up a grenade essence on top of the homing defaults. */
void x1_InitRgGrenadeEssence(RgGrenadeEssence *essence) {
    x1_InitRgHomingShotEssence(&essence->homing);
    essence->homing.common.createFunc = _CreateGrenade;
    essence->explosionRadius = 10.0f;
    essence->duration = 1.0f;
    essence->proximity = 0.0f;
    essence->confuseTime = 0.0f;
}

/* Starts a fire shot fading. With quickFade the fade time is zero, otherwise one second. */
static void _FireKill(RgShot *shot) {
    RgFireShot *fire;

    if (shot == 0) {
        x1_assert_prog(x1_shotAssertFireNotNil, x1_shotSourcePath, 813);
    }
    fire = (RgFireShot *)shot;
    fire->status = RG_FIRE_STATUS_FADE;
    if (fire->quickFade != 0) {
        fire->fadeTime = 0.0f;
    } else {
        fire->fadeTime = 1.0f;
    }
    x1_RgShotEffectStopAlive(shot->effect, fire->fadeTime);
}

/*
 * Advances a fire shot through its start, burn and fade states, updating its origin
 * and tip. An unknown status raises an error.
 */
static void _FirePassTime(RgChar *character, float deltaTime) {
    RgShot *shot = (RgShot *)character;

    RgFireShot *fire;
    RgGeomBall *geom;
    RgVector position;
    RgVector direction;
    unsigned int status;
    float *originPos;
    float *tipPos;

    fire = (RgFireShot *)shot;
    if (shot == 0) {
        x1_assert_prog(x1_shotAssertFireNotNil, x1_shotSourcePath, 831);
    }
    geom = _CommonGetGeom(shot);
    _ShotCommonPassTimeGeom(shot, deltaTime);
    _ShotCommonPassTimeLife(shot, deltaTime);
    status = fire->status;
    /* Start, burn and fade states; the default case reports an unknown status. */
    switch (status) {
    default:
        x1_RgError(x1_shotUnknownFireStatusFormat, x1_shotSourcePath, 876, status);
        originPos = fire->origin;
        tipPos = fire->tipPosition;
        break;
    case RG_FIRE_STATUS_START:
        x1_RgGeomSetStatus(&geom->point.geom, RG_GEOM_STATUS_ACTIVE);
        fire->status = RG_FIRE_STATUS_BURN;
        /* fall through */
    case RG_FIRE_STATUS_BURN:
        shot->damage = fire->damageRate * deltaTime;
        if (_GetShotPosDir(&fire->request, position, direction) != 0) {
            originPos = fire->origin;
            x1_XrgCopyVector(originPos, position);
            x1_XrgNormalizeVector(direction, direction);
            x1_XrgScaleVector(direction, direction, fire->speed);
            tipPos = fire->tipPosition;
            x1_XrgAddVector(tipPos, position, direction);
        } else {
            _FireKill(shot);
        }
        originPos = fire->origin;
        tipPos = fire->tipPosition;
        fire->remainingTime = fire->remainingTime - deltaTime;
        if (fire->remainingTime < 0.0f) {
            _FireKill(shot);
        }
        break;
    case RG_FIRE_STATUS_FADE:
        x1_RgGeomResetStatus(&geom->point.geom, RG_GEOM_STATUS_ACTIVE);
        fire->fadeTime = fire->fadeTime - deltaTime;
        if (fire->fadeTime < 0.0f) {
            x1_RgCharFree(&shot->base);
            originPos = fire->origin;
            tipPos = fire->tipPosition;
        } else {
            originPos = fire->origin;
            tipPos = fire->tipPosition;
        }
        break;
    }
    /* The geometry and effect follow the origin and tip chosen by the state. */
    x1_RgGeomPointSetPos(&geom->point, originPos);
    x1_RgGeomPointMovePos(&geom->point, tipPos);
    x1_RgShotEffectSetPos(shot->effect, originPos, tipPos);
    x1_RgShotEffectPassTime(shot->effect, deltaTime);
}

/* Returns nonzero once a fire shot has reached its fade state. */
static int _FireIsReleased(RgShot *shot) {
    RgFireShot *fire;

    if (shot == 0) {
        x1_assert_prog(x1_shotAssertFireNotNil, x1_shotSourcePath, 896);
    }
    fire = (RgFireShot *)shot;
    return (unsigned int)fire->status >= RG_FIRE_STATUS_FADE;
}

/* Starts a fire shot fading early, unless it is already fading. */
static void _FireRelease(RgShot *shot) {
    if (shot == 0) {
        x1_assert_prog(x1_shotAssertFireNotNil, x1_shotSourcePath, 0x38D);
    }
    if (((RgFireShot *)shot)->status != RG_FIRE_STATUS_FADE) {
        _FireKill(shot);
    }
}

static void _FireHit(RgShot *shot, RgVector position) {}

/* Damages a robot on hit. A shot that hits only once skips robots it has already hit. */
static void _FireHitRobot(RgShot *shot, RgStatus *robot, RgVector position) {
    RgFireShot *fire = (RgFireShot *)shot;

    if (fire->onceHit == 0 || fire->alreadyHitRobot == 0) {
        _ShotCommonHitRobot(shot, robot, position);
    }
    fire->alreadyHitRobot = 1;
}

/*
 * Initializes a fire shot's origin, tip, timing, speed and damage from its essence
 * and request.
 */
static void _InitFire(RgFireShot *fire, RgFireEssence *essence, RgShotRequest *info) {
    RgShot *shot;

    shot = &fire->common;
    _InitShotCommon(shot, &essence->common, info, 0.0f);
    shot->notifyHit = _FireHit;
    shot->isReleased = _FireIsReleased;
    shot->release = _FireRelease;
    shot->hitRobot = _FireHitRobot;
    x1_RgGeomBallSetRadius(shot->geomTray, 1.0f);
    x1_RgShotEffectSetParticleShootReverse(shot->effect);
    x1_XrgClearVector(fire->origin);
    x1_XrgClearVector(fire->tipPosition);
    fire->status = RG_FIRE_STATUS_START;
    fire->speed = essence->length;
    fire->remainingTime = essence->attachTime;
    fire->damageRate = shot->damage;
    fire->quickFade = essence->immDead;
    fire->onceHit = essence->onceHit;
    fire->alreadyHitRobot = 0;
    shot->damage = 0.0f;
    shot->life = RG_SHOT_LIFE_INFINITE;
    x1_RgCharPassTimeMethod(&shot->base, _FirePassTime);
    fire->request.posOwner = info->posOwner;
    fire->request.getPos = info->getPos;
    fire->request.target = info->target;
    fire->request.shotGroup = info->shotGroup;
}

/* Allocates and initializes a fire shot. */
static RgShot *_CreateFire(RgShotEssence *essence, RgShotRequest *info) {
    RgShot *fire;

    fire = (RgShot *)x1_RgCharAlloc(RG_FIRE_SHOT_SIZE, RG_SHOT_CHAR_TYPE);
    if (essence == 0) {
        x1_assert_prog(x1_shotAssertEssNotNil, x1_shotSourcePath, 0x3D3);
    }
    if (info == 0) {
        x1_assert_prog(x1_shotAssertInfoNotNil, x1_shotSourcePath, 0x3D4);
    }
    _InitFire((RgFireShot *)fire, (RgFireEssence *)essence, info);
    return fire;
}

/* Sets up a fire shot essence with its create function and default timing. */
void x1_InitRgFireEssence(RgFireEssence *essence) {
    if (essence == 0) {
        x1_assert_prog(x1_shotAssertEssNotNil, x1_shotSourcePath, 990);
    }
    _InitRgShotEssence(&essence->common);
    essence->common.createFunc = _CreateFire;
    essence->common.life = RG_SHOT_LIFE_INFINITE;
    essence->length = 20.0f;
    essence->attachTime = 2.0f;
    essence->immDead = 0;
}

/*
 * Advances a beam shot: it updates its damage, extends its length along the aim while
 * alive, and draws its geometry from origin to tip. A hit shortens the beam, and the
 * beam is freed once its length runs out.
 */
static void _BeamPassTime(RgChar *character, float deltaTime) {
    RgBeamShot *beam = (RgBeamShot *)character;

    RgVector movement;
    RgVector position;
    RgVector direction;
    RgGeomBall *geom;
    float damage;
    float remainingLifetime;
    float moveAmount;
    float travelled;
    float collapsedLength;

    if (beam == 0) {
        x1_assert_prog(x1_shotAssertBeamNotNil, x1_shotSourcePath, 1034);
    }
    _ShotCommonPassTime(&beam->common.base, deltaTime);
    damage = beam->damageRate * deltaTime;
    remainingLifetime = beam->lifetime - deltaTime;
    moveAmount = beam->speed * deltaTime;
    beam->lifetime = remainingLifetime;
    beam->common.damage = damage;
    if (remainingLifetime > 0.0f) {
        if (_GetShotPosDir(&beam->request, position, direction) != 0) {
            x1_XrgCopyVector(beam->origin, position);
            x1_XrgCopyVector(beam->direction, direction);
            travelled = beam->length + moveAmount;
            beam->length = travelled;
        } else {
            beam->lifetime = 0.0f;
        }
    }
    if (beam->lifetime <= 0.0f) {
        x1_XrgScaleVector(movement, beam->direction, moveAmount);
        x1_XrgAddVector(beam->origin, beam->origin, movement);
    }
    if (beam->hit != 0) {
        beam->hit = 0;
        collapsedLength = beam->length - moveAmount;
        beam->length = collapsedLength;
        if (collapsedLength <= 0.0f) {
            x1_RgCharFree(&beam->common.base);
            return;
        }
    }
    geom = _CommonGetGeom(&beam->common);
    x1_XrgScaleVector(movement, beam->direction, beam->length);
    x1_XrgAddVector(position, beam->origin, movement);
    x1_RgGeomPointSetPos(&geom->point, beam->origin);
    x1_RgGeomPointMovePos(&geom->point, position);
    x1_RgShotEffectSetPos(beam->common.effect, beam->origin, position);
}

static int _BeamIsReleased(RgShot *shot) {
    if (shot == 0) {
        x1_assert_prog(x1_shotAssertBeamNotNil, x1_shotSourcePath, 0x44B);
    }
    return ((RgBeamShot *)shot)->lifetime <= 0.0f;
}

/* Ends a beam's lifetime when it hits something and marks it as hit. */
static void _BeamHit(RgShot *shot, RgVector position) {
    RgBeamShot *beam;

    if (shot == 0) {
        x1_assert_prog(x1_shotAssertBeamNotNil, x1_shotSourcePath, 0x454);
    }
    beam = (RgBeamShot *)shot;
    beam->lifetime = 0.0f;
    beam->hit = 1;
}

static void _BeamRelease(RgShot *shot) {
    ((RgBeamShot *)shot)->lifetime = -0.5f;
}

/*
 * Initializes a beam shot's origin, direction, length, lifetime and damage from its
 * essence and request.
 */
static void _InitBeam(RgBeamShot *beam, RgBeamEssence *essence, RgShotRequest *info) {
    RgShot *shot;
    RgVector origin;
    RgVector direction;
    float damageRate;
    float lifetime;

    shot = &beam->common;
    _InitShotCommon(shot, &essence->common, info, essence->speed);
    shot->notifyHit = _BeamHit;
    shot->isReleased = _BeamIsReleased;
    shot->release = _BeamRelease;
    x1_RgGeomBallSetRadius(shot->geomTray, 1.0f);
    x1_XrgCopyVector(beam->origin, origin);
    x1_XrgCopyVector(beam->direction, direction);
    beam->speed = essence->speed;
    beam->length = 0.0f;
    damageRate = shot->damage;
    lifetime = essence->attachTime;
    beam->hit = 0;
    beam->damageRate = damageRate;
    beam->lifetime = lifetime;
    shot->damage = 0.0f;
    x1_RgCharPassTimeMethod(&shot->base, _BeamPassTime);
    beam->request.posOwner = info->posOwner;
    beam->request.getPos = info->getPos;
    beam->request.target = info->target;
    beam->request.shotGroup = info->shotGroup;
}

/* Allocates and initializes a beam shot. */
static RgShot *_CreateBeam(RgShotEssence *essence, RgShotRequest *info) {
    RgShot *beam;

    beam = (RgShot *)x1_RgCharAlloc(RG_BEAM_SHOT_SIZE, RG_SHOT_CHAR_TYPE);
    if (essence == 0)
        x1_assert_prog(x1_shotAssertEssNotNil, x1_shotSourcePath, 1166);
    if (info == 0)
        x1_assert_prog(x1_shotAssertInfoNotNil, x1_shotSourcePath, 1167);
    _InitBeam((RgBeamShot *)beam, (RgBeamEssence *)essence, info);
    return beam;
}

/* Sets up a beam shot essence with its create function and default speed. */
void x1_InitRgBeamEssence(RgBeamEssence *essence) {
    if (essence == 0) {
        x1_assert_prog(x1_shotAssertEssenceNotNil, x1_shotSourcePath, 1177);
    }
    _InitRgShotEssence(&essence->common);
    essence->common.createFunc = _CreateBeam;
    essence->common.life = 99.0f;
    essence->speed = 40.0f;
    essence->attachTime = 2.0f;
}

/* Creates a shot through the create function stored in its essence. */
RgShot *x1_CreateRgShotFromEssence(RgShotEssence *essence, RgShotRequest *info) {
    if (essence == 0) {
        x1_assert_prog(x1_shotAssertEssNotNil, x1_shotSourcePath, 0x4AB);
    }
    return essence->createFunc(essence, info);
}

void x1_RgShotSetSoundDriver(RgShot *shot, XrgSound *driver) {
    if (shot == 0)
        x1_assert_prog(x1_shotAssertShotNotNil, x1_shotSourcePath, 1206);
    shot->soundDriver = driver;
}

void x1_RgShotSetHitSound(RgShot *shot, int soundId, int volume) {
    if (shot == 0)
        x1_assert_prog(x1_shotAssertShotNotNil, x1_shotSourcePath, 1214);
    shot->hitSoundId = soundId;
    shot->hitSoundVolume = volume;
}

void x1_RgShotSetBgHitSound(RgShot *shot, int soundId, int volume) {
    if (shot == 0)
        x1_assert_prog(x1_shotAssertShotNotNil, x1_shotSourcePath, 1223);
    shot->bgHitSoundId = soundId;
    shot->bgHitSoundVolume = volume;
}

void x1_RgShotSetNoLifeSound(RgShot *shot, int soundId, int volume) {
    if (shot == 0)
        x1_assert_prog(x1_shotAssertShotNotNil, x1_shotSourcePath, 1232);
    shot->noLifeSoundId = soundId;
    shot->noLifeSoundVolume = volume;
}

void x1_RgShotSetHideSound(RgShot *shot, int soundId) {
    if (shot == 0)
        x1_assert_prog(x1_shotAssertShotNotNil, x1_shotSourcePath, 1241);
    shot->hideSoundId = soundId;
}

float x1_RgShotGetDamage(RgShot *shot) {
    if (shot == 0)
        x1_assert_prog(x1_shotAssertShotNotNil, x1_shotSourcePath, 1252);
    return shot->damage;
}

/*
 * Returns nonzero when the shot is released. A shot without a release check counts as
 * released.
 */
int x1_RgShotIsReleased(RgShot *shot) {
    if (shot == 0) {
        x1_assert_prog(x1_shotAssertShotNotNil, x1_shotSourcePath, 1260);
    }
    if (shot->isReleased != 0) {
        return shot->isReleased(shot);
    }
    return 1;
}

int x1_RgShotGetHitRobNum(RgShot *shot) {
    if (shot == 0)
        x1_assert_prog(x1_shotAssertShotNotNil, x1_shotSourcePath, 1271);
    return shot->hitRobotCount;
}

void x1_RgShotRelease(RgShot *shot) {
    if (shot == 0)
        x1_assert_prog(x1_shotAssertShotNotNil, x1_shotSourcePath, 1283);
    if (shot->release != 0)
        shot->release(shot);
}

/* Counts a hit on a robot, then runs the shot's robot-hit and notify callbacks. */
void x1_RgShotHitRobot(RgShot *shot, RgStatus *robot, RgVector position) {
    if (shot == 0)
        x1_assert_prog(x1_shotAssertShotNotNil, x1_shotSourcePath, 1292);
    if (robot == 0)
        x1_assert_prog(x1_shotAssertRobNotNil, x1_shotSourcePath, 1293);
    shot->hitRobotCount++;
    if (shot->hitRobot != 0)
        shot->hitRobot(shot, robot, position);
    if (shot->notifyHit != 0)
        shot->notifyHit(shot, position);
}

/* Reports a hit on a background object to the shot's background-hit and notify callbacks. */
void x1_RgShotHitBg(RgShot *shot, struct RgBgObj *bgObject, RgVector position) {
    if (shot == 0)
        x1_assert_prog(x1_shotAssertShotNotNil, x1_shotSourcePath, 1306);
    if (bgObject == 0)
        x1_assert_prog(x1_shotAssertBgObjNotNil, x1_shotSourcePath, 1307);
    if (shot->hitBg != 0)
        shot->hitBg(shot, bgObject, position);
    if (shot->notifyHit != 0)
        shot->notifyHit(shot, position);
}

/*
 * Applies the shot's damage to a robot, or the invalid-attack reaction when the robot
 * rejects the direction, and creates the hit effect.
 */
static void _ShotCommonHitRobot(RgShot *shot, RgStatus *robot, RgVector position) {
    RgVector direction;
    RgVector robotPosition;

    if (shot == 0)
        x1_assert_prog(x1_shotAssertShotNotNil, x1_shotSourcePath, 1324);
    if (robot == 0)
        x1_assert_prog(x1_shotAssertRobotNotNil, x1_shotSourcePath, 1325);
    x1___RgGeomPointGetOldPos(&_CommonGetGeom(shot)->point, direction, x1_shotSourcePath, 1328);
    x1___RgGeomPointGetPos(x1_RgRobotGetGeom(robot), robotPosition, x1_shotSourcePath, 1329);
    x1_XrgSubVector(direction, direction, robotPosition);
    if (x1_RgRobotIsInvalidAttack(robot, direction) == 0) {
        if (shot->essence != 0 && 0.0f < shot->essence->notDamLimit) {
            x1_RgRobotGiveWeakDamage(robot, direction, shot->damage, shot->essence->notDamLimit, shot->essence->notDamTime,
                                  shot->essence->slowTime, shot->essence->slowRate);
        } else {
            x1_RgRobotGiveDamage(robot, direction, 1, shot->damage);
        }
        x1_XrgSoundRingVol(shot->soundDriver, shot->hitSoundId, shot->hitSoundVolume);
        x1_CreateRgHitEffectPosDir(position, direction, shot->essence->damageParticleFile, x1_shotDamageParticleEffectName);
    } else {
        x1_CreateRgHitEffectPosDir(position, direction, shot->essence->hitEffectFile, x1_shotGrenadeHitEffectName);
        x1_RgRobotInvalidAttack(robot, direction, shot->damage);
    }
}

/* Breaks a background object by the shot's damage, then plays its hit sound and effect. */
static void _ShotCommonHitBg(RgShot *shot, struct RgBgObj *bgObject, RgVector position) {
    if (shot == 0)
        x1_assert_prog(x1_shotAssertShotNotNil, x1_shotSourcePath, 1365);
    if (bgObject == 0)
        x1_assert_prog(x1_shotAssertBgObjNotNil, x1_shotSourcePath, 1366);
    if (x1_RgBgObjTryToBreak(bgObject, shot->damage) != 0)
        x1_XrgSoundRingVol(shot->soundDriver, shot->bgHitSoundId, shot->bgHitSoundVolume);
    x1_CreateRgHitEffectPos(position, shot->essence->hitEffectFile, x1_shotGrenadeHitEffectName);
}

const char x1_shotUnknownFireStatusFormat[24] = "unknown fire status %d";
