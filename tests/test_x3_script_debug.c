/* The script debugger of Episode III (x3_script_debug.h) on the game's own script machine, without a
 * window and without the game's data. A small image is built in memory: a thread that yields, then calls
 * the native t.add with one argument, drops the result and loops. The checks:
 *   - the breakpoint forms (a native, owner.method, an entry name, @position, imgN@position) and the ones
 *     that are not understood
 *   - a stop before the instruction that matches, inside the pass: the native is not called, the machine is
 *     held, a resume goes on from that thread without hitting the same place again, and it hits again once
 *     the thread has moved
 *   - the same with two threads: the pass goes on from the thread that was stopped, as the machine's ring of the
 *     pass counts it, so no thread runs twice in a frame
 *   - the step of one pass and of instructions, which leave the machine stopped
 *   - the record of native calls with its arguments and result, a waiting native recorded once
 *   - reading the machine: the state, the position text, the call stack, one instruction, one stack word
 *   - the sizes that the debugger assumes of the machine (32 thread records, 128 stack words)
 *   - a guard that fires is counted and reported as a problem, a thread that never yields is reported once
 *   - the flag calls of the loaded scripts
 *   - a main menu, a shop or a movie that a script opens, which runs inside its native call, is no stalled scene,
 *     and a thread that waits beside it meanwhile does not count that time as waiting
 * The machine of Episode III has byte code with big-endian operands, positions in bytes, and an image of tables that
 * the header points at: the builder below writes the same layout (see the image section of the machine's page). */
#include "x3_detectors.h"
#include "x3_script_debug.h"
#include "x3_script_flags.h"
#include "x3_script_hooks.h"
#include "main/sb_vm.h"

#include "zohar/zdbg_content.h"
#include "zohar/zdbg_problems.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The machine (main/sb_vm.c). */
void x3_sbClearVmTables(void);
void x3_sbRunThreads(void);
int x3_sbFindNative(const char *ownerName, const char *methodName);
void x3_sbStartImage(struct SbImageHeader *image);
int x3_sbThreadStart(struct SbImageHeader *image, int entryPc);

#undef printf

static int failures;
static int checks;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        checks++;                                                                                                      \
        if (!(condition)) {                                                                                            \
            failures++;                                                                                                \
            printf("FAIL line %d: %s\n", __LINE__, #condition);                                                        \
        }                                                                                                              \
    } while (0)

#define SUSPENDED_BIT 0x80000000u

static int count_of(const char *id) {
    ZdbgProblemInfo info;
    int i;

    for (i = 0; zdbg_problem_info(i, &info); i++) {
        if (strcmp(info.id, id) == 0)
            return info.count;
    }
    return 0;
}

/* ---- The image ---- */

enum {
    OP_PUSH_S8 = 20,
    OP_PUSH_S16 = 21,
    OP_PUSH_1 = 24,
    OP_PUSH_2 = 25,
    OP_PUSH_GLOBAL8 = 46,
    OP_ADD = 2,
    OP_JUMP = 65,
    OP_CALL_NATIVE8 = 74,
    OP_PUSH_RESULT = 75,
    OP_DROP = 78,
    OP_YIELD = 90
};

/* The places of the tables of the test image, from its first byte. */
#define CODE_TABLE 0x40
#define CODE_STREAM 0x50
#define NAME_TABLE 0xC0
#define IMPORT_SECTION 0xF0
#define STRING_TABLE 0x110
#define GLOBAL_SECTION 0x130
#define CODE_MAX 0x70

static unsigned char sImage[512] __attribute__((aligned(16)));
static unsigned char sImage2[512] __attribute__((aligned(16)));
static int sAddCalls;

static int native_add(SbThread *thread, int *status) {
    (void)thread;
    (void)status;
    sAddCalls++;
    return 42;
}

static int native_wait(SbThread *thread, int *status) {
    (void)thread;
    *status = 1;
    return 0;
}

static SbNativeMethod sMethods[] = {{"add", native_add, 0}, {"wait", native_wait, 0}, {0, 0, 0}};

static void put_words(unsigned char *image, int offset, const int *words, int count) {
    memcpy(image + offset, words, sizeof(int) * (size_t)count);
}

