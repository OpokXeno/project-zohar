/* A debugger for the script machine. See x1_script_debug.h. */
#include "x1_script_debug.h"

#include "main/find_native_method.h"
#include "main/init_vm.h"
#include "main/script.h"
#include "x1_script_mem.h"

#include "zohar/zbc.h"
#include "zohar/zscript_inspect.h"

#include <stdio.h>
#include <string.h>

#define BREAK_NAME_SIZE 96
/* The threads that match the breakpoint when the machine is resumed and have not moved since. */
#define IGNORE_LIMIT 32

typedef struct ThreadKey {
    const JThread *thread;
    const JavaMethod *method;
    int depth;
    int pc;
} ThreadKey;

static char sBreakName[BREAK_NAME_SIZE];
static int sStopped;
static int sStepRequested;
static JThread *sStoppedThread;
static unsigned int sHits;
static unsigned int sUpdates;
static unsigned int sHeldUpdates;
static ThreadKey sIgnore[IGNORE_LIMIT];
static int sIgnoreCount;

/* ---- Reading the machine ---- */

JThread *x1_script_debug_first_thread(void) {
    return x1_jthreadTop;
}

JThread *x1_script_debug_next_thread(const JThread *thread) {
    return thread != 0 ? thread->next : 0;
}

int x1_script_debug_thread_valid(const JThread *thread) {
    const JThread *node;

    for (node = x1_jthreadTop; node != 0; node = node->next) {
        if (node == thread)
            return 1;
    }
    return 0;
}

const char *x1_script_debug_kind_name(int kind) {
    static const char *const names[] = {"SYSTEM", "CHR", "STAGE", "SCENE", "DEFAULT", "UNIT"};

    return kind >= 0 && kind < (int)(sizeof(names) / sizeof(names[0])) ? names[kind] : "?";
}

void x1_script_debug_state_text(const JThread *thread, char *text, size_t size) {
    unsigned int flags = thread->flags;
    int kind = thread->wait_kind & JTHREAD_WAIT_KIND_MASK;
    static const char *const waits[] = {"",          "frames", "a thread", "a window", "an actor",
                                        "a signal", "an actor", "the game"};

    if (flags & JTHREAD_FLAG_FAULTED)
        snprintf(text, size, "faulted");
    else if (flags & JTHREAD_FLAG_DONE)
        snprintf(text, size, "done");
    else if (!(flags & JTHREAD_FLAG_RUNNABLE))
        snprintf(text, size, "idle");
    else if (flags & JTHREAD_FLAGS_BUSY) {
        if (kind == JTHREAD_WAIT_FRAMES)
            snprintf(text, size, "sleeping %d/%d frames", thread->wait_target.elapsed_frames, thread->wait_parameter);
        else
            snprintf(text, size, "waiting: %s", kind < 8 ? waits[kind] : "?");
    } else
        snprintf(text, size, "running");
}

const JavaMethod *x1_script_debug_frame_method(const JThread *thread, int frame_index) {
    if (frame_index < 0 || frame_index >= thread->frame_limit)
        return 0;
    if (frame_index == 0)
        return thread->method;
    return thread->frames[frame_index - 1].callee;
}

const JavaMethod *x1_script_debug_current_method(const JThread *thread, int *frame_index) {
    int depth = thread->frame_depth;

    if (depth > 0 && depth <= thread->frame_limit) {
        if (frame_index != 0)
            *frame_index = depth - 1;
        return x1_script_debug_frame_method(thread, depth - 1);
    }
    if (frame_index != 0)
        *frame_index = -1;
    return thread->method;
}

const char *x1_script_debug_object_class(const JThread *thread) {
    const JavaClass *clazz;

    if (thread->object == 0 || !x1_script_ptr_ok(thread->object, sizeof(ObjectHeader)))
        return "?";
    clazz = x1_objectClass(thread->object);
    return clazz != 0 && clazz->name != 0 && clazz->name->bytes != 0 ? clazz->name->bytes : "?";
}

const char *x1_script_debug_class_name(const JavaMethod *method) {
    if (method == 0 || method->owner == 0 || method->owner->name == 0 || method->owner->name->bytes == 0)
        return "?";
    return method->owner->name->bytes;
}

const char *x1_script_debug_method_name(const JavaMethod *method) {
    if (method == 0 || method->name == 0 || method->name->bytes == 0)
        return "?";
    return method->name->bytes;
}

static const char *pool_string(const ConstantPoolEntry *entries, unsigned int count, unsigned int index) {
    const SceneString *string;

    if (index >= count)
        return "?";
    string = entries[index].object;
    return string != 0 && string->bytes != 0 ? string->bytes : "?";
}

