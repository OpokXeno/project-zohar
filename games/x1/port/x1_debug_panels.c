/* The game's panels of the debug overlay, drawn with the overlay's C calls (zohar/zdbg.h). */
#include "x1_debug_panels.h"

#include "main/game.h"
#include "main/game_loop_state.h"
#include "main/init_vm.h"
#include "main/jni.h"
#include "main/res_get_path.h"
#include "main/script.h"
#include "main/xgl_flags.h"
#include "main/xgl_mc.h"
#include "x1_script_debug.h"
#include "x1_script_mem.h"
#include "x1_sound_hw.h"
#include "ssd/ssd_init.h"
#include "ssd/ssd_wave.h"

#include "zohar/za.h"
#include "zohar/zbc.h"
#include "zohar/zdbg_content.h"
#include "zohar/zrt.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* main/res_get_path.c */
extern GameResourceEntry x1_GameResource[GAME_RESOURCE_COUNT];

/* main/xgl_flags.c */
int x1_xglFlagsGet(int bit_offset, int bit_count);

/* The flag area: the bytes of the save block that the script's flag calls address. */
#define FLAG_AREA_OFFSET 0x74
#define FLAG_AREA_BYTES 0x10000
#define FLAG_AREA_BITS (FLAG_AREA_BYTES * 8)
#define FLAGS_PER_PAGE 256
#define FLAG_LOG_SIZE 256

/* The game runs one logic frame every two fields of 59.94 a second. */
#define GAME_FRAMES_PER_SECOND (30000.0 / 1001.0)
/* The resource table is worth a look from 90 % of its slots on. */
#define RESOURCE_SLOTS_WARNING (GAME_RESOURCE_COUNT * 9 / 10)

/* ---- Script threads ---- */

static const JThread *sSelected;
static bool sThreadDetails;

/* What the panel saw of each thread: its state text and the game frame it last changed, so that
 * a wait can be shown with its age. Kept while the panel is drawn. */
#define THREAD_SEEN_MAX 128
typedef struct ThreadSeen {
    const JThread *thread;
    char state[64];
    unsigned long long since;
    int fresh; /* the panel has not seen the state change: the age counts from the first look */
} ThreadSeen;
static ThreadSeen sThreadSeen[THREAD_SEEN_MAX];
static int sThreadSeenCount;

static ThreadSeen *thread_seen(const JThread *thread, const char *state, unsigned long long frame) {
    int i;

    for (i = 0; i < sThreadSeenCount; i++) {
        if (sThreadSeen[i].thread == thread) {
            if (strcmp(sThreadSeen[i].state, state) != 0) {
                snprintf(sThreadSeen[i].state, sizeof(sThreadSeen[i].state), "%s", state);
                sThreadSeen[i].since = frame;
                sThreadSeen[i].fresh = 0;
            }
            return &sThreadSeen[i];
        }
    }
    if (sThreadSeenCount == THREAD_SEEN_MAX)
        sThreadSeenCount = 0; /* a new scene's threads: start over */
    sThreadSeen[sThreadSeenCount].thread = thread;
    snprintf(sThreadSeen[sThreadSeenCount].state, sizeof(sThreadSeen[sThreadSeenCount].state), "%s", state);
    sThreadSeen[sThreadSeenCount].since = frame;
    sThreadSeen[sThreadSeenCount].fresh = 1;
    return &sThreadSeen[sThreadSeenCount++];
}

/* The kind of a thread in words. */
static const char *thread_kind_text(int kind) {
    static const char *const names[] = {"system", "character", "stage", "scene", "default", "unit"};

    return kind >= 0 && kind < (int)(sizeof(names) / sizeof(names[0])) ? names[kind] : "?";
}

/* A duration of game frames in words: "12 frames" or "4.2 s (126 frames)". */
static void frames_text(unsigned long long frames, char *text, size_t size) {
    if (frames < 60)
        snprintf(text, size, "%llu frames", frames);
    else if (frames < 30ull * 120)
        snprintf(text, size, "%.1f s (%llu frames)", (double)frames / GAME_FRAMES_PER_SECOND, frames);
    else
        snprintf(text, size, "%.1f min (%llu frames)", (double)frames / GAME_FRAMES_PER_SECOND / 60.0, frames);
}