/* Writes an image: its header, a code table over the bytes of code, a name table with the entries main (position 0)
 * and loop (position 1), an import section with the native ids that are given (the image counts as linked), a string
 * table with the text "hi" and a global section of four words. */
static struct SbImageHeader *build_image(unsigned char *image, const unsigned char *code, int code_length, const int *imports,
                                         int import_count) {
    struct SbImageHeader *header = (struct SbImageHeader *)image;
    int code_table[3] = {CODE_STREAM - CODE_TABLE, 0, code_length - 1};
    int name_table[2] = {8, 2};
    int names[4] = {16, 0, 21, 1};
    int import_table[2] = {8, import_count};
    int string_table[2] = {8, 1};
    int string_index[1] = {0};
    int global_section[6] = {8, 4, 11, 22, 33, 44};

    memset(image, 0, 512);
    header->magic = 0x20204253;
    header->flags = (int)SUSPENDED_BIT; /* the linked bit */
    header->codeTableOffset = CODE_TABLE;
    header->globalSection = GLOBAL_SECTION;
    header->stringTable = STRING_TABLE;
    header->name_table = NAME_TABLE;
    header->importSection = IMPORT_SECTION;
    put_words(image, CODE_TABLE, code_table, 3);
    memcpy(image + CODE_STREAM, code, (size_t)code_length);
    put_words(image, NAME_TABLE, name_table, 2);
    put_words(image, NAME_TABLE + 8, names, 4);
    memcpy(image + NAME_TABLE + 8 + 16, "main", 5);
    memcpy(image + NAME_TABLE + 8 + 21, "loop", 5);
    put_words(image, IMPORT_SECTION, import_table, 2);
    put_words(image, IMPORT_SECTION + 8, imports, import_count);
    put_words(image, STRING_TABLE, string_table, 2);
    put_words(image, STRING_TABLE + 8, string_index, 1);
    memcpy(image + STRING_TABLE + 8 + 4, "hi", 3);
    put_words(image, GLOBAL_SECTION, global_section, 6);
    return header;
}

/* 0: yield. 1: push 7. 3: push 1 (the count). 4: call t.add. 6: push the result. 7: drop. 8: jump to 0. */
static struct SbImageHeader *build_loop(int native_id) {
    static const unsigned char code[] = {OP_YIELD,       OP_PUSH_S8, 7,    OP_PUSH_1, OP_CALL_NATIVE8, 0,
                                         OP_PUSH_RESULT, OP_DROP,    OP_JUMP, 0xFF,      0xF8};

    return build_image(sImage, code, (int)sizeof(code), &native_id, 1);
}

static SbThread *thread_at(int index) {
    return &x3_sbThreadTableGet()[index];
}

static SbThread *thread0(void) {
    return thread_at(0);
}

static void start(void) {
    struct SbImageHeader *image;

    x3_sbClearVmTables();
    x3_script_debug_reset();
    zdbg_problems_clear();
    x3_sbNativeOwnerAdd("t", sMethods);
    sAddCalls = 0;
    image = build_loop(x3_sbFindNative("t", "add"));
    x3_sbStartImage(image);
}

