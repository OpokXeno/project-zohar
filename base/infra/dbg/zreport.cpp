/* The run report (zreport.h): its JSON writer, the counters every game shares, and the order in
 * which the program's members and the game's sections are written. */
#include "zohar/zreport.h"

#include "zohar/zdbg_content.h"
#include "zohar/zdbg_problems.h"
#include "zohar/zdbg_stand_in.h"
#include "zohar/zlog.h"
#include "zohar/zr_gpu.h"
#include "zohar/zr_scene.h"
#include "zohar/zrt.h"
#include "zohar/zstr.h"

#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

/* ---- The writer ---- */

struct ZreportWriter {
    FILE *file;
    struct Level {
        bool lines;
        bool array;
        int members;
    };
    std::vector<Level> levels;
    bool failed = false;
};

namespace {

void put_raw(ZreportWriter *w, const char *text) {
    if (std::fputs(text, w->file) < 0)
        w->failed = true;
}

void put_indent(ZreportWriter *w, size_t depth) {
    for (size_t i = 0; i < depth; i++)
        put_raw(w, "  ");
}

void put_text(ZreportWriter *w, const char *text) {
    char escaped[8];

    if (std::fputc('"', w->file) == EOF)
        w->failed = true;
    for (const unsigned char *c = reinterpret_cast<const unsigned char *>(text ? text : ""); *c; c++) {
        if (*c == '"' || *c == '\\') {
            escaped[0] = '\\';
            escaped[1] = static_cast<char>(*c);
            escaped[2] = 0;
            put_raw(w, escaped);
        } else if (*c < 0x20 || *c >= 0x80) {
            std::snprintf(escaped, sizeof(escaped), "\\u%04x", *c);
            put_raw(w, escaped);
        } else if (std::fputc(*c, w->file) == EOF) {
            w->failed = true;
        }
    }
    if (std::fputc('"', w->file) == EOF)
        w->failed = true;
}

/* The separator and the key before a new member of the innermost container. */
void begin_member(ZreportWriter *w, const char *key) {
    if (w->levels.empty())
        return;
    ZreportWriter::Level &level = w->levels.back();

    if (level.members > 0)
        put_raw(w, level.lines ? "," : ", ");
    if (level.lines) {
        put_raw(w, "\n");
        put_indent(w, w->levels.size());
    }
    level.members++;
    if (!level.array) {
        put_text(w, key ? key : "");
        put_raw(w, ": ");
    }
}

void open_container(ZreportWriter *w, const char *key, int lines, bool array) {
    begin_member(w, key);
    put_raw(w, array ? "[" : "{");
    w->levels.push_back({lines != 0, array, 0});
}

void close_container(ZreportWriter *w, bool array) {
    if (w->levels.size() <= 1 || w->levels.back().array != array)
        return; /* the top level closes with the writer */
    ZreportWriter::Level level = w->levels.back();

    w->levels.pop_back();
    if (level.lines && level.members > 0) {
        put_raw(w, "\n");
        put_indent(w, w->levels.size());
    }
    put_raw(w, array ? "]" : "}");
}

} // namespace

ZreportWriter *zreport_writer_create(FILE *file) {
    if (!file)
        return nullptr;
    ZreportWriter *w = new ZreportWriter;

    w->file = file;
    put_raw(w, "{");
    w->levels.push_back({true, false, 0});
    return w;
}

int zreport_writer_finish(ZreportWriter *writer) {
    if (!writer)
        return Z_ERROR_INVALID_ARGUMENT;
    while (writer->levels.size() > 1)
        close_container(writer, writer->levels.back().array);
    put_raw(writer, writer->levels.back().members > 0 ? "\n}\n" : "}\n");
    bool failed = writer->failed;

    delete writer;
    return failed ? Z_ERROR_IO : Z_OK;
}

void zreport_begin_object(ZreportWriter *writer, const char *key, int lines) {
    if (writer)
        open_container(writer, key, lines, false);
}

void zreport_end_object(ZreportWriter *writer) {
    if (writer)
        close_container(writer, false);
}

void zreport_begin_array(ZreportWriter *writer, const char *key, int lines) {
    if (writer)
        open_container(writer, key, lines, true);
}

void zreport_end_array(ZreportWriter *writer) {
    if (writer)
        close_container(writer, true);
}

void zreport_int(ZreportWriter *writer, const char *key, long long value) {
    char text[32];

    if (!writer)
        return;
    begin_member(writer, key);
    std::snprintf(text, sizeof(text), "%lld", value);
    put_raw(writer, text);
}

