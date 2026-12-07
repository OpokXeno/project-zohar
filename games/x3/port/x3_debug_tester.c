/* The tester panels and actions of the party, the items, the time, the saves and the battles
 * (x3_debug_tester.h). */
#include "x3_debug_tester.h"

#include "x3_debug_actions.h"

__attribute__((weak)) int x3_battle_tools_place_has_map(void);
__attribute__((weak)) int x3_battle_tools_request_fits(int count, const int *enemies);
#include "x3_debug_data.h"
#include "x3_debug_tools.h"
#include "main/battle_shared.h"
#include "main/game_camera.h"
#include "main/gameLoop.h"
#include "main/gameLoopRuntime.h"
#include "main/mcSaveImage.h"
#include "main/partyRoster.h"
#include "main/saveScreen.h"
#include "main/sound_driver.h"
#include "main/xgl_cd.h"
#include "ov02/battle_unit_slots.h"
#include "ov02/calc.h"
#include "ov02/exp_record.h"

#include "zohar/zdbg_content.h"
#include "zohar/zstr.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

void x3_battleRequestSet(s32 effectMode, s32 first, s32 second, s32 third, s32 audibleFlag);
void x3_placeChangeToPosition(s16 place, DoublewordVector4 *position);

/* The rosters: the characters and guests, then the E.S. units (partyRoster.c). */
#define MEMBER_FIRST 1
#define MEMBER_LAST_CHARACTER 10
#define MEMBER_FIRST_ES 13
#define MEMBER_LAST_ES 16
/* The roster entry at this index or beyond becomes the leader by a swap to the front first (ptSetLeader). */
#define LEADER_SWAP_INDEX 3
#define LEVEL_LAST EXP_LEVEL_LIMIT
#define POINTS_MAX EXP_POINTS_MAX
#define HOURS_SHOWN_MAX 99
/* The scenario place the save's placement moves (gameStartSavedPlacement): a save made in place 7600 starts in place
 * 1440 at a fixed spot, with the scenario number 0x16e. */
#define PLACEMENT_MOVED_FROM 0x1db0
#define PLACEMENT_MOVED_TO 0x5a0
#define PLACEMENT_MOVED_STORY 0x16e
/* The flag bit the placement reads to set loop flag 0x8000000. */
#define PLACEMENT_FLAG_BIT 0xc7
#define LOOP_FLAG_PLACEMENT_BIT 0x8000000

static const char *text(const char *key) {
    return zstr_get(key);
}

static void request(const char *format, ...) {
    char line[160];
    va_list args;

    va_start(args, format);
    vsnprintf(line, sizeof(line), format, args);
    va_end(args);
    zdbg_action_request(line);
}

static void result_text(char *result, size_t size, const char *key, const char *const *args, int count) {
    x3_debug_format(result, size, 1, key, args, count);
}

static void number_text(char *out, size_t size, int value) {
    snprintf(out, size, "%d", value);
}

int x3_debug_member_valid(int id) {
    return (id >= MEMBER_FIRST && id <= MEMBER_LAST_CHARACTER) || (id >= MEMBER_FIRST_ES && id <= MEMBER_LAST_ES);
}

/* The member's name for a result: its unit's name, or its number before the data is loaded. */
static void member_text(int id, char *out, size_t size) {
    char name[48];

    if (x3_debug_member_name(id, name, sizeof(name))[0])
        snprintf(out, size, "%s (%d)", name, id);
    else
        number_text(out, size, id);
}

static int refuse_member(int id, char *result, size_t size) {
    char number[16];
    const char *args[1] = {number};

    number_text(number, sizeof(number), id);
    result_text(result, size, "x3.debug.member.invalid", args, 1);
    return Z_ERROR_INVALID_ARGUMENT;
}

/* ---- The party ---- */

static int run_party_add(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    char member[64];
    const char *args[1] = {member};
    (void)user;
    (void)texts;

    if (!x3_debug_member_valid(values[0]))
        return refuse_member(values[0], result, size);
    member_text(values[0], member, sizeof(member));
    if (x3_battleRosterHasEntryId(values[0])) {
        result_text(result, size, "x3.debug.party_add.already", args, 1);
        return Z_OK;
    }
    /* ptIn_Load with one argument. */
    x3_battleRosterEntryIdAdd(values[0]);
    x3_partyResourcesUpdate();
    x3_debug_action_take_frame();
    result_text(result, size, "x3.debug.party_add.done", args, 1);
    return Z_OK;
}

