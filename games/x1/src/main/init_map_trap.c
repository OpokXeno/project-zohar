#include "common.h"
#include "shared.h"
#include "main/act_1.h"
#include "main/toolkit.h"
#include "main/exm_2.h"
#include "main/init_uwamono_sys.h"
#include "main/karakama_test.h"
#include "main/outer_product.h"
#include "main/sef.h"
#include "main/vibration.h"
#include "main/xgl_2.h"
#include "main/xgl_sound.h"
#include "main/game_loop_state.h"
#include "main/script.h"

/* Trap unit ids (trapId). Ids 0x7001..0x7004 are the four trap kinds that
 * index uwares_tbl/xtxres_tbl and TrapKind_t, 0x7014 starts the containers. */
#define TRAP_ID_BASE 0x7000
#define TRAP_ID_NO_EFFECT 0x7012 /* deleted when triggered, no effect or sound */
#define TRAP_ID_KIND_FIRST 0x7001
#define TRAP_ID_KIND_COUNT 4
#define TRAP_ID_CONTAINER_FIRST 0x7014
#define TRAP_ID_CONTAINER_COUNT 31
#define TRAP_KIND_BREAKABLE 4 /* TrapKind_t entry used by breakable objects */

/* MapUnitRecord.flags: what the trap does when it goes off. */
#define TRAP_FLAG_BREAKABLE 0x00200000u
#define TRAP_FLAG_ELECTRIC 0x00400000u
#define TRAP_FLAG_EXPLOSION 0x00800000u
#define TRAP_FLAG_FALL 0x01000000u
#define TRAP_FLAG_SLOT 0x02000000u
#define TRAP_FLAG_SEAL 0x04000000u

/* Actor.flags bits: the actor can be hit by a trap, was already hit, and the
 * damage kind the trap leaves on it. */
#define ACTOR_FLAG_TRAP_TARGET 0x00010000u
#define ACTOR_FLAG_TRAP_HIT 0x00800000u
#define ACTOR_FLAG_TRAP_EXPLOSION 0x01000000u
#define ACTOR_FLAG_TRAP_ELECTRIC 0x02000000u
#define ACTOR_FLAG_TRAP_FALL 0x04000000u
#define ACTOR_FLAG_TRAP_SEAL 0x08000000u

#define TRAP_SE_ELECTRIC 0x10004
#define TRAP_SE_EXPLOSION 0x10005
#define TRAP_SE_FALL 0x10003
#define TRAP_SE_SEAL 0x1000a
#define TRAP_EFFECT_BREAK 0x259 /* effect created when a breakable object breaks */
#define TRAP_END_FRAMES 5       /* frames until the wind of a fired trap stops */

typedef struct {
    unsigned int red;
    unsigned int green;
    unsigned int blue;
    unsigned int mode;
    DoublewordAlignedVector4 sphere;
} TrapCollisionRecord;

typedef struct {
    signed char windState;
    unsigned char unmodeled_01[0x0f];
    DoublewordAlignedVector4 dimensions;
    unsigned int flags;
    int effectId;
    unsigned char unmodeled_28[8];
} TrapKindEntry;

extern Actor x1_actor[ACTOR_COUNT];
extern EnemyWorkEntry x1_enepc[ENEMY_COUNT];
extern const char x1_actElectricFormat[24];
extern const char x1_actExplosionFormat[24];
extern const char x1_actFallFormat[16];
extern const char x1_actSlotFormat[16];
extern const char x1_actSealFormat[16];
extern const char x1_unitTrapDeleteFormat[0x28];
extern char x1_trapBrokenMethodName[];
extern const char x1_setTrapSizeFormat[16];
extern const char x1_trapSizeXyzFormat[16];
extern const char x1_createTrapPosFormat[0x30];

/* Defined in init_drill.c: the parameters of a Driller Game container. */
extern void x1_SetContainerParam(MapUnitRecord *unit);
extern void x1_sefDeleteEffectCf(SchedulerState *scheduler);
void x1_MAP_updateUnitTrap(MapUnitRecord *unit);
int x1_GivesEnemyDamage(MapUnitRecord *unit);

/*
 * Initializes a trap unit: takes its flags, dimensions and effect from TrapKind_t (or the
 * container and breakable paths), applies the size overrides and builds its transform.
 */
