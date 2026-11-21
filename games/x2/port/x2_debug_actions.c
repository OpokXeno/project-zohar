/* The game's tester actions of the debug overlay (x2_debug_actions.h).
 *
 * Every action that touches the game's records runs at the field gate and does what the game's
 * own code does for the same change:
 *   travel       the place change of the scripts (runtime.c) and of the map objects: the next place
 *                and the entry key are written, the field loop leaves for the place
 *   flag         xglFlagsSet, as the script native setFlag
 *   event_flag   gameWork.eventFlags, as the event natives
 *   money        msgBalanceSet
 *   recover      the party members' slots of the battle slot table, to the maxima of
 *                calcTotalParaMenu
 *   debug_text   x2_debug_tools_set_enabled, which runs between two frames */
#include "x2_debug_actions.h"

#include "x2_debug_content.h"
#include "x2_debug_tools.h"
#include "main/game_data.h"
#include "main/msg_balance.h"
#include "main/pt_member.h"
#include "main/xgl_flags.h"
#include "ov01/calc.h"
#include "ov01/unit_cmd.h"

#include "zohar/zdbg_content.h"
#include "zohar/zstr.h"

#include <stdio.h>
#include <string.h>

/* The flag area of the save image: the bytes the script's flag calls address. */
#define FLAG_AREA_BITS (0x100 * 8)
/* Widest field the flag call takes: a count of 32 gives an empty mask in the original's code. */
#define FLAG_FIELD_MAX 31
#define EVENT_FLAG_COUNT 512
/* The value msgBalanceReset starts a new game with. */
#define BALANCE_MAX 10000000
/* Bits of gameWork.control that keep the player from the field: a cut scene, a script, the
 * bits the field's menu check refuses (0x40008400), and the map that has just loaded. */
#define CONTROL_NO_FIELD (CONTROL_CFE_SCENE | 0x40008400)

extern int x2_uwamonoCurrentIndex;

/* ---- The gate ---- */

static int sInGate;
static int sGateTaken;

int x2_debug_gate(void) {
    if (zdbg_actions_pending_count() <= 0)
        return 0;
    sInGate = 1;
    sGateTaken = 0;
    zdbg_actions_run_pending(ZDBG_AT_GAME_GATE);
    sInGate = 0;
    return sGateTaken;
}

const char *x2_debug_gate_wait_reason(void) {
    if (!x2_debug_in_game())
        return "x2.debug.wait.not_field";
    if (x2_gameWork.encounterReaction != -1)
        return "x2.debug.wait.battle";
    if (x2_gameWork.nextMap != -1)
        return "x2.debug.wait.leaving";
    if (x2_gameWork.control & CONTROL_PAUSED)
        return "x2.debug.wait.paused";
    if (x2_gameWork.control & CONTROL_MAP_LOADED)
        return "x2.debug.wait.loading";
    if (x2_gameWork.control & CONTROL_NO_FIELD)
        return "x2.debug.wait.script";
    if (x2_uwamonoCurrentIndex < 0)
        return "x2.debug.wait.no_player";
    return 0;
}

/* The actions' condition at the gate: an action that took the frame (a travel) leaves the next
 * ones for the next frame of the field. */
static const char *at_gate(void *user) {
    (void)user;
    if (!sInGate)
        return "x2.debug.wait.gate";
    if (sGateTaken)
        return "x2.debug.wait.taken";
    return x2_debug_gate_wait_reason();
}

const char *x2_debug_action_at_gate(void *user) {
    return at_gate(user);
}

void x2_debug_action_take_frame(void) {
    sGateTaken = 1;
}

static void result_text(char *result, size_t size, const char *key, const char *const *args, int count) {
    x2_debug_format(result, size, 1, key, args, count);
}

static void number_text(char *out, size_t size, int value) {
    snprintf(out, size, "%d", value);
}

/* ---- The actions ---- */

static int run_travel(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    char place[16], entry[16];
    const char *args[2] = {place, entry};
    (void)user;
    (void)texts;

    x2_gameWork.nextMap = values[0];
    x2_gameWork.entryKey = values[1];
    sGateTaken = 1;
    number_text(place, sizeof(place), values[0]);
    number_text(entry, sizeof(entry), values[1]);
    result_text(result, size, "x2.debug.travel.done", args, 2);
    return Z_OK;
}

static int run_flag(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    char offset[16], width[16], before[16], after[16];
    const char *args[4] = {offset, width, before, after};
    int old;
    (void)user;
    (void)texts;

    if (values[0] + values[1] > FLAG_AREA_BITS) {
        char last[16];
        const char *range[2] = {offset, last};

        number_text(offset, sizeof(offset), values[0]);
        number_text(last, sizeof(last), values[0] + values[1] - 1);
        result_text(result, size, "x2.debug.flag.range", range, 2);
        return Z_ERROR_INVALID_ARGUMENT;
    }
    old = x2_xglFlagsSet(values[0], values[1], values[2]);
    number_text(offset, sizeof(offset), values[0]);
    number_text(width, sizeof(width), values[1]);
    number_text(before, sizeof(before), old);
    number_text(after, sizeof(after), x2_xglFlagsGet(values[0], values[1]));
    result_text(result, size, "x2.debug.flag.done", args, 4);
    return Z_OK;
}

