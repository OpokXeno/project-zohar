#include "common.h"
#include "pause_menu_page_enemy.h"
#include "main/pause_menu_page_enemy.h"
#include "main/game_loop_state.h"
#include "quadword.h"
#include "x1_item_key.h"

extern UnduParam x1_UnduTemp;

short x1_DebugActor = 0;

static short Page_0 = 0;

/* JP: 発見
 * EN: Discovered */
const char x1_discoveredText[5] = "\310\257\270\253";

/* JP: 追跡中
 * EN: Chasing */
const char x1_chasingText[7] = "\304\311\300\327\303\346";

/* JP: 硬直
 * EN: Stiffen */
const char x1_stiffenText[5] = "\271\305\304\276";

/* JP: 帰巣
 * EN: Return home */
const char x1_returnHomeText[5] = "\265\242\301\343";

/* JP: 触手中
 * EN: Tentacle active */
const char x1_tentacleActiveText[7] = "\277\250\274\352\303\346";

/* JP: ぬる
 * EN: Null */
const char x1_pauseMenuPageEnemyNullText[5] = "\244\314\244\353";

/* JP: 触手
 * EN: Tentacle */
const char x1_tentacleText[5] = "\277\250\274\352";

/* JP: 警備員
 * EN: Guard */
const char x1_guardText[7] = "\267\331\310\367\260\367";

/* JP: 門番
 * EN: Gatekeeper */
const char x1_gatekeeperText[5] = "\314\347\310\326";

/* JP: ルート
 * EN: Route */
const char x1_routeText[7] = "\245\353\241\274\245\310";

/* JP: 往復
 * EN: Round trip */
const char x1_roundTripText[5] = "\261\375\311\374";

/* JP: 壁
 * EN: Wall */
const char x1_wallText[3] = "\312\311";

/* JP: 浮遊
 * EN: Float */
const char x1_floatText[5] = "\311\342\315\267";

/* JP: 逃亡
 * EN: Flee */
const char x1_fleeText[5] = "\306\250\313\264";

/* JP: ぬる
 * EN: Null */
const char x1_locatorNullText[7] = "\244\314\244\353\241\241";

/* JP: ／Ｂ
 * EN: / B */
const char x1_locatorSlashBText[7] = "\241\277\243\302\241\241";

/* JP: ／Ｔ
 * EN: / T */
const char x1_locatorSlashTText[7] = "\241\277\243\324\241\241";

/* JP: ●Ｂ
 * EN: (B) */
const char x1_locatorParenBText[7] = "\241\374\243\302\241\241";

/* JP: ■Ｂ中
 * EN: [B] active */
const char x1_locatorBracketBActiveText[7] = "\242\243\243\302\303\346";

/* JP: ■Ｂ
 * EN: [B] */
const char x1_locatorBracketBText[7] = "\242\243\243\302\241\241";

/* JP: ■Ｔ
 * EN: [T] */
const char x1_locatorBracketTText[7] = "\242\243\243\324\241\241";

/* JP: ヌル
 * EN: Null */
const char x1_locatorNoneText[7] = "\245\314\245\353\241\241";

/* JP: 北↑
 * EN: North Up */
const char x1_directionNorthUpText[5] = "\313\314\242\254";

/* JP: 東→
 * EN: East Right */
const char x1_directionEastRightText[5] = "\305\354\242\252";

/* JP: 南↓
 * EN: South Down */
const char x1_directionSouthDownText[5] = "\306\356\242\255";

/* JP: 西←
 * EN: West Left */
const char x1_directionWestLeftText[5] = "\300\276\242\253";

/* JP: 通常
 * EN: Normal */
const char x1_freezeNormalText[5] = "\304\314\276\357";

static inline int printEnemyCounters(int y, const char *format, int current, int limit) {
    x1_xglFontDebugPrintf(8, y, format, current, limit);
    return y + 12;
}

static inline void printEnemyFinalCounters(int y, const char *format, int current, int limit) {
    x1_xglFontDebugPrintf(8, y, format, current, limit);
}

static inline int printEnemyCounter(int y, const char *format, int count) {
    x1_xglFontDebugPrintf(8, y, format, count);
    return y + 12;
}

static inline int printEnemyAction(int y, int action, const char *label, int hit_count, int hit_limit) {
    x1_xglFontDebugPrintf(8, y, ENEMY_MODE_FORMAT, action, label, hit_count, hit_limit);
    return y + 12;
}

static inline int printEnemyPause(int y, int pause_kind, const char *label) {
    x1_xglFontDebugPrintf(8, y, ENEMY_TYPE_FORMAT, pause_kind, label);
    return y + 12;
}

static inline int printEnemyFreeze(int y, int freeze_state, const char *label) {
    x1_xglFontDebugPrintf(8, y, ENEMY_FREEZE_FORMAT, freeze_state, label);
    return y + 12;
}

