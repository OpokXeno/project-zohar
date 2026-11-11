#include "common.h"
#include "shared.h"
#include "disp_on.h"
#include "main/disp_on.h"
#include "main/map_1.h"
#include "main/res_get_path.h"
#include "main/xgl_thread.h"

const char x1_event_suffix[];

extern int x1_SCRIPT_load(const char *path);
extern int x1_SCRIPT_exec(void);
extern void x1_ACT_init(void);
extern void x1_CallMethod(const char *method_name);

const char x1_event_suffix[8] = ".evt";

/* The tasks of this file live in the scheduler's 0x80-byte slots (main/xgl_task.c). */
_Static_assert(sizeof(DispSwitchTask) <= 0x80, "a display task fits a task slot");
_Static_assert(sizeof(MapLoadTask) <= 0x80, "a map load task fits a task slot");
_Static_assert(sizeof(EventTimerWork) <= 0x80, "an event timer task fits a task slot");

/* Counts down a display on/off request; then sets or clears the display flag (bit 1) and removes itself. */
static int disptest(XglTaskPrefix *task) {
    DispSwitchTask *display_task = (DispSwitchTask *)task;
    GameLoopState *state = display_task->header.state;

    if ((state->flags & 0x100u) == 0u)
        return x1_xglTaskRemove(task);

    display_task->delay -= 1;
    if (display_task->delay < 0) {
        if (display_task->request != DISP_REQUEST_ON) {
            if (display_task->request == DISP_REQUEST_OFF)
                state->flags &= ~2u;
        } else {
            state->flags |= 2u;
        }
        return x1_xglTaskRemove(task);
    }
    return 0;
}

/* Queues a task that sets the display flag after `countdown` ticks. */
void x1_DISP_on(int countdown) {
    XglTaskScheduler *scheduler = x1_GameLoopState.scheduler;
    DispSwitchTask *task =
        (DispSwitchTask *)x1_xglTaskEntryNext(scheduler, disptest, scheduler != 0 ? scheduler->active_tail : 0);
    if (task != 0) {
        task->header.state = &x1_GameLoopState;
        task->header.flags = 0;
        task->header.next_callback = 0;
    } else {
        return;
    }
    task->delay = countdown;
    task->request = DISP_REQUEST_ON;
}

/* Queues a task that clears the display flag after `countdown` ticks. */
void x1_DISP_off(int countdown) {
    XglTaskScheduler *scheduler = x1_GameLoopState.scheduler;
    DispSwitchTask *task =
        (DispSwitchTask *)x1_xglTaskEntryNext(scheduler, disptest, scheduler != 0 ? scheduler->active_tail : 0);
    if (task != 0) {
        task->header.state = &x1_GameLoopState;
        task->header.flags = 0;
        task->header.next_callback = 0;
    } else {
        return;
    }
    task->delay = countdown;
    task->request = DISP_REQUEST_OFF;
}

/* Map-load task: performs the requested load (map, map with event script, or script only) once, then removes itself. */
static int loader(XglTaskPrefix *prefix) {
    /* The task slot passes the task prefix, and the scheduler ignores the result. */
    MapLoadTask *task = (MapLoadTask *)prefix;
    char path[256];
    unsigned int runtime_flags = task->header.state->flags;

    if ((runtime_flags & 0x200u) == 0u) {
        x1_xglTaskRemove(&task->header.entry);
        return 0;
    }
    if ((runtime_flags & 0x400u) != 0u)
        return 0;
    if ((task->header.flags & 1u) != 0)
        return 0;

    task->header.flags |= 1u;
    if (task->request != MAP_LOAD_SCRIPT_ONLY) {
        if (task->request < MAP_LOAD_MAP_AND_EVENT) {
            if (task->request != MAP_LOAD_MAP_ONLY)
                return 0;
        } else if (task->request != MAP_LOAD_MAP_AND_EVENT) {
            return 0;
        }
        if (task->request != MAP_LOAD_MAP_ONLY) {
            x1_xglSleep();
            x1_MapChange(task->map_id);
            x1_GameLoopState.entrance = (short)task->event_index;
            strcpy(path, x1_MapGetName(task->map_id));
            strcat(path, x1_event_suffix);
            x1_SCRIPT_load(path);
            x1_SCRIPT_exec();
        } else {
            x1_xglSleep();
            x1_MapChange(task->map_id);
        }
        x1_xglTaskRemove(&task->header.entry);
    } else {
        strcpy(path, x1_MapGetName(task->map_id));
        strcat(path, x1_event_suffix);
        x1_SCRIPT_load(path);
        x1_SCRIPT_exec();
        x1_xglTaskRemove(&task->header.entry);
    }
    return 0;
}

