/* The game's panels of the debug overlay, drawn with the overlay's C calls (zohar/zdbg.h). */
#include "x1_debug_panels.h"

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

#include "zohar/za.h"
#include "zohar/zbc.h"
#include "zohar/zdbg_content.h"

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

#define COLOR_DIM 0xFFA0A0A0u
#define COLOR_GOOD 0xFF60E060u
#define COLOR_WARN 0xFF40C0FFu
#define COLOR_BAD 0xFF6060FFu

/* ---- Script threads ---- */

static const JThread *sSelected;

static void draw_script_threads(void *user) {
    const JThread *thread;
    int index = 0;
    int count = 0;
    int faulted = 0;

    (void)user;
    for (thread = x1_script_debug_first_thread(); thread != 0; thread = x1_script_debug_next_thread(thread)) {
        count++;
        if (thread->flags & JTHREAD_FLAG_FAULTED)
            faulted++;
    }
    zdbg_text("%d script threads, %d stopped by a guard, %u fault reports", count, faulted, x1_script_fault_count());
    if (x1_script_debug_stopped())
        zdbg_text_colored(COLOR_WARN, "the script machine is stopped (see the script debugger)");
    if (!zdbg_begin_table("threads", 8, 0))
        return;
    zdbg_table_column("#");
    zdbg_table_column("kind");
    zdbg_table_column("class");
    zdbg_table_column("method");
    zdbg_table_column("depth");
    zdbg_table_column("pc");
    zdbg_table_column("state");
    zdbg_table_column("flags");
    zdbg_table_headers();
    for (thread = x1_script_debug_first_thread(); thread != 0; thread = x1_script_debug_next_thread(thread), index++) {
        char text[96];
        int frame_index;
        const JavaMethod *method = x1_script_debug_current_method(thread, &frame_index);

        zdbg_table_next_row();
        zdbg_table_next_column();
        snprintf(text, sizeof(text), "%d##t%d", index, index);
        if (zdbg_selectable(text, thread == sSelected))
            sSelected = thread;
        zdbg_table_next_column();
        zdbg_text("%s", x1_script_debug_kind_name(thread->kind));
        zdbg_table_next_column();
        /* The class of the running method, which differs from the object's class for an inherited one. */
        zdbg_text("%s", method != 0 ? x1_script_debug_class_name(method) : x1_script_debug_object_class(thread));
        zdbg_table_next_column();
        zdbg_text("%s", x1_script_debug_method_name(method));
        zdbg_table_next_column();
        zdbg_text("%d", thread->frame_depth);
        zdbg_table_next_column();
        if (frame_index >= 0)
            zdbg_text("%u", (unsigned int)thread->frames[frame_index].pc);
        else
            zdbg_text("-");
        zdbg_table_next_column();
        x1_script_debug_state_text(thread, text, sizeof(text));
        zdbg_text("%s", text);
        zdbg_table_next_column();
        zdbg_text("%02x", thread->flags);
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
            zdbg_text_colored(COLOR_WARN, "=> %5u  %-14s %s", (unsigned int)starts[i], in.known ? in.name : "??", operands);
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
    zdbg_text("breakpoint (method name or Class.method):");
    zdbg_input_text("##break", sBreakInput, sizeof(sBreakInput));
    if (zdbg_button("set"))
        x1_script_debug_set_break(sBreakInput);
    zdbg_same_line();
    if (zdbg_button("clear")) {
        sBreakInput[0] = 0;
        x1_script_debug_set_break("");
    }
    zdbg_same_line();
    zdbg_text("active: '%s', hits: %u", x1_script_debug_break(), x1_script_debug_hit_count());
    zdbg_separator();
    if (stopped) {
        zdbg_text_colored(COLOR_WARN, "STOPPED: no script thread advances, the game goes on drawing");
        if (zdbg_button("resume"))
            x1_script_debug_resume();
        zdbg_same_line();
        if (zdbg_button("step one frame"))
            x1_script_debug_step_frame();
    } else {
        zdbg_text_colored(COLOR_GOOD, "running");
        if (zdbg_button("stop"))
            x1_script_debug_pause();
    }
    zdbg_text_colored(COLOR_DIM, "a stop is between frames: a thread that waits is inside a native call");
    zdbg_separator();

    thread = x1_script_debug_stopped_thread();
    if (thread == 0 && sSelected != 0 && x1_script_debug_thread_valid(sSelected))
        thread = sSelected;
    if (thread == 0) {
        zdbg_text("no thread: select one in the thread list, or set a breakpoint");
        return;
    }
    method = x1_script_debug_current_method(thread, &frame_index);
    x1_script_debug_state_text(thread, text, sizeof(text));
    zdbg_text("thread %s of %s: %s", x1_script_debug_kind_name(thread->kind), x1_script_debug_object_class(thread), text);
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

/* ---- Native call trace ---- */

static int sTracePaused;
static unsigned int sTraceFrozen;
static int sTraceOn = 1;
static int sTraceStarted;
static char sTraceFilter[48];

static void draw_script_trace(void *user) {
    unsigned int total;
    unsigned int serial;
    unsigned int first;
    int shown = 0;

    (void)user;
    if (!sTraceStarted) {
        x1_SCRIPT_traceNatives(1);
        sTraceStarted = 1;
    }
    {
        bool record = sTraceOn != 0;

        if (zdbg_checkbox("record##rec", &record)) {
            sTraceOn = record;
            x1_SCRIPT_traceNatives(sTraceOn);
        }
    }
    zdbg_same_line();
    {
        bool paused = sTracePaused != 0;

        if (zdbg_checkbox("pause the view", &paused)) {
            sTracePaused = paused;
            sTraceFrozen = x1_script_trace_total();
        }
    }
    zdbg_same_line();
    if (zdbg_button("clear")) {
        x1_script_trace_clear();
        sTraceFrozen = 0;
    }
    zdbg_input_text("filter##f", sTraceFilter, sizeof(sTraceFilter));
    total = sTracePaused ? sTraceFrozen : x1_script_trace_total();
    zdbg_text("%u calls since the start, the last %d are kept%s", x1_script_trace_total(), X1_SCRIPT_TRACE_SIZE,
              sTracePaused ? " (view paused)" : "");
    if (!zdbg_begin_child("calls", 0, 0)) {
        zdbg_end_child();
        return;
    }
    first = total > X1_SCRIPT_TRACE_SIZE ? total - X1_SCRIPT_TRACE_SIZE : 0;
    for (serial = first; serial < total; serial++) {
        const X1ScriptTraceEntry *entry = x1_script_trace_get(serial);
        char line[320];

        if (entry == 0)
            continue;
        x1_script_trace_format(entry, line, sizeof(line));
        if (sTraceFilter[0] != 0 && strstr(line, sTraceFilter) == 0)
            continue;
        if (entry->bound)
            zdbg_text("%5u f%-5u %s", entry->serial, entry->frame, line);
        else
            zdbg_text_colored(COLOR_WARN, "%5u f%-5u %s", entry->serial, entry->frame, line);
        shown++;
    }
    if (shown == 0)
        zdbg_text_colored(COLOR_DIM, "no calls");
    if (!sTracePaused)
        zdbg_scroll_to_end_if_at_end();
    zdbg_end_child();
}

/* ---- Audio ---- */

static float sPeakHold[2];
static float sPeakHistory[120];
static int sPeakNext;
static int sOnlyActive = 1;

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
    snprintf(text, sizeof(text), "%s %6.1f dB  (hold %.0f%%)", side, (double)db, (double)(*hold * 100.0f));
    zdbg_progress_bar(level > 1.0f ? 1.0f : level, 0, text);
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
        zdbg_text("the sound driver has no voice bank");
        return;
    }
    voices = za_bank_voice_count(bank);
    za_bank_take_peak(bank, &peak[0], &peak[1]);
    peak_bar("L", peak[0], &sPeakHold[0]);
    peak_bar("R", peak[1], &sPeakHold[1]);
    sPeakHistory[sPeakNext] = (float)(peak[0] > peak[1] ? peak[0] : peak[1]) / 32768.0f;
    sPeakNext = (sPeakNext + 1) % 120;
    zdbg_plot_lines("peak##hist", sPeakHistory, 120, sPeakNext, 0.0f, 1.0f, 40.0f);
    zdbg_text("%llu frames mixed", (unsigned long long)za_bank_frames_rendered(bank));
    for (stream = 0; stream < ZA_PCM_STREAMS; stream++) {
        ZaPcmStreamInfo info;

        za_pcm_stream_info(bank, stream, &info);
        zdbg_text("stream %d: %s, %d frames queued, volume %d / %d", stream, info.pulled ? "pulled" : "ring buffer",
                  info.queued, (int)info.volume_left, (int)info.volume_right);
    }
    for (v = 0; v < voices; v++) {
        ZaVoiceInfo info;

        za_voice_info(bank, v, &info);
        if (info.active)
            active++;
    }
    zdbg_text("%d of %d voices playing", active, voices);
    if (zdbg_checkbox("only the active voices", &only_active))
        sOnlyActive = only_active;
    if (!zdbg_begin_table("voices", 8, 0))
        return;
    zdbg_table_column("voice");
    zdbg_table_column("state");
    zdbg_table_column("envelope");
    zdbg_table_column("pitch");
    zdbg_table_column("vol L");
    zdbg_table_column("vol R");
    zdbg_table_column("block");
    zdbg_table_column("sample");
    zdbg_table_headers();
    for (v = 0; v < voices; v++) {
        ZaVoiceInfo info;
        char text[48];

        za_voice_info(bank, v, &info);
        if (sOnlyActive && !info.active && info.phase == ZA_PHASE_OFF)
            continue;
        zdbg_table_next_row();
        zdbg_table_next_column();
        zdbg_text("%d", v);
        zdbg_table_next_column();
        zdbg_text("%s", info.active ? phase_name(info.phase) : "idle");
        zdbg_table_next_column();
        snprintf(text, sizeof(text), "%04x", (unsigned int)info.envelope);
        zdbg_push_id(v);
        zdbg_progress_bar((float)info.envelope / (float)ZA_ENVELOPE_MAX, 70.0f, text);
        zdbg_pop_id();
        zdbg_table_next_column();
        zdbg_text("%04x (%.2fx)", (unsigned int)info.pitch, (double)info.pitch / (double)ZA_PITCH_UNITY);
        zdbg_table_next_column();
        zdbg_text("%d", (int)info.volume_left);
        zdbg_table_next_column();
        zdbg_text("%d", (int)info.volume_right);
        zdbg_table_next_column();
        zdbg_text("%06x +%d", (unsigned int)info.block_address, info.sample_index);
        zdbg_table_next_column();
        zdbg_text("%d", (int)info.sample);
    }
    zdbg_end_table();
}

