/* The script debugger of Episode II (x2_script_debug.h) on the game's own script machine, without a
 * window and without the game's data. A small image is built in memory: a thread that yields, then calls
 * the native t.add with one argument, drops the result and loops. The checks:
 *   - the breakpoint forms (a native, owner.method, an entry name, @position, imgN@position) and the ones
 *     that are not understood
 *   - a stop before the instruction that matches, inside the pass: the native is not called, the machine is
 *     held, a resume goes on from that thread without hitting the same place again, and it hits again once
 *     the thread has moved
 *   - the step of one pass and of instructions, which leave the machine stopped
 *   - the record of native calls with its arguments and result, a waiting native recorded once
 *   - reading the machine: the state, the position text, the call stack, one instruction
 *   - a guard that fires is counted and reported as a problem; a thread that never yields is reported once
 * The detectors' steps are tested in test_x2_detectors.c. */
#include "x2_detectors.h"
#include "x2_script_debug.h"
#include "x2_script_flags.h"
#include "x2_script_hooks.h"
#include "ov01/sb_vm.h"

#include "zohar/zdbg_content.h"
#include "zohar/zdbg_problems.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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
    OP_PUSH = 3,
    OP_JUMP = 14,
    OP_CALL_NATIVE = 21,
    OP_DROP = 25,
    OP_YIELD = 29
};

#define CODE_HALFWORDS 17
static unsigned char sImage[512] __attribute__((aligned(16)));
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

static SbNativeMethod sMethods[] = {{"add", native_add}, {"wait", native_wait}, {0, 0}};

static void put16(int halfword, int value) {
    unsigned short v = (unsigned short)value;

    memcpy(sImage + 0x40 + halfword * 2, &v, 2);
}

static void put32(int halfword, int value) {
    memcpy(sImage + 0x40 + halfword * 2, &value, 4);
}

/* 0: yield; 1: push 7; 4: push 0 (the tag); 7: push 1 (the count); 10: call t.add; 13: drop; 14: jump 0. */
static struct SbImageHeader *build_image(int native_id) {
    struct SbImageHeader header;
    SbNameEntry names[2] = {{16, 0}, {21, 1}};

    memset(sImage, 0, sizeof(sImage));
    header.magic = 0x20204253;
    header.flags = 0;
    header.entry = 0;
    header.name_count = 2;
    header.import_count = 0;
    header.code_offset = 0x40;
    header.global_offset = 0x70;
    header.keys = 0;
    header.name_offset = 0x80;
    header.import_offset = 0xB0;
    memcpy(sImage, &header, sizeof(header));
    put16(0, OP_YIELD);
    put16(1, OP_PUSH);
    put32(2, 7);
    put16(4, OP_PUSH);
    put32(5, 0);
    put16(7, OP_PUSH);
    put32(8, 1);
    put16(10, OP_CALL_NATIVE);
    put32(11, native_id);
    put16(13, OP_DROP);
    put16(14, OP_JUMP);
    put32(15, 0);
    memcpy(sImage + 0x80, names, sizeof(names));
    memcpy(sImage + 0x80 + 16, "main", 5);
    memcpy(sImage + 0x80 + 21, "loop", 5);
    return (struct SbImageHeader *)sImage;
}

static SbThread *thread0(void) {
    return &x2_sbThreadTableGet()[0];
}

static void start(void) {
    struct SbImageHeader *image;

    x2_sbInit();
    x2_script_debug_reset();
    zdbg_problems_clear();
    x2_sbNativeOwnerAdd("t", sMethods);
    sAddCalls = 0;
    image = build_image(x2_sbFindNative("t", "add"));
    x2_sbStartImage(image);
}