static int run_party_remove(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    char member[64];
    const char *args[1] = {member};
    (void)user;
    (void)texts;

    if (!x3_debug_member_valid(values[0]))
        return refuse_member(values[0], result, size);
    member_text(values[0], member, sizeof(member));
    if (!x3_battleRosterHasEntryId(values[0])) {
        result_text(result, size, "x3.debug.member.not_in_party", args, 1);
        return Z_ERROR_NOT_FOUND;
    }
    /* The field needs a leader: the last member of the shown roster stays. */
    if (x3_battleCurrentRosterEntryCountGet() <= 1 && x3_battleCurrentRosterCursorEntryIdGet() == values[0]) {
        result_text(result, size, "x3.debug.party_remove.last", args, 1);
        return Z_ERROR_INVALID_ARGUMENT;
    }
    /* ptOut_Load with one argument. */
    x3_battleRosterEntryIdRemove(values[0]);
    if (x3_battleCurrentRosterEntryCountGet() > 0)
        x3_partyResourcesUpdate();
    x3_debug_action_take_frame();
    result_text(result, size, "x3.debug.party_remove.done", args, 1);
    return Z_OK;
}

static int run_leader(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    const int id = values[0];
    char member[64];
    const char *args[1] = {member};
    int index;
    (void)user;
    (void)texts;

    if (!x3_debug_member_valid(id))
        return refuse_member(id, result, size);
    member_text(id, member, sizeof(member));
    if (!x3_battleRosterHasEntryId(id)) {
        result_text(result, size, "x3.debug.member.not_in_party", args, 1);
        return Z_ERROR_NOT_FOUND;
    }
    /* ptSetLeader_Load: an entry from the fourth on is swapped to the front first, then the cursor of its roster
     * (roster 1 for an E.S. unit) is set to it, and the models follow. */
    /* The game gives the lead of the characters' roster to no guest (battleRosterCursorSet leaves the cursor alone for
     * an entry from BATTLE_ROSTER0_CURSOR_ENTRY_ID_LIMIT on). */
    if (id < MEMBER_FIRST_ES && id >= BATTLE_ROSTER0_CURSOR_ENTRY_ID_LIMIT) {
        result_text(result, size, "x3.debug.leader.guest", args, 1);
        return Z_ERROR_INVALID_ARGUMENT;
    }
    index = x3_battleRosterEntryIdIndexGet(id);
    if (index >= LEADER_SWAP_INDEX) {
        x3_battleRosterEntrySwap(0, index, id >= MEMBER_FIRST_ES);
        index = 0;
    }
    x3_battleRosterCursorSet(index, (id < MEMBER_FIRST_ES) ^ 1);
    x3_partyResourcesUpdate();
    x3_debug_action_take_frame();
    result_text(result, size, "x3.debug.leader.done", args, 1);
    return Z_OK;
}

/* ---- Growth ---- */

/* The battle's reward of experience: expAdd, then the learning of every level gained. Returns the levels gained. */
static int experience_add(int id, int points) {
    const int start = x3_battleEntrySlot(id)->expLevel;
    const int gained = x3_expAdd(id, points);
    int level;

    for (level = start + 1; level <= start + gained; level++)
        x3_groupEntryApply(id, level);
    return gained;
}

static const char *growth_unavailable(int id, char *result, size_t size) {
    if (!x3_debug_member_valid(id)) {
        refuse_member(id, result, size);
        return result;
    }
    /* The learning of a level reads the battle data, which the session loads with its start. */
    if (!x3_debug_data_ready()) {
        result_text(result, size, "x3.debug.data.not_ready", 0, 0);
        return result;
    }
    return 0;
}

static int run_level(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    const int id = values[0], target = values[1];
    char member[64], before[16], after[16];
    const char *args[3] = {member, before, after};
    int level;
    (void)user;
    (void)texts;

    if (growth_unavailable(id, result, size))
        return Z_ERROR_INVALID_ARGUMENT;
    member_text(id, member, sizeof(member));
    level = x3_battleEntrySlot(id)->expLevel;
    number_text(before, sizeof(before), level);
    if (target < level) {
        result_text(result, size, "x3.debug.level.lower", args, 2);
        return Z_ERROR_INVALID_ARGUMENT;
    }
    /* One level at a time: the points left to the next level make expAdd raise exactly one. */
    while (level < target && level < LEVEL_LAST) {
        const ExpRecord *record = x3_expRecordGet(id);

        if (record == 0 || experience_add(id, record->expToNext > 0 ? record->expToNext : 1) <= 0)
            break;
        level = x3_battleEntrySlot(id)->expLevel;
    }
    number_text(after, sizeof(after), level);
    result_text(result, size, "x3.debug.level.done", args, 3);
    return Z_OK;
}

static int run_experience(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    const int id = values[0];
    char member[64], points[16], levels[16];
    const char *args[3] = {member, points, levels};
    (void)user;
    (void)texts;

    if (growth_unavailable(id, result, size))
        return Z_ERROR_INVALID_ARGUMENT;
    member_text(id, member, sizeof(member));
    number_text(points, sizeof(points), values[1]);
    number_text(levels, sizeof(levels), experience_add(id, values[1]));
    result_text(result, size, "x3.debug.experience.done", args, 3);
    return Z_OK;
}

