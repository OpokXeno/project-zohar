/* The game's part of the report of an automated run (--report, zohar/zreport.h).
 *
 * The program writes the report: its own members (frames, graphics errors, assertions, what the
 * last frame drew, the problems, the debug actions and the warnings of the log) and the game's
 * section "x2", which this file fills: the flips, the frames the play session ran, the maps
 * the session visited with their frames, the game mode (the control word of the game work) at
 * the end, and the end of the event (game argument end=1). */
#ifndef X2_RUN_REPORT_H
#define X2_RUN_REPORT_H

#include "zohar/zreport.h"

/* ---- The end of the scene's event (game argument end=1) ----
 *
 * With end=1 the program ends when the event that the session started in is over, and the
 * report says how it ended (its "end" section):
 *   jump       the game asked for a move to another map (gameWork.nextMap, as the scripts'
 *              map jumps and the map objects set it) or the map changed: the target map and
 *              the entry key
 *   battle     an encounter started (gameWork.encounterReaction): the battle is not played
 *   control    the field gave the player control: the conditions under which the field loop
 *              accepts the pause button hold (no fade, no encounter, no cut scene, no map
 *              change, no ladder step), after the first settle frames of the map
 *   game_over  the game over flag of the control word was set
 *   title      the play session returned to the title
 *   stall      for stall frames the map was in none of the states above and showed no sign of
 *              work (no cut scene, no fade, no map change)
 *   frames     none of these before the frame limit (--frames)
 * Keys: stall=N (frames, 1800 by default), settle=N (frames, 60 by default). The section is
 * written only by a run with --report. */
void x2_run_report_end_setup(int stall_frames, int settle_frames);
/* True when end=1 was given and the run has not ended yet. */
int x2_run_report_end_asked(void);

/* For the report itself. The end state lives in x2_scene_report.c, which depends on the base
 * library only, so that a test can drive it without the game. */
enum {
    X2_SCENE_END_NONE,
    X2_SCENE_END_JUMP,    /* a: the target map, b: the entry key */
    X2_SCENE_END_BATTLE,  /* a: the record index of the encounter, b: its target */
    X2_SCENE_END_CONTROL,
    X2_SCENE_END_GAME_OVER,
    X2_SCENE_END_TITLE,
    X2_SCENE_END_STALL,
};
/* The report runs (x2_run_report_start was called). */
void x2_scene_report_enable(void);
/* Once per frame of the game, in_game while the play session runs. */
void x2_scene_report_frame(int in_game);
/* Ends the run for reason. The first reason counts. On the game's thread the call asks the
 * program to end. */
void x2_scene_report_end(int reason, int a, int b);
unsigned long x2_scene_report_stall_frames(void);
unsigned long x2_scene_report_settle_frames(void);
/* The "end" member of the report. */
void x2_scene_report_write_end(ZreportWriter *writer, unsigned long frames);

/* Starts the report for path when the program has not started it yet (a test that runs the game
 * without the program), then adds the game's section. Null does nothing. */
void x2_run_report_start(const char *path);
/* Once per logic frame of the game, on the main thread's turn. */
void x2_run_report_frame(void);
/* The battle of battle=: decided once per logic frame, on the main thread's turn before the
 * report's frame, the first time the field gives control (x2_run_report_battle_check), and
 * started on the turn before the frame that holds the next start of a logic frame
 * (x2_run_report_battle_start). At the game's own rate both run on the same turn. */
void x2_run_report_battle_check(void);
void x2_run_report_battle_start(void);
/* Writes the report (zreport_write), for a test that runs the game without the program: the
 * program writes the report itself when the game's run returns. exit_reason is what the game's
 * run returns. Nothing without a start. */
void x2_run_report_write(int exit_reason);

#endif