void x1_InitMapTrap(MapUnitRecord *unit) {
    static TrapKindEntry TrapKind_t[5] = {{.windState = 2,
                                           .unmodeled_01 = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
                                           .dimensions = {0.25f, 1.0f, 0.25f, 0.0f},
                                           .flags = 4194304U,
                                           .effectId = 730,
                                           .unmodeled_28 = {0, 0, 0, 0, 0, 0, 0, 0}},
                                          {.windState = 1,
                                           .unmodeled_01 = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
                                           .dimensions = {0.25f, 1.0f, 0.25f, 0.0f},
                                           .flags = 8388608U,
                                           .effectId = 731,
                                           .unmodeled_28 = {0, 0, 0, 0, 0, 0, 0, 0}},
                                          {.windState = 2,
                                           .unmodeled_01 = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
                                           .dimensions = {0.25f, 1.0f, 0.25f, 0.0f},
                                           .flags = 67108864U,
                                           .effectId = 732,
                                           .unmodeled_28 = {0, 0, 0, 0, 0, 0, 0, 0}},
                                          {.windState = 2,
                                           .unmodeled_01 = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
                                           .dimensions = {0.5f, 0.8f, 0.5f, 0.0f},
                                           .flags = 33554432U,
                                           .effectId = 733,
                                           .unmodeled_28 = {0, 0, 0, 0, 0, 0, 0, 0}},
                                          {.windState = 2,
                                           .unmodeled_01 = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
                                           .dimensions = {0.5f, 1.0f, 0.5f, 0.0f},
                                           .flags = 2097152U,
                                           .effectId = 601,
                                           .unmodeled_28 = {0, 0, 0, 0, 0, 0, 0, 0}}};

    UwamonoWork *trap = &unit->uwamono;
    int index;
    void *xtxres;
    void *uwares;

    unit->update = x1_MAP_updateUnitTrap;
    if ((u16)(unit->serial - TRAP_ID_KIND_FIRST) < TRAP_ID_KIND_COUNT) {
        index = unit->serial - TRAP_ID_KIND_FIRST;
        uwares = x1_uwares_tbl[index];
        xtxres = x1_xtxres_tbl[index];
        unit->model = uwares;
        unit->resourceStatus = xtxres;
        if (trap->shape == -1) {
            trap->shape = TrapKind_t[index].windState;
        }
        unit->flags |= TrapKind_t[index].flags;
        unit->dimensions = TrapKind_t[index].dimensions;
        trap->damageRadius = 3.0f;
        if (trap->material == -1) {
            trap->material = 0;
        }
        if (trap->effectNo == -1) {
            trap->effectNo = TrapKind_t[index].effectId;
        }
    } else if ((u16)(unit->serial - TRAP_ID_CONTAINER_FIRST) < TRAP_ID_CONTAINER_COUNT) {
        x1_SetContainerParam(unit);
    } else {
        unit->flags |= TrapKind_t[TRAP_KIND_BREAKABLE].flags;
        unit->dimensions = TrapKind_t[TRAP_KIND_BREAKABLE].dimensions;
        trap->damageRadius = 3.0f;
        /* The original read the kind tables at any kind, also at -1 and beyond the five
         * entries of TrapKind_t, where it took whatever data followed. The port reads only
         * inside the tables and leaves the value for the defaults below otherwise. */
        if (trap->kind >= 0 && trap->kind < KOWARE_KIND_COUNT) {
            if (trap->shape == -1) {
                trap->shape = x1_KowareKind_t[trap->kind].shape;
            } else {
                trap->shape = TrapKind_t[TRAP_KIND_BREAKABLE].windState;
            }
            unit->dimensions = x1_KowareKind_t[trap->kind].dimensions;
            if (trap->effectNo == -1 && trap->kind <= TRAP_KIND_BREAKABLE) {
                trap->effectNo = TrapKind_t[trap->kind].effectId;
            }
        } else if (trap->shape == -1) {
            trap->shape = TrapKind_t[TRAP_KIND_BREAKABLE].windState;
        }
        if (trap->material == -1 && trap->kind >= 0 && trap->kind < KOWARE_KIND_COUNT) {
            trap->material = x1_KowareKind_t[trap->kind].material;
        }
        if (trap->effectNo == -1) {
            trap->effectNo = TrapKind_t[TRAP_KIND_BREAKABLE].effectId;
        }
    }
    if (trap->size[0] > 0.0f) {
        unit->dimensions.x = trap->size[0] * 0.5f;
        unit->dimensions.y = trap->size[1];
        unit->dimensions.z = trap->size[2] * 0.5f;
        if (x1_printflg) {
            printf(x1_setTrapSizeFormat);
            printf(x1_trapSizeXyzFormat, trap->size[0], trap->size[1], trap->size[2]);
        }
    }
    unit->dimensions.x += trap->sizeOffset[0] * 0.5f;
    unit->dimensions.y += trap->sizeOffset[1];
    unit->dimensions.z += trap->sizeOffset[2] * 0.5f;
    if (trap->aimMask == -1) {
        trap->aimMask = 1;
    }
    if (unit->serial == TRAP_ID_BASE) {
        unit->flags |= 4;
        trap->aimMask = 0;
    }
    if (unit->serial == TRAP_ID_NO_EFFECT) {
        unit->flags |= 4;
        trap->aimMask = 0;
        trap->shape = 0;
    }
    x1_CreateUwamonoCommon(unit);
    x1_xglMatrixStackUnit();
    x1_xglMatrixStackTrans(&unit->position.x);
    x1_xglMatrixStackRotX(unit->rotation.x);
    x1_xglMatrixStackRotY(unit->rotation.y);
    x1_xglMatrixStackRotZ(unit->rotation.z);
    x1_xglMatrixStackSave(unit->matrix);
    unit->basis = unit->matrix;
    x1_SetHideObject(unit);
    if (x1_printflg) {
        printf(x1_createTrapPosFormat, unit->position.x, unit->position.y, unit->position.z,
               unit->rotation.y / 3.1415927f * 180.0f);
    }
}