static int run_skill_points(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    const int id = values[0];
    char member[64], before[16], after[16];
    const char *args[3] = {member, before, after};
    ExpRecord *record;
    (void)user;
    (void)texts;

    if (!x3_debug_member_valid(id))
        return refuse_member(id, result, size);
    record = x3_expRecordGet(id);
    member_text(id, member, sizeof(member));
    number_text(before, sizeof(before), record->skillPoints);
    x3_skillPointsAdd(id, values[1] - record->skillPoints);
    number_text(after, sizeof(after), record->skillPoints);
    result_text(result, size, "x3.debug.skill_points.done", args, 3);
    return Z_OK;
}

static int run_hp(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    const int id = values[0];
    char member[64], hp[16], ep[16];
    const char *args[3] = {member, hp, ep};
    BattleStats *slot;
    const BattleStats *total;
    (void)user;
    (void)texts;

    if (!x3_debug_member_valid(id))
        return refuse_member(id, result, size);
    slot = x3_battleEntrySlot(id);
    /* The maxima as the save point's heal reads them (battleEntriesResetToMax). */
    total = x3_unitGetValueById(id);
    if (values[1] >= 0)
        slot->hp = values[1] < total->maxHp ? values[1] : total->maxHp;
    if (values[2] >= 0)
        slot->ep = (short)(values[2] < total->maxEp ? values[2] : total->maxEp);
    member_text(id, member, sizeof(member));
    number_text(hp, sizeof(hp), slot->hp);
    number_text(ep, sizeof(ep), slot->ep);
    result_text(result, size, "x3.debug.hp.done", args, 3);
    return Z_OK;
}

/* ---- Play time, save and load ---- */

static int run_play_time(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    char shown[24];
    const char *args[1] = {shown};
    XglClock now;
    (void)user;
    (void)texts;

    /* The menus show the clock now less the start time (mainMenu.c): the start time is now less the wanted time. */
    x3_xglClockReadBcd(&now);
    x3_gSaveGameHeader.startTime =
        (s32)(x3_xglClockDayTime2UInt(&now) - (unsigned int)(values[0] * 3600 + values[1] * 60 + values[2]));
    x3_debug_play_time_text(shown, sizeof(shown));
    result_text(result, size, "x3.debug.play_time.done", args, 1);
    return Z_OK;
}

/* What a save terminal does around its screen: the camera kept, the sound of the field lowered. */
static void screen_enter(void) {
    x3_cameraCaptureOrRestoreSlots(1);
    x3_soundDriverSetOutputMode(1);
    x3_soundSlotSetLevelIfStill(1, 1);
}

static void screen_leave(void) {
    x3_cameraCaptureOrRestoreSlots(0);
    x3_soundDriverSetOutputMode(0);
    x3_soundSlotSetLevelIfStill(1, 0);
}

static int run_save(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    int saved;
    (void)user;
    (void)values;
    (void)texts;

    /* The screen runs its own frames until the person leaves it, as from a save terminal; the field's step goes on
     * afterwards. */
    screen_enter();
    saved = x3_saveScreenRun(0);
    screen_leave();
    x3_debug_action_take_frame();
    result_text(result, size, saved ? "x3.debug.save.saved" : "x3.debug.save.closed", 0, 0);
    return Z_OK;
}

static int run_load(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    StateSaveImage *placement = &x3_gSaveImage.savedState;
    DoublewordVector4 at;
    int loaded, place;
    (void)user;
    (void)values;
    (void)texts;

    screen_enter();
    loaded = x3_saveScreenRun(1);
    screen_leave();
    x3_debug_action_take_frame();
    if (!loaded) {
        result_text(result, size, "x3.debug.load.closed", 0, 0);
        return Z_OK;
    }
    /* The placement of the save as the title's Continue starts it (gameStartSavedPlacement): its records, then its
     * place at the stored position, by the change of place to a position. */
    place = (s16)placement->saveTag;
    memset(&at, 0, sizeof(at));
    at.vector.x = placement->positionX;
    at.vector.y = placement->positionY;
    at.vector.z = placement->positionZ;
    at.vector.w = placement->positionW;
    x3_stateRestore(placement);
    x3_xglMcImageUnpack();
    GAME_LOOP_BLOCK->unk_1C4 = 0;
    GAME_LOOP_BLOCK->musicKey = 0;
    if (x3_bitmapTestBit(PLACEMENT_FLAG_BIT))
        GAME_LOOP_BLOCK->loopFlags |= LOOP_FLAG_PLACEMENT_BIT;
    else
        GAME_LOOP_BLOCK->loopFlags &= ~LOOP_FLAG_PLACEMENT_BIT;
    if (place == PLACEMENT_MOVED_FROM) {
        place = PLACEMENT_MOVED_TO;
        at.vector.x = 8.2f;
        at.vector.y = 1.2f;
        at.vector.z = 4.31f;
        at.vector.w = 0.0f;
        x3_storyProgressSet(PLACEMENT_MOVED_STORY);
    }
    x3_placeChangeToPosition((s16)place, &at);
    {
        char number[16];
        const char *args[1] = {number};

        number_text(number, sizeof(number), place);
        result_text(result, size, "x3.debug.load.loaded", args, 1);
    }
    return Z_OK;
}

