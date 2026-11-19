#include "common.h"
#include "shared.h"
#include "main/init_drill.h"
#include "main/act_1.h"
#include "main/act_2.h"
#include "main/enemy_1.h"
#include "main/exm_2.h"
#include "main/game_loop_state.h"
#include "main/init_uwamono_sys.h"
#include "main/nml_model_set.h"
#include "main/outer_product.h"
#include "main/script.h"
#include "main/sef.h"
#include "main/vibration.h"
#include "main/xgl_2.h"
#include "main/xgl_flags.h"
#include "main/xgl_font.h"
#include "main/xgl_pad.h"
#include "main/xgl_sound.h"
#include "main/xgl_studio.h"
#include "x1_text.h"

/* The travel members of the studio camera are named in the camera code's own view of the
 * record (src/main/xgl_camera.h), which xgl_camera.c reads the studio cameras through. */
typedef struct XglCamera XglCamera;
typedef struct XglCameraScreen XglCameraScreen;
#include "xgl_camera.h"

#define DRILL_ACTOR_COUNT 64
#define DRILL_ACTOR_HIDDEN 0x8 /* Actor.flags: inactive, skipped by hit checks */

/* Map unit flag set on the U-kun ball containers when they are placed. */
#define DRILL_UNIT_CONTAINER 0x200000

/* Container unit ids: 20 consecutive ids, in three groups that react to a hit with a different effect. */
#define DRILL_CONTAINER_FIRST 0x7014
#define DRILL_CONTAINER_COUNT 0x14
#define DRILL_CONTAINER_COUNT_UNSIGNED 20U
#define DRILL_CONTAINER_GROUP0_COUNT 4      /* 0x7014..0x7017, effect 1752 */
#define DRILL_CONTAINER_GROUP1_FIRST 0x7018 /* 12 ids, effect 1753 */
#define DRILL_CONTAINER_GROUP1_COUNT 12
#define DRILL_CONTAINER_GROUP2_FIRST 0x7024 /* 4 ids, effect 1754 */
#define DRILL_CONTAINER_GROUP2_COUNT 4
#define DRILL_RARE_CONTAINER_FIRST 0x701C /* 4 containers that may hold a rare item */
#define DRILL_RARE_CONTAINER_COUNT 4
#define DRILL_PLACE_TRIES 255
/* The item units of a container, and an item symbol that a script placed (unit id 0x7009). */
#define DRILL_ITEM_UNIT_ID UWAMONO_ID_SPECIAL_FIRST
#define DRILL_ITEM_SYMBOL_UNIT_ID 0x7009

/* Item ids 501..540 are the U-kun ball items, 541..545 the rare ones. */
#define DRILL_ITEM_FIRST 501
#define DRILL_RARE_ITEM_FIRST 0x21D
#define DRILL_RARE_ITEM_COUNT 5
#define DRILL_ITEM_RESET_COUNT 50
/* Event flag of an item: DRILL_ITEM_FLAG_BASE + item id. */
#define DRILL_ITEM_FLAG_BASE 0x79ec7
#define DRILL_RARE_ITEM_FLAG_FIRST (DRILL_ITEM_FLAG_BASE + DRILL_RARE_ITEM_FIRST)

/* DrillWork.flags */
enum {
    DRILL_FLAG_TIMER_SHOWN = 0x1,        /* the timer is displayed */
    DRILL_FLAG_COUNT_UP = 0x2,           /* elapsed time instead of time remaining */
    DRILL_FLAG_RARE_PLACED_FIRST = 0x10, /* one bit per rare item already placed (5 bits) */
    DRILL_FLAG_RARE_PLACED_MASK = 0x1F0
};
#define DRILL_FLAG_TIME_OVER 0x80000000

/* GameLoopState.flags while the drill minigame runs (GAME_FLAG_ACTOR_LOOK_AT and
 * GAME_FLAG_RADAR of game.c). */
enum { DRILL_GAME_RUNNING = 0x10000, DRILL_GAME_ENDED = 0x80000 };

/* The drill's phase, MapUnitRecord.actionSub. */
enum {
    DRILL_PHASE_POWER_OFF = 0,
    DRILL_PHASE_STANDBY = 1,
    DRILL_PHASE_Z_MOVE = 2,
    DRILL_PHASE_Z_STOP = 3,
    DRILL_PHASE_X_MOVE = 4,
    DRILL_PHASE_CRASH = 5,
    DRILL_PHASE_RETURN = 6
};

/* DrillWork.command */
enum { DRILL_COMMAND_END = 1, DRILL_COMMAND_STOP = 2 };

/* Sound effects, started when the matching phase begins. */
enum {
    DRILL_SE_Z_MOVE = 0x30096,
    DRILL_SE_Z_STOP = 0x30097,
    DRILL_SE_X_MOVE = 0x30098,
    DRILL_SE_CRASH = 0x30099,
    DRILL_SE_ENEMY_HIT = 0x10003
};

/* Studio camera states the drill sets: 0 leaves the camera to the drill, 4 gives it back. */
#define DRILL_CAMERA_STATE_DRILL 0
#define DRILL_CAMERA_STATE_RELEASE 4

/* Rest position of the drill and the limits of its two sweeps. */
#define DRILL_HOME_X (-2.9f)
#define DRILL_HOME_Y 4.5f
#define DRILL_HOME_Z (-12.5f)
#define DRILL_Z_LIMIT (-23.3f)
#define DRILL_X_LIMIT 4.3f

#define DRILL_FRAMES_PER_SECOND 30.0f
#define DRILL_TIME_DISPLAY_LIMIT 1000 /* the timer shows at most 999 */
#define DRILL_TEXT_OT 0xFFF0
#define DRILL_STOP_MIN_FRAMES 60 /* the stop command is refused below this much time left */
#define DRILL_CRASH_SPIN_FRAMES 16
#define DRILL_CRASH_BOUNCES 9
#define DRILL_CAMERA_PRESET_COUNT 3

/* The analog stick that turns the camera: XglPadRecord.axis and axis_dead_zone index. */
#define DRILL_PAD_PITCH_AXIS 2
#define DRILL_PAD_YAW_AXIS 3

/* The effects of the drill. */
#define DRILL_EFFECT_X_MOVE 1662
#define DRILL_EFFECT_Z_MOVE 1661
#define DRILL_EFFECT_FALLBACK 1539
#define DRILL_EFFECT_HEAD 1581
#define DRILL_EFFECT_DROP_FLOOR 1594
#define DRILL_EFFECT_DROP 1657
#define DRILL_EFFECT_IMPACT 1721
#define DRILL_EFFECT_ENEMY_HIT 635
/* SchedulerState.flags bits the drop effects clear. */
#define DRILL_EFFECT_FLAG_FOLLOW 0x10
#define DRILL_EFFECT_FLAG_DETACHED 0x400

extern MapUnitRecord x1_MapUnit[MAP_UNIT_COUNT];
extern XglPadRecord x1_PadData[2];
extern Actor x1_actor[DRILL_ACTOR_COUNT];
extern EnemyWorkEntry x1_enepc[16];

/* Declared here with the record type that create_evt_item_get_task.c and init_map_trap.c
 * define them with. */
void x1_InitItemSymbol(MapUnitRecord *unit);
int x1_HexToStr(int value, char *result);
void x1_MAP_updateUnitTrap(MapUnitRecord *unit);
void x1_Enemy_Command_Freeze(Actor *target, int command);

