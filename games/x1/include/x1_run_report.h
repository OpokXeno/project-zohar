/* What an automated run of the game met, written at exit as one JSON object (--report).
 *
 * The report counts, from the start of the session: the warnings and errors of the log by
 * channel and text (fault reports, assertions, renderer notices), the stand-ins of
 * x1_pending.c that were called with their call counts and the script natives they were
 * reached from, the script natives that have no function, and once per frame the game mode,
 * the scene and the script threads that can run. At exit it adds what the last frame drew.
 * The counters of the stand-ins and of the natives run in every session. The rest starts
 * with x1_run_report_start. */
#ifndef X1_RUN_REPORT_H
#define X1_RUN_REPORT_H

#include <stdio.h>

/* One stand-in of x1_pending.c. The record is a static of the stand-in. */
typedef struct X1PendingCall {
    const char *name;
    unsigned long count;
    struct X1PendingCall *next;
    /* The script natives the stand-in was called from, by name, and how often. */
    char natives[4][96];
    unsigned long native_counts[4];
    const void *last_native; /* the method of the last call, so that a name is built once per change */
    int last_slot;
    unsigned long battle_count; /* calls while the battle entry's battle ran */
} X1PendingCall;

/* Counts a call of the stand-in that owns the record. */
void x1_pending_called(X1PendingCall *call);

/* The first line of every function stand-in of x1_pending.c. */
#define X1_PENDING_CALLED()                                                                                            \
    do {                                                                                                               \
        static X1PendingCall pending_call_ = {__func__};                                                               \
        x1_pending_called(&pending_call_);                                                                             \
    } while (0)

/* ---- The battle section ----
 *
 * A battle that the port's battle entry starts (battle=, x1_boot.h) gets a section of its own:
 * the units created on each side, the turns each side took, the commands handed to the units by
 * kind, the effects started, the battle messages, the result and whether the settlement screen
 * was reached, and the faults, assertion reports and stand-ins that the battle met. The battle
 * code reports what happens through x1_run_report_battle_event. The counters run in every
 * session, the section is written when the battle was started by the battle entry. */
enum {
    X1_BATTLE_EVENT_UNIT = 1,       /* a: side (0 party, 1 enemies), b: character id */
    X1_BATTLE_EVENT_TURN = 2,       /* a: side */
    X1_BATTLE_EVENT_COMMAND = 3,    /* a: side, b: the command (unitCmdTbl's index) */
    X1_BATTLE_EVENT_EFFECT = 4,     /* b: the effect number */
    X1_BATTLE_EVENT_MESSAGE = 5,    /* text: the message */
    X1_BATTLE_EVENT_SETTLEMENT = 6, /* the settlement screen starts */
};
void x1_run_report_battle_event(int event, int a, int b, const char *text);
/* The battle's log: one line per rule the battle applied, with the frame, the character id of
 * the unit it concerns and three values. The section keeps the first lines of the battle. */
enum {
    X1_BATTLE_NOTE_TURN = 1,   /* a unit's turn starts: AP, HP, EP after calcTurnStart */
    X1_BATTLE_NOTE_CMD,        /* a command is handed to the unit: selector, argument, extra */
    X1_BATTLE_NOTE_HIT,        /* calcHitDmg on the target: hit result, damage, ichigekiHit */
    X1_BATTLE_NOTE_HP,         /* calcHpDmg on the target: hit mode, amount, HP (or EP) after */
    X1_BATTLE_NOTE_AP,         /* calcAp: change, AP after, 1 when it was paid */
    X1_BATTLE_NOTE_BP,         /* calcBp: points added, gauge after, boost count after */
    X1_BATTLE_NOTE_BOOST,      /* calcBoost: mode, boost count after */
    X1_BATTLE_NOTE_SLOT,       /* menuTimeSet: the Event Slot value, its point multiplier */
    X1_BATTLE_NOTE_STAT_SET,   /* calcStatSet: category, mask, result */
    X1_BATTLE_NOTE_STAT_RESET, /* calcStatReset: category, mask, alternative mask */
    X1_BATTLE_NOTE_GAIN,       /* monsGainSet for a defeated enemy: experience, money, items noted */
    X1_BATTLE_NOTE_ITEM,       /* an item leaves the inventory: item id, count after */
    X1_BATTLE_NOTE_ESCAPE,     /* the escape roll: chance, roll, success */
    X1_BATTLE_NOTE_LEVEL,      /* the settlement screen raises a level: level after, experience */
    X1_BATTLE_NOTE_UNIT,       /* a unit enters: maxHp, baseAtk, magAttack */
};
void x1_run_report_battle_note(int kind, int chara, int a, int b, int c);
/* The battle entry's battle starts: think file, monster set and the turn limit (0 for none).
 * When the turn after the limit starts the program is asked to end. */
void x1_run_report_battle_begin(int think, int set, int turn_limit);
/* The battle is over: what battleRetCodeGet gives (1 won, 2 lost, 3 escaped). */
void x1_run_report_battle_end(int result);
/* For the report itself (x1_battle_report.c): true while the battle entry's battle runs, the
 * count of a round of the game's threads, and the section written into file with the stage and
 * the monster set that the battle used. */
int x1_battle_report_active(void);
void x1_battle_report_frame(void);
void x1_battle_report_write(FILE *file, int map, int set);

/* Starts the counters that need a log sink and a native hook. path is where
 * x1_run_report_write writes. Null does nothing. */
void x1_run_report_start(const char *path);
/* Once per round of the game's threads. */
void x1_run_report_frame(void);
/* Writes the report. exit_reason is what the game's run returns. Nothing without a start. */
void x1_run_report_write(int exit_reason);

#endif