/* ---- The battle ---- */

static int run_battle(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    char first[64], count_text[16];
    const char *args[2] = {first, count_text};
    int count = 1;
    (void)user;
    (void)texts;

    /* encountBoss: the second enemy counts only when given, the third only after a second. */
    if (values[1] != 0) {
        count = 2;
        if (values[2] != 0)
            count = 3;
    }
    if ((values[1] != 0 && values[1] < X3_DEBUG_ENEMY_FIRST) || (values[2] != 0 && values[2] < X3_DEBUG_ENEMY_FIRST)) {
        result_text(result, size, "x3.debug.battle.bad_enemy", 0, 0);
        return Z_ERROR_INVALID_ARGUMENT;
    }
    if (x3_battle_tools_place_has_map && !x3_battle_tools_place_has_map()) {
        result_text(result, size, "x3.debug.battle.no_map", 0, 0);
        return Z_ERROR_NOT_FOUND;
    }
    {
        const int ids[3] = {values[0], count >= 2 ? values[1] : 0, count >= 3 ? values[2] : 0};

        if (x3_battle_tools_request_fits && !x3_battle_tools_request_fits(count, ids)) {
            result_text(result, size, "x3.debug.battle.no_fit", 0, 0);
            return Z_ERROR_NOT_FOUND;
        }
    }
    if (!x3_debug_enemy_name(values[0], first, sizeof(first))[0])
        number_text(first, sizeof(first), values[0]);
    number_text(count_text, sizeof(count_text), count);
    x3_battleRequestSet(count, values[0], count >= 2 ? values[1] : 0, count >= 3 ? values[2] : 0, values[3]);
    x3_debug_action_take_frame();
    result_text(result, size, "x3.debug.battle.started", args, 2);
    return Z_OK;
}

/* ---- Panels ---- */

static int sFlagKind, sFlagIndex, sFlagValue = 1, sStory;
static int sMoney = 100000;
static int sMemberId = 1, sLevel = 10, sExperience = 1000, sSkillPoints = 100, sHp = -1, sEp = -1;
static int sItemCategory, sItemId = 1, sItemCount = 1;
static int sHours, sMinutes, sSeconds;
static int sEnemy[3] = {X3_DEBUG_ENEMY_FIRST, 0, 0};
static bool sGameOver = true;

static void draw_tester(void *user) {
    ZdbgChoice kinds[X3_DEBUG_FLAG_KINDS];
    bool debug_text = x3_debug_tools_enabled() != 0;
    int i;
    (void)user;

    x3_debug_gate_line();
    zdbg_separator();
    zdbg_text("%s", text("x3.debug.action.flag"));
    for (i = 0; i < X3_DEBUG_FLAG_KINDS; i++) {
        char key[48];

        snprintf(key, sizeof(key), "x3.debug.flag.kind.%s", x3_debug_flag_kind_name(i));
        kinds[i].value = i;
        kinds[i].name = x3_debug_flag_kind_name(i);
        kinds[i].label = text(key);
    }
    zdbg_combo(text("x3.debug.param.kind"), kinds, X3_DEBUG_FLAG_KINDS, &sFlagKind);
    zdbg_input_int(text("x3.debug.param.index"), &sFlagIndex);
    zdbg_input_int(text("x3.debug.param.value"), &sFlagValue);
    if (x3_debug_in_game() && sFlagIndex >= 0 && sFlagIndex < x3_debug_flag_count(sFlagKind))
        zdbg_text("%s: %d", text("x3.debug.flag.now"), x3_debug_flag_get(sFlagKind, sFlagIndex));
    if (zdbg_button(text("x3.debug.button.flag")))
        request("x3.flag kind=%s index=%d value=%d", x3_debug_flag_kind_name(sFlagKind), sFlagIndex, sFlagValue);
    zdbg_tooltip(text("x3.debug.action.flag.help"));
    zdbg_separator();
    zdbg_text("%s", text("x3.debug.action.story"));
    if (x3_debug_in_game())
        zdbg_text("%s: %d", text("x3.debug.story.now"), x3_storyProgressGet());
    zdbg_input_int(text("x3.debug.param.value"), &sStory);
    if (zdbg_button(text("x3.debug.button.story")))
        request("x3.story value=%d", sStory);
    zdbg_tooltip(text("x3.debug.action.story.help"));
    zdbg_separator();
    if (zdbg_button(text("x3.debug.button.flags_keep")))
        zdbg_action_request("x3.flags_copy keep=1");
    zdbg_tooltip(text("x3.debug.action.flags_copy.help"));
    if (x3_debug_flags_copy_kept()) {
        zdbg_same_line();
        if (zdbg_button(text("x3.debug.button.flags_restore")))
            zdbg_action_request("x3.flags_copy keep=0");
    }
    zdbg_separator();
    if (zdbg_button(text("x3.debug.button.recover")))
        zdbg_action_request("x3.recover");
    zdbg_tooltip(text("x3.debug.action.recover.help"));
    if (zdbg_checkbox(text("x3.debug.action.debug_text"), &debug_text))
        request("x3.debug_text on=%d", debug_text ? 1 : 0);
    zdbg_tooltip(text("x3.debug.action.debug_text.help"));
}