/*
 * Per-frame update of a trap unit: follows its linked object, plays the trigger and break
 * sound and effect, and ends the wind after TRAP_END_FRAMES.
 */
void x1_MAP_updateUnitTrap(MapUnitRecord *unit) {
    UwamonoWork *trap = &unit->uwamono;

    if (trap->aimMask != 0) {
        x1_DrawActiveCursol(unit);
    }
    x1_UwamonoCommonFunc(unit);
    /* State 0 waits for trap->signal: 1 fires the trap, 2 breaks it. */
    switch (unit->actionSub) {
    case 0: {
        /* The trap's own effect (Effect.setCaster) shows while the trap can be aimed at. */
        if (unit->effectCf[0] != 0 && !(unit->flags & TRAP_FLAG_BREAKABLE)) {
            if (trap->aimMask & 1u) {
                unit->effectCf[0]->display = 1;
            } else {
                unit->effectCf[0]->display = 0;
            }
        }

        if (trap->signal == 1) {
            unsigned int flags;

            if (unit->serial == TRAP_ID_NO_EFFECT) {
                unit->update = 0;
                unit->serial = -1;
                x1_ClearUwamonoEffect(unit);
                return;
            }

            unit->actionSub = 3;
            flags = unit->flags;
            if (flags & TRAP_FLAG_ELECTRIC) {
                x1_xglSoundEffectNormalID(TRAP_SE_ELECTRIC, unit->slot + 1);
            } else if (flags & TRAP_FLAG_EXPLOSION) {
                x1_xglSoundEffectNormalID(TRAP_SE_EXPLOSION, unit->slot + 1);
            } else if (flags & TRAP_FLAG_FALL) {
                x1_xglSoundEffectNormalID(TRAP_SE_FALL, unit->slot + 1);
            } else if (flags & TRAP_FLAG_SLOT) {
                x1_xglSoundEffectNormalID(TRAP_SE_FALL, unit->slot + 1);
            } else if (unit->flags & TRAP_FLAG_SEAL) {
                x1_xglSoundEffectNormalID(TRAP_SE_SEAL, unit->slot + 1);
            } else if (unit->flags & TRAP_FLAG_BREAKABLE) {
                x1_UwamonoBrokenSe(unit);
            }

            if (unit->flags & TRAP_FLAG_BREAKABLE) {
                x1_Vibration_Set_Strong(0xff, 0x20, 0x1e);
            } else {
                x1_Vibration_Set_Strong(0xff, 0x20, 0x5a);
            }
            x1_sefCreateEffectCf(trap->effectNo, &unit->position, &unit->rotation);
            unit->flags |= 0x00020004;
            x1_ClearUwamonoEffect(unit);
            x1_SetUwaWind(unit);
            if (trap->methodArg != -1) {
                x1_CallMethod_I(x1_trapBrokenMethodName, trap->methodArg);
            }
        }
        if (trap->signal == 2) {
            if (unit->serial == TRAP_ID_NO_EFFECT) {
                unit->update = 0;
                unit->serial = -1;
                x1_ClearUwamonoEffect(unit);
                return;
            }
            unit->actionSub = 1;
            x1_UwamonoBrokenSe(unit);
            x1_sefCreateEffectCf(TRAP_EFFECT_BREAK, &unit->position, &unit->rotation);
            unit->flags |= 0x00020004u;
            x1_ClearUwamonoEffect(unit);
            x1_SetUwaWind(unit);
            if (trap->methodArg != -1) {
                x1_GameLoopState.event_sub_id = 0;
                x1_CallMethod_I(x1_trapBrokenMethodName, trap->methodArg);
            }
            x1_Vibration_Set_Strong(0xff, 0x20, 0x1e);
        }
        break;
    }

    /* State 3: the wind runs until the timer passes trap->frameLimit. */
    case 3: {
        unit->sequenceNo = unit->sequenceNo + 1;
        if (unit->sequenceNo >= TRAP_END_FRAMES) {
            trap->shape = 0;
            x1_EXM_ClearWindStruct();
        }
        if (unit->sequenceNo < trap->frameLimit) {
            x1_GivesEnemyDamage(unit);
        } else if (unit->sequenceNo > trap->frameLimit) {
            if (x1_printflg != 0) {
                printf(x1_unitTrapDeleteFormat, unit->serial, unit->slot);
            }
            unit->update = 0;
            unit->serial = -1;
            x1_EXM_ClearWindStruct();
        }
        break;
    }

    /* State 1: counts the timer up to TRAP_END_FRAMES, then deletes the unit. */
    case 1: {
        s16 elapsed;

        elapsed = unit->sequenceNo = unit->sequenceNo + 1;
        if (elapsed >= TRAP_END_FRAMES) {
            trap->shape = 0;
            if (x1_printflg != 0) {
                printf(x1_unitTrapDeleteFormat, unit->serial, unit->slot);
            }
            unit->update = 0;
            unit->serial = -1;
            x1_EXM_ClearWindStruct();
        }
        break;
    }
    }
}

