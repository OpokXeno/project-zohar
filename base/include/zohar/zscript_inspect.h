/* Script inspection: the table of functions through which the debug overlay's script panels read
 * and drive a game's script machine.
 *
 * A game fills one ZscriptInspect with its machine's functions and hands it to
 * zscript_inspect_register from its debug content (ZGameModule.register_debug). The base then
 * adds three developer panels to the debug content registry (zdbg_content.h):
 *
 * - "PREFIX.script_threads": every thread with its kind, class, method, state in words and how
 *   long it has been in that state in game frames, with depth, position and the flag word under a
 *   details switch, and the count of errors with the last one.
 * - "PREFIX.script_debugger": a breakpoint by method name, stop, resume and one frame of the
 *   machine, then the stopped or selected thread's call stack, the disassembly around its
 *   position, its locals and its operand stack.
 * - "PREFIX.script_calls": the native calls the scripts make, recorded only while the panel is
 *   open, with a filter, a pause of the view and the idle calls left out on request.
 *
 * The machine stays the game's: its threads, its bytecode, its breakpoint check and its stop
 * between frames are game code. The base never sees a thread's layout, only an opaque handle.
 *
 * Reading never changes the game. The record of native calls is the one switch the panels turn
 * on by themselves, and only while the calls panel is drawn: a check of the program's turn turns
 * it off again on the first turn the panel was not drawn. All calls are for the main thread,
 * while the game's threads are parked (the overlay draws there). */
#ifndef ZOHAR_ZSCRIPT_INSPECT_H
#define ZOHAR_ZSCRIPT_INSPECT_H

#include "zohar/zbase.h"

ZOHAR_EXTERN_C_BEGIN

/* A thread of the machine, as the game hands it out. It is only compared and handed back. */
typedef const void *ZscriptThread;

/* What a thread does now. */
typedef enum ZscriptThreadState {
    ZSCRIPT_THREAD_RUNNING = 0, /* it runs when the machine next runs */
    ZSCRIPT_THREAD_WAITING = 1, /* it waits for frames, a window, an actor, a signal or another thread */
    ZSCRIPT_THREAD_IDLE = 2,    /* it waits to be started */
    ZSCRIPT_THREAD_DONE = 3,    /* it has finished */
    ZSCRIPT_THREAD_FAULTED = 4  /* a guard of the machine stopped it */
} ZscriptThreadState;

typedef struct ZscriptThreadInfo {
    const char *kind;      /* the kind of thread in words: "system", "character", "?" */
    bool has_object;       /* it belongs to an object of a script class (a system thread does not) */
    bool has_method;       /* a method is known: its innermost one, or the one it will start */
    char object_class[96]; /* the class of its object, "?" when not known */
    char method_class[96]; /* the class that holds the method (another for an inherited one), "?" */
    char method[64];       /* the method's name, "?" */
    ZscriptThreadState state;
    char state_text[64];   /* "running", "sleeping 3/30 frames", "waiting: a window", "idle" */
    int depth;             /* frames on its call stack */
    long position;         /* the innermost frame's position in its code, -1 without a frame */
    unsigned raw_flags;    /* the machine's flag word of the thread, for the details */
    /* "Class.method" of the call the innermost frame made and is still in (a native call it
     * waits in), "" when none. */
    char callee[160];
} ZscriptThreadInfo;

typedef struct ZscriptFrameInfo {
    char method_class[96]; /* "?" when not known */
    char method[64];
    long position;         /* the frame's position in its code */
} ZscriptFrameInfo;

/* One line of a disassembly. */
typedef struct ZscriptLine {
    uint32_t position;  /* of the instruction in its code */
    bool current;       /* the instruction the thread is at */
    char name[32];      /* the instruction's name, "??" for an unknown one */
    char operands[200]; /* its operands as text */
} ZscriptLine;

typedef enum ZscriptSlots {
    ZSCRIPT_LOCALS = 0, /* the innermost frame's local variables, from 0 */
    ZSCRIPT_STACK = 1   /* its operand stack, from the bottom */
} ZscriptSlots;

