#include "common.h"
#include "shared.h"
#include "main/xgl_cd.h"
#include "main/Undulate.h"
#include "enemy_system_init.h"
#include "main/enemy_system_init.h"
#include "main/game_loop_state.h"
#include "zohar/zlog.h"
#include "x1_item_key.h"

#define ENEMY_INITIAL_MOTION_ID 30

/* Ids outside 0x4000..0x4805 get the extra locator flags. */
#define ENEMY_LOCATOR_ID_BASE 0x4000
#define ENEMY_LOCATOR_ID_COUNT 0x806U
#define ENEMY_EXTRA_LOCATOR_FLAGS 0x1001b

typedef struct EnemyPresetPathPrefix {
    char bytes[15];
} EnemyPresetPathPrefix;

typedef struct EnemyPresetPathParts {
    EnemyPresetPathPrefix prefix;
    char suffix[241];
} EnemyPresetPathParts;

typedef union EnemyPresetPathStorage {
    EnemyPresetPathParts parts;
    char bytes[256];
} EnemyPresetPathStorage;

extern const char x1_enemyDatSuffix[];

const char x1_enemyDataPath[24] = "data\\matumoto\\enemy.dat";

const char x1_enemySplinePath[32] = "data\\matumoto\\spline.dat";

const char x1_enemyBikkuriLexPath[32] = "data\\matumoto\\bikkuri.lex";

const char x1_enemyHatenaLexPath[32] = "data\\matumoto\\hatena.lex";

const char x1_enemyMaruLexPath[24] = "data\\matumoto\\maru.lex";

const char x1_enemySikakuLexPath[32] = "data\\matumoto\\sikaku.lex";

const EnemyPresetPathPrefix x1_enemyPresetPathPrefix = {"data\\matumoto\\"};

/* JP: 初期化していない
 * EN: Not initialized */
const char x1_PauseMenuPageEnemyNotInitializedText[17] =
    "\275\351\264\374\262\275\244\267\244\306\244\244\244\312\244\244";

/* JP: 警戒中：ポーズ
 * EN: On alert: pose */
const char x1_PauseMenuPageEnemyAlertPoseText[15] = "\267\331\262\374\303\346\241\247\245\335\241\274\245\272";

/* JP: 警戒中：威嚇
 * EN: On alert: intimidation */
const char x1_PauseMenuPageEnemyAlertIntimidationText[13] = "\267\331\262\374\303\346\241\247\260\322\263\305";

/* JP: 警戒中：回転
 * EN: On alert: turning */
const char x1_PauseMenuPageEnemyAlertTurningText[13] = "\267\331\262\374\303\346\241\247\262\363\305\276";

/* JP: 警戒中：ルート移動
 * EN: On alert: moving along route */
const char x1_PauseMenuPageEnemyAlertPatrolText[19] =
    "\267\331\262\374\303\346\241\247\245\353\241\274\245\310\260\334\306\260";

/* JP: ユニーク動作
 * EN: Unique action */
const char x1_PauseMenuPageEnemyUniqueActionText[13] = "\245\346\245\313\241\274\245\257\306\260\272\356";

/* JP: 爆発ダメージ中
 * EN: Taking explosion damage */
const char x1_PauseMenuPageEnemyExplosionDamageText[15] = "\307\372\310\257\245\300\245\341\241\274\245\270\303\346";

/* JP: 電撃ダメージ中
 * EN: Taking electric shock damage */
const char x1_PauseMenuPageEnemyElectricDamageText[15] = "\305\305\267\342\245\300\245\341\241\274\245\270\303\346";

/* JP: 封印ダメージ中
 * EN: Taking seal damage */
const char x1_PauseMenuPageEnemySealDamageText[15] = "\311\365\260\365\245\300\245\341\241\274\245\270\303\346";

/* JP: ルート上を逃亡
 * EN: Fleeing along route */
const char x1_PauseMenuPageEnemyFleeRouteText[15] = "\245\353\241\274\245\310\276\345\244\362\306\250\313\264";

/* JP: ルート上を追跡
 * EN: Pursuing along route */
const char x1_PauseMenuPageEnemyPursueRouteText[15] = "\245\353\241\274\245\310\276\345\244\362\304\311\300\327";

