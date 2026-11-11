/* The battle section of the run report, see x1_run_report.h.
 *
 * The battle code reports its events here (units, turns, commands, effects, messages, the
 * settlement screen). The file depends on the base library only, so that the battle and effect
 * code that calls it does not bring the whole report and the game loop into the tests that link
 * a part of the game. */
#include "x1_run_report.h"

#include "x1_script_mem.h"

#include "zohar/zlog.h"
#include "zohar/zgame.h"
#include "zohar/zrt.h"

#include <stdio.h>
#include <string.h>

#define BATTLE_UNIT_LIMIT 16
#define BATTLE_EFFECT_LIMIT 96
#define BATTLE_TEXT_LIMIT 24
#define BATTLE_TEXT_SIZE 240
#define BATTLE_COMMAND_COUNT 49
#define BATTLE_NOTE_LIMIT 6000

/* The commands of the battle units by unitCmdTbl's index (src/ov01/unit_cmd.c), named after
 * their handlers. Three handlers serve two indices: the second index carries its number. */
static const char *const battleCommandNames[BATTLE_COMMAND_COUNT] = {
    "free",           "atk",           "ether",          "item",          "guard",          "agws",
    "move",           "stand",         "end",            "dmg",           "eva",            "def",
    "dead",           "mot",           "tgtset",         "turn",          "turn_16",        "move_cha",
    "move_pos",       "move_cha_norm", "move_pos_norm",  "move_cha_run",  "move_pos_run",   "move_cha_jump",
    "move_pos_jump",  "move_cha_hover", "move_pos_hover", "move_cha_warp", "move_pos_warp", "move_cha_jump2",
    "move_pos_jump_30", "move_cha_hover2", "move_pos_hover2", "move_cha_float", "move_pos_float",
    "move_cha_hover3", "move_pos_hover3", "btst",         "bted",           "rec",           "wake",
    "stat",           "read_wait",     "unit_change",    "turn_44",       "agws2",          "escape",
    "fade_in",        "fade_out",
};

typedef struct BattleUnitNote {
    int side, chara;
    unsigned long frame;
} BattleUnitNote;

typedef struct BattleEffectNote {
    int effect;
    unsigned long count;
} BattleEffectNote;

/* The battle effect objects created by the effect scripts' MISSILE command, by type and effect. */
typedef struct BattleObjectNote {
    int type;
    int effect;
    unsigned long count;
} BattleObjectNote;
#define BATTLE_OBJECT_LIMIT 32

/* The names of the log's lines by X1_BATTLE_NOTE_* (x1_run_report.h). */
static const char *const battleNoteNames[] = {
    "", "turn", "cmd", "hit", "hp", "ap", "bp", "boost", "slot", "stat_set", "stat_reset", "gain", "item",
    "escape", "level", "unit", "script", "result", "points", "pilot",
};

typedef struct BattleNote {
    unsigned long frame;
    int kind, chara, a, b, c;
} BattleNote;

static unsigned long frames; /* rounds of the game's threads that the report counted */
static unsigned int object_types; /* types of the battle effect objects created since the last take */
static int active;

static struct {
    int started, ended, result, think, set, turn_limit, turn_limit_reached, settlement;
    unsigned long begin_frame, end_frame, first_turn_frame, settlement_frame;
    unsigned long turns[2];
    unsigned long commands[2][BATTLE_COMMAND_COUNT];
    unsigned long commands_unknown;
    BattleUnitNote units[BATTLE_UNIT_LIMIT];
    int unit_count;
    unsigned long units_dropped;
    BattleEffectNote effects[BATTLE_EFFECT_LIMIT];
    int effect_count;
    unsigned long effects_started, effects_dropped;
    BattleObjectNote objects[BATTLE_OBJECT_LIMIT];
    int object_count;
    unsigned long objects_created, objects_dropped;
    char texts[BATTLE_TEXT_LIMIT][BATTLE_TEXT_SIZE];
    int text_count;
    unsigned long messages;
    unsigned long long asserts_begin[3], asserts_end[3];
    unsigned int script_faults_begin, script_faults_end;
    BattleNote notes[BATTLE_NOTE_LIMIT];
    int note_count;
    unsigned long notes_dropped;
} battle;

int x1_battle_report_active(void) {
    return active;
}

void x1_battle_report_frame(void) {
    frames++;
}

static void read_asserts(unsigned long long *out) {
    out[0] = (unsigned long long)zdbg_assert_count(ZDBG_KIND_INVARIANT);
    out[1] = (unsigned long long)zdbg_assert_count(ZDBG_KIND_LIMIT);
    out[2] = (unsigned long long)zdbg_assert_count(ZDBG_KIND_ORIGINAL_BUG);
}

