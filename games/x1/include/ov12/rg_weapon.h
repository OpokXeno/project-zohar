#ifndef INCLUDE_OV12_RG_WEAPON_H
#define INCLUDE_OV12_RG_WEAPON_H

#include "shared.h"
#include "ov12/rg_equip_type.h"
#include "ov12/rg_weapon_db.h"
#include "ov12/xrg_actor.h"
#include "ov12/xrg_sound.h"
#include "ov12/rg_bgobj.h"

/* A shot a weapon keeps attached while it lasts (src/ov12/rg_shot.c). */
typedef struct RgShot RgShot;

/* The geometry group an attack weapon's collision ball joins (src/ov12/rg_geom_group.c). */
struct RgGeomGroup;

/*
 * The creation info CreateRgWeaponFromEssence hands to the essence's create
 * method: the owning robot, the equip type the weapon is mounted on
 * (asserted against RG_EQUIP_TYPE_NUM), the weapon id and the attack
 * geometry group.
 */
struct RgWeaponCreateInfo {
    int robot; /* an RgStatus * (measured: an int-typed member is needed in the record) */
    unsigned int equipType;
    int id;         /* really the shot geometry group pointer (measured: a pointer-typed member reorders the stores in
                       _InitWeaponCommon) */
    void *atkGeoms; /* the geometry group (struct RgGeomGroup) an attack weapon joins */
};

/* What RgWeaponGetRestUnit reports the remaining ammunition in. */
#define RG_WEAPON_REST_UNIT_COUNT 0   /* "shots/capacity" */
#define RG_WEAPON_REST_UNIT_PERCENT 1 /* percent of capacity */
#define RG_WEAPON_REST_UNIT_NONE 2    /* nothing to show */

/* Functions and data used by other translation units. */
void x1_InitRgWeaponShotEssence(RgWeaponShotEssence *pEss);
void x1_InitRgWeaponAttackEssence(RgWeaponAttackEssence *pEss);
void x1_InitRgWeaponUnArmedEssence(RgWeaponUnArmedEssence *pEss);
void x1_InitRgWeaponShieldEssence(RgWeaponShieldEssence *pEss);
void x1_InitRgWeaponEnergyEssence(RgWeaponEnergyEssence *pEss);
RgWeapon *x1_CreateRgWeaponFromEssence(RgWeaponEssence *pEss, RgWeaponCreateInfo *pInfo);
void x1_DisposeRgWeapon(RgWeapon *weapon);
XrgActor *x1_DisposeRgWeaponNotActor(RgWeapon *weapon);
void x1_RgWeaponSetSound(RgWeapon *weapon, XrgSound *sound);
int x1_RgWeaponIsLockedOn(RgWeapon *weapon);
int x1_RgWeaponIsTargetting(RgWeapon *weapon);
float x1_RgWeaponGetShotNum(RgWeapon *weapon);
int x1_RgWeaponIsNotBusy(RgWeapon *weapon);
int x1_RgWeaponGetRestUnit(RgWeapon *weapon);
int x1_RgWeaponRobotShotMotion(RgWeapon *weapon, int eCharID);
XrgActor *x1_RgWeaponGetActor(RgWeapon *weapon);
RgEquip *x1_RgWeaponGetEquip(RgWeapon *weapon);
float x1_RgWeaponGetWeight(RgWeapon *weapon);
int x1_RgWeaponIsAttachedShot(RgWeapon *weapon);
int x1_RgWeaponGetControlFlag(RgWeapon *weapon);
RgWeaponEssence *x1_RgWeaponGetEss(RgWeapon *weapon);
unsigned int x1_RgWeaponGetAttachedShot(RgWeapon *weapon, RgShot **shots);
int x1_RgWeaponIsActiveLockOnSys(RgWeapon *weapon);
void x1_RgWeaponPlayMotion(RgWeapon *weapon, int motion);
void x1_RgWeaponPlayShotMotion(RgWeapon *weapon);
int x1_RgWeaponShot(RgWeapon *weapon);
void x1_RgWeaponSetup(RgWeapon *weapon);
void x1_RgWeaponSetdown(RgWeapon *weapon);
void x1_RgWeaponStopLockon(RgWeapon *weapon);
void x1_RgWeaponRestartLockon(RgWeapon *weapon);
void x1_RgWeaponDisposeLockon(RgWeapon *weapon);
void x1_RgWeaponShotStop(RgWeapon *weapon);
void x1_RgWeaponHitRobot(RgWeapon *weapon, RgStatus *robot, RgVector position);
void x1_RgWeaponHitBG(RgWeapon *weapon, RgBgObj *bgObject, RgVector position);
void x1_RgWeaponSubShotNum(RgWeapon *weapon, float delta);
void x1_RgWeaponSetFree(RgWeapon *weapon);
void x1_RgWeaponDisp(RgWeapon *weapon);
void x1_RgWeaponPassTime(RgWeapon *weapon, float dt);
RgWeaponShotEssence *x1_RgWeaponEssCastToShot(RgWeaponEssence *ess);
RgWeaponEnergyEssence *x1_RgWeaponEssCastToEnergy(RgWeaponEssence *ess);
RgWeaponAttackEssence *x1_RgWeaponEssCastToAttack(RgWeaponEssence *ess);
RgWeaponShieldEssence *x1_RgWeaponEssCastToShield(RgWeaponEssence *ess);
RgWeaponUnArmedEssence *x1_RgWeaponEssCastToUnArmed(RgWeaponEssence *ess);

#endif /* INCLUDE_OV12_RG_WEAPON_H */