/* Reads the enemy data, spline and lex files into consecutive areas of the work buffer. */
void x1_Enemy_SystemInit(void) {
    x1_AdrsEnemyPreset = x1_WorkEnd;
    x1_GameLoopState.event_sub_id = 0;
    x1_WorkEnd += x1_xglCdReadFile(x1_enemyDataPath, x1_WorkEnd, 0, 0);

    x1_AdrsEnemySpline = x1_WorkEnd;
    x1_WorkEnd += x1_xglCdReadFile(x1_enemySplinePath, x1_WorkEnd, 0, 0);

    x1_AdrsEnemyExclamation = x1_WorkEnd;
    x1_WorkEnd += x1_xglCdReadFile(x1_enemyBikkuriLexPath, x1_WorkEnd, 0, 0);

    x1_AdrsEnemyQuestion = x1_WorkEnd;
    x1_WorkEnd += x1_xglCdReadFile(x1_enemyHatenaLexPath, x1_WorkEnd, 0, 0);

    x1_AdrsEnemySphere = x1_WorkEnd;
    x1_WorkEnd += x1_xglCdReadFile(x1_enemyMaruLexPath, x1_WorkEnd, 0, 0);

    x1_AdrsEnemySquare = x1_WorkEnd;
    x1_WorkEnd += x1_xglCdReadFile(x1_enemySikakuLexPath, x1_WorkEnd, 0, 0);
}

/* Reads the preset file data\matumoto\<preset_name>.dat into `buffer`; returns the read result. */
int x1_Enemy_LoadPreset(void *buffer, const char *preset_name) {
    EnemyPresetPathStorage path;

    path.parts.prefix = x1_enemyPresetPathPrefix;
    memset(path.parts.suffix, 0, sizeof(path.parts.suffix));
    strcat(path.bytes, preset_name);
    strcat(path.bytes, x1_enemyDatSuffix);
    x1_AdrsEnemyPreset = buffer;
    return x1_xglCdReadFile(path.bytes, buffer, 0, 0);
}

/* Appends a point to the spline of enemy `number`. */
void x1_TM_Script_Spline_Add(int number, float x, float y, float z) {
    EnemyWorkEntry *work = &x1_enepc[number];
    short point = work->spline_point_count;

    work->spline_point_count++;
    work->spline_points[point].x = x;
    work->spline_points[point].y = y;
    work->spline_points[point].z = z;
    work->spline_points[point].w = 1.0f;
}

/*
 * Initializes the enemy actor for `number` with its default parameters and returns it.
 * A negative `number` takes the first free actor slot; returns 0 when none is free.
 *
 * The enemy work records exist for the first ENEMY_COUNT actor slots only. The
 * original took any free slot of the 64 and wrote the record of a slot past the
 * sixteenth over the data that follows enepc; here the search stays within the
 * slots that have a record, and a slot without one is refused.
 */
