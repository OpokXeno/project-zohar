/* The script panels of the debug overlay, drawn from a game's script inspection table. See
 * zohar/zscript_inspect.h. */
#include "zohar/zscript_inspect.h"

#include "zohar/zdbg.h"
#include "zohar/zdbg_content.h"
#include "zohar/zrt.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {

/* What the threads panel saw of each thread: its state text and the game frame it last changed,
 * so that a wait can be shown with its age. Kept while the panel is drawn. */
constexpr int kThreadSeenMax = 128;
/* The disassembly shows this many instructions before the current one and after it. */
constexpr int kListingBefore = 6;
constexpr int kListingAfter = 8;
/* The panel shows at most this many locals and frames of a call stack. */
constexpr int kLocalsShown = 64;
constexpr int kStackLevelsShown = 12;
/* The calls panel keeps the last this many lines. */
constexpr unsigned kTraceLines = 256;

struct ThreadSeen {
    ZscriptThread thread;
    char state[64];
    unsigned long long since;
    int fresh; /* the panel has not seen the state change: the age counts from the first look */
};

struct TraceLine {
    unsigned long long frame;
    bool implemented;
    char text[200];
};

struct State {
    ZscriptInspect table = {};
    std::string prefix;

    /* Threads */
    ZscriptThread selected = nullptr;
    bool thread_details = false;
    ThreadSeen seen[kThreadSeenMax] = {};
    int seen_count = 0;

    /* Debugger */
    char break_input[96] = {};
    bool break_init = false;

    /* Calls */
    TraceLine lines[kTraceLines] = {};
    unsigned line_total = 0;
    unsigned seen_serial = 0; /* the machine's call serial copied up to */
    bool record = true;       /* the reader wants the calls recorded while the panel is open */
    bool drawn = false;       /* the panel was drawn since the last turn */
    bool on = false;          /* the panel turned the record on */
    bool paused = false;
    bool hide_idle = true;
    char filter[48] = {};
    std::vector<std::string> idle_patterns; /* "System.sleep(" */
    std::string idle_help;
};

State *gState = nullptr;

ThreadSeen *thread_seen(State &s, ZscriptThread thread, const char *state, unsigned long long frame) {
    for (int i = 0; i < s.seen_count; i++) {
        if (s.seen[i].thread == thread) {
            if (std::strcmp(s.seen[i].state, state) != 0) {
                std::snprintf(s.seen[i].state, sizeof(s.seen[i].state), "%s", state);
                s.seen[i].since = frame;
                s.seen[i].fresh = 0;
            }
            return &s.seen[i];
        }
    }
    if (s.seen_count == kThreadSeenMax)
        s.seen_count = 0; /* a new scene's threads: start over */
    ThreadSeen *entry = &s.seen[s.seen_count++];
    entry->thread = thread;
    std::snprintf(entry->state, sizeof(entry->state), "%s", state);
    entry->since = frame;
    entry->fresh = 1;
    return entry;
}

/* A duration of game frames in words: "12 frames" or "4.2 s (126 frames)". Minutes from two
 * minutes on, counted at the frame rate rounded up. */
void frames_text(const State &s, unsigned long long frames, char *text, size_t size) {
    double rate = s.table.frames_per_second > 0 ? s.table.frames_per_second : 30.0;
    unsigned long long two_minutes = (unsigned long long)std::ceil(rate) * 120ull;

    if (frames < 60)
        std::snprintf(text, size, "%llu frames", frames);
    else if (frames < two_minutes)
        std::snprintf(text, size, "%.1f s (%llu frames)", (double)frames / rate, frames);
    else
        std::snprintf(text, size, "%.1f min (%llu frames)", (double)frames / rate / 60.0, frames);
}

bool read_thread(const State &s, ZscriptThread thread, ZscriptThreadInfo *info) {
    *info = ZscriptThreadInfo{};
    info->kind = "?";
    std::snprintf(info->object_class, sizeof(info->object_class), "?");
    std::snprintf(info->method_class, sizeof(info->method_class), "?");
    std::snprintf(info->method, sizeof(info->method), "?");
    info->position = -1;
    if (s.table.thread_info == nullptr || !s.table.thread_info(s.table.user, thread, info))
        return false;
    if (info->kind == nullptr)
        info->kind = "?";
    return true;
}

/* ---- Script threads ---- */