/* Data records defined at the end of this file. */
extern const char x1_initDrillDebugFormat[];
extern const char x1_rareItemPlacedFormat[];
extern const char x1_drillTimeoverMethodName[];
extern char x1_drillTextControl[];
extern char x1_enemyBrokenMethodName[];
extern const char x1_drillPowerOffText[];
extern const char x1_drillStopText[];
extern const char x1_drillStandbyText[];
extern const char x1_drillStopMethodName[];
extern const char x1_setContainerFormat[];
extern const char x1_drillZMoveText[];
extern const char x1_drillZStandbyText[];
extern const char x1_drillXMoveText[];
extern const char x1_drillCrashFormat[];
extern const char x1_drillReturnText[];
extern const char x1_drillStandbyMethodName[];
extern const char x1_drillEndMethodName[];
extern const char x1_cameraControlText[16];

int x1_HitCheckContainerPosSize(Vector4 *position, int slot, float radius);
int x1_HitCheckEnemy(Vector4 *position, float radius);
void x1_DrillHitCheck(MapUnitRecord *drill);
void x1_DrillCalcCameraPos(StudioCamera *camera);
void x1_DrillResetCameraPos(MapUnitRecord *drill, StudioCamera *camera);
void x1_DrillCameraControlFunc(MapUnitRecord *drill, StudioCamera *camera);
void x1_DrillClearContainer(void);
void x1_SetContainer(int count);
void x1_SetContainerItem(MapUnitRecord *unit, int value);
void x1_SetContainerParam(MapUnitRecord *unit);
int x1_CalcPosContainer(MapUnitRecord *unit);
MapUnitRecord *x1_CreateContainer(int identifier, int unit_id);
void x1_DrillPowerOffFunc(MapUnitRecord *drill);
void x1_DrillStandbyFunc(MapUnitRecord *drill);
void x1_DrillZMoveFunc(MapUnitRecord *drill);
void x1_DrillZStopFunc(MapUnitRecord *drill);
void x1_DrillXMoveFunc(MapUnitRecord *drill);
void x1_DrillCrashFunc(MapUnitRecord *drill);
void x1_DrillReturnFunc(MapUnitRecord *drill);
void x1_DrillResetFlag(MapUnitRecord *drill);

DrillContainerDef x1_container[31] = {
    {.shape = 1, .dimensions = {.x = 0.15000000596046448f, .y = 1.0f, .z = 0.15000000596046448f, .w = 0.0f}, .material = 0, .effectNo = 628, .itemBase = 501},
    {.shape = 1, .dimensions = {.x = 0.15000000596046448f, .y = 1.0f, .z = 0.15000000596046448f, .w = 0.0f}, .material = 0, .effectNo = 628, .itemBase = 503},
    {.shape = 1, .dimensions = {.x = 0.15000000596046448f, .y = 1.0f, .z = 0.15000000596046448f, .w = 0.0f}, .material = 0, .effectNo = 628, .itemBase = 505},
    {.shape = 1, .dimensions = {.x = 0.15000000596046448f, .y = 1.0f, .z = 0.15000000596046448f, .w = 0.0f}, .material = 0, .effectNo = 628, .itemBase = 507},
    {.shape = 2, .dimensions = {.x = 0.25f, .y = 1.5f, .z = 0.25f, .w = 0.0f}, .material = 0, .effectNo = 602, .itemBase = 509},
    {.shape = 2, .dimensions = {.x = 0.25f, .y = 1.5f, .z = 0.25f, .w = 0.0f}, .material = 0, .effectNo = 602, .itemBase = 511},
    {.shape = 2, .dimensions = {.x = 0.25f, .y = 1.5f, .z = 0.25f, .w = 0.0f}, .material = 0, .effectNo = 602, .itemBase = 513},
    {.shape = 2, .dimensions = {.x = 0.25f, .y = 1.5f, .z = 0.25f, .w = 0.0f}, .material = 0, .effectNo = 602, .itemBase = 515},
    {.shape = 1, .dimensions = {.x = 0.5f, .y = 1.0f, .z = 0.5f, .w = 0.0f}, .material = 2, .effectNo = 648, .itemBase = 517},
    {.shape = 1, .dimensions = {.x = 0.5f, .y = 1.0f, .z = 0.5f, .w = 0.0f}, .material = 2, .effectNo = 648, .itemBase = 519},
    {.shape = 1, .dimensions = {.x = 0.5f, .y = 1.0f, .z = 0.5f, .w = 0.0f}, .material = 2, .effectNo = 648, .itemBase = 521},
    {.shape = 1, .dimensions = {.x = 0.5f, .y = 1.0f, .z = 0.5f, .w = 0.0f}, .material = 2, .effectNo = 648, .itemBase = 523},
    {.shape = 2, .dimensions = {.x = 0.5f, .y = 1.5f, .z = 0.5f, .w = 0.0f}, .material = 0, .effectNo = 602, .itemBase = 525},
    {.shape = 2, .dimensions = {.x = 0.5f, .y = 1.5f, .z = 0.5f, .w = 0.0f}, .material = 0, .effectNo = 602, .itemBase = 527},
    {.shape = 2, .dimensions = {.x = 0.5f, .y = 1.5f, .z = 0.5f, .w = 0.0f}, .material = 0, .effectNo = 602, .itemBase = 529},
    {.shape = 2, .dimensions = {.x = 0.5f, .y = 1.5f, .z = 0.5f, .w = 0.0f}, .material = 0, .effectNo = 602, .itemBase = 531},
    {.shape = 2, .dimensions = {.x = 1.0f, .y = 1.5f, .z = 1.0f, .w = 0.0f}, .material = 1, .effectNo = 614, .itemBase = 533},
    {.shape = 2, .dimensions = {.x = 1.0f, .y = 1.5f, .z = 1.0f, .w = 0.0f}, .material = 1, .effectNo = 614, .itemBase = 535},
    {.shape = 1, .dimensions = {.x = 1.0f, .y = 1.5f, .z = 1.0f, .w = 0.0f}, .material = 1, .effectNo = 642, .itemBase = 537},
    {.shape = 1, .dimensions = {.x = 1.0f, .y = 1.5f, .z = 1.0f, .w = 0.0f}, .material = 1, .effectNo = 642, .itemBase = 539},
    {.shape = 1, .dimensions = {.x = 0.5f, .y = 1.0f, .z = 0.5f, .w = 0.0f}, .material = 0, .effectNo = 629, .itemBase = 1},
    {.shape = 1, .dimensions = {.x = 1.0f, .y = 1.0f, .z = 1.0f, .w = 0.0f}, .material = 0, .effectNo = 632, .itemBase = 3},
    {.shape = 1, .dimensions = {.x = 1.5f, .y = 1.0f, .z = 1.5f, .w = 0.0f}, .material = 0, .effectNo = 635, .itemBase = 5},
    {.shape = 2, .dimensions = {.x = 0.5f, .y = 1.0f, .z = 0.5f, .w = 0.0f}, .material = 0, .effectNo = 601, .itemBase = 7},
    {.shape = 2, .dimensions = {.x = 1.0f, .y = 1.0f, .z = 1.0f, .w = 0.0f}, .material = 0, .effectNo = 604, .itemBase = 9},
    {.shape = 2, .dimensions = {.x = 0.15000000596046448f, .y = 1.5f, .z = 0.15000000596046448f, .w = 0.0f}, .material = 0, .effectNo = 601, .itemBase = 1},
    {.shape = 2, .dimensions = {.x = 0.25f, .y = 1.5f, .z = 0.25f, .w = 0.0f}, .material = 0, .effectNo = 601, .itemBase = 3},
    {.shape = 2, .dimensions = {.x = 0.40000000596046448f, .y = 1.5f, .z = 0.40000000596046448f, .w = 0.0f}, .material = 0, .effectNo = 601, .itemBase = 7},
    {.shape = 2, .dimensions = {.x = 0.5f, .y = 1.5f, .z = 0.5f, .w = 0.0f}, .material = 0, .effectNo = 601, .itemBase = 8},
    {.shape = 2, .dimensions = {.x = 1.0f, .y = 1.5f, .z = 1.0f, .w = 0.0f}, .material = 0, .effectNo = 604, .itemBase = 9},
    {.shape = 1, .dimensions = {.x = 0.15000000596046448f, .y = 1.0f, .z = 0.15000000596046448f, .w = 0.0f}, .material = 0, .effectNo = 628, .itemBase = 10},
};

