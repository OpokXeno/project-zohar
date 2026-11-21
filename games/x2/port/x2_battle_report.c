/* The battle section of the run report, see x2_battle_report.h. */
#include "x2_battle_report.h"

#include "zohar/zgame.h"
#include "zohar/zrt.h"

#include <stdio.h>
#include <string.h>

#define UNIT_LIMIT 16
#define EFFECT_LIMIT 128
#define KIND_LIMIT 40
#define NOTE_LIMIT 6000

/* The command kinds by number (ov01/cmd_exec.h): the unit command a battle command becomes. */
static const char *const kind_names[KIND_LIMIT] = {
    [0] = "none",    [1] = "technique", [2] = "wait",       [3] = "lookup",  [4] = "item",
    [5] = "swap",    [6] = "snapshot",  [7] = "leave",      [8] = "refresh", [9] = "think_end",
    [14] = "code_wait", [37] = "remove",
};

static const char *const note_names[X2_BATTLE_NOTE_COUNT] = {
    "", "turn", "cmd", "hit", "hp", "unit", "effect", "result", "level", "pilot",
};

typedef struct Unit {
    int key, side, max_hp, level;
    long dealt, taken, healed;
    unsigned long turns;
} Unit;

typedef struct Note {
    unsigned long frame;
    int kind, key, a, b, c;
} Note;

typedef struct EffectCount {
    int key;
    unsigned long count;
} EffectCount;

static unsigned long frames;
static int active;

static struct {
    int started, ended, status, think, set, turn_limit, limit_reached, attacker;
    unsigned long begin_frame, end_frame, first_turn_frame;
    unsigned long turns[2];
    unsigned long commands[2][KIND_LIMIT];
    unsigned long commands_other;
    Unit units[UNIT_LIMIT];
    int unit_count;
    unsigned long units_dropped;
    EffectCount effects[EFFECT_LIMIT];
    int effect_count;
    unsigned long effects_started, effects_dropped;
    int result_given, exp, skill_points, class_points, items;
    int levels_gained;
    Note notes[NOTE_LIMIT];
    int note_count;
    unsigned long notes_dropped;
} battle;

int x2_battle_report_active(void) {
    return active;
}

void x2_battle_report_frame(void) {
    frames++;
}

unsigned long x2_battle_report_turns(void) {
    return battle.turns[0] + battle.turns[1];
}

void x2_battle_report_reset(void) {
    memset(&battle, 0, sizeof(battle));
    active = 0;
    frames = 0;
}

void x2_battle_report_begin(int think, int set, int turn_limit) {
    memset(&battle, 0, sizeof(battle));
    battle.started = 1;
    battle.think = think;
    battle.set = set;
    battle.turn_limit = turn_limit;
    battle.begin_frame = frames;
    battle.attacker = -1;
    active = 1;
}

void x2_battle_report_end(int status) {
    if (!battle.started || battle.ended)
        return;
    battle.ended = 1;
    battle.status = status;
    if (!battle.limit_reached)
        battle.end_frame = frames;
    active = 0;
}

const char *x2_battle_report_end_name(int status) {
    static const char *const names[] = {"running", "won", "lost", "escaped", "enemy_left", "time_up"};

    return status >= 0 && status < (int)(sizeof(names) / sizeof(names[0])) ? names[status] : "other";
}

static void note(int kind, int key, int a, int b, int c) {
    Note *n;

    if (!active)
        return;
    if (battle.note_count >= NOTE_LIMIT) {
        battle.notes_dropped++;
        return;
    }
    n = &battle.notes[battle.note_count++];
    n->frame = frames;
    n->kind = kind;
    n->key = key;
    n->a = a;
    n->b = b;
    n->c = c;
}

static Unit *unit_of(int key) {
    int i;

    for (i = 0; i < battle.unit_count; i++) {
        if (battle.units[i].key == key)
            return &battle.units[i];
    }
    return 0;
}

void x2_battle_report_unit(int key, int side, int max_hp, int level) {
    Unit *unit;

    if (!active)
        return;
    unit = unit_of(key);
    if (!unit) {
        if (battle.unit_count >= UNIT_LIMIT) {
            battle.units_dropped++;
            return;
        }
        unit = &battle.units[battle.unit_count++];
        unit->key = key;
    }
    unit->side = side;
    unit->max_hp = max_hp;
    unit->level = level;
    note(X2_BATTLE_NOTE_UNIT, key, side, max_hp, level);
}