void draw_threads(void *) {
    State &s = *gState;
    const ZscriptInspect &t = s.table;
    int index = 0;
    int count = 0, faulted = 0, running = 0, waiting = 0, idle = 0, done = 0;
    unsigned long long now = (unsigned long long)zrt_clock_frame_count();
    unsigned errors = t.error_count != nullptr ? t.error_count(t.user) : 0;
    ZscriptThreadInfo info;

    for (ZscriptThread thread = t.first_thread(t.user); thread != nullptr; thread = t.next_thread(t.user, thread)) {
        count++;
        if (!read_thread(s, thread, &info))
            continue;
        switch (info.state) {
        case ZSCRIPT_THREAD_FAULTED: faulted++; break;
        case ZSCRIPT_THREAD_DONE: done++; break;
        case ZSCRIPT_THREAD_IDLE: idle++; break;
        case ZSCRIPT_THREAD_WAITING: waiting++; break;
        default: running++; break;
        }
    }
    zdbg_text("%d script threads: %d running, %d waiting, %d idle, %d finished.", count, running, waiting, idle, done);
    zdbg_tooltip("The scripts of the scene run as threads of the game's script machine. Idle threads wait to be "
                 "started; waiting ones wait for frames, a window, an actor, a signal or another thread.");
    if (faulted > 0 || errors > 0) {
        const char *last = t.last_error != nullptr ? t.last_error(t.user) : nullptr;

        zdbg_text_state(ZDBG_STATE_ERROR, "%d stopped by an error; %u error reports since the start.", faulted, errors);
        if (last != nullptr && last[0])
            zdbg_text_wrapped("Last error: %s", last);
    } else {
        zdbg_text_state(ZDBG_STATE_GOOD, "No thread stopped by an error.");
    }
    if (t.stopped(t.user))
        zdbg_text_state(ZDBG_STATE_WARNING, "The script machine is stopped by the script debugger: no thread advances.");
    zdbg_checkbox("details (depth, program counter, flags)", &s.thread_details);
    if (!zdbg_begin_table("threads", s.thread_details ? 9 : 6, 0))
        return;
    zdbg_table_column("#");
    zdbg_table_column("kind");
    zdbg_table_column("class");
    zdbg_table_column("method");
    zdbg_table_column("state");
    zdbg_table_column("for");
    if (s.thread_details) {
        zdbg_table_column("depth");
        zdbg_table_column("pc");
        zdbg_table_column("flags");
    }
    zdbg_table_headers();
    for (ZscriptThread thread = t.first_thread(t.user); thread != nullptr;
         thread = t.next_thread(t.user, thread), index++) {
        char age[64];
        bool faulted_now;
        ZdbgState state;

        read_thread(s, thread, &info);
        faulted_now = info.state == ZSCRIPT_THREAD_FAULTED;
        const ThreadSeen *seen = thread_seen(s, thread, info.state_text, now);
        state = faulted_now ? ZDBG_STATE_ERROR
                : info.state == ZSCRIPT_THREAD_DONE || info.state == ZSCRIPT_THREAD_IDLE ? ZDBG_STATE_INACTIVE
                                                                                           : ZDBG_STATE_PLAIN;
        zdbg_table_next_row();
        zdbg_table_next_column();
        std::snprintf(age, sizeof(age), "%d##t%d", index, index);
        if (zdbg_selectable(age, thread == s.selected))
            s.selected = thread;
        zdbg_tooltip("Select the thread to see it in the script debugger.");
        zdbg_table_next_column();
        zdbg_text("%s", info.kind);
        zdbg_table_next_column();
        /* The class of the running method, which differs from the object's class for an inherited
         * one. A system thread has no object. */
        if (info.has_method)
            zdbg_text("%s", info.method_class);
        else if (!info.has_object)
            zdbg_text_state(ZDBG_STATE_INACTIVE, "(no object)");
        else
            zdbg_text("%s", info.object_class);
        zdbg_table_next_column();
        if (info.has_method)
            zdbg_text("%s", info.method);
        else
            zdbg_text_state(ZDBG_STATE_INACTIVE, "none");
        zdbg_table_next_column();
        zdbg_text_state(state, "%s", faulted_now ? "stopped by an error" : info.state_text);
        if (faulted_now)
            zdbg_tooltip("A guard of the script machine stopped this thread: the scene may not go on. The panel's "
                         "first lines give the last error.");
        zdbg_table_next_column();
        frames_text(s, now - seen->since, age, sizeof(age));
        zdbg_text_state(seen->fresh ? ZDBG_STATE_INACTIVE : ZDBG_STATE_PLAIN, "%s%s", seen->fresh ? "at least " : "",
                        age);
        zdbg_tooltip("How long the thread has been in this state, in game frames. \"At least\": the state has not "
                     "changed since the panel was opened.");
        if (s.thread_details) {
            zdbg_table_next_column();
            zdbg_text("%d", info.depth);
            zdbg_table_next_column();
            if (info.position >= 0)
                zdbg_text("%u", (unsigned int)info.position);
            else
                zdbg_text("-");
            zdbg_table_next_column();
            zdbg_text("0x%02x", info.raw_flags);
        }
    }
    zdbg_end_table();
}