static inline int printEnemyHiddenUnit(int y, int hidden_unit) {
    x1_xglFontDebugPrintf(8, y, ENEMY_HIDDEN_UNIT_FORMAT, hidden_unit);
    return y + 12;
}

static inline int printEnemyFlag(int y, const char *format, int value, const char *label) {
    x1_xglFontDebugPrintf(8, y, format, value, label);
    return y + 12;
}

static inline int printEnemyLookAt(int y, const EnemyWorkEntry *enemy, const Actor *selected) {
    const char *height_format = ENEMY_HEIGHT_LOOK_AT_FORMAT;
    double display_height = enemy->value_0c;
    x1_xglFontDebugPrintf(8, y, height_format, display_height, selected->look_at_timer, selected->look_at_target);
    return y + 12;
}

static inline int printEnemyTerritoryID(int y, int index, unsigned long long id) {
    x1_xglFontDebugPrintf(8, y, ENEMY_MOVE_ID_FORMAT, index, id);
    return y + 12;
}

static inline int printEnemyMark(int y, int mark, const char *label) {
    x1_xglFontDebugPrintf(8, y, ENEMY_MARK_KIND_FORMAT, mark, label);
    return y + 12;
}

static inline int printLocatorHeaderRow(int y, int index, const char *const *label, double first_component,
                                        double third_component, double fourth_component) {
    x1_xglFontDebugPrintf(0, y, ENEMY_LOCATOR_ROW_FORMAT, index, first_component, third_component, fourth_component,
                       *label);
    return y + 12;
}

static inline int printEnemyMotion(int y, int row, int slot, int motion, int motion_id) {
    x1_xglFontDebugPrintf(8, y, ENEMY_MOTION_FRAME_FORMAT, row, slot, motion, motion_id);
    return y + 10;
}

static inline int printEnemyPointSummary(int y, int parameter, int spline_count, int point_count) {
    x1_xglFontDebugPrintf(8, y, ENEMY_SPLINE_SUMMARY_FORMAT, parameter, spline_count * 128, point_count);
    return y + 12;
}

static inline int printEnemySplineSummary(int y, int parameter, int count) {
    return printEnemyPointSummary(y, parameter, count, count);
}

static inline int printEnemyHeading(int x, int y, const char *format) {
    x1_xglFontDebugPrintf(x, y, format);
    return y + 24;
}

static inline int printEnemySound(int y, int slot, int sound_effect) {
    x1_xglFontDebugPrintf(8, y, ENEMY_SOUND_SLOT_FORMAT, slot, sound_effect);
    return y + 12;
}

static inline int printEnemySplinePoint(int y, int row, double position_x, double position_y, double position_z) {
    x1_xglFontDebugPrintf(8, y, ENEMY_SPLINE_POINT_FORMAT, row, position_x, position_y, position_z);
    return y + 10;
}

static inline void printEnemyPageHeader(const EnemyWorkEntry *enemy) {
    if (x1_FLAG_FRAME_60 == FRAME_60_MODE_60)
        x1_xglFontDebugPrintf(8, 0x18, DEBUG_WELCOME_60FRAME_TEXT);
    if (x1_FLAG_FRAME_60 == FRAME_60_MODE_30_DEBUG)
        x1_xglFontDebugPrintf(8, 0x18, DEBUG_MODE_30FRAME_TEXT);
    x1_xglFontDebugPrintf(0, 0, PAGE_HEADER_FORMAT, Page_0, x1_DebugActor, enemy->event_type);
}

static inline int wrappedEnemyDebugPage(int page, int increment) {
    return (page + increment) % ENEMY_PAGE_COUNT;
}

/*
 * Enemy debug page for DebugActor. Pad input changes the page, the debug actor
 * and the frame-60 mode, then the page selected by Page_0 is printed.
 */