/* The units a roster takes, by their names when the data is loaded. */
static int member_choices(ZdbgChoice *out, char names[][48], int max) {
    int id, count = 0;

    for (id = MEMBER_FIRST; id <= MEMBER_LAST_ES && count < max; id++) {
        if (!x3_debug_member_valid(id))
            continue;
        if (!x3_debug_member_name(id, names[count], 48)[0])
            snprintf(names[count], 48, "%d", id);
        out[count].value = id;
        out[count].name = names[count];
        out[count].label = 0;
        count++;
    }
    return count;
}

static void draw_members(void *user) {
    static char names[16][48];
    ZdbgChoice members[16];
    char value[64];
    (void)user;

    if (!x3_debug_in_game()) {
        zdbg_text_state(ZDBG_STATE_INACTIVE, "%s", text("x3.debug.where.outside"));
        return;
    }
    x3_debug_gate_line();
    zdbg_combo(text("x3.debug.members.member"), members, member_choices(members, names, 16), &sMemberId);
    if (x3_debug_member_valid(sMemberId) && zdbg_begin_table("member", 2, 0)) {
        const BattleStats *slot = x3_battleEntrySlot(sMemberId);
        const ExpRecord *record = x3_expRecordGet(sMemberId);

        snprintf(value, sizeof(value), "%s",
                 text(x3_battleRosterHasEntryId(sMemberId) ? "x3.debug.yes" : "x3.debug.no"));
        zdbg_value_row(text("x3.debug.members.in_party"), value, ZDBG_STATE_PLAIN);
        snprintf(value, sizeof(value), "%d", (int)slot->expLevel);
        zdbg_value_row(text("x3.debug.members.stat.level"), value, ZDBG_STATE_PLAIN);
        snprintf(value, sizeof(value), "%d", record->exp);
        zdbg_value_row(text("x3.debug.members.stat.exp"), value, ZDBG_STATE_PLAIN);
        snprintf(value, sizeof(value), "%d", record->expToNext);
        zdbg_value_row(text("x3.debug.members.stat.next"), value, ZDBG_STATE_PLAIN);
        snprintf(value, sizeof(value), "%d / %d", slot->hp, (int)slot->maxHp);
        zdbg_value_row(text("x3.debug.members.stat.hp"), value, ZDBG_STATE_PLAIN);
        snprintf(value, sizeof(value), "%d / %d", (int)slot->ep, (int)slot->maxEp);
        zdbg_value_row(text("x3.debug.members.stat.ep"), value, ZDBG_STATE_PLAIN);
        snprintf(value, sizeof(value), "%d", record->skillPoints);
        zdbg_value_row(text("x3.debug.members.stat.skill_points"), value, ZDBG_STATE_PLAIN);
        zdbg_end_table();
    }
    if (zdbg_button(text("x3.debug.members.add")))
        request("x3.party_add id=%d", sMemberId);
    zdbg_tooltip(text("x3.debug.action.party_add.help"));
    zdbg_same_line();
    if (zdbg_button(text("x3.debug.members.remove")))
        request("x3.party_remove id=%d", sMemberId);
    zdbg_tooltip(text("x3.debug.action.party_remove.help"));
    zdbg_same_line();
    if (zdbg_button(text("x3.debug.members.leader")))
        request("x3.leader id=%d", sMemberId);
    zdbg_tooltip(text("x3.debug.action.leader.help"));
    zdbg_separator();
    zdbg_input_int(text("x3.debug.members.level"), &sLevel);
    if (zdbg_button(text("x3.debug.members.set_level")))
        request("x3.level id=%d level=%d", sMemberId, sLevel);
    zdbg_tooltip(text("x3.debug.action.level.help"));
    zdbg_input_int(text("x3.debug.members.exp"), &sExperience);
    if (zdbg_button(text("x3.debug.members.add_exp")))
        request("x3.experience id=%d amount=%d", sMemberId, sExperience);
    zdbg_tooltip(text("x3.debug.action.experience.help"));
    zdbg_input_int(text("x3.debug.members.skill"), &sSkillPoints);
    if (zdbg_button(text("x3.debug.members.set_skill")))
        request("x3.skill_points id=%d points=%d", sMemberId, sSkillPoints);
    zdbg_tooltip(text("x3.debug.action.skill_points.help"));
    zdbg_separator();
    zdbg_input_int(text("x3.debug.members.hp"), &sHp);
    zdbg_input_int(text("x3.debug.members.ep"), &sEp);
    if (zdbg_button(text("x3.debug.members.set_hp")))
        request("x3.hp id=%d hp=%d ep=%d", sMemberId, sHp, sEp);
    zdbg_tooltip(text("x3.debug.action.hp.help"));
}

