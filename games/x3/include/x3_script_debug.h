/* A debugger for the SB script machine of Episode III: the thread list, a breakpoint, a hold of the machine, a
 * record of native calls and the overlay's script panels. The machine's hooks (x3_script_hooks.h) feed it.
 *
 * The machine of Episode III differs from the one of Episode II in what the debugger reads: a code position is a
 * byte offset into the code stream of the image (not a count of halfwords), an instruction is one opcode byte with
 * big-endian operands (99 opcodes), and every stack word has a tag byte (0 null, 1 number, 2 string index, 3 plain
 * operand, 4 entry position, 5 message). A native's arguments are one word each. Two images can be resident at once,
 * the place script and the battle script, and they share one thread table of 32 records.
 *
 * The machine runs once per frame from x3_sbRunThreads and every thread runs, in the order of the
 * thread table, until it yields or waits. While the machine is stopped no thread advances and the
 * rest of the game goes on. A stop happens
 *   - by hand (x3_script_debug_pause): at the start of the next pass;
 *   - at a breakpoint: before the instruction that matches, inside the pass, so the threads that
 *     come after it have not run this frame; the pass goes on from that thread when the machine is
 *     resumed. A thread that is still at the instruction it was stopped at does not hit the same
 *     breakpoint again after the resume.
 * A breakpoint is a list of places, separated by commas:
 *   NAME          a native method of that name (any owner), or the entry called NAME in an image's
 *                 name table (a thread starting there)
 *   OWNER.NAME    a native method of an owner
 *   @POS          the code position POS (bytes from the start of the code stream, decimal or 0x) in
 *                 any image
 *   imgN@POS      the same in the image numbered N (the numbers the panels show, in the order the
 *                 images first started a thread)
 * The overlay's script panels, written in the base (zohar/zscript_inspect.h), read and drive the
 * machine through the table that x3_script_debug_register gives them. All calls are for the thread
 * that runs the game, or for the program's main turn while the game's thread is parked. */
#ifndef X3_SCRIPT_DEBUG_H
#define X3_SCRIPT_DEBUG_H

#include <stddef.h>

struct SbThread;
struct SbImageHeader;

/* The sizes of the machine's tables (SB_THREAD_COUNT and SB_STACK_WORDS of main/sb_vm.c, which keeps them to
 * itself). tests/test_x3_script_debug.c checks them against the machine. */
#define X3_SB_THREAD_COUNT 32
#define X3_SB_STACK_WORDS 0x80

/* ---- Reading the machine, without side effects ---- */

/* The thread records in use, in table order. Null for the end; start with a null argument. */
struct SbThread *x3_script_thread_next(const struct SbThread *after);
/* The index of a record in the thread table, -1 when it is not one. */
int x3_script_thread_index(const struct SbThread *thread);
/* True when the record is in use. */
int x3_script_thread_valid(const struct SbThread *thread);
/* The number the debugger gives an image (1 and up, in the order they first started a thread), 0 for
 * none. */
int x3_script_image_number(const struct SbImageHeader *image);
/* The image with that number, null when there is none. */
struct SbImageHeader *x3_script_image_by_number(int number);
/* The opcode at a code position of the thread's image, -1 past the code (the highest position a thread may
 * reach is the third word of the image's code table, and it counts as code). */
int x3_script_opcode_at(const struct SbThread *thread, int position);
/* The name of the nearest entry of the image's name table at or before the position, with the
 * distance: "main", "main+0x14"; "entry 0x40" for an image whose names start later. */
void x3_script_position_text(const struct SbImageHeader *image, int position, char *text, size_t size);
/* The owner and method name of the native that the instruction at the position calls; 0 when it is not a
 * native call. */
int x3_script_native_at(const struct SbThread *thread, int position, const char **owner, const char **method);
/* The same for an image, with no thread (the scans of x3_script_flags.h). */
int x3_script_image_native_at(const struct SbImageHeader *image, int position, const char **owner, const char **method);
/* The owner and method name of the native the thread is calling now, whose call has not returned yet (a native that
 * runs a screen of its own, such as mm.OpenShop, returns only when the screen closes); 0 when it is calling none. */
