/* The problems section of a run report written while the same problem comes again. The hub's
 * accessors that read a problem one piece at a time are replaced with --wrap of the GNU linkers
 * (built where ZOHAR_GAME_LINK_TESTS is on): after each call to one of them, the problem comes again
 * with its oldest kept detail, which moves that detail up to number 1. A report that read the
 * details one call at a time would then list one detail twice and leave another out. The report
 * takes each problem with its details at one moment, and lists the first detail and the newest ones
 * once each, with the counts of that moment. */
#include "strings/english.h"
#include "zohar/zdbg_problems.h"
#include "zohar/zreport.h"
#include "ztest.h"

#include <cstdio>
#include <cstring>
#include <set>
#include <string>

extern "C" {
bool __real_zdbg_problem_info(int index, ZdbgProblemInfo *out);
bool __real_zdbg_problem_detail(int index, int detail, char *out, size_t size, int *count);
bool __wrap_zdbg_problem_info(int index, ZdbgProblemInfo *out);
bool __wrap_zdbg_problem_detail(int index, int detail, char *out, size_t size, int *count);
}

namespace {

const ZdbgProblem kRace = {"test.race", ZDBG_NOTE, "problem.test", nullptr, 0};
bool g_armed = false;
int g_repeats = 0;

/* The problem comes again with its oldest kept detail, while the report is being written. */
void come_again() {
    if (!g_armed)
        return;
    g_armed = false;
    ZdbgProblemInfo info;
    for (int i = 0; __real_zdbg_problem_info(i, &info); i++) {
        char oldest[64];
        if (!std::strcmp(info.id, kRace.id) &&
            __real_zdbg_problem_detail(i, info.detail_count - 1, oldest, sizeof(oldest), nullptr)) {
            zdbg_problem(&kRace, "%s", oldest);
            g_repeats++;
            break;
        }
    }
    g_armed = true;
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

bool __wrap_zdbg_problem_info(int index, ZdbgProblemInfo *out) {
    const bool found = __real_zdbg_problem_info(index, out);
    come_again();
    return found;
}

bool __wrap_zdbg_problem_detail(int index, int detail, char *out, size_t size, int *count) {
    const bool found = __real_zdbg_problem_detail(index, detail, out, size, count);
    come_again();
    return found;
}

int main(int argc, char **argv) {
    const std::string folder = argc > 1 ? argv[1] : ".";
    lang_english_register();
    zdbg_problems_clear();
    /* Ten details: the hub keeps "detail 0" as number 0 and the others newest first. */
    for (int i = 0; i < 10; i++)
        zdbg_problem(&kRace, "detail %d", i);

    const std::string path = folder + "/test_zreport_problems.json";
    std::remove(path.c_str());
    ZTEST_CHECK(zreport_start(path.c_str(), nullptr));
    g_armed = true;
    ZTEST_CHECK_EQ(zreport_write(0), Z_OK);
    g_armed = false;
    zreport_reset();
    const std::string text = read_all(path);
    std::printf("%s", text.c_str());
    std::printf("the problem came again %d times while the report was written\n", g_repeats);

    const size_t start = text.find("{\"id\": \"test.race\"");
    ZTEST_CHECK(start != std::string::npos);
    const size_t list = text.find("\"details\": [", start);
    const size_t end = text.find(']', list);
    ZTEST_CHECK(list != std::string::npos && end != std::string::npos);
    if (start == std::string::npos || list == std::string::npos || end == std::string::npos)
        ZTEST_END();
    const std::string problem = text.substr(start, list - start);
    const std::string details = text.substr(list, end + 1 - list);

    /* Each detail once. */
    std::set<std::string> seen;
    int listed = 0;
    for (size_t at = details.find("\"text\": \""); at != std::string::npos; at = details.find("\"text\": \"", at + 1)) {
        const size_t from = at + std::strlen("\"text\": \"");
        const std::string one = details.substr(from, details.find('"', from) - from);
        if (!seen.insert(one).second)
            std::fprintf(stderr, "listed twice: %s\n", one.c_str());
        listed++;
    }
    ZTEST_CHECK_EQ(listed, 8);
    ZTEST_CHECK_EQ(static_cast<int>(seen.size()), listed);

    /* The first detail and the seven newest of one moment, with the count of that moment. */
    ZTEST_CHECK(problem.find("\"count\": 10,") != std::string::npos);
    ZTEST_CHECK(problem.find("\"details_kept\": 10,") != std::string::npos);
    std::string expected = "\"details\": [{\"text\": \"detail 0\", \"count\": 1}";
    for (int i = 9; i >= 3; i--)
        expected += ", {\"text\": \"detail " + std::to_string(i) + "\", \"count\": 1}";
    expected += "]";
    ZTEST_CHECK_STR(details.c_str(), expected.c_str());
    std::remove(path.c_str());

    ZTEST_END();
}