/* The rare-item bits of the drill's flags, which CreateContainer marks. */
static int *pDrillFlag;

/* The studio camera that the drill steers, as the camera code's own view of the record. */
static XglCamera *DrillCameraTravel(StudioCamera *camera) {
    return (XglCamera *)camera;
}

/*
 * Matrix index of the current map model's matrices, which the drill's parts follow. The
 * model keeps the byte offset of its matrices. The original wrote whatever lay at the
 * offset for a part the model does not have. Without a map model, or for such a part,
 * the port returns null and the part does not move.
 */
static float (*DrillPartMatrix(int index))[4] {
    SubMapLoadState *map = x1_GameLoopState.map;
    NmlModel *model = map != 0 ? map->lex_file : 0;

    if (model == 0 || index < 0 || index >= model->partCount) {
        return 0;
    }
    return ((Matrix4 *)((unsigned char *)model + model->weightedMatrixOffset))[index];
}

/* Shows or hides an effect. The original wrote through the handle even when the effect
 * could not be created. */
static void DrillEffectDisplay(SchedulerState *effect, int display) {
    if (effect != 0) {
        effect->display = display;
    }
}

/* Restarts a moving effect, shows it and places it. A NULL effect is skipped as above. */
static SchedulerState *DrillEffectRestart(SchedulerState *effect) {
    if (effect != 0) {
        x1_sefRewindEffectCf(effect);
        effect->display = 1;
    }
    return effect;
}

/* Creates the moving effect effect_no, or the fallback effect when it does not exist. */
static SchedulerState *DrillCreateMoveEffect(int effect_no) {
    SchedulerState *effect = x1_sefCreateEffectCf(effect_no, 0, 0);

    if (effect == 0) {
        effect = x1_sefCreateEffectCf(DRILL_EFFECT_FALLBACK, 0, 0);
    }
    return effect;
}

/*
 * Initializes the drill: resets its phase and timers, rebuilds the containers when
 * requested, and creates its three effects.
 */
void x1_InitDrill(MapUnitRecord *drill) {
    DrillWork *save = &drill->drill;
    SchedulerState *effect;

    printf(x1_initDrillDebugFormat, save->partIndexA, save->partIndexB, drill->serial);
    x1_GetPartsPos(drill);
    save->runState = 0;
    drill->actionSub = DRILL_PHASE_POWER_OFF;
    drill->update = x1_MAP_updateUnitDrill;
    drill->sequenceNo = 0;
    drill->sequenceSub = 0;
    pDrillFlag = &save->flags;
    if (save->containerSetup != 0) {
        x1_DrillResetFlag(drill);
        x1_SetContainer(save->containerCount);
    }
    save->initialCameraAngle = DrillCameraTravel(x1_xglStudioGetActiveCamera())->travel.fov;

    effect = DrillCreateMoveEffect(DRILL_EFFECT_X_MOVE);
    drill->effectCf[0] = effect;
    if (effect != 0) {
        effect->position.x = -3.2f;
        effect->position.y = 6.67f;
        effect->position.z = DRILL_HOME_Z;
        effect->display = 0;
    }

    effect = DrillCreateMoveEffect(DRILL_EFFECT_Z_MOVE);
    drill->drill_z_effect = effect;
    if (effect != 0) {
        effect->position.z = DRILL_HOME_Z;
        effect->position.x = -3.03f;
        effect->position.y = 6.23f;
        effect->display = 0;
    }

    effect = x1_sefCreateEffectCf(DRILL_EFFECT_HEAD, 0, 0);
    drill->drill_head_effect = effect;
    DrillEffectDisplay(effect, 0);
    x1_DrillResetFlag(drill);
}

/*
 * Places count containers. A container whose random id cannot be placed is retried
 * with one of the first four ids.
 */
void x1_SetContainer(int count) {
    printf(x1_setContainerFormat);
    x1_DrillClearContainer();
    if (count > 0) {
        do {
            if (x1_CreateContainer(-1, (x1_xglSRand() % DRILL_CONTAINER_COUNT_UNSIGNED) + DRILL_CONTAINER_FIRST) == 0) {
                switch (x1_xglSRand() & 3) {
                case 0: x1_CreateContainer(-1, DRILL_CONTAINER_FIRST); break;
                case 1: x1_CreateContainer(-1, DRILL_CONTAINER_FIRST + 1); break;
                case 2: x1_CreateContainer(-1, DRILL_CONTAINER_FIRST + 2); break;
                case 3: x1_CreateContainer(-1, DRILL_CONTAINER_FIRST + 3); break;
                }
            }
        } while (--count != 0);
    }
}

/*
 * Creates a container unit for unit_id and gives it an item: a rare item when the
 * rare roll succeeds and one is still unplaced, otherwise an item chosen by chance
 * from the container's rows of the item box table. Returns the unit, or 0 when no
 * position is found.
 */
MapUnitRecord *x1_CreateContainer(int identifier, int unit_id) {
    MapUnitRecord *unit;
    u16 roll;
    int base;
    int weight;
    int tries;
    int slot;
    int pick;
    int item;

    unit = x1_Unit_CreateUwamono(identifier, unit_id);
    if (unit == 0) {
        return 0;
    }
    unit->serial = unit_id;
    x1_SetContainerParam(unit);
    if (x1_CalcPosContainer(unit) == 0) {
        unit->update = 0;
        unit->serial = -1;
        return 0;
    }
    if ((u16)(unit->serial - DRILL_RARE_CONTAINER_FIRST) < DRILL_RARE_CONTAINER_COUNT && (x1_xglSRand() & 0xF) == 0) {
        tries = 0;
        slot = x1_xglSRand() % 5U;
        do {
            pick = (slot + tries) % DRILL_RARE_ITEM_COUNT;
            tries++;
            slot = pick;
            if (!(*pDrillFlag & (DRILL_FLAG_RARE_PLACED_FIRST << pick))) {
                *pDrillFlag |= DRILL_FLAG_RARE_PLACED_FIRST << pick;
                item = pick + DRILL_RARE_ITEM_FIRST;
                if (x1_xglFlagsGet1(pick + DRILL_RARE_ITEM_FLAG_FIRST) == 0) {
                    x1_SetContainerItem(unit, item);
                    printf(x1_rareItemPlacedFormat, item);
                    return unit;
                }
            }
        } while (tries < DRILL_RARE_ITEM_COUNT);
    }
    base = x1_container[unit->serial - DRILL_CONTAINER_FIRST].itemBase;
    weight = x1_ItemBoxTbl[base].chance;
    roll = x1_xglSRand() % 100U;
    if (roll < weight) {
        x1_SetContainerItem(unit, base);
    } else {
        base++;
        weight += x1_ItemBoxTbl[base].chance;
        if (roll < weight) {
            x1_SetContainerItem(unit, base);
        }
    }
    return unit;
}