void x2_battle_report_turn(int key, int side) {
    Unit *unit;

    if (!active)
        return;
    side = side != 0;
    if (battle.turns[0] + battle.turns[1] == 0)
        battle.first_turn_frame = frames;
    battle.turns[side]++;
    unit = unit_of(key);
    if (unit)
        unit->turns++;
    note(X2_BATTLE_NOTE_TURN, key, side, 0, 0);
    if (battle.turn_limit > 0 && !battle.limit_reached &&
        battle.turns[0] + battle.turns[1] > (unsigned long)battle.turn_limit) {
        /* The turn after the limit starts: the run ends here with the battle still on. */
        battle.limit_reached = 1;
        battle.end_frame = frames;
        zrt_coop_request_exit(Z_EXIT_QUIT);
    }
}

void x2_battle_report_command(int key, int kind, int code, int index) {
    Unit *unit;
    int side;

    if (!active)
        return;
    unit = unit_of(key);
    side = unit ? unit->side : key >= 16;
    if (kind >= 0 && kind < KIND_LIMIT)
        battle.commands[side != 0][kind]++;
    else
        battle.commands_other++;
    note(X2_BATTLE_NOTE_CMD, key, kind, code, index);
}

void x2_battle_report_hit_begin(int attacker, int target, int mode, int damage) {
    if (!active)
        return;
    battle.attacker = attacker;
    note(X2_BATTLE_NOTE_HIT, attacker, target, mode, damage);
}

int x2_battle_report_attacker(void) {
    return active ? battle.attacker : -1;
}

void x2_battle_report_hit_end(void) {
    battle.attacker = -1;
}

void x2_battle_report_hp(int key, int asked, int before, int after) {
    Unit *unit, *attacker;

    if (!active)
        return;
    unit = unit_of(key);
    if (unit) {
        if (after < before)
            unit->taken += before - after;
        else
            unit->healed += after - before;
    }
    if (after < before && battle.attacker >= 0) {
        attacker = unit_of(battle.attacker);
        if (attacker)
            attacker->dealt += before - after;
    }
    note(X2_BATTLE_NOTE_HP, key, asked, before, after);
}

void x2_battle_report_effect(int key) {
    int i;

    if (!active)
        return;
    battle.effects_started++;
    for (i = 0; i < battle.effect_count && battle.effects[i].key != key; i++) {
    }
    if (i < battle.effect_count) {
        battle.effects[i].count++;
    } else if (battle.effect_count < EFFECT_LIMIT) {
        battle.effects[battle.effect_count].key = key;
        battle.effects[battle.effect_count].count = 1;
        battle.effect_count++;
    } else {
        battle.effects_dropped++;
        return;
    }
    note(X2_BATTLE_NOTE_EFFECT, key, 0, 0, 0);
}

void x2_battle_report_result(int exp, int skill_points, int class_points, int items) {
    /* The result is paid after the battle's end was reported; it still belongs to it. */
    if (!battle.started)
        return;
    battle.result_given = 1;
    battle.exp = exp;
    battle.skill_points = skill_points;
    battle.class_points = class_points;
    battle.items = items;
    if (battle.note_count < NOTE_LIMIT) {
        Note *n = &battle.notes[battle.note_count++];

        n->frame = frames;
        n->kind = X2_BATTLE_NOTE_RESULT;
        n->key = 0;
        n->a = exp;
        n->b = skill_points;
        n->c = class_points;
    }
}

void x2_battle_report_level(int key, int level) {
    if (!battle.started)
        return;
    battle.levels_gained++;
    if (battle.note_count < NOTE_LIMIT) {
        Note *n = &battle.notes[battle.note_count++];

        n->frame = frames;
        n->kind = X2_BATTLE_NOTE_LEVEL;
        n->key = key;
        n->a = level;
        n->b = 0;
        n->c = 0;
    }
}

void x2_battle_report_pilot(int key, int plan, int arg) {
    note(X2_BATTLE_NOTE_PILOT, key, plan, arg, 0);
}