static void test_breakpoints(void) {
    SbThread *thread;
    unsigned int hits;

    CHECK(x3_script_debug_set_break("t.add") == 1);
    CHECK(strcmp(x3_script_debug_break(), "t.add") == 0);
    CHECK(x3_script_debug_set_break("add,@4,img1@8,main,t.wait") == 5);
    CHECK(x3_script_debug_set_break("@x") == -1);
    CHECK(x3_script_debug_set_break("imgx@1") == -1);
    CHECK(x3_script_debug_set_break("@-3") == -1);
    CHECK(x3_script_debug_set_break(".x") == -1);
    /* A text that is not understood leaves the list as it was. */
    CHECK(strcmp(x3_script_debug_break(), "add,@4,img1@8,main,t.wait") == 0);
    CHECK(x3_script_debug_set_break("") == 0);
    CHECK(x3_script_debug_break()[0] == 0);

    /* Free running: one native call for each pass after the first. */
    start();
    x3_sbRunThreads();
    CHECK(thread0()->pc == 1 && sAddCalls == 0);
    x3_sbRunThreads();
    CHECK(thread0()->pc == 1 && sAddCalls == 1);
    CHECK(x3_script_native_calls() == 1);

    /* A stop before the native: it is not called, the machine is held. */
    CHECK(x3_script_debug_set_break("t.add") == 1);
    x3_sbRunThreads();
    thread = thread0();
    CHECK(x3_script_debug_stopped() && thread->pc == 4 && sAddCalls == 1);
    CHECK(x3_script_debug_stopped_thread() == thread);
    CHECK(x3_script_debug_hit_count() == 1);
    x3_sbRunThreads();
    x3_sbRunThreads();
    CHECK(thread->pc == 4 && sAddCalls == 1 && x3_script_debug_held_count() == 2);

    /* One instruction, then two: the machine stays stopped in front of the next one. */
    x3_script_debug_step_instructions(1);
    x3_sbRunThreads();
    CHECK(x3_script_debug_stopped() && thread->pc == 6 && sAddCalls == 2);
    CHECK(x3_script_debug_stopped_thread() == thread);
    x3_script_debug_step_instructions(2);
    x3_sbRunThreads();
    CHECK(x3_script_debug_stopped() && thread->pc == 8 && sAddCalls == 2);

    /* One pass: the jump, then the thread yields and the machine stops again. */
    x3_script_debug_step_frame();
    x3_sbRunThreads();
    CHECK(x3_script_debug_stopped() && thread->pc == 1);
    x3_sbRunThreads();
    CHECK(thread->pc == 1);

    /* Resumed: the thread goes to the native and hits again, resumed there it passes the same place once. */
    hits = x3_script_debug_hit_count();
    x3_script_debug_resume();
    CHECK(!x3_script_debug_stopped());
    x3_sbRunThreads();
    CHECK(x3_script_debug_stopped() && thread->pc == 4 && x3_script_debug_hit_count() == hits + 1);
    x3_script_debug_resume();
    x3_sbRunThreads();
    CHECK(!x3_script_debug_stopped() && sAddCalls == 3 && x3_script_debug_hit_count() == hits + 1);
    x3_sbRunThreads();
    CHECK(x3_script_debug_stopped() && x3_script_debug_hit_count() == hits + 2);

    /* A stop by hand takes no thread, and the machine runs on from where it was. */
    x3_script_debug_resume();
    x3_script_debug_set_break("");
    x3_script_debug_pause();
    CHECK(x3_script_debug_stopped() && x3_script_debug_stopped_thread() == 0);
    x3_sbRunThreads();
    CHECK(thread->pc == 4);
    x3_script_debug_resume();
    x3_sbRunThreads();
    CHECK(sAddCalls == 4 && thread->pc == 1);

    /* The entry name and the positions. */
    x3_script_debug_set_break("main");
    x3_sbRunThreads();
    CHECK(x3_script_debug_stopped() && thread->pc == 0);
    x3_script_debug_resume();
    x3_script_debug_set_break("img1@8");
    x3_sbRunThreads();
    x3_sbRunThreads();
    CHECK(x3_script_debug_stopped() && thread->pc == 8);
    x3_script_debug_resume();
    x3_script_debug_set_break("img2@8,@1000");
    x3_sbRunThreads();
    x3_sbRunThreads();
    CHECK(!x3_script_debug_stopped());
    x3_script_debug_set_break("");
}

/* Two threads of the same image: a stop in the second one leaves the first one's turn of the frame as it was, and the
 * pass of the resume starts at the stopped thread, by the ring of the pass (the records that are in use). */
