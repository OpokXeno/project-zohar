/* The debug content registry without a window: panels and layouts, actions with their request
 * lines, the queue and its safe points, frames and readiness, the allowance of actions that change
 * the game, the records, watch values and detectors. */
#include "zdbg_registry.h"
#include "zohar/zdbg_content.h"
#include "zohar/zrt.h"
#include "ztest.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {

void draw_nothing(void *) {}

/* What the test actions saw when they ran. */
struct Seen {
    int runs = 0;
    std::vector<int> values;
    std::vector<std::string> texts;
    bool available = true;
};

int run_record(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    Seen *seen = static_cast<Seen *>(user);
    seen->runs++;
    seen->values.clear();
    seen->texts.clear();
    for (int i = 0; i < 4; i++) {
        seen->values.push_back(values[i]);
        seen->texts.push_back(texts[i]);
    }
    std::snprintf(result, size, "ran with %d", values[0]);
    return Z_OK;
}

const char *unavailable_unless(void *user) {
    return static_cast<Seen *>(user)->available ? nullptr : "not now, for a test";
}

int fruit_choices(void *, ZdbgChoice *out, int max) {
    static const ZdbgChoice kFruit[] = {{10, "apple", "Apple"}, {20, "pear", "Pear"}, {30, "plum", nullptr}};
    for (int i = 0; i < max && i < 3; i++)
        out[i] = kFruit[i];
    return 3;
}

const ZdbgParam kParams[] = {
    {"count", ZDBG_PARAM_INT, 1, 99, 5, nullptr},
    {"fast", ZDBG_PARAM_BOOL, 0, 0, 0, nullptr},
    {"fruit", ZDBG_PARAM_CHOICE, 0, 0, 20, fruit_choices},
    {"name", ZDBG_PARAM_TEXT, 0, 0, 0, nullptr},
};

void add_action(const char *id, Seen *seen, ZdbgSafePoint point, unsigned flags) {
    ZdbgActionDesc a = {};
    a.id = id;
    a.label_key = "A test action";
    a.audience = ZDBG_FOR_DEVELOPER;
    a.params = kParams;
    a.param_count = 4;
    a.safe_point = point;
    a.unavailable = unavailable_unless;
    a.run = run_record;
    a.user = seen;
    a.flags = flags;
    zdbg_add_action(&a);
}

ZdbgActionRecord last_record() {
    ZdbgActionRecord r = {};
    zdbg_action_record(zdbg_action_record_count() - 1, &r);
    return r;
}

int submit(const char *line, ZdbgSource source = ZDBG_FROM_OVERLAY, std::string *why = nullptr) {
    char error[256];
    int result = zdbg_action_submit(line, source, error, sizeof(error));
    if (why)
        *why = error;
    return result;
}

double watched = 0;
double get_watched(void *) {
    return watched;
}

struct Detected {
    int checks = 0, resets = 0;
    uint64_t last_frame = 0;
};

void check_detector(void *user, const ZdbgDetectorContext *context) {
    Detected *d = static_cast<Detected *>(user);
    d->checks++;
    d->last_frame = context->frame;
}

void reset_detector(void *user) {
    static_cast<Detected *>(user)->resets++;
}

/* An action that queues another while it runs. */
int run_chain(void *, const int *, const char *const *, char *result, size_t size) {
    zdbg_action_submit("test.plain 7", ZDBG_FROM_OVERLAY, nullptr, 0);
    std::snprintf(result, size, "queued another");
    return Z_OK;
}

} // namespace

