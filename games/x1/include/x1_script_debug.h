/* A debugger for the script machine: reading the thread list and a thread's frames, and a
 * breakpoint that stops the machine's update.
 *
 * The machine runs once per frame from x1_SCRIPT_update. While it is stopped no script thread
 * advances and the rest of the game goes on. A thread that waits is suspended inside a native
 * call, so the machine can be stopped only between frames: a breakpoint names a method, and it
 * is hit when a script thread that is about to run has that method as its innermost one (a
 * thread that starts it, or that resumes inside it). A thread whose state has not changed since
 * the machine was resumed does not hit again. The overlay's script panels, written in the base
 * (zohar/zscript_inspect.h), read and drive the machine through the table that
 * x1_script_debug_register_panels gives them. All calls are for the thread that runs the game. */
#ifndef X1_SCRIPT_DEBUG_H
#define X1_SCRIPT_DEBUG_H

#include "main/jni.h"

#include <stddef.h>

/* ---- Reading the machine, without side effects ---- */

/* The threads in the order of the machine's list. Null for the end. */
JThread *x1_script_debug_first_thread(void);
JThread *x1_script_debug_next_thread(const JThread *thread);
/* True when the thread is in the machine's list (a stale pointer is not). */
int x1_script_debug_thread_valid(const JThread *thread);

/* "CHR", "SCENE" and so on for JThread.kind. */
const char *x1_script_debug_kind_name(int kind);
/* A short state: "running", "waiting: a thread", "sleeping 12/30 frames", "idle", "done" or
 * "faulted". The text is copied into the buffer. */
void x1_script_debug_state_text(const JThread *thread, char *text, size_t size);

/* The method that a thread is in: its innermost bytecode method (the one of the thread's
 * topmost frame), or the method it will start when it has no frame. Null when it has none.
 * frame_index gets the index of the frame, -1 without a frame. */
const JavaMethod *x1_script_debug_current_method(const JThread *thread, int *frame_index);
/* The method of a frame of the thread's stack: frame 0 runs the thread's own method, frame n
 * the method that frame n - 1 called. Null when it is not known. */
const JavaMethod *x1_script_debug_frame_method(const JThread *thread, int frame_index);
/* The name of the class of the object that the thread belongs to, "?" when it has none. */
const char *x1_script_debug_object_class(const JThread *thread);
/* The names of a method's class and of the method, "?" when missing. */
const char *x1_script_debug_class_name(const JavaMethod *method);
const char *x1_script_debug_method_name(const JavaMethod *method);

/* The text of a constant of the method's class, for a listing of its bytecode. */
void x1_script_debug_constant_text(const JavaMethod *method, int index, char *text, size_t size);
/* A line for a slot: its value as an integer and a float, and the class of the object it
 * refers to when its value is a live reference. */
void x1_script_debug_slot_text(const VMSlot *slot, char *text, size_t size);

/* ---- The breakpoint and the stop ---- */

/* The method to break in: "name" or "Class.name" (a class is matched by its whole name, with
 * dots or slashes, or by the last part of it). An empty name clears the breakpoint. */
void x1_script_debug_set_break(const char *name);
const char *x1_script_debug_break(void);

/* True while the machine's update is held. */
int x1_script_debug_stopped(void);
/* Stops the machine at its next update without a breakpoint. */
void x1_script_debug_pause(void);
/* The machine runs again. The threads that match the breakpoint now do not hit it until they
 * move on. */
void x1_script_debug_resume(void);
/* Lets the machine run one update (one frame) and stops it again. Only while stopped. */
void x1_script_debug_step_frame(void);
/* The thread that hit the breakpoint, or null (after a pause, or when it is gone). */
JThread *x1_script_debug_stopped_thread(void);
/* Number of breakpoint hits since the start. */
unsigned int x1_script_debug_hit_count(void);
/* The updates that the machine ran and the ones it was held for. */
unsigned int x1_script_debug_update_count(void);

/* The machine's update asks this before it runs. True: skip the update. */
int x1_script_debug_hold(void);

/* Adds the overlay's script panels (threads, debugger, native calls) with the ids
 * "x1.script_threads", "x1.script_debugger" and "x1.script_calls", fed by this module. */
void x1_script_debug_register_panels(void);

#endif
