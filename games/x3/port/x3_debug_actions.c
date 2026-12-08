/* The actions that change the play's records and the field gate (x3_debug_actions.h). */
#include "x3_debug_actions.h"

#include "x3_debug_data.h"
#include "x3_debug_places.h"
#include "x3_debug_tools.h"
#include "main/gameLoop.h"
#include "main/gameLoopRuntime.h"
#include "main/rg_dispmodel.h"
#include "main/xc_decode.h"

#include "zohar/zdbg_content.h"
#include "zohar/zlog.h"
#include "zohar/zstr.h"

#include <stdio.h>
#include <string.h>

/* The automatic save's conditions of the field (x3_autosave.c), which the gate shares. Weak: a program that links
 * the debug files without it has no gate condition but the play session. */
__attribute__((weak)) const char *x3_autosave_wait_reason(void);

/* The game's own place change (gameLoop.c), declared by its callers. */
void x3_placeChangeRequest(s16 place, s16 entry);
void x3_placeChangeToPosition(s16 place, DoublewordVector4 *position);
/* The heal of a save point (ov02/calc_hit.c): the HP and EP of every unit of the party to their maxima. */
void x3_battleEntriesResetToMax(s32 reserved0, s32 reserved1);

/* The entry marker of a stored position: the place starts at the position the loop block keeps, or at the origin
 * when none is kept, and its script places the player (gameStartDefaultMap starts a new game so). */
#define ENTRY_STORED 0xFFFF
#define MONEY_MAX 99999999
#define ITEM_COUNT_MAX 99
#define ITEM_ID_LAST 0xBF
#define FLAG_BITS 1024
#define FLAG_BYTES 32
#define ENEMY_BITS 2048
/* The index bit of the script natives getFlag and setFlag that selects the flag bytes. */
#define SCRIPT_FLAG_BYTE 0x1000

/* ---- The gate ---- */

static int sInGate;
static int sGateTaken;

int x3_debug_gate(void) {
    /* The game's own chords open the debug menu, which runs its own frames: only while the player is in control. */
    if (x3_debug_gate_wait_reason() == 0)
        x3_debug_tools_field_frame();
    if (zdbg_actions_pending_count() <= 0)
        return 0;
    sInGate = 1;
    sGateTaken = 0;
    zdbg_actions_run_pending(ZDBG_AT_GAME_GATE);
    sInGate = 0;
    return sGateTaken;
}

const char *x3_debug_gate_wait_reason(void) {
    /* The automatic save words its reasons for the autosave's own line, the gate for the debug panels: the same
     * conditions under the debug keys. */
    static const char *const kReasons[][2] = {
        {"x3.autosave.wait.not_field", "x3.debug.wait.not_field"},
        {"x3.autosave.wait.leaving", "x3.debug.wait.leaving"},
        {"x3.autosave.wait.battle", "x3.debug.wait.battle"},
        {"x3.autosave.wait.loading", "x3.debug.wait.loading"},
        {"x3.autosave.wait.menu", "x3.debug.wait.menu"},
        {"x3.autosave.wait.no_player", "x3.debug.wait.no_player"},
        {"x3.autosave.wait.script", "x3.debug.wait.script"},
        {"x3.autosave.wait.minigame", "x3.debug.wait.minigame"},
    };
    const char *reason;
    size_t i;

    if (!x3_debug_in_game())
        return "x3.debug.wait.not_field";
    if (!x3_autosave_wait_reason)
        return 0;
    reason = x3_autosave_wait_reason();
    if (reason == 0)
        return 0;
    for (i = 0; i < sizeof(kReasons) / sizeof(kReasons[0]); i++) {
        if (strcmp(reason, kReasons[i][0]) == 0)
            return kReasons[i][1];
    }
    return "x3.debug.wait.script";
}

/* The actions' condition at the gate: an action that took the frame (a travel) leaves the next ones for the next
 * frame of the field. */
static const char *at_gate(void *user) {
    (void)user;
    if (!sInGate)
        return "x3.debug.wait.gate";
    if (sGateTaken)
        return "x3.debug.wait.taken";
    return x3_debug_gate_wait_reason();
}

const char *x3_debug_action_at_gate(void *user) {
    return at_gate(user);
}