static void draw_items(void *user) {
    static const char *const kCategories[X3_DEBUG_ITEM_CATEGORIES] = {
        "consumable", "weapon", "armor", "accessory", "frame", "generator", "cpu", "disk", "key"};
    static ZdbgChoice items[0xC0];
    static char names[0xC0][48];
    ZdbgChoice categories[X3_DEBUG_ITEM_CATEGORIES];
    int i, id, last, count = 0, shown = 0;
    (void)user;

    if (!x3_debug_in_game()) {
        zdbg_text_state(ZDBG_STATE_INACTIVE, "%s", text("x3.debug.where.outside"));
        return;
    }
    x3_debug_gate_line();
    zdbg_text("%s: %d", text("x3.debug.items.money_now"), x3_itemCountGet(INVENTORY_KIND_MONEY, 0));
    zdbg_input_int(text("x3.debug.param.amount"), &sMoney);
    if (zdbg_button(text("x3.debug.button.money")))
        request("x3.money amount=%d", sMoney);
    zdbg_tooltip(text("x3.debug.action.money.help"));
    zdbg_separator();
    for (i = 0; i < X3_DEBUG_ITEM_CATEGORIES; i++) {
        char key[48];

        snprintf(key, sizeof(key), "x3.debug.items.category.%s", kCategories[i]);
        categories[i].value = i;
        categories[i].name = kCategories[i];
        categories[i].label = text(key);
    }
    zdbg_combo(text("x3.debug.items.category"), categories, X3_DEBUG_ITEM_CATEGORIES, &sItemCategory);
    last = x3_debug_item_last(sItemCategory);
    for (id = 1; id <= last; id++) {
        if (!x3_debug_item_name(sItemCategory, id, names[count], sizeof(names[0]))[0])
            continue;
        items[count].value = id;
        items[count].name = names[count];
        items[count].label = 0;
        count++;
    }
    if (count > 0)
        zdbg_combo(text("x3.debug.items.item"), items, count, &sItemId);
    else
        zdbg_input_int(text("x3.debug.items.id"), &sItemId);
    zdbg_input_int(text("x3.debug.items.count"), &sItemCount);
    if (sItemId >= 1 && sItemId <= 0xBF)
        zdbg_text("%s: %d", text("x3.debug.items.have"), x3_itemCountGet(sItemCategory, sItemId));
    if (zdbg_button(text("x3.debug.items.set")))
        request("x3.item category=%s id=%d count=%d", kCategories[sItemCategory], sItemId, sItemCount);
    zdbg_tooltip(text("x3.debug.action.item.help"));
    zdbg_separator();
    zdbg_text("%s", text("x3.debug.items.held"));
    if (zdbg_begin_table("items_held", 3, 200.0f)) {
        zdbg_table_column(text("x3.debug.items.id"));
        zdbg_table_column(text("x3.debug.items.name"));
        zdbg_table_column(text("x3.debug.items.count"));
        zdbg_table_headers();
        for (id = 1; id <= 0xBF; id++) {
            const int have = x3_itemCountGet(sItemCategory, id);
            char name[48];

            if (have <= 0)
                continue;
            x3_debug_item_name(sItemCategory, id, name, sizeof(name));
            zdbg_table_next_row();
            zdbg_table_next_column();
            zdbg_push_id(id);
            {
                char number[16];

                snprintf(number, sizeof(number), "%d", id);
                if (zdbg_selectable(number, id == sItemId))
                    sItemId = id;
            }
            zdbg_pop_id();
            zdbg_table_next_column();
            zdbg_text("%s", name[0] ? name : "-");
            zdbg_table_next_column();
            zdbg_text("%d", have);
            shown++;
        }
        zdbg_end_table();
        if (shown == 0)
            zdbg_text_state(ZDBG_STATE_INACTIVE, "%s", text("x3.debug.items.none_held"));
    }
}

