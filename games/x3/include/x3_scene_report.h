/* The end of the scene's event (game argument end=1) of the run report: what ends the run and how the report says it.
 * It depends on the base library only, so that a test can drive it without the game. */
#ifndef X3_SCENE_REPORT_H
#define X3_SCENE_REPORT_H

#include "zohar/zreport.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ---- The end of the scene's event (game argument end=1) ----
 *
 * With end=1 the program ends when the event that the session started in is over, and the
 * report says how it ended (its "end" section):
 *   jump       the game asked for a move to another place (x3_placeChangeRequest: loop flag
 *              LOOP_FLAG_SLOT_CHANGE_PENDING, the place and entry marker of the game loop block) or the place
 *              changed: the target place and the entry marker
 *   battle     a battle was requested (the step stack runs the battle's steps, or loop flag 0x10000):
 *              the battle is not played
 *   control    the field gave the player control: the conditions under which the field step opens the
 *              main menu (x3_autosave_wait_reason answers null), after the first settle frames of the place
 *   abort      the abort flag of the game loop was set (a soft reset or a script's abort)
 *   title      the play session returned to the title
 *   stall      for stall frames the place was in none of the states above and showed no sign of
 *              work (no event, no fade, no place change)
 *   frames     none of these before the frame limit (--frames)
 * Keys: stall=N (frames, 1800 by default), settle=N (frames, 60 by default). The section is
 * written only by a run with --report. x3_boot_read_arguments reads end= and calls
 * x3_run_report_end_setup. */
void x3_run_report_end_setup(int stall_frames, int settle_frames);
/* True when end=1 was given and the run has not ended yet. */
int x3_run_report_end_asked(void);

/* For the report itself. The end state lives in x3_scene_report.c, which depends on the base
 * library only, so that a test can drive it without the game. */
enum {
    X3_SCENE_END_NONE,
    X3_SCENE_END_JUMP,   /* a: the target place, b: the entry marker */
    X3_SCENE_END_BATTLE, /* a, b: 0 */
    X3_SCENE_END_CONTROL,
    X3_SCENE_END_ABORT,
    X3_SCENE_END_TITLE,
    X3_SCENE_END_STALL,
};
/* The report runs (x3_run_report_start was called). */
void x3_scene_report_enable(void);
/* Once per frame of the game, in_game while the play session runs. */
void x3_scene_report_frame(int in_game);
/* Ends the run for reason. The first reason counts. On the game's thread the call asks the
 * program to end. */
void x3_scene_report_end(int reason, int a, int b);
unsigned long x3_scene_report_stall_frames(void);
unsigned long x3_scene_report_settle_frames(void);
/* The "end" member of the report. */
void x3_scene_report_write_end(ZreportWriter *writer, unsigned long frames);

#ifdef __cplusplus
}
#endif

#endif
