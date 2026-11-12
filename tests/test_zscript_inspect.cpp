/* The script panels of the debug overlay (zohar/zscript_inspect.h) against a made-up script
 * machine: what they show of its threads, its stop, a thread's frames, code and slots, and the
 * record of native calls that only runs while its panel is drawn. The panels are drawn on an
 * interface context without a window, with their text captured by the interface's log. */
#include "zohar/zdbg_content.h"
#include "zohar/zscript_inspect.h"
#include "zdbg_registry.h"
#include "ztest.h"

#include <imgui.h>
#include <imgui_internal.h>

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {

/* ---- The made-up machine ---- */

struct FakeThread {
    const char *kind;
    bool has_object, has_method;
    const char *object_class, *method_class, *method;
    ZscriptThreadState state;
    const char *state_text;
    int depth;
    long position;
    unsigned flags;
    const char *callee;
};

FakeThread gThreads[3] = {
    {"system", false, false, "?", "?", "?", ZSCRIPT_THREAD_IDLE, "idle", 0, -1, 0x00, ""},
    {"stage", true, true, "Stage1", "Foo", "bar", ZSCRIPT_THREAD_WAITING, "waiting: a window", 2, 12, 0x14,
     "Window.wait"},
    {"character", true, true, "Hero", "Hero", "walk", ZSCRIPT_THREAD_FAULTED, "faulted", 1, 3, 0x100, ""},
};

struct Fake {
    bool stopped = false;
    const void *stopped_thread = nullptr;
    std::string break_name;
    int steps = 0, resumes = 0, stops = 0;
    bool trace_on = false;
    int trace_switches = 0;
    std::vector<std::string> calls;
    std::vector<bool> implemented;
    int disassemble_before = -1, disassemble_after = -1;
    bool no_code = false;
} gFake;

ZscriptThread first_thread(void *) { return &gThreads[0]; }

ZscriptThread next_thread(void *, ZscriptThread thread) {
    const FakeThread *t = static_cast<const FakeThread *>(thread);
    return t + 1 < gThreads + 3 ? t + 1 : nullptr;
}

bool thread_valid(void *, ZscriptThread thread) {
    return thread >= static_cast<const void *>(gThreads) && thread < static_cast<const void *>(gThreads + 3);
}

bool thread_info(void *, ZscriptThread thread, ZscriptThreadInfo *out) {
    const FakeThread *t = static_cast<const FakeThread *>(thread);
    out->kind = t->kind;
    out->has_object = t->has_object;
    out->has_method = t->has_method;
    std::snprintf(out->object_class, sizeof(out->object_class), "%s", t->object_class);
    std::snprintf(out->method_class, sizeof(out->method_class), "%s", t->method_class);
    std::snprintf(out->method, sizeof(out->method), "%s", t->method);
    out->state = t->state;
    std::snprintf(out->state_text, sizeof(out->state_text), "%s", t->state_text);
    out->depth = t->depth;
    out->position = t->position;
    out->raw_flags = t->flags;
    std::snprintf(out->callee, sizeof(out->callee), "%s", t->callee);
    return true;
}

bool frame_info(void *, ZscriptThread, int level, ZscriptFrameInfo *out) {
    std::snprintf(out->method_class, sizeof(out->method_class), "%s", level == 0 ? "Stage1" : "Foo");
    std::snprintf(out->method, sizeof(out->method), "%s", level == 0 ? "main" : "bar");
    out->position = level == 0 ? 40 : 12;
    return true;
}

int disassemble(void *, ZscriptThread, int before, int after, ZscriptLine *lines, int max, char *note, size_t size) {
    gFake.disassemble_before = before;
    gFake.disassemble_after = after;
    if (gFake.no_code) {
        std::snprintf(note, size, "the method has no bytecode (native: yes)");
        return 0;
    }
    ZTEST_CHECK(max >= 2);
    lines[0] = ZscriptLine{};
    lines[0].position = 10;
    std::snprintf(lines[0].name, sizeof(lines[0].name), "iconst_1");
    lines[1] = ZscriptLine{};
    lines[1].position = 11;
    lines[1].current = true;
    std::snprintf(lines[1].name, sizeof(lines[1].name), "invokestatic");
    std::snprintf(lines[1].operands, sizeof(lines[1].operands), "#157 Window.wait(I)V");
    return 2;
}

bool frame_slots(void *, ZscriptThread, int *locals, int *stack) {
    *locals = 2;
    *stack = 1;
    return true;
}

void slot_text(void *, ZscriptThread, ZscriptSlots slots, int index, char *text, size_t size) {
    std::snprintf(text, size, "%s%d", slots == ZSCRIPT_LOCALS ? "local value " : "stack value ", index);
}

unsigned error_count(void *) { return 1; }
const char *last_error(void *) { return "a reference outside the heap"; }
void set_break(void *, const char *name) { gFake.break_name = name; }
const char *break_name(void *) { return gFake.break_name.c_str(); }
unsigned break_hits(void *) { return 4; }
bool stopped(void *) { return gFake.stopped; }
void stop(void *) { gFake.stops++; }
void resume(void *) { gFake.resumes++; }
void step(void *) { gFake.steps++; }
ZscriptThread stopped_thread(void *) { return gFake.stopped_thread; }

void trace_enable(void *, bool on) {
    gFake.trace_on = on;
    gFake.trace_switches++;
}

unsigned trace_total(void *) { return (unsigned)gFake.calls.size(); }

bool trace_line(void *, unsigned serial, char *text, size_t size, bool *implemented) {
    if (serial >= gFake.calls.size())
        return false;
    std::snprintf(text, size, "%s", gFake.calls[serial].c_str());
    *implemented = gFake.implemented[serial];
    return true;
}

void trace_clear(void *) {
    gFake.calls.clear();
    gFake.implemented.clear();
}

void call(const char *text, bool implemented = true) {
    gFake.calls.emplace_back(text);
    gFake.implemented.push_back(implemented);
}

const char *const kIdle[] = {"System.sleep", "System.wait", nullptr};

/* ---- Drawing ---- */

const zdbg_registry::Panel *panel(const char *id) {
    for (const zdbg_registry::Panel &p : zdbg_registry::panels()) {
        if (p.id == id)
            return &p;
    }
    return nullptr;
}

/* Draws one panel in a frame and returns the text it showed, one item per line. */
std::string draw(const char *id) {
    const zdbg_registry::Panel *p = panel(id);
    std::string text;

    ZTEST_CHECK(p != nullptr);
    if (p == nullptr)
        return text;
    /* A window shows no item in the frame it first appears in: the first frame only opens it. */
    if (ImGui::FindWindowByName(id) == nullptr) {
        ImGui::NewFrame();
        ImGui::SetNextWindowSize(ImVec2(1200, 2000));
        ImGui::Begin(id);
        ImGui::End();
        ImGui::Render();
    }
    ImGui::NewFrame();
    ImGui::SetNextWindowSize(ImVec2(1200, 2000));
    ImGui::Begin(id);
    ImGui::LogToBuffer();
    p->draw(p->user);
    text = GImGui->LogBuffer.c_str(); /* LogFinish empties the buffer */
    ImGui::LogFinish();
    ImGui::End();
    ImGui::Render();
    return text;
}

bool has(const std::string &text, const char *part) {
    if (text.find(part) != std::string::npos)
        return true;
    std::fprintf(stderr, "missing \"%s\" in:\n%s\n", part, text.c_str());
    return false;
}

void turn() {
    ZdbgDetectorContext context = {};
    zdbg_detectors_run(&context);
}

} // namespace