static void draw_script_threads(void *user) {
    const JThread *thread;
    int index = 0;
    int count = 0, faulted = 0, running = 0, waiting = 0, idle = 0, done = 0;
    unsigned long long now = (unsigned long long)zrt_clock_frame_count();

    (void)user;
    for (thread = x1_script_debug_first_thread(); thread != 0; thread = x1_script_debug_next_thread(thread)) {
        unsigned int flags = thread->flags;

        count++;
        if (flags & JTHREAD_FLAG_FAULTED)
            faulted++;
        else if (flags & JTHREAD_FLAG_DONE)
            done++;
        else if (!(flags & JTHREAD_FLAG_RUNNABLE))
            idle++;
        else if (flags & JTHREAD_FLAGS_BUSY)
            waiting++;
        else
            running++;
    }
    zdbg_text("%d script threads: %d running, %d waiting, %d idle, %d finished.", count, running, waiting, idle, done);
    zdbg_tooltip("The scripts of the scene run as threads of the game's script machine. Idle threads wait to be "
                 "started; waiting ones wait for frames, a window, an actor, a signal or another thread.");
    if (faulted > 0 || x1_script_fault_count() > 0) {
        zdbg_text_state(ZDBG_STATE_ERROR, "%d stopped by an error; %u error reports since the start.", faulted,
                        x1_script_fault_count());
        if (x1_script_last_fault() != 0 && x1_script_last_fault()[0])
            zdbg_text_wrapped("Last error: %s", x1_script_last_fault());
    } else {
        zdbg_text_state(ZDBG_STATE_GOOD, "No thread stopped by an error.");
    }
    if (x1_script_debug_stopped())
        zdbg_text_state(ZDBG_STATE_WARNING,
                        "The script machine is stopped by the script debugger: no thread advances.");
    zdbg_checkbox("details (depth, program counter, flags)", &sThreadDetails);
    if (!zdbg_begin_table("threads", sThreadDetails ? 9 : 6, 0))
        return;
    zdbg_table_column("#");
    zdbg_table_column("kind");
    zdbg_table_column("class");
    zdbg_table_column("method");
    zdbg_table_column("state");
    zdbg_table_column("for");
    if (sThreadDetails) {
        zdbg_table_column("depth");
        zdbg_table_column("pc");
        zdbg_table_column("flags");
    }
    zdbg_table_headers();
    for (thread = x1_script_debug_first_thread(); thread != 0; thread = x1_script_debug_next_thread(thread), index++) {
        char text[96];
        char age[64];
        int frame_index;
        const JavaMethod *method = x1_script_debug_current_method(thread, &frame_index);
        const ThreadSeen *seen;
        unsigned int flags = thread->flags;
        ZdbgState state;

        x1_script_debug_state_text(thread, text, sizeof(text));
        seen = thread_seen(thread, text, now);
        state = (flags & JTHREAD_FLAG_FAULTED)                                   ? ZDBG_STATE_ERROR
                : (flags & JTHREAD_FLAG_DONE) || !(flags & JTHREAD_FLAG_RUNNABLE) ? ZDBG_STATE_INACTIVE
                                                                                  : ZDBG_STATE_PLAIN;
        zdbg_table_next_row();
        zdbg_table_next_column();
        snprintf(age, sizeof(age), "%d##t%d", index, index);
        if (zdbg_selectable(age, thread == sSelected))
            sSelected = thread;
        zdbg_tooltip("Select the thread to see it in the script debugger.");
        zdbg_table_next_column();
        zdbg_text("%s", thread_kind_text(thread->kind));
        zdbg_table_next_column();
        /* The class of the running method, which differs from the object's class for an inherited
         * one. A system thread has no object. */
        if (method != 0)
            zdbg_text("%s", x1_script_debug_class_name(method));
        else if (thread->kind == 0)
            zdbg_text_state(ZDBG_STATE_INACTIVE, "(no object)");
        else
            zdbg_text("%s", x1_script_debug_object_class(thread));
        zdbg_table_next_column();
        if (method != 0)
            zdbg_text("%s", x1_script_debug_method_name(method));
        else
            zdbg_text_state(ZDBG_STATE_INACTIVE, "none");
        zdbg_table_next_column();
        zdbg_text_state(state, "%s", (flags & JTHREAD_FLAG_FAULTED) ? "stopped by an error" : text);
        if (flags & JTHREAD_FLAG_FAULTED)
            zdbg_tooltip("A guard of the script machine stopped this thread: the scene may not go on. The panel's "
                         "first lines give the last error.");
        zdbg_table_next_column();
        frames_text(now - seen->since, age, sizeof(age));
        zdbg_text_state(seen->fresh ? ZDBG_STATE_INACTIVE : ZDBG_STATE_PLAIN, "%s%s", seen->fresh ? "at least " : "",
                        age);
        zdbg_tooltip("How long the thread has been in this state, in game frames. \"At least\": the state has not "
                     "changed since the panel was opened.");
        if (sThreadDetails) {
            zdbg_table_next_column();
            zdbg_text("%d", thread->frame_depth);
            zdbg_table_next_column();
            if (frame_index >= 0)
                zdbg_text("%u", (unsigned int)thread->frames[frame_index].pc);
            else
                zdbg_text("-");
            zdbg_table_next_column();
            zdbg_text("0x%02x", thread->flags);
        }
    }
    zdbg_end_table();
}

/* ---- Script debugger ---- */

static char sBreakInput[96];
static int sBreakInit;

/* The text of a constant for the listing. */
typedef struct ListingContext {
    const JavaMethod *method;
} ListingContext;

static void constant_text(void *user, uint16_t index, char *text, size_t size) {
    x1_script_debug_constant_text(((ListingContext *)user)->method, index, text, size);
}

#define LISTING_MAX 4096

static void draw_listing(const JThread *thread, const JavaMethod *method, int frame_index) {
    static uint32_t starts[LISTING_MAX];
    ListingContext context;
    uint32_t pc;
    uint32_t target;
    int count = 0;
    int current = 0;
    int first;
    int last;
    int i;
    const unsigned char *code;

    if (method == 0 || (method->accessFlags & JVM_ACC_NATIVE) || method->code == 0 || method->codeLength == 0) {
        zdbg_text("the method has no bytecode (native: %s)", method != 0 && (method->accessFlags & JVM_ACC_NATIVE) ? "yes" : "no");
        return;
    }
    code = method->code;
    context.method = method;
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
    first = current - 6 > 0 ? current - 6 : 0;
    last = current + 8 < count - 1 ? current + 8 : count - 1;
    for (i = first; i <= last; i++) {
        ZbcInstruction in;
        char operands[200];

        zbc_decode(code, method->codeLength, starts[i], &in);
        operands[0] = 0;
        if (in.known)
            zbc_operand_text(&in, code, method->codeLength, 0, constant_text, &context, operands, sizeof(operands));
        if (i == current)
            zdbg_text_state(ZDBG_STATE_WARNING, "=> %5u  %-14s %s", (unsigned int)starts[i], in.known ? in.name : "??",
                            operands);
        else
            zdbg_text("   %5u  %-14s %s", (unsigned int)starts[i], in.known ? in.name : "??", operands);
    }
}