/* ---- Script debugger ---- */

void draw_listing(const State &s, ZscriptThread thread) {
    const ZscriptInspect &t = s.table;
    ZscriptLine lines[kListingBefore + kListingAfter + 1];
    char note[128] = "";
    int count = 0;

    if (t.disassemble != nullptr)
        count = t.disassemble(t.user, thread, kListingBefore, kListingAfter, lines,
                              (int)(sizeof(lines) / sizeof(lines[0])), note, sizeof(note));
    if (count <= 0) {
        zdbg_text("%s", note[0] ? note : "no code to show");
        return;
    }
    for (int i = 0; i < count; i++) {
        if (lines[i].current)
            zdbg_text_state(ZDBG_STATE_WARNING, "=> %5u  %-14s %s", (unsigned int)lines[i].position, lines[i].name,
                            lines[i].operands);
        else
            zdbg_text("   %5u  %-14s %s", (unsigned int)lines[i].position, lines[i].name, lines[i].operands);
    }
}

void draw_slots(const State &s, ZscriptThread thread) {
    const ZscriptInspect &t = s.table;
    int locals = 0;
    int stack = 0;
    char text[160];

    if (t.frame_slots == nullptr || t.slot_text == nullptr || !t.frame_slots(t.user, thread, &locals, &stack))
        return;
    if (zdbg_collapsing_header("locals", 1)) {
        for (int i = 0; i < locals && i < kLocalsShown; i++) {
            t.slot_text(t.user, thread, ZSCRIPT_LOCALS, i, text, sizeof(text));
            zdbg_text("  [%d] %s", i, text);
        }
    }
    if (zdbg_collapsing_header("operand stack", 1)) {
        if (stack <= 0)
            zdbg_text("  empty");
        for (int i = 0; i < stack; i++) {
            t.slot_text(t.user, thread, ZSCRIPT_STACK, i, text, sizeof(text));
            zdbg_text("  (%d) %s", i + 1, text);
        }
    }
}

void draw_debugger(void *) {
    State &s = *gState;
    const ZscriptInspect &t = s.table;
    bool stopped = t.stopped(t.user);
    const char *name = t.break_name(t.user);
    ZscriptThread thread;
    ZscriptThreadInfo info;

    if (!s.break_init) {
        std::snprintf(s.break_input, sizeof(s.break_input), "%s", name != nullptr ? name : "");
        s.break_init = true;
    }
    zdbg_text("Breakpoint: a method name, or Class.method");
    zdbg_tooltip("The script machine stops when a thread is about to run this method. The class is matched by its "
                 "whole name or by its last part.");
    zdbg_input_text("##break", s.break_input, sizeof(s.break_input));
    if (zdbg_button("set"))
        t.set_break(t.user, s.break_input);
    zdbg_same_line();
    if (zdbg_button("clear")) {
        s.break_input[0] = 0;
        t.set_break(t.user, "");
    }
    zdbg_same_line();
    name = t.break_name(t.user);
    if (name != nullptr && name[0])
        zdbg_text("set: %s, met %u times", name, t.break_hits(t.user));
    else
        zdbg_text_state(ZDBG_STATE_INACTIVE, "no breakpoint");
    zdbg_separator();
    if (stopped) {
        zdbg_text_state(ZDBG_STATE_WARNING, "Stopped: no script thread advances. The game goes on drawing.");
        if (zdbg_button("resume"))
            t.resume(t.user);
        zdbg_same_line();
        if (zdbg_button("run the scripts one frame"))
            t.step(t.user);
        zdbg_tooltip("Lets every script thread run one game frame and stops again. The rest of the game never "
                     "stopped: to hold the whole game, use the Speed panel.");
    } else {
        zdbg_text_state(ZDBG_STATE_GOOD, "Running.");
        if (zdbg_button("stop"))
            t.stop(t.user);
    }
    zdbg_text_state(ZDBG_STATE_INACTIVE, "A stop comes between frames: a thread that waits is inside a native call.");
    zdbg_separator();

    thread = t.stopped_thread(t.user);
    if (thread == nullptr && s.selected != nullptr && t.thread_valid(t.user, s.selected))
        thread = s.selected;
    if (thread == nullptr) {
        zdbg_text("No thread to show: select one in the Script threads panel, or set a breakpoint.");
        return;
    }
    read_thread(s, thread, &info);
    zdbg_text("A %s thread of %s: %s", info.kind, info.object_class, info.state_text);
    zdbg_text("in %s.%s, depth %d", info.method_class, info.method, info.depth);
    if (zdbg_collapsing_header("call stack", 1)) {
        for (int level = info.depth - 1; level >= 0 && level >= info.depth - kStackLevelsShown; level--) {
            ZscriptFrameInfo frame = {};

            std::snprintf(frame.method_class, sizeof(frame.method_class), "?");
            std::snprintf(frame.method, sizeof(frame.method), "?");
            if (t.frame_info != nullptr)
                t.frame_info(t.user, thread, level, &frame);
            zdbg_text("  %d: %s.%s at %u", level, frame.method_class, frame.method, (unsigned int)frame.position);
        }
        if (info.depth == 0)
            zdbg_text("  no frame yet");
        else if (info.callee[0])
            zdbg_text("  waiting in %s", info.callee);
    }
    if (zdbg_collapsing_header("disassembly", 1))
        draw_listing(s, thread);
    draw_slots(s, thread);
}

