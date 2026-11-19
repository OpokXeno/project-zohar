/* The run report without a window: the JSON writer's text and escaping, the stand-in service and
 * the lists of missing parts, the messages kept from the log with the counts of a phase, a game's
 * section, and the problems and debug actions sections of a written report. */
#include "strings/english.h"
#include "zdbg_problems_internal.h"
#include "zohar/zdbg_content.h"
#include "zohar/zdbg_problems.h"
#include "zohar/zdbg_stand_in.h"
#include "zohar/zlog.h"
#include "zohar/zreport.h"
#include "ztest.h"

#include <cstdio>
#include <cstring>
#include <string>

namespace {

std::string read_all(const std::string &path) {
    std::string text;
    if (std::FILE *f = std::fopen(path.c_str(), "rb")) {
        char buffer[4096];
        size_t n;
        while ((n = std::fread(buffer, 1, sizeof(buffer), f)) > 0)
            text.append(buffer, n);
        std::fclose(f);
    }
    return text;
}

/* A small check that text is one JSON value and nothing else. */
struct Json {
    const char *p;
    void space() {
        while (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t')
            p++;
    }
    bool string() {
        if (*p++ != '"')
            return false;
        while (*p && *p != '"') {
            if (static_cast<unsigned char>(*p) < 0x20)
                return false;
            if (*p == '\\') {
                p++;
                if (*p == 'u') {
                    for (int i = 1; i <= 4; i++)
                        if (!std::strchr("0123456789abcdefABCDEF", p[i]) || !p[i])
                            return false;
                    p += 4;
                } else if (!*p || !std::strchr("\"\\/bfnrt", *p)) {
                    return false;
                }
            }
            p++;
        }
        return *p++ == '"';
    }
    bool value() {
        space();
        if (*p == '{' || *p == '[') {
            char close = *p == '{' ? '}' : ']';
            bool object = *p == '{';
            p++;
            space();
            if (*p == close) {
                p++;
                return true;
            }
            for (;;) {
                space();
                if (object) {
                    if (!string())
                        return false;
                    space();
                    if (*p++ != ':')
                        return false;
                }
                if (!value())
                    return false;
                space();
                if (*p == ',') {
                    p++;
                    continue;
                }
                return *p++ == close;
            }
        }
        if (*p == '"')
            return string();
        if (!std::strncmp(p, "null", 4)) {
            p += 4;
            return true;
        }
        const char *start = p;
        if (*p == '-')
            p++;
        while (*p >= '0' && *p <= '9')
            p++;
        return p > start && p[-1] != '-';
    }
};

bool valid_json(const std::string &text) {
    Json j{text.c_str()};
    if (!j.value())
        return false;
    j.space();
    return *j.p == 0;
}

bool g_phase = false;
bool phase(void *) {
    return g_phase;
}

const char *g_context = nullptr;
const void *current(void *) {
    return g_context;
}
bool name_of(const void *key, char *out, size_t size, void *) {
    std::snprintf(out, size, "%s", static_cast<const char *>(key));
    return true;
}

int g_name_calls = 0;
bool missing_name(const void *key, char *out, size_t size, void *) {
    g_name_calls++;
    std::snprintf(out, size, "Native_%s", static_cast<const char *>(key));
    return true;
}

void stand_in_a() {
    ZDBG_STAND_IN();
}
void stand_in_b() {
    ZDBG_STAND_IN();
}

void section(ZreportWriter *w, void *user) {
    zreport_int(w, "game_value", *static_cast<int *>(user));
    zreport_begin_object(w, "game_object", 1);
    zreport_string(w, "kind", "test");
    zreport_end_object(w);
}

int run_change(void *, const int *, const char *const *, char *result, size_t size) {
    std::snprintf(result, size, "changed");
    return Z_OK;
}

} // namespace

int main(int argc, char **argv) {
    const std::string folder = argc > 1 ? argv[1] : ".";
    lang_english_register();

    /* ---- The writer ---- */
    {
        std::FILE *f = std::tmpfile();
        ZreportWriter *w = zreport_writer_create(f);
        zreport_int(w, "a", -3);
        zreport_uint(w, "b", 18446744073709551615ull);
        zreport_string(w, "text", "q\"b\\c\n\x01\xe9");
        zreport_string(w, "none", nullptr);
        zreport_null(w, "nothing");
        zreport_stringf(w, "made", "%s%04d", "cf", 210);
        zreport_begin_object(w, "inline", 0);
        zreport_int(w, "x", 1);
        zreport_begin_array(w, "list", 0);
        zreport_int(w, nullptr, 1);
        zreport_int(w, nullptr, 2);
        zreport_end_array(w);
        zreport_begin_array(w, "empty", 1);
        zreport_end_array(w);
        zreport_end_object(w);
        zreport_begin_array(w, "lines", 1);
        zreport_begin_object(w, nullptr, 0);
        zreport_string(w, "name", "n");
        zreport_end_object(w);
        zreport_begin_array(w, nullptr, 0);
        zreport_int(w, nullptr, 5);
        zreport_end_array(w);
        zreport_end_array(w);
        zreport_begin_object(w, "open", 0); /* closed by finish */
        zreport_int(w, "y", 2);
        ZTEST_CHECK_EQ(zreport_writer_finish(w), Z_OK);
        std::rewind(f);
        char text[1024];
        size_t n = std::fread(text, 1, sizeof(text) - 1, f);
        text[n] = 0;
        std::fclose(f);
        const char *expected = "{\n"
                               "  \"a\": -3,\n"
                               "  \"b\": 18446744073709551615,\n"
                               "  \"text\": \"q\\\"b\\\\c\\u000a\\u0001\\u00e9\",\n"
                               "  \"none\": \"\",\n"
                               "  \"nothing\": null,\n"
                               "  \"made\": \"cf0210\",\n"
                               "  \"inline\": {\"x\": 1, \"list\": [1, 2], \"empty\": []},\n"
                               "  \"lines\": [\n"
                               "    {\"name\": \"n\"},\n"
                               "    [5]\n"
                               "  ],\n"
                               "  \"open\": {\"y\": 2}\n"
                               "}\n";
        ZTEST_CHECK_STR(text, expected);
        ZTEST_CHECK(valid_json(text));

        f = std::tmpfile();
        w = zreport_writer_create(f);
        ZTEST_CHECK_EQ(zreport_writer_finish(w), Z_OK);
        std::rewind(f);
        n = std::fread(text, 1, sizeof(text) - 1, f);
        text[n] = 0;
        std::fclose(f);
        ZTEST_CHECK_STR(text, "{}\n");
    }

    /* ---- The stand-in service, before any report runs ---- */
    zdbg_stand_in_set_context("natives", current, name_of, nullptr);
    stand_in_a(); /* no context */
    g_context = "Run.one";
    stand_in_a();
    stand_in_a();
    g_context = "Run.two";
    stand_in_a();
    stand_in_b();
    const ZdbgStandIn *first = zdbg_stand_in_first();
    ZTEST_CHECK(first && !std::strcmp(first->name, "stand_in_b"));
    ZTEST_CHECK(first && first->next && !std::strcmp(first->next->name, "stand_in_a"));
    if (first && first->next) {
        const ZdbgStandIn *a = first->next;
        ZTEST_CHECK_EQ(a->count, 4);
        ZTEST_CHECK_STR(a->contexts[0], "Run.one");
        ZTEST_CHECK_EQ(a->context_counts[0], 2);
        ZTEST_CHECK_STR(a->contexts[1], "Run.two");
        ZTEST_CHECK_EQ(a->context_counts[1], 1);
        ZTEST_CHECK_EQ(a->contexts[2][0], 0);
        ZTEST_CHECK_EQ(a->phase_count, 0);
    }
    ZdbgProblemInfo info = {};
    bool found = false;
    for (int i = 0; i < zdbg_problem_id_count(); i++)
        if (zdbg_problem_info(i, &info) && !std::strcmp(info.id, "stand_in")) {
            found = true;
            break;
        }
    ZTEST_CHECK(found);
    ZTEST_CHECK_EQ(info.count, 5);
    ZTEST_CHECK_EQ(info.severity, ZDBG_WARNING);

    /* Missing parts: a key met again costs no name, a new key with a known name counts there. */
    int list = zdbg_missing_list("missing_natives");
    ZTEST_CHECK_EQ(list, zdbg_missing_list("missing_natives"));
    ZTEST_CHECK_EQ(zdbg_missing_list(""), -1);
    static const char key_one[] = "one", key_one_again[] = "one", key_two[] = "two";
    zdbg_missing_note(list, key_one, missing_name, nullptr);
    zdbg_missing_note(list, key_one, missing_name, nullptr);
    zdbg_missing_note(list, key_two, missing_name, nullptr);
    zdbg_missing_note(list, key_one_again, missing_name, nullptr);
    zdbg_missing_note(list, key_one_again, missing_name, nullptr);
    ZTEST_CHECK_EQ(g_name_calls, 3);
    ZTEST_CHECK_EQ(zdbg_missing_entry_count(list), 2);
    const char *name = nullptr;
    unsigned long count = 0;
    ZTEST_CHECK(zdbg_missing_entry(list, 0, &name, &count));
    ZTEST_CHECK_STR(name, "Native_one");
    ZTEST_CHECK_EQ(count, 4);
    ZTEST_CHECK(zdbg_missing_entry(list, 1, &name, &count));
    ZTEST_CHECK_EQ(count, 1);
    ZTEST_CHECK(!zdbg_missing_entry(list, 2, &name, &count));

    /* ---- A running report ---- */
    ZTEST_CHECK(!zreport_running());
    ZTEST_CHECK(zreport_write(0) != Z_OK);
    const std::string path = folder + "/test_zreport.json";
    std::remove(path.c_str());
    ZTEST_CHECK(zreport_start(path.c_str(), nullptr));
    ZTEST_CHECK(zreport_running());
    ZTEST_CHECK(zreport_start("ignored.json", nullptr));
    ZTEST_CHECK_STR(zreport_path(), path.c_str());
    int game_value = 42;
    zreport_add_section("test", section, &game_value);
    zreport_set_phase("battle", phase, nullptr);
    zreport_keep_info_containing("not ported");
    for (int i = 0; i < 3; i++)
        zreport_frame();
    ZTEST_CHECK_EQ(zreport_frames(), 3);

    int channel = zlog_channel("test.report");
    zlog_write(channel, ZLOG_WARN, "a warning");
    g_phase = true;
    ZTEST_CHECK(zreport_phase_active());
    zlog_write(channel, ZLOG_WARN, "a warning");
    stand_in_b();
    g_phase = false;
    zlog_write(channel, ZLOG_INFO, "an ordinary line");
    zlog_write(channel, ZLOG_INFO, "this part is not ported");
    zlog_write(channel, ZLOG_ERROR, "an error with \"quotes\"");

    ZdbgActionDesc action = {};
    action.id = "test.change";
    action.label_key = "Change";
    action.audience = ZDBG_FOR_DEVELOPER;
    action.run = run_change;
    action.flags = ZDBG_CHANGES_GAME;
    zdbg_add_action(&action);
    ZTEST_CHECK_EQ(zdbg_action_submit("test.change", ZDBG_FROM_COMMAND_LINE, nullptr, 0), Z_OK);
    zdbg_actions_run_pending(ZDBG_AT_ANY_FRAME);
    ZTEST_CHECK_EQ(zdbg_session_changes(), 1);

    ZTEST_CHECK_EQ(zreport_write(7), Z_OK);
    std::string text = read_all(path);
    std::printf("%s", text.c_str());
    ZTEST_CHECK(valid_json(text));
    for (const char *piece : {
             "\n  \"exit_reason\": 7,",
             "\n  \"frames\": 3,",
             "\n  \"logic_frames\": ",
             "\n  \"gpu_errors\": 0,",
             "\n  \"game_value\": 42,",
             "\n  \"game_object\": {\n    \"kind\": \"test\"\n  },",
             "\n  \"asserts\": {\"invariant\": ",
             "\n  \"draw\": {\"views\": ",
             "\n  \"vertex_stage\": {\"stage\": ",
             "\n    {\"name\": \"Native_one\", \"calls\": 4},\n    {\"name\": \"Native_two\", \"calls\": 1}\n  ],",
             "{\"name\": \"stand_in_b\", \"calls\": 2, \"battle_calls\": 1, \"natives\": [{\"name\": \"Run.two\", "
             "\"calls\": 2}]}",
             "{\"name\": \"stand_in_a\", \"calls\": 4, \"battle_calls\": 0, \"natives\": [{\"name\": \"Run.one\", "
             "\"calls\": 2}, {\"name\": \"Run.two\", \"calls\": 1}]}",
             "\"messages_dropped\": 0,",
             "{\"channel\": \"test.report\", \"level\": \"warn\", \"count\": 2, \"battle_count\": 1, \"text\": \"a "
             "warning\"}",
             "{\"channel\": \"test.report\", \"level\": \"info\", \"count\": 1, \"battle_count\": 0, \"text\": \"this "
             "part is not ported\"}",
             "\"text\": \"an error with \\\"quotes\\\"\"}",
             "{\"id\": \"stand_in\", \"severity\": \"warning\", \"count\": 6, ",
             "\"title\": \"A part of the game that is not finished yet was reached\"",
             "\"details\": [{\"text\": \"stand_in_a\", \"count\": 4}, {\"text\": \"stand_in_b\", \"count\": 2}]",
             "\"debug_actions\": {\n    \"session_changes\": 1,\n    \"modified\": 1,\n    \"requests\": 1,",
             "{\"frame\": ",
             "\"line\": \"test.change\", \"status\": 0, \"changes_game\": 1, \"result\": \"changed\"}",
         }) {
        if (text.find(piece) == std::string::npos) {
            std::fprintf(stderr, "missing from the report: %s\n", piece);
            ZTEST_CHECK(false);
        }
    }
    ZTEST_CHECK(text.find("an ordinary line") == std::string::npos);
    ZTEST_CHECK(text.find("\"missing_natives\": [") < text.find("\"stand_ins\": ["));
    ZTEST_CHECK(text.find("\"game_value\"") < text.find("\"asserts\""));

    /* Without a phase the phase members are not written; reset stops the report. */
    zreport_set_phase(nullptr, nullptr, nullptr);
    ZTEST_CHECK_EQ(zreport_write(0), Z_OK);
    text = read_all(path);
    ZTEST_CHECK(valid_json(text));
    ZTEST_CHECK(text.find("battle_count") == std::string::npos);
    ZTEST_CHECK(text.find("battle_calls") == std::string::npos);
    zreport_reset();
    ZTEST_CHECK(!zreport_running());
    ZTEST_CHECK(zreport_write(0) != Z_OK);
    zdbg_stand_in_reset();
    ZTEST_CHECK(zdbg_stand_in_first() == nullptr);
    ZTEST_CHECK_EQ(zdbg_missing_list_count(), 0);
    stand_in_a();
    ZTEST_CHECK(zdbg_stand_in_first() && zdbg_stand_in_first()->count == 1 && !zdbg_stand_in_first()->next);
    std::remove(path.c_str());

    ZTEST_END();
}