void zreport_uint(ZreportWriter *writer, const char *key, unsigned long long value) {
    char text[32];

    if (!writer)
        return;
    begin_member(writer, key);
    std::snprintf(text, sizeof(text), "%llu", value);
    put_raw(writer, text);
}

void zreport_string(ZreportWriter *writer, const char *key, const char *text) {
    if (!writer)
        return;
    begin_member(writer, key);
    put_text(writer, text);
}

void zreport_null(ZreportWriter *writer, const char *key) {
    if (!writer)
        return;
    begin_member(writer, key);
    put_raw(writer, "null");
}

void zreport_stringf(ZreportWriter *writer, const char *key, const char *format, ...) {
    char text[1024];
    va_list args;

    va_start(args, format);
    std::vsnprintf(text, sizeof(text), format, args);
    va_end(args);
    zreport_string(writer, key, text);
}

/* ---- The running report ---- */

namespace {

const int kMessageLimit = 400;
const int kMessageText = 240;
const int kChannelText = 24;
const int kSectionLimit = 16;
const int kKeepLimit = 4;
const int kProblemDetails = 8;

struct Message {
    char channel[kChannelText];
    char text[kMessageText];
    int level;
    unsigned long count;
    unsigned long phase_count;
};

struct Section {
    std::string name;
    ZreportSectionWriter writer;
    void *user;
};

struct Report {
    std::string path;
    ZrContext *render = nullptr;
    bool running = false;
    int sink = -1;
    unsigned long frames = 0;
    std::vector<Section> sections;
    std::string phase;
    bool (*phase_active)(void *user) = nullptr;
    void *phase_user = nullptr;
    std::vector<std::string> keep;
    std::mutex lock; /* the messages: the log reaches the sink from any thread */
    std::vector<Message> messages;
    unsigned long messages_dropped = 0;
};

Report &report() {
    static Report r;
    return r;
}

void log_sink(void *, int channel, int level, const char *text) {
    Report &r = report();

    if (!text)
        return;
    if (level < ZLOG_WARN) {
        bool keep = false;

        for (const std::string &piece : r.keep)
            keep = keep || std::strstr(text, piece.c_str()) != nullptr;
        if (!keep)
            return;
    }
    const char *name = zlog_channel_name(channel);
    bool phase = zreport_phase_active();
    std::lock_guard<std::mutex> hold(r.lock);

    for (Message &m : r.messages) {
        if (m.level == level && std::strncmp(m.text, text, kMessageText - 1) == 0 &&
            std::strcmp(m.channel, name ? name : "") == 0) {
            m.count++;
            if (phase)
                m.phase_count++;
            return;
        }
    }
    if (static_cast<int>(r.messages.size()) >= kMessageLimit) {
        r.messages_dropped++;
        return;
    }
    Message m = {};

    std::snprintf(m.channel, sizeof(m.channel), "%s", name ? name : "");
    std::snprintf(m.text, sizeof(m.text), "%s", text);
    m.level = level;
    m.count = 1;
    m.phase_count = phase ? 1 : 0;
    r.messages.push_back(m);
}

const char *level_text(int level) {
    return level >= ZLOG_ERROR ? "error" : level == ZLOG_WARN ? "warn" : "info";
}

const char *severity_text(ZdbgSeverity severity) {
    return severity == ZDBG_ERROR ? "error" : severity == ZDBG_WARNING ? "warning" : "note";
}

/* Where the scene's vertex stage ran: the stage in use, the items of the last frame by where their
 * stage ran (processor, card, and kept on the processor for wide normals, for joints beyond the
 * item's matrices, for want of room), the vertices of that frame and those on the card, and in the
 * comparison the totals of the vertices and triangle decisions compared and those that differ,
 * for the integer passes and the native ones. */
void write_vertex_stage(ZreportWriter *w, ZrContext *render, const ZrSceneStats &stats) {
    static const char *const names[ZR_VERTEX_STAGE_COUNT] = {"precise", "fast", "very_fast", "compare"};
    int stage = render ? zr_scene_vertex_stage(render) : ZR_VERTEX_STAGE_PRECISE;

    if (stage < 0 || stage >= ZR_VERTEX_STAGE_COUNT)
        stage = ZR_VERTEX_STAGE_PRECISE;
    zreport_begin_object(w, "vertex_stage", 0);
    zreport_string(w, "stage", names[stage]);
    zreport_int(w, "card", render ? zr_scene_vertex_stage_card(render) : -1);
    zreport_begin_array(w, "items_by_stage", 0);
    for (int i = 0; i < ZR_ITEM_STAGE_COUNT; i++)
        zreport_uint(w, nullptr, stats.items_by_stage[i]);
    zreport_end_array(w);
    zreport_uint(w, "vertices", stats.vertices_in);
    zreport_uint(w, "vertices_card", stats.vertices_card);
    if (stage == ZR_VERTEX_STAGE_COMPARE) {
        static ZrVertexStageCompare compare;
        unsigned long long totals[2][4] = {};

        zr_scene_vertex_stage_compare(&compare);
        for (int family = 0; family < ZR_FAMILY_COUNT; family++)
            for (int variant = 0; variant < ZR_VSTAGE_VARIANTS; variant++)
                for (int side = 0; side < 2; side++) {
                    const ZrVertexStageDiff &d = side ? compare.native[family][variant] : compare.integer[family][variant];
                    totals[side][0] += d.vertices;
                    totals[side][1] += d.differ;
                    totals[side][2] += d.triangles;
                    totals[side][3] += d.triangles_differ;
                }
        zreport_uint(w, "compared_frames", static_cast<unsigned long long>(compare.frames));
        for (int side = 0; side < 2; side++) {
            zreport_begin_object(w, side ? "native" : "integer", 0);
            zreport_uint(w, "vertices", totals[side][0]);
            zreport_uint(w, "differ", totals[side][1]);
            zreport_uint(w, "triangles", totals[side][2]);
            zreport_uint(w, "triangles_differ", totals[side][3]);
            zreport_end_object(w);
        }
    }
    zreport_end_object(w);
}

void write_draw(ZreportWriter *w, const ZrSceneStats &stats) {
    zreport_begin_object(w, "draw", 0);
    zreport_uint(w, "views", stats.views);
    zreport_uint(w, "items", stats.items);
    zreport_uint(w, "items_skipped", stats.items_skipped);
    zreport_uint(w, "triangles_out", stats.triangles_out);
    zreport_uint(w, "untextured_runs", stats.untextured_runs);
    zreport_uint(w, "models_culled_by_caller", stats.models_culled_by_caller);
    zreport_uint(w, "blocks_culled_by_caller", stats.blocks_culled_by_caller);
    zreport_uint(w, "items_culled", stats.items_culled);
    zreport_uint(w, "blocks_given", stats.blocks_given);
    zreport_uint(w, "blocks_hidden", stats.blocks_hidden);
    zreport_begin_array(w, "cull_kept_by_test", 0);
    for (int i = 0; i < ZR_CULL_REASON_COUNT; i++)
        zreport_uint(w, nullptr, stats.cull_kept_by_test[i]);
    zreport_end_array(w);
    zreport_uint(w, "cull_left_by_test_tested", stats.cull_left_by_test_tested);
    zreport_uint(w, "cull_left_by_test_untested", stats.cull_left_by_test_untested);
    zreport_uint(w, "depth_writes_after_scene", stats.depth_writes_after_scene);
    zreport_begin_array(w, "items_by_family", 0);
    for (int i = 0; i < ZR_FAMILY_COUNT; i++)
        zreport_uint(w, nullptr, stats.items_by_family[i]);
    zreport_end_array(w);
    zreport_end_object(w);
}

void write_stand_ins(ZreportWriter *w, const std::string &phase) {
    for (int list = 0; list < zdbg_missing_list_count(); list++) {
        const char *name;
        unsigned long count;

        zreport_begin_array(w, zdbg_missing_list_key(list), 1);
        for (int i = 0; zdbg_missing_entry(list, i, &name, &count); i++) {
            zreport_begin_object(w, nullptr, 0);
            zreport_string(w, "name", name);
            zreport_uint(w, "calls", count);
            zreport_end_object(w);
        }
        zreport_end_array(w);
    }
    zreport_begin_array(w, "stand_ins", 1);
    for (const ZdbgStandIn *s = zdbg_stand_in_first(); s; s = s->next) {
        zreport_begin_object(w, nullptr, 0);
        zreport_string(w, "name", s->name);
        zreport_uint(w, "calls", s->count);
        if (!phase.empty())
            zreport_uint(w, (phase + "_calls").c_str(), s->phase_count);
        zreport_begin_array(w, zdbg_stand_in_context_key(), 0);
        for (int slot = 0; slot < ZDBG_STAND_IN_CONTEXTS && s->contexts[slot][0]; slot++) {
            zreport_begin_object(w, nullptr, 0);
            zreport_string(w, "name", s->contexts[slot]);
            zreport_uint(w, "calls", s->context_counts[slot]);
            zreport_end_object(w);
        }
        zreport_end_array(w);
        zreport_end_object(w);
    }
    zreport_end_array(w);
}

void write_messages(ZreportWriter *w, Report &r) {
    std::lock_guard<std::mutex> hold(r.lock);

    zreport_uint(w, "messages_dropped", r.messages_dropped);
    zreport_begin_array(w, "messages", 1);
    for (const Message &m : r.messages) {
        zreport_begin_object(w, nullptr, 0);
        zreport_string(w, "channel", m.channel);
        zreport_string(w, "level", level_text(m.level));
        zreport_uint(w, "count", m.count);
        if (!r.phase.empty())
            zreport_uint(w, (r.phase + "_count").c_str(), m.phase_count);
        zreport_string(w, "text", m.text);
        zreport_end_object(w);
    }
    zreport_end_array(w);
}

/* Every problem of the hub in the order the ids first came: id, severity, count, the logic frames
 * of the first and the last occurrence, the English title, where the last one happened, and the
 * first detail and the newest ones with their counts. Each problem is taken with its details at
 * one moment, so that one that comes again meanwhile cannot list a detail twice. */
void write_problems(ZreportWriter *w) {
    int counts[3] = {};

    zdbg_problem_counts(counts);
    zreport_begin_object(w, "problems", 1);
    zreport_int(w, "errors", counts[ZDBG_ERROR]);
    zreport_int(w, "warnings", counts[ZDBG_WARNING]);
    zreport_int(w, "notes", counts[ZDBG_NOTE]);
    zreport_begin_array(w, "list", 1);
    for (int i = 0, n = zdbg_problem_id_count(); i < n; i++) {
        ZdbgProblemInfo info;
        ZdbgProblemDetail details[kProblemDetails];
        int kept = zdbg_problem_snapshot(i, &info, details, kProblemDetails);

        if (kept < 0)
            continue;
        const char *title = info.title_key ? zstr_english(info.title_key) : nullptr;

        zreport_begin_object(w, nullptr, 0);
        zreport_string(w, "id", info.id);
        zreport_string(w, "severity", severity_text(info.severity));
        zreport_int(w, "count", info.count);
        zreport_uint(w, "first_frame", info.first_frame);
        zreport_uint(w, "last_frame", info.last_frame);
        zreport_string(w, "title", title ? title : (info.title_key ? info.title_key : info.id));
        zreport_int(w, "developer", (info.flags & ZDBG_PROBLEM_DEVELOPER) ? 1 : 0);
        zreport_string(w, "where", info.where);
        zreport_int(w, "details_kept", info.detail_count);
        zreport_begin_array(w, "details", 0);
        for (int d = 0; d < kept; d++) {
            zreport_begin_object(w, nullptr, 0);
            zreport_string(w, "text", details[d].text);
            zreport_int(w, "count", details[d].count);
            zreport_end_object(w);
        }
        zreport_end_array(w);
        zreport_end_object(w);
    }
    zreport_end_array(w);
    zreport_end_object(w);
}

/* What the debug actions did: how many that change the game ran (a run with any is modified by
 * them), and every request kept, with its frame, the line, the status and the result. */
void write_debug_actions(ZreportWriter *w) {
    int total = zdbg_action_record_count();

    zreport_begin_object(w, "debug_actions", 1);
    zreport_int(w, "session_changes", zdbg_session_changes());
    zreport_int(w, "modified", zdbg_session_changes() > 0 ? 1 : 0);
    zreport_int(w, "requests", total);
    zreport_begin_array(w, "records", 1);
    for (int i = 0; i < total; i++) {
        ZdbgActionRecord record;

        if (!zdbg_action_record(i, &record))
            continue;
        zreport_begin_object(w, nullptr, 0);
        zreport_uint(w, "frame", record.frame);
        zreport_string(w, "line", record.line);
        zreport_int(w, "status", record.status);
        zreport_int(w, "changes_game", (record.flags & ZDBG_CHANGES_GAME) ? 1 : 0);
        zreport_string(w, "result", record.result);
        zreport_end_object(w);
    }
    zreport_end_array(w);
    zreport_end_object(w);
}

} // namespace

