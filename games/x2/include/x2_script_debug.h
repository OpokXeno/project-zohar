/* A debugger for the SB script machine: the thread list, a breakpoint, a hold of the machine, a record
 * of native calls and the overlay's script panels. The machine's hooks (x2_script_hooks.h) feed it.
 *
 * The machine runs once per frame from x2_sbRunAll and every thread runs, in the order of the
 * thread table, until it yields or waits. While the machine is stopped no thread advances and the
 * rest of the game goes on. A stop happens
 *   - by hand (x2_script_debug_pause): at the start of the next pass;
 *   - at a breakpoint: before the instruction that matches, inside the pass, so the threads that
 *     come after it have not run this frame; the pass goes on from that thread when the machine is
 *     resumed. A thread that is still at the instruction it was stopped at does not hit the same
 *     breakpoint again after the resume.
 * A breakpoint is a list of places, separated by commas:
 *   NAME          a native method of that name (any owner), or the entry called NAME in an image's
 *                 name table (a thread starting there)
 *   OWNER.NAME    a native method of an owner
 *   @POS          the code position POS (halfwords from the start of the code, decimal or 0x) in
 *                 any image
 *   imgN@POS      the same in the image numbered N (the numbers the panels show, in the order the
 *                 images first started a thread)
 * The overlay's script panels, written in the base (zohar/zscript_inspect.h), read and drive the
 * machine through the table that x2_script_debug_register gives them. All calls are for the thread
 * that runs the game, or for the program's main turn while the game's thread is parked. */
#ifndef X2_SCRIPT_DEBUG_H
#define X2_SCRIPT_DEBUG_H

#include <stddef.h>

struct SbThread;
struct SbImageHeader;

/* ---- Reading the machine, without side effects ---- */

/* The thread records in use, in table order. Null for the end; start with a null argument. */
struct SbThread *x2_script_thread_next(const struct SbThread *after);
/* The index of a record in the thread table, -1 when it is not one. */
int x2_script_thread_index(const struct SbThread *thread);
/* True when the record is in use. */
int x2_script_thread_valid(const struct SbThread *thread);
/* The number the debugger gives an image (1 and up, in the order they first started a thread), 0 for
 * none. */
int x2_script_image_number(const struct SbImageHeader *image);
/* The image with that number, null when there is none. */
struct SbImageHeader *x2_script_image_by_number(int number);
/* The opcode at a code position of the thread's image, -1 past the code. */
int x2_script_opcode_at(const struct SbThread *thread, int position);
/* The name of the nearest entry of the image's name table at or before the position, with the
 * distance: "main", "main+0x14"; "entry 0x40" for an image whose names start later. */
void x2_script_position_text(const struct SbImageHeader *image, int position, char *text, size_t size);
/* The owner and method name of the native that the instruction at the position calls; 0 when it is not a
 * native call. */
int x2_script_native_at(const struct SbThread *thread, int position, const char **owner, const char **method);
/* The owner and method name of the native the thread is calling now, whose call has not returned yet (a native that
 * runs a screen of its own, such as runtime.mpeg2, returns only when the screen ends); 0 when it is calling none. */
int x2_script_native_running(const struct SbThread *thread, const char **owner, const char **method);
/* A short state: "running", "waiting: owner.method", "sleeping 12 frames" or "suspended". */
void x2_script_state_text(const struct SbThread *thread, char *text, size_t size);
/* The call stack of a thread, the innermost first: the code positions (the innermost frame's is the
 * thread's pc, the others the position the frame returns to) and the stack index of each frame's
 * locals. Returns how many frames were written (at most max). */
int x2_script_frames(const struct SbThread *thread, int *positions, int *bases, int max);
/* The text of one instruction: its name and operands, from the code position. Returns its length in
 * halfwords, 0 past the code. */
int x2_script_instruction_text(const struct SbThread *thread, int position, char *name, size_t name_size,
                               char *operands, size_t operands_size);

/* ---- The breakpoint and the stop ---- */

/* Sets the breakpoint list (the forms above). An empty text clears it. Returns the number of places
 * set, -1 when the text is not understood (the old list stays). */
int x2_script_debug_set_break(const char *text);
const char *x2_script_debug_break(void);
int x2_script_debug_stopped(void);
/* Stops the machine at the start of its next pass. */
void x2_script_debug_pause(void);
/* The machine runs again. */
void x2_script_debug_resume(void);
/* While stopped: runs one pass (frame) of the machine and stops again. */
void x2_script_debug_step_frame(void);
/* While stopped: runs count instructions and stops again before the next one. Whichever thread the
 * pass is in runs them: the stopped thread first. */
void x2_script_debug_step_instructions(int count);
/* The thread the machine is stopped in front of, null after a stop by hand. */
struct SbThread *x2_script_debug_stopped_thread(void);
unsigned int x2_script_debug_hit_count(void);
/* The passes of the machine that ran and the ones that were held. */
unsigned int x2_script_debug_pass_count(void);
unsigned int x2_script_debug_held_count(void);
/* Native calls made since the start; a native that waits is counted once, not for each frame it is called again. */
unsigned long x2_script_native_calls(void);
/* Instructions run since the start (for tests and the run report). */
unsigned long x2_script_steps(void);

/* ---- The record of native calls ---- */

#define X2_SCRIPT_TRACE_SIZE 1024
void x2_script_trace_enable(int enabled);
int x2_script_trace_enabled(void);
void x2_script_trace_clear(void);
unsigned int x2_script_trace_total(void);
/* The call with this serial as a line "owner.method(1, 2) = 0" or "owner.method(1) waits"; the
 * frame, the thread's table index and the image number go in the arguments when not null. False when
 * no longer kept. */
int x2_script_trace_line(unsigned int serial, char *text, size_t size, unsigned int *frame, int *thread, int *image);

/* ---- Faults ---- */

/* Guards that fired (a jump request, a stop of the machine) since the start, and the text of the
 * last. */
unsigned int x2_script_fault_count(void);
const char *x2_script_last_fault(void);

/* ---- Registration ---- */

/* Adds the overlay's script panels (threads, debugger, native calls: "x2.script_threads",
 * "x2.script_debugger" and "x2.script_calls"), the memory panel ("x2.script_memory") and the
 * actions (x2.script_break, x2.script_stop, x2.script_resume, x2.script_step, x2.script_trace,
 * x2.script_dump, and x2.script_flags of x2_script_flags.h). */
void x2_script_debug_register(void);
/* Forgets the numbers of the images and the record (a test, a new session). */
void x2_script_debug_reset(void);

#endif