/* Clears the update hook and serial of the container units and of the hidden units. */
void x1_DrillClearContainer(void) {
    int i;

    for (i = 0; i < MAP_UNIT_COUNT; i++) {
        MapUnitRecord *unit = &x1_MapUnit[i];

        if ((u16)(unit->serial - DRILL_CONTAINER_FIRST) < DRILL_CONTAINER_COUNT) {
            unit->serial = -1;
        } else if ((unit->flags & MAP_UNIT_HIDDEN) != 0) {
            unit->serial = -1;
        } else {
            continue;
        }
        unit->update = 0;
    }
}

/* Sets the container's shape, material, size and update hook from its serial's table entry. */
void x1_SetContainerParam(MapUnitRecord *unit) {
    UwamonoWork *work = &unit->uwamono;
    int index;

    unit->flags = (unit->flags & ~MAP_UNIT_NO_DRAW) | DRILL_UNIT_CONTAINER;
    if (work->aimMask == -1) {
        work->aimMask = 0;
    }
    work->fall = 1;
    index = unit->serial - DRILL_CONTAINER_FIRST;
    work->shape = x1_container[index].shape;
    work->material = x1_container[index].material;
    unit->dimensions = x1_container[index].dimensions;
    if (work->effectNo == -1) {
        work->effectNo = x1_container[index].effectNo;
    }
    x1_CreateUwamonoCommon(unit);
    unit->update = x1_MAP_updateUnitTrap;
    unit->basis = unit->matrix;
    if (work->methodArg == -1) {
        work->methodArg = unit->serial;
    }
}

/* Creates an item symbol unit that holds the item value, and hides it in the container. */
void x1_SetContainerItem(MapUnitRecord *container, int value) {
    MapUnitRecord *item;

    item = x1_Unit_CreateUwamono(-1, DRILL_ITEM_UNIT_ID);
    if (item != 0) {
        item->uwamono.itemNo = value;
        item->uwamono.type = UWAMONO_TYPE_ITEM_SYMBOL;
        x1_InitItemSymbol(item);
        container->uwamono.linkUnit = item->slot;
        x1_SetHideObject(container);
    }
}

/*
 * Picks a random position for the container that does not overlap other units,
 * stacking it on top of a unit when needed. Returns 1 when a free spot is found,
 * otherwise 0.
 */
int x1_CalcPosContainer(MapUnitRecord *unit) {
    float radius;
    float distance;
    int hit;
    int tries;

    tries = 0;
    unit->rotation.x = 0.0f;
    unit->rotation.y = x1_xglFRand();
    unit->rotation.z = 0.0f;
    do {
        unit->position.x = -1.5f;
        unit->position.y = 0.01f;
        unit->position.z = -23.3f;
        unit->position.x += (x1_xglSRand() % 500U) / 100.0f;
        unit->position.z += (x1_xglSRand() % 1100U) / 100.0f;
        x1_xglMatrixStackUnit();
        x1_xglMatrixStackTrans(&unit->position.x);
        x1_xglMatrixStackRotX(unit->rotation.x);
        x1_xglMatrixStackRotY(unit->rotation.y);
        x1_xglMatrixStackRotZ(unit->rotation.z);
        x1_xglMatrixStackSave(unit->matrix);
        radius = unit->dimensions.x;
        if (unit->uwamono.shape == UWAMONO_SHAPE_BOX) {
            radius *= 1.5f;
        }
        hit = x1_HitCheckContainerPosSize(&unit->position, unit->slot, radius);
        if (hit == -1) {
            return 1;
        }
        distance = x1_CheckDist2D(&unit->position, &x1_MapUnit[hit].position);
        if (distance < x1_MapUnit[hit].dimensions.x - radius) {
            unit->position.y = x1_MapUnit[hit].position.y + x1_MapUnit[hit].dimensions.y;
            hit = x1_HitCheckContainerPosSize(&unit->position, unit->slot, radius);
            if (hit == -1) {
                return 1;
            }
            distance = x1_CheckDist2D(&unit->position, &x1_MapUnit[hit].position);
            if (distance < x1_MapUnit[hit].dimensions.x - radius) {
                unit->position.y = x1_MapUnit[hit].position.y + x1_MapUnit[hit].dimensions.y;
                if (x1_HitCheckContainerPosSize(&unit->position, unit->slot, radius) == -1) {
                    return 1;
                }
            }
        }
        tries++;
    } while (tries < DRILL_PLACE_TRIES);
    return 0;
}

/* Copies the drill position into its matrix and into the part matrices. */
static void DrillPartsPlace(MapUnitRecord *drill) {
    DrillWork *save = &drill->drill;
    float (*matrix)[4];
    float (*part)[4];

    matrix = drill->basis;
    matrix[3][0] = drill->position.x;
    matrix[3][1] = drill->position.y;
    matrix[3][2] = drill->position.z;
    part = DrillPartMatrix(save->partIndexA);
    if (part != 0) {
        part[3][2] = matrix[3][2];
    }
    part = DrillPartMatrix(save->partIndexB);
    if (part != 0) {
        part[3][0] = matrix[3][0];
        part[3][2] = matrix[3][2];
    }
    if (save->partIndexC != -1) {
        part = DrillPartMatrix(save->partIndexC);
        if (part != 0) {
            memmove(part, matrix, sizeof(Matrix4));
        }
    }
    if (save->partIndexD != -1) {
        part = DrillPartMatrix(save->partIndexD);
        if (part != 0) {
            memmove(part, matrix, sizeof(Matrix4));
        }
    }
}

/*
 * Shows the drill between logic frames: the field step has placed the drill's position for the
 * piece, and the part matrices that the map draw reads follow it. The next logic frame writes
 * them again from the logical position.
 */
void x1_DrillPartsShow(void) {
    int i;

    for (i = 0; i < MAP_UNIT_COUNT; i++) {
        MapUnitRecord *drill = &x1_MapUnit[i];

        if (drill->serial >= 0 && drill->update == x1_MAP_updateUnitDrill && drill->basis != 0) {
            DrillPartsPlace(drill);
        }
    }
}

/*
 * Per-frame update of the drill: runs the handler of its current phase, draws the
 * timer, copies its position into the part matrices and handles the game's requests.
 */