void x3_debug_action_take_frame(void) {
    sGateTaken = 1;
}

void x3_debug_gate_line(void) {
    const char *wait = x3_debug_gate_wait_reason();

    if (wait)
        zdbg_text_state(ZDBG_STATE_WARNING, "%s", zstr_get(wait));
    else
        zdbg_text_state(ZDBG_STATE_GOOD, "%s", zstr_get("x3.debug.gate.ready"));
    zdbg_tooltip(zstr_get("x3.debug.gate.help"));
    if (zdbg_actions_pending_count() > 0)
        zdbg_text("%s", zstr_get("x3.debug.gate.pending"));
}

static void result_text(char *result, size_t size, const char *key, const char *const *args, int count) {
    x3_debug_format(result, size, 1, key, args, count);
}

static void number_text(char *out, size_t size, int value) {
    snprintf(out, size, "%d", value);
}

/* The entry marker of the loop block as the actions show it: -1 for a stored position. */
static int entry_shown(unsigned int marker) {
    return marker == ENTRY_STORED ? -1 : (int)marker;
}

/* ---- Travel ---- */

/* The place the last travel left: its number, its entry marker and where the player stood. */
static int sOriginPlace = -1, sOriginEntry = -1, sOriginHasSpot;
static DoublewordVector4 sOriginSpot;
/* The map key x3.map asked for, 0 for none. */
static int sMapSwap;
/* The place left when x3.minigame started HaKox (place 5010), restored when x3_minigameRun returns. */
static int sMinigameReturnArmed;
static int sMinigameReturnPlace = -1, sMinigameReturnEntry = -1, sMinigameReturnHasSpot;
static DoublewordVector4 sMinigameReturnSpot;

static void origin_keep(void) {
    const RgDispModel *player = x3_RgDispModelFindByKey(0);

    sOriginPlace = GAME_LOOP_BLOCK->placeNumber;
    sOriginEntry = entry_shown(GAME_LOOP_BLOCK->entryMarker);
    sOriginHasSpot = 0;
    memset(&sOriginSpot, 0, sizeof(sOriginSpot));
    /* What the save keeps of the player (stateSave): the position, and the turn of its actor in w. */
    if (player != 0 && player->actor != 0) {
        sOriginSpot.vector.x = player->position.x;
        sOriginSpot.vector.y = player->position.y;
        sOriginSpot.vector.z = player->position.z;
        sOriginSpot.vector.w = player->actor->rotation.y;
        sOriginHasSpot = 1;
    }
}

static int run_travel(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    char place[16], entry[16];
    const char *args[2] = {place, entry};
    (void)user;
    (void)texts;

    number_text(place, sizeof(place), values[0]);
    number_text(entry, sizeof(entry), values[1]);
    /* A place without its resource list cannot load: the scene list is read before anything else of the place. */
    if (!x3_debug_place_exists(values[0])) {
        result_text(result, size, "x3.debug.travel.no_place", args, 1);
        return Z_ERROR_NOT_FOUND;
    }
    origin_keep();
    sMapSwap = 0;
    x3_placeChangeRequest((s16)values[0], (s16)(values[1] < 0 ? ENTRY_STORED : values[1]));
    sGateTaken = 1;
    result_text(result, size, "x3.debug.travel.done", args, 2);
    return Z_OK;
}

int x3_debug_travel_origin(int *place, int *entry) {
    if (sOriginPlace < 0)
        return 0;
    *place = sOriginPlace;
    *entry = sOriginEntry;
    return 1;
}

static int run_travel_back(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    char place[16], entry[16];
    const char *args[2] = {place, entry};
    const int back = sOriginPlace, back_entry = sOriginEntry, spot = sOriginHasSpot;
    DoublewordVector4 at = sOriginSpot;
    (void)user;
    (void)values;
    (void)texts;

    if (back < 0) {
        result_text(result, size, "x3.debug.travel_back.none", 0, 0);
        return Z_ERROR_NOT_FOUND;
    }
    number_text(place, sizeof(place), back);
    number_text(entry, sizeof(entry), back_entry);
    /* The way back of the way back is the place left now. */
    origin_keep();
    sMapSwap = 0;
    if (spot)
        x3_placeChangeToPosition((s16)back, &at);
    else
        x3_placeChangeRequest((s16)back, (s16)(back_entry < 0 ? ENTRY_STORED : back_entry));
    sGateTaken = 1;
    result_text(result, size, "x3.debug.travel_back.done", args, 2);
    return Z_OK;
}