void x1_run_report_battle_begin(int think, int set, int turn_limit) {
    memset(&battle, 0, sizeof(battle));
    battle.started = 1;
    battle.think = think;
    battle.set = set;
    battle.turn_limit = turn_limit;
    battle.begin_frame = frames;
    read_asserts(battle.asserts_begin);
    battle.script_faults_begin = x1_script_fault_count();
    active = 1;
}

/* The counters at the end of the battle, or where the run ended inside it. */
static void close_battle(void) {
    battle.end_frame = frames;
    read_asserts(battle.asserts_end);
    battle.script_faults_end = x1_script_fault_count();
}

void x1_run_report_battle_end(int result) {
    if (!battle.started || battle.ended)
        return;
    battle.ended = 1;
    battle.result = result;
    active = 0;
    if (!battle.turn_limit_reached)
        close_battle();
}

void x1_run_report_battle_event(int event, int a, int b, const char *text) {
    int i;

    if (!active)
        return;
    switch (event) {
    case X1_BATTLE_EVENT_UNIT:
        if (battle.unit_count < BATTLE_UNIT_LIMIT) {
            battle.units[battle.unit_count].side = a;
            battle.units[battle.unit_count].chara = b;
            battle.units[battle.unit_count].frame = frames;
            battle.unit_count++;
        } else {
            battle.units_dropped++;
        }
        break;
    case X1_BATTLE_EVENT_TURN:
        if (battle.turns[0] + battle.turns[1] == 0)
            battle.first_turn_frame = frames;
        battle.turns[a != 0]++;
        if (battle.turn_limit > 0 && !battle.turn_limit_reached &&
            battle.turns[0] + battle.turns[1] > (unsigned long)battle.turn_limit) {
            /* The turn after the limit starts: the run ends here with the battle still on. */
            battle.turn_limit_reached = 1;
            close_battle();
            zrt_coop_request_exit(Z_EXIT_QUIT);
        }
        break;
    case X1_BATTLE_EVENT_COMMAND:
        if (b >= 0 && b < BATTLE_COMMAND_COUNT)
            battle.commands[a != 0][b]++;
        else
            battle.commands_unknown++;
        break;
    case X1_BATTLE_EVENT_EFFECT:
        battle.effects_started++;
        for (i = 0; i < battle.effect_count && battle.effects[i].effect != b; i++) {
        }
        if (i < battle.effect_count) {
            battle.effects[i].count++;
        } else if (battle.effect_count < BATTLE_EFFECT_LIMIT) {
            battle.effects[i].effect = b;
            battle.effects[i].count = 1;
            battle.effect_count++;
        } else {
            battle.effects_dropped++;
        }
        break;
    case X1_BATTLE_EVENT_OBJECT:
        if (a >= 0 && a < 32)
            object_types |= 1u << a;
        battle.objects_created++;
        for (i = 0; i < battle.object_count && (battle.objects[i].type != a || battle.objects[i].effect != b); i++) {
        }
        if (i < battle.object_count) {
            battle.objects[i].count++;
        } else if (battle.object_count < BATTLE_OBJECT_LIMIT) {
            battle.objects[i].type = a;
            battle.objects[i].effect = b;
            battle.objects[i].count = 1;
            battle.object_count++;
        } else {
            battle.objects_dropped++;
        }
        break;
    case X1_BATTLE_EVENT_MESSAGE:
        battle.messages++;
        if (!text)
            break;
        for (i = 0; i < battle.text_count && strncmp(battle.texts[i], text, BATTLE_TEXT_SIZE - 1) != 0; i++) {
        }
        if (i == battle.text_count && battle.text_count < BATTLE_TEXT_LIMIT)
            snprintf(battle.texts[battle.text_count++], BATTLE_TEXT_SIZE, "%s", text);
        break;
    case X1_BATTLE_EVENT_SETTLEMENT:
        if (!battle.settlement) {
            battle.settlement = 1;
            battle.settlement_frame = frames;
        }
        break;
    default: break;
    }
}

void x1_run_report_battle_note(int kind, int chara, int a, int b, int c) {
    BattleNote *note;

    if (!active && !(battle.started && kind == X1_BATTLE_NOTE_LEVEL))
        return; /* the settlement screen runs after the battle's end was reported */
    if (battle.note_count >= BATTLE_NOTE_LIMIT) {
        battle.notes_dropped++;
        return;
    }
    note = &battle.notes[battle.note_count++];
    note->frame = frames;
    note->kind = kind;
    note->chara = chara;
    note->a = a;
    note->b = b;
    note->c = c;
}

/* A JSON string. The bytes of the game's own encodings are written one by one. */
static void put_string(FILE *file, const char *text) {
    const unsigned char *c;

    fputc('"', file);
    for (c = (const unsigned char *)text; *c; c++) {
        if (*c == '"' || *c == '\\')
            fprintf(file, "\\%c", *c);
        else if (*c < 0x20 || *c >= 0x80)
            fprintf(file, "\\u%04x", *c);
        else
            fputc(*c, file);
    }
    fputc('"', file);
}

