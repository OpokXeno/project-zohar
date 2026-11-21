/* The battle section of the run report (--report), see x2_run_report.h.
 *
 * The battle's rule code calls the hooks below where the thing happens: a battle begins and ends, a
 * unit enters it, a turn starts, a command runs, a unit's hit points change, an effect starts, the
 * result is paid. The log keeps them in order with the frame they happened in. The section has the
 * battle's identity (think file and enemy group), the outcome and its cause, the turns of each
 * side, the commands counted by kind, damage dealt and taken by each unit, the effects started, the
 * result (experience and points, levels gained) and the log. With a battle that is not played the
 * section is null.
 *
 * The file depends on the base library only, so that the battle code that calls it does not bring
 * the whole report and the game loop into a test that links a part of the game. */
#ifndef X2_BATTLE_REPORT_H
#define X2_BATTLE_REPORT_H

#include "zohar/zreport.h"

/* The kinds of log line, by name in the report: the line's numbers are key, a, b, c. */
enum {
    X2_BATTLE_NOTE_NONE,
    X2_BATTLE_NOTE_TURN,    /* key of the unit, side (0 party, 1 enemies) */
    X2_BATTLE_NOTE_CMD,     /* key of the unit, command kind (cmd_exec.h), code, index */
    X2_BATTLE_NOTE_HIT,     /* key of the attacker, key of the target, hit mode, damage asked */
    X2_BATTLE_NOTE_HP,      /* key of the unit, change asked, hit points before, hit points after */
    X2_BATTLE_NOTE_UNIT,    /* key of the unit, side, maximum hit points, level */
    X2_BATTLE_NOTE_EFFECT,  /* effect key (group << 12 | record) */
    X2_BATTLE_NOTE_RESULT,  /* experience, skill points, class points, items dropped */
    X2_BATTLE_NOTE_LEVEL,   /* key of the unit, level reached */
    X2_BATTLE_NOTE_PILOT,   /* key of the unit, plan (x2_battle_pilot.h), argument */
    X2_BATTLE_NOTE_COUNT
};

/* The ends of a battle, as the original's battle status word gives them (x2_battleRetCodeGet). */
enum {
    X2_BATTLE_END_RUNNING,
    X2_BATTLE_END_WON,        /* every enemy is gone */
    X2_BATTLE_END_LOST,       /* every party unit is down */
    X2_BATTLE_END_ESCAPED,    /* the party left */
    X2_BATTLE_END_ENEMY_LEFT, /* the enemies left */
    X2_BATTLE_END_TIME_UP     /* the time limit of the battle ran out */
};

/* A battle begins: think is the think file, set the enemy group, turn_limit the most turns (both
 * sides together) before the program ends, 0 for no limit. */
void x2_battle_report_begin(int think, int set, int turn_limit);
/* The battle is over; status is X2_BATTLE_END_*. */
void x2_battle_report_end(int status);
/* True from the begin to the end. */
int x2_battle_report_active(void);
/* Once per frame of the game, from the program's turn. */
void x2_battle_report_frame(void);
/* The turns counted so far, both sides. */
unsigned long x2_battle_report_turns(void);

void x2_battle_report_unit(int key, int side, int max_hp, int level);
void x2_battle_report_turn(int key, int side);
void x2_battle_report_command(int key, int kind, int code, int index);
/* A hit starts and ends (calcHpDmg): the hit points that change in between belong to the attacker. */
void x2_battle_report_hit_begin(int attacker, int target, int mode, int damage);
void x2_battle_report_hit_end(void);
/* The key of the unit whose hit is being paid, -1 outside a hit. */
int x2_battle_report_attacker(void);
void x2_battle_report_hp(int key, int asked, int before, int after);
void x2_battle_report_effect(int key);
void x2_battle_report_result(int exp, int skill_points, int class_points, int items);
void x2_battle_report_level(int key, int level);
void x2_battle_report_pilot(int key, int plan, int arg);

/* The text of an end status for the log: "won", "lost", "escaped", "enemy_left", "time_up", "running". */
const char *x2_battle_report_end_name(int status);

/* The "battle" member of the report. */
void x2_battle_report_write(ZreportWriter *w);

/* Forgets everything, for a test. */
void x2_battle_report_reset(void);

#endif