/* Applies the trap's damage to each actor inside its radius and sets the hit and damage-kind flags. Returns 0. */
int x1_GivesEnemyDamage(MapUnitRecord *unit) {
    /* Fills collisionRecord when collision display is enabled; the record is not read later in this function. */
    TrapCollisionRecord collisionRecord;
    int actorIndex;
    Actor *target;
    UwamonoWork *trap = &unit->uwamono;

    if (unit->flags & TRAP_FLAG_BREAKABLE) {
        return 0;
    }
    if (x1_collflg) {
        collisionRecord.sphere = unit->position;
        collisionRecord.sphere.w = trap->damageRadius;
        collisionRecord.red = 255;
        collisionRecord.green = 255;
        collisionRecord.blue = 255;
        collisionRecord.mode = 128;
    }
    for (actorIndex = 0; actorIndex < ACTOR_COUNT; actorIndex++) {
        target = &x1_actor[actorIndex];
        if (target->flags & 8) {
            continue;
        }
        if (!(target->flags & ACTOR_FLAG_TRAP_TARGET)) {
            continue;
        }
        if (target->flags & ACTOR_FLAG_TRAP_HIT) {
            continue;
        }
        /* The enemy steps toward the trap (TM_Enemy_Move_Step's limit). The original
         * wrote this record for actor slots past the 16 enemy records too, over the
         * data that follows enepc. */
        if (actorIndex < ENEMY_COUNT)
            x1_enepc[actorIndex].step_limit = unit->position;
        if (!(x1_CheckDist3D(&x1_actor[actorIndex].position, &unit->position) < trap->damageRadius)) {
            continue;
        }
        target->flags |= ACTOR_FLAG_TRAP_HIT;
        if (unit->flags & TRAP_FLAG_ELECTRIC) {
            target->flags |= ACTOR_FLAG_TRAP_ELECTRIC;
            if (x1_printflg) {
                printf(x1_actElectricFormat, actorIndex);
            }
        } else if (unit->flags & TRAP_FLAG_EXPLOSION) {
            target->flags |= ACTOR_FLAG_TRAP_EXPLOSION;
            if (x1_printflg) {
                printf(x1_actExplosionFormat, actorIndex);
            }
        } else if (unit->flags & TRAP_FLAG_FALL) {
            target->flags |= ACTOR_FLAG_TRAP_FALL;
            if (x1_printflg) {
                printf(x1_actFallFormat, actorIndex);
            }
        } else if (unit->flags & TRAP_FLAG_SLOT) {
            if (x1_printflg) {
                printf(x1_actSlotFormat, actorIndex);
            }
        } else if (unit->flags & TRAP_FLAG_SEAL) {
            target->flags |= ACTOR_FLAG_TRAP_SEAL;
            if (x1_printflg) {
                printf(x1_actSealFormat, actorIndex);
            }
        }
    }
    return 0;
}

/* Defined here, not with the data above: moving it before the functions that use it changes the original code or data
 * order. */
char x1_trapBrokenMethodName[8] = "broken";

const char x1_setTrapSizeFormat[16] = "SetTrapSize\n";

const char x1_trapSizeXyzFormat[16] = "x=%f y=%f z=%f\n";

const char x1_createTrapPosFormat[48] = "Create Trap pos=x=%f, y=%f, z=%f, rotY=%f\n";

const char x1_unitTrapDeleteFormat[40] = "unit trap delete id=0x%x serial=%d\n";

const char x1_actElectricFormat[24] = "act[%d] Electric\n";

const char x1_actExplosionFormat[24] = "act[%d] Explosion\n";

const char x1_actFallFormat[16] = "act[%d] Fall\n";

const char x1_actSlotFormat[16] = "act[%d] Slot\n";

const char x1_actSealFormat[16] = "act[%d] Seal\n";
