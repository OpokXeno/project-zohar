/* The float trap of the program (float_trap.h). */
#include "float_trap.h"

#include "zohar/zdbg_problems.h"
#include "zohar/zlog.h"
#include "zohar/zreport.h"
#include "zohar/zrt.h"

#include <set>
#include <vector>

namespace {

const ZdbgProblem kDivide = {"float.divide", ZDBG_WARNING, "problem.float.divide", nullptr, ZDBG_PROBLEM_DEVELOPER};
const ZdbgProblem kInvalid = {"float.invalid", ZDBG_WARNING, "problem.float.invalid", nullptr, ZDBG_PROBLEM_DEVELOPER};

std::set<uint64_t> g_reported;

std::vector<ZrtFloatSite> sites() {
    std::vector<ZrtFloatSite> out(1024);
    const int n = zrt_float_trap_sites(out.data(), static_cast<int>(out.size()));
    out.resize(static_cast<size_t>(n) < out.size() ? static_cast<size_t>(n) : out.size());
    return out;
}

void write_section(ZreportWriter *w, void *) {
    zreport_begin_array(w, "float_trap", 1);
    for (const ZrtFloatSite &site : sites()) {
        zreport_begin_object(w, nullptr, 0);
        zreport_string(w, "kind", site.division_by_zero ? "division_by_zero" : "invalid");
        zreport_string(w, "operation", site.operation);
        zreport_int(w, "packed", site.packed ? 1 : 0);
        zreport_stringf(w, "address", "0x%llx", static_cast<unsigned long long>(site.address));
        zreport_uint(w, "count", site.count);
        zreport_begin_array(w, "callers", 0);
        for (int i = 0; i < site.caller_count; i++)
            zreport_stringf(w, nullptr, "0x%llx", static_cast<unsigned long long>(site.callers[i]));
        zreport_end_array(w);
        zreport_end_object(w);
    }
    zreport_end_array(w);
}

} // namespace

bool float_trap_start() {
    const bool started = zrt_float_trap_start();
    zlog_write(zlog_channel("float"), started ? ZLOG_INFO : ZLOG_WARN,
               started ? "the float trap runs" : "the float trap does not exist on this system");
    return started;
}

void float_trap_report() {
    if (zrt_float_trap_running())
        zreport_add_section("float_trap", write_section, nullptr);
}

void float_trap_turn() {
    static int known = 0;
    if (!zrt_float_trap_running() || zrt_float_trap_sites(nullptr, 0) == known)
        return;
    const std::vector<ZrtFloatSite> all = sites();
    known = static_cast<int>(all.size());
    for (const ZrtFloatSite &site : all)
        if (g_reported.insert(site.address).second)
            zdbg_problem(site.division_by_zero ? &kDivide : &kInvalid, "%s%s at 0x%llx, called from 0x%llx",
                         site.operation, site.packed ? " (packed)" : "", static_cast<unsigned long long>(site.address),
                         static_cast<unsigned long long>(site.caller_count ? site.callers[0] : 0));
}
