/* The tester panels and actions of the party, the items, the time, the saves and the battles
 * (x3_debug_tester.h). */
#include "x3_debug_tester.h"

#include "x3_debug_actions.h"

__attribute__((weak)) int x3_battle_tools_place_has_map(void);
__attribute__((weak)) int x3_battle_tools_request_fits(int count, const int *enemies);
#include "x3_debug_data.h"
#include "x3_debug_tools.h"
#include "x3_script_flags.h"
#include "x3_sound_internal.h"
#define X3_TEXT_KEYS
#include "x3_text.h"
#include "main/battle_shared.h"
#include "main/game_camera.h"
#include "main/gameLoop.h"
#include "main/gameLoopRuntime.h"
#include "main/mcSaveImage.h"
#include "main/partyRoster.h"
#include "main/rg_dispmodel.h"
#include "main/saveScreen.h"
#include "main/sefSystemReset.h"
#include "main/sound_driver.h"
#include "main/stageState.h"
#include "main/xenoActor.h"
#include "main/xgl_cd.h"
#include "main/xgl_render.h"
#include "ov02/battle_unit_slots.h"
#include "ov02/calc.h"
#include "ov02/exp_record.h"

#include "zohar/za.h"
#include "zohar/zdbg.h"
#include "zohar/zdbg_content.h"
#include "zohar/zdbg_world.h"
#include "zohar/zstr.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

void x3_battleRequestSet(s32 effectMode, s32 first, s32 second, s32 third, s32 audibleFlag);
void x3_placeChangeToPosition(s16 place, DoublewordVector4 *position);
void x3_slotActorFogOverrideStore(XenoActor *slotActor, const Vector4 *fogParams, const Vector4 *fogColor);
void x3_soundSlotStartFile(int soundSlotNumber, const char *fileKey);
void x3_tiWindDirSetEnabled(u32 windIndex, int enabled);
void x3_tiWindDirSetDirection(u32 windIndex, float x, float y, float z);
void x3_tiWindDirSetPosition(u32 windIndex, const float *position);
void x3_tiWindDirSetSpeed(u32 windIndex, float speed);
void x3_tiWindDirSetRadius(u32 windIndex, float radius, int isGlobalWind);
void x3_tiWindPointSetEnabled(u32 windIndex, int enabled);
void x3_tiWindPointSetPosition(u32 windIndex, const float *position);
void x3_tiWindPointSetSpeed(u32 windIndex, float speed);
void x3_tiWindPointSetRadius(u32 windIndex, float radius, int isGlobalWind);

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
    x3_battleCurrentRosterIndexSet(id >= MEMBER_FIRST_ES);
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

/* ---- Look (map color, clear color, fog, light, wind) ---- */

static const char *need_in_game_plain(void *user) {
    (void)user;
    return x3_debug_in_game() ? 0 : "Only during a play session.";
}

static int run_map_color(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    GameStateBlock *state = x3_stateBlockGet();
    (void)user;
    (void)texts;

    state->vector850.x = (float)values[0] / 255.0f;
    state->vector850.y = (float)values[1] / 255.0f;
    state->vector850.z = (float)values[2] / 255.0f;
    snprintf(result, size, "Map colour set to %d %d %d.", values[0], values[1], values[2]);
    return Z_OK;
}

static int run_clear_color(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    (void)user;
    (void)texts;

    x3_gEnvFlags.color.red = (unsigned char)values[0];
    x3_gEnvFlags.color.green = (unsigned char)values[1];
    x3_gEnvFlags.color.blue = (unsigned char)values[2];
    GAME_LOOP_BLOCK->colorRed = (unsigned char)values[0];
    GAME_LOOP_BLOCK->colorGreen = (unsigned char)values[1];
    GAME_LOOP_BLOCK->colorBlue = (unsigned char)values[2];
    snprintf(result, size, "Clear colour set to %d %d %d.", values[0], values[1], values[2]);
    return Z_OK;
}

static int run_fog(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    GameStateBlock *state = x3_stateBlockGet();
    RgDispModel *slot = 0;
    (void)user;
    (void)texts;

    if (!values[0]) {
        if (state->stageModel != 0)
            state->stageModel->drawFlags &= ~1;
        while ((slot = x3_RgDispModelNextByKind(0xfffff, slot)) != 0) {
            if (slot->actor != 0)
                slot->actor->drawFlags &= ~1;
        }
        x3_sefSetFogOverride(0, 0);
        snprintf(result, size, "Fog override cleared.");
        return Z_OK;
    }
    {
        Vector4 fogParams, fogColor;

        fogParams.x = (float)values[1] * 0.01f;
        fogParams.y = (float)values[2] * 0.01f;
        fogParams.z = (float)values[3] * 0.01f;
        fogParams.w = (float)values[4] * 0.01f;
        fogColor.x = (float)values[5];
        fogColor.y = (float)values[6];
        fogColor.z = (float)values[7];
        fogColor.w = 128.0f;
        x3_slotActorFogOverrideStore(state->stageModel, &fogParams, &fogColor);
        x3_sefSetFogOverride(&fogParams, &fogColor);
        while ((slot = x3_RgDispModelNextByKind(0xfffff, slot)) != 0)
            x3_slotActorFogOverrideStore(slot->actor, &fogParams, &fogColor);
    }
    snprintf(result, size, "Fog set to near %d far %d min %d max %d, colour %d %d %d.", values[1], values[2],
             values[3], values[4], values[5], values[6], values[7]);
    return Z_OK;
}