void x1_MAP_updateUnitDrill(MapUnitRecord *drill) {
    DrillWork *save = &drill->drill;
    StudioCamera *camera;
    char text[64];
    u32 flags;
    int seconds;
    int length;

    switch (drill->actionSub) {
    case DRILL_PHASE_POWER_OFF: x1_DrillPowerOffFunc(drill); break;
    case DRILL_PHASE_STANDBY: x1_DrillStandbyFunc(drill); break;
    case DRILL_PHASE_Z_MOVE: x1_DrillZMoveFunc(drill); break;
    case DRILL_PHASE_Z_STOP: x1_DrillZStopFunc(drill); break;
    case DRILL_PHASE_X_MOVE: x1_DrillXMoveFunc(drill); break;
    case DRILL_PHASE_CRASH: x1_DrillCrashFunc(drill); break;
    case DRILL_PHASE_RETURN: x1_DrillReturnFunc(drill); break;
    }

    /* Draws the timer while the drill is active: elapsed time when counting up, otherwise time left. */
    if (drill->actionSub != DRILL_PHASE_POWER_OFF) {
        memset(text, 0, sizeof(text));
        flags = save->flags;
        if ((flags & DRILL_FLAG_TIMER_SHOWN) != 0) {
            if ((flags & DRILL_FLAG_COUNT_UP) != 0) {
                seconds = (int)((float)save->frameCount / DRILL_FRAMES_PER_SECOND);
                seconds = seconds < DRILL_TIME_DISPLAY_LIMIT ? seconds : DRILL_TIME_DISPLAY_LIMIT - 1;
                length = x1_HexToStr(seconds, text);
                x1_xglFontPrint(336, 24, DRILL_TEXT_OT, x1_text(X1_TEXT_MAIN_ELAPSED_TIME_TEXT));
                x1_xglFontPrint(472 - length * 10, 24, DRILL_TEXT_OT, text);
                x1_xglFontPrintDirectOT(DRILL_TEXT_OT, x1_drillTextControl);
            } else {
                seconds = (int)((float)(save->frameLimit - save->frameCount) / DRILL_FRAMES_PER_SECOND);
                seconds = seconds < DRILL_TIME_DISPLAY_LIMIT ? seconds : DRILL_TIME_DISPLAY_LIMIT - 1;
                if (seconds <= 0) {
                    if (!(flags & DRILL_FLAG_TIME_OVER)) {
                        x1_CallMethod(x1_drillTimeoverMethodName);
                        save->flags |= DRILL_FLAG_TIME_OVER;
                        if (drill->actionSub != DRILL_PHASE_CRASH) {
                            drill->actionSub = DRILL_PHASE_RETURN;
                            DrillEffectDisplay(drill->effectCf[0], 0);
                            DrillEffectDisplay(drill->drill_head_effect, 0);
                        }
                    }
                    seconds = 0;
                }
                length = x1_HexToStr(seconds, text);
                x1_xglFontPrint(328, 24, DRILL_TEXT_OT, x1_text(X1_TEXT_MAIN_TIME_REMAINING_TEXT));
                x1_xglFontPrint(480 - length * 10, 24, DRILL_TEXT_OT, text);
                x1_xglFontPrintDirectOT(DRILL_TEXT_OT, x1_drillTextControl);
            }
        }
        if (save->command != DRILL_COMMAND_STOP) {
            save->frameCount++;
        }
    }

    DrillPartsPlace(drill);

    /* Handles the game's requests: clear the containers, reset the run, or end the run. */
    if (save->clearRequest != 0) {
        x1_DrillClearContainer();
        save->clearRequest = 0;
    } else if (save->resetRequest != 0) {
        x1_DrillResetFlag(drill);
        x1_SetContainer(save->containerCount);
        save->resetRequest = 0;
    } else if (save->command == DRILL_COMMAND_END) {
        camera = x1_xglStudioGetActiveCamera();
        x1_GameLoopState.flags |= DRILL_GAME_ENDED;
        camera->state = DRILL_CAMERA_STATE_RELEASE;
        x1_GameLoopState.flags &= ~DRILL_GAME_RUNNING;
        drill->actionSub = DRILL_PHASE_POWER_OFF;
        save->hit = 0;
        save->command = 0;
    }
}

/* Parks the drill at its home position and resets the run state. A set hit flag starts a new run. */
void x1_DrillPowerOffFunc(MapUnitRecord *drill) {
    DrillWork *save = &drill->drill;
    Actor *player = x1_GameLoopState.controlled_actor;
    StudioCamera *camera;
    float initialAngle;
    signed char hit;

    x1_xglFontDebugPrintf(8, 16, x1_drillPowerOffText);
    drill->position.x = DRILL_HOME_X;
    drill->position.y = DRILL_HOME_Y;
    drill->position.z = DRILL_HOME_Z;
    save->returnCount = 0;
    save->startState = 0;
    save->hitCount = 0;
    save->command = 0;
    camera = x1_xglStudioGetActiveCamera();
    initialAngle = save->initialCameraAngle;
    save->cameraPreset = 0;
    DrillCameraTravel(camera)->travel.fov = initialAngle;
    x1_xglSoundEffectStopID(DRILL_SE_Z_MOVE, 0);
    x1_xglSoundEffectStopID(DRILL_SE_X_MOVE, 0);
    hit = save->hit;
    if (hit == 1) {
        drill->actionSub = hit;
        x1_GameLoopState.flags |= DRILL_GAME_RUNNING;
        x1_ACT_setMotion2(player, 0, 9);
        x1_DrillResetCameraPos(drill, camera);
        save->returnCount = hit;
        save->frameCount = 0;
        x1_GameLoopState.flags &= ~DRILL_GAME_ENDED;
        save->flags &= ~DRILL_FLAG_TIME_OVER;
    }
    DrillEffectDisplay(drill->drill_z_effect, 0);
    DrillEffectDisplay(drill->drill_head_effect, 0);
}

/* Clears the camera's angle and place velocities: the field camera's shake. */
static void DrillStopCameraShake(StudioCamera *camera) {
    CameraTravel *travel = &DrillCameraTravel(camera)->travel;

    travel->place_velocity.x = 0.0f;
    travel->place_velocity.y = 0.0f;
    travel->place_velocity.z = 0.0f;
    travel->angle_velocity.x = 0.0f;
    travel->angle_velocity.y = 0.0f;
    travel->angle_velocity.z = 0.0f;
}

/*
 * Waits for input: the pad moves the camera and cycles its presets, square starts
 * the Z move and cross requests a stop when enough time is left.
 */
void x1_DrillStandbyFunc(MapUnitRecord *drill) {
    DrillWork *save = &drill->drill;
    StudioCamera *camera = x1_xglStudioGetActiveCamera();
    u16 pressed = x1_PadData[0].pressed;

    if (save->command == DRILL_COMMAND_STOP) {
        save->cameraPreset = 1;
        x1_xglFontDebugPrintf(8, 16, x1_drillStopText);
        x1_DrillResetCameraPos(drill, camera);
        return;
    } else if (save->command == DRILL_COMMAND_END) {
        x1_GameLoopState.flags |= DRILL_GAME_ENDED;
        camera->state = DRILL_CAMERA_STATE_RELEASE;
        x1_GameLoopState.flags &= ~DRILL_GAME_RUNNING;
        drill->actionSub = DRILL_PHASE_POWER_OFF;
        save->hit = 0;
        save->command = 0;
    } else {
        x1_xglFontDebugPrintf(8, 16, x1_drillStandbyText);
        if (save->flags >= 0) {
            x1_DrillCameraControlFunc(drill, camera);
            drill->sequenceNo = 0;
            drill->sequenceSub = 0;
            if ((pressed & PAD_R2) != 0) {
                x1_DrillResetCameraPos(drill, camera);
                save->cameraPreset++;
                save->cameraPreset %= DRILL_CAMERA_PRESET_COUNT;
            }
            if ((pressed & PAD_SQUARE) != 0) {
                DrillStopCameraShake(camera);
                drill->actionSub = DRILL_PHASE_Z_MOVE;
                x1_xglSoundEffectNormalID(DRILL_SE_Z_MOVE, 0);
                return;
            }
            if ((pressed & PAD_CROSS) != 0 &&
                ((save->flags & DRILL_FLAG_TIMER_SHOWN) == 0 ||
                 save->frameLimit - save->frameCount >= DRILL_STOP_MIN_FRAMES) &&
                save->command != DRILL_COMMAND_END) {
                save->command = DRILL_COMMAND_STOP;
                x1_CallMethod(x1_drillStopMethodName);
            }
        }
    }
}

