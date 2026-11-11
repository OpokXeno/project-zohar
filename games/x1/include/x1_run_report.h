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
    X1_BATTLE_EVENT_OBJECT = 7,     /* a: the battle effect object type (MEfCreate's), b: the effect number */
};
void x1_run_report_battle_event(int event, int a, int b, const char *text);
/* The types of the battle effect objects (X1_BATTLE_EVENT_OBJECT) created since the last
 * call, one bit per type. For the effect probe (x1_boot.h). */
unsigned int x1_run_report_battle_take_object_types(void);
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
    X1_BATTLE_NOTE_SCRIPT,     /* a think script is queued: X1_BATTLE_SCRIPT_* kind, offset, unit number */
    X1_BATTLE_NOTE_RESULT,     /* calcResult: experience, money, drops of the battle (MonsGain) */
    X1_BATTLE_NOTE_POINTS,     /* calcResult: Tech, Ether and Skill points of the battle (MonsGain) */
    X1_BATTLE_NOTE_PILOT,      /* the battle pilot's choice for a party unit: X1_BATTLE_PILOT_* plan, id, target */
};
/* The kinds of think script of X1_BATTLE_NOTE_SCRIPT. */
enum {
    X1_BATTLE_SCRIPT_INIT = 1,       /* the monster set's start script */
    X1_BATTLE_SCRIPT_TURN_START = 2, /* the monster set's turn start script */
    X1_BATTLE_SCRIPT_TURN_END = 3,   /* the monster set's turn end script */
    X1_BATTLE_SCRIPT_ATTACK = 4,     /* an enemy's attack script */
    X1_BATTLE_SCRIPT_DAMAGE = 5,     /* an enemy's damage script */
    X1_BATTLE_SCRIPT_CAMERA = 6,     /* a camera script */
    X1_BATTLE_SCRIPT_MOVIE = 7,      /* a battle movie: offset 1 MMvPlay2, 2 MMv2Play; unit 1 started, 0 not opened */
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

/* ---- The scene section ----
 *
 * What the scripts of the session did: the text windows and choice menus they opened (the
 * natives Window.create and Menu.create), the texts they printed, the last native called,
 * the movies opened (by the movie module, with the frames they were open), the effect
 * schedulers started and the sound voices keyed on. */
enum {
    X1_RUN_MOVIE_OPENED = 1,
    X1_RUN_MOVIE_FAILED = 2, /* the file is missing or cannot be decoded */
    X1_RUN_MOVIE_CLOSED = 3,
};
void x1_run_report_movie(const char *name, int event);

/* ---- The end of the scene's event (game argument end=1) ----
 *
 * With end=1 the program ends when the event that the session started in is over, and the
 * report says how it ended (its "end" section):
 *   jump       a script asked for a move to another scene (Runtime.jumpCF, jumpEvent,
 *              evsExit) or the scene changed: the target scene and entrance
 *   battle     a script started a battle (Runtime.execBattle: stage and monster set) or a
 *              field enemy did (the encounter record): the battle is not played
 *   minigame   a script started a minigame (Runtime.minigameExec)
 *   control    the field gave the player control: the conditions under which game.c lets
 *              Start and Triangle open the pause screen and the menu hold, after the first
 *              settle frames of the session
 *   game_over  the game over flag was set (a lost battle, the scene ids 9998 and 9999)
 *   title      the play session returned to the title
 *   stall      for stall frames no script native was called and no full-screen movie
 *              played: the scripts wait for something that does not come
 *   frames     none of these before the frame limit (--frames)
 * Keys: stall=N (frames, 1800 by default), settle=N (frames, 60 by default). The section is
 * written only by a run with --report. */
void x1_run_report_end_setup(int stall_frames, int settle_frames);
/* True when end=1 was given. */
int x1_run_report_end_asked(void);
/* The field calls it when it would let the player open the menu (game.c). With end=1 and
 * after the settle frames the run ends there and it does not return. Returns 0 otherwise. */
int x1_run_report_field_control(void);

/* For the report itself. The end state and the movie notes live in x1_scene_report.c, which
 * depends on the base library only, so that the field and the movie module that call it do
 * not bring the whole report into the tests that link a part of the game. */
enum {
    X1_SCENE_END_NONE,
    X1_SCENE_END_JUMP,         /* a: the target event id, b: the entrance */
    X1_SCENE_END_BATTLE,       /* a: the stage, b: the monster set (Runtime.execBattle) */
    X1_SCENE_END_FIELD_BATTLE, /* a: the stage, b: the monster set (the encounter record) */
    X1_SCENE_END_MINIGAME,     /* a: the minigame number */
    X1_SCENE_END_CONTROL,
    X1_SCENE_END_GAME_OVER,
    X1_SCENE_END_TITLE,
    X1_SCENE_END_STALL,
};
/* The report runs (x1_run_report_start was called). */
void x1_scene_report_enable(void);
/* Once per round of the game's threads, in_game while the play session runs. */
void x1_scene_report_frame(int in_game);
/* Ends the run for reason. The first reason counts. On a thread of the game the call does not
 * return: the thread is parked until the program ends. */
void x1_scene_report_end(int reason, int a, int b);
unsigned long x1_scene_report_stall_frames(void);
/* The "end" member and the "movies" member of the report. */
void x1_scene_report_write_end(FILE *file, unsigned long frames);
void x1_scene_report_write_movies(FILE *file, unsigned long frames);

/* Starts the counters that need a log sink and a native hook. path is where
 * x1_run_report_write writes. Null does nothing. */
void x1_run_report_start(const char *path);
/* Once per round of the game's threads. */
void x1_run_report_frame(void);
/* Writes the report. exit_reason is what the game's run returns. Nothing without a start. */
void x1_run_report_write(int exit_reason);

#endif