void x1_script_debug_constant_text(const JavaMethod *method, int index, char *text, size_t size) {
    const JavaClass *owner = method != 0 ? method->owner : 0;
    const ConstantPoolEntry *entries;
    unsigned int count;
    int tag;

    text[0] = 0;
    if (owner == 0 || owner->constants == 0 || index <= 0 || index >= owner->constantCount)
        return;
    entries = owner->constants;
    count = owner->constantCount;
    tag = entries[0].tags[index];
    switch (tag) {
    case JVM_CONSTANT_INTEGER: snprintf(text, size, "int %d", entries[index].intValue); break;
    case JVM_CONSTANT_FLOAT: snprintf(text, size, "float %g", (double)entries[index].floatValue); break;
    case VM_CONSTANT_RESOLVED_STRING: {
        int length = 0;
        const char *bytes = x1_JNI_getStringBytes(zref_from_ptr(entries[index].object), &length);

        if (bytes != 0 && length >= 0)
            snprintf(text, size, "\"%.*s\"", length > 60 ? 60 : length, bytes);
        else
            snprintf(text, size, "string");
        break;
    }
    case JVM_CONSTANT_STRING: snprintf(text, size, "string (not resolved yet)"); break;
    case VM_CONSTANT_RESOLVED_CLASS: {
        const JavaClass *clazz = entries[index].object;

        snprintf(text, size, "%s", clazz != 0 && clazz->name != 0 ? clazz->name->bytes : "?");
        break;
    }
    case JVM_CONSTANT_CLASS: snprintf(text, size, "%s", pool_string(entries, count, index)); break;
    case JVM_CONSTANT_FIELDREF:
    case JVM_CONSTANT_METHODREF:
    case JVM_CONSTANT_INTERFACE_METHODREF: {
        unsigned int class_index = entries[index].memberRef.classIndex;
        unsigned int type_index = entries[index].memberRef.nameAndTypeIndex;
        const char *class_name = "?";

        if (class_index < count) {
            if (entries[0].tags[class_index] == VM_CONSTANT_RESOLVED_CLASS) {
                const JavaClass *clazz = entries[class_index].object;

                if (clazz != 0 && clazz->name != 0)
                    class_name = clazz->name->bytes;
            } else {
                class_name = pool_string(entries, count, class_index);
            }
        }
        if (type_index < count)
            snprintf(text, size, "%s.%s%s%s", class_name, pool_string(entries, count, entries[type_index].nameAndType.nameIndex),
                     tag == JVM_CONSTANT_FIELDREF ? " " : "",
                     pool_string(entries, count, entries[type_index].nameAndType.typeIndex));
        break;
    }
    default: break;
    }
}

void x1_script_debug_slot_text(const VMSlot *slot, char *text, size_t size) {
    void *object;
    const JavaClass *clazz;

    snprintf(text, size, "%d  0x%08x  %g", slot->i, (unsigned int)slot->i, (double)slot->f);
    if (slot->ref != 0 && x1_script_ref_check(slot->ref, sizeof(ObjectHeader), &object) == X1_SCRIPT_REF_OK) {
        clazz = x1_objectClass(object);
        if (clazz != 0 && clazz->name != 0 && clazz->name->bytes != 0) {
            size_t used = strlen(text);

            if (used + 1 < size)
                snprintf(text + used, size - used, "  -> %s", clazz->name->bytes);
        }
    }
}

/* ---- The breakpoint ---- */

void x1_script_debug_set_break(const char *name) {
    snprintf(sBreakName, sizeof(sBreakName), "%s", name != 0 ? name : "");
    sIgnoreCount = 0;
}

const char *x1_script_debug_break(void) {
    return sBreakName;
}

/* True when the class name is the one asked for: the whole name with dots or slashes, or the
 * part after its last slash. */
static int class_matches(const char *name, const char *wanted, size_t wanted_length) {
    const char *last = strrchr(name, '/');
    size_t i;

    if (strlen(name) == wanted_length) {
        for (i = 0; i < wanted_length; i++) {
            char a = name[i] == '/' ? '.' : name[i];
            char b = wanted[i] == '/' ? '.' : wanted[i];

            if (a != b)
                break;
        }
        if (i == wanted_length)
            return 1;
    }
    return last != 0 && strlen(last + 1) == wanted_length && strncmp(last + 1, wanted, wanted_length) == 0;
}