static void test_two_threads(void) {
    SbThread *first, *second;

    start();
    CHECK(x3_sbThreadStart(thread0()->image, 0) == 1);
    first = thread_at(0);
    second = thread_at(1);
    CHECK(x3_script_thread_next(0) == first && x3_script_thread_next(first) == second);
    x3_sbRunThreads();
    CHECK(first->pc == 1 && second->pc == 1);
    x3_script_debug_set_break("t.add");
    x3_sbRunThreads();
    CHECK(x3_script_debug_stopped_thread() == first && first->pc == 4 && second->pc == 1 && sAddCalls == 0);
    x3_script_debug_resume();
    x3_sbRunThreads();
    CHECK(x3_script_debug_stopped_thread() == second && first->pc == 1 && second->pc == 4 && sAddCalls == 1);
    x3_script_debug_resume();
    x3_sbRunThreads();
    /* The second thread went on, and the first did not run again in this pass. */
    CHECK(!x3_script_debug_stopped() && sAddCalls == 2 && first->pc == 1 && second->pc == 1);
    x3_script_debug_set_break("");

    /* A record in front of the stopped thread is freed while the machine is held: the pass still starts at the thread. */
    x3_script_debug_set_break("t.add");
    x3_sbRunThreads();
    CHECK(x3_script_debug_stopped_thread() == first);
    first->image = 0;
    x3_script_debug_resume();
    x3_sbRunThreads();
    CHECK(x3_script_debug_stopped_thread() == second || x3_script_debug_stopped_thread() == 0);
    x3_script_debug_set_break("");
    x3_script_debug_resume();
}

static void test_limits(void) {
    int started = 1, i;

    start();
    for (i = 1; i < 40; i++)
        started += x3_sbThreadStart(thread0()->image, 0);
    CHECK(started == X3_SB_THREAD_COUNT);
    CHECK(thread0()->stackLimit == X3_SB_STACK_WORDS);
}

static void test_trace(void) {
    char line[160];
    unsigned int frame;
    int index, image;
    SbThread *thread;
    int *stack;
    int id;

    start();
    x3_script_trace_enable(1);
    x3_sbRunThreads();
    x3_sbRunThreads();
    CHECK(x3_script_trace_total() == 1);
    CHECK(x3_script_trace_line(0, line, sizeof(line), &frame, &index, &image));
    CHECK(strcmp(line, "t.add(7) = 42") == 0);
    CHECK(index == 0 && image == 1);
    CHECK(!x3_script_trace_line(5, line, sizeof(line), 0, 0, 0));
    x3_script_trace_enable(0);
    x3_sbRunThreads();
    CHECK(x3_script_trace_total() == 1);
    x3_script_trace_clear();
    CHECK(x3_script_trace_total() == 0);

    /* A native that waits is called again each frame: the first call is recorded, the repeats are not, and the call
     * that ends the wait is. */
    thread = thread0();
    stack = thread->stack;
    id = x3_sbFindNative("t", "wait");
    thread->sp = 0;
    stack[thread->sp] = 0x12345;
    thread->tags[thread->sp++] = 1;
    stack[thread->sp] = 1;
    thread->tags[thread->sp++] = 1;
    x3_script_trace_enable(1);
    x3_script_hook_native_begin(thread, id);
    x3_script_hook_native_end(thread, 1, 0);
    x3_script_hook_native_begin(thread, id);
    x3_script_hook_native_end(thread, 1, 0);
    CHECK(x3_script_trace_total() == 1);
    CHECK(x3_script_trace_line(0, line, sizeof(line), 0, 0, 0) && strcmp(line, "t.wait(0x12345) waits") == 0);
    x3_script_hook_native_begin(thread, id);
    x3_script_hook_native_end(thread, 0, 5);
    CHECK(x3_script_trace_total() == 2);
    CHECK(x3_script_trace_line(1, line, sizeof(line), 0, 0, 0) && strcmp(line, "t.wait(0x12345) = 5") == 0);
    CHECK(x3_script_native_calls() == 2 + 2);

    /* Two arguments, a string and a null, one word each. */
    thread->sp = 0;
    stack[0] = 0;
    thread->tags[0] = 2;
    stack[1] = 0;
    thread->tags[1] = 0;
    stack[2] = 2;
    thread->tags[2] = 1;
    thread->sp = 3;
    x3_script_hook_native_begin(thread, id);
    x3_script_hook_native_end(thread, 0, 1);
    CHECK(x3_script_trace_line(2, line, sizeof(line), 0, 0, 0) && strcmp(line, "t.wait(\"hi\", null) = 1") == 0);
    x3_script_trace_enable(0);
}