/* Moves the drill back along Z while square is held, up to the Z limit, then stops it. */
void x1_DrillZMoveFunc(MapUnitRecord *drill) {
    DrillWork *save = &drill->drill;
    SchedulerState *effect;

    x1_xglFontDebugPrintf(8, 16, x1_drillZMoveText);
    x1_Vibration_Set_Strong(128, 128, 2);
    save->cameraPreset = 1;

    if ((x1_PadData[0].buttons & PAD_SQUARE) != 0) {
        drill->position.z -= save->zSpeed;
    } else {
        drill->actionSub = DRILL_PHASE_Z_STOP;
        x1_xglSoundEffectStopID(DRILL_SE_Z_MOVE, 0);
        x1_xglSoundEffectNormalID(DRILL_SE_Z_STOP, 0);
    }

    if (drill->position.z < DRILL_Z_LIMIT) {
        drill->position.z = DRILL_Z_LIMIT;
        drill->actionSub = DRILL_PHASE_Z_STOP;
        x1_xglSoundEffectStopID(DRILL_SE_Z_MOVE, 0);
        x1_xglSoundEffectNormalID(DRILL_SE_Z_STOP, 0);
    }

    effect = DrillEffectRestart(drill->drill_z_effect);
    if (effect != 0) {
        effect->position.z = drill->position.z;
    }

    effect = DrillEffectRestart(drill->drill_head_effect);
    if (effect != 0) {
        effect->position.x = -4.0f;
        effect->position.y = 1.5f;
        effect->position.z = drill->position.z + 0.5f;
    }
}

/* Lets the camera be adjusted while the drill is stopped on Z. Square starts the X move. */
void x1_DrillZStopFunc(MapUnitRecord *drill) {
    DrillWork *save = &drill->drill;
    StudioCamera *camera;
    u16 pressed = x1_PadData[0].pressed;

    x1_xglFontDebugPrintf(8, 16, x1_drillZStandbyText);
    camera = x1_xglStudioGetActiveCamera();
    x1_DrillCameraControlFunc(drill, camera);

    if ((pressed & PAD_R2) != 0) {
        x1_DrillResetCameraPos(drill, camera);
        save->cameraPreset++;
        save->cameraPreset %= DRILL_CAMERA_PRESET_COUNT;
    }

    if ((pressed & PAD_SQUARE) != 0) {
        DrillStopCameraShake(camera);
        camera->state = DRILL_CAMERA_STATE_DRILL;
        drill->actionSub = DRILL_PHASE_X_MOVE;
        x1_xglSoundEffectNormalID(DRILL_SE_X_MOVE, 0);
    }

    DrillEffectDisplay(drill->drill_z_effect, 0);
    DrillEffectDisplay(drill->drill_head_effect, 0);
}

/* Starts the drop: the effects on the floor and on the drill, the saved camera angles and the crash sound. */
static void DrillStartCrash(MapUnitRecord *drill, StudioCamera *camera) {
    SchedulerState *effect;

    drill->actionSub = DRILL_PHASE_CRASH;

    effect = x1_sefCreateEffectCf(DRILL_EFFECT_DROP_FLOOR, 0, 0);
    if (effect != 0) {
        effect->position = drill->position;
        effect->flags &= ~DRILL_EFFECT_FLAG_FOLLOW;
        effect->position.y = 0.0f;
    }

    effect = x1_sefCreateEffectCf(DRILL_EFFECT_DROP, 0, 0);
    if (effect != 0) {
        effect->flags &= ~DRILL_EFFECT_FLAG_DETACHED;
        effect->casterUnit = drill;
    }

    drill->drill_camera_yaw = DrillCameraTravel(camera)->travel.rotation.x;
    drill->drill_camera_pitch = DrillCameraTravel(camera)->travel.rotation.y;

    x1_xglSoundEffectStopID(DRILL_SE_X_MOVE, 0);
    x1_xglSoundEffectNormalID(DRILL_SE_CRASH, 0);
}

/* Restarts the effects that follow the drill along X: the X move effect and the head effect. */
static void DrillShowXEffects(MapUnitRecord *drill) {
    SchedulerState *effect;

    effect = DrillEffectRestart(drill->effectCf[0]);
    if (effect != 0) {
        effect->position.x = drill->position.x;
        effect->position.z = drill->position.z;
    }

    effect = DrillEffectRestart(drill->drill_head_effect);
    if (effect != 0) {
        effect->position.x = drill->position.x;
        effect->position.y = 6.0f;
        effect->position.z = drill->position.z;
    }
}

/*
 * Moves the drill along X while square is held or it is left of -1.9. Otherwise,
 * and at the far X limit, it starts the crash.
 */
void x1_DrillXMoveFunc(MapUnitRecord *drill) {
    DrillWork *save = &drill->drill;
    StudioCamera *camera;

    camera = x1_xglStudioGetActiveCamera();
    x1_xglFontDebugPrintf(8, 16, x1_drillXMoveText);
    x1_Vibration_Set_Strong(128, 128, 2);

    if ((x1_PadData[0].buttons & PAD_SQUARE) != 0) {
        drill->position.x += save->xSpeed;
    } else if (drill->position.x < -1.9000001f) {
        drill->position.x += save->xSpeed;
    } else {
        DrillStartCrash(drill, camera);
        return;
    }

    if (drill->position.x > DRILL_X_LIMIT) {
        drill->position.x = DRILL_X_LIMIT;
        DrillStartCrash(drill, camera);
    }

    DrillShowXEffects(drill);
}

/* Builds the drill's matrix from its spin around Y. */
static void DrillSpinMatrix(MapUnitRecord *drill) {
    drill->rotation.y += drill->sequenceNo * 0.1f;
    drill->rotation.x = 0.0f;
    drill->rotation.z = 0.0f;
    x1_xglMatrixStackUnit();
    x1_xglMatrixStackRotY(drill->rotation.y);
    x1_xglMatrixStackSave(drill->basis);
}

/*
 * Spins the drill after a crash, then bounces it down until the bounce count is
 * reached. The camera is then restored and the drill returns.
 */
void x1_DrillCrashFunc(MapUnitRecord *drill) {
    DrillWork *save = &drill->drill;
    StudioCamera *camera;

    DrillEffectDisplay(drill->effectCf[0], 0);
    DrillEffectDisplay(drill->drill_head_effect, 0);
    camera = x1_xglStudioGetActiveCamera();
    x1_xglFontDebugPrintf(8, 16, x1_drillCrashFormat, save->hitCount);

    drill->sequenceNo++;
    DrillSpinMatrix(drill);

    DrillCameraTravel(camera)->travel.position.x = drill->position.x + 4.0f;
    DrillCameraTravel(camera)->travel.position.y = drill->position.y + 5.0f;
    DrillCameraTravel(camera)->travel.position.z = drill->position.z - 4.0f;
    DrillCameraTravel(camera)->travel.rotation.x = -0.78539819f;
    DrillCameraTravel(camera)->travel.rotation.y = 2.3561945f;
    DrillCameraTravel(camera)->travel.rotation.z = 0.0f;

    if (drill->sequenceNo >= DRILL_CRASH_SPIN_FRAMES) {
        drill->sequenceNo = DRILL_CRASH_SPIN_FRAMES;
        drill->position.y -= save->fallSpeed;
        x1_DrillHitCheck(drill);
        if (drill->position.y < 0.0f) {
            if (drill->sequenceSub == 0) {
                x1_sefCreateEffectCf(DRILL_EFFECT_IMPACT, &drill->position, 0);
            }
            drill->sequenceSub++;
            drill->position.y = 0.0f;
            if (drill->sequenceSub >= DRILL_CRASH_BOUNCES) {
                DrillCameraTravel(camera)->travel.rotation.x = drill->drill_camera_yaw;
                DrillCameraTravel(camera)->travel.rotation.y = drill->drill_camera_pitch;
                x1_DrillCalcCameraPos(camera);
                drill->actionSub = DRILL_PHASE_RETURN;
            }
        }
    }
}