static int method_matches(const JavaMethod *method) {
    const char *dot;
    const char *method_name = x1_script_debug_method_name(method);

    if (sBreakName[0] == 0 || method == 0)
        return 0;
    dot = strrchr(sBreakName, '.');
    if (dot == 0)
        return strcmp(method_name, sBreakName) == 0;
    return strcmp(method_name, dot + 1) == 0 &&
           class_matches(x1_script_debug_class_name(method), sBreakName, (size_t)(dot - sBreakName));
}

static ThreadKey key_of(const JThread *thread, const JavaMethod *method, int frame_index) {
    ThreadKey key;

    key.thread = thread;
    key.method = method;
    key.depth = thread->frame_depth;
    key.pc = frame_index >= 0 ? thread->frames[frame_index].pc : -1;
    return key;
}

static int ignored(const ThreadKey *key) {
    int i;

    for (i = 0; i < sIgnoreCount; i++) {
        if (sIgnore[i].thread == key->thread && sIgnore[i].method == key->method &&
            sIgnore[i].depth == key->depth && sIgnore[i].pc == key->pc)
            return 1;
    }
    return 0;
}

/* Calls the function for each thread that the next update would run and whose method matches. */
static JThread *find_hit(int collect) {
    JThread *node;
    JThread *first = 0;

    if (collect)
        sIgnoreCount = 0;
    for (node = x1_jthreadTop; node != 0; node = node->next) {
        int frame_index;
        const JavaMethod *method;
        ThreadKey key;

        if (!(node->flags & JTHREAD_FLAG_RUNNABLE) || node->kind == 0 || (node->flags & JTHREAD_FLAG_FAULTED))
            continue;
        method = x1_script_debug_current_method(node, &frame_index);
        if (!method_matches(method))
            continue;
        key = key_of(node, method, frame_index);
        if (collect) {
            if (sIgnoreCount < IGNORE_LIMIT)
                sIgnore[sIgnoreCount++] = key;
        } else if (!ignored(&key) && first == 0) {
            first = node;
        }
    }
    return first;
}

int x1_script_debug_stopped(void) {
    return sStopped;
}

void x1_script_debug_pause(void) {
    sStopped = 1;
    sStoppedThread = 0;
}

void x1_script_debug_resume(void) {
    if (sStopped && sBreakName[0] != 0)
        find_hit(1);
    sStopped = 0;
    sStepRequested = 0;
}

void x1_script_debug_step_frame(void) {
    if (sStopped)
        sStepRequested = 1;
}

JThread *x1_script_debug_stopped_thread(void) {
    if (sStoppedThread != 0 && !x1_script_debug_thread_valid(sStoppedThread))
        sStoppedThread = 0;
    return sStoppedThread;
}

unsigned int x1_script_debug_hit_count(void) {
    return sHits;
}

unsigned int x1_script_debug_update_count(void) {
    return sUpdates;
}

int x1_script_debug_hold(void) {
    JThread *hit;

    if (sStopped) {
        if (sStepRequested) {
            sStepRequested = 0;
            sUpdates++;
            return 0;
        }
        sHeldUpdates++;
        return 1;
    }
    if (sBreakName[0] == 0) {
        sUpdates++;
        return 0;
    }
    hit = find_hit(0);
    if (hit != 0) {
        sStopped = 1;
        sStoppedThread = hit;
        sHits++;
        sHeldUpdates++;
        return 1;
    }
    sUpdates++;
    return 0;
}

/* ---- The script inspection table of the overlay's script panels ---- */

static ZscriptThread inspect_first(void *user) {
    (void)user;
    return x1_script_debug_first_thread();
}

static ZscriptThread inspect_next(void *user, ZscriptThread thread) {
    (void)user;
    return x1_script_debug_next_thread((const JThread *)thread);
}

static bool inspect_valid(void *user, ZscriptThread thread) {
    (void)user;
    return x1_script_debug_thread_valid((const JThread *)thread) != 0;
}

/* The kind of a thread in words, for JThread.kind. */
static const char *thread_kind_text(int kind) {
    static const char *const names[] = {"system", "character", "stage", "scene", "default", "unit"};

    return kind >= 0 && kind < (int)(sizeof(names) / sizeof(names[0])) ? names[kind] : "?";
}

