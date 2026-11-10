/*
 * TU-local declarations of main/tu151 (src/main/fx_screen_mask.c).
 */

#ifndef SRC_MAIN_FX_SCREEN_MASK_H
#define SRC_MAIN_FX_SCREEN_MASK_H

#include "shared.h"
#include "main/fx_screen_mask.h"
#include "main/game_loop_state.h"
#include "main/nml_model_set.h"
#include "main/xgl_task.h"

/*
 * The task of this file's screen effects, in a slot of the task pool of the field loop
 * (XGL_TASK_SLOT_SIZE bytes, the scheduler's prefix first). Both kinds of task share it:
 *
 *   - a screen mask (screenMask) holds the color, the duration in frames and the mode that
 *     FX_ScreenMask was given, and counts its frames in counter
 *   - an adapter (fxAdapter) waits counter frames, then starts a task that runs
 *     next_callback with the same four arguments, which a screen mask reads as its color,
 *     duration and mode
 *
 * Bit 0 of flags marks a task that has had its first visit. state is the field loop's
 * state record.
 */
typedef struct FxTask {
    XglTaskPrefix entry;
    unsigned int flags;
    int (*next_callback)(XglTaskPrefix *task);
    struct GameLoopState *state;
    union {
        int arguments[4];
        struct {
            int color;
            int duration;
            int mode;
            int unused;
        } mask;
    };
    unsigned short counter; /* the frame of a screen mask, the countdown of an adapter */
} FxTask;

_Static_assert(sizeof(FxTask) <= 0x80, "a screen effect task fits a slot of the task pool");

void x1_nmlModelSetActiveFadeIn(int duration, int packedColor, int startDelay);
void x1_nmlModelSetActiveFadeOut(int duration, int packedColor, int startDelay);

#endif /* SRC_MAIN_FX_SCREEN_MASK_H */