static void test_reading(void) {
    char text[96], name[32], operands[64];
    const char *owner, *method;
    int positions[8], bases[8];
    SbThread *thread;

    start();
    x3_sbRunThreads();
    x3_sbRunThreads();
    thread = thread0();
    CHECK(x3_script_thread_next(0) == thread && x3_script_thread_next(thread) == 0);
    CHECK(x3_script_thread_valid(thread) && x3_script_thread_index(thread) == 0);
    CHECK(x3_script_image_number(thread->image) == 1 && x3_script_image_by_number(1) == thread->image);
    CHECK(x3_script_code_length(thread->image) == 11);
    CHECK(x3_script_opcode_at(thread, 0) == OP_YIELD && x3_script_opcode_at(thread, 11) == -1);
    x3_script_state_text(thread, text, sizeof(text));
    CHECK(strcmp(text, "running") == 0);
    x3_script_position_text(thread->image, 0, text, sizeof(text));
    CHECK(strcmp(text, "main") == 0);
    x3_script_position_text(thread->image, 4, text, sizeof(text));
    CHECK(strcmp(text, "loop+0x3") == 0);
    CHECK(x3_script_instruction_text(thread, 1, name, sizeof(name), operands, sizeof(operands)) == 2);
    CHECK(strcmp(name, "push8") == 0 && strcmp(operands, "7") == 0);
    CHECK(x3_script_instruction_text(thread, 4, name, sizeof(name), operands, sizeof(operands)) == 2);
    CHECK(strcmp(name, "call_native8") == 0 && strcmp(operands, "t.add") == 0);
    CHECK(x3_script_instruction_text(thread, 8, name, sizeof(name), operands, sizeof(operands)) == 3);
    CHECK(strcmp(name, "jump") == 0 && strstr(operands, "main") != 0);
    CHECK(x3_script_instruction_text(thread, 1000, name, sizeof(name), operands, sizeof(operands)) == 0);
    CHECK(x3_script_frames(thread, positions, bases, 8) == 1 && positions[0] == thread->pc);
    thread->status |= (int)SUSPENDED_BIT;
    x3_script_state_text(thread, text, sizeof(text));
    CHECK(strcmp(text, "suspended") == 0);
    thread->status &= ~(int)SUSPENDED_BIT;
    /* A thread in a waiting native. */
    thread->pc = 4;
    thread->status = 1;
    x3_script_state_text(thread, text, sizeof(text));
    CHECK(strcmp(text, "waiting: t.add") == 0);
    CHECK(x3_script_native_at(thread, 4, &owner, &method) && strcmp(owner, "t") == 0 && strcmp(method, "add") == 0);
    CHECK(!x3_script_native_at(thread, 3, &owner, &method));
    thread->status = 0;

    /* A call frame: its header holds the position it returns to and the caller's frame. */
    thread->sp = 10;
    thread->frame = 6;
    thread->stack[0] = 0;
    thread->stack[3] = 33;
    thread->stack[4] = 3;
    CHECK(x3_script_frames(thread, positions, bases, 8) == 2 && positions[1] == 33 && bases[1] == 3 && bases[0] == 6);

    /* Stack words with their tags. */
    thread->stack[5] = 0;
    thread->tags[5] = 2;
    x3_script_word_text(thread, 5, text, sizeof(text));
    CHECK(strstr(text, "\"hi\"") != 0);
    thread->stack[5] = 1;
    thread->tags[5] = 4;
    x3_script_word_text(thread, 5, text, sizeof(text));
    CHECK(strstr(text, "@loop") != 0);
    thread->stack[5] = 9;
    thread->tags[5] = 1;
    x3_script_word_text(thread, 5, text, sizeof(text));
    CHECK(strcmp(text, "9 (number)") == 0);
}