static void apply_light_to(XenoLight *light, int kind, int r, int g, int b, int dx, int dy, int dz) {
    if (light == 0)
        return;
    if (kind == 0) {
        light->ambient[0] = (float)r / 255.0f;
        light->ambient[1] = (float)g / 255.0f;
        light->ambient[2] = (float)b / 255.0f;
    } else if (kind >= 1 && kind <= 3) {
        int idx = kind - 1;
        float fx = (float)dx * 0.01f, fy = (float)dy * 0.01f, fz = (float)dz * 0.01f;
        float len = sqrtf(fx * fx + fy * fy + fz * fz);

        light->colors[idx][0] = (float)r / 255.0f;
        light->colors[idx][1] = (float)g / 255.0f;
        light->colors[idx][2] = (float)b / 255.0f;
        if (len > 0.0001f) {
            light->directions[idx][0] = fx / len;
            light->directions[idx][1] = fy / len;
            light->directions[idx][2] = fz / len;
        }
    }
}

static int run_light(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    GameStateBlock *state = x3_stateBlockGet();
    RgDispModel *player = x3_RgDispModelFindByKey(0);
    (void)user;
    (void)texts;

    apply_light_to((XenoLight *)state->light, values[0], values[1], values[2], values[3], values[4], values[5],
                   values[6]);
    if (player != 0 && player->actor != 0)
        apply_light_to(&player->actor->light, values[0], values[1], values[2], values[3], values[4], values[5],
                       values[6]);
    snprintf(result, size, "Light %d updated to colour %d %d %d.", values[0], values[1], values[2], values[3]);
    return Z_OK;
}

static int run_wind(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    const int kind = values[0], index = values[1], on = values[2];
    const float speed = (float)values[3] * 0.01f;
    const float vec[3] = {(float)values[4] * 0.01f, (float)values[5] * 0.01f, (float)values[6] * 0.01f};
    const int global = values[7] != 0;
    (void)user;
    (void)texts;

    if (kind == 0) {
        x3_tiWindDirSetEnabled((u32)index, on ? 1 : 0);
        if (on) {
            x3_tiWindDirSetDirection((u32)index, vec[0], vec[1], vec[2]);
            x3_tiWindDirSetSpeed((u32)index, speed);
            x3_tiWindDirSetRadius((u32)index, global ? 0.0f : 10.0f, global);
        }
    } else {
        x3_tiWindPointSetEnabled((u32)index, on ? 1 : 0);
        if (on) {
            x3_tiWindPointSetPosition((u32)index, vec);
            x3_tiWindPointSetSpeed((u32)index, speed);
            x3_tiWindPointSetRadius((u32)index, global ? 0.0f : 10.0f, global);
        }
    }
    snprintf(result, size, "%s wind slot %d %s.", kind ? "Point" : "Directional", index, on ? "enabled" : "disabled");
    return Z_OK;
}

/* ---- Sound test actions ---- */

static int run_sound_number(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    (void)user;
    (void)texts;

    if (values[1] >= 0)
        x3_soundLayoutModeSelect(values[1]);
    x3_seVoiceStartDefault((unsigned int)values[0]);
    snprintf(result, size, "Started sound number %d.", values[0]);
    return Z_OK;
}

static int run_sound_music(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    (void)user;
    (void)values;

    if (!texts[0] || !texts[0][0]) {
        snprintf(result, size, "Give a music name.");
        return Z_ERROR_INVALID_ARGUMENT;
    }
    x3_soundSlotStartNumbered(0, texts[0]);
    snprintf(result, size, "Started music %s on slot 0.", texts[0]);
    return Z_OK;
}

static int run_sound_stream(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    (void)user;
    (void)values;

    if (!texts[0] || !texts[0][0]) {
        snprintf(result, size, "Give a stream path.");
        return Z_ERROR_INVALID_ARGUMENT;
    }
    x3_soundSlotStartFile(1, texts[0]);
    snprintf(result, size, "Started stream %s on slot 1.", texts[0]);
    return Z_OK;
}