static void test_breakpoints(void) {
    SbThread *thread;
    unsigned int hits;

    CHECK(x2_script_debug_set_break("t.add") == 1);
    CHECK(strcmp(x2_script_debug_break(), "t.add") == 0);
    CHECK(x2_script_debug_set_break("add,@10,img1@13,main,t.wait") == 5);
    CHECK(x2_script_debug_set_break("@x") == -1);
    CHECK(x2_script_debug_set_break("imgx@1") == -1);
    CHECK(x2_script_debug_set_break("@-3") == -1);
    CHECK(x2_script_debug_set_break(".x") == -1);
    /* A text that is not understood leaves the list as it was. */
    CHECK(strcmp(x2_script_debug_break(), "add,@10,img1@13,main,t.wait") == 0);
    CHECK(x2_script_debug_set_break("") == 0);
    CHECK(x2_script_debug_break()[0] == 0);

    /* Free running: one native call for each pass after the first. */
    start();
    x2_sbRunAll();
    CHECK(thread0()->pc == 1 && sAddCalls == 0);
    x2_sbRunAll();
    CHECK(thread0()->pc == 1 && sAddCalls == 1);
    CHECK(x2_script_native_calls() == 1);

    /* A stop before the native: it is not called, the machine is held. */
    CHECK(x2_script_debug_set_break("t.add") == 1);
    x2_sbRunAll();
    thread = thread0();
    CHECK(x2_script_debug_stopped() && thread->pc == 10 && sAddCalls == 1);
    CHECK(x2_script_debug_stopped_thread() == thread);
    CHECK(x2_script_debug_hit_count() == 1);
    x2_sbRunAll();
    x2_sbRunAll();
    CHECK(thread->pc == 10 && sAddCalls == 1 && x2_script_debug_held_count() == 2);

    /* One instruction, then two: the machine stays stopped in front of the next one. */
    x2_script_debug_step_instructions(1);
    x2_sbRunAll();
    CHECK(x2_script_debug_stopped() && thread->pc == 13 && sAddCalls == 2);
    CHECK(x2_script_debug_stopped_thread() == thread);
    x2_script_debug_step_instructions(2);
    x2_sbRunAll();
    CHECK(x2_script_debug_stopped() && thread->pc == 0 && sAddCalls == 2);
    /* A step that is not stopped does nothing. */

    /* One pass: the thread yields and the machine stops again with no thread to show. */
    x2_script_debug_step_frame();
    x2_sbRunAll();
    CHECK(x2_script_debug_stopped() && thread->pc == 1);
    x2_sbRunAll();
    CHECK(thread->pc == 1);

    /* Resumed: the thread goes to the native and hits again; resumed there, it passes the same place once. */
    hits = x2_script_debug_hit_count();
    x2_script_debug_resume();
    CHECK(!x2_script_debug_stopped());
    x2_sbRunAll();
    CHECK(x2_script_debug_stopped() && thread->pc == 10 && x2_script_debug_hit_count() == hits + 1);
    x2_script_debug_resume();
    x2_sbRunAll();
    CHECK(!x2_script_debug_stopped() && sAddCalls == 3 && x2_script_debug_hit_count() == hits + 1);
    x2_sbRunAll();
    CHECK(x2_script_debug_stopped() && x2_script_debug_hit_count() == hits + 2);

    /* A stop by hand takes no thread, and the machine runs on from where it was. */
    x2_script_debug_resume();
    x2_script_debug_set_break("");
    x2_script_debug_pause();
    CHECK(x2_script_debug_stopped() && x2_script_debug_stopped_thread() == 0);
    x2_sbRunAll();
    CHECK(thread->pc == 10);
    x2_script_debug_resume();
    x2_sbRunAll();
    CHECK(sAddCalls == 4 && thread->pc == 1);

    /* The entry name and the positions. */
    x2_script_debug_set_break("main");
    x2_sbRunAll();
    CHECK(x2_script_debug_stopped() && thread->pc == 0);
    x2_script_debug_resume();
    x2_script_debug_set_break("img1@13");
    x2_sbRunAll();
    x2_sbRunAll();
    CHECK(x2_script_debug_stopped() && thread->pc == 13);
    x2_script_debug_resume();
    x2_script_debug_set_break("img2@13,@1000");
    x2_sbRunAll();
    x2_sbRunAll();
    CHECK(!x2_script_debug_stopped());
    x2_script_debug_set_break("");
}

