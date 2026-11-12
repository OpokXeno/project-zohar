/* The problems hub and the log as the debug overlay sees them: the Problems and Log panels, the
 * on-screen mark and the notice, and the log lines kept for the Log panel. */
#ifndef ZOHAR_ZDBG_PROBLEMS_INTERNAL_H
#define ZOHAR_ZDBG_PROBLEMS_INTERNAL_H

#include "zohar/zdbg_problems.h"

/* Adds the interface strings of the problems (titles, advice, the panel, the notice). */
void zdbg_problems_register_strings(void);
/* Adds the Problems panel and the Log panel to the registry. */
void zdbg_problems_register_panels(void);
void zdbg_log_panel_register(void);

/* Whether something must be drawn over the picture now: a notice that is still shown, or, when
 * indicator is true, the mark of problems not seen yet. */
bool zdbg_problems_marks_wanted(bool indicator);
/* Draws the notice and, when indicator is true, the mark, inside a frame of the interface
 * library. top is the height taken at the top of the window (the menu bar). */
void zdbg_problems_draw_marks(bool indicator, float top);

#endif