static int run_sound_stop(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    (void)user;
    (void)values;
    (void)texts;

    x3_soundChannelsReset();
    x3_soundSlotStop(0);
    x3_soundSlotStop(1);
    snprintf(result, size, "Stopped sound channels and stream slots.");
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

/* ---- Look panel ---- */

static int sMapR = 255, sMapG = 255, sMapB = 255;
static int sClearR, sClearG, sClearB;
static int sFogNear = 1000, sFogFar = 10000, sFogMin = 0, sFogMax = 100;
static int sFogR = 128, sFogG = 128, sFogB = 128;
static int sLightKind, sLightR = 255, sLightG = 255, sLightB = 255;
static int sLightX = 100, sLightY = -100, sLightZ = 100;
static int sWindKind, sWindIndex, sWindSpeed = 100, sWindX = 100, sWindY, sWindZ;
static bool sWindOn = true, sWindGlobal = true;

static void draw_look(void *user) {
    static const ZdbgChoice light_kinds[4] = {
        {0, "ambient", "Ambient"},
        {1, "light1", "Directional 1"},
        {2, "light2", "Directional 2"},
        {3, "light3", "Directional 3"},
    };
    static const ZdbgChoice wind_kinds[2] = {
        {0, "dir", "Directional"},
        {1, "point", "Point"},
    };
    static const struct {
        const char *id;
        const char *label;
    } layers[4] = {
        {"x3.units", "x3.world.units.title"},
        {"x3.camera", "x3.world.camera.title"},
        {"x3.lights", "Lights"},
        {"x3.skeletons", "Skeletons"},
    };
    const GameStateBlock *state = x3_stateBlockGet();
    const XenoLight *stage_light = (const XenoLight *)state->light;
    int i;
    (void)user;

    if (!x3_debug_in_game()) {
        zdbg_text_state(ZDBG_STATE_INACTIVE, "%s", text("x3.debug.where.outside"));
        return;
    }
    zdbg_text_wrapped("Inspect and adjust map colour, clear colour, fog override, stage lighting, wind and display "
                      "layers.");
    if (zdbg_collapsing_header("Map and clear colour", true)) {
        zdbg_text("Map colour now: %d %d %d", (int)(state->vector850.x * 255.0f + 0.5f),
                  (int)(state->vector850.y * 255.0f + 0.5f), (int)(state->vector850.z * 255.0f + 0.5f));
        zdbg_input_int("Map R", &sMapR);
        zdbg_input_int("Map G", &sMapG);
        zdbg_input_int("Map B", &sMapB);
        if (zdbg_button("Set map colour"))
            request("x3.map_color r=%d g=%d b=%d", sMapR, sMapG, sMapB);
        zdbg_separator();
        zdbg_text("Clear colour now: %d %d %d", (int)x3_gEnvFlags.color.red, (int)x3_gEnvFlags.color.green,
                  (int)x3_gEnvFlags.color.blue);
        zdbg_input_int("Clear R", &sClearR);
        zdbg_input_int("Clear G", &sClearG);
        zdbg_input_int("Clear B", &sClearB);
        if (zdbg_button("Set clear colour"))
            request("x3.clear_color r=%d g=%d b=%d", sClearR, sClearG, sClearB);
    }
    if (zdbg_collapsing_header("Fog", false)) {
        if (state->stageModel != 0) {
            const XenoActor *m = state->stageModel;

            zdbg_text("Stage fog override: %s, dist %.2f %.2f %.2f %.2f, colour %.0f %.0f %.0f",
                      (m->drawFlags & 1) ? "on" : "off", (double)m->fogDistances[0], (double)m->fogDistances[1],
                      (double)m->fogDistances[2], (double)m->fogDistances[3], (double)m->fogColour.x,
                      (double)m->fogColour.y, (double)m->fogColour.z);
        }
        zdbg_input_int("Near (x0.01)", &sFogNear);
        zdbg_input_int("Far (x0.01)", &sFogFar);
        zdbg_input_int("Min (x0.01)", &sFogMin);
        zdbg_input_int("Max (x0.01)", &sFogMax);
        zdbg_input_int("Fog R", &sFogR);
        zdbg_input_int("Fog G", &sFogG);
        zdbg_input_int("Fog B", &sFogB);
        if (zdbg_button("Apply fog override"))
            request("x3.fog on=1 near=%d far=%d min=%d max=%d r=%d g=%d b=%d", sFogNear, sFogFar, sFogMin, sFogMax,
                    sFogR, sFogG, sFogB);
        zdbg_same_line();
        if (zdbg_button("Clear fog override"))
            request("x3.fog on=0");
    }
    if (zdbg_collapsing_header("Lighting", false)) {
        zdbg_text("Stage ambient: %d %d %d (shadow %.2f)", (int)(stage_light->ambient[0] * 255.0f),
                  (int)(stage_light->ambient[1] * 255.0f), (int)(stage_light->ambient[2] * 255.0f),
                  (double)state->shadowStrength);
        for (i = 0; i < 3; i++) {
            zdbg_text("Light %d: rgb %d %d %d, dir %.2f %.2f %.2f", i + 1,
                      (int)(stage_light->colors[i][0] * 255.0f), (int)(stage_light->colors[i][1] * 255.0f),
                      (int)(stage_light->colors[i][2] * 255.0f), (double)stage_light->directions[i][0],
                      (double)stage_light->directions[i][1], (double)stage_light->directions[i][2]);
        }
        zdbg_combo("Light target", light_kinds, 4, &sLightKind);
        zdbg_input_int("Light R", &sLightR);
        zdbg_input_int("Light G", &sLightG);
        zdbg_input_int("Light B", &sLightB);
        zdbg_input_int("Dir X (x0.01)", &sLightX);
        zdbg_input_int("Dir Y (x0.01)", &sLightY);
        zdbg_input_int("Dir Z (x0.01)", &sLightZ);
        if (zdbg_button("Set light"))
            request("x3.light kind=%d r=%d g=%d b=%d dx=%d dy=%d dz=%d", sLightKind, sLightR, sLightG, sLightB,
                    sLightX, sLightY, sLightZ);
    }
    if (zdbg_collapsing_header("Wind", false)) {
        zdbg_combo("Wind kind", wind_kinds, 2, &sWindKind);
        zdbg_input_int("Wind slot (0 to 3)", &sWindIndex);
        if (sWindIndex < 0)
            sWindIndex = 0;
        if (sWindIndex > 3)
            sWindIndex = 3;
        zdbg_checkbox("Wind enabled", &sWindOn);
        zdbg_input_int("Speed (x0.01)", &sWindSpeed);
        zdbg_input_int("X (x0.01)", &sWindX);
        zdbg_input_int("Y (x0.01)", &sWindY);
        zdbg_input_int("Z (x0.01)", &sWindZ);
        zdbg_checkbox("Global (no falloff)", &sWindGlobal);
        if (zdbg_button("Apply wind"))
            request("x3.wind kind=%d index=%d on=%d speed=%d dx=%d dy=%d dz=%d global=%d", sWindKind, sWindIndex,
                    sWindOn ? 1 : 0, sWindSpeed, sWindX, sWindY, sWindZ, sWindGlobal ? 1 : 0);
    }
    zdbg_separator();
    zdbg_text("World display layers");
    for (i = 0; i < 4; i++) {
        bool on = zdbg_world_layer_on(layers[i].id);

        if (zdbg_checkbox(text(layers[i].label), &on))
            request("world.layer name=%s on=%d", layers[i].id, on ? 1 : 0);
    }
}

/* ---- Audio panel (developer) ---- */

static float sPeakHold[2];
static float sPeakHistory[120];
static int sPeakNext;
static int sOnlyActive = 1;

static const char *phase_name(int phase) {
    static const char *const names[] = {"off", "attack", "decay", "sustain", "release"};

    return phase >= 0 && phase < 5 ? names[phase] : "?";
}

static void peak_bar(const char *side, int peak, float *hold) {
    char line[64];
    const float level = (float)peak / 32768.0f;
    const float db = peak > 0 ? 20.0f * (float)log10((double)level) : -99.0f;

    if (level > *hold)
        *hold = level;
    else
        *hold *= 0.97f;
    snprintf(line, sizeof(line), "%s %6.1f dB  (%.0f %%)", side, (double)db, (double)(*hold * 100.0f));
    zdbg_progress_bar(level > 1.0f ? 1.0f : level, 0, line);
}

static void draw_audio(void *user) {
    ZaBank *bank = x3_snd_bank();
    int peak[2];
    int voices, v, stream, active = 0;
    bool only_active = sOnlyActive != 0;
    (void)user;

    if (bank == 0) {
        zdbg_text("The sound system is not initialized yet.");
        return;
    }
    voices = za_bank_voice_count(bank);
    za_bank_take_peak(bank, &peak[0], &peak[1]);
    peak_bar("L", peak[0], &sPeakHold[0]);
    peak_bar("R", peak[1], &sPeakHold[1]);
    sPeakHistory[sPeakNext] = (float)(peak[0] > peak[1] ? peak[0] : peak[1]) / 32768.0f;
    sPeakNext = (sPeakNext + 1) % 120;
    zdbg_plot_lines("##peak", sPeakHistory, 120, sPeakNext, 0.0f, 1.0f, 40.0f);
    for (stream = 0; stream < ZA_PCM_STREAMS; stream++) {
        ZaPcmStreamInfo info;

        za_pcm_stream_info(bank, stream, &info);
        if (info.pulled || info.queued > 0)
            zdbg_text("Stream %d: active (%.2f s queued)", stream + 1, (double)info.queued / 48000.0);
        else
            zdbg_text_state(ZDBG_STATE_INACTIVE, "Stream %d: idle", stream + 1);
    }
    for (v = 0; v < voices; v++) {
        ZaVoiceInfo info;

        za_voice_info(bank, v, &info);
        if (info.active)
            active++;
    }
    zdbg_text("Active voices: %d of %d (layout mode %u)", active, voices, (unsigned)x3_gSoundRecordBlock.layoutMode);
    if (zdbg_checkbox("Only active voices", &only_active))
        sOnlyActive = only_active;
    if (!zdbg_begin_table("x3voices", 6, 0))
        return;
    zdbg_table_column("Voice");
    zdbg_table_column("Cue");
    zdbg_table_column("Envelope");
    zdbg_table_column("Channel");
    zdbg_table_column("Pitch");
    zdbg_table_column("Volume L/R");
    zdbg_table_headers();
    for (v = 0; v < voices; v++) {
        ZaVoiceInfo info;
        X3SndVoice driver;
        char line[64];

        za_voice_info(bank, v, &info);
        if (sOnlyActive && !info.active && info.phase == ZA_PHASE_OFF)
            continue;
        memset(&driver, 0, sizeof(driver));
        x3_snd_lock();
        if (v < X3_SND_VOICES)
            driver = x3_snd.voices[v];
        x3_snd_unlock();
        zdbg_table_next_row();
        zdbg_table_next_column();
        zdbg_text("%d", v);
        zdbg_table_next_column();
        if (driver.used)
            zdbg_text("slot %u, note %u%s", (unsigned)driver.slot, (unsigned)driver.note,
                      driver.sequence ? " (seq)" : " (tone)");
        else
            zdbg_text_state(ZDBG_STATE_INACTIVE, "-");
        zdbg_table_next_column();
        snprintf(line, sizeof(line), "%s %.0f %%", info.active ? phase_name(info.phase) : "idle",
                 100.0 * (double)info.envelope / ZA_ENVELOPE_MAX);
        zdbg_push_id(v);
        zdbg_progress_bar((float)info.envelope / (float)ZA_ENVELOPE_MAX, 140.0f, line);
        zdbg_pop_id();
        zdbg_table_next_column();
        if (driver.used)
            zdbg_text("ch %u / midi %u", (unsigned)driver.channel, (unsigned)driver.midi);
        else
            zdbg_text("-");
        zdbg_table_next_column();
        zdbg_text("%.2f x", info.pitch > 0 ? (double)info.pitch / (double)ZA_PITCH_UNITY : 0.0);
        zdbg_table_next_column();
        zdbg_text("%.0f %% / %.0f %%", 100.0 * fabs((double)info.volume_left) / 0x7FFF,
                  100.0 * fabs((double)info.volume_right) / 0x7FFF);
    }
    zdbg_end_table();
}

/* ---- Sound test panel ---- */

static int sSoundNumber = 1, sSoundMode = -1;
static char sMusicName[48] = "bgm001";
static char sStreamPath[96] = "snd\\adx\\bgm001.adx";

static void draw_sound_test(void *user) {
    char line[160];
    (void)user;

    zdbg_text_wrapped("Play a sound effect number, a music track (snd\\adx\\NAME.adx on slot 0) or an ADX stream "
                      "(on slot 1), or stop playback.");
    zdbg_input_int("Sound number (1 to 279)", &sSoundNumber);
    zdbg_input_int("Layout mode (-1 keep, 0 to 4)", &sSoundMode);
    if (sSoundNumber < 1)
        sSoundNumber = 1;
    if (sSoundNumber >= SOUND_ASSIGN_COUNT)
        sSoundNumber = SOUND_ASSIGN_COUNT - 1;
    if (sSoundMode < -1)
        sSoundMode = -1;
    if (sSoundMode > 4)
        sSoundMode = 4;
    snprintf(line, sizeof(line), "x3.sound_number number=%d mode=%d", sSoundNumber, sSoundMode);
    if (zdbg_button("Play sound effect"))
        request("%s", line);
    zdbg_tooltip(line);
    zdbg_separator();
    zdbg_input_text("Music name", sMusicName, sizeof(sMusicName));
    snprintf(line, sizeof(line), "x3.sound_music name=\"%s\"", sMusicName);
    if (zdbg_button("Play music") && sMusicName[0])
        request("%s", line);
    zdbg_tooltip(line);
    zdbg_separator();
    zdbg_input_text("Stream path", sStreamPath, sizeof(sStreamPath));
    snprintf(line, sizeof(line), "x3.sound_stream path=\"%s\"", sStreamPath);
    if (zdbg_button("Play stream") && sStreamPath[0])
        request("%s", line);
    zdbg_tooltip(line);
    zdbg_same_line();
    if (zdbg_button("Stop all sound"))
        request("x3.sound_stop");
}

/* ---- Story flags panel ---- */

static int sStoryFlagNum;
static bool sStoryFlagByte;
static int sStoryFlagVal = 1;
static bool sStoryOnlySet;

static void draw_story_flags(void *user) {
    char refs[256], line[160];
    int calls, i, shown = 0, full_num, kind, limit, now;
    (void)user;

    x3_debug_gate_line();
    if (!x3_debug_in_game()) {
        zdbg_text_state(ZDBG_STATE_INACTIVE, "%s", text("x3.debug.where.outside"));
        return;
    }
    calls = x3_script_flags_scan();
    zdbg_text("Scenario number: %d", x3_storyProgressGet());
    zdbg_text_wrapped("Scanned %d constant flag references across %d loaded script images (%d computed references not "
                      "listed).",
                      calls, x3_script_flags_images(), x3_script_flags_computed());
    zdbg_separator();
    zdbg_checkbox("Save byte flag (0x1000 area, 0 to 31)", &sStoryFlagByte);
    zdbg_input_int("Flag number", &sStoryFlagNum);
    kind = sStoryFlagByte ? X3_DEBUG_FLAG_BYTE : X3_DEBUG_FLAG_BIT;
    limit = x3_debug_flag_count(kind);
    if (sStoryFlagNum < 0)
        sStoryFlagNum = 0;
    if (sStoryFlagNum >= limit)
        sStoryFlagNum = limit - 1;
    now = x3_debug_flag_get(kind, sStoryFlagNum);
    full_num = sStoryFlagByte ? (X3_SCRIPT_FLAG_SAVE_BYTE | sStoryFlagNum) : sStoryFlagNum;
    zdbg_text("Current value: %d", now);
    if (x3_script_flags_text(full_num, 1, refs, sizeof(refs)) > 0)
        zdbg_text_wrapped("Used by scripts: %s", refs);
    else
        zdbg_text_state(ZDBG_STATE_INACTIVE, "No loaded script names this flag as a constant.");
    zdbg_input_int("New value", &sStoryFlagVal);
    snprintf(line, sizeof(line), "x3.flag kind=%s index=%d value=%d", x3_debug_flag_kind_name(kind), sStoryFlagNum,
             sStoryFlagVal);
    if (zdbg_button("Set flag"))
        request("%s", line);
    zdbg_tooltip(line);
    zdbg_same_line();
    snprintf(line, sizeof(line), "x3.flag kind=%s index=%d value=0", x3_debug_flag_kind_name(kind), sStoryFlagNum);
    if (zdbg_button("Clear flag"))
        request("%s", line);
    zdbg_tooltip(line);
    if (zdbg_button("Keep copy of flags"))
        request("x3.flags_copy keep=1");
    zdbg_same_line();
    zdbg_begin_disabled(x3_debug_flags_copy_kept() ? 0 : "Keep a copy first.");
    if (zdbg_button("Restore copied flags"))
        request("x3.flags_copy keep=0");
    zdbg_end_disabled();
    if (zdbg_collapsing_header("Flags used by loaded scripts", true)) {
        zdbg_checkbox("Only non-zero flags", &sStoryOnlySet);
        if (zdbg_begin_table("story_flags", 3, 240.0f)) {
            zdbg_table_column("Flag");
            zdbg_table_column("Value");
            zdbg_table_column("Scripts");
            zdbg_table_headers();
            for (i = 0; i < calls && shown < 500; i++) {
                int image, pos, bit, count, write, again = 0, k, is_byte, idx, val;

                if (!x3_script_flags_get(i, &image, &pos, &bit, &count, &write))
                    break;
                for (k = 0; k < i && !again; k++) {
                    int oi, op, ob, oc, ow;

                    again = x3_script_flags_get(k, &oi, &op, &ob, &oc, &ow) && ob == bit;
                }
                if (again)
                    continue;
                is_byte = (bit & X3_SCRIPT_FLAG_SAVE_BYTE) != 0;
                idx = is_byte ? (bit & 0x1F) : bit;
                if (idx < 0 || idx >= x3_debug_flag_count(is_byte ? X3_DEBUG_FLAG_BYTE : X3_DEBUG_FLAG_BIT))
                    continue;
                val = x3_debug_flag_get(is_byte ? X3_DEBUG_FLAG_BYTE : X3_DEBUG_FLAG_BIT, idx);
                if (sStoryOnlySet && val == 0)
                    continue;
                zdbg_push_id(i);
                zdbg_table_next_row();
                zdbg_table_next_column();
                if (is_byte)
                    snprintf(line, sizeof(line), "byte %d", idx);
                else
                    snprintf(line, sizeof(line), "bit %d", idx);
                if (zdbg_selectable(line, bit == full_num)) {
                    sStoryFlagByte = is_byte != 0;
                    sStoryFlagNum = idx;
                }
                zdbg_table_next_column();
                zdbg_text("%d", val);
                zdbg_table_next_column();
                x3_script_flags_text(bit, 1, refs, sizeof(refs));
                zdbg_text("%s", refs);
                zdbg_pop_id();
                shown++;
            }
            zdbg_end_table();
        }
    }
}

/* ---- Text check panel ---- */

static char sTextFilter[48] = "";

static void written_out(const char *source, char *out, size_t size) {
    size_t used = 0;

    for (; *source != 0 && used + 8 < size; source++) {
        unsigned char c = (unsigned char)*source;

        if (c < 32)
            used += (size_t)snprintf(out + used, size - used, "{%d}", c);
        else if (c > 126)
            used += (size_t)snprintf(out + used, size - used, "{x%02x}", c);
        else
            out[used++] = (char)c;
    }
    out[used] = 0;
}

static void draw_text_check(void *user) {
    char shown[512];
    int id, rows = 0;
    (void)user;

    zdbg_text_wrapped("Every entry of the Episode III text tables with control bytes written out.");
    zdbg_input_text("Filter", sTextFilter, sizeof(sTextFilter));
    if (!zdbg_begin_table("x3texts", 3, 360.0f))
        return;
    zdbg_table_column("Id");
    zdbg_table_column("Unit");
    zdbg_table_column("Text");
    zdbg_table_headers();
    for (id = 0; id < X3_TEXT_COUNT && rows < 4000; id++) {
        const char *string = x3_text((X3TextId)id);

        written_out(string, shown, sizeof(shown));
        if (sTextFilter[0] && strstr(shown, sTextFilter) == 0)
            continue;
        zdbg_table_next_row();
        zdbg_table_next_column();
        zdbg_text("%d", id);
        zdbg_table_next_column();
        zdbg_text("%s", x3_text_units[x3_text_keys[id].unit]);
        zdbg_table_next_column();
        zdbg_text_wrapped("%s", shown);
        rows++;
    }
    zdbg_end_table();
    zdbg_text_state(ZDBG_STATE_INACTIVE, "%d / %d", rows, X3_TEXT_COUNT);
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

static void add_plain_action(const char *id, const char *label, const char *help, const ZdbgParam *params, int count,
                             int (*run)(void *, const int *, const char *const *, char *, size_t),
                             const char *(*unavailable)(void *), unsigned flags) {
    ZdbgActionDesc a;

    memset(&a, 0, sizeof(a));
    a.id = id;
    a.label_key = label;
    a.help_key = help;
    a.audience = ZDBG_FOR_TESTER;
    a.params = params;
    a.param_count = count;
    a.safe_point = ZDBG_AT_ANY_FRAME;
    a.unavailable = unavailable;
    a.run = run;
    a.flags = flags;
    zdbg_add_action(&a);
}

static void add_panel_in(const char *id, const char *title, const char *group, ZdbgAudience audience, const char *help,
                         void (*draw)(void *), unsigned flags) {
    ZdbgPanelDesc desc;

    memset(&desc, 0, sizeof(desc));
    desc.id = id;
    desc.title_key = title;
    desc.group = group;
    desc.audience = audience;
    desc.help_key = help;
    desc.draw = draw;
    desc.flags = flags;
    zdbg_add_panel(&desc);
}

static void add_panel(const char *id, const char *title, const char *help, void (*draw)(void *), unsigned flags) {
    add_panel_in(id, title, ZDBG_GROUP_TEST, ZDBG_FOR_TESTER, help, draw, flags);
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

    {
        static const ZdbgParam rgb[] = {
            {"r", ZDBG_PARAM_INT, 0, 255, 255, 0},
            {"g", ZDBG_PARAM_INT, 0, 255, 255, 0},
            {"b", ZDBG_PARAM_INT, 0, 255, 255, 0},
        };
        static const ZdbgParam fog[] = {
            {"on", ZDBG_PARAM_BOOL, 0, 0, 1, 0},       {"near", ZDBG_PARAM_INT, 0, 100000, 1000, 0},
            {"far", ZDBG_PARAM_INT, 0, 100000, 10000, 0}, {"min", ZDBG_PARAM_INT, 0, 100, 0, 0},
            {"max", ZDBG_PARAM_INT, 0, 100, 100, 0},   {"r", ZDBG_PARAM_INT, 0, 255, 128, 0},
            {"g", ZDBG_PARAM_INT, 0, 255, 128, 0},     {"b", ZDBG_PARAM_INT, 0, 255, 128, 0},
        };
        static const ZdbgParam light[] = {
            {"kind", ZDBG_PARAM_INT, 0, 3, 0, 0},     {"r", ZDBG_PARAM_INT, 0, 255, 255, 0},
            {"g", ZDBG_PARAM_INT, 0, 255, 255, 0},    {"b", ZDBG_PARAM_INT, 0, 255, 255, 0},
            {"dx", ZDBG_PARAM_INT, -1000, 1000, 100, 0}, {"dy", ZDBG_PARAM_INT, -1000, 1000, -100, 0},
            {"dz", ZDBG_PARAM_INT, -1000, 1000, 100, 0},
        };
        static const ZdbgParam wind[] = {
            {"kind", ZDBG_PARAM_INT, 0, 1, 0, 0},     {"index", ZDBG_PARAM_INT, 0, 3, 0, 0},
            {"on", ZDBG_PARAM_BOOL, 0, 0, 1, 0},      {"speed", ZDBG_PARAM_INT, 0, 10000, 100, 0},
            {"dx", ZDBG_PARAM_INT, -10000, 10000, 100, 0}, {"dy", ZDBG_PARAM_INT, -10000, 10000, 0, 0},
            {"dz", ZDBG_PARAM_INT, -10000, 10000, 0, 0}, {"global", ZDBG_PARAM_BOOL, 0, 0, 1, 0},
        };
        static const ZdbgParam sound_num[] = {
            {"number", ZDBG_PARAM_INT, 1, SOUND_ASSIGN_COUNT - 1, 1, 0},
            {"mode", ZDBG_PARAM_INT, -1, 4, -1, 0},
        };
        static const ZdbgParam music_name[] = {{"name", ZDBG_PARAM_TEXT, 0, 0, 0, 0}};
        static const ZdbgParam stream_path[] = {{"path", ZDBG_PARAM_TEXT, 0, 0, 0, 0}};

        add_plain_action("x3.map_color", "Set map colour", "Sets the stage colour scale (0 to 255 per channel).", rgb,
                         3, run_map_color, need_in_game_plain, ZDBG_CHANGES_GAME);
        add_plain_action("x3.clear_color", "Set clear colour", "Sets the frame clear colour (0 to 255 per channel).",
                         rgb, 3, run_clear_color, need_in_game_plain, ZDBG_CHANGES_GAME);
        add_plain_action("x3.fog", "Set fog override",
                         "Applies or clears the stage and actor fog override (distances in hundredths, RGB 0 to 255).",
                         fog, 8, run_fog, need_in_game_plain, ZDBG_CHANGES_GAME);
        add_plain_action("x3.light", "Set stage light",
                         "Sets ambient (kind 0) or directional light 1 to 3 of the stage and player actor.", light, 7,
                         run_light, need_in_game_plain, ZDBG_CHANGES_GAME);
        add_plain_action("x3.wind", "Set wind",
                         "Configures directional (kind 0) or point (kind 1) wind in slots 0 to 3.", wind, 8, run_wind,
                         need_in_game_plain, ZDBG_CHANGES_GAME);
        add_plain_action("x3.sound_number", "Play sound effect",
                         "Starts sound number N (with optional layout mode 0 to 4) through seVoiceStartDefault.",
                         sound_num, 2, run_sound_number, 0, 0);
        add_plain_action("x3.sound_music", "Play music", "Plays snd\\adx\\NAME.adx on sound slot 0.", music_name, 1,
                         run_sound_music, 0, 0);
        add_plain_action("x3.sound_stream", "Play stream", "Plays an ADX file by game path on sound slot 1.",
                         stream_path, 1, run_sound_stream, 0, 0);
        add_plain_action("x3.sound_stop", "Stop sound", "Stops sound effect channels and stream slots 0 and 1.", 0, 0,
                         run_sound_stop, 0, 0);
    }

    add_panel("x3.look", "Look",
              "Inspect and adjust map colour, clear colour, fog, lighting, wind and world display layers.", draw_look,
              ZDBG_CHANGES_GAME);
    add_panel_in("x3.audio", "Audio", ZDBG_GROUP_SOUND, ZDBG_FOR_DEVELOPER,
                 "Output peak levels, PCM stream queues and active sound driver voices.", draw_audio, 0);
    add_panel("x3.sound_test", "Sound test", "Play sound effect numbers, music tracks and ADX streams, or stop audio.",
              draw_sound_test, ZDBG_CHANGES_GAME);
    add_panel("x3.story_flags", "Story flags",
              "Inspect script flag references from loaded scripts, edit flag values and keep or restore flag snapshots.",
              draw_story_flags, ZDBG_CHANGES_GAME);
    add_panel("x3.text_check", "Text check",
              "Browse every entry of the Episode III text tables with control bytes written out.", draw_text_check, 0);
}