void x1_PauseMenuPageEnemy(void) {
    /* The record of an actor without an enemy record. */
    static const EnemyWorkEntry noEnemy;
    const Actor *selected = &x1_actor[x1_DebugActor];
    /* The page reads the enemy record by the actor's slot number, and only the first 16 actors
     * have one. The original read behind the table for the others and printed what lay there,
     * and its labels came from tables indexed by those bytes. The page shows an empty record
     * for them. */
    const EnemyWorkEntry *enemy = selected->number < ENEMY_COUNT ? &x1_enepc[selected->number] : &noEnemy;
    const EnemyParams *parameters = &selected->enemy;
    int line_spacing;
    short y;
    short row;
    short column;
    unsigned short id;
    const char *actor_labels[17] = {x1_PauseMenuPageEnemyNotInitializedText,
                                    x1_PauseMenuPageEnemyAlertPoseText,
                                    x1_PauseMenuPageEnemyAlertIntimidationText,
                                    x1_PauseMenuPageEnemyAlertTurningText,
                                    x1_PauseMenuPageEnemyAlertPatrolText,
                                    x1_discoveredText,
                                    x1_chasingText,
                                    x1_stiffenText,
                                    x1_returnHomeText,
                                    x1_PauseMenuPageEnemyUniqueActionText,
                                    x1_tentacleActiveText,
                                    x1_PauseMenuPageEnemyExplosionDamageText,
                                    x1_PauseMenuPageEnemyElectricDamageText,
                                    x1_PauseMenuPageEnemySealDamageText,
                                    x1_PauseMenuPageEnemyFleeRouteText,
                                    x1_PauseMenuPageEnemyPursueRouteText,
                                    0};
    const char *pause_labels[14] = {x1_pauseMenuPageEnemyNullText,
                                    ENEMY_NORMAL_MODE_LABEL,
                                    x1_tentacleText,
                                    ENEMY_ROUTE_TENTACLE_MODE_LABEL,
                                    ENEMY_ROUND_TRIP_TENTACLE_MODE_LABEL,
                                    x1_guardText,
                                    x1_gatekeeperText,
                                    ENEMY_TENTACLE_GATE_MODE_LABEL,
                                    x1_routeText,
                                    x1_roundTripText,
                                    x1_wallText,
                                    x1_floatText,
                                    x1_fleeText,
                                    ENEMY_ROUTE_CHASE_MODE_LABEL};
    const char *locator_labels[14] = {x1_locatorNullText,
                                      x1_locatorSlashBText,
                                      x1_locatorSlashTText,
                                      x1_locatorParenBText,
                                      x1_locatorBracketBActiveText,
                                      x1_locatorBracketBText,
                                      x1_locatorBracketTText,
                                      x1_locatorNoneText,
                                      0,
                                      0,
                                      0,
                                      0,
                                      0,
                                      0};
    const char *direction_labels[4] = {x1_directionNorthUpText, x1_directionEastRightText, x1_directionSouthDownText,
                                       x1_directionWestLeftText};
    const char *freeze_labels[4] = {x1_freezeNormalText, ENEMY_ALGORITHM_STOP_LABEL, ENEMY_FULL_STOP_LABEL,
                                    ENEMY_FULL_STOP_CHR_LABEL};
    const char *mark_labels[3] = {x1_pauseMenuPageEnemyNullText, ENEMY_SURPRISE_MARK_LABEL, ENEMY_QUESTION_MARK_LABEL};
    const char *boolean_labels[2] = {BOOLEAN_NO_LABEL, BOOLEAN_YES_LABEL};
    const char *route_labels[2] = {/* JP: スプライン
                                    * EN: Spline */
                                   ENEMY_STRAIGHT_LINE_LABEL, "\245\271\245\327\245\351\245\244\245\363"};
    DoublewordAlignedVector4 final_target;

    /* Pad input: up/down change the page, left/right change the debug actor, start cycles the frame-60 mode. */
    if (x1_PadData.half_2a & PAD_UP)
        Page_0 = wrappedEnemyDebugPage(Page_0, ENEMY_PAGE_COUNT - 1);
    if (x1_PadData.half_2a & PAD_DOWN)
        Page_0 = wrappedEnemyDebugPage(Page_0, 1);
    line_spacing = 12;
    if (x1_PadData.half_2a & PAD_LEFT) {
        for (column = ACTOR_COUNT - 1; column > 0; --column) {
            short actor_index = (x1_DebugActor + column) % ACTOR_COUNT;
            if (x1_actor[actor_index].inUseId > 0) {
                x1_DebugActor = actor_index;
                break;
            }
        }
    }
    if (x1_PadData.half_2a & PAD_RIGHT) {
        for (column = 1; column < ACTOR_COUNT; ++column) {
            short actor_index = (x1_DebugActor + column) % ACTOR_COUNT;
            if (x1_actor[actor_index].inUseId > 0) {
                x1_DebugActor = actor_index;
                break;
            }
        }
    }
    if (x1_PadData.half_2a & PAD_START) {
        x1_FLAG_FRAME_60 = (x1_FLAG_FRAME_60 + 1) % FRAME_60_MODE_COUNT;
        x1_Vibration_Set_Strong(DEBUG_VIBRATION_STRENGTH, 0, DEBUG_VIBRATION_FRAMES);
    }
    printEnemyPageHeader(enemy);
    y = line_spacing;
    /* Actor kind 1 shows only the suspected-face heading; other actors show the page for Page_0. */
    if (x1_actor[x1_DebugActor].kind == 1) {
        y = printEnemyHeading(0x60, y, ENEMY_SUSPECTED_FACE_TEXT);
    } else {
        switch (Page_0) {
        case ENEMY_PAGE_MOVE: {
            const Vector4 *position = &selected->position;
            {
                Vector4 sample = *position;

                x1_UnduParamInit(&x1_UnduTemp);
                x1_UnduTemp.header = x1_UnduDataGetHeader(enemy->map_index, 0x8000);
                x1_UnduCheck(&sample.x, 0, &x1_UnduTemp);
            }
            {
                const char *position_format = ENEMY_CURRENT_POSITION_FORMAT;
                x1_xglFontDebugPrintf(0x60, y, ENEMY_MOVE_HEADING_TEXT);
                y += 24;
                {
                    double position_x = position->x;
                    x1_xglFontDebugPrintf(8, y, position_format, position_x, selected->position.y, selected->position.z);
                }
                y += 12;
                x1_xglFontDebugPrintf(8, y, ENEMY_PLANNED_OFFSET_FORMAT, enemy->goback_vector.x,
                                   enemy->goback_vector.y, enemy->goback_vector.z);
            }
            y += line_spacing;
            x1_xglFontDebugPrintf(8, y, ENEMY_TARGET_POINT_FORMAT, enemy->step_limit.x, enemy->step_limit.y,
                               enemy->step_limit.z);
            y += line_spacing;
            x1_xglFontDebugPrintf(8, y, ENEMY_INERTIA_FORMAT, enemy->drift_vector.x, enemy->drift_vector.y,
                               enemy->drift_vector.z);
            y += line_spacing;
            x1_xglFontDebugPrintf(8, y, ENEMY_ROTATION_ANGLE_FORMAT, selected->rotation.y, selected->target_angle);
            y += line_spacing;
            x1_xglFontDebugPrintf(8, y, ENEMY_MOVE_SPEED_DISTANCE_FORMAT, parameters->move_speed,
                               parameters->route_step_length);
            y += line_spacing;
            x1_xglFontDebugPrintf(8, y, ENEMY_SIGHT_DISTANCE_ANGLE_FORMAT, parameters->sight_distance,
                               parameters->sight_angle);
            y += line_spacing;
            x1_xglFontDebugPrintf(8, y, ENEMY_CHASE_SPEED_HEARING_FORMAT, parameters->chase_speed,
                               parameters->hearing_distance);
            y += line_spacing;
            x1_xglFontDebugPrintf(8, y, ENEMY_GIVE_UP_DISTANCE_TIME_FORMAT, parameters->chase_distance,
                               enemy->chase_frame_limit);
            {
                y += line_spacing;
                final_target = enemy->last_player_position.vector;
                x1_xglFontDebugPrintf(8, y, ENEMY_FINAL_TARGET_SIZE_FORMAT, &final_target, selected->body_radius);
            }
            y += line_spacing;
            x1_xglFontDebugPrintf(8, y, ENEMY_AREA_ID_FORMAT, enemy->wall_attribute, enemy->map_index);
            y += line_spacing;
            x1_xglFontDebugPrintf(8, y, ENEMY_ATTRIBUTE_ID_FORMAT, enemy->wall_attribute,
                               x1_Get_Attr(position, enemy->map_index, 0));
            y += line_spacing;
            x1_xglFontDebugPrintf(8, y, ENEMY_ATTRIBUTE_ID_FORMAT, enemy->wall_attribute,
                               x1_Get_Attr(position, enemy->map_index, 0x10));
            y += line_spacing;
            {
                int territory_index = enemy->wall_attribute;
                y = printEnemyTerritoryID(y, territory_index, x1_EneTerritoryID[territory_index]);
            }
            id = selected->inUseId;
            if ((unsigned int)id - ENEMY_IN_USE_ID_BASE < ENEMY_IN_USE_ID_COUNT)
                x1_xglFontDebugPrintf(0xc0, 0xa4, ENEMY_TITLE_TEXT);
            else
                x1_xglFontDebugPrintf(0xc0, 0xa4, ENEMY_NPC_LABEL);
            break;
        }
        case ENEMY_PAGE_STATE:
            y = printEnemyHeading(0x60, y, ENEMY_STATE_HEADING_TEXT);
            if (selected->number != 0) {
                int pause_kind = enemy->pause_kind;
                const char *pause_label = pause_labels[pause_kind];
                y = printEnemyPause(y, pause_kind, pause_label);
            }
            {
                int action = enemy->action;
                int hit_limit = enemy->hit_limit;
                int hit_count = enemy->hit_count;
                const char *action_label = actor_labels[action];
                y = printEnemyAction(y, action, action_label, hit_count, hit_limit);
            }
            {
                int freeze_state = enemy->freeze_state;
                y = printEnemyFreeze(y, freeze_state, freeze_labels[freeze_state]);
            }
            x1_xglFontDebugPrintf(8, y, ENEMY_STOP_CAUSE_FORMAT, enemy->drift_vector.x, enemy->drift_vector.y,
                               enemy->drift_vector.z);
            y += line_spacing;
            y = printEnemyHiddenUnit(y, enemy->hidden_unit);
            x1_xglFontDebugPrintf(8, y, ENEMY_COUNTER_HEADER_TEXT);
            y += line_spacing;
            y = printEnemyCounters(y, ENEMY_RIGID_COUNTERS_FORMAT, parameters->stiff_duration,
                                   parameters->pause_interval);
            y = printEnemyCounters(y, ENEMY_THREAT_COUNTERS_FORMAT, parameters->threat_duration,
                                   parameters->threat_interval);
            y = printEnemyCounter(y, ENEMY_TURN_COUNT_FORMAT, enemy->value_4c);
            y = printEnemyCounter(y, ENEMY_EXPLOSION_COUNT_FORMAT, enemy->stiff_timer);
            y = printEnemyCounter(y, ENEMY_ELECTRIC_COUNT_FORMAT, enemy->elec_timer);
            y = printEnemyCounter(y, ENEMY_FALL_COUNT_FORMAT, enemy->status_4_timer);
            y = printEnemyLookAt(y, enemy, selected);
            x1_xglFontDebugPrintf(8, y, ENEMY_SIGHT_POSITION_FORMAT, enemy->lookat_position.x, enemy->lookat_position.y,
                               enemy->lookat_position.z);
            y += 12;
            break;
        case ENEMY_PAGE_FLAGS:
            y = printEnemyHeading(0x60, y, ENEMY_FLAGS_HEADING_TEXT);
            {
                const char *locator_label =
                    boolean_labels[(unsigned short)parameters->locator_flags & ENEMY_LOCATOR_FLAG_MOTION];
                y = printEnemyFlag(y, ENEMY_MOTION_FLAG_FORMAT, parameters->locator_flags & ENEMY_LOCATOR_FLAG_MOTION,
                                   locator_label);
            }
            {
                int flags = parameters->locator_flags;
                y = printEnemyFlag(y, ENEMY_TURN_FLAG_FORMAT, (flags >> 1) & 1,
                                   boolean_labels[(flags & ENEMY_LOCATOR_FLAG_TURN) != 0]);
            }
            x1_xglFontDebugPrintf(8, y, ENEMY_HEAD_SWING_FLAG_FORMAT, (parameters->locator_flags >> 2) & 1,
                               boolean_labels[(parameters->locator_flags & ENEMY_LOCATOR_FLAG_HEAD_SWING) != 0]);
            y += line_spacing;
            x1_xglFontDebugPrintf(8, y, ENEMY_CANCELABLE_FLAG_FORMAT, (parameters->locator_flags >> 3) & 1,
                               boolean_labels[(parameters->locator_flags & ENEMY_LOCATOR_FLAG_CANCELABLE) != 0]);
            y += line_spacing;
            x1_xglFontDebugPrintf(8, y, ENEMY_FREEZE_FLAG_FORMAT, (parameters->locator_flags >> 4) & 1,
                               boolean_labels[(parameters->locator_flags & ENEMY_LOCATOR_FLAG_FREEZE) != 0]);
            y += line_spacing;
            x1_xglFontDebugPrintf(8, y, ENEMY_JAVA_TALK_FLAG_FORMAT, (parameters->locator_flags >> 16) & 1,
                               boolean_labels[(parameters->locator_flags & ENEMY_LOCATOR_FLAG_JAVA_TALK) != 0]);
            y += line_spacing;
            y = printEnemyFlag(y, ENEMY_TOUCH_FLAG_FORMAT, (parameters->locator_flags >> 17) & 1,
                               boolean_labels[(parameters->locator_flags & ENEMY_LOCATOR_FLAG_TOUCH) != 0]);
            x1_xglFontDebugPrintf(8, y, ENEMY_LOCATOR_FLAG_FORMAT, (parameters->locator_flags >> 18) & 1,
                               boolean_labels[(parameters->locator_flags & ENEMY_LOCATOR_FLAG_LOCATOR) != 0]);
            y += line_spacing;
            break;
        case ENEMY_PAGE_TENTACLE:
            y = printEnemyHeading(0x60, y, ENEMY_TENTACLE_HEADING_TEXT);
            x1_xglFontDebugPrintf(8, y, ENEMY_TENTACLE_RANGE_FORMAT, enemy->locator_distance);
            y += 12;
            y = printEnemyCounter(y, ENEMY_TENTACLE_DURATION_FORMAT, enemy->initial_motion_id);
            printEnemyFinalCounters(y, ENEMY_CHECK_START_END_FORMAT, enemy->locator_start_frame,
                                    enemy->locator_end_frame);
            y += line_spacing;
            break;
        case ENEMY_PAGE_SCALE:
            y = printEnemyHeading(0x60, y, ENEMY_SCALE_HEADING_TEXT);
            x1_xglFontDebugPrintf(8, y, ENEMY_CURRENT_SCALE_FORMAT, enemy->escape_target.scale);
            y += 12;
            y = printEnemyCounters(y, ENEMY_COUNTER_FORMAT, enemy->escape_target.scale_frame, enemy->escape_target.scale_frame_count);
            {
                const char *scale_format = ENEMY_SCALE_TRANSITION_FORMAT;
                x1_xglFontDebugPrintf(8, y, scale_format, enemy->escape_target.scale_from, enemy->escape_target.scale_to);
                y += 12;
                /* Leave a blank row after the scale range. */
                y += line_spacing;
            }
            printEnemyFinalCounters(y, ENEMY_ALPHA_TRANSITION_FORMAT, parameters->light_level,
                                    enemy->applied_light_level);
            y += line_spacing;
            break;
        case ENEMY_PAGE_TRAITS:
            y = printEnemyHeading(0x60, y, ENEMY_TRAITS_HEADING_TEXT);
            x1_xglFontDebugPrintf(8, y, ENEMY_ENCOUNTER_FORMAT, enemy->state_flags & ENEMY_STATE_ENCOUNTER,
                               boolean_labels[(unsigned short)enemy->state_flags & ENEMY_STATE_ENCOUNTER]);
            y += line_spacing;
            x1_xglFontDebugPrintf(8, y, ENEMY_CONVEYOR_FORMAT, (enemy->state_flags >> 2) & 1,
                               boolean_labels[(enemy->state_flags & ENEMY_STATE_CONVEYOR) != 0]);
            y += line_spacing;
            x1_xglFontDebugPrintf(8, y, ENEMY_OUTING_FORMAT, (enemy->state_flags >> 3) & 1,
                               boolean_labels[(enemy->state_flags & ENEMY_STATE_OUTING) != 0]);
            y += line_spacing;
            {
                int state_flags = enemy->state_flags;
                const char *route_label = route_labels[(state_flags & ENEMY_STATE_SPLINE_MOVE) != 0];
                x1_xglFontDebugPrintf(8, y, ENEMY_MOVE_TYPE_FORMAT, (state_flags >> 4) & 1, route_label);
            }
            y += line_spacing;
            x1_xglFontDebugPrintf(8, y, ENEMY_FLIGHT_FORMAT, (enemy->state_flags >> 5) & 1,
                               boolean_labels[(enemy->state_flags & ENEMY_STATE_FLIGHT) != 0]);
            y += line_spacing;
            x1_xglFontDebugPrintf(8, y, ENEMY_DESTROY_FORMAT, (enemy->state_flags >> 6) & 1,
                               boolean_labels[(enemy->state_flags & ENEMY_STATE_DESTROY) != 0]);
            y += line_spacing;
            x1_xglFontDebugPrintf(8, y, ENEMY_DEFORM_FORMAT, (enemy->state_flags >> 7) & 1,
                               boolean_labels[(enemy->state_flags & ENEMY_STATE_DEFORM) != 0]);
            y += line_spacing;
            {
                int freeze_flags = enemy->state_flags;
                const char *freeze_label = boolean_labels[(freeze_flags & ENEMY_STATE_CLIPPING) != 0];
                x1_xglFontDebugPrintf(8, y, ENEMY_CLIPPING_FORMAT, (freeze_flags >> 8) & 1, freeze_label,
                                   enemy->value_3858);
            }
            y += 12;
            {
                int gravity_mode = parameters->gravity_mode;
                x1_xglFontDebugPrintf(8, y, ENEMY_ID_DISABLED_FORMAT, gravity_mode, boolean_labels[gravity_mode == 1]);
            }
            y += 12;
            {
                int turn_lock = enemy->turn_lock;
                x1_xglFontDebugPrintf(8, y, ENEMY_ROTATION_LOCK_FORMAT, turn_lock, boolean_labels[turn_lock]);
            }
            y += 12;
            x1_xglFontDebugPrintf(8, y, ENEMY_MOTION_TRANSITION_FORMAT, selected->animation.slot.currentDataId, enemy->saved_motion);
            y += 12;
            {
                x1_xglFontDebugPrintf(8, y, ENEMY_CHASE_TARGET_FORMAT, enemy->target_number,
                                   enemy->escape_target.position.x, enemy->escape_target.position.y,
                                   enemy->escape_target.position.z);
            }
            y += 12;
            {
                const u32 *actor_flags = &selected->flags;
                x1_xglFontDebugPrintf(8, y, ENEMY_FLAGS_LABEL);
                {
                    int x = 0xd0;
                    for (column = 0; column < 16; ++column, x -= 8) {
                        x1_xglFontDebugPrintf(x, y, "%1d", (*actor_flags >> column) & 1);
                    }
                }
                y += line_spacing;
                {
                    const char *high_flag_label = boolean_labels[(*actor_flags & ACTOR_FLAG_RETURN_HOME) != 0];
                    x1_xglFontDebugPrintf(8, y, ENEMY_RETURN_HOME_FORMAT, *actor_flags >> 31, high_flag_label);
                }
            }
            y += 12;
            /* Leave a blank row before the footer. */
            y += line_spacing;
            break;
        case ENEMY_PAGE_LOCATOR: {
            y = printEnemyHeading(0x60, y, ENEMY_LOCATOR_HEADING_TEXT);
            for (column = 0; column < ENEMY_LOCATOR_ROW_COUNT; ++column) {
                LayoutHeader *entry = x1_UnduDataGetHeader(ENEMY_LOCATOR_LIST_HEADER_ID, column);
                if (entry == 0)
                    break;
                {
                    int locator_type = x1_Get_LocaterType(column / 2);
                    const char *const *label = &locator_labels[locator_type];
                    y = printLocatorHeaderRow(y, column, label, entry->locator.x, entry->locator.z, entry->locator.w);
                }
            }
            break;
        }
        case ENEMY_PAGE_LADDER: {
            y = printEnemyHeading(0x60, y, ENEMY_LADDER_HEADING_TEXT);
            {
                const GameLoopState *runtime = &x1_GameLoopState;
                const float *values = runtime->ladder_height;
                for (column = 0; column < 16; ++column) {
                    const char *direction = direction_labels[runtime->ladder_direction[column]];
                    x1_xglFontDebugPrintf(0, y, ENEMY_COLUMN_DIRECTION_FORMAT, column, direction, values[column],
                                       boolean_labels[runtime->ladder_bottom_exit[column]]);
                    y += line_spacing;
                }
            }
            break;
        }
        case ENEMY_PAGE_CIRCLE: {
            const short *sound_effect;
            y = printEnemyHeading(0x60, y, ENEMY_CIRCLE_HEADING_TEXT);
            sound_effect = parameters->monster_set_numbers;
            for (column = 0; column < ENEMY_MONSTER_SET_COUNT; ++column, ++sound_effect) {
                y = printEnemySound(y, column, *sound_effect);
            }
            break;
        }
        case ENEMY_PAGE_SATELLITE: {
            int mark;
            y = printEnemyHeading(0x60, y, ENEMY_SATELLITE_HEADING_TEXT);
            mark = enemy->mark;
            y = printEnemyMark(y, mark, mark_labels[mark]);
            printEnemyFinalCounters(y, ENEMY_COUNTER_RANGE_FORMAT, enemy->mark_timer, ENEMY_MARK_TIMER_MAX);
            y += line_spacing;
            break;
        }
        case ENEMY_PAGE_SPLINE_FIRST: {
            y = printEnemyHeading(0x60, y, ENEMY_SPLINE_FIRST_HEADING_TEXT);
            y = printEnemySplineSummary(y, enemy->spline_parameter, enemy->spline_point_count);
            y = printEnemyCounter(y, ENEMY_WINDUP_DURATION_FORMAT, enemy->fast_point_count);
            row = 0;
            if (enemy->spline_point_count > 0) {
                do {
                    const float *point = enemy->spline_coordinates[row];
                    y = printEnemySplinePoint(y, row, point[0], point[1], point[2]);
                    ++row;
                } while (row < enemy->spline_point_count);
            }
            break;
        }
        case ENEMY_PAGE_SPLINE_PLAN: {
            y = printEnemyHeading(0x60, y, ENEMY_SPLINE_PLAN_HEADING_TEXT);
            y = printEnemySplineSummary(y, enemy->spline_parameter, enemy->spline_point_count);
            x1_xglFontDebugPrintf(8, y, ENEMY_ROUTE_ORDER_FORMAT, enemy->unique_pattern, enemy->unique_step * 128,
                               enemy->spline_point_count);
            y += line_spacing;
            for (row = 0; row < enemy->spline_point_count; ++row) {
                for (column = 0; column < 4; ++column) {
                    int motion = enemy->action_motion_table[row][column];
                    if (motion != -1) {
                        int motion_id = enemy->motion_id_table[row][column];
                        y = printEnemyMotion(y, row, column, motion, motion_id);
                    }
                }
            }
            break;
        }
        case ENEMY_PAGE_PAUSE_EVENT:
        case ENEMY_PAGE_THREAT_EVENT: {
            short count;
            if (Page_0 == ENEMY_PAGE_PAUSE_EVENT) {
                y = printEnemyHeading(0x60, y, ENEMY_PAUSE_EVENT_HEADING_TEXT);
                count = parameters->pause_interval;
            } else {
                y = printEnemyHeading(0x60, y, ENEMY_THREAT_EVENT_HEADING_TEXT);
                count = parameters->threat_interval;
            }
            {
                short page = Page_0 - ENEMY_PAGE_PAUSE_EVENT;
                y = printEnemyCounters(y, ENEMY_COUNTER_RANGE_FORMAT, enemy->route_cursor[page], count);
                for (row = 0; row < count; ++row) {
                    /* The rows are as long as the interval, past the 8 marks of the record. */
                    int status = x1_Enemy_RouteMarkGet(&x1_enepc[selected->number], page, row);
                    const char *status_label = boolean_labels[status == 1];
                    x1_xglFontDebugPrintf(8, y, ENEMY_STATUS_ROW_FORMAT, row, status_label);
                    y += line_spacing;
                }
            }
            break;
        }
        case ENEMY_PAGE_RETURN_TOOL: {
            y = printEnemyHeading(8, y, DEBUG_RETURN_TOOL_TITLE_TEXT);
            {
                short spline_count = enemy->spline_point_count;
                short spline_parameter = enemy->spline_parameter;
                short point_count = enemy->homing_count;
                x1_xglFontDebugPrintf(8, y, ENEMY_SPLINE_SUMMARY_FORMAT, spline_parameter, spline_count * 128,
                                   point_count);
            }
            y += 12;
            for (row = 0; row < enemy->homing_count; ++row) {
                const HomingPosition *point = &enemy->homing_positions[row];
                x1_xglFontDebugPrintf(8, y, ENEMY_ROW_POINT_FORMAT, row, point->elements[0], point->elements[2]);
                if (enemy->homing_linked_target[row] != -1)
                    x1_xglFontDebugPrintf(0xb0, y, ENEMY_ROW_INDEX_FORMAT, enemy->homing_linked_target[row]);
                else
                    x1_xglFontDebugPrintf(0xb0, y, ENEMY_NONE_LABEL);
                for (column = 0; column < enemy->homing_neighbour_count[row]; ++column) {
                    x1_xglFontDebugPrintf(0xc0 + column * 0x10, y, "%2d", enemy->homing_neighbours[row][column]);
                }
                y += 10;
            }
            /* L2 and R2 move the selected route row, which the cursor is drawn on. */
            {
                unsigned short route_buttons = x1_PadData.half_2a;
                if (route_buttons & PAD_L2)
                    x1_SelNum = (x1_SelNum + enemy->homing_count - 1) % enemy->homing_count;
                if (route_buttons & PAD_R2)
                    x1_SelNum = (x1_SelNum + 1) % enemy->homing_count;
                x1_xglFontDebugPrintf(0, x1_SelNum * 10 + 48, x1_selectCursorText);
            }
            break;
        }
        }
    }
    x1_xglFontDebugPrintf(8, y, x1_downText);
}