static void draw_slots(const JThread *thread, int frame_index) {
    const VMFrame *frame;
    int i;
    char text[160];

    if (frame_index < 0)
        return;
    frame = &thread->frames[frame_index];
    if (frame->locals.base == 0 || frame->stack.base == 0 || !x1_script_ptr_ok(frame->locals.base, frame->locals.size * sizeof(VMSlot)))
        return;
    if (zdbg_collapsing_header("locals", 1)) {
        for (i = 0; i < frame->locals.size && i < 64; i++) {
            x1_script_debug_slot_text(&frame->locals.base[i], text, sizeof(text));
            zdbg_text("  [%d] %s", i, text);
        }
    }
    if (zdbg_collapsing_header("operand stack", 1)) {
        int top = frame->stack.top;

        if (top > frame->stack.size)
            top = frame->stack.size;
        if (top == 0)
            zdbg_text("  empty");
        for (i = 1; i <= top; i++) {
            x1_script_debug_slot_text(&frame->stack.base[i], text, sizeof(text));
            zdbg_text("  (%d) %s", i, text);
        }
    }
}

static void draw_script_debugger(void *user) {
    const JThread *thread;
    int frame_index;
    int level;
    const JavaMethod *method;
    char text[128];
    int stopped = x1_script_debug_stopped();

    (void)user;
    if (!sBreakInit) {
        snprintf(sBreakInput, sizeof(sBreakInput), "%s", x1_script_debug_break());
        sBreakInit = 1;
    }
    zdbg_text("Breakpoint: a method name, or Class.method");
    zdbg_tooltip("The script machine stops when a thread is about to run this method. The class is matched by its "
                 "whole name or by its last part.");
    zdbg_input_text("##break", sBreakInput, sizeof(sBreakInput));
    if (zdbg_button("set"))
        x1_script_debug_set_break(sBreakInput);
    zdbg_same_line();
    if (zdbg_button("clear")) {
        sBreakInput[0] = 0;
        x1_script_debug_set_break("");
    }
    zdbg_same_line();
    if (x1_script_debug_break()[0])
        zdbg_text("set: %s, met %u times", x1_script_debug_break(), x1_script_debug_hit_count());
    else
        zdbg_text_state(ZDBG_STATE_INACTIVE, "no breakpoint");
    zdbg_separator();
    if (stopped) {
        zdbg_text_state(ZDBG_STATE_WARNING, "Stopped: no script thread advances. The game goes on drawing.");
        if (zdbg_button("resume"))
            x1_script_debug_resume();
        zdbg_same_line();
        if (zdbg_button("run the scripts one frame"))
            x1_script_debug_step_frame();
        zdbg_tooltip("Lets every script thread run one game frame and stops again. The rest of the game never "
                     "stopped: to hold the whole game, use the Speed panel.");
    } else {
        zdbg_text_state(ZDBG_STATE_GOOD, "Running.");
        if (zdbg_button("stop"))
            x1_script_debug_pause();
    }
    zdbg_text_state(ZDBG_STATE_INACTIVE, "A stop comes between frames: a thread that waits is inside a native call.");
    zdbg_separator();

    thread = x1_script_debug_stopped_thread();
    if (thread == 0 && sSelected != 0 && x1_script_debug_thread_valid(sSelected))
        thread = sSelected;
    if (thread == 0) {
        zdbg_text("No thread to show: select one in the Script threads panel, or set a breakpoint.");
        return;
    }
    method = x1_script_debug_current_method(thread, &frame_index);
    x1_script_debug_state_text(thread, text, sizeof(text));
    zdbg_text("A %s thread of %s: %s", thread_kind_text(thread->kind), x1_script_debug_object_class(thread), text);
    zdbg_text("in %s.%s, depth %d", x1_script_debug_class_name(method), x1_script_debug_method_name(method), thread->frame_depth);
    if (zdbg_collapsing_header("call stack", 1)) {
        for (level = thread->frame_depth - 1; level >= 0 && level >= thread->frame_depth - 12; level--) {
            const JavaMethod *frame_method = x1_script_debug_frame_method(thread, level);

            zdbg_text("  %d: %s.%s at %u", level, x1_script_debug_class_name(frame_method),
                      x1_script_debug_method_name(frame_method), (unsigned int)thread->frames[level].pc);
        }
        if (thread->frame_depth == 0)
            zdbg_text("  no frame yet");
        else if (thread->frames[thread->frame_depth - 1].callee != 0)
            zdbg_text("  waiting in %s.%s", x1_script_debug_class_name(thread->frames[thread->frame_depth - 1].callee),
                      x1_script_debug_method_name(thread->frames[thread->frame_depth - 1].callee));
    }
    if (zdbg_collapsing_header("disassembly", 1))
        draw_listing(thread, method, frame_index);
    draw_slots(thread, frame_index);
}

/* ---- Native call trace ----
 *
 * The machine records the calls into its ring (x1_script_trace_*) only while this panel is open:
 * the panel turns the record on when it is drawn, and a check of the program's turn turns it off
 * again on the first turn the panel was not drawn. The panel copies the new calls into its own
 * list each time it is drawn, with the game frame they were seen at, and leaves out the idle
 * calls (a script that sleeps or waits for a window signal makes one every frame) unless asked. */

#define TRACE_LINES 256

typedef struct TraceLine {
    unsigned int serial;
    unsigned long long frame;
    int bound;
    char text[200];
} TraceLine;

