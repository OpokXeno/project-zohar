#ifndef INCLUDE_OV12_RG_ROBOT_H
#define INCLUDE_OV12_RG_ROBOT_H

#include "shared.h"

#include "ov12/rg_draw.h"
#include "ov12/rg_robot_spec.h"
#include "ov12/xrg_actor.h"
#include "ov12/xrg_sound.h"

struct RgWeapon;

/* Functions and data used by other translation units. */
RgStatus *x1_CreateRgRobot(void);
void x1_DisposeRgRobot(RgStatus *pRobot);
void x1_RgRobotPassTime(RgStatus *pRobot, float deltaTime);
void x1_RgRobotDisp(RgStatus *pRobot);
void x1_RgRobotSetSpec(RgStatus *pRobot, RgRobotSpec *spec);
void x1_RgRobotSetGeom(RgStatus *pRobot, RgGeomPoint *geometry);
void x1_RgRobotSetEyeGeom(RgStatus *pRobot, RgGeomPoint *eyeGeometry);
void x1_RgRobotSetAdvanceGeom(RgStatus *pRobot, RgGeomPoint *advanceGeometry);
void x1_RgRobotSetSoundDriver(RgStatus *pRobot, XrgSound *sound);
void x1_RgRobotSetActor(RgStatus *pRobot, XrgActorEssence *x1_actor);
void x1_RgRobotSetTarget(RgStatus *pRobot, RgGeomPoint *target);
void x1_RgRobotSetRgDrawView(RgStatus *pRobot, RgDrawView *view);
void x1_RgRobotSetMotSmooth(RgStatus *pRobot, int motSmooth);
void x1_RgRobotSetConfuse(RgStatus *pRobot, float confuse);

void x1_RgRobotSetWeapon(RgStatus *pRobot, int eSide, struct RgWeapon *weapon);

void x1_RgRobotSetSpareWeapon(RgStatus *pRobot, int eSide, struct RgWeapon *weapon);

RgGeomPoint *x1_RgRobotGetGeom(RgStatus *pRobot);
struct RgWeapon *x1_RgRobotGetWeapon(RgStatus *pRobot, unsigned int eSide);
RgGeomPoint *x1_RgRobotGetTarget(RgStatus *pRobot);
int x1_RgRobotIsDead(RgStatus *pRobot);
float x1_RgRobotGetLife(RgStatus *pRobot);
float x1_RgRobotGetLifeMax(RgStatus *pRobot);
XrgActor *x1_RgRobotGetActor(RgStatus *pRobot);
int x1_RgRobotGetCharID(RgStatus *pRobot);
int x1_RgRobotIsInvalidAttack(RgStatus *pRobot, RgVector direction);
float x1_RgRobotGetDashTime(RgStatus *pRobot);
RgRobotSpec *x1_RgRobotGetSpec(RgStatus *pRobot);
int x1_RgRobotIsConfused(RgStatus *pRobot);
int x1_RgRobotIsAcceptedCommand(RgStatus *pRobot, int command);
unsigned int x1_RgRobotGetStatusFlags(RgStatus *pRobot);
void x1_RgRobotAccelarate(RgStatus *pRobot, RgVector velocity);
void x1_RgRobotAccelarateRotate(RgStatus *pRobot, float rotate);
void x1_RgRobotShot(RgStatus *pRobot, unsigned int eType);
void x1_RgRobotTargetting(RgStatus *pRobot);
void x1_RgRobotBreak(RgStatus *pRobot);
void x1_RgRobotDash(RgStatus *pRobot, RgVector direction);
void x1_RgRobotDashContinue(RgStatus *pRobot);
void x1_RgRobotGiveDamage(RgStatus *pRobot, RgVector direction, int damageType, float damage);
void x1_RgRobotGiveWeakDamage(RgStatus *pRobot, RgVector direction, float damage, float threshold, float windowSeed,
                           float weakHitMotion, float weakHitPower);
void x1_RgRobotHitByBody(RgStatus *pRobot, RgVector direction, RgVector position, float damage, float scale);
void x1_RgRobotDropWeapon(RgStatus *pRobot, unsigned int eType);
void x1_RgRobotHitWeaponAttack(RgStatus *pRobot, struct RgWeapon *weapon);
void x1_RgRobotInvalidAttack(RgStatus *pRobot, RgVector direction, float scale);
void x1_RgRobotHitBG(RgStatus *pRobot, RgVector direction);
void x1_RgRobotNearBG(RgStatus *pRobot, RgVector direction);

#endif /* INCLUDE_OV12_RG_ROBOT_H */