bool zreport_start(const char *path, ZrContext *render) {
    Report &r = report();

    if (r.running)
        return true;
    if (!path || !*path)
        return false;
    r.path = path;
    r.render = render;
    r.running = true;
    r.sink = zlog_add_sink(log_sink, nullptr);
    return true;
}

bool zreport_running(void) {
    return report().running;
}

const char *zreport_path(void) {
    Report &r = report();
    return r.running ? r.path.c_str() : nullptr;
}

void zreport_frame(void) {
    Report &r = report();

    if (r.running)
        r.frames++;
}

unsigned long zreport_frames(void) {
    return report().frames;
}

void zreport_add_section(const char *name, ZreportSectionWriter writer, void *user) {
    Report &r = report();

    if (!name || !writer)
        return;
    for (Section &s : r.sections) {
        if (s.name == name) {
            s.writer = writer;
            s.user = user;
            return;
        }
    }
    if (static_cast<int>(r.sections.size()) < kSectionLimit)
        r.sections.push_back({name, writer, user});
}

void zreport_set_phase(const char *name, bool (*active)(void *user), void *user) {
    Report &r = report();

    r.phase = name ? name : "";
    r.phase_active = active;
    r.phase_user = user;
}

bool zreport_phase_active(void) {
    Report &r = report();
    return r.phase_active && r.phase_active(r.phase_user);
}