/* ---- A map alone ---- */

static int map_choices(void *user, ZdbgChoice *out, int max) {
    (void)user;
    return x3_debug_map_choices(out, max);
}

int x3_debug_map_swap(int key) {
    const int swapped = sMapSwap;

    if (swapped == 0)
        return key;
    sMapSwap = 0;
    zlog_write(zlog_channel("x3.debug"), ZLOG_INFO, "place %04d loads the map 0x%x in place of 0x%x",
               (int)GAME_LOOP_BLOCK->placeNumber, (unsigned int)swapped, (unsigned int)key);
    return swapped;
}

/* The debug stage menu's map choice, in the terms of a running game: the place that runs loads again, with the
 * chosen map model in place of the one its list names, and the player at the chosen entry marker (the first one
 * of the map when the map has no such marker, as markerPositionGet falls back). */
static int run_map(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    char place[16];
    const char *args[2];
    (void)user;
    (void)texts;

    if ((values[0] & 0xFF000000) != 0x01000000 || (values[0] & 0xFFFF) <= 0 ||
        (values[0] & 0xFFFF) >= x3_xcKeyTableEntryCount((u32)values[0]) || x3_xcKeyRecordName(values[0]) == 0)
        return Z_ERROR_INVALID_ARGUMENT;
    origin_keep();
    x3_placeChangeRequest((s16)GAME_LOOP_BLOCK->placeNumber, (s16)(values[1] < 0 ? ENTRY_STORED : values[1]));
    sMapSwap = values[0];
    sGateTaken = 1;
    number_text(place, sizeof(place), sOriginPlace);
    args[0] = x3_xcKeyRecordName(values[0]);
    args[1] = place;
    result_text(result, size, "x3.debug.map.done", args, 2);
    return Z_OK;
}

/* ---- Minigame (HaKox) ---- */

static int run_minigame(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    (void)user;
    (void)values;
    (void)texts;

    if (!x3_debug_place_exists(5010)) {
        result_text(result, size, "x3.debug.minigame.no_place", 0, 0);
        return Z_ERROR_NOT_FOUND;
    }
    origin_keep();
    sMinigameReturnPlace = sOriginPlace;
    sMinigameReturnEntry = sOriginEntry;
    sMinigameReturnHasSpot = sOriginHasSpot;
    sMinigameReturnSpot = sOriginSpot;
    sMinigameReturnArmed = 1;
    sMapSwap = 0;
    x3_placeChangeRequest(5010, ENTRY_STORED);
    sGateTaken = 1;
    result_text(result, size, "x3.debug.minigame.done", 0, 0);
    return Z_OK;
}

int x3_debug_minigame_return(void) {
    if (!sMinigameReturnArmed)
        return 0;
    sMinigameReturnArmed = 0;
    if (GAME_LOOP_BLOCK->loopFlags & LOOP_FLAG_ABORT) {
        /* Prevent 5010.sb's mapJump(1300, 98) from overriding the soft-reset abort. */
        GAME_LOOP_BLOCK->loopFlags |= LOOP_FLAG_SLOT_CHANGE_PENDING;
        return 1;
    }
    if (sMinigameReturnHasSpot)
        x3_placeChangeToPosition((s16)sMinigameReturnPlace, &sMinigameReturnSpot);
    else
        x3_placeChangeRequest((s16)sMinigameReturnPlace,
                              (s16)(sMinigameReturnEntry < 0 ? ENTRY_STORED : sMinigameReturnEntry));
    return 1;
}

/* ---- Flags ---- */

static const char *const kFlagKinds[X3_DEBUG_FLAG_KINDS] = {"bit", "byte", "enemy", "enemy2", "treasure"};
static const int kFlagCounts[X3_DEBUG_FLAG_KINDS] = {FLAG_BITS, FLAG_BYTES, ENEMY_BITS, ENEMY_BITS, FLAG_BITS};

const char *x3_debug_flag_kind_name(int kind) {
    return kind >= 0 && kind < X3_DEBUG_FLAG_KINDS ? kFlagKinds[kind] : "";
}