/* Draws the debug marker model `model` one unit above position, spinning with Times and lit by the studio light. */
void x1_Debug_Mark(const Vector4 *position, void *model) {
    Matrix4 place;
    Vector4 translation;
    Vector4 rotation;
    Matrix4 colorMatrix;
    Matrix4 normalMatrix;
    StudioLight *light;

    rotation.y = (float)x1_Times * PAUSE_MENU_PAGE_ENEMY_TWO_PI * 0.015625f;
    translation.z = position->z;
    translation.x = position->x;
    translation.y = position->y + 1.0f;
    translation.w = 1.0f;
    x1_xglMatrixStackUnit();
    x1_xglMatrixStackTrans(&translation.x);
    x1_xglMatrixStackRotY(rotation.y);
    x1_xglMatrixStackSave(place);

    x1_xglStudioGetLight(&light);
    x1_xglLightCalcMatrix(light);
    /* The SDK copies the two matrix blocks through its fixed scratch GPR. */
    QuadwordCopyMatrix(colorMatrix, &light->color_modifier_matrix);
    QuadwordCopyMatrix(normalMatrix, &light->normal_matrix);
    x1_nmlModelSetLight(&colorMatrix, &normalMatrix);
    x1_nmlModelSetPlace(&place);
    X1_KEY_OWNER(X1_KEY_MENU, X1_KEY_MENU_ENEMY);
    x1_nmlModelEntry(model);
    X1_KEY_OWNER_END();
}

/* Defined here, not with the data above: in the original object it follows data that the functions above emit into the
 * same section. */
const char x1_selectCursorText[2] = ">";

/* JP: ↓
 * EN: Down */
const char x1_downText[3] = "\242\255";

short x1_EventID = 0;

signed char x1_FlagExEvent = 0;

/* Partial byte representation: original signedness and semantic type remain unknown. */
unsigned char x1_FlagOnEvent = 0;