static bool inspect_info(void *user, ZscriptThread handle, ZscriptThreadInfo *out) {
    const JThread *thread = (const JThread *)handle;
    unsigned int flags = thread->flags;
    int frame_index;
    const JavaMethod *method = x1_script_debug_current_method(thread, &frame_index);
    int depth = thread->frame_depth;

    (void)user;
    out->kind = thread_kind_text(thread->kind);
    /* A system thread has no object. */
    out->has_object = thread->kind != 0;
    out->has_method = method != 0;
    snprintf(out->object_class, sizeof(out->object_class), "%s", x1_script_debug_object_class(thread));
    snprintf(out->method_class, sizeof(out->method_class), "%s", x1_script_debug_class_name(method));
    snprintf(out->method, sizeof(out->method), "%s", x1_script_debug_method_name(method));
    out->state = (flags & JTHREAD_FLAG_FAULTED)     ? ZSCRIPT_THREAD_FAULTED
                 : (flags & JTHREAD_FLAG_DONE)      ? ZSCRIPT_THREAD_DONE
                 : !(flags & JTHREAD_FLAG_RUNNABLE) ? ZSCRIPT_THREAD_IDLE
                 : (flags & JTHREAD_FLAGS_BUSY)     ? ZSCRIPT_THREAD_WAITING
                                                    : ZSCRIPT_THREAD_RUNNING;
    x1_script_debug_state_text(thread, out->state_text, sizeof(out->state_text));
    out->depth = depth;
    out->position = frame_index >= 0 ? (long)thread->frames[frame_index].pc : -1;
    out->raw_flags = flags;
    out->callee[0] = 0;
    if (depth > 0 && depth <= thread->frame_limit && thread->frames[depth - 1].callee != 0)
        snprintf(out->callee, sizeof(out->callee), "%s.%s", x1_script_debug_class_name(thread->frames[depth - 1].callee),
                 x1_script_debug_method_name(thread->frames[depth - 1].callee));
    return true;
}

static bool inspect_frame(void *user, ZscriptThread handle, int level, ZscriptFrameInfo *out) {
    const JThread *thread = (const JThread *)handle;
    const JavaMethod *method;

    (void)user;
    if (level < 0 || level >= thread->frame_depth || level >= thread->frame_limit)
        return false;
    method = x1_script_debug_frame_method(thread, level);
    snprintf(out->method_class, sizeof(out->method_class), "%s", x1_script_debug_class_name(method));
    snprintf(out->method, sizeof(out->method), "%s", x1_script_debug_method_name(method));
    out->position = (long)thread->frames[level].pc;
    return true;
}

static void listing_constant(void *user, uint16_t index, char *text, size_t size) {
    x1_script_debug_constant_text((const JavaMethod *)user, index, text, size);
}

#define LISTING_MAX 4096

/* The bytecode of the thread's innermost method around its program counter. */
static int inspect_disassemble(void *user, ZscriptThread handle, int before, int after, ZscriptLine *lines, int max,
                               char *note, size_t note_size) {
    static uint32_t starts[LISTING_MAX];
    const JThread *thread = (const JThread *)handle;
    int frame_index;
    const JavaMethod *method = x1_script_debug_current_method(thread, &frame_index);
    const unsigned char *code;
    uint32_t pc;
    uint32_t target;
    int count = 0;
    int current = 0;
    int first;
    int last;
    int written = 0;
    int i;

    (void)user;
    if (method == 0 || (method->accessFlags & JVM_ACC_NATIVE) || method->code == 0 || method->codeLength == 0) {
        snprintf(note, note_size, "the method has no bytecode (native: %s)",
                 method != 0 && (method->accessFlags & JVM_ACC_NATIVE) ? "yes" : "no");
        return 0;
    }
    code = method->code;
    /* The program counter of a suspended frame lies behind the opcode of the call it is in. */
    pc = frame_index >= 0 ? thread->frames[frame_index].pc : 0;
    target = pc;
    if (frame_index >= 0 && (thread->flags & JTHREAD_FLAGS_BUSY) && pc > 0)
        target = pc - 1;
    for (pc = 0; pc < method->codeLength && count < LISTING_MAX;) {
        ZbcInstruction in;

        zbc_decode(code, method->codeLength, pc, &in);
        starts[count] = pc;
        if (pc <= target)
            current = count;
        count++;
        pc += in.length ? in.length : 1;
    }
    first = current - before > 0 ? current - before : 0;
    last = current + after < count - 1 ? current + after : count - 1;
    for (i = first; i <= last && written < max; i++) {
        ZbcInstruction in;
        ZscriptLine *line = &lines[written++];

        zbc_decode(code, method->codeLength, starts[i], &in);
        line->position = starts[i];
        line->current = i == current;
        snprintf(line->name, sizeof(line->name), "%s", in.known ? in.name : "??");
        line->operands[0] = 0;
        if (in.known)
            zbc_operand_text(&in, code, method->codeLength, 0, listing_constant, (void *)method, line->operands,
                             sizeof(line->operands));
    }
    return written;
}