static int run_event_flag(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    char index[16], before[16], after[16];
    const char *args[3] = {index, before, after};
    (void)user;
    (void)texts;

    number_text(index, sizeof(index), values[0]);
    number_text(before, sizeof(before), x2_gameWork.eventFlags[values[0]]);
    x2_gameWork.eventFlags[values[0]] = (signed char)values[1];
    number_text(after, sizeof(after), x2_gameWork.eventFlags[values[0]]);
    result_text(result, size, "x2.debug.event_flag.done", args, 3);
    return Z_OK;
}

static int run_money(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    char before[16], after[16];
    const char *args[2] = {before, after};
    (void)user;
    (void)texts;

    number_text(before, sizeof(before), x2_msgBalanceGet());
    x2_msgBalanceSet(values[0]);
    number_text(after, sizeof(after), x2_msgBalanceGet());
    result_text(result, size, "x2.debug.money.done", args, 2);
    return Z_OK;
}

static int run_recover(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    char count[16];
    const char *args[1] = {count};
    int slot, members = 0;
    (void)user;
    (void)values;
    (void)texts;

    for (slot = 0; slot < PARTY_SLOTS; slot++) {
        const PartyMember *member = x2_ptState.slots[slot];
        StatBlock *total, *held;

        if (member == 0)
            continue;
        /* The block with the maxima that equipment and level give (the menus' figures), and the
         * slot that keeps the member's HP and EP between the field and the battles. */
        total = x2_calcTotalParaMenu(member->id);
        held = x2_battleSlotGet(member->id);
        if (total == 0 || held == 0)
            continue;
        held->hp = total->maxHp;
        held->ep = total->maxEp;
        members++;
    }
    number_text(count, sizeof(count), members);
    result_text(result, size, "x2.debug.recover.done", args, 1);
    return Z_OK;
}

static int run_debug_text(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    char state[32];
    const char *args[1] = {state};
    (void)user;
    (void)texts;

    x2_debug_tools_set_enabled(values[0]);
    snprintf(state, sizeof(state), "%s", zstr_english(values[0] ? "x2.debug.on" : "x2.debug.off"));
    result_text(result, size, "x2.debug.debug_text.done", args, 1);
    return Z_OK;
}

/* ---- Registration ---- */

static void add(const char *id, const char *label_key, const char *help_key, const ZdbgParam *params, int count,
                int (*run)(void *, const int *, const char *const *, char *, size_t), ZdbgSafePoint point,
                unsigned flags) {
    ZdbgActionDesc a;

    memset(&a, 0, sizeof(a));
    a.id = id;
    a.label_key = label_key;
    a.help_key = help_key;
    a.audience = ZDBG_FOR_TESTER;
    a.params = params;
    a.param_count = count;
    a.safe_point = point;
    a.unavailable = point == ZDBG_AT_GAME_GATE ? at_gate : 0;
    a.run = run;
    a.flags = flags;
    zdbg_add_action(&a);
}

void x2_debug_actions_register(void) {
    static const ZdbgParam travel[] = {
        {"map", ZDBG_PARAM_INT, 1, 9999, 7001, 0},
        {"entry", ZDBG_PARAM_INT, -2, 32767, -1, 0},
    };
    static const ZdbgParam flag[] = {
        {"offset", ZDBG_PARAM_INT, 0, FLAG_AREA_BITS - 1, 0, 0},
        {"count", ZDBG_PARAM_INT, 1, FLAG_FIELD_MAX, 1, 0},
        {"value", ZDBG_PARAM_INT, 0, 0x7fffffff, 1, 0},
    };
    static const ZdbgParam event_flag[] = {
        {"index", ZDBG_PARAM_INT, 0, EVENT_FLAG_COUNT - 1, 0, 0},
        {"value", ZDBG_PARAM_INT, -128, 127, 1, 0},
    };
    static const ZdbgParam money[] = {
        {"amount", ZDBG_PARAM_INT, 0, BALANCE_MAX, 100000, 0},
    };
    static const ZdbgParam debug_text[] = {
        {"on", ZDBG_PARAM_BOOL, 0, 0, 1, 0},
    };

    add("x2.travel", "x2.debug.action.travel", "x2.debug.action.travel.help", travel, 2, run_travel,
        ZDBG_AT_GAME_GATE, ZDBG_CHANGES_GAME);
    add("x2.flag", "x2.debug.action.flag", "x2.debug.action.flag.help", flag, 3, run_flag, ZDBG_AT_GAME_GATE,
        ZDBG_CHANGES_GAME);
    add("x2.event_flag", "x2.debug.action.event_flag", "x2.debug.action.event_flag.help", event_flag, 2,
        run_event_flag, ZDBG_AT_GAME_GATE, ZDBG_CHANGES_GAME);
    add("x2.money", "x2.debug.action.money", "x2.debug.action.money.help", money, 1, run_money, ZDBG_AT_GAME_GATE,
        ZDBG_CHANGES_GAME);
    add("x2.recover", "x2.debug.action.recover", "x2.debug.action.recover.help", 0, 0, run_recover,
        ZDBG_AT_GAME_GATE, ZDBG_CHANGES_GAME);
    /* The font's switch touches no record of the game's play: it runs between two frames. */
    add("x2.debug_text", "x2.debug.action.debug_text", "x2.debug.action.debug_text.help", debug_text, 1,
        run_debug_text, ZDBG_AT_ANY_FRAME, 0);
}
