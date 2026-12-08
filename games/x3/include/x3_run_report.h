/* The game's part of the report of an automated run (--report, zohar/zreport.h).
 *
 * The program writes the report: its own members (frames, graphics errors, assertions, what the
 * last frame drew, the problems, the debug actions and the warnings of the log) and the game's
 * section "x3", which this file fills: the flips, the frames the play session ran, the places
 * the session visited with their frames, the loop flags of the game loop at the end, the script
 * machine's threads, the pacing of the pictures, and the end of the event (game argument end=1). */
#ifndef X3_RUN_REPORT_H
#define X3_RUN_REPORT_H

#include "x3_scene_report.h"

#include "zohar/zreport.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Starts the report for path when the program has not started it yet (a test that runs the game
 * without the program), then adds the game's section. Null does nothing. The module calls it with
 * ZGameRunArgs.report_path. */
void x3_run_report_start(const char *path);
/* Once per logic frame of the game, on the main thread's turn (x3_module.c main_turn). */
void x3_run_report_frame(void);
/* Writes the report (zreport_write), for a test that runs the game without the program: the
 * program writes the report itself when the game's run returns. exit_reason is what the game's
 * run returns. Nothing without a start. */
void x3_run_report_write(int exit_reason);

#ifdef __cplusplus
}
#endif

#endif