/* The innermost frame, when its locals and operand stack can be read. */
static const VMFrame *readable_frame(const JThread *thread) {
    int frame_index;
    const VMFrame *frame;

    x1_script_debug_current_method(thread, &frame_index);
    if (frame_index < 0)
        return 0;
    frame = &thread->frames[frame_index];
    if (frame->locals.base == 0 || frame->stack.base == 0 ||
        !x1_script_ptr_ok(frame->locals.base, frame->locals.size * sizeof(VMSlot)))
        return 0;
    return frame;
}

static bool inspect_frame_slots(void *user, ZscriptThread handle, int *locals, int *stack) {
    const VMFrame *frame = readable_frame((const JThread *)handle);
    int top;

    (void)user;
    if (frame == 0)
        return false;
    top = frame->stack.top;
    if (top > frame->stack.size)
        top = frame->stack.size;
    *locals = frame->locals.size;
    *stack = top;
    return true;
}

static void inspect_slot_text(void *user, ZscriptThread handle, ZscriptSlots slots, int index, char *text,
                              size_t size) {
    const VMFrame *frame = readable_frame((const JThread *)handle);

    (void)user;
    text[0] = 0;
    if (frame == 0)
        return;
    /* The operand stack's first slot sits above its base. */
    if (slots == ZSCRIPT_LOCALS)
        x1_script_debug_slot_text(&frame->locals.base[index], text, size);
    else
        x1_script_debug_slot_text(&frame->stack.base[index + 1], text, size);
}

static unsigned inspect_error_count(void *user) {
    (void)user;
    return x1_script_fault_count();
}

static const char *inspect_last_error(void *user) {
    (void)user;
    return x1_script_last_fault();
}

static void inspect_set_break(void *user, const char *name) {
    (void)user;
    x1_script_debug_set_break(name);
}

static const char *inspect_break_name(void *user) {
    (void)user;
    return x1_script_debug_break();
}

static unsigned inspect_break_hits(void *user) {
    (void)user;
    return x1_script_debug_hit_count();
}

static bool inspect_stopped(void *user) {
    (void)user;
    return x1_script_debug_stopped() != 0;
}

static void inspect_stop(void *user) {
    (void)user;
    x1_script_debug_pause();
}

static void inspect_resume(void *user) {
    (void)user;
    x1_script_debug_resume();
}

static void inspect_step(void *user) {
    (void)user;
    x1_script_debug_step_frame();
}

static ZscriptThread inspect_stopped_thread(void *user) {
    (void)user;
    return x1_script_debug_stopped_thread();
}

static void inspect_trace_enable(void *user, bool on) {
    (void)user;
    x1_SCRIPT_traceNatives(on ? 1 : 0);
}

static unsigned inspect_trace_total(void *user) {
    (void)user;
    return x1_script_trace_total();
}

static bool inspect_trace_line(void *user, unsigned serial, char *text, size_t size, bool *implemented) {
    const X1ScriptTraceEntry *entry = x1_script_trace_get(serial);

    (void)user;
    if (entry == 0)
        return false;
    x1_script_trace_format(entry, text, size);
    *implemented = entry->bound != 0;
    return true;
}

static void inspect_trace_clear(void *user) {
    (void)user;
    x1_script_trace_clear();
}

/* The calls a waiting script makes every frame. */
static const char *const kIdleCalls[] = {"System.sleep", "System.wait", "Window.getSignal", 0};

void x1_script_debug_register_panels(void) {
    ZscriptInspect table = {0};

    /* One logic frame every two fields of 59.94 a second. */
    table.frames_per_second = 30000.0 / 1001.0;
    table.first_thread = inspect_first;
    table.next_thread = inspect_next;
    table.thread_valid = inspect_valid;
    table.thread_info = inspect_info;
    table.frame_info = inspect_frame;
    table.disassemble = inspect_disassemble;
    table.frame_slots = inspect_frame_slots;
    table.slot_text = inspect_slot_text;
    table.error_count = inspect_error_count;
    table.last_error = inspect_last_error;
    table.set_break = inspect_set_break;
    table.break_name = inspect_break_name;
    table.break_hits = inspect_break_hits;
    table.stopped = inspect_stopped;
    table.stop = inspect_stop;
    table.resume = inspect_resume;
    table.step = inspect_step;
    table.stopped_thread = inspect_stopped_thread;
    table.trace_enable = inspect_trace_enable;
    table.trace_total = inspect_trace_total;
    table.trace_kept = X1_SCRIPT_TRACE_SIZE;
    table.trace_line = inspect_trace_line;
    table.trace_clear = inspect_trace_clear;
    table.idle_calls = kIdleCalls;
    zscript_inspect_register("x1", &table);
}