static TraceLine sTraceLines[TRACE_LINES];
static unsigned int sTraceLineTotal;
static unsigned int sTraceSeen;    /* the machine's call serial copied up to */
static int sTraceRecord = 1;       /* the reader wants the calls recorded while the panel is open */
static int sTraceDrawn;            /* the panel was drawn since the last turn */
static int sTraceOn;               /* the panel turned the record on */
static int sTracePaused;
static int sTraceHideIdle = 1;
static char sTraceFilter[48];

/* Calls that a waiting script makes every frame. */
static int trace_idle(const char *line) {
    return strstr(line, "System.sleep(") != 0 || strstr(line, "Window.getSignal(") != 0 ||
           strstr(line, "System.wait(") != 0;
}

/* Copies the calls made since the last look into the panel's list. */
static void trace_collect(void) {
    unsigned int total = x1_script_trace_total();
    unsigned int serial;
    unsigned long long now = (unsigned long long)zrt_clock_frame_count();

    if (total < sTraceSeen) /* cleared */
        sTraceSeen = 0;
    if (total - sTraceSeen > X1_SCRIPT_TRACE_SIZE)
        sTraceSeen = total - X1_SCRIPT_TRACE_SIZE;
    for (serial = sTraceSeen; serial < total; serial++) {
        const X1ScriptTraceEntry *entry = x1_script_trace_get(serial);
        TraceLine *line;
        char text[sizeof(sTraceLines[0].text)];

        if (entry == 0)
            continue;
        x1_script_trace_format(entry, text, sizeof(text));
        if (sTraceHideIdle && trace_idle(text))
            continue;
        line = &sTraceLines[sTraceLineTotal % TRACE_LINES];
        line->serial = entry->serial;
        line->frame = now;
        line->bound = entry->bound;
        snprintf(line->text, sizeof(line->text), "%s", text);
        sTraceLineTotal++;
    }
    sTraceSeen = total;
}

/* The program's turn: the record stops when the panel was not drawn since the last turn. */
static void trace_turn(void *user, const ZdbgDetectorContext *context) {
    (void)user;
    (void)context;
    if (sTraceOn && !sTraceDrawn) {
        x1_SCRIPT_traceNatives(0);
        sTraceOn = 0;
    }
    sTraceDrawn = 0;
}

static void draw_script_trace(void *user) {
    unsigned int first;
    unsigned int n;
    int shown = 0;
    bool record = sTraceRecord != 0;
    bool paused = sTracePaused != 0;
    bool hide_idle = sTraceHideIdle != 0;

    (void)user;
    sTraceDrawn = 1;
    if (zdbg_checkbox("record##rec", &record))
        sTraceRecord = record;
    zdbg_tooltip("Records the calls the scripts make into the game while this panel is open. Closing the panel "
                 "stops the record, which costs a little time for every call.");
    if (sTraceRecord && !sTraceOn) {
        x1_SCRIPT_traceNatives(1);
        sTraceOn = 1;
        sTraceSeen = x1_script_trace_total();
    } else if (!sTraceRecord && sTraceOn) {
        x1_SCRIPT_traceNatives(0);
        sTraceOn = 0;
    }
    zdbg_same_line();
    if (zdbg_checkbox("hide idle calls", &hide_idle))
        sTraceHideIdle = hide_idle;
    zdbg_tooltip("Leaves out System.sleep, System.wait and Window.getSignal: a script that waits makes one of them "
                 "every frame, and they would push the other calls out of the list.");
    zdbg_same_line();
    if (zdbg_checkbox("pause the view", &paused))
        sTracePaused = paused;
    zdbg_tooltip("Keeps the list as it is while the calls go on being recorded.");
    zdbg_same_line();
    if (zdbg_button("clear")) {
        x1_script_trace_clear();
        sTraceSeen = 0;
        sTraceLineTotal = 0;
    }
    if (!sTracePaused)
        trace_collect();
    zdbg_input_text("filter##f", sTraceFilter, sizeof(sTraceFilter));
    zdbg_tooltip("Shows only the calls whose text holds this word: a class, a method or a value.");
    zdbg_text("%u calls since the record started, %u in the list (the last %d are kept)%s", x1_script_trace_total(),
              sTraceLineTotal, TRACE_LINES, sTracePaused ? ", view paused" : "");
    zdbg_text_state(ZDBG_STATE_INACTIVE, "game frame, then the call; yellow: a call the port does not implement");
    if (!zdbg_begin_child("calls", 0, 0)) {
        zdbg_end_child();
        return;
    }
    first = sTraceLineTotal > TRACE_LINES ? sTraceLineTotal - TRACE_LINES : 0;
    for (n = first; n < sTraceLineTotal; n++) {
        const TraceLine *line = &sTraceLines[n % TRACE_LINES];

        if (sTraceFilter[0] != 0 && strstr(line->text, sTraceFilter) == 0)
            continue;
        if (line->bound)
            zdbg_text("frame %-7llu %s", line->frame, line->text);
        else
            zdbg_text_state(ZDBG_STATE_WARNING, "frame %-7llu %s", line->frame, line->text);
        shown++;
    }
    if (shown == 0)
        zdbg_text_state(ZDBG_STATE_INACTIVE, "no calls");
    if (!sTracePaused)
        zdbg_scroll_to_end_if_at_end();
    zdbg_end_child();
}

/* ---- Audio ---- */

static float sPeakHold[2];
static float sPeakHistory[120];
static int sPeakNext;
static int sOnlyActive = 1;
static bool sAudioDetails;