void x1_battle_report_write(FILE *file, int map, int set) {
    static const char *const results[] = {"running", "won", "lost", "escaped"};
    const char *outcome;
    int i, side, first;

    if (!battle.started) {
        fprintf(file, "  \"battle\": null,\n");
        return;
    }
    if (!battle.ended && !battle.turn_limit_reached)
        close_battle(); /* the frame limit ended the run inside the battle */
    if (battle.ended)
        outcome = battle.result >= 1 && battle.result <= 3 ? results[battle.result] : "other";
    else
        outcome = battle.turn_limit_reached ? "turn_limit" : "running";
    fprintf(file, "  \"battle\": {\n    \"id\": \"%d.%d\", \"think\": %d, \"set\": %d, \"final_set\": %d, \"map\": %d,\n",
            battle.think, battle.set, battle.think, battle.set, set, map);
    fprintf(file, "    \"outcome\": \"%s\", \"result_code\": %d, \"ended\": %d, \"turn_limit\": %d,\n", outcome,
            battle.result, battle.ended, battle.turn_limit);
    fprintf(file,
            "    \"begin_frame\": %lu, \"first_turn_frame\": %lu, \"end_frame\": %lu, \"settlement\": %d, "
            "\"settlement_frame\": %lu,\n",
            battle.begin_frame, battle.first_turn_frame, battle.end_frame, battle.settlement, battle.settlement_frame);
    fprintf(file, "    \"turns\": {\"party\": %lu, \"enemies\": %lu},\n", battle.turns[0], battle.turns[1]);
    fprintf(file, "    \"units\": [");
    for (i = 0; i < battle.unit_count; i++)
        fprintf(file, "%s{\"side\": %d, \"chara\": %d, \"frame\": %lu}", i ? ", " : "", battle.units[i].side,
                battle.units[i].chara, battle.units[i].frame);
    fprintf(file, "], \"units_dropped\": %lu,\n", battle.units_dropped);
    for (side = 0; side < 2; side++) {
        fprintf(file, "    \"commands_%s\": {", side ? "enemies" : "party");
        first = 1;
        for (i = 0; i < BATTLE_COMMAND_COUNT; i++) {
            if (!battle.commands[side][i])
                continue;
            fprintf(file, "%s\"%s\": %lu", first ? "" : ", ", battleCommandNames[i], battle.commands[side][i]);
            first = 0;
        }
        fprintf(file, "},\n");
    }
    fprintf(file, "    \"commands_unknown\": %lu,\n", battle.commands_unknown);
    fprintf(file, "    \"effects_started\": %lu, \"effects_dropped\": %lu, \"effects\": [", battle.effects_started,
            battle.effects_dropped);
    for (i = 0; i < battle.effect_count; i++)
        fprintf(file, "%s{\"effect\": %d, \"count\": %lu}", i ? ", " : "", battle.effects[i].effect,
                battle.effects[i].count);
    fprintf(file, "],\n    \"objects_created\": %lu, \"objects_dropped\": %lu, \"objects\": [", battle.objects_created,
            battle.objects_dropped);
    for (i = 0; i < battle.object_count; i++)
        fprintf(file, "%s{\"type\": %d, \"effect\": %d, \"count\": %lu}", i ? ", " : "", battle.objects[i].type,
                battle.objects[i].effect, battle.objects[i].count);
    fprintf(file, "],\n    \"messages\": %lu, \"texts\": [", battle.messages);
    for (i = 0; i < battle.text_count; i++) {
        fprintf(file, "%s", i ? ", " : "");
        put_string(file, battle.texts[i]);
    }
    fprintf(file, "],\n    \"log_dropped\": %lu, \"log\": [", battle.notes_dropped);
    for (i = 0; i < battle.note_count; i++) {
        const BattleNote *note = &battle.notes[i];
        int kind = note->kind > 0 && note->kind < (int)(sizeof(battleNoteNames) / sizeof(battleNoteNames[0]))
                       ? note->kind
                       : 0;

        fprintf(file, "%s\n      [%lu, \"%s\", %d, %d, %d, %d]", i ? "," : "", note->frame, battleNoteNames[kind],
                note->chara, note->a, note->b, note->c);
    }
    fprintf(file, "],\n");
    fprintf(file,
            "    \"asserts\": {\"invariant\": %llu, \"limit\": %llu, \"original_bug\": %llu}, \"script_faults\": %u\n"
            "  },\n",
            battle.asserts_end[0] - battle.asserts_begin[0], battle.asserts_end[1] - battle.asserts_begin[1],
            battle.asserts_end[2] - battle.asserts_begin[2], battle.script_faults_end - battle.script_faults_begin);
}

unsigned int x1_run_report_battle_take_object_types(void) {
    unsigned int types = object_types;

    object_types = 0;
    return types;
}