static void draw_time_save(void *user) {
    char now[32];
    (void)user;

    if (!x3_debug_in_game()) {
        zdbg_text_state(ZDBG_STATE_INACTIVE, "%s", text("x3.debug.where.outside"));
        return;
    }
    x3_debug_gate_line();
    x3_debug_play_time_text(now, sizeof(now));
    zdbg_text("%s: %s", text("x3.debug.where.play_time"), now);
    zdbg_input_int(text("x3.debug.time.hours"), &sHours);
    zdbg_input_int(text("x3.debug.time.minutes"), &sMinutes);
    zdbg_input_int(text("x3.debug.time.seconds"), &sSeconds);
    if (zdbg_button(text("x3.debug.time.set")))
        request("x3.play_time h=%d m=%d s=%d", sHours, sMinutes, sSeconds);
    zdbg_tooltip(text("x3.debug.action.play_time.help"));
    zdbg_separator();
    zdbg_text_wrapped("%s", text("x3.debug.save.intro"));
    if (zdbg_button(text("x3.debug.save.open")))
        zdbg_action_request("x3.save");
    zdbg_tooltip(text("x3.debug.action.save.help"));
    zdbg_same_line();
    if (zdbg_button(text("x3.debug.save.load")))
        zdbg_action_request("x3.load");
    zdbg_tooltip(text("x3.debug.action.load.help"));
}

static void draw_battle_start(void *user) {
    static ZdbgChoice enemies[X3_DEBUG_ENEMY_LAST - X3_DEBUG_ENEMY_FIRST + 2];
    static char names[X3_DEBUG_ENEMY_LAST - X3_DEBUG_ENEMY_FIRST + 2][48];
    static const char *const kLabels[3] = {"x3.debug.battle.enemy1", "x3.debug.battle.enemy2",
                                           "x3.debug.battle.enemy3"};
    int key, count = 0, i;
    (void)user;

    if (!x3_debug_in_game()) {
        zdbg_text_state(ZDBG_STATE_INACTIVE, "%s", text("x3.debug.where.outside"));
        return;
    }
    x3_debug_gate_line();
    zdbg_text_wrapped("%s", text("x3.debug.battle.intro"));
    /* Entry 0 is none, for the second and third enemy. */
    enemies[count].value = 0;
    enemies[count].name = text("x3.debug.battle.none");
    enemies[count].label = 0;
    count++;
    for (key = X3_DEBUG_ENEMY_FIRST; key <= X3_DEBUG_ENEMY_LAST; key++) {
        char name[40];

        if (!x3_debug_enemy_name(key, name, sizeof(name))[0])
            snprintf(name, sizeof(name), "-");
        snprintf(names[count], sizeof(names[0]), "%d %s", key, name);
        enemies[count].value = key;
        enemies[count].name = names[count];
        enemies[count].label = 0;
        count++;
    }
    for (i = 0; i < 3; i++) {
        zdbg_push_id(i);
        if (i == 0)
            zdbg_combo(text(kLabels[i]), enemies + 1, count - 1, &sEnemy[i]);
        else
            zdbg_combo(text(kLabels[i]), enemies, count, &sEnemy[i]);
        zdbg_pop_id();
    }
    zdbg_checkbox(text("x3.debug.battle.game_over"), &sGameOver);
    zdbg_tooltip(text("x3.debug.battle.game_over.help"));
    if (zdbg_button(text("x3.debug.battle.start")))
        request("x3.battle enemy1=%d enemy2=%d enemy3=%d game_over=%d", sEnemy[0], sEnemy[1], sEnemy[2],
                sGameOver ? 1 : 0);
    zdbg_tooltip(text("x3.debug.action.battle.help"));
}

/* ---- Registration ---- */

static void add(const char *id, const char *label_key, const ZdbgParam *params, int count,
                int (*run)(void *, const int *, const char *const *, char *, size_t), unsigned flags) {
    char help[96];
    ZdbgActionDesc a;

    memset(&a, 0, sizeof(a));
    snprintf(help, sizeof(help), "%s.help", label_key);
    a.id = id;
    a.label_key = label_key;
    a.help_key = help;
    a.audience = ZDBG_FOR_TESTER;
    a.params = params;
    a.param_count = count;
    a.safe_point = ZDBG_AT_GAME_GATE;
    a.unavailable = x3_debug_action_at_gate;
    a.run = run;
    a.flags = flags;
    zdbg_add_action(&a);
}

static void add_panel(const char *id, const char *title, const char *help, void (*draw)(void *), unsigned flags) {
    ZdbgPanelDesc desc;

    memset(&desc, 0, sizeof(desc));
    desc.id = id;
    desc.title_key = title;
    desc.group = ZDBG_GROUP_TEST;
    desc.audience = ZDBG_FOR_TESTER;
    desc.help_key = help;
    desc.draw = draw;
    desc.flags = flags;
    zdbg_add_panel(&desc);
}