Actor *x1_ACT_createEnemy(int number, int id) {
    Actor *enemy;
    EnemyParams *params;
    EnemyWorkEntry *work;
    short i;
    short j;
    short k;

    /* A negative number searches for an actor slot whose id is 0. */
    if (number < 0) {
        for (i = 0; i < ENEMY_COUNT; i++) {
            if (x1_actor[i].inUseId == 0) {
                number = i;
                break;
            }
        }
        if (number < 0) {
            zlog_write(zlog_channel("x1.enemy"), ZLOG_WARN, "no free actor slot with an enemy record for enemy id %#x", id);
            return 0;
        }
    }
    if (number >= ENEMY_COUNT) {
        zlog_write(zlog_channel("x1.enemy"), ZLOG_WARN, "actor slot %d has no enemy record (enemy id %#x)", number, id);
        return 0;
    }

    enemy = &x1_actor[number];
    params = &enemy->enemy;
    /* The slot holds a new actor: its models get keys of their own. */
    x1_key_born(X1_KEY_ACTOR, number);

    enemy->number = number;
    enemy->inUseId = id;
    work = &x1_enepc[enemy->number];
    params->route_step_length = 15.0f;
    params->preset_index = -1;
    params->route_value_count = 0;
    params->threat_duration = 20;
    params->stiff_duration = 30;
    params->pause_interval = 4;
    params->chase_distance = 10.0f;
    params->sight_distance = 4.0f;
    params->move_speed = 0.15f;
    params->chase_speed = 0.07f;
    params->turn_duration = 25;
    params->threat_interval = 4;
    params->wall_attribute = 0;
    work->route_point_count = 0;
    params->sight_angle = 90.0f;
    /* The original stores move_kind as a halfword. */
    params->move_kind = ENEMY_MOVE_WANDER_A;
    params->unmodeled_2b = 0;
    work->initial_motion_id = ENEMY_INITIAL_MOTION_ID;
    work->locator_start_frame = 5;
    params->hearing_distance = 10.0f;
    params->homing_value_count = 0;
    params->locator_distance = 4.0f;
    params->body_radius = 0.35f;
    work->homing_count = 0;
    params->value_108 = 1.0f;
    work->locator_end_frame = 25;
    params->ex_motion_resource = -1;
    params->value_120 = 0;
    params->event_type = -1;
    work->escape_target.scale_frame = -1;
    work->escape_target.scale = 1.0f;
    for (i = 0; i < ENEMY_HOMING_MAX; i++) {
        work->homing_neighbour_count[i] = 0;
        for (k = 0; k < ENEMY_HOMING_NEIGHBOURS; k++) {
            work->homing_neighbours[i][k] = -1;
        }
    }
    work->homing_count = 0;
    work->encounter_side = -1;
    work->spline_parameter = 0;
    work->fast_point_count = 0;
    work->chase_frame = 0;
    work->chase_frame_limit = 0;
    enemy->flags |= ACTOR_FLAG_COLLIDABLE;
    work->mark = 0;
    work->mark_timer = 0;
    enemy->flags |= 0x20000;
    enemy->flags |= 0x40000000;
    work->target_number = x1_GameLoopState.controlled_actor->number;
    enemy->look_at_timer = 0;
    enemy->look_at_target = -1;
    params->default_motion_table[1] = MOTION_ID_WALK;
    params->default_motion_table[2] = MOTION_ID_RUN;
    params->default_motion_table[0] = MOTION_ID_IDLE;
    work->freeze_state = ENEMY_FREEZE_RELEASE;
    params->default_motion_table[4] = 0;
    params->default_motion_table[5] = 0;
    params->default_motion_table[3] = MOTION_BLEND_DEFAULT;
    params->default_motion_table[6] = 0;
    params->encounter_event_flags = 0;
    work->post_talk_flags = 0;
    work->state_flags = 0;
    work->turn_lock = 0;
    work->stiff_flag = 0;
    params->value_2c4 = 0;
    work->encount_lock = 0;
    params->value_2c0 = 0;
    params->locator_flags = 0;
    if ((unsigned short)enemy->inUseId - ENEMY_LOCATOR_ID_BASE >= ENEMY_LOCATOR_ID_COUNT) {
        params->locator_flags = ENEMY_EXTRA_LOCATOR_FLAGS;
    }
    work->turn.frame = -1;
    work->sac_move.frame = -1;
    work->turn.duration = 0;
    work->sac_move.duration = 0;
    x1_UnduParamInit(&enemy->ground_query);
    work->applied_light_level = ENEMY_LIGHT_LEVEL_FULL;
    params->gravity_mode = 0;
    enemy->update = x1_ACT_updateEnemy;
    enemy->flags |= 0x20;
    params->light_level = ENEMY_LIGHT_LEVEL_FULL;
    for (i = 0; i < 4; i++) {
        params->linked_actors[i] = -1;
    }
    work->stiff_effect = 0;
    for (i = 0; i < ACTOR_EFFECT_SLOT_COUNT; i++) {
        enemy->effects[i] = 0;
    }
    enemy->effect_timer = -1;
    enemy->effect_slot = 0;
    x1_DataSpline = x1_AdrsEnemySpline;
    work->casts_shadow = 0;
    /* Clear the 256 x 4 action and motion tables. */
    for (j = 0; j < 256; j++) {
        for (i = 0; i < 4; i++) {
            work->action_motion_table[j][i] = -1;
            work->motion_id_table[j][i] = 0;
        }
    }
    for (i = 0; i < 8; i++) {
        params->monster_set_numbers[i] = -1;
    }
    work->sense_block_timer = 0;
    work->action = ENEMY_ACT_INIT;
    x1_AdrsEnemy = (EnemyPreset *)((char *)x1_AdrsEnemyPreset + ENEMY_PRESET_HEADER_SIZE);
    return enemy;
}

/* Defined here, not with the data above: moving it before the functions that use it changes the original code or data
 * order. */
const char x1_enemyDatSuffix[8] = ".dat";