/* ---- Native call trace ----
 *
 * The machine records the calls only while this panel is open: the panel turns the record on
 * when it is drawn, and a check of the program's turn turns it off again on the first turn the
 * panel was not drawn. The panel copies the new calls into its own list each time it is drawn,
 * with the game frame they were seen at, and leaves out the idle calls (a script that sleeps or
 * waits for a window signal makes one every frame) unless asked. */

bool trace_idle(const State &s, const char *line) {
    for (const std::string &pattern : s.idle_patterns) {
        if (std::strstr(line, pattern.c_str()) != nullptr)
            return true;
    }
    return false;
}

/* Copies the calls made since the last look into the panel's list. */
void trace_collect(State &s) {
    const ZscriptInspect &t = s.table;
    unsigned total = t.trace_total(t.user);
    unsigned long long now = (unsigned long long)zrt_clock_frame_count();

    if (total < s.seen_serial) /* cleared */
        s.seen_serial = 0;
    if (total - s.seen_serial > t.trace_kept)
        s.seen_serial = total - t.trace_kept;
    for (unsigned serial = s.seen_serial; serial < total; serial++) {
        char text[sizeof(s.lines[0].text)];
        bool implemented = true;

        if (!t.trace_line(t.user, serial, text, sizeof(text), &implemented))
            continue;
        if (s.hide_idle && trace_idle(s, text))
            continue;
        TraceLine *line = &s.lines[s.line_total % kTraceLines];
        line->frame = now;
        line->implemented = implemented;
        std::snprintf(line->text, sizeof(line->text), "%s", text);
        s.line_total++;
    }
    s.seen_serial = total;
}

/* The program's turn: the record stops when the panel was not drawn since the last turn. */
void trace_turn(void *, const ZdbgDetectorContext *) {
    State &s = *gState;

    if (s.on && !s.drawn) {
        s.table.trace_enable(s.table.user, false);
        s.on = false;
    }
    s.drawn = false;
}