void x3_debug_tester_register(void) {
    static const ZdbgParam member[] = {
        {"id", ZDBG_PARAM_INT, MEMBER_FIRST, MEMBER_LAST_ES, MEMBER_FIRST, 0},
    };
    static const ZdbgParam level[] = {
        {"id", ZDBG_PARAM_INT, MEMBER_FIRST, MEMBER_LAST_ES, MEMBER_FIRST, 0},
        {"level", ZDBG_PARAM_INT, 1, LEVEL_LAST, 10, 0},
    };
    static const ZdbgParam experience[] = {
        {"id", ZDBG_PARAM_INT, MEMBER_FIRST, MEMBER_LAST_ES, MEMBER_FIRST, 0},
        {"amount", ZDBG_PARAM_INT, 1, POINTS_MAX, 1000, 0},
    };
    static const ZdbgParam skill_points[] = {
        {"id", ZDBG_PARAM_INT, MEMBER_FIRST, MEMBER_LAST_ES, MEMBER_FIRST, 0},
        {"points", ZDBG_PARAM_INT, 0, POINTS_MAX, 100, 0},
    };
    static const ZdbgParam hp[] = {
        {"id", ZDBG_PARAM_INT, MEMBER_FIRST, MEMBER_LAST_ES, MEMBER_FIRST, 0},
        {"hp", ZDBG_PARAM_INT, -1, 99999, -1, 0},
        {"ep", ZDBG_PARAM_INT, -1, 9999, -1, 0},
    };
    static const ZdbgParam play_time[] = {
        {"h", ZDBG_PARAM_INT, 0, HOURS_SHOWN_MAX, 0, 0},
        {"m", ZDBG_PARAM_INT, 0, 59, 0, 0},
        {"s", ZDBG_PARAM_INT, 0, 59, 0, 0},
    };
    static const ZdbgParam battle[] = {
        {"enemy1", ZDBG_PARAM_INT, X3_DEBUG_ENEMY_FIRST, X3_DEBUG_ENEMY_LAST, X3_DEBUG_ENEMY_FIRST, 0},
        {"enemy2", ZDBG_PARAM_INT, 0, X3_DEBUG_ENEMY_LAST, 0, 0},
        {"enemy3", ZDBG_PARAM_INT, 0, X3_DEBUG_ENEMY_LAST, 0, 0},
        {"game_over", ZDBG_PARAM_BOOL, 0, 0, 1, 0},
    };

    add("x3.party_add", "x3.debug.action.party_add", member, 1, run_party_add, ZDBG_CHANGES_GAME);
    add("x3.party_remove", "x3.debug.action.party_remove", member, 1, run_party_remove, ZDBG_CHANGES_GAME);
    add("x3.leader", "x3.debug.action.leader", member, 1, run_leader, ZDBG_CHANGES_GAME);
    add("x3.level", "x3.debug.action.level", level, 2, run_level, ZDBG_CHANGES_GAME);
    add("x3.experience", "x3.debug.action.experience", experience, 2, run_experience, ZDBG_CHANGES_GAME);
    add("x3.skill_points", "x3.debug.action.skill_points", skill_points, 2, run_skill_points, ZDBG_CHANGES_GAME);
    add("x3.hp", "x3.debug.action.hp", hp, 3, run_hp, ZDBG_CHANGES_GAME);
    add("x3.play_time", "x3.debug.action.play_time", play_time, 3, run_play_time, ZDBG_CHANGES_GAME);
    add("x3.save", "x3.debug.action.save", 0, 0, run_save, ZDBG_CHANGES_GAME);
    add("x3.load", "x3.debug.action.load", 0, 0, run_load, ZDBG_CHANGES_GAME | ZDBG_ACTION_CONFIRM);
    add("x3.battle", "x3.debug.action.battle", battle, 4, run_battle, ZDBG_CHANGES_GAME);

    add_panel("x3.tester", "x3.debug.panel.tester", "x3.debug.panel.tester.help", draw_tester, ZDBG_CHANGES_GAME);
    add_panel("x3.members", "x3.debug.panel.members", "x3.debug.panel.members.help", draw_members, ZDBG_CHANGES_GAME);
    add_panel("x3.items", "x3.debug.panel.items", "x3.debug.panel.items.help", draw_items, ZDBG_CHANGES_GAME);
    add_panel("x3.time_save", "x3.debug.panel.time_save", "x3.debug.panel.time_save.help", draw_time_save,
              ZDBG_CHANGES_GAME);
    add_panel("x3.battle_start", "x3.debug.panel.battle_start", "x3.debug.panel.battle_start.help", draw_battle_start,
              ZDBG_CHANGES_GAME);
}
