/* The debugging facilities of a session (debug_wiring.h). */
#include "debug_wiring.h"
#include "problem_report.h"

#include "zohar/zdbg.h"
#include "zohar/zdbg_content.h"
#include "zohar/zdbg_problems.h"
#include "zohar/zlog.h"
#include "zohar/zp.h"
#include "zohar/zr_scene.h"
#include "zohar/zrt.h"
#include "zohar/zstr.h"

#include <cstdio>

/* Whether the overlay shows and accepts what changes the game (travel, battles, the party,
 * items, story flags) without the person turning the setting on: the setting's default. */
static const bool kTesterToolsDefault = false;

struct DebugWiring {
    ZdbgOverlay *overlay = nullptr;
    DebugOptions options;
    int log = 0;
    uint64_t flushed_ns = 0; /* when the log file was last written to the disk */
};

namespace {

const ZstrEntry kStrings[] = {
    {"settings.group.debug", "Debugging"},
    {"settings.debug.tester_tools.label", "Tester tools"},
};

/* base.note: a line in the log at this frame, to mark a moment of a run. */
int run_note(void *, const int *, const char *const *texts, char *result, size_t size) {
    std::snprintf(result, size, "%s", texts[0][0] ? texts[0] : "(no text)");
    return Z_OK;
}

/* Where the play is, for the problems: asked at the turn after a report. */
void where_for_problems(void *user, char *out, size_t size) {
    problem_where_text(static_cast<const ZGameModule *>(user), out, size);
}

void register_program_content(DebugWiring *d, const DebugStart &start) {
    if (d->overlay) {
        ZdbgPanelDesc panel = {};
        panel.id = "base.scene";
        panel.title_key = "Scene";
        panel.group = ZDBG_GROUP_GRAPHICS;
        panel.audience = ZDBG_FOR_DEVELOPER;
        panel.draw = zr_scene_inspector_panel;
        zdbg_add_panel(&panel);
        panel.id = "base.performance";
        panel.title_key = "Performance";
        panel.draw = perf_stats_draw_panel;
        panel.user = start.stats;
        zdbg_add_panel(&panel);
    }
    static const ZdbgParam kNoteParams[] = {{"text", ZDBG_PARAM_TEXT, 0, 0, 0, nullptr}};
    ZdbgActionDesc action = {};
    action.id = "base.note";
    action.label_key = "Write a note in the log";
    action.help_key = "Writes the text in the log with the logic frame, to mark a moment of a run: "
                      "base.note text=\"the door opens here\".";
    action.audience = ZDBG_FOR_DEVELOPER;
    action.params = kNoteParams;
    action.param_count = 1;
    action.run = run_note;
    zdbg_add_action(&action);
}

} // namespace

void debug_register_options(ZcfgRegistry *r, DebugOptions *out) {
    zstr_add_table(kStrings, static_cast<int>(sizeof(kStrings) / sizeof(kStrings[0])));
    ZcfgMeta now = {"settings.debug.tester_tools", ZCFG_APPLY_NOW};
    out->tester_tools = zcfg_register_bool(r, "debug.tester_tools", kTesterToolsDefault, &now);
    zcfg_set_description(out->tester_tools,
                         "The panels and actions of the debug overlay (F1) that change the game: travel to another "
                         "place, start a battle, change the party, the items, the money or the story flags. They are "
                         "for testing and can break a play session. On: the overlay shows them and its console "
                         "accepts them. Off (default): the overlay shows only the panels that read. Takes effect at "
                         "once.");
}

DebugWiring *debug_start(const DebugStart &start) {
    DebugWiring *d = new DebugWiring();
    d->options = start.options;
    d->log = start.log;
    if (d->options.tester_tools)
        zdbg_set_game_changes_allowed(zcfg_get_bool(d->options.tester_tools));
    if (start.has_surface) {
        d->overlay = zdbg_overlay_create(start.window, zr_context_gpu(start.render));
        perf_stats_set_overlay(start.stats, d->overlay);
    }
    /* The problems of the session: the log's warnings count among them, each knows where in the
     * game it happened, and a tester can save them in a report. */
    zdbg_problems_bridge_log(true);
    zdbg_problems_set_where(where_for_problems, const_cast<ZGameModule *>(start.game));
    ProblemReportSources report;
    report.game = start.game;
    report.render = start.render;
    report.settings = start.settings;
    report.log = start.log;
    problem_report_register(report);
    register_program_content(d, start);
    if (start.game && start.game->register_debug)
        start.game->register_debug();
    if (!d->overlay)
        return d;
    /* Where the panels were and which were open, kept beside the settings. A run that names
     * its panels or that nobody watches always starts from the same layout. */
    char folder[1024];
    std::string path = start.layout_file;
    if (path.empty() && start.keep_layout && start.panels.empty() &&
        zp_path(ZP_PATH_CONFIG, folder, sizeof(folder)) == Z_OK)
        path = std::string(folder) + "debug_layout.ini";
    if (!path.empty()) {
        if (zdbg_overlay_set_layout_file(d->overlay, path.c_str()) != Z_OK)
            zlog_write(d->log, ZLOG_WARN, "the layout of the debug panels in '%s' cannot be read", path.c_str());
    }
    if (!start.panels.empty())
        zdbg_overlay_open_panels(d->overlay, start.panels.c_str());
    zdbg_overlay_set_marks(d->overlay, start.marks);
    zdbg_overlay_set_visible(d->overlay, start.shown);
    return d;
}

ZdbgOverlay *debug_overlay(const DebugWiring *d) {
    return d ? d->overlay : nullptr;
}

bool debug_submit_command_line(DebugWiring *d, const std::vector<std::string> &lines) {
    for (const std::string &line : lines) {
        char error[256];
        if (zdbg_action_submit(line.c_str(), ZDBG_FROM_COMMAND_LINE, error, sizeof(error)) != Z_OK) {
            zlog_write(d->log, ZLOG_ERROR, "the debug action '%s' is not valid: %s", line.c_str(), error);
            return false;
        }
        zlog_write(d->log, ZLOG_INFO, "debug action queued: %s", line.c_str());
    }
    return true;
}

void debug_turn(DebugWiring *d, bool deterministic, bool unfocused) {
    if (d->options.tester_tools)
        zdbg_set_game_changes_allowed(zcfg_get_bool(d->options.tester_tools));
    ZdbgDetectorContext context = {};
    context.frame = zrt_clock_frame_count();
    context.now_ns = zp_time_ns();
    context.deterministic = deterministic;
    context.settings_page_open = d->overlay && zdbg_overlay_page_open(d->overlay);
    context.unfocused = unfocused;
    zdbg_detectors_run(&context);
    zdbg_problems_turn();
    /* The log file reaches the disk every two seconds, so that little is lost when the process
     * ends abruptly. */
    if (context.now_ns - d->flushed_ns > 2000000000ull) {
        d->flushed_ns = context.now_ns;
        zlog_flush();
    }
}

void debug_end(DebugWiring *d) {
    if (d->overlay)
        zdbg_overlay_save_layout(d->overlay);
}