int main() {
    /* ---- Panels and layouts ---- */
    ZdbgPanelDesc p = {};
    p.id = "test.one";
    p.title_key = "One";
    p.group = ZDBG_GROUP_STATE;
    p.draw = draw_nothing;
    zdbg_add_panel(&p);
    p.id = "test.two";
    zdbg_add_panel(&p);
    p.id = "test.one";
    p.title_key = "One again"; /* the same id replaces the entry in its place */
    zdbg_add_panel(&p);
    zdbg_register_panel(nullptr, "Legacy", draw_nothing, nullptr);
    zdbg_remove_panel("test.two");
    zdbg_add_layout("set", "Set", "test.one, Legacy");
    zdbg_add_layout("set", nullptr, "test.more");
    {
        const std::vector<zdbg_registry::Panel> &panels = zdbg_registry::panels();
        ZTEST_CHECK_EQ(panels.size(), 2);
        ZTEST_CHECK_STR(panels[0].id.c_str(), "test.one");
        ZTEST_CHECK_STR(panels[0].title_key.c_str(), "One again");
        ZTEST_CHECK_STR(panels[1].id.c_str(), "Legacy");
        ZTEST_CHECK_STR(panels[1].group.c_str(), "other");
        ZTEST_CHECK_EQ(panels[1].audience, ZDBG_FOR_DEVELOPER);
        ZTEST_CHECK(zdbg_registry::group_rank(ZDBG_GROUP_TEST) < zdbg_registry::group_rank(ZDBG_GROUP_PROGRAM));
        ZTEST_CHECK(zdbg_registry::group_rank(ZDBG_GROUP_PROGRAM) < zdbg_registry::group_rank("other"));
        const std::vector<zdbg_registry::Layout> &layouts = zdbg_registry::layouts();
        ZTEST_CHECK_EQ(layouts.size(), 1);
        ZTEST_CHECK_EQ(layouts[0].panels.size(), 3);
        ZTEST_CHECK_STR(layouts[0].panels[1].c_str(), "Legacy");
    }
    zdbg_content_clear();
    ZTEST_CHECK_EQ(zdbg_registry::panels().size(), 0);

    /* ---- Requests: what is checked at once ---- */
    Seen plain, gate, changes;
    add_action("test.plain", &plain, ZDBG_AT_ANY_FRAME, 0);
    add_action("test.gate", &gate, ZDBG_AT_GAME_GATE, 0);
    add_action("test.changes", &changes, ZDBG_AT_ANY_FRAME, ZDBG_CHANGES_GAME);
    std::string why;
    ZTEST_CHECK_EQ(submit("test.nothing", ZDBG_FROM_OVERLAY, &why), Z_ERROR_NOT_FOUND);
    ZTEST_CHECK(why.find("test.nothing") != std::string::npos);
    ZTEST_CHECK_EQ(submit("test.plain colour=3"), Z_ERROR_INVALID_ARGUMENT);
    ZTEST_CHECK_EQ(submit("test.plain count=100", ZDBG_FROM_OVERLAY, &why), Z_ERROR_INVALID_ARGUMENT);
    ZTEST_CHECK(why.find("1 to 99") != std::string::npos);
    ZTEST_CHECK_EQ(submit("test.plain count=x"), Z_ERROR_INVALID_ARGUMENT);
    ZTEST_CHECK_EQ(submit("test.plain fast=maybe"), Z_ERROR_INVALID_ARGUMENT);
    ZTEST_CHECK_EQ(submit("test.plain 1 0 apple x extra"), Z_ERROR_INVALID_ARGUMENT);
    ZTEST_CHECK_EQ(submit("test.plain count=2 count=3"), Z_ERROR_INVALID_ARGUMENT);
    ZTEST_CHECK_EQ(submit("test.plain name=\"open"), Z_ERROR_INVALID_ARGUMENT);
    ZTEST_CHECK_EQ(submit("@soon test.plain"), Z_ERROR_INVALID_ARGUMENT);
    ZTEST_CHECK_EQ(submit("@ready"), Z_ERROR_INVALID_ARGUMENT);
    ZTEST_CHECK_EQ(submit(""), Z_ERROR_INVALID_ARGUMENT);
    ZTEST_CHECK_EQ(zdbg_actions_pending_count(), 0);

    /* ---- Parameters by name and by position, defaults, choices and quoted text ---- */
    ZTEST_CHECK_EQ(submit("test.plain fruit=PLUM name=\"two words\" fast=on"), Z_OK);
    ZTEST_CHECK_EQ(zdbg_actions_pending_count(), 1);
    zdbg_actions_run_pending(ZDBG_AT_ANY_FRAME);
    ZTEST_CHECK_EQ(plain.runs, 1);
    ZTEST_CHECK_EQ(plain.values[0], 5); /* the default */
    ZTEST_CHECK_EQ(plain.values[1], 1);
    ZTEST_CHECK_EQ(plain.values[2], 30);
    ZTEST_CHECK_STR(plain.texts[3].c_str(), "two words");
    ZTEST_CHECK_STR(plain.texts[0].c_str(), "");
    ZTEST_CHECK_STR(last_record().result, "ran with 5");
    ZTEST_CHECK_EQ(last_record().status, Z_OK);
    ZTEST_CHECK_EQ(submit("test.plain 0x10 no 10 x"), Z_OK);
    zdbg_actions_run_pending(ZDBG_AT_ANY_FRAME);
    ZTEST_CHECK_EQ(plain.values[0], 16);
    ZTEST_CHECK_EQ(plain.values[1], 0);
    ZTEST_CHECK_EQ(plain.values[2], 10); /* a choice by its value */
    ZTEST_CHECK_STR(plain.texts[3].c_str(), "x");
    /* A choice name that is not in the list fails when the request runs. */
    ZTEST_CHECK_EQ(submit("test.plain fruit=kiwi"), Z_OK);
    zdbg_actions_run_pending(ZDBG_AT_ANY_FRAME);
    ZTEST_CHECK_EQ(plain.runs, 2);
    ZTEST_CHECK_EQ(last_record().status, Z_ERROR_INVALID_ARGUMENT);
    ZTEST_CHECK(std::strstr(last_record().result, "kiwi") != nullptr);

    /* ---- Safe points: a gate action waits for the gate ---- */
    ZTEST_CHECK_EQ(submit("test.gate 3"), Z_OK);
    ZTEST_CHECK_EQ(submit("test.plain 4"), Z_OK);
    zdbg_actions_run_pending(ZDBG_AT_ANY_FRAME);
    ZTEST_CHECK_EQ(gate.runs, 0);
    ZTEST_CHECK_EQ(plain.values[0], 4); /* a later request of another point is not held up */
    ZTEST_CHECK_EQ(zdbg_actions_pending_count(), 1);
    zdbg_actions_run_pending(ZDBG_AT_GAME_GATE);
    ZTEST_CHECK_EQ(gate.runs, 1);
    ZTEST_CHECK_EQ(gate.values[0], 3);

    /* ---- Availability: refused at once, or waited for with @ready ---- */
    plain.available = false;
    int runs = plain.runs;
    ZTEST_CHECK_EQ(submit("test.plain 8"), Z_OK);
    zdbg_actions_run_pending(ZDBG_AT_ANY_FRAME);
    ZTEST_CHECK_EQ(plain.runs, runs);
    ZTEST_CHECK_EQ(last_record().status, Z_ERROR_BUSY);
    ZTEST_CHECK(std::strstr(last_record().result, "not now, for a test") != nullptr);
    ZTEST_CHECK_EQ(submit("@ready test.plain 9"), Z_OK);
    zdbg_actions_run_pending(ZDBG_AT_ANY_FRAME);
    zdbg_actions_run_pending(ZDBG_AT_ANY_FRAME);
    ZTEST_CHECK_EQ(plain.runs, runs);
    ZTEST_CHECK_EQ(zdbg_actions_pending_count(), 1);
    plain.available = true;
    zdbg_actions_run_pending(ZDBG_AT_ANY_FRAME);
    ZTEST_CHECK_EQ(plain.runs, runs + 1);
    ZTEST_CHECK_EQ(plain.values[0], 9);

    /* ---- @N waits for that logic frame ---- */
    zrt_clock_set_mode(ZRT_CLOCK_STEP);
    uint64_t now = zrt_clock_frame_count();
    char line[64];
    std::snprintf(line, sizeof(line), "@%llu test.plain 11", static_cast<unsigned long long>(now + 3));
    ZTEST_CHECK_EQ(submit(line), Z_OK);
    int late = 0;
    for (int i = 0; i < 2; i++) {
        zrt_clock_wait_frame(2, &late);
        zdbg_actions_run_pending(ZDBG_AT_ANY_FRAME);
    }
    ZTEST_CHECK_EQ(plain.values[0], 9);
    zrt_clock_wait_frame(2, &late);
    zdbg_actions_run_pending(ZDBG_AT_ANY_FRAME);
    ZTEST_CHECK_EQ(plain.values[0], 11);
    ZTEST_CHECK_EQ(last_record().frame, now + 3);

    /* ---- Actions that change the game: the overlay needs the allowance, the command line not ---- */
    ZTEST_CHECK(!zdbg_game_changes_allowed());
    ZTEST_CHECK_EQ(submit("test.changes 2", ZDBG_FROM_OVERLAY, &why), Z_ERROR_UNSUPPORTED);
    ZTEST_CHECK(why.find("debug.tester_tools") != std::string::npos);
    ZTEST_CHECK_EQ(zdbg_action_request("test.changes 2"), Z_ERROR_UNSUPPORTED);
    ZTEST_CHECK_EQ(submit("test.changes 2", ZDBG_FROM_COMMAND_LINE), Z_OK);
    zdbg_set_game_changes_allowed(true);
    ZTEST_CHECK_EQ(submit("test.changes 3"), Z_OK);
    ZTEST_CHECK_EQ(zdbg_session_changes(), 0);
    zdbg_actions_run_pending(ZDBG_AT_ANY_FRAME);
    ZTEST_CHECK_EQ(changes.runs, 2);
    ZTEST_CHECK_EQ(zdbg_session_changes(), 2);
    ZTEST_CHECK(last_record().flags & ZDBG_CHANGES_GAME);

    /* ---- Cancel, records and an action that queues another ---- */
    ZTEST_CHECK_EQ(submit("test.gate 1"), Z_OK);
    zdbg_actions_cancel_pending();
    ZTEST_CHECK_EQ(zdbg_actions_pending_count(), 0);
    ZdbgActionDesc chain = {};
    chain.id = "test.chain";
    chain.run = run_chain;
    zdbg_add_action(&chain);
    ZTEST_CHECK_EQ(submit("test.chain"), Z_OK);
    zdbg_actions_run_pending(ZDBG_AT_ANY_FRAME);
    ZTEST_CHECK_EQ(plain.values[0], 7); /* the queued one ran in the same pass */
    int count = zdbg_action_record_count();
    for (int i = 0; i < 300; i++) {
        ZTEST_CHECK_EQ(submit("test.plain 1"), Z_OK);
        zdbg_actions_run_pending(ZDBG_AT_ANY_FRAME);
    }
    ZTEST_CHECK_EQ(zdbg_action_record_count(), count + 300);
    ZdbgActionRecord r;
    ZTEST_CHECK(!zdbg_action_record(0, &r)); /* only the last 256 are kept */
    ZTEST_CHECK(zdbg_action_record(count + 299, &r));
    ZTEST_CHECK_STR(r.line, "test.plain 1");

    /* ---- Watch values ---- */
    ZdbgWatchDesc w = {};
    w.id = "test.slots";
    w.label_key = "Slots in use";
    w.group = ZDBG_GROUP_STATE;
    w.unit = ZDBG_UNIT_COUNT;
    w.warn_at = 100;
    w.error_at = 128;
    w.limit = 128;
    w.get = get_watched;
    zdbg_add_watch(&w);
    ZTEST_CHECK_EQ(zdbg_watch_count(), 1);
    ZTEST_CHECK_EQ(zdbg_watch_find("test.slots"), 0);
    ZTEST_CHECK_EQ(zdbg_watch_find("test.none"), -1);
    ZdbgWatchValue v;
    watched = 12;
    ZTEST_CHECK(zdbg_watch_read(0, &v));
    ZTEST_CHECK_EQ(v.state, ZDBG_STATE_GOOD);
    ZTEST_CHECK_STR(v.text, "12");
    watched = 110;
    zdbg_watch_read(0, &v);
    ZTEST_CHECK_EQ(v.state, ZDBG_STATE_WARNING);
    watched = 128;
    zdbg_watch_read(0, &v);
    ZTEST_CHECK_EQ(v.state, ZDBG_STATE_ERROR);
    watched = 3;
    zdbg_watch_read(0, &v);
    ZTEST_CHECK(v.value == 3 && v.highest == 128 && v.limit == 128);
    ZTEST_CHECK(!zdbg_watch_read(1, &v));
    char text[64];
    zdbg_format_value(1536.0, ZDBG_UNIT_BYTES, text, sizeof(text));
    ZTEST_CHECK_STR(text, "1.5 KiB");
    zdbg_format_value(4.2, ZDBG_UNIT_MS, text, sizeof(text));
    ZTEST_CHECK_STR(text, "4.20 ms");
    zdbg_format_value(12, ZDBG_UNIT_FRAMES, text, sizeof(text));
    ZTEST_CHECK_STR(text, "12 frames");

    /* ---- Detectors ---- */
    Detected every, third, timing;
    ZdbgDetectorDesc d = {};
    d.id = "test.every";
    d.check = check_detector;
    d.reset = reset_detector;
    d.user = &every;
    zdbg_add_detector(&d);
    d.id = "test.third";
    d.period_turns = 3;
    d.user = &third;
    zdbg_add_detector(&d);
    d.id = "test.timing";
    d.period_turns = 0;
    d.flags = ZDBG_DETECTOR_REAL_TIME_ONLY;
    d.user = &timing;
    zdbg_add_detector(&d);
    ZdbgDetectorContext context = {};
    context.deterministic = true;
    for (int i = 0; i < 6; i++) {
        context.frame = static_cast<uint64_t>(i);
        zdbg_detectors_run(&context);
    }
    ZTEST_CHECK_EQ(every.checks, 6);
    ZTEST_CHECK_EQ(every.last_frame, 5);
    ZTEST_CHECK_EQ(third.checks, 2);
    ZTEST_CHECK_EQ(timing.checks, 0);
    context.deterministic = false;
    zdbg_detectors_run(&context);
    ZTEST_CHECK_EQ(timing.checks, 1);
    ZTEST_CHECK_EQ(zdbg_detector_set_enabled("test.every", false), Z_OK);
    ZTEST_CHECK_EQ(zdbg_detector_set_enabled("test.none", false), Z_ERROR_NOT_FOUND);
    zdbg_detectors_run(&context);
    ZTEST_CHECK_EQ(every.checks, 7); /* the run before it turned off counted */
    zdbg_detectors_reset();
    ZTEST_CHECK_EQ(every.resets, 1);

    /* ---- Clear ---- */
    zdbg_content_clear();
    ZTEST_CHECK_EQ(zdbg_watch_count(), 0);
    ZTEST_CHECK_EQ(zdbg_action_record_count(), 0);
    ZTEST_CHECK_EQ(zdbg_session_changes(), 0);
    ZTEST_CHECK(!zdbg_game_changes_allowed());
    ZTEST_CHECK_EQ(submit("test.plain"), Z_ERROR_NOT_FOUND);
    ZTEST_END();
}