int x3_debug_flag_count(int kind) {
    return kind >= 0 && kind < X3_DEBUG_FLAG_KINDS ? kFlagCounts[kind] : 0;
}

int x3_debug_flag_get(int kind, int index) {
    if (index < 0 || index >= x3_debug_flag_count(kind))
        return 0;
    switch (kind) {
    case X3_DEBUG_FLAG_BIT: return x3_bitmapTestBit(index);
    case X3_DEBUG_FLAG_BYTE: return x3_saveFlagByteGet(index);
    case X3_DEBUG_FLAG_ENEMY: return x3_saveWordTestBit(index, 0);
    case X3_DEBUG_FLAG_ENEMY2: return x3_saveWordTestBit(index, 1);
    case X3_DEBUG_FLAG_TREASURE: return x3_bitmapSecondTestBit(index);
    default: return 0;
    }
}

static void flag_set(int kind, int index, int value) {
    switch (kind) {
    case X3_DEBUG_FLAG_BIT: x3_bitmapSetBit(index, value); break;
    case X3_DEBUG_FLAG_BYTE: x3_saveFlagByteSet(index, value); break;
    case X3_DEBUG_FLAG_ENEMY: x3_saveWordSetBit(index, 0, value); break;
    case X3_DEBUG_FLAG_ENEMY2: x3_saveWordSetBit(index, 1, value); break;
    case X3_DEBUG_FLAG_TREASURE: x3_bitmapSecondSetBit(index, value); break;
    default: break;
    }
}

static int flag_kind_choices(void *user, ZdbgChoice *out, int max) {
    int i;
    (void)user;

    for (i = 0; i < X3_DEBUG_FLAG_KINDS && i < max; i++) {
        out[i].value = i;
        out[i].name = kFlagKinds[i];
        out[i].label = 0;
    }
    return X3_DEBUG_FLAG_KINDS;
}

static int run_flag(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    const int kind = values[0], index = values[1], value = values[2];
    char number[16], before[16], after[16], last[16];
    const char *args[4] = {kFlagKinds[kind], number, before, after};
    (void)user;
    (void)texts;

    number_text(number, sizeof(number), index);
    if (index >= x3_debug_flag_count(kind)) {
        const char *range[2] = {kFlagKinds[kind], last};

        number_text(last, sizeof(last), x3_debug_flag_count(kind) - 1);
        result_text(result, size, "x3.debug.flag.range", range, 2);
        return Z_ERROR_INVALID_ARGUMENT;
    }
    if (kind != X3_DEBUG_FLAG_BYTE && value > 1) {
        result_text(result, size, "x3.debug.flag.bit_value", 0, 0);
        return Z_ERROR_INVALID_ARGUMENT;
    }
    number_text(before, sizeof(before), x3_debug_flag_get(kind, index));
    flag_set(kind, index, value);
    number_text(after, sizeof(after), x3_debug_flag_get(kind, index));
    result_text(result, size, "x3.debug.flag.done", args, 4);
    return Z_OK;
}

static int run_story(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    char before[16], after[16];
    const char *args[2] = {before, after};
    (void)user;
    (void)texts;

    number_text(before, sizeof(before), x3_storyProgressGet());
    x3_storyProgressSet(values[0]);
    number_text(after, sizeof(after), x3_storyProgressGet());
    result_text(result, size, "x3.debug.story.done", args, 2);
    return Z_OK;
}

/* A copy of every flag area as the flag calls read them, and the scenario number. */
typedef struct FlagCopy {
    unsigned char bits[FLAG_BITS / 8];
    unsigned char bytes[FLAG_BYTES];
    unsigned char enemies[2][ENEMY_BITS / 8];
    unsigned char treasures[FLAG_BITS / 8];
    int story;
} FlagCopy;

static FlagCopy sFlagCopy;
static int sFlagCopyKept;

static void copy_bits(unsigned char *bits, int kind, int keep) {
    int i;

    for (i = 0; i < x3_debug_flag_count(kind); i++) {
        if (keep) {
            if (x3_debug_flag_get(kind, i))
                bits[i >> 3] |= (unsigned char)(1u << (i & 7));
            else
                bits[i >> 3] &= (unsigned char)~(1u << (i & 7));
        } else {
            flag_set(kind, i, (bits[i >> 3] >> (i & 7)) & 1);
        }
    }
}