static const char *phase_name(int phase) {
    static const char *const names[] = {"off", "attack", "decay", "sustain", "release"};

    return phase >= 0 && phase < 5 ? names[phase] : "?";
}

static void peak_bar(const char *side, int peak, float *hold) {
    char text[64];
    float level = (float)peak / 32768.0f;
    float db = peak > 0 ? 20.0f * (float)log10((double)level) : -99.0f;

    if (level > *hold)
        *hold = level;
    else
        *hold *= 0.97f;
    snprintf(text, sizeof(text), "%s %6.1f dB  (recent peak %.0f %%)", side, (double)db, (double)(*hold * 100.0f));
    zdbg_progress_bar(level > 1.0f ? 1.0f : level, 0, text);
}

/* What a voice plays: the wave bank of the sound driver whose sound memory holds the voice's
 * sample start, and the sample of that bank that starts there. Returns 0 when no bank holds it. */
static int voice_source(const ZaVoiceInfo *info, int *bank_id, int *sample, const char **name) {
    const SsdWaveBank *bank;

    for (bank = x1_SsdWork.wave_banks; bank != 0; bank = bank->next) {
        unsigned int offset;
        int i;

        if (info->sample_start < bank->spu_address || info->sample_start >= bank->spu_address + bank->body_size)
            continue;
        offset = info->sample_start - bank->spu_address;
        *bank_id = bank->bank_id;
        *sample = -1;
        *name = "";
        for (i = 0; bank->samples != 0 && i < bank->sample_count; i++) {
            if (bank->samples[i].body_offset == offset) {
                *sample = i;
                *name = bank->samples[i].name;
                break;
            }
        }
        return 1;
    }
    return 0;
}

static void draw_audio(void *user) {
    ZaBank *bank = x1_sound_hw_bank();
    int peak[2];
    int voices;
    int active = 0;
    int v;
    int stream;
    bool only_active = sOnlyActive != 0;

    (void)user;
    if (bank == 0) {
        zdbg_text("The sound driver has not started: no sound plays yet.");
        return;
    }
    voices = za_bank_voice_count(bank);
    za_bank_take_peak(bank, &peak[0], &peak[1]);
    peak_bar("left ", peak[0], &sPeakHold[0]);
    zdbg_tooltip("The loudest sample of the mix since the last look, in decibels below full scale (0 dB is the "
                 "loudest the output can play). The recent peak falls back slowly.");
    peak_bar("right", peak[1], &sPeakHold[1]);
    sPeakHistory[sPeakNext] = (float)(peak[0] > peak[1] ? peak[0] : peak[1]) / 32768.0f;
    sPeakNext = (sPeakNext + 1) % 120;
    zdbg_plot_lines("##peak", sPeakHistory, 120, sPeakNext, 0.0f, 1.0f, 40.0f);
    zdbg_tooltip("The peak of the mix over the last looks, from silence at the bottom to full scale at the top.");
    for (stream = 0; stream < ZA_PCM_STREAMS; stream++) {
        ZaPcmStreamInfo info;

        za_pcm_stream_info(bank, stream, &info);
        if (info.pulled)
            zdbg_text("Streamed sound %d: playing, fed by the sound driver from the disc as it plays, volume %.0f %%",
                      stream + 1, 100.0 * (double)info.volume_left / ZA_PCM_VOLUME_UNITY);
        else if (info.queued > 0)
            zdbg_text("Streamed sound %d: playing, %.2f s buffered, volume %.0f %%", stream + 1,
                      (double)info.queued / 48000.0, 100.0 * (double)info.volume_left / ZA_PCM_VOLUME_UNITY);
        else
            zdbg_text_state(ZDBG_STATE_INACTIVE, "Streamed sound %d: not playing", stream + 1);
        zdbg_tooltip("Sound that does not come from the voices: movies, streamed speech and music read from the "
                     "disc as it plays.");
    }
    for (v = 0; v < voices; v++) {
        ZaVoiceInfo info;

        za_voice_info(bank, v, &info);
        if (info.active)
            active++;
    }
    zdbg_text("%d of %d voices playing", active, voices);
    zdbg_tooltip("The console's sound chip plays at most 48 sounds at once, one per voice. A sound that finds no "
                 "free voice is not played, in the original as here.");
    if (zdbg_checkbox("only the voices playing", &only_active))
        sOnlyActive = only_active;
    zdbg_same_line();
    zdbg_checkbox("details (sound memory addresses, raw values)", &sAudioDetails);
    if (!zdbg_begin_table("voices", sAudioDetails ? 9 : 6, 0))
        return;
    zdbg_table_column("voice");
    zdbg_table_column("plays");
    zdbg_table_column("envelope");
    zdbg_table_column("pitch");
    zdbg_table_column("volume left");
    zdbg_table_column("volume right");
    if (sAudioDetails) {
        zdbg_table_column("block");
        zdbg_table_column("sample start");
        zdbg_table_column("last sample");
    }
    zdbg_table_headers();
    for (v = 0; v < voices; v++) {
        ZaVoiceInfo info;
        char text[64];
        int bank_id, sample;
        const char *name;
        double ratio;

        za_voice_info(bank, v, &info);
        if (sOnlyActive && !info.active && info.phase == ZA_PHASE_OFF)
            continue;
        zdbg_table_next_row();
        zdbg_table_next_column();
        zdbg_text("%d", v);
        zdbg_table_next_column();
        if (voice_source(&info, &bank_id, &sample, &name)) {
            if (sample >= 0)
                zdbg_text("bank %d, sample %d %.16s", bank_id, sample, name);
            else
                zdbg_text("bank %d", bank_id);
        } else {
            zdbg_text_state(ZDBG_STATE_INACTIVE, "no bank");
        }
        zdbg_tooltip("The sound driver's wave bank that holds the voice's sound, and the sample of the bank with its "
                     "name in the bank file.");
        zdbg_table_next_column();
        snprintf(text, sizeof(text), "%s %.0f %%", info.active ? phase_name(info.phase) : "idle",
                 100.0 * (double)info.envelope / ZA_ENVELOPE_MAX);
        zdbg_push_id(v);
        zdbg_progress_bar((float)info.envelope / (float)ZA_ENVELOPE_MAX, 140.0f, text);
        zdbg_pop_id();
        zdbg_tooltip("The loudness curve of the note: attack, decay, sustain while held, release after the key is "
                     "let go, and its level now.");
        zdbg_table_next_column();
        ratio = (double)info.pitch / (double)ZA_PITCH_UNITY;
        if (ratio > 0)
            zdbg_text("%.2f x (%+.1f semitones)", ratio, 12.0 * log2(ratio));
        else
            zdbg_text("0");
        zdbg_tooltip("The speed the sample is played at, against its recorded speed: 2 x is an octave higher.");
        zdbg_table_next_column();
        zdbg_text("%.0f %%", 100.0 * fabs((double)info.volume_left) / 0x7FFF);
        zdbg_table_next_column();
        zdbg_text("%.0f %%", 100.0 * fabs((double)info.volume_right) / 0x7FFF);
        if (sAudioDetails) {
            zdbg_table_next_column();
            zdbg_text("0x%06x +%d", (unsigned int)info.block_address, info.sample_index);
            zdbg_table_next_column();
            zdbg_text("0x%06x", (unsigned int)info.sample_start);
            zdbg_table_next_column();
            zdbg_text("%d", (int)info.sample);
        }
    }
    zdbg_end_table();
    if (sAudioDetails)
        zdbg_text("%llu frames of sound mixed since the start (48000 a second)",
                  (unsigned long long)za_bank_frames_rendered(bank));
}