void zreport_keep_info_containing(const char *piece) {
    Report &r = report();

    if (!piece || !*piece)
        return;
    for (const std::string &p : r.keep) {
        if (p == piece)
            return;
    }
    if (static_cast<int>(r.keep.size()) < kKeepLimit)
        r.keep.push_back(piece);
}

int zreport_write(int exit_reason) {
    Report &r = report();

    if (!r.running)
        return Z_ERROR_INVALID_ARGUMENT;
    std::string temporary = r.path + ".part";
    FILE *file = std::fopen(temporary.c_str(), "wb"); /* binary: the same bytes on every system */

    if (!file) {
        zlog_write(zlog_channel("report"), ZLOG_WARN, "the report '%s' cannot be written", r.path.c_str());
        return Z_ERROR_IO;
    }
    /* The scene counters are those of the last executed frame: with a render thread the last
     * submitted frame is drawn first, and with the vertex stage on the card its triangle counts
     * come back, so the report is the same with and without either. */
    ZrSceneStats stats;

    std::memset(&stats, 0, sizeof(stats));
    if (r.render)
        zr_scene_settle(r.render);
    zr_scene_last_stats(&stats);

    ZreportWriter *w = zreport_writer_create(file);
    zreport_int(w, "exit_reason", exit_reason);
    zreport_uint(w, "frames", r.frames);
    zreport_uint(w, "logic_frames", static_cast<unsigned long long>(zrt_clock_frame_count()));
    zreport_uint(w, "gpu_errors",
                 r.render ? static_cast<unsigned long long>(zr_gpu_error_count(zr_context_gpu(r.render))) : 0ull);
    for (const Section &s : r.sections)
        s.writer(w, s.user);
    zreport_begin_object(w, "asserts", 0);
    zreport_uint(w, "invariant", static_cast<unsigned long long>(zdbg_assert_count(ZDBG_KIND_INVARIANT)));
    zreport_uint(w, "limit", static_cast<unsigned long long>(zdbg_assert_count(ZDBG_KIND_LIMIT)));
    zreport_uint(w, "original_bug", static_cast<unsigned long long>(zdbg_assert_count(ZDBG_KIND_ORIGINAL_BUG)));
    zreport_end_object(w);
    write_draw(w, stats);
    write_vertex_stage(w, r.render, stats);
    write_stand_ins(w, r.phase);
    write_problems(w);
    write_debug_actions(w);
    write_messages(w, r);
    int status = zreport_writer_finish(w);

    if (std::fclose(file) != 0)
        status = Z_ERROR_IO;
#ifdef _WIN32
    /* The system's rename does not replace a file that exists. */
    if (status == Z_OK)
        std::remove(r.path.c_str());
#endif
    if (status == Z_OK && std::rename(temporary.c_str(), r.path.c_str()) != 0)
        status = Z_ERROR_IO;
    if (status != Z_OK)
        zlog_write(zlog_channel("report"), ZLOG_WARN, "the report '%s' cannot be written", r.path.c_str());
    return status;
}

void zreport_reset(void) {
    Report &r = report();

    if (r.sink >= 0)
        zlog_remove_sink(r.sink);
    r.sink = -1;
    r.running = false;
    r.path.clear();
    r.render = nullptr;
    r.frames = 0;
    r.sections.clear();
    r.phase.clear();
    r.phase_active = nullptr;
    r.phase_user = nullptr;
    r.keep.clear();
    std::lock_guard<std::mutex> hold(r.lock);
    r.messages.clear();
    r.messages_dropped = 0;
}