typedef struct ZscriptInspect {
    /* The game's logic frames per second, for the ages ("4.2 s (126 frames)"). */
    double frames_per_second;

    /* ---- Threads, read without side effects ---- */

    /* The threads in the machine's order, null at the end. */
    ZscriptThread (*first_thread)(void *user);
    ZscriptThread (*next_thread)(void *user, ZscriptThread thread);
    /* Whether the handle is a thread of the machine now (a handle kept from before may not be). */
    bool (*thread_valid)(void *user, ZscriptThread thread);
    /* Fills what a thread is and does. False when it cannot be read. */
    bool (*thread_info)(void *user, ZscriptThread thread, ZscriptThreadInfo *out);
    /* Frame level of the thread's call stack, 0 the outermost and depth - 1 the innermost. */
    bool (*frame_info)(void *user, ZscriptThread thread, int level, ZscriptFrameInfo *out);
    /* The innermost frame's code around its position: at most before instructions in front of
     * the current one and after behind it, into lines (max of them). Returns how many lines it
     * wrote. With none, note says why in a short sentence ("the method has no bytecode"). */
    int (*disassemble)(void *user, ZscriptThread thread, int before, int after, ZscriptLine *lines, int max,
                       char *note, size_t note_size);
    /* How many locals and operand stack slots the innermost frame holds now. False when it has
     * no frame or they cannot be read. */
    bool (*frame_slots)(void *user, ZscriptThread thread, int *locals, int *stack);
    /* One slot as text: its value in the forms the machine knows, and what it refers to. */
    void (*slot_text)(void *user, ZscriptThread thread, ZscriptSlots slots, int index, char *text, size_t size);

    /* ---- Errors ---- */

    /* Error reports of the machine's guards since the start, and the text of the last one ("" or
     * null when none). */
    unsigned (*error_count)(void *user);
    const char *(*last_error)(void *user);

    /* ---- Breakpoint and stop ---- */

    /* The method to stop at: "name" or "Class.name", "" for none. The game decides how a class
     * name matches. */
    void (*set_break)(void *user, const char *name);
    const char *(*break_name)(void *user);
    unsigned (*break_hits)(void *user);
    /* Whether the machine is held: no thread advances, the rest of the game goes on. */
    bool (*stopped)(void *user);
    void (*stop)(void *user);
    void (*resume)(void *user);
    /* While stopped: the machine runs one frame and stops again. */
    void (*step)(void *user);
    /* The thread that met the breakpoint, null after a stop by hand or when it is gone. */
    ZscriptThread (*stopped_thread)(void *user);

    /* ---- Native call record ---- */

    void (*trace_enable)(void *user, bool on);
    /* Calls recorded since the last clear. The game keeps the last trace_kept of them. */
    unsigned (*trace_total)(void *user);
    unsigned trace_kept;
    /* The call with this serial as one line ("Class.method(1, 2)"), false when no longer kept.
     * implemented is false for a call the port does not implement. */
    bool (*trace_line)(void *user, unsigned serial, char *text, size_t size, bool *implemented);
    void (*trace_clear)(void *user);
    /* Null, or a null-terminated list of the calls a waiting script makes every frame
     * ("System.sleep"): the calls panel leaves them out on request. */
    const char *const *idle_calls;

    void *user;
} ZscriptInspect;

/* Adds the three script panels for this machine, with ids "PREFIX.script_threads",
 * "PREFIX.script_debugger" and "PREFIX.script_calls", and the check "PREFIX.script_calls.record"
 * that ends the record of calls when its panel is closed. The table is copied. A game adds the
 * panels to the "scripts" layout itself if it wants them there (zdbg_add_layout). Registering
 * again replaces the table and forgets what the panels saw. */
void zscript_inspect_register(const char *prefix, const ZscriptInspect *table);

ZOHAR_EXTERN_C_END

#endif
