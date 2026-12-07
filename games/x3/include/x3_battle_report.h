/* The battle section of the run report (--report), see x3_run_report.h.
 *
 * The battle's rule code calls the hooks of x3_battle_tools.h where the thing happens, and they pass it on here: a
 * battle begins and ends, a unit enters it, a turn starts, a command goes into a unit's queue, a unit's hit points
 * change, an effect starts, the spoils are known. The log keeps them in order with the frame they happened in. The
 * section has the battle's identity (the formation asked for and the one the battle picked, the flags of the request),
 * the outcome, the turns of each side and the rounds, the commands counted by kind, damage dealt and taken by each
 * unit, the effects started, the spoils (experience, skill points, money, items, levels gained) and the log. Without a
 * battle the section is null.
 *
 * The file depends on the base library only, so that the battle code that calls it does not bring the whole report and
 * the game loop into a test that links a part of the game. */
#ifndef X3_BATTLE_REPORT_H
#define X3_BATTLE_REPORT_H

#include "zohar/zreport.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The keys of Episode III's battle units: 1 to 17 are the playable characters and E.S., 18 and above the enemies
 * (BATTLE_UNIT_COUNT of the battle code). */
#define X3_BATTLE_PARTY_KEY_LIMIT 18

/* The kinds of log line, by name in the report: the line's numbers are key, a, b, c. A unit is named by its number:
 * its place among the units the battle has had (the "unit" member of the section's units), so that two enemies of
 * one kind are two units. Only a LEVEL line names a party member by its key, after the battle. */
enum {
    X3_BATTLE_NOTE_NONE,
    X3_BATTLE_NOTE_TURN, /* the unit, side (0 party, 1 enemies), round */
    X3_BATTLE_NOTE_CMD,  /* the unit, command kind (BattleCommand.kind), argument */
    X3_BATTLE_NOTE_HIT,  /* the attacker, the target, hit kind (the low byte of the kind word), result */
    X3_BATTLE_NOTE_HP,   /* the unit, change asked, hit points before, hit points after */
    X3_BATTLE_NOTE_UNIT, /* the unit, its key, side, maximum hit points */
    X3_BATTLE_NOTE_EFFECT, /* effect key (category << 12 | event) */
    X3_BATTLE_NOTE_RESULT, /* experience, skill points, money */
    X3_BATTLE_NOTE_LEVEL,  /* key of the party member, level before, level after */
    X3_BATTLE_NOTE_PILOT,  /* the unit, plan (x3_battle_pilot.h), argument */
    X3_BATTLE_NOTE_TOOL,   /* the unit or -1, tool (X3_BATTLE_TOOL_*), value */
    X3_BATTLE_NOTE_COUNT
};

/* The tools of a TOOL line. */
enum {
    X3_BATTLE_TOOL_WIN = 1,  /* the enemies' hit points were set to 0 */
    X3_BATTLE_TOOL_LOSE = 2, /* the party's hit points were set to 0 */
    X3_BATTLE_TOOL_SET_HP = 3
};

/* The ends of a battle, as the advance block's status gives them (advanceCheckResult), and the soft reset. */
enum {
    X3_BATTLE_END_RUNNING,
    X3_BATTLE_END_WON,          /* every enemy is down */
    X3_BATTLE_END_LOST,         /* every party unit is down */
    X3_BATTLE_END_ESCAPED,      /* the party ran away */
    X3_BATTLE_END_ENEMIES_FLED, /* the enemies ran away */
    X3_BATTLE_END_RESET         /* the soft reset left the battle */
};

/* A battle begins: asked is the formation of battle= (0 for a battle the game started), chosen the formation the battle
 * picked (0 for none), flags the request's battle flags, turn_limit the most turns (both sides together) before the
 * program ends, 0 for no limit. */
void x3_battle_report_begin(int asked, int chosen, int flags, int turn_limit);
/* The battle is over; status is X3_BATTLE_END_*, rounds the rounds the advance block counted. */
void x3_battle_report_end(int status, int rounds);
/* True from the begin to the end. */
int x3_battle_report_active(void);
/* Once per frame of the game, from the program's turn. */
void x3_battle_report_frame(void);
/* The turns counted so far, both sides. */
unsigned long x3_battle_report_turns(void);

/* A unit of the battle: number is its place among the units the battle has had, key its record of the battle data
 * (X3_BATTLE_PARTY_KEY_LIMIT). The calls below name a unit by its number. */
void x3_battle_report_unit(int number, int key, int side, int max_hp, int level);
void x3_battle_report_turn(int unit, int side, int round);
void x3_battle_report_command(int unit, int kind, int argument);
/* A hit is paid (calcHitDmg): the hit points that change in between belong to the attacker. */
void x3_battle_report_hit_begin(int attacker, int target, int kind, int result);
void x3_battle_report_hit_end(void);
/* The number of the unit whose hit is being paid, -1 outside a hit. */
int x3_battle_report_attacker(void);
void x3_battle_report_hp(int unit, int asked, int before, int after);
void x3_battle_report_effect(int key);
/* The spoils of the battle (BattleSpoils), with the bonus of the Finish Strike already in. */
void x3_battle_report_result(int exp, int skill_points, int money, int items);
/* A party unit's level moved from before to after between the battle's begin and the field's return. */
void x3_battle_report_level(int key, int before, int after);
void x3_battle_report_pilot(int unit, int plan, int arg);
void x3_battle_report_tool(int unit, int tool, int value);

/* The text of an end status for the log: "won", "lost", "escaped", "enemies_fled", "reset", "running". */
const char *x3_battle_report_end_name(int status);

/* The "battle" member of the report. */
void x3_battle_report_write(ZreportWriter *w);

/* Forgets everything, for a test. */
void x3_battle_report_reset(void);

#ifdef __cplusplus
}
#endif

#endif