static void test_trace(void) {
    char line[160];
    unsigned int frame;
    int index, image;
    SbThread *thread;
    int *stack;
    int id;

    start();
    x2_script_trace_enable(1);
    x2_sbRunAll();
    x2_sbRunAll();
    CHECK(x2_script_trace_total() == 1);
    CHECK(x2_script_trace_line(0, line, sizeof(line), &frame, &index, &image));
    CHECK(strcmp(line, "t.add(7) = 42") == 0);
    CHECK(index == 0 && image == 1);
    CHECK(!x2_script_trace_line(5, line, sizeof(line), 0, 0, 0));
    x2_script_trace_enable(0);
    x2_sbRunAll();
    CHECK(x2_script_trace_total() == 1);
    x2_script_trace_clear();
    CHECK(x2_script_trace_total() == 0);

    /* A native that waits is called again each frame: the first call is recorded, the repeats are not, and the call
     * that ends the wait is. */
    thread = thread0();
    stack = thread->stack;
    id = x2_sbFindNative("t", "wait");
    thread->sp = 0;
    stack[thread->sp++] = 0x12345;
    stack[thread->sp++] = 0;
    stack[thread->sp++] = 1;
    x2_script_trace_enable(1);
    x2_script_hook_native_begin(thread, id);
    x2_script_hook_native_end(thread, 1, 0);
    x2_script_hook_native_begin(thread, id);
    x2_script_hook_native_end(thread, 1, 0);
    CHECK(x2_script_trace_total() == 1);
    CHECK(x2_script_trace_line(0, line, sizeof(line), 0, 0, 0) && strcmp(line, "t.wait(0x12345) waits") == 0);
    x2_script_hook_native_begin(thread, id);
    x2_script_hook_native_end(thread, 0, 5);
    CHECK(x2_script_trace_total() == 2);
    CHECK(x2_script_trace_line(1, line, sizeof(line), 0, 0, 0) && strcmp(line, "t.wait(0x12345) = 5") == 0);
    CHECK(x2_script_native_calls() == 2 + 2);
    x2_script_trace_enable(0);
}

static void test_reading(void) {
    char text[96], name[32], operands[64];
    int positions[8], bases[8];
    SbThread *thread;

    start();
    x2_sbRunAll();
    x2_sbRunAll();
    thread = thread0();
    CHECK(x2_script_thread_next(0) == thread && x2_script_thread_next(thread) == 0);
    CHECK(x2_script_thread_valid(thread) && x2_script_thread_index(thread) == 0);
    CHECK(x2_script_image_number(thread->image) == 1 && x2_script_image_by_number(1) == thread->image);
    x2_script_state_text(thread, text, sizeof(text));
    CHECK(strcmp(text, "running") == 0);
    x2_script_position_text(thread->image, 0, text, sizeof(text));
    CHECK(strcmp(text, "main") == 0);
    x2_script_position_text(thread->image, 12, text, sizeof(text));
    CHECK(strcmp(text, "loop+0xb") == 0);
    CHECK(x2_script_instruction_text(thread, 10, name, sizeof(name), operands, sizeof(operands)) == 3);
    CHECK(strcmp(name, "call_native") == 0 && strcmp(operands, "t.add") == 0);
    CHECK(x2_script_instruction_text(thread, 14, name, sizeof(name), operands, sizeof(operands)) == 3);
    CHECK(strcmp(name, "jump") == 0 && strstr(operands, "main") != 0);
    CHECK(x2_script_instruction_text(thread, 1000, name, sizeof(name), operands, sizeof(operands)) == 0);
    CHECK(x2_script_frames(thread, positions, bases, 8) == 1 && positions[0] == thread->pc);
    thread->status |= SB_THREAD_SUSPENDED;
    x2_script_state_text(thread, text, sizeof(text));
    CHECK(strcmp(text, "suspended") == 0);
    thread->status &= ~SB_THREAD_SUSPENDED;
    /* A thread in a waiting native. */
    thread->pc = 10;
    thread->status = 1;
    x2_script_state_text(thread, text, sizeof(text));
    CHECK(strcmp(text, "waiting: t.add") == 0);
}