/*
 * Returns the drill to its home position: spins down after a crash, then rises,
 * slides back along X and returns along Z.
 */
void x1_DrillReturnFunc(MapUnitRecord *drill) {
    DrillWork *save = &drill->drill;
    SchedulerState *effect;
    StudioCamera *camera;

    x1_xglFontDebugPrintf(8, 16, x1_drillReturnText);
    if (drill->sequenceNo > 0) {
        drill->sequenceNo--;
        DrillSpinMatrix(drill);
        x1_DrillHitCheck(drill);
        return;
    }

    if (drill->position.y < DRILL_HOME_Y) {
        drill->position.y += save->riseSpeed;
        if (drill->position.y >= DRILL_HOME_Y) {
            drill->position.y = DRILL_HOME_Y;
            x1_xglSoundEffectNormalID(DRILL_SE_X_MOVE, 0);
        }
        return;
    }

    drill->position.y = DRILL_HOME_Y;
    if (drill->position.x > DRILL_HOME_X) {
        drill->position.x -= save->xReturnSpeed;
        if (drill->position.x <= DRILL_HOME_X) {
            drill->position.x = DRILL_HOME_X;
            x1_xglSoundEffectStopID(DRILL_SE_X_MOVE, 0);
            x1_xglSoundEffectNormalID(DRILL_SE_Z_MOVE, 0);
        }
        DrillShowXEffects(drill);
        return;
    }

    drill->position.x = DRILL_HOME_X;
    DrillEffectDisplay(drill->effectCf[0], 0);
    if (drill->position.z < DRILL_HOME_Z) {
        drill->position.z += save->zReturnSpeed;
        if (drill->position.z >= DRILL_HOME_Z) {
            drill->position.z = DRILL_HOME_Z;
            x1_xglSoundEffectStopID(DRILL_SE_Z_MOVE, 0);
            x1_xglSoundEffectNormalID(DRILL_SE_Z_STOP, 0);
        }
        effect = DrillEffectRestart(drill->drill_z_effect);
        if (effect != 0) {
            effect->position.z = drill->position.z;
        }
        /* The head effect is placed but, unlike the Z move, not restarted or shown. */
        effect = drill->drill_head_effect;
        if (effect != 0) {
            effect->position.x = -4.0f;
            effect->position.y = 1.5f;
            effect->position.z = drill->position.z - 0.5f;
        }
        return;
    }

    drill->actionSub = DRILL_PHASE_STANDBY;
    drill->position.z = DRILL_HOME_Z;
    DrillEffectDisplay(drill->drill_z_effect, 0);
    DrillEffectDisplay(drill->drill_head_effect, 0);
    save->returnCount++;
    if (save->returnLimit == -1) {
        x1_xglSoundEffectStopID(DRILL_SE_Z_MOVE, 0);
        x1_xglSoundEffectStopID(DRILL_SE_X_MOVE, 0);
        x1_CallMethod(x1_drillStandbyMethodName);
        return;
    }
    if (save->returnLimit < save->returnCount) {
        camera = x1_xglStudioGetActiveCamera();
        camera->state = DRILL_CAMERA_STATE_RELEASE;
        x1_GameLoopState.flags &= ~DRILL_GAME_RUNNING;
        drill->actionSub = DRILL_PHASE_POWER_OFF;
        x1_GameLoopState.flags |= DRILL_GAME_ENDED;
        save->hit = 0;
        x1_xglSoundEffectStopID(DRILL_SE_Z_MOVE, 0);
        x1_xglSoundEffectStopID(DRILL_SE_X_MOVE, 0);
        x1_CallMethod(x1_drillEndMethodName);
    } else {
        x1_xglSoundEffectStopID(DRILL_SE_Z_MOVE, 0);
        x1_xglSoundEffectStopID(DRILL_SE_X_MOVE, 0);
        x1_CallMethod(x1_drillStandbyMethodName);
    }
}

/*
 * Clears the camera shake, applies the pad's pitch and yaw input within their limits,
 * and recalculates the camera position.
 */
void x1_DrillCameraControlFunc(MapUnitRecord *drill, StudioCamera *camera) {
    DrillWork *save;
    CameraTravel *travel = &DrillCameraTravel(camera)->travel;
    const XglPadRecord *pad = &x1_PadData[0];
    int pitchStick = pad->axis[DRILL_PAD_PITCH_AXIS];
    int yawStick = pad->axis[DRILL_PAD_YAW_AXIS];

    x1_xglFontDebugPrintf(8, 32, x1_cameraControlText);
    save = &drill->drill;

    camera->state = DRILL_CAMERA_STATE_DRILL;
    travel->angle_delta.x = 0.0f;
    travel->angle_delta.y = 0.0f;
    travel->angle_delta.z = 0.0f;
    travel->place_delta.x = 0.0f;
    travel->place_delta.y = 0.0f;
    travel->place_delta.z = 0.0f;
    travel->angle_velocity.x = 0.0f;
    travel->angle_velocity.y = 0.0f;
    travel->angle_velocity.z = 0.0f;
    travel->place_velocity.x = 0.0f;
    travel->place_velocity.y = 0.0f;
    travel->place_velocity.z = 0.0f;

    if (pitchStick < 0) {
        travel->rotation.y += (pitchStick + pad->axis_dead_zone[DRILL_PAD_PITCH_AXIS]) * 0.00052359881f;
    }
    if (pitchStick > 0) {
        travel->rotation.y += (pitchStick - pad->axis_dead_zone[DRILL_PAD_PITCH_AXIS]) * 0.00052359881f;
    }

    if (yawStick < 0) {
        travel->rotation.x += (yawStick + pad->axis_dead_zone[DRILL_PAD_YAW_AXIS]) * 0.00030000001f;
    }
    if (yawStick > 0) {
        travel->rotation.x += (yawStick - pad->axis_dead_zone[DRILL_PAD_YAW_AXIS]) * 0.00030000001f;
    }

    if (travel->rotation.x > -0.20943953f) {
        travel->rotation.x = -0.20943953f;
    }
    if (travel->rotation.x < -1.5707964f) {
        travel->rotation.x = -1.5707964f;
    }

    if (save->kind == 0) {
        if (travel->rotation.y < 0.0f) {
            travel->rotation.y = 0.0f;
        }
        if (travel->rotation.y > 1.5707964f) {
            travel->rotation.y = 1.5707964f;
        }
    }

    x1_DrillCalcCameraPos(camera);
}

/* Computes the camera position from its yaw (rotation x) and pitch (rotation y) angles. */
void x1_DrillCalcCameraPos(StudioCamera *camera) {
    CameraTravel *travel = &DrillCameraTravel(camera)->travel;
    float radius;

    /* The original constant is 0x3f333334, one unit above the nearest float to 0.7. */
    travel->position.x = 0.70000005f;
    travel->position.y = 0.5f;
    travel->position.z = -17.9f;

    travel->position.y -= x1_xglSin(travel->rotation.x) * 20.0f;
    radius = x1_xglCos(travel->rotation.x) * 15.0f;
    travel->position.x += radius * x1_xglSin(travel->rotation.y);
    travel->position.z += radius * x1_xglCos(travel->rotation.y);
    travel->position.x -= 1.2f;
}