int main() {
    IMGUI_CHECKVERSION();
    ImGuiContext *context = ImGui::CreateContext();
    ImGuiIO &io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures | ImGuiBackendFlags_RendererHasVtxOffset;
    io.DisplaySize = ImVec2(1280, 2048);
    io.DeltaTime = 1.0f / 60.0f;

    zdbg_content_clear();
    ZscriptInspect table = {};
    table.frames_per_second = 30.0;
    table.first_thread = first_thread;
    table.next_thread = next_thread;
    table.thread_valid = thread_valid;
    table.thread_info = thread_info;
    table.frame_info = frame_info;
    table.disassemble = disassemble;
    table.frame_slots = frame_slots;
    table.slot_text = slot_text;
    table.error_count = error_count;
    table.last_error = last_error;
    table.set_break = set_break;
    table.break_name = break_name;
    table.break_hits = break_hits;
    table.stopped = stopped;
    table.stop = stop;
    table.resume = resume;
    table.step = step;
    table.stopped_thread = stopped_thread;
    table.trace_enable = trace_enable;
    table.trace_total = trace_total;
    table.trace_kept = 64;
    table.trace_line = trace_line;
    table.trace_clear = trace_clear;
    table.idle_calls = kIdle;
    gFake.break_name = "Foo.bar";
    zscript_inspect_register("fake", &table);

    /* The three panels, in this order, in the scripts group, for developers. */
    const std::vector<zdbg_registry::Panel> &panels = zdbg_registry::panels();
    ZTEST_CHECK_EQ((int)panels.size(), 3);
    ZTEST_CHECK_STR(panels[0].id.c_str(), "fake.script_threads");
    ZTEST_CHECK_STR(panels[1].id.c_str(), "fake.script_debugger");
    ZTEST_CHECK_STR(panels[2].id.c_str(), "fake.script_calls");
    ZTEST_CHECK_STR(panels[1].title_key.c_str(), "Script debugger");
    for (const zdbg_registry::Panel &p : panels) {
        ZTEST_CHECK_STR(p.group.c_str(), ZDBG_GROUP_SCRIPTS);
        ZTEST_CHECK(p.audience == ZDBG_FOR_DEVELOPER);
    }
    ZTEST_CHECK_EQ(zdbg_detector_set_enabled("fake.script_calls.record", true), Z_OK);

    /* Threads: the counts by state, the error, names and the ages. */
    std::string text = draw("fake.script_threads");
    ZTEST_CHECK(has(text, "3 script threads: 0 running, 1 waiting, 1 idle, 0 finished."));
    ZTEST_CHECK(has(text, "1 stopped by an error; 1 error reports since the start."));
    ZTEST_CHECK(has(text, "Last error: a reference outside the heap"));
    ZTEST_CHECK(has(text, "(no object)"));
    ZTEST_CHECK(has(text, "waiting: a window"));
    ZTEST_CHECK(has(text, "stopped by an error"));
    ZTEST_CHECK(has(text, "Foo"));
    ZTEST_CHECK(has(text, "walk"));
    ZTEST_CHECK(has(text, "at least 0 frames"));
    ZTEST_CHECK(text.find("0x14") == std::string::npos); /* the flag words only with the details */
    ZTEST_CHECK(text.find("stopped by the script debugger") == std::string::npos);

    /* Debugger, running, no thread chosen. */
    text = draw("fake.script_debugger");
    ZTEST_CHECK(has(text, "set: Foo.bar, met 4 times"));
    ZTEST_CHECK(has(text, "Running."));
    ZTEST_CHECK(has(text, "No thread to show"));

    /* Debugger, stopped at the waiting thread: its frames, code and slots. */
    gFake.stopped = true;
    gFake.stopped_thread = &gThreads[1];
    text = draw("fake.script_debugger");
    ZTEST_CHECK(has(text, "Stopped: no script thread advances."));
    ZTEST_CHECK(has(text, "A stage thread of Stage1: waiting: a window"));
    ZTEST_CHECK(has(text, "in Foo.bar, depth 2"));
    ZTEST_CHECK(has(text, "1: Foo.bar at 12"));
    ZTEST_CHECK(has(text, "0: Stage1.main at 40"));
    ZTEST_CHECK(has(text, "waiting in Window.wait"));
    ZTEST_CHECK(has(text, "   10  iconst_1"));
    ZTEST_CHECK(has(text, "=>    11  invokestatic   #157 Window.wait(I)V"));
    ZTEST_CHECK(has(text, "[0] local value 0"));
    ZTEST_CHECK(has(text, "[1] local value 1"));
    ZTEST_CHECK(has(text, "(1) stack value 0"));
    ZTEST_CHECK_EQ(gFake.disassemble_before, 6);
    ZTEST_CHECK_EQ(gFake.disassemble_after, 8);
    gFake.no_code = true;
    text = draw("fake.script_debugger");
    ZTEST_CHECK(has(text, "the method has no bytecode (native: yes)"));
    text = draw("fake.script_threads");
    ZTEST_CHECK(has(text, "The script machine is stopped by the script debugger"));

    /* Native calls: the record runs while the panel is drawn and stops on the first turn without
     * it. The calls made before it was opened are not listed, and idle calls are left out. */
    call("Old.call()");
    ZTEST_CHECK(!gFake.trace_on);
    text = draw("fake.script_calls");
    ZTEST_CHECK(gFake.trace_on);
    ZTEST_CHECK(has(text, "no calls"));
    ZTEST_CHECK(has(text, "hide idle calls"));
    call("xeno/vm/System.sleep(1)");
    call("xeno/util/Window.open(2)");
    call("xeno/util/Missing.thing() [no function]", false);
    turn();
    ZTEST_CHECK(gFake.trace_on);
    text = draw("fake.script_calls");
    ZTEST_CHECK(has(text, "4 calls since the record started, 2 in the list (the last 256 are kept)"));
    ZTEST_CHECK(has(text, "xeno/util/Window.open(2)"));
    ZTEST_CHECK(has(text, "Missing.thing()"));
    ZTEST_CHECK(text.find("System.sleep") == std::string::npos);
    ZTEST_CHECK(text.find("Old.call") == std::string::npos);
    turn();
    ZTEST_CHECK(gFake.trace_on);
    turn(); /* a turn without the panel */
    ZTEST_CHECK(!gFake.trace_on);
    turn();
    ZTEST_CHECK(!gFake.trace_on);
    ZTEST_CHECK_EQ(gFake.trace_switches, 2);

    /* Registering again forgets what the panels saw and ends a record left on. */
    text = draw("fake.script_calls");
    ZTEST_CHECK(gFake.trace_on);
    zscript_inspect_register("fake", &table);
    ZTEST_CHECK(!gFake.trace_on);
    ZTEST_CHECK_EQ((int)zdbg_registry::panels().size(), 3);

    /* Without a list of idle calls the switch is not shown. */
    table.idle_calls = nullptr;
    zscript_inspect_register("fake", &table);
    text = draw("fake.script_calls");
    ZTEST_CHECK(text.find("hide idle calls") == std::string::npos);

    zdbg_content_clear();
    ImGui::DestroyContext(context);
    ZTEST_END();
}