static void test_faults(void) {
    SbThread *thread;
    unsigned long i;

    start();
    x2_sbRunAll();
    thread = thread0();
    CHECK(x2_script_fault_count() == 0);
    x2_script_hook_jump_request(thread, SB_JUMP_ARGUMENTS);
    CHECK(x2_script_fault_count() == 1 && strstr(x2_script_last_fault(), "too few arguments") != 0);
    CHECK(strstr(x2_script_last_fault(), "thread 0") != 0);
    CHECK(count_of("x2.script.guard") == 1);
    x2_script_hook_fatal(thread);
    CHECK(x2_script_fault_count() == 2 && count_of("x2.script.fatal") == 1);

    /* A thread that never yields is reported once, when it passes the limit. */
    for (i = 0; i < X2_SCRIPT_NO_YIELD_STEPS + 10; i++)
        x2_script_hook_step(thread);
    CHECK(count_of("x2.script.no_yield") == 1);

    x2_script_hook_native_missing("zz", "nothing");
    x2_script_hook_native_missing("zz", "nothing");
    CHECK(count_of("x2.missing_native") == 2);
}

/* The flag calls of the loaded scripts: runtime.setFlag(401, 8, 5) and runtime.getFlag(77), and a call whose bit is
 * computed. */
static unsigned char sImage2[512] __attribute__((aligned(16)));

static void put2(int halfword, int value) {
    unsigned short v = (unsigned short)value;

    memcpy(sImage2 + 0x40 + halfword * 2, &v, 2);
}

static void put2_word(int halfword, int value) {
    memcpy(sImage2 + 0x40 + halfword * 2, &value, 4);
}

static void push2(int halfword, int value) {
    put2(halfword, OP_PUSH);
    put2_word(halfword + 1, value);
}

static void test_flag_scan(void) {
    struct SbImageHeader header;
    static SbNativeMethod runtime[] = {{"getFlag", native_add}, {"setFlag", native_add}, {0, 0}};
    int get, set, image, position, bit, count, write;
    char text[128];

    x2_sbInit();
    x2_script_debug_reset();
    x2_sbNativeOwnerAdd("runtime", runtime);
    get = x2_sbFindNative("runtime", "getFlag");
    set = x2_sbFindNative("runtime", "setFlag");
    memset(sImage2, 0, sizeof(sImage2));
    memset(&header, 0, sizeof(header));
    header.magic = 0x20204253;
    header.code_offset = 0x40;
    header.global_offset = 0xA0;
    header.name_offset = 0xB0;
    header.import_offset = 0xC0;
    memcpy(sImage2, &header, sizeof(header));
    push2(0, 401);
    push2(3, 1);
    push2(6, 8);
    push2(9, 1);
    push2(12, 5);
    push2(15, 1);
    push2(18, 3);
    put2(21, OP_CALL_NATIVE);
    put2_word(22, set);
    push2(24, 77);
    push2(27, 1);
    push2(30, 1);
    put2(33, OP_CALL_NATIVE);
    put2_word(34, get);
    /* A bit that an earlier call computed: the stack's top is not a constant. */
    put2(36, OP_DROP);
    put2(37, OP_CALL_NATIVE);
    put2_word(38, get);
    x2_sbStartImage((struct SbImageHeader *)sImage2);
    CHECK(x2_script_flags_scan() == 2);
    CHECK(x2_script_flags_images() == 1 && x2_script_flags_computed() == 1);
    CHECK(x2_script_flags_get(0, &image, &position, &bit, &count, &write) && image == 1 && position == 21 && bit == 401 &&
          count == 8 && write == 1);
    CHECK(x2_script_flags_get(1, &image, &position, &bit, &count, &write) && position == 33 && bit == 77 && count == 1 &&
          write == 0);
    CHECK(!x2_script_flags_get(2, &image, &position, &bit, &count, &write));
    CHECK(x2_script_flags_text(405, 1, text, sizeof(text)) == 1 && strstr(text, "writes") != 0);
    CHECK(x2_script_flags_text(77, 1, text, sizeof(text)) == 1 && strstr(text, "reads") != 0);
    CHECK(x2_script_flags_text(500, 4, text, sizeof(text)) == 0);
}

int main(void) {
    zdbg_content_clear();
    start();
    test_breakpoints();
    test_trace();
    test_reading();
    test_faults();
    test_flag_scan();
    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