/* Resets the camera angles to the preset selected by cameraPreset, then recalculates its position. */
void x1_DrillResetCameraPos(MapUnitRecord *drill, StudioCamera *camera) {
    camera->state = DRILL_CAMERA_STATE_DRILL;
    if (drill->drill.cameraPreset == 0) {
        DrillCameraTravel(camera)->travel.rotation.x = -0.20943953f;
        DrillCameraTravel(camera)->travel.rotation.y = 1.5707964f;
        DrillCameraTravel(camera)->travel.rotation.z = 0.0f;
        x1_DrillCalcCameraPos(camera);
    } else if (drill->drill.cameraPreset == 1) {
        DrillCameraTravel(camera)->travel.rotation.y = 0.0f;
        DrillCameraTravel(camera)->travel.rotation.x = -0.20943953f;
        DrillCameraTravel(camera)->travel.rotation.z = 0.0f;
        x1_DrillCalcCameraPos(camera);
    } else if (drill->drill.cameraPreset == 2) {
        DrillCameraTravel(camera)->travel.rotation.y = 0.0f;
        DrillCameraTravel(camera)->travel.rotation.x = -1.5707964f;
        DrillCameraTravel(camera)->travel.rotation.z = 0.0f;
        x1_DrillCalcCameraPos(camera);
    }
}

/*
 * Clears the placed rare-item bits and the item event flags, then removes the item
 * units whose item is one of the containers' items.
 */
void x1_DrillResetFlag(MapUnitRecord *drill) {
    DrillWork *save = &drill->drill;
    int i;

    save->flags &= ~DRILL_FLAG_RARE_PLACED_MASK;

    for (i = DRILL_ITEM_FIRST; i < DRILL_RARE_ITEM_FIRST; i++) {
        x1_xglFlagsSet1(DRILL_ITEM_FLAG_BASE + i, 0);
    }

    for (i = 0; i < MAP_UNIT_COUNT; i++) {
        MapUnitRecord *unit = &x1_MapUnit[i];

        if (unit->serial == DRILL_ITEM_UNIT_ID || unit->serial == DRILL_ITEM_SYMBOL_UNIT_ID) {
            if ((u32)(unit->uwamono.itemNo - DRILL_ITEM_FIRST) < DRILL_ITEM_RESET_COUNT) {
                unit->serial = -1;
                unit->update = 0;
            }
        }
    }
}

/*
 * Checks the drill's tip against the containers. A hit container is marked and gets
 * the effect of its group. When no container is hit, the enemies are checked.
 */
void x1_DrillHitCheck(MapUnitRecord *drill) {
    DrillWork *save = &drill->drill;
    Vector4 *position = &drill->position;
    int hit;
    MapUnitRecord *container;

    hit = x1_HitCheckContainerPosSize(position, drill->slot, save->hitRadius);
    if (hit != -1) {
        container = &x1_MapUnit[hit];
        container->uwamono.signal = 1;
        save->hitCount++;
        if ((u16)(container->serial - DRILL_CONTAINER_FIRST) < DRILL_CONTAINER_GROUP0_COUNT) {
            x1_sefCreateEffectCf(1752, 0, 0);
        } else if ((u16)(container->serial - DRILL_CONTAINER_GROUP1_FIRST) < DRILL_CONTAINER_GROUP1_COUNT) {
            x1_sefCreateEffectCf(1753, 0, 0);
        } else if ((u16)(container->serial - DRILL_CONTAINER_GROUP2_FIRST) < DRILL_CONTAINER_GROUP2_COUNT) {
            x1_sefCreateEffectCf(1754, 0, 0);
        }
    } else {
        x1_HitCheckEnemy(position, save->hitRadius);
    }
}

/*
 * The probe of the container hit check: an actor record of which the hit test reads only
 * the position and the body radius. The original filled the two members of a record on
 * its stack.
 */
static Actor sDrillProbe;

/*
 * Returns the index of the first active container unit, other than slot and not yet
 * hit, that overlaps the sphere at position, or -1.
 */
int x1_HitCheckContainerPosSize(Vector4 *position, int slot, float radius) {
    int i;

    sDrillProbe.position = *position;
    sDrillProbe.body_radius = radius;
    for (i = 0; i < MAP_UNIT_COUNT; i++) {
        MapUnitRecord *unit = &x1_MapUnit[i];

        if (unit->serial == -1) {
            continue;
        }
        if (unit->uwamono.signal != 0) {
            continue;
        }
        if (i == slot) {
            continue;
        }
        if (unit->uwamono.shape == 0) {
            continue;
        }
        if ((unit->flags & MAP_UNIT_ACTIVE) == 0) {
            continue;
        }
        if (x1_HitCheckMapUnitPosAt(&sDrillProbe, unit) != 0) {
            return i;
        }
    }
    return -1;
}

/*
 * Finds the first visible enemy below position that is within reach of it, hides it,
 * freezes it and calls its broken method. Returns its index, or -1. The enemy's work
 * entry (value_0c) holds its height.
 */
int x1_HitCheckEnemy(Vector4 *position, float radius) {
    int i;

    for (i = 0; i < DRILL_ACTOR_COUNT; i++) {
        Actor *target = &x1_actor[i];

        if (target->inUseId == 0) {
            continue;
        }
        if ((target->flags & DRILL_ACTOR_HIDDEN) != 0) {
            continue;
        }
        /* The original read the work entry of the actor's number without a bound. */
        if (target->number < 16 &&
            target->position.y + x1_enepc[target->number].value_0c < position->y) {
            continue;
        }
        if (target->position.y < position->y) {
            continue;
        }
        if (x1_CheckDist2D(position, &target->position) < radius + target->body_radius) {
            target->flags |= DRILL_ACTOR_HIDDEN;
            x1_sefCreateEffectCf(DRILL_EFFECT_ENEMY_HIT, &target->position, 0);
            x1_xglSoundEffectNormalID(DRILL_SE_ENEMY_HIT, 0);
            x1_Enemy_Command_Freeze(target, 1);
            x1_CallMethod_I(x1_enemyBrokenMethodName, target->args.methodArg);
            return i;
        }
    }
    return -1;
}

const char x1_initDrillDebugFormat[32] = "InitDrill D1=%d D2=%d D3=%d\n";

const char x1_setContainerFormat[] = "SetContainer\n";

/* JP: うーくんボールに%dのレアアイテムが入った\n
 * EN: Rare item %d was placed in the U-kun Ball.\n */
const char x1_rareItemPlacedFormat[48] =
    "\244\246\241\274\244\257\244\363\245\334\241\274\245\353\244\313%"
    "d\244\316\245\354\245\242\245\242\245\244\245\306\245\340\244\254\306\376\244\303\244\277\n";

const char x1_drillTimeoverMethodName[16] = "drill_timeover";

const char x1_drillPowerOffText[16] = "DRILL POWEROFF";

const char x1_drillStopText[16] = "DRILL STOP";

const char x1_drillStandbyText[16] = "DRILL STANDBY";

const char x1_drillStopMethodName[16] = "drill_stop";

const char x1_drillZMoveText[] = "DRILL ZMOVE";

const char x1_drillZStandbyText[] = "DRILL ZSTANDBY";

const char x1_drillXMoveText[] = "DRILL XMOVE";

const char x1_drillCrashFormat[] = "DRILL CRASH %2d";

const char x1_drillReturnText[] = "DRILL RETURN";

const char x1_drillStandbyMethodName[] = "drill_stanby";

const char x1_drillEndMethodName[] = "drill_end";

const char x1_cameraControlText[16] = "CAMERA CONTROL";

/* Text: {proportional 0} */
char x1_drillTextControl[8] = "\025\002\004";

char x1_enemyBrokenMethodName[8] = "broken";

short x1_Times = 0;

short x1_NowTester = 0;