/* ---- Events and flags ---- */

typedef struct FlagChange {
    unsigned long long frame;
    int flag;
    int value;
} FlagChange;

static unsigned char sFlagCopy[FLAG_AREA_BYTES];
static int sFlagCopyValid;
static FlagChange sFlagLog[FLAG_LOG_SIZE];
static unsigned int sFlagLogTotal;
static int sFlagPage;
static int sFlagSearch;
static int sFlagField[2] = {0, 1};
static bool sFlagDetails;

/* Finds the flags that changed since the last look and logs them with the game frame. Runs at
 * the program's turn whether the panel is shown or not, so that no change is missed: it only
 * reads the flag area. */
static void flags_track(void *user, const ZdbgDetectorContext *context) {
    const unsigned char *now = &x1_SaveData[FLAG_AREA_OFFSET];
    int byte;

    (void)user;
    if (!sFlagCopyValid) {
        memcpy(sFlagCopy, now, FLAG_AREA_BYTES);
        sFlagCopyValid = 1;
        return;
    }
    if (memcmp(sFlagCopy, now, FLAG_AREA_BYTES) == 0)
        return;
    for (byte = 0; byte < FLAG_AREA_BYTES; byte++) {
        unsigned int diff = (unsigned int)(sFlagCopy[byte] ^ now[byte]);
        int bit;

        for (bit = 0; diff != 0 && bit < 8; bit++) {
            if (diff & (1u << bit)) {
                FlagChange *change = &sFlagLog[sFlagLogTotal % FLAG_LOG_SIZE];

                change->frame = (unsigned long long)context->frame;
                change->flag = byte * 8 + bit;
                change->value = (now[byte] >> bit) & 1;
                sFlagLogTotal++;
            }
        }
    }
    memcpy(sFlagCopy, now, FLAG_AREA_BYTES);
}

static int flag_get(int number) {
    return (x1_SaveData[FLAG_AREA_OFFSET + (number >> 3)] >> (number & 7)) & 1;
}

/* What the game loop is doing, from GameLoopState.kind. */
static const char *game_mode_text(int kind) {
    switch (kind) {
    case GAME_MODE_INIT: return "starting the next mode";
    case GAME_MODE_PAUSE: return "the pause menu";
    case GAME_MODE_CF_MAIN: return "the field";
    case GAME_MODE_CF_EVENT: return "an event in the field";
    case GAME_MODE_BATTLE: return "a battle";
    case GAME_MODE_EVT_DEBUG: return "the event debugger";
    case GAME_MODE_EVT_TOOLS: return "the event tools";
    case GAME_MODE_DEBUG_MENU: return "the debug menu";
    default: return "an unknown mode";
    }
}