void x2_battle_report_write(ZreportWriter *w) {
    const char *outcome;
    int i, side;

    if (!battle.started) {
        zreport_null(w, "battle");
        return;
    }
    if (!battle.ended && !battle.limit_reached)
        battle.end_frame = frames; /* the frame limit ended the run inside the battle */
    if (battle.ended)
        outcome = x2_battle_report_end_name(battle.status);
    else
        outcome = battle.limit_reached ? "turn_limit" : "running";
    zreport_begin_object(w, "battle", 1);
    zreport_int(w, "think", battle.think);
    zreport_int(w, "set", battle.set);
    zreport_string(w, "outcome", outcome);
    zreport_int(w, "status_code", battle.status);
    zreport_int(w, "ended", battle.ended);
    zreport_int(w, "turn_limit", battle.turn_limit);
    zreport_uint(w, "begin_frame", battle.begin_frame);
    zreport_uint(w, "first_turn_frame", battle.first_turn_frame);
    zreport_uint(w, "end_frame", battle.end_frame);
    zreport_begin_object(w, "turns", 0);
    zreport_uint(w, "party", battle.turns[0]);
    zreport_uint(w, "enemies", battle.turns[1]);
    zreport_end_object(w);
    zreport_begin_array(w, "units", 0);
    for (i = 0; i < battle.unit_count; i++) {
        const Unit *unit = &battle.units[i];

        zreport_begin_object(w, 0, 0);
        zreport_int(w, "key", unit->key);
        zreport_int(w, "side", unit->side);
        zreport_int(w, "max_hp", unit->max_hp);
        zreport_int(w, "level", unit->level);
        zreport_uint(w, "turns", unit->turns);
        zreport_int(w, "damage_dealt", (int)unit->dealt);
        zreport_int(w, "damage_taken", (int)unit->taken);
        zreport_int(w, "healed", (int)unit->healed);
        zreport_end_object(w);
    }
    zreport_end_array(w);
    zreport_uint(w, "units_dropped", battle.units_dropped);
    for (side = 0; side < 2; side++) {
        zreport_begin_object(w, side ? "commands_enemies" : "commands_party", 0);
        for (i = 0; i < KIND_LIMIT; i++) {
            if (battle.commands[side][i]) {
                char name[16];

                if (kind_names[i])
                    zreport_uint(w, kind_names[i], battle.commands[side][i]);
                else {
                    snprintf(name, sizeof(name), "kind_%d", i);
                    zreport_uint(w, name, battle.commands[side][i]);
                }
            }
        }
        zreport_end_object(w);
    }
    zreport_uint(w, "commands_other", battle.commands_other);
    zreport_uint(w, "effects_started", battle.effects_started);
    zreport_uint(w, "effects_dropped", battle.effects_dropped);
    zreport_begin_array(w, "effects", 0);
    for (i = 0; i < battle.effect_count; i++) {
        zreport_begin_object(w, 0, 0);
        zreport_int(w, "key", battle.effects[i].key);
        zreport_uint(w, "count", battle.effects[i].count);
        zreport_end_object(w);
    }
    zreport_end_array(w);
    zreport_begin_object(w, "result", 0);
    zreport_int(w, "given", battle.result_given);
    zreport_int(w, "exp", battle.exp);
    zreport_int(w, "skill_points", battle.skill_points);
    zreport_int(w, "class_points", battle.class_points);
    zreport_int(w, "items", battle.items);
    zreport_int(w, "levels_gained", battle.levels_gained);
    zreport_end_object(w);
    zreport_uint(w, "log_dropped", battle.notes_dropped);
    zreport_begin_array(w, "log", 1);
    for (i = 0; i < battle.note_count; i++) {
        const Note *n = &battle.notes[i];
        int kind = n->kind > 0 && n->kind < X2_BATTLE_NOTE_COUNT ? n->kind : 0;

        zreport_begin_array(w, 0, 0);
        zreport_uint(w, 0, n->frame);
        zreport_string(w, 0, note_names[kind]);
        zreport_int(w, 0, n->key);
        zreport_int(w, 0, n->a);
        zreport_int(w, 0, n->b);
        zreport_int(w, 0, n->c);
        zreport_end_array(w);
    }
    zreport_end_array(w);
    zreport_end_object(w);
}
