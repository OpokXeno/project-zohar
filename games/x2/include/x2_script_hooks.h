/* The script machine's debug hooks: single calls that the SB machine (ov01/sb_vm.c) makes where
 * the debugger and the detectors need to look or to hold, and the accessors they read the machine
 * with. The functions are the port's (port/x2_script_debug.c, port/x2_detector_hooks.c); the
 * machine itself keeps no state for them.
 *
 * The machine runs once per frame from x2_sbRunAll: every thread runs, in the order of the thread
 * table, until it yields, waits in a native or waits for frames. The debugger holds the machine in
 * two places:
 *   - between frames: the pass of x2_sbRunAll does not start while the machine is stopped, and the
 *     rest of the game goes on;
 *   - before an instruction: a breakpoint (a place in an image, an entry name or a native) or a
 *     step of one instruction stops the pass inside the thread that is about to run it. The
 *     pass goes on from that thread when the machine is resumed, so no thread runs twice in a
 *     frame because of a stop.
 * All hooks are for the thread that runs the game. */
#ifndef X2_SCRIPT_HOOKS_H
#define X2_SCRIPT_HOOKS_H

struct SbThread;
struct SbImageHeader;

/* ---- Hooks, called by ov01/sb_vm.c ---- */

/* The start of x2_sbRunAll. Returns the index of the first thread record to run (0, or the thread
 * that a stop inside a pass left), or -1 while the machine is held. */
int x2_script_hook_pass(void);
/* Before the instruction at the thread's pc runs, after its pending slot jump. Returns nonzero to
 * stop the pass here: the machine is held with this instruction not yet run. */
int x2_script_hook_step(struct SbThread *thread);
/* Around a native call of an instruction (id is the native id of the instruction): begin before the
 * call, with the arguments still on the stack, end after it with the status the native gave
 * (1 keeps the thread waiting and the instruction repeats) and the result. */
void x2_script_hook_native_begin(struct SbThread *thread, int id);
void x2_script_hook_native_end(struct SbThread *thread, int status, int result);
/* A thread record was filled (index is its place in the table), and is about to be freed. */
void x2_script_hook_thread_start(struct SbThread *thread, int index);
void x2_script_hook_thread_end(struct SbThread *thread);
/* A native or an operation asked for a jump to a slot of the thread (key 1: a division by zero,
 * key 2: too few arguments). */
void x2_script_hook_jump_request(struct SbThread *thread, int key);
/* The machine met a state it cannot go on from (a stack over or underflow, a pc past the code, a
 * jump with no slot); it stops for good right after this call. */
void x2_script_hook_fatal(struct SbThread *thread);
/* An import of an image names a native that no owner table has. */
void x2_script_hook_native_missing(const char *owner, const char *method);

/* ---- Reading the machine (ov01/sb_vm.c) ---- */

struct SbThread *x2_sbThreadTableGet(void);
/* The owner and the method name of a native id; 0 when the id names none. */
int x2_sbNativeName(int id, const char **owner, const char **method);

#endif