static void draw_flags(void *user) {
    int total_set = 0;
    int highest = -1;
    int row;
    int col;
    int page_set = 0;
    unsigned int i;
    char line[160];
    X1ScriptSlotInfo slot;
    int id = x1_GameLoopState.current_event_id;
    unsigned long long now = (unsigned long long)zrt_clock_frame_count();

    (void)user;
    x1_SCRIPT_getSlot(0, &slot);
    if (id & 0x10000000)
        zdbg_text("Event scene ev%04d, entrance %d.", id & 0x0FFFFFFF, (int)x1_GameLoopState.entrance);
    else
        zdbg_text("Field place cf%04d, map %d, entrance %d.", id & 0x0FFFFFFF, (int)x1_GameLoopState.map_number,
                  (int)x1_GameLoopState.entrance);
    zdbg_text("The game is in %s%s. Scene script: %s.", game_mode_text(x1_GameLoopState.kind),
              x1_GameLoopState.kind == GAME_MODE_CF_MAIN && x1_GameLoopState.controlled_actor != 0
                  ? ", the player in control"
                  : "",
              slot.active != 0 ? slot.active : "none");
    zdbg_checkbox("details (mode and loop words)", &sFlagDetails);
    if (sFlagDetails)
        zdbg_text("mode %u, mode detail %u, sub id %u, loop flags 0x%08x", (unsigned int)x1_GameLoopState.kind,
                  (unsigned int)x1_GameLoopState.kindDetail, (unsigned int)x1_GameLoopState.event_sub_id,
                  (unsigned int)x1_GameLoopState.flags);
    zdbg_separator();

    for (i = 0; i < FLAG_AREA_BYTES; i++) {
        unsigned int b = x1_SaveData[FLAG_AREA_OFFSET + i];
        int bit = 0;

        while (b != 0) {
            if (b & 1) {
                total_set++;
                highest = (int)i * 8 + bit;
            }
            b >>= 1;
            bit++;
        }
    }
    if (total_set > 0)
        zdbg_text("%d story flags are set; the highest set is flag %d.", total_set, highest);
    else
        zdbg_text("No story flag is set.");
    zdbg_tooltip("The story flags are the bits of a 64 KiB area of the saved game (524288 flags) that the scripts "
                 "set and test. A flag has only a number.");
    zdbg_input_int("flag number##search", &sFlagSearch);
    if (sFlagSearch < 0)
        sFlagSearch = 0;
    if (sFlagSearch >= FLAG_AREA_BITS)
        sFlagSearch = FLAG_AREA_BITS - 1;
    zdbg_same_line();
    if (zdbg_button("show its page"))
        sFlagPage = sFlagSearch / FLAGS_PER_PAGE;
    zdbg_text_state(flag_get(sFlagSearch) ? ZDBG_STATE_GOOD : ZDBG_STATE_INACTIVE, "flag %d is %s", sFlagSearch,
                    flag_get(sFlagSearch) ? "set" : "clear");
    zdbg_input_int("page##page", &sFlagPage);
    if (sFlagPage < 0)
        sFlagPage = 0;
    if (sFlagPage >= FLAG_AREA_BITS / FLAGS_PER_PAGE)
        sFlagPage = FLAG_AREA_BITS / FLAGS_PER_PAGE - 1;
    zdbg_tooltip("A page shows 256 flags, # for a set flag and . for a clear one.");
    for (row = 0; row < FLAGS_PER_PAGE / 16; row++) {
        size_t used = 0;
        int base = sFlagPage * FLAGS_PER_PAGE + row * 16;

        used += (size_t)snprintf(line + used, sizeof(line) - used, "%6d ", base);
        for (col = 0; col < 16; col++) {
            int value = flag_get(base + col);

            page_set += value;
            used += (size_t)snprintf(line + used, sizeof(line) - used, "%c%s", value ? '#' : '.', col == 7 ? "  " : " ");
        }
        zdbg_text("%s", line);
    }
    zdbg_text("%d set on this page (flags %d to %d)", page_set, sFlagPage * FLAGS_PER_PAGE,
              sFlagPage * FLAGS_PER_PAGE + FLAGS_PER_PAGE - 1);
    zdbg_input_int("first flag of a number##fo", &sFlagField[0]);
    zdbg_input_int("flags in the number##fb", &sFlagField[1]);
    zdbg_tooltip("Scripts also keep counters in several flags in a row: this reads them as one number, the first "
                 "flag the lowest bit.");
    if (sFlagField[0] < 0)
        sFlagField[0] = 0;
    if (sFlagField[1] < 1)
        sFlagField[1] = 1;
    if (sFlagField[1] > 32)
        sFlagField[1] = 32;
    if (sFlagField[0] + sFlagField[1] <= FLAG_AREA_BITS)
        zdbg_text("their number is %d (0x%x)", x1_xglFlagsGet(sFlagField[0], sFlagField[1]),
                  (unsigned int)x1_xglFlagsGet(sFlagField[0], sFlagField[1]));
    zdbg_separator();

    zdbg_text("Changes of the story flags: %u since the session started, newest first (game frame %llu now)",
              sFlagLogTotal, now);
    zdbg_tooltip("Watched at every game turn, also while this panel is closed. A star marks the changes of the last "
                 "four seconds.");
    if (zdbg_begin_child("flaglog", 0, 120)) {
        unsigned int first = sFlagLogTotal > FLAG_LOG_SIZE ? sFlagLogTotal - FLAG_LOG_SIZE : 0;
        unsigned int n;

        for (n = sFlagLogTotal; n > first; n--) {
            const FlagChange *change = &sFlagLog[(n - 1) % FLAG_LOG_SIZE];

            zdbg_text("frame %llu: flag %d %s%s", change->frame, change->flag, change->value ? "set" : "cleared",
                      now - change->frame < 120 ? "  *" : "");
        }
        if (sFlagLogTotal == 0)
            zdbg_text_state(ZDBG_STATE_INACTIVE, "no change yet");
    }
    zdbg_end_child();
}

/* ---- Resource table ---- */

static const char *resource_kind(int state) {
    static const char *const names[] = {"model",  "map",    "motion", "motion (named)", "model (no joints)", "file",
                                        "effect", "joints", "enemy preset", "block", "movie", "texture"};

    if (state == GAME_RESOURCE_FREE)
        return "free";
    return state >= 0 && state < (int)(sizeof(names) / sizeof(names[0])) ? names[state] : "?";
}