/* Queues a load of map `map_id` together with its event script. */
void x1_LoadMap(int map_id) {
    XglTaskScheduler *scheduler;
    MapLoadTask *task;

    x1_GameResourceReset(0);
    x1_ACT_init();
    scheduler = x1_GameLoopState.scheduler;
    task = (MapLoadTask *)x1_xglTaskEntryNext(scheduler, loader,
                                           scheduler != 0 ? scheduler->active_tail : 0);
    if (task != 0) {
        task->header.state = &x1_GameLoopState;
        task->header.flags = 0;
        task->header.next_callback = 0;
    } else {
        return;
    }
    task->request = MAP_LOAD_MAP_AND_EVENT;
    task->map_id = map_id;
    task->event_index = -1;
}

/* Queues a load of map `map_id` with its event script, starting at `event_index`. */
void x1_LoadMap2(int map_id, int event_index) {
    XglTaskScheduler *scheduler;
    MapLoadTask *task;

    x1_GameResourceReset(0);
    x1_ACT_init();
    scheduler = x1_GameLoopState.scheduler;
    task = (MapLoadTask *)x1_xglTaskEntryNext(scheduler, loader,
                                           scheduler != 0 ? scheduler->active_tail : 0);
    if (task != 0) {
        task->header.state = &x1_GameLoopState;
        task->header.flags = 0;
        task->header.next_callback = 0;
    } else {
        return;
    }
    task->event_index = event_index;
    task->map_id = map_id;
    task->request = MAP_LOAD_MAP_AND_EVENT;
}

/* Queues a load of map `map_id` without its event script. */
void x1_LoadMapOnly(int map_id) {
    XglTaskScheduler *scheduler;
    MapLoadTask *task;

    scheduler = x1_GameLoopState.scheduler;
    task = (MapLoadTask *)x1_xglTaskEntryNext(scheduler, loader,
                                           scheduler != 0 ? scheduler->active_tail : 0);
    if (task != 0) {
        task->header.state = &x1_GameLoopState;
        task->header.flags = 0;
        task->header.next_callback = 0;
    } else {
        return;
    }
    task->map_id = map_id;
    task->request = MAP_LOAD_MAP_ONLY;
}

/*
 * Counts down an event timer and calls its method when the countdown reaches zero.
 * The countdown pauses while runtime flag bit 0 is set; the task removes itself
 * when flags 0x80000030 are set.
 */
int x1_EventTimerTask(XglTaskPrefix *task) {
    EventTimerWork *timer_task = (EventTimerWork *)task;
    unsigned int runtime_flags = x1_GameLoopState.flags;

    if ((runtime_flags & 1u) == 0u) {
        if ((runtime_flags & 0x80000030u) != 0u)
            return x1_xglTaskRemove(task);

        timer_task->countdown -= 1;
        if (timer_task->countdown == 0) {
            x1_CallMethod(timer_task->method_reference);
            x1_xglTaskRemove(task);
        }
    }
    return 0;
}

/* Queues an event timer task that calls `method_reference` after `countdown` ticks. */
void x1_setEventTimerTaskEntry(const char *method_reference, int countdown) {
    XglTaskScheduler *scheduler = x1_GameLoopState.scheduler;
    EventTimerWork *task =
        (EventTimerWork *)x1_xglTaskEntryNext(scheduler, x1_EventTimerTask, scheduler != 0 ? scheduler->active_tail : 0);
    if (task != 0) {
        task->header.state = &x1_GameLoopState;
        task->header.flags = 0;
        task->header.next_callback = 0;
    } else {
        return;
    }
    task->countdown = countdown;
    task->method_reference = method_reference;
}
