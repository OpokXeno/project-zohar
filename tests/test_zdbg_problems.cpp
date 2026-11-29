/* The problems hub without a window: counts, the details kept for each id, the notice of the two
 * failures that always show one, the mark of problems not seen, the place given at the next turn,
 * the bridges from the log and the assertions, reports from several threads at once, the plain
 * text of the list, the log file of each run and the levels set from text, and the way a problem
 * report hides the home folder and the user name. */
#include "strings/english.h"
#include "problem_report.h"
#include "zdbg_problems_internal.h"
#include "zohar/zdbg_problems.h"
#include "zohar/zlog.h"
#include "ztest.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

namespace {

const ZdbgProblem kWarning = {"test.warning", ZDBG_WARNING, "problem.test", nullptr, 0};
const ZdbgProblem kNote = {"test.note", ZDBG_NOTE, "problem.test", nullptr, 0};
const ZdbgProblem kDeveloper = {"test.developer", ZDBG_ERROR, "problem.test", nullptr, ZDBG_PROBLEM_DEVELOPER};

int find(const char *id) {
    for (int i = 0; i < zdbg_problem_id_count(); i++) {
        ZdbgProblemInfo info;
        if (zdbg_problem_info(i, &info) && !std::strcmp(info.id, id))
            return i;
    }
    return -1;
}

ZdbgProblemInfo info_of(const char *id) {
    ZdbgProblemInfo info = {};
    zdbg_problem_info(find(id), &info);
    return info;
}

int g_where_calls = 0;
void where(void *user, char *out, size_t size) {
    g_where_calls++;
    std::snprintf(out, size, "%s", static_cast<const char *>(user));
}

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

} // namespace

