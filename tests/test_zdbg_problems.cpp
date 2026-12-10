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
#include "zohar/zp.h"
#include "zohar/zrt.h"
#include "ztest.h"

#include <cstdio>
#include <filesystem>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

namespace {

const ZdbgProblem kWarning = {"test.warning", ZDBG_WARNING, "problem.test", nullptr, 0};
const ZdbgProblem kNote = {"test.note", ZDBG_NOTE, "problem.test", nullptr, 0};
const ZdbgProblem kDeveloper = {"test.developer", ZDBG_ERROR, "problem.test", nullptr, ZDBG_PROBLEM_DEVELOPER};
const ZdbgProblem kChurn = {"test.churn", ZDBG_NOTE, "problem.test", nullptr, 0};
const ZdbgProblem kLogged = {"test.logged", ZDBG_NOTE, "problem.test", nullptr, 0};
const ZdbgProblem kOther = {"test.other", ZDBG_NOTE, "problem.test", nullptr, 0};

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

bool has_detail(const char *id, const char *text) {
    char kept[64];
    for (int d = 0; zdbg_problem_detail(find(id), d, kept, sizeof(kept), nullptr); d++) {
        if (!std::strcmp(kept, text))
            return true;
    }
    return false;
}

/* Counts the lines of the log channel "problem" about one id. */
struct LogLines {
    const char *id;
    int count;
};
void count_logged(void *user, int channel, int, const char *text) {
    LogLines *lines = static_cast<LogLines *>(user);
    size_t length = std::strlen(lines->id);
    if (!std::strcmp(zlog_channel_name(channel), "problem") && !std::strncmp(text, lines->id, length) &&
        text[length] == ' ')
        lines->count++;
}

/* The hub's clock while the log is tested, moved by hand. */
uint64_t g_clock_ns = 0;
uint64_t test_clock(void) {
    return g_clock_ns;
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
    /* Past the limit the detail seen longest ago gives way to a new one, never the first: the
     * list keeps how a problem began and what it has been lately, each detail with the logic
     * frame it last came at. */
    zrt_clock_set_mode(ZRT_CLOCK_STEP);
    const uint64_t frame = zrt_clock_frame_count();
    for (int i = 0; i < 40; i++) {
        zrt_clock_wait_frame(1, nullptr);
        zdbg_problem(&kNote, "many %d", i);
    }
    ZTEST_CHECK_EQ(info_of("test.note").detail_count, ZDBG_PROBLEM_DETAILS_KEPT);
    ZTEST_CHECK_EQ(info_of("test.note").count, 41);
    ZTEST_CHECK(zdbg_problem_detail(find("test.note"), 0, detail, sizeof(detail), nullptr));
    ZTEST_CHECK_STR(detail, ""); /* the first report of the note had no detail */
    ZTEST_CHECK(zdbg_problem_detail(find("test.note"), 1, detail, sizeof(detail), nullptr));
    ZTEST_CHECK_STR(detail, "many 39"); /* then the newest */
    ZTEST_CHECK(has_detail("test.note", "many 39"));
    ZTEST_CHECK(has_detail("test.note", "many 9"));
    ZTEST_CHECK(!has_detail("test.note", "many 8"));
    /* The newest comes first in the text, and so does the newest detail of each. */
    char text[8192], line[64];
    zdbg_problems_text(text, sizeof(text));
    const char *note_at = std::strstr(text, "test.note"), *warning_at = std::strstr(text, "test.warning");
    ZTEST_CHECK(note_at && warning_at && note_at < warning_at);
    ZTEST_CHECK(std::strstr(text, "- first 1 (2 times, last at frame ") != nullptr);
    std::snprintf(line, sizeof(line), "- many 39 (at frame %llu)", static_cast<unsigned long long>(frame + 40));
    const char *newest_at = std::strstr(text, line), *older_at = std::strstr(text, "- many 9 (");
    ZTEST_CHECK(newest_at && older_at && newest_at < older_at);
    ZTEST_CHECK(std::strstr(text, "and 9 more not counted above") != nullptr);
    /* A detail that comes again is seen anew and stays; the one seen longest ago gives way. */
    zdbg_problem(&kNote, "many 9");
    zdbg_problem(&kNote, "many 40");
    ZTEST_CHECK(has_detail("test.note", "many 9"));
    ZTEST_CHECK(has_detail("test.note", "many 40"));
    ZTEST_CHECK(!has_detail("test.note", "many 10"));
    ZTEST_CHECK(zdbg_problem_detail(find("test.note"), 2, detail, sizeof(detail), nullptr));
    ZTEST_CHECK_STR(detail, "many 9");
    zdbg_problems_text(text, sizeof(text));
    std::snprintf(line, sizeof(line), "- many 9 (2 times, last at frame %llu)",
                  static_cast<unsigned long long>(frame + 40));
    ZTEST_CHECK(std::strstr(text, line) != nullptr);
    ZTEST_CHECK(std::strstr(text, "and 10 more not counted above") != nullptr);
    /* The occurrences of a detail that gave way join those not counted above, and if it comes
     * again it is counted anew: the counts still add up to the total. */
    zdbg_problem(&kChurn, "begin");
    zdbg_problem(&kChurn, "twice");
    zdbg_problem(&kChurn, "twice");
    for (int i = 0; i < ZDBG_PROBLEM_DETAILS_KEPT - 1; i++)
        zdbg_problem(&kChurn, "churn %d", i);
    ZTEST_CHECK(!has_detail("test.churn", "twice"));
    zdbg_problems_text(text, sizeof(text));
    ZTEST_CHECK(std::strstr(text, "and 2 more not counted above") != nullptr);
    zdbg_problem(&kChurn, "twice");
    ZTEST_CHECK(!has_detail("test.churn", "churn 0"));
    ZTEST_CHECK(zdbg_problem_detail(find("test.churn"), 0, detail, sizeof(detail), nullptr));
    ZTEST_CHECK_STR(detail, "begin");
    ZTEST_CHECK(zdbg_problem_detail(find("test.churn"), 1, detail, sizeof(detail), &detail_count));
    ZTEST_CHECK_STR(detail, "twice");
    ZTEST_CHECK_EQ(detail_count, 1);
    /* The text gives the first detail at the place of its own last occurrence: last while it is
     * the oldest, first once it comes again, and it stays number 0. */
    zdbg_problems_text(text, sizeof(text));
    const char *twice_at = std::strstr(text, "- twice (at frame "), *begin_at = std::strstr(text, "- begin (at frame ");
    ZTEST_CHECK(twice_at && begin_at && twice_at < begin_at);
    zdbg_problem(&kChurn, "begin");
    zdbg_problems_text(text, sizeof(text));
    twice_at = std::strstr(text, "- twice (at frame ");
    begin_at = std::strstr(text, "- begin (2 times, last at frame ");
    ZTEST_CHECK(twice_at && begin_at && begin_at < twice_at);
    ZTEST_CHECK(zdbg_problem_detail(find("test.churn"), 0, detail, sizeof(detail), nullptr));
    ZTEST_CHECK_STR(detail, "begin");
    int kept_count = 0;
    for (int d = 0; zdbg_problem_detail(find("test.churn"), d, nullptr, 0, &detail_count); d++)
        kept_count += detail_count;
    zdbg_problems_text(text, sizeof(text));
    ZTEST_CHECK(std::strstr(text, "and 3 more not counted above") != nullptr);
    ZTEST_CHECK_EQ(kept_count + 3, info_of("test.churn").count);
    /* The id with its details at one moment, as the run report takes it: the same details in the
     * same order as one at a time, and counts that agree with the id's. */
    {
        ZdbgProblemInfo whole = {};
        ZdbgProblemDetail details[ZDBG_PROBLEM_DETAILS_KEPT + 1];
        const int taken = zdbg_problem_snapshot(find("test.churn"), &whole, details, ZDBG_PROBLEM_DETAILS_KEPT + 1);
        ZTEST_CHECK_EQ(taken, ZDBG_PROBLEM_DETAILS_KEPT);
        ZTEST_CHECK_EQ(whole.detail_count, taken);
        ZTEST_CHECK_EQ(whole.count, info_of("test.churn").count);
        int same = 0, total = 0;
        for (int d = 0; d < taken; d++) {
            if (zdbg_problem_detail(find("test.churn"), d, detail, sizeof(detail), &detail_count) &&
                !std::strcmp(detail, details[d].text) && detail_count == details[d].count)
                same++;
            total += details[d].count;
        }
        ZTEST_CHECK_EQ(same, taken);
        ZTEST_CHECK_EQ(total + 3, whole.count);
        ZTEST_CHECK_EQ(zdbg_problem_snapshot(find("test.churn"), nullptr, details, 2), 2);
        ZTEST_CHECK_STR(details[0].text, "begin");
        ZTEST_CHECK_STR(details[1].text, "twice");
        ZTEST_CHECK_EQ(zdbg_problem_snapshot(find("test.churn"), nullptr, nullptr, 0), 0);
        ZTEST_CHECK_EQ(zdbg_problem_snapshot(zdbg_problem_id_count(), &whole, details, 2), -1);
    }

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

    /* ---- The log: the first details of an id as they come, then a line a minute ---- */
    /* Past its first details a problem that keeps coming writes a line when its id has had none
     * for a minute of the hub's clock, here the test's. */
    const uint64_t kSecond = 1000000000ull;
    g_clock_ns = zp_time_ns();
    zdbg_problems_set_clock(test_clock);
    LogLines logged_lines = {"test.logged", 0}, other_lines = {"test.other", 0};
    int logged_sink = zlog_add_sink(count_logged, &logged_lines);
    int other_sink = zlog_add_sink(count_logged, &other_lines);
    for (int i = 0; i < 40; i++)
        zdbg_problem(&kLogged, "logged %d", i);
    zdbg_problem(&kLogged, "logged 39");
    zdbg_problem(&kLogged, "logged 0");
    ZTEST_CHECK_EQ(logged_lines.count, ZDBG_PROBLEM_DETAILS_KEPT); /* a burst adds none */
    zdbg_problem(&kOther, "other");
    ZTEST_CHECK_EQ(other_lines.count, 1);
    g_clock_ns += 59 * kSecond;
    zdbg_problem(&kLogged, "logged 39"); /* a repeat */
    zdbg_problem(&kLogged, "logged 40"); /* a new detail past the first ones */
    ZTEST_CHECK_EQ(logged_lines.count, ZDBG_PROBLEM_DETAILS_KEPT);
    g_clock_ns += kSecond;
    zdbg_problem(&kLogged, "logged 39");
    ZTEST_CHECK_EQ(logged_lines.count, ZDBG_PROBLEM_DETAILS_KEPT + 1);
    g_clock_ns += 10 * kSecond;
    zdbg_problem(&kLogged, "logged 41"); /* the minute starts again at each line */
    ZTEST_CHECK_EQ(logged_lines.count, ZDBG_PROBLEM_DETAILS_KEPT + 1);
    zdbg_problem(&kOther, "other"); /* another id has its own minute: its line was 70 s ago */
    ZTEST_CHECK_EQ(other_lines.count, 2);
    g_clock_ns += 50 * kSecond;
    zdbg_problem(&kLogged, "logged 42");
    ZTEST_CHECK_EQ(logged_lines.count, ZDBG_PROBLEM_DETAILS_KEPT + 2);
    zlog_remove_sink(logged_sink);
    zlog_remove_sink(other_sink);
    zdbg_problems_clear(); /* zp_time_ns is behind the test's clock: nothing outlives it */
    zdbg_problems_set_clock(nullptr);

    /* ---- The log file of each run, and levels from text ---- */
    std::string folder = std::string(argc > 1 ? argv[1] : ".") + "/problems_logs/";
    std::filesystem::create_directories(folder);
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
