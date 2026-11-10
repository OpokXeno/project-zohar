#include "common.h"
#include "shared.h"
#include "fx_screen_mask.h"
#include "main/fx_screen_mask.h"
#include "main/game_loop_state.h"

static int screenMask(XglTaskPrefix *entry);

/* The effects that FX_call can start, by index. */
static int (*fxFunction[1])(XglTaskPrefix *) = {screenMask};

/* A new task of this file at the end of the field loop's tasks, or null when the pool is full. */
static FxTask *fxTaskNew(int (*callback)(XglTaskPrefix *)) {
    XglTaskScheduler *scheduler = x1_GameLoopState.scheduler;
    FxTask *task;

    if (scheduler == 0) {
        return 0;
    }
    task = (FxTask *)x1_xglTaskEntryNext(scheduler, callback, scheduler->active_tail);
    if (task != 0) {
        task->flags = 0;
        task->state = &x1_GameLoopState;
        task->next_callback = 0;
    }
    return task;
}

/*
 * Per-frame step of a screen mask: keeps the model library's fade going, counts the frame,
 * and removes the task once the frame passes the duration.
 */
static int screenMask(XglTaskPrefix *entry) {
    FxTask *task = (FxTask *)entry;
    unsigned int next_frame;

    if ((task->flags & 1u) == 0u) {
        task->flags |= 1u;
        task->counter = (unsigned short)-1;
    }
    x1_nmlModelSetFadeDoit();
    next_frame = task->counter + 1u;
    task->counter = (unsigned short)next_frame;
    if (task->mask.duration < (short)next_frame) {
        x1_xglTaskRemove(&task->entry);
    }
    return 0;
}

/*
 * Task callback of a delayed effect: returns the countdown while it is still positive. When it
 * expires, starts a task that runs the stored callback with the same arguments, then removes itself.
 */
static int fxAdapter(XglTaskPrefix *entry) {
    FxTask *task = (FxTask *)entry;
    int countdown;

    if ((task->flags & 1u) == 0u) {
        task->flags |= 1u;
    }

    countdown = task->counter;
    countdown--;
    task->counter = (unsigned short)countdown;
    if ((short)countdown >= 0) {
        return countdown;
    }

    if (task->next_callback != 0) {
        FxTask *next_task = fxTaskNew(task->next_callback);
        int i;

        /* The original wrote the arguments even when the pool was full. */
        if (next_task != 0) {
            for (i = 0; i < 4; i++) {
                next_task->arguments[i] = task->arguments[i];
            }
        }
    }

    return x1_xglTaskRemove(entry);
}

/*
 * Starts a screen mask task. The first argument is unused. The color, duration and mode are
 * kept in the task.
 */
void x1_FX_ScreenMask(int unused, int color, int duration, int mode) {
    FxTask *task = fxTaskNew(screenMask);

    (void)unused;
    if (task == 0) {
        return;
    }
    task->mask.color = color;
    task->mask.duration = duration;
    task->mask.mode = mode;
}

/*
 * Queues effect effect_index through an fxAdapter task that waits command frames, copying up to
 * four of the arguments. Also starts a model fade: a fade-in when bit 0 of arguments[2] is set,
 * a fade-out otherwise, of the color arguments[0] over arguments[1] frames after the wait.
 */
void x1_FX_call(int command, int effect_index, const void *arguments, int argument_count) {
    FxTask *task = fxTaskNew(fxAdapter);
    const int *callback_arguments = arguments;
    int i;

    if (argument_count >= 5) {
        argument_count = 4;
    }
    if (task != 0) {
        task->counter = (unsigned short)command;
        /* The original read past its one-entry table for another index. */
        if (effect_index >= 0 && effect_index < (int)(sizeof(fxFunction) / sizeof(fxFunction[0]))) {
            task->next_callback = fxFunction[effect_index];
        }
        for (i = 0; i < argument_count; i++) {
            task->arguments[i] = callback_arguments[i];
        }
    }

    if ((callback_arguments[2] & 1) != 0) {
        x1_nmlModelSetActiveFadeIn(callback_arguments[1], callback_arguments[0], command);
    } else {
        x1_nmlModelSetActiveFadeOut(callback_arguments[1], callback_arguments[0], command);
    }
}