/* ---- Events and flags ---- */

typedef struct FlagChange {
    unsigned int frame;
    int flag;
    int value;
} FlagChange;

static unsigned char sFlagCopy[FLAG_AREA_BYTES];
static int sFlagCopyValid;
static FlagChange sFlagLog[FLAG_LOG_SIZE];
static unsigned int sFlagLogTotal;
static unsigned int sFlagDraws;
static int sFlagPage;
static int sFlagSearch;
static int sFlagField[2] = {0, 1};

/* Finds the flags that changed since the last look and logs them. */
static void flags_track(void) {
    const unsigned char *now = &x1_SaveData[FLAG_AREA_OFFSET];
    int byte;

    sFlagDraws++;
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

                change->frame = sFlagDraws;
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

static void draw_flags(void *user) {
    int total_set = 0;
    int row;
    int col;
    int page_set = 0;
    unsigned int i;
    char line[160];
    X1ScriptSlotInfo slot;

    (void)user;
    flags_track();

    x1_SCRIPT_getSlot(0, &slot);
    zdbg_text("scene id %d (%s), sub id %u", x1_GameLoopState.current_event_id & 0x0FFFFFFF,
              (x1_GameLoopState.current_event_id & 0x10000000) ? "event scene" : "field place",
              (unsigned int)x1_GameLoopState.event_sub_id);
    zdbg_text("map number %d, entrance %d, mode %u, loop flags %08x", (int)x1_GameLoopState.map_number,
              (int)x1_GameLoopState.entrance, (unsigned int)x1_GameLoopState.kind, (unsigned int)x1_GameLoopState.flags);
    zdbg_text("script class: %s", slot.active != 0 ? slot.active : "none");
    zdbg_separator();

    for (i = 0; i < FLAG_AREA_BYTES; i++) {
        unsigned int b = x1_SaveData[FLAG_AREA_OFFSET + i];

        while (b != 0) {
            total_set += (int)(b & 1);
            b >>= 1;
        }
    }
    zdbg_text("%d of %d flags are set", total_set, FLAG_AREA_BITS);
    zdbg_input_int("flag number##search", &sFlagSearch);
    if (sFlagSearch < 0)
        sFlagSearch = 0;
    if (sFlagSearch >= FLAG_AREA_BITS)
        sFlagSearch = FLAG_AREA_BITS - 1;
    zdbg_same_line();
    if (zdbg_button("go to"))
        sFlagPage = sFlagSearch / FLAGS_PER_PAGE;
    zdbg_text("flag %d is %d", sFlagSearch, flag_get(sFlagSearch));
    zdbg_input_int("page##page", &sFlagPage);
    if (sFlagPage < 0)
        sFlagPage = 0;
    if (sFlagPage >= FLAG_AREA_BITS / FLAGS_PER_PAGE)
        sFlagPage = FLAG_AREA_BITS / FLAGS_PER_PAGE - 1;
    for (row = 0; row < FLAGS_PER_PAGE / 16; row++) {
        size_t used = 0;
        int base = sFlagPage * FLAGS_PER_PAGE + row * 16;

        used += (size_t)snprintf(line + used, sizeof(line) - used, "%5d ", base);
        for (col = 0; col < 16; col++) {
            int value = flag_get(base + col);

            page_set += value;
            used += (size_t)snprintf(line + used, sizeof(line) - used, "%c%s", value ? '#' : '.', col == 7 ? "  " : " ");
        }
        zdbg_text("%s", line);
    }
    zdbg_text("%d set on this page (the page covers %d to %d)", page_set, sFlagPage * FLAGS_PER_PAGE,
              sFlagPage * FLAGS_PER_PAGE + FLAGS_PER_PAGE - 1);
    zdbg_input_int("field: first bit##fo", &sFlagField[0]);
    zdbg_input_int("field: bits##fb", &sFlagField[1]);
    if (sFlagField[0] < 0)
        sFlagField[0] = 0;
    if (sFlagField[1] < 1)
        sFlagField[1] = 1;
    if (sFlagField[1] > 32)
        sFlagField[1] = 32;
    if (sFlagField[0] + sFlagField[1] <= FLAG_AREA_BITS)
        zdbg_text("value %d (0x%x)", x1_xglFlagsGet(sFlagField[0], sFlagField[1]),
                  (unsigned int)x1_xglFlagsGet(sFlagField[0], sFlagField[1]));
    zdbg_separator();

    zdbg_text("changes of the last frames (%u since the panel opened)", sFlagLogTotal);
    if (zdbg_begin_child("flaglog", 0, 120)) {
        unsigned int first = sFlagLogTotal > FLAG_LOG_SIZE ? sFlagLogTotal - FLAG_LOG_SIZE : 0;
        unsigned int n;

        for (n = sFlagLogTotal; n > first; n--) {
            const FlagChange *change = &sFlagLog[(n - 1) % FLAG_LOG_SIZE];

            zdbg_text("frame %u: flag %d -> %d%s", change->frame, change->flag, change->value,
                      sFlagDraws - change->frame < 120 ? "  *" : "");
        }
        if (sFlagLogTotal == 0)
            zdbg_text_colored(COLOR_DIM, "no change yet");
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

static void draw_resources(void *user) {
    int slot;
    int loaded = 0;
    long long bytes = 0;

    (void)user;
    for (slot = 0; slot < GAME_RESOURCE_COUNT; slot++) {
        if (x1_GameResource[slot].state != GAME_RESOURCE_FREE && x1_GameResource[slot].address != 0) {
            loaded++;
            bytes += x1_GameResource[slot].size;
        }
    }
    zdbg_text("%d of %d slots loaded, %.2f MiB (sizes as the original counted them)", loaded, GAME_RESOURCE_COUNT,
              (double)bytes / 1048576.0);
    if (!zdbg_begin_table("resources", 5, 0))
        return;
    zdbg_table_column("slot");
    zdbg_table_column("kind");
    zdbg_table_column("id");
    zdbg_table_column("size KiB");
    zdbg_table_column("file");
    zdbg_table_headers();
    for (slot = 0; slot < GAME_RESOURCE_COUNT; slot++) {
        const GameResourceEntry *entry = &x1_GameResource[slot];

        if (entry->state == GAME_RESOURCE_FREE || entry->address == 0)
            continue;
        zdbg_table_next_row();
        zdbg_table_next_column();
        zdbg_text("%d", slot);
        zdbg_table_next_column();
        zdbg_text("%s", resource_kind(entry->state));
        zdbg_table_next_column();
        zdbg_text("%x", (unsigned int)entry->handle);
        zdbg_table_next_column();
        zdbg_text("%.1f", (double)entry->size / 1024.0);
        zdbg_table_next_column();
        zdbg_text("%s", x1_GameResourceName(slot));
    }
    zdbg_end_table();
}

/* One developer panel: its id, English title and group. */
static void add_panel(const char *id, const char *title, const char *group, void (*draw)(void *user)) {
    ZdbgPanelDesc desc = {0};

    desc.id = id;
    desc.title_key = title;
    desc.group = group;
    desc.audience = ZDBG_FOR_DEVELOPER;
    desc.draw = draw;
    zdbg_add_panel(&desc);
}

void x1_debug_panels_register(void) {
    add_panel("x1.script_threads", "Script threads", ZDBG_GROUP_SCRIPTS, draw_script_threads);
    add_panel("x1.script_debugger", "Script debugger", ZDBG_GROUP_SCRIPTS, draw_script_debugger);
    add_panel("x1.script_calls", "Script native calls", ZDBG_GROUP_SCRIPTS, draw_script_trace);
    add_panel("x1.audio", "Audio", ZDBG_GROUP_SOUND, draw_audio);
    add_panel("x1.flags", "Event and flags", ZDBG_GROUP_STATE, draw_flags);
    add_panel("x1.resources", "Resource table", ZDBG_GROUP_STATE, draw_resources);
}