/* The slots of the resource table in use: the watch value of the original's limit. */
static int resources_in_use(long long *bytes) {
    int slot;
    int loaded = 0;

    if (bytes != 0)
        *bytes = 0;
    for (slot = 0; slot < GAME_RESOURCE_COUNT; slot++) {
        if (x1_GameResource[slot].state != GAME_RESOURCE_FREE && x1_GameResource[slot].address != 0) {
            loaded++;
            if (bytes != 0)
                *bytes += x1_GameResource[slot].size;
        }
    }
    return loaded;
}

static double resource_slots_watch(void *user) {
    (void)user;
    return (double)resources_in_use(0);
}

static void draw_resources(void *user) {
    int slot;
    long long bytes;
    int loaded = resources_in_use(&bytes);
    char size[64];

    (void)user;
    zdbg_meter("Slots in use", (double)loaded, (double)GAME_RESOURCE_COUNT, ZDBG_UNIT_COUNT,
               loaded >= GAME_RESOURCE_COUNT     ? ZDBG_STATE_ERROR
               : loaded >= RESOURCE_SLOTS_WARNING ? ZDBG_STATE_WARNING
                                                  : ZDBG_STATE_GOOD);
    zdbg_tooltip("The original's table of loaded models, maps, motions and files has 128 slots and no more. Yellow "
                 "from 90 % on, red when it is full.");
    zdbg_format_value((double)bytes, ZDBG_UNIT_BYTES, size, sizeof(size));
    zdbg_text("%s loaded (the sizes as the original counted them)", size);
    if (!zdbg_begin_table("resources", 5, 0))
        return;
    zdbg_table_column("slot");
    zdbg_table_column("kind");
    zdbg_table_column("id");
    zdbg_table_column("size");
    zdbg_table_column("file");
    zdbg_table_headers();
    for (slot = 0; slot < GAME_RESOURCE_COUNT; slot++) {
        const GameResourceEntry *entry = &x1_GameResource[slot];
        const char *name;

        if (entry->state == GAME_RESOURCE_FREE || entry->address == 0)
            continue;
        zdbg_table_next_row();
        zdbg_table_next_column();
        zdbg_text("%d", slot);
        zdbg_table_next_column();
        zdbg_text("%s", resource_kind(entry->state));
        zdbg_table_next_column();
        zdbg_text("0x%x", (unsigned int)entry->handle);
        zdbg_tooltip("The id the game asked for the resource by: a file id or the id of a block made in memory.");
        zdbg_table_next_column();
        zdbg_format_value((double)entry->size, ZDBG_UNIT_BYTES, size, sizeof(size));
        zdbg_text("%s", size);
        zdbg_table_next_column();
        name = x1_GameResourceName(slot);
        if (name != 0 && name[0])
            zdbg_text("%s", name);
        else
            zdbg_text_state(ZDBG_STATE_INACTIVE, "no file name");
    }
    zdbg_end_table();
}

/* One developer panel: its id, English title, group and help. */
static void add_panel(const char *id, const char *title, const char *group, const char *help,
                      void (*draw)(void *user)) {
    ZdbgPanelDesc desc = {0};

    desc.id = id;
    desc.title_key = title;
    desc.group = group;
    desc.audience = ZDBG_FOR_DEVELOPER;
    desc.help_key = help;
    desc.draw = draw;
    zdbg_add_panel(&desc);
}

void x1_debug_panels_register(void) {
    ZdbgDetectorDesc detector = {0};
    ZdbgWatchDesc watch = {0};

    add_panel("x1.script_threads", "Script threads", ZDBG_GROUP_SCRIPTS,
              "The threads of the script machine: what each runs, what it waits for and since when.",
              draw_script_threads);
    add_panel("x1.script_debugger", "Script debugger", ZDBG_GROUP_SCRIPTS,
              "Stops the script machine at a method and shows a thread's calls, bytecode, locals and stack. The rest "
              "of the game goes on: the Speed panel holds the whole game.",
              draw_script_debugger);
    add_panel("x1.script_calls", "Script native calls", ZDBG_GROUP_SCRIPTS,
              "The calls that the scripts make into the game, recorded while this panel is open.", draw_script_trace);
    add_panel("x1.audio", "Audio", ZDBG_GROUP_SOUND,
              "The level of the mix, the streamed sounds and what each of the sound chip's 48 voices plays.",
              draw_audio);
    add_panel("x1.flags", "Event and flags", ZDBG_GROUP_STATE,
              "Where the game is, the story flags and their changes since the session started.", draw_flags);
    add_panel("x1.resources", "Resource table", ZDBG_GROUP_STATE,
              "The original's table of loaded resources (models, maps, motions, files), 128 slots.", draw_resources);

    /* Checks of the program's turn that only read: the flag changes, and the end of the native
     * call record once its panel is closed. */
    detector.id = "x1.flags.changes";
    detector.label_key = "Records the changes of the story flags for the Event and flags panel";
    detector.audience = ZDBG_FOR_DEVELOPER;
    detector.check = flags_track;
    zdbg_add_detector(&detector);
    detector.id = "x1.script_calls.record";
    detector.label_key = "Stops the record of native calls when its panel is closed";
    detector.check = trace_turn;
    zdbg_add_detector(&detector);

    watch.id = "x1.resource_slots";
    watch.label_key = "Resource table slots in use";
    watch.group = ZDBG_GROUP_STATE;
    watch.unit = ZDBG_UNIT_COUNT;
    watch.warn_at = RESOURCE_SLOTS_WARNING;
    watch.error_at = GAME_RESOURCE_COUNT;
    watch.limit = GAME_RESOURCE_COUNT;
    watch.get = resource_slots_watch;
    zdbg_add_watch(&watch);
}