int x3_script_native_running(const struct SbThread *thread, const char **owner, const char **method);
/* A short state: "running", "waiting: owner.method", "sleeping 12 frames" or "suspended". */
void x3_script_state_text(const struct SbThread *thread, char *text, size_t size);
/* The first byte of an image's code stream, null for an image with no code. */
const unsigned char *x3_script_code_base(const struct SbImageHeader *image);
/* The number of code bytes of an image (the highest reachable position plus one), 0 for an image with no code. */
int x3_script_code_length(const struct SbImageHeader *image);
/* The text of one stack word of a thread with its tag: "12 (number)", "\"text\" (string 3)", "@main (entry 0x40)". */
void x3_script_word_text(const struct SbThread *thread, int index, char *text, size_t size);
/* The call stack of a thread, the innermost first: the code positions (the innermost frame's is the
 * thread's pc, the others the position the frame returns to) and the stack index of each frame's
 * locals. Returns how many frames were written (at most max). */
int x3_script_frames(const struct SbThread *thread, int *positions, int *bases, int max);
/* The text of one instruction: its name and operands, from the code position. Returns its length in
 * bytes, 0 past the code. */
int x3_script_instruction_text(const struct SbThread *thread, int position, char *name, size_t name_size,
                               char *operands, size_t operands_size);

/* ---- The breakpoint and the stop ---- */

/* Sets the breakpoint list (the forms above). An empty text clears it. Returns the number of places
 * set, -1 when the text is not understood (the old list stays). */
int x3_script_debug_set_break(const char *text);
const char *x3_script_debug_break(void);
int x3_script_debug_stopped(void);
/* Stops the machine at the start of its next pass. */
void x3_script_debug_pause(void);
/* The machine runs again. */
void x3_script_debug_resume(void);
/* While stopped: runs one pass (frame) of the machine and stops again. */
void x3_script_debug_step_frame(void);
/* While stopped: runs count instructions and stops again before the next one. Whichever thread the
 * pass is in runs them: the stopped thread first. */
void x3_script_debug_step_instructions(int count);
/* The thread the machine is stopped in front of, null after a stop by hand. */
struct SbThread *x3_script_debug_stopped_thread(void);
unsigned int x3_script_debug_hit_count(void);
/* The passes of the machine that ran and the ones that were held. */
unsigned int x3_script_debug_pass_count(void);
unsigned int x3_script_debug_held_count(void);
/* Native calls made since the start; a native that waits is counted once, not for each frame it is called again. */
unsigned long x3_script_native_calls(void);
/* Instructions run since the start (for tests and the run report). */
unsigned long x3_script_steps(void);

/* ---- The record of native calls ---- */

#define X3_SCRIPT_TRACE_SIZE 1024
void x3_script_trace_enable(int enabled);
int x3_script_trace_enabled(void);
void x3_script_trace_clear(void);
unsigned int x3_script_trace_total(void);
/* The call with this serial as a line "owner.method(1, 2) = 0" or "owner.method(1) waits"; the
 * frame, the thread's table index and the image number go in the arguments when not null. False when
 * no longer kept. */
int x3_script_trace_line(unsigned int serial, char *text, size_t size, unsigned int *frame, int *thread, int *image);

/* ---- Faults ---- */

/* Guards that fired (a jump request, a stop of the machine) since the start, and the text of the
 * last. */
unsigned int x3_script_fault_count(void);
const char *x3_script_last_fault(void);

/* ---- Registration ---- */

/* Adds the overlay's script panels (threads, debugger, native calls: "x3.script_threads",
 * "x3.script_debugger" and "x3.script_calls"), the memory panel ("x3.script_memory") and the
 * actions (x3.script_break, x3.script_stop, x3.script_resume, x3.script_step, x3.script_trace,
 * x3.script_dump, and x3.script_flags of x3_script_flags.h). */
void x3_script_debug_register(void);
/* Forgets the numbers of the images and the record (a test, a new session). */
void x3_script_debug_reset(void);

#endif