static void test_faults(void) {
    SbThread *thread;
    unsigned long i;

    start();
    x3_sbRunThreads();
    thread = thread0();
    CHECK(x3_script_fault_count() == 0);
    x3_script_hook_jump_request(thread, 2);
    CHECK(x3_script_fault_count() == 1 && strstr(x3_script_last_fault(), "too few arguments") != 0);
    CHECK(strstr(x3_script_last_fault(), "thread 0") != 0);
    CHECK(count_of("x3.script.guard") == 1);
    x3_script_hook_fatal(thread);
    CHECK(x3_script_fault_count() == 2 && count_of("x3.script.fatal") == 1);

    /* A thread that never yields is reported once, when it passes the limit. */
    for (i = 0; i < X3_SCRIPT_NO_YIELD_STEPS + 10; i++)
        x3_script_hook_step(thread);
    CHECK(count_of("x3.script.no_yield") == 1);

    x3_script_hook_native_missing("zz", "nothing");
    x3_script_hook_native_missing("zz", "nothing");
    CHECK(count_of("x3.missing_native") == 2);
}

/* The flag calls of the loaded scripts: runtime.setFlag(401, 1), runtime.getFlag(0x1003), and two calls whose number
 * is computed (the stack's top is no push, then an argument that is an expression). */
static void test_flag_scan(void) {
    static SbNativeMethod runtime[] = {{"getFlag", native_add, 1}, {"setFlag", native_add, 2}, {0, 0, 0}};
    static const unsigned char code[] = {
        /* 0 */ OP_PUSH_S16, 0x01, 0x91, /* 401 */
        /* 3 */ OP_PUSH_1,
        /* 4 */ OP_PUSH_2,
        /* 5 */ OP_CALL_NATIVE8, 0,
        /* 7 */ OP_PUSH_S16, 0x10, 0x03, /* 0x1003 */
        /* 10 */ OP_PUSH_1,
        /* 11 */ OP_CALL_NATIVE8, 1,
        /* 13 */ OP_DROP,
        /* 14 */ OP_CALL_NATIVE8, 1,
        /* 16 */ OP_PUSH_GLOBAL8, 0,
        /* 18 */ OP_PUSH_1,
        /* 19 */ OP_ADD,
        /* 20 */ OP_PUSH_1,
        /* 21 */ OP_CALL_NATIVE8, 1};
    int ids[2];
    int image, position, bit, count, write;
    char text[128];

    x3_sbClearVmTables();
    x3_script_debug_reset();
    x3_sbNativeOwnerAdd("runtime", runtime);
    ids[0] = x3_sbFindNative("runtime", "setFlag");
    ids[1] = x3_sbFindNative("runtime", "getFlag");
    x3_sbStartImage(build_image(sImage2, code, (int)sizeof(code), ids, 2));
    CHECK(x3_script_flags_scan() == 2);
    CHECK(x3_script_flags_images() == 1 && x3_script_flags_computed() == 2);
    CHECK(x3_script_flags_get(0, &image, &position, &bit, &count, &write) && image == 1 && position == 5 && bit == 401 &&
          count == 1 && write == 1);
    CHECK(x3_script_flags_get(1, &image, &position, &bit, &count, &write) && position == 11 &&
          bit == (X3_SCRIPT_FLAG_SAVE_BYTE | 3) && count == 1 && write == 0);
    CHECK(!x3_script_flags_get(2, &image, &position, &bit, &count, &write));
    CHECK(x3_script_flags_text(401, 1, text, sizeof(text)) == 1 && strstr(text, "writes") != 0);
    CHECK(x3_script_flags_text(0x1003, 1, text, sizeof(text)) == 1 && strstr(text, "reads") != 0);
    CHECK(x3_script_flags_text(500, 4, text, sizeof(text)) == 0);
}

/* ---- A screen that a native runs ---- */

static uint64_t sScreenFrame;
static int sScreenTurns, sScreenStalls, sScreenWaits;

/* One turn of the program: the detectors run on the next logic frame. */
static void screen_turn(void) {
    ZdbgDetectorContext context = {0};

    context.frame = ++sScreenFrame;
    context.deterministic = true;
    zdbg_detectors_run(&context);
}

/* A native that runs a screen of its own: the program's turns go on inside the call for two thousand frames, more
 * than a minute, and no script runs meanwhile. Only its first call runs the screen; the later ones return at once. */
static int native_screen(SbThread *thread, int *status) {
    int turns = sScreenTurns;

    (void)thread;
    (void)status;
    sScreenTurns = 0;
    while (turns-- > 0)
        screen_turn();
    sScreenStalls = count_of("x3.scene.stall");
    sScreenWaits = count_of("x3.script.wait");
    return 1;
}