void draw_calls(void *) {
    State &s = *gState;
    const ZscriptInspect &t = s.table;
    int shown = 0;

    s.drawn = true;
    zdbg_checkbox("record##rec", &s.record);
    zdbg_tooltip("Records the calls the scripts make into the game while this panel is open. Closing the panel "
                 "stops the record, which costs a little time for every call.");
    if (s.record && !s.on) {
        t.trace_enable(t.user, true);
        s.on = true;
        s.seen_serial = t.trace_total(t.user);
    } else if (!s.record && s.on) {
        t.trace_enable(t.user, false);
        s.on = false;
    }
    if (!s.idle_patterns.empty()) {
        zdbg_same_line();
        zdbg_checkbox("hide idle calls", &s.hide_idle);
        zdbg_tooltip(s.idle_help.c_str());
    }
    zdbg_same_line();
    zdbg_checkbox("pause the view", &s.paused);
    zdbg_tooltip("Keeps the list as it is while the calls go on being recorded.");
    zdbg_same_line();
    if (zdbg_button("clear")) {
        t.trace_clear(t.user);
        s.seen_serial = 0;
        s.line_total = 0;
    }
    if (!s.paused)
        trace_collect(s);
    zdbg_input_text("filter##f", s.filter, sizeof(s.filter));
    zdbg_tooltip("Shows only the calls whose text holds this word: a class, a method or a value.");
    zdbg_text("%u calls since the record started, %u in the list (the last %u are kept)%s", t.trace_total(t.user),
              s.line_total, kTraceLines, s.paused ? ", view paused" : "");
    zdbg_text_state(ZDBG_STATE_INACTIVE, "game frame, then the call; yellow: a call the port does not implement");
    if (!zdbg_begin_child("calls", 0, 0)) {
        zdbg_end_child();
        return;
    }
    unsigned first = s.line_total > kTraceLines ? s.line_total - kTraceLines : 0;
    for (unsigned n = first; n < s.line_total; n++) {
        const TraceLine *line = &s.lines[n % kTraceLines];

        if (s.filter[0] != 0 && std::strstr(line->text, s.filter) == nullptr)
            continue;
        if (line->implemented)
            zdbg_text("frame %-7llu %s", line->frame, line->text);
        else
            zdbg_text_state(ZDBG_STATE_WARNING, "frame %-7llu %s", line->frame, line->text);
        shown++;
    }
    if (shown == 0)
        zdbg_text_state(ZDBG_STATE_INACTIVE, "no calls");
    if (!s.paused)
        zdbg_scroll_to_end_if_at_end();
    zdbg_end_child();
}

/* "Leaves out A, B and C: ..." for the idle calls' switch. */
std::string idle_help_text(const std::vector<std::string> &names) {
    std::string text = "Leaves out ";

    for (size_t i = 0; i < names.size(); i++) {
        if (i > 0)
            text += i + 1 == names.size() ? " and " : ", ";
        text += names[i];
    }
    text += names.size() == 1 ? ": a script that waits makes it every frame, and it would push the other calls out "
                                "of the list."
                              : ": a script that waits makes one of them every frame, and they would push the other "
                                "calls out of the list.";
    return text;
}

void add_panel(const std::string &id, const char *title, const char *help, void (*draw)(void *)) {
    ZdbgPanelDesc desc = {};

    desc.id = id.c_str();
    desc.title_key = title;
    desc.group = ZDBG_GROUP_SCRIPTS;
    desc.audience = ZDBG_FOR_DEVELOPER;
    desc.help_key = help;
    desc.draw = draw;
    zdbg_add_panel(&desc);
}

} // namespace

void zscript_inspect_register(const char *prefix, const ZscriptInspect *table) {
    static State state;
    std::vector<std::string> idle_names;

    /* A record left on by the panels of the table being replaced ends first. */
    if (gState != nullptr && gState->on && gState->table.trace_enable != nullptr)
        gState->table.trace_enable(gState->table.user, false);
    state = State{};
    gState = &state;
    state.table = *table;
    state.prefix = prefix != nullptr ? prefix : "game";
    for (const char *const *name = table->idle_calls; name != nullptr && *name != nullptr; name++) {
        idle_names.emplace_back(*name);
        state.idle_patterns.push_back(std::string(*name) + "(");
    }
    if (!idle_names.empty())
        state.idle_help = idle_help_text(idle_names);

    add_panel(state.prefix + ".script_threads", "Script threads",
              "The threads of the script machine: what each runs, what it waits for and since when.", draw_threads);
    add_panel(state.prefix + ".script_debugger", "Script debugger",
              "Stops the script machine at a method and shows a thread's calls, bytecode, locals and stack. The rest "
              "of the game goes on: the Speed panel holds the whole game.",
              draw_debugger);
    add_panel(state.prefix + ".script_calls", "Script native calls",
              "The calls that the scripts make into the game, recorded while this panel is open.", draw_calls);

    std::string detector_id = state.prefix + ".script_calls.record";
    ZdbgDetectorDesc detector = {};
    detector.id = detector_id.c_str();
    detector.label_key = "Stops the record of native calls when its panel is closed";
    detector.audience = ZDBG_FOR_DEVELOPER;
    detector.check = trace_turn;
    zdbg_add_detector(&detector);
}