int main(int argc, char **argv) {
    lang_english_register();

    /* ---- Counts, details and their limit ---- */
    zdbg_problem(&kWarning, "first %d", 1);
    zdbg_problem(&kWarning, "first %d", 1);
    zdbg_problem(&kWarning, "second");
    zdbg_problem(&kNote, nullptr);
    int counts[3];
    ZTEST_CHECK_EQ(zdbg_problem_counts(counts), 2);
    ZTEST_CHECK_EQ(counts[ZDBG_NOTE], 1);
    ZTEST_CHECK_EQ(counts[ZDBG_WARNING], 3);
    ZTEST_CHECK_EQ(counts[ZDBG_ERROR], 0);
    ZdbgProblemInfo w = info_of("test.warning");
    ZTEST_CHECK_EQ(w.count, 3);
    ZTEST_CHECK_EQ(w.detail_count, 2);
    ZTEST_CHECK_STR(w.title_key, "problem.test");
    char detail[64];
    int detail_count = 0;
    ZTEST_CHECK(zdbg_problem_detail(find("test.warning"), 0, detail, sizeof(detail), &detail_count));
    ZTEST_CHECK_STR(detail, "first 1");
    ZTEST_CHECK_EQ(detail_count, 2);
    ZTEST_CHECK(!zdbg_problem_detail(find("test.warning"), 2, detail, sizeof(detail), nullptr));
    for (int i = 0; i < 40; i++)
        zdbg_problem(&kNote, "many %d", i);
    ZTEST_CHECK_EQ(info_of("test.note").detail_count, ZDBG_PROBLEM_DETAILS_KEPT);
    ZTEST_CHECK_EQ(info_of("test.note").count, 41);
    /* The newest comes first in the text, and the details are there. */
    char text[8192];
    zdbg_problems_text(text, sizeof(text));
    const char *note_at = std::strstr(text, "test.note"), *warning_at = std::strstr(text, "test.warning");
    ZTEST_CHECK(note_at && warning_at && note_at < warning_at);
    ZTEST_CHECK(std::strstr(text, "- first 1 (2 times)") != nullptr);
    ZTEST_CHECK(std::strstr(text, "and 9 more with other details") != nullptr);

    /* ---- The place, asked once at the next turn ---- */
    static const char kPlace[] = "field place cf0210";
    zdbg_problems_set_where(where, const_cast<char *>(kPlace));
    zdbg_problems_turn();
    ZTEST_CHECK_EQ(g_where_calls, 1); /* the earlier reports get it now */
    zdbg_problems_turn();
    ZTEST_CHECK_EQ(g_where_calls, 1);
    zdbg_problem(&kWarning, "third");
    ZTEST_CHECK_STR(info_of("test.warning").where, kPlace);
    zdbg_problems_turn();
    ZTEST_CHECK_EQ(g_where_calls, 2);
    ZTEST_CHECK_STR(info_of("test.warning").where, kPlace);

    /* ---- The mark: warnings and errors not seen, never developer problems or notes ---- */
    zdbg_problems_mark_seen();
    ZTEST_CHECK(!zdbg_problems_marks_wanted(true));
    zdbg_problem(&kNote, "a note");
    zdbg_problem(&kDeveloper, "for developers");
    ZTEST_CHECK(!zdbg_problems_marks_wanted(true));
    zdbg_problem(&kWarning, "seen later");
    ZTEST_CHECK(zdbg_problems_marks_wanted(true));
    ZTEST_CHECK(!zdbg_problems_marks_wanted(false)); /* without the tester tools nothing but a notice */
    zdbg_problems_mark_seen();
    ZTEST_CHECK(!zdbg_problems_marks_wanted(true));

    /* ---- The two failures that always show the notice ---- */
    zdbg_report_save_failed("slot %d", 3);
    ZTEST_CHECK(zdbg_problems_marks_wanted(false));
    ZdbgProblemInfo save = info_of("save.failed");
    ZTEST_CHECK_EQ(save.severity, ZDBG_ERROR);
    ZTEST_CHECK(save.flags & ZDBG_PROBLEM_NOTICE);
    ZTEST_CHECK_STR(save.title_key, "problem.save_failed");
    zdbg_report_script_stopped("Class.method at %d", 12);
    ZTEST_CHECK_EQ(info_of("script.stopped").count, 1);
    ZTEST_CHECK(info_of("script.stopped").flags & ZDBG_PROBLEM_NOTICE);

    /* ---- Assertions and the log ---- */
    zdbg_assert_fail(ZDBG_KIND_LIMIT, "/some/folder/file.c", 12, "x <= 4");
    zdbg_assert_fail(ZDBG_KIND_ORIGINAL_BUG, "C:\\folder\\other.c", 7, "a defect");
    ZTEST_CHECK_EQ(info_of("limit").severity, ZDBG_WARNING);
    ZTEST_CHECK_EQ(info_of("original.defect").severity, ZDBG_NOTE);
    ZTEST_CHECK(zdbg_problem_detail(find("limit"), 0, detail, sizeof(detail), nullptr));
    ZTEST_CHECK_STR(detail, "x <= 4 (file.c:12)"); /* no folder of the machine */
    ZTEST_CHECK(zdbg_problem_detail(find("original.defect"), 0, detail, sizeof(detail), nullptr));
    ZTEST_CHECK_STR(detail, "a defect (other.c:7)");
    int channel = zlog_channel("test.channel");
    zlog_write(channel, ZLOG_WARN, "before the bridge");
    ZTEST_CHECK_EQ(find("log.test.channel"), -1);
    zdbg_problems_bridge_log(true);
    zlog_write(channel, ZLOG_INFO, "not a problem");
    zlog_write(channel, ZLOG_WARN, "a warning");
    zlog_write(channel, ZLOG_ERROR, "an error");
    ZdbgProblemInfo logged = info_of("log.test.channel");
    ZTEST_CHECK_EQ(logged.count, 2);
    ZTEST_CHECK_EQ(logged.severity, ZDBG_NOTE); /* the first one's */
    ZTEST_CHECK(logged.flags & ZDBG_PROBLEM_DEVELOPER);
    zdbg_problem(&kWarning, "a line of its own"); /* written on channel "problem", which is not bridged */
    ZTEST_CHECK_EQ(find("log.problem"), -1);
    zdbg_problems_bridge_log(false);
    zlog_write(channel, ZLOG_WARN, "after the bridge");
    ZTEST_CHECK_EQ(info_of("log.test.channel").count, 2);

    /* ---- Several threads at once ---- */
    zdbg_problems_clear();
    ZTEST_CHECK_EQ(zdbg_problem_counts(nullptr), 0);
    std::vector<std::thread> threads;
    for (int t = 0; t < 4; t++)
        threads.emplace_back([t] {
            for (int i = 0; i < 1000; i++)
                zdbg_problem(&kNote, "thread %d", t);
        });
    for (std::thread &thread : threads)
        thread.join();
    ZTEST_CHECK_EQ(info_of("test.note").count, 4000);
    ZTEST_CHECK_EQ(info_of("test.note").detail_count, 4);

    /* ---- The log file of each run, and levels from text ---- */
    std::string folder = std::string(argc > 1 ? argv[1] : ".") + "/problems_logs/";
    std::string command = "mkdir -p '" + folder + "'";
    ZTEST_CHECK_EQ(std::system(command.c_str()), 0);
    for (int run = 0; run < 6; run++) {
        char path[512];
        int handle = zlog_open_run_file(folder.c_str(), "run", 3, path, sizeof(path));
        ZTEST_CHECK(handle > 0);
        zlog_write(channel, ZLOG_INFO, "run %d", run);
        zlog_flush();
        zlog_remove_sink(handle);
        ZTEST_CHECK_STR(path, (folder + "run.log").c_str());
    }
    ZTEST_CHECK(read_all(folder + "run.log").find("run 5") != std::string::npos);
    ZTEST_CHECK(read_all(folder + "run.1.log").find("run 4") != std::string::npos);
    ZTEST_CHECK(read_all(folder + "run.3.log").find("run 2") != std::string::npos);
    ZTEST_CHECK(read_all(folder + "run.4.log").empty()); /* three older files are kept */
    ZTEST_CHECK(read_all(folder + "run.log").find("[info] test.channel: run 5") != std::string::npos);
    ZTEST_CHECK_EQ(zlog_apply_levels("test.channel=error,test.new=debug"), Z_OK);
    ZTEST_CHECK_EQ(zlog_get_level(channel), ZLOG_ERROR);
    ZTEST_CHECK_EQ(zlog_get_level(zlog_channel("test.new")), ZLOG_DEBUG);
    ZTEST_CHECK_EQ(zlog_apply_levels("test.channel=loud"), Z_ERROR_INVALID_ARGUMENT);
    ZTEST_CHECK_EQ(zlog_apply_levels("*=warn"), Z_OK);
    ZTEST_CHECK_EQ(zlog_get_level(zlog_channel("test.new")), ZLOG_WARN);
    ZTEST_CHECK_EQ(zlog_level_from_name("off"), ZLOG_OFF);

    /* ---- What a problem report hides ---- */
    ztest_setenv("HOME", "/home/someone");
    ztest_setenv("USER", "someone");
    ztest_unsetenv("USERNAME");
    ztest_unsetenv("LOGNAME");
    ztest_unsetenv("USERPROFILE");
    ZTEST_CHECK_STR(problem_report_scrub("/home/someone/data/x.zpk and /run/media/someone/disc, someones").c_str(),
                    "~/data/x.zpk and /run/media/USER/disc, someones");
    ZTEST_END();
}