static void flags_copy(FlagCopy *copy, int keep) {
    int i;

    copy_bits(copy->bits, X3_DEBUG_FLAG_BIT, keep);
    copy_bits(copy->enemies[0], X3_DEBUG_FLAG_ENEMY, keep);
    copy_bits(copy->enemies[1], X3_DEBUG_FLAG_ENEMY2, keep);
    copy_bits(copy->treasures, X3_DEBUG_FLAG_TREASURE, keep);
    for (i = 0; i < FLAG_BYTES; i++) {
        if (keep)
            copy->bytes[i] = (unsigned char)x3_saveFlagByteGet(i);
        else
            x3_saveFlagByteSet(i, copy->bytes[i]);
    }
    if (keep)
        copy->story = x3_storyProgressGet();
    else
        x3_storyProgressSet(copy->story);
}

static int run_flags_copy(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    (void)user;
    (void)texts;

    if (values[0]) {
        flags_copy(&sFlagCopy, 1);
        sFlagCopyKept = 1;
        result_text(result, size, "x3.debug.flags_copy.kept", 0, 0);
        return Z_OK;
    }
    if (!sFlagCopyKept) {
        result_text(result, size, "x3.debug.flags_copy.none", 0, 0);
        return Z_ERROR_NOT_FOUND;
    }
    flags_copy(&sFlagCopy, 0);
    result_text(result, size, "x3.debug.flags_copy.restored", 0, 0);
    return Z_OK;
}

int x3_debug_flags_copy_kept(void) {
    return sFlagCopyKept;
}

/* ---- Money, items, recovery ---- */

static int run_money(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    char before[16], after[16];
    const char *args[2] = {before, after};
    (void)user;
    (void)texts;

    number_text(before, sizeof(before), x3_itemCountGet(INVENTORY_KIND_MONEY, 0));
    x3_itemCountSet(INVENTORY_KIND_MONEY, 0, values[0]);
    number_text(after, sizeof(after), x3_itemCountGet(INVENTORY_KIND_MONEY, 0));
    result_text(result, size, "x3.debug.money.done", args, 2);
    return Z_OK;
}

static int item_category_choices(void *user, ZdbgChoice *out, int max) {
    static const char *const names[X3_DEBUG_ITEM_CATEGORIES] = {"consumable", "weapon", "armor", "accessory", "frame",
                                                                "generator",  "cpu",    "disk",  "key"};
    int i;
    (void)user;

    for (i = 0; i < X3_DEBUG_ITEM_CATEGORIES && i < max; i++) {
        out[i].value = i;
        out[i].name = names[i];
        out[i].label = 0;
    }
    return X3_DEBUG_ITEM_CATEGORIES;
}

static int run_item(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    const int category = values[0], id = values[1];
    char name[64], before[16], after[16], number[16];
    const char *args[4] = {name, number, before, after};
    (void)user;
    (void)texts;

    number_text(number, sizeof(number), id);
    /* An id past the category's table names nothing the menus could show: the data says how many there are. */
    if (x3_debug_data_ready() && id > x3_debug_item_last(category)) {
        result_text(result, size, "x3.debug.item.no_item", args + 1, 1);
        return Z_ERROR_NOT_FOUND;
    }
    x3_debug_item_name(category, id, name, sizeof(name));
    number_text(before, sizeof(before), x3_itemCountGet(category, id));
    x3_itemCountSet(category, id, values[2]);
    number_text(after, sizeof(after), x3_itemCountGet(category, id));
    result_text(result, size, "x3.debug.item.done", args, 4);
    return Z_OK;
}

static int run_recover(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    (void)user;
    (void)values;
    (void)texts;

    x3_battleEntriesResetToMax(0, 0);
    result_text(result, size, "x3.debug.recover.done", 0, 0);
    return Z_OK;
}

static int run_debug_text(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    char state[32];
    const char *args[1] = {state};
    (void)user;
    (void)texts;

    x3_debug_tools_set_enabled(values[0]);
    snprintf(state, sizeof(state), "%s", zstr_english(values[0] ? "x3.debug.on" : "x3.debug.off"));
    result_text(result, size, "x3.debug.debug_text.done", args, 1);
    return Z_OK;
}