/* Runs the loop image with the native owner.method until it has been called once. With waiting, the same loop with
 * t.wait starts first in an image of its own, and its thread waits there beside the screen. */
static void run_screen(const char *owner, const char *method, int waiting) {
    static SbNativeMethod mm[] = {
        {"OpenMenu", native_screen, 0}, {"OpenShop", native_screen, 0}, {"ptIn", native_screen, 0}, {0, 0, 0}};
    static SbNativeMethod runtime[] = {{"mpeg2", native_screen, 1}, {0, 0, 0}};

    x3_sbClearVmTables();
    x3_script_debug_reset();
    zdbg_problems_clear();
    x3_detectors_reset();
    x3_sbNativeOwnerAdd("t", sMethods);
    x3_sbNativeOwnerAdd("mm", mm);
    x3_sbNativeOwnerAdd("runtime", runtime);
    if (waiting) {
        build_loop(x3_sbFindNative("t", "wait"));
        memcpy(sImage2, sImage, sizeof(sImage2));
        x3_sbStartImage((struct SbImageHeader *)sImage2);
    }
    x3_sbStartImage(build_loop(x3_sbFindNative(owner, method)));
    sScreenFrame = 0;
    sScreenTurns = 2000;
    sScreenStalls = sScreenWaits = -1;
    x3_sbRunThreads();
    x3_sbRunThreads();
}

/* The machine runs a pass and the detectors a turn, count times. */
static void run_turns(int count) {
    while (count-- > 0) {
        x3_sbRunThreads();
        screen_turn();
    }
}

/* The main menu or a shop that a script opens (mm.OpenMenu, mm.OpenShop) waits for the person inside the native
 * however long it stays open, and a movie (runtime.mpeg2) plays inside it: x3.scene.stall does not count that time.
 * Another native that keeps the call as long is reported. A thread that waits in another native beside the screen
 * cannot go on until the screen's call returns: x3.script.wait does not count that time either, and counts the wait
 * again from there. */
static void test_screens(void) {
    char error[128];

    x3_detectors_register();
    CHECK(zdbg_action_submit("x3.detectors name=all on=0", ZDBG_FROM_COMMAND_LINE, error, sizeof(error)) == Z_OK);
    CHECK(zdbg_action_submit("x3.detectors name=x3.scene.stall on=1", ZDBG_FROM_COMMAND_LINE, error, sizeof(error)) ==
          Z_OK);
    zdbg_actions_run_pending(ZDBG_AT_ANY_FRAME);
    run_screen("mm", "OpenMenu", 0);
    CHECK(sScreenStalls == 0);
    run_screen("mm", "OpenShop", 0);
    CHECK(sScreenStalls == 0);
    run_screen("runtime", "mpeg2", 0);
    CHECK(sScreenStalls == 0);
    run_screen("mm", "ptIn", 0);
    CHECK(sScreenStalls == 1);

    CHECK(zdbg_action_submit("x3.detectors name=all on=0", ZDBG_FROM_COMMAND_LINE, error, sizeof(error)) == Z_OK);
    CHECK(zdbg_action_submit("x3.detectors name=x3.script.wait on=1", ZDBG_FROM_COMMAND_LINE, error, sizeof(error)) ==
          Z_OK);
    zdbg_actions_run_pending(ZDBG_AT_ANY_FRAME);
    run_screen("mm", "OpenShop", 1);
    CHECK(sScreenWaits == 0);
    /* The wait counts from where the screen left it: a minute is 1800 logic frames. */
    run_turns(1700);
    CHECK(count_of("x3.script.wait") == 0);
    run_turns(200);
    CHECK(count_of("x3.script.wait") == 1);
    run_screen("mm", "ptIn", 1);
    CHECK(sScreenWaits == 1);
    zdbg_content_clear();
}

int main(void) {
    zdbg_content_clear();
    start();
    test_breakpoints();
    test_two_threads();
    test_limits();
    test_trace();
    test_reading();
    test_faults();
    test_flag_scan();
    test_screens();
    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
