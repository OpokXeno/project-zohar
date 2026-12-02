/* The log file of each start, and the problem report: a folder that a tester sends by hand. */
#ifndef ZOHAR_APP_PROBLEM_REPORT_H
#define ZOHAR_APP_PROBLEM_REPORT_H

#include "zohar/zcfg.h"
#include "zohar/zgame.h"
#include "zohar/zr.h"

#include <string>

/* Writes the log of this run to logs/NAME.log in the data folder, written anew at each start, and
 * keeps the files of the three runs before it (NAME.1.log to NAME.3.log). Also keeps the last log
 * lines for the Log panel. Once per process, after the platform is started. */
void log_file_start(const char *name, int log);
/* The log file's path, empty when there is none. */
const std::string &log_file_path();

/* What a problem report is made from. */
struct ProblemReportSources {
    const ZGameModule *game = nullptr;
    ZrContext *render = nullptr;     /* for the picture of the window and the graphics adapter */
    ZcfgRegistry *settings = nullptr;
    int log = 0;
};

/* Registers the action base.problem_report (the Problems panel's "Save a problem report" button,
 * the console and --debug-action run it), and base.problem, which reports a test problem. */
void problem_report_register(const ProblemReportSources &sources);
/* Writes a problem report with the tester's note, and with_state also the game's memory (state.zstate), which needs
 * the game's threads held (zrt_clock_holding): the caller passes with_state only then. Main thread. result gets the
 * sentence for the notice. Returns Z_OK, or an error when a file could not be written. */
int problem_report_save(const char *note, bool with_state, char *result, size_t size);
/* The game's sentence of where the play is, for the problems: the module's where_text, else its
 * state. Main thread. */
void problem_where_text(const ZGameModule *game, char *out, size_t size);
/* Text with the home folder of the person written as "~" and the user name as "USER". */
std::string problem_report_scrub(const std::string &text);

#endif