/* ---- Registration ---- */

static void add(const char *id, const char *label_key, const ZdbgParam *params, int count,
                int (*run)(void *, const int *, const char *const *, char *, size_t), ZdbgSafePoint point,
                unsigned flags) {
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
    a.safe_point = point;
    a.unavailable = point == ZDBG_AT_GAME_GATE ? at_gate : 0;
    a.run = run;
    a.flags = flags;
    zdbg_add_action(&a);
}

void x3_debug_actions_register(void) {
    static const ZdbgParam travel[] = {
        {"place", ZDBG_PARAM_INT, 0, 9999, 1010, 0},
        {"entry", ZDBG_PARAM_INT, -1, 32767, -1, 0},
    };
    static const ZdbgParam map[] = {
        {"map", ZDBG_PARAM_CHOICE, 0, 0, 0, map_choices},
        {"entry", ZDBG_PARAM_INT, -1, 32767, -1, 0},
    };
    static const ZdbgParam flag[] = {
        {"kind", ZDBG_PARAM_CHOICE, 0, 0, X3_DEBUG_FLAG_BIT, flag_kind_choices},
        {"index", ZDBG_PARAM_INT, 0, ENEMY_BITS - 1, 0, 0},
        {"value", ZDBG_PARAM_INT, 0, 255, 1, 0},
    };
    static const ZdbgParam story[] = {
        {"value", ZDBG_PARAM_INT, 0, 0x7fffffff, 0, 0},
    };
    static const ZdbgParam flags_copy_params[] = {
        {"keep", ZDBG_PARAM_BOOL, 0, 0, 1, 0},
    };
    static const ZdbgParam money[] = {
        {"amount", ZDBG_PARAM_INT, 0, MONEY_MAX, 100000, 0},
    };
    static const ZdbgParam item[] = {
        {"category", ZDBG_PARAM_CHOICE, 0, 0, 0, item_category_choices},
        {"id", ZDBG_PARAM_INT, 1, ITEM_ID_LAST, 1, 0},
        {"count", ZDBG_PARAM_INT, 0, ITEM_COUNT_MAX, 1, 0},
    };
    static const ZdbgParam debug_text[] = {
        {"on", ZDBG_PARAM_BOOL, 0, 0, 1, 0},
    };

    add("x3.travel", "x3.debug.action.travel", travel, 2, run_travel, ZDBG_AT_GAME_GATE, ZDBG_CHANGES_GAME);
    add("x3.travel_back", "x3.debug.action.travel_back", 0, 0, run_travel_back, ZDBG_AT_GAME_GATE, ZDBG_CHANGES_GAME);
    add("x3.map", "x3.debug.action.map", map, 2, run_map, ZDBG_AT_GAME_GATE, ZDBG_CHANGES_GAME);
    add("x3.minigame", "x3.debug.action.minigame", 0, 0, run_minigame, ZDBG_AT_GAME_GATE, ZDBG_CHANGES_GAME);
    add("x3.flag", "x3.debug.action.flag", flag, 3, run_flag, ZDBG_AT_GAME_GATE, ZDBG_CHANGES_GAME);
    add("x3.story", "x3.debug.action.story", story, 1, run_story, ZDBG_AT_GAME_GATE, ZDBG_CHANGES_GAME);
    add("x3.flags_copy", "x3.debug.action.flags_copy", flags_copy_params, 1, run_flags_copy, ZDBG_AT_GAME_GATE,
        ZDBG_CHANGES_GAME);
    add("x3.money", "x3.debug.action.money", money, 1, run_money, ZDBG_AT_GAME_GATE, ZDBG_CHANGES_GAME);
    add("x3.item", "x3.debug.action.item", item, 3, run_item, ZDBG_AT_GAME_GATE, ZDBG_CHANGES_GAME);
    add("x3.recover", "x3.debug.action.recover", 0, 0, run_recover, ZDBG_AT_GAME_GATE, ZDBG_CHANGES_GAME);
    /* The font's switch touches no record of the play: it runs between two frames. */
    add("x3.debug_text", "x3.debug.action.debug_text", debug_text, 1, run_debug_text, ZDBG_AT_ANY_FRAME, 0);
}
