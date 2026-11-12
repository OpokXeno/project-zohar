/* The program's interface strings and the choice of the language. */
#include "ui_strings.h"

#include "input_options.h"

#include "zohar/zi.h"
#include "zohar/zlog.h"
#include "zohar/zp.h"
#include "zohar/zstr.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <mutex>

namespace {

/* The English texts. A {N} is filled by the code that shows the text, in the order given there. */
const ZstrEntry kStrings[] = {
    {"language.name", "English"},

    /* ---- The launcher ---- */
    {"launcher.data_ready", "Data ready ({1} files)."},
    {"launcher.play", "Play"},
    {"launcher.no_data",
     "No data yet. Choose your own disc of this game ({1}): an image file (iso, chd, cso, zso) or a folder with "
     "the disc's files."},
    {"launcher.disc", "Disc"},
    {"launcher.browse", "Browse"},
    {"launcher.disc_dialog", "Disc image"},
    {"launcher.convert", "Convert"},
    {"launcher.convert_again", "Convert again"},
    {"launcher.convert.reading", "Reading the disc"},
    {"launcher.convert.verifying", "Checking the written data"},
    {"launcher.convert.stop", "Stop"},
    {"launcher.convert.not_a_disc", "This file is not a disc image the program can read."},
    {"launcher.convert.ready", "The game data is ready."},
    {"launcher.convert.not_verified", "The written data did not pass verification:"},
    {"launcher.convert.stopped", "Stopped. Starting again continues where it stopped."},
    {"launcher.convert.failed", "The conversion failed."},
    {"launcher.convert.rendering", "Building the render pack"},
    {"launcher.convert.render_stopped",
     "Stopped while building the render pack. The data read from the disc is kept, and the render pack is "
     "built again from the beginning."},
    {"launcher.convert.render_failed", "The render pack could not be built:"},
    {"launcher.no_render_pack",
     "The data read from the disc is ready, but the render pack (pictures, fonts and models prepared for "
     "drawing) is missing. Build it to play."},
    {"launcher.build_render_pack", "Build the render pack"},
    {"launcher.settings", "Settings"},
    {"launcher.about", "About"},
    {"launcher.about_text",
     "Project Zohar is free software under the MIT license. It contains no game data: the data comes from your own "
     "disc. The third-party components and their license texts are in the folder licenses of the distribution, "
     "listed in licenses/README.md."},
    {"launcher.about_version", "Project Zohar version {1}"},
    {"launcher.about_components", "Third-party components"},
    {"launcher.about_component", "Component"},
    {"launcher.about_component_version", "Version"},
    {"launcher.about_notices", "License and notice texts"},
    {"launcher.quit", "Quit"},
    {"launcher.no_device", "No usable graphics device was found."},

    /* ---- Failures before a session starts ---- */
    {"session.start.no_memory", "The memory range for the game could not be reserved."},
    {"session.start.no_data", "The game data was not found. Add the game's disc in the launcher first."},
    {"session.start.no_window", "The window could not be created."},
    {"session.start.no_device", "No usable graphics device was found."},

    {"launcher.saves", "Saves"},
    {"launcher.saves.no_folder", "The save folder of the user's data cannot be opened."},
    {"launcher.saves.slot", "Slot {1}: written {2}"},
    {"launcher.saves.slot_backup", "Slot {1}: written {2} (from its backup)"},
    {"launcher.saves.slot_damaged", "Slot {1}: damaged"},
    {"launcher.saves.slot_other_data_set", "Slot {1}: a save of another release of the game, not read"},
    {"launcher.saves.none", "No saves."},
    {"launcher.saves.refresh", "Update the list"},
    {"launcher.saves.import_title", "Import"},
    {"launcher.saves.import_help",
     "Saves of the original game: a memory card image (with or without error correction), a folder card, a .psu "
     "file or a .max file. Each save goes to the slot of its number."},
    {"launcher.saves.checksum_mismatch",
     "The checksum of the .max file does not match its bytes. Its saves were read anyway, and each one was "
     "imported only if it passed the game's own check."},
    {"launcher.saves.source", "Source"},
    {"launcher.saves.source_dialog", "Card image or save file"},
    {"launcher.saves.replace", "Replace saves in used slots"},
    {"launcher.saves.import", "Import"},
    {"launcher.saves.import_unreadable", "The file cannot be read: {1}"},
    {"launcher.saves.imported",
     "Imported {1} of {2} saves of this game. {3} slots already held a save (replace them with the option above), "
     "{4} saves were damaged or not readable."},
    {"launcher.saves.export_title", "Export"},
    {"launcher.saves.export_slot", "Slot"},
    {"launcher.saves.format_psu", ".psu file"},
    {"launcher.saves.format_card", "Card image (added to it, or a new 8 MB card)"},
    {"launcher.saves.target", "Target"},
    {"launcher.saves.export", "Export"},
    {"launcher.saves.no_icons", "The icon files of a save come from the converted game data, which has none."},
    {"launcher.saves.exported", "The save was written."},
    {"launcher.saves.slot_empty", "The slot is empty."},
    {"launcher.saves.card_full", "The card image has no room for the save."},
    {"launcher.saves.not_a_card", "The target is not a card image."},
    {"launcher.saves.damaged", "The slot or the card image is damaged."},
    {"launcher.saves.not_written", "The file could not be written."},

    /* ---- The settings view and the in-game settings page ---- */
    {"settings.page.title", "Settings"},
    {"settings.page.hint",
     "F2 or the guide button of a gamepad opens and closes this page. The game goes on running, and sees the pads "
     "at rest while the page is open."},
    {"settings.intro.launcher",
     "The settings of every game. They take effect when a game starts, and in a running game on its settings page "
     "(F2). Each change is saved at once, and the settings file describes each option too."},
    {"settings.intro.session", "A change takes effect at once unless its note says otherwise, and is saved at once."},
    {"settings.search", "Search the settings"},
    {"settings.saved", "Saved."},
    {"settings.save_failed", "The settings file cannot be written."},
    {"settings.defaults", "Back to the defaults"},
    {"settings.key_in_file", "In the settings file: {1}"},
    {"settings.note.restart", "Read at start: a change applies at the next start."},
    {"settings.note.restart_pending", "Changed: the new value applies at the next start. This game keeps the old one."},
    {"settings.note.next_scene", "A change applies at the next scene."},
    {"settings.note.vertex_stage_replaced",
     "This graphics card cannot do it: the processor does the work in this session (precise), or the graphics card "
     "with the processor's arithmetic (fast) when only very fast is missing. The choice stays saved."},
    {"settings.input.unavailable", "The input module is not running."},
    {"settings.group.video", "Display"},
    {"settings.group.ui", "Interface"},
    {"settings.group.input", "Input"},
    {"settings.group.files", "Files"},
    {"settings.group.game", "Game options ({1})"},
    {"settings.group.other", "Other ({1})"},
    {"settings.language.auto", "As the system ({1})"},
    {"settings.display.primary", "The primary display"},
    {"settings.display.entry", "{1}: {2}"},
    {"settings.display.absent", "not connected"},

    /* The labels of the options. Their descriptions come with the options. */
    {"settings.video.window_mode.label", "Window mode"},
    {"settings.video.window_width.label", "Window width"},
    {"settings.video.window_height.label", "Window height"},
    {"settings.video.window_x.label", "Window left edge"},
    {"settings.video.window_y.label", "Window top edge"},
    {"settings.video.display.label", "Display"},
    {"settings.video.display_name.label", "Display name"},
    {"settings.video.exclusive_resolution.label", "Exclusive mode resolution"},
    {"settings.video.backend.label", "Graphics interface"},
    {"settings.video.vsync.label", "Wait for the display (vsync)"},
    {"settings.video.frame_limiter.label", "Frame limiter"},
    {"settings.video.field_rate.label", "Field rate"},
    {"settings.video.scale.label", "Scaling"},
    {"settings.video.integer_aspect.label", "Integer scale proportions"},
    {"settings.video.filter.label", "Filter"},
    {"settings.video.line_blend.label", "Line blend"},
    {"settings.video.pause_unfocused.label", "Pause in the background"},
    {"settings.video.vertex_stage.label", "Model vertices"},
    {"settings.video.vertex_stage.choice.very_fast", "very fast"},
    {"settings.video.vertex_stage.choice.compare", "compare (developer)"},
    {"settings.ui.language.label", "Language"},
    {"settings.ui.font.label", "Font file"},
    {"settings.ui.font_size.label", "Font size"},
    {"settings.files.overrides.label", "Override folders and packs"},

    /* ---- The remapping screen ---- */
    {"input.intro",
     "A change takes effect at once, in a running game too, and is saved. The game reads two pads: each device "
     "drives one of them."},
    {"input.pads", "Pads"},
    {"input.bindings", "Bindings"},
    {"input.pad1", "pad 1"},
    {"input.pad2", "pad 2"},
    {"input.none", "none"},
    {"input.keyboard_drives", "Keyboard and mouse drive"},
    {"input.pad_gamepad", "Pad {1} gamepad"},
    {"input.pad_gamepad.auto", "the first free gamepad"},
    {"input.no_gamepad", "No gamepad is connected."},
    {"input.unknown_model", "a gamepad of unknown model"},
    {"input.gamepad_on_pad", "{1}: pad {2}"},
    {"input.gamepad_no_pad", "{1}: no pad"},
    {"input.dead_zone", "Stick dead zone"},
    {"input.dead_zone.help", "Travel of a stick read as rest. The game applies its own dead zone after it."},
    {"input.threshold", "Button threshold"},
    {"input.threshold.help", "Travel of an axis, such as a trigger, that presses the button bound to it."},
    {"input.sensitivity", "Stick sensitivity"},
    {"input.sensitivity.help", "The factor on a stick's travel: above 100% the full range is reached sooner."},
    {"input.conflicts.one",
     "{1} source drives more than one action. That is allowed: each of them is pressed together."},
    {"input.conflicts.many",
     "{1} sources drive more than one action. That is allowed: each of them is pressed together."},
    {"input.column.action", "Action"},
    {"input.column.sources", "Sources"},
    {"input.control_number", "control {1}"},
    {"input.source.also", "Also drives {1}. Click to remove it from {2}."},
    {"input.source.remove", "Click to remove it from {1}."},
    {"input.press", "press..."},
    {"input.set", "Set"},
    {"input.set.help", "The next press replaces the sources of {1}."},
    {"input.add", "Add"},
    {"input.add.help", "The next press is one more source of {1}."},
    {"input.clear", "Clear"},
    {"input.capture.keyboard",
     "Press a key, a mouse button or the mouse wheel for {1} ({2}). Escape cancels. {3} s left."},
    {"input.capture.gamepad",
     "Press a button, a trigger or a stick of the gamepad for {1} ({2}). Escape cancels. {3} s left."},
    {"input.capture.stop", "Stop waiting"},
    {"input.capture.done", "{1} now has: {2}."},
    {"input.capture.timed_out", "No press came in time: {1} is unchanged."},
    {"input.capture.cancelled", "Cancelled: {1} is unchanged."},
    {"input.model_shared", "This model uses the profile of any gamepad. A change here gives it a profile of its own."},
    {"input.gamepad_profile", "For every gamepad whose model has no profile of its own."},
    {"input.use_gamepad_profile", "Use the profile of any gamepad"},

    /* ---- Problem reports and the log file ---- */
    {"problems.report.saved", "The problem report is in {1}. Nothing was sent: send this folder by hand."},
    {"problems.report.partly", "The problem report is in {1}, but some of its files could not be written."},
    {"problems.report.failed", "The problem report could not be written: the folder {1} of the data folder "
                               "cannot be made."},
    /* The Performance and Speed panels of the debug overlay. */
    {"perf.title", "Performance"},
    {"perf.help",
     "How fast the program runs, measured over the last second: each figure with what is normal for it. "
     "Point at a row for what it measures."},
    {"perf.measuring", "Measuring: the first figures come after one second."},
    {"perf.deterministic",
     "Deterministic run (--step): the game runs as fast as it can and nothing waits, so the times here are "
     "not real-time figures."},
    {"perf.row.period", "Measured over"},
    {"perf.value.period", "{1} seconds"},
    {"perf.tip.period",
     "The figures below are averages over this time, renewed every second while the panels are shown."},
    {"perf.row.speed", "Game speed"},
    {"perf.value.speed", "{1} times the normal speed"},
    {"perf.value.speed_paused", "Paused"},
    {"perf.tip.speed",
     "The speed was changed with the Speed panel or its keys (F5 to F8). The game runs at its normal speed "
     "again with \"Normal speed\" or when the tester tools are switched off."},
    {"perf.row.logic", "Game frames"},
    {"perf.value.logic", "{1} per second, of {2} at this speed"},
    {"perf.value.logic_plain", "{1} per second"},
    {"perf.tip.logic",
     "The frames of the game's own logic. Green when the game keeps its pace, yellow or red when it falls "
     "behind because a frame took longer than it may."},
    {"perf.row.pictures", "Pictures shown"},
    {"perf.value.pictures", "{1} per second"},
    {"perf.tip.pictures",
     "How many pictures reached the window. The game draws one picture per game frame; the display "
     "settings may show it more often."},
    {"perf.row.present", "Time between pictures"},
    {"perf.value.present", "{1} ms on average, {2} ms for the slowest 1 %, {3} ms at worst"},
    {"perf.tip.present",
     "The time from one picture on the window to the next. Even times mean smooth motion; a few long ones "
     "are felt as stutters."},
    {"perf.row.work", "Game work per frame"},
    {"perf.value.work",
     "{1} ms on average ({2} % of the {3} ms a frame may take), {4} ms for the slowest 1 %, {5} ms at "
     "worst"},
    {"perf.value.work_plain", "{1} ms on average, {2} ms for the slowest 1 %, {3} ms at worst"},
    {"perf.tip.work",
     "The time the game and the program spend on one frame, without the wait for the next one. Green when "
     "every frame fits in its time, yellow when one did not, red when the slowest frames do not: then the "
     "game slows down."},
    {"perf.row.cpu", "Processor use"},
    {"perf.value.cpu", "{1} % of one core ({2} ms per frame)"},
    {"perf.tip.cpu",
     "The processor time of the whole program, every thread counted. The program runs several threads (the "
     "game, drawing, sound), so a figure above 100 % is normal: 100 % is one core busy, not the whole "
     "processor."},
    {"perf.row.memory", "Memory"},
    {"perf.value.memory", "{1} MiB for the program, {2} MiB of it the game's own"},
    {"perf.tip.memory",
     "The memory the program holds in the machine, and the part of it that the game's records take (the "
     "Memory panel shows them by scope)."},
    {"perf.row.gpu_memory", "Graphics card memory"},
    {"perf.value.gpu_memory", "{1} textures ({2} MiB), buffers {3} MiB, model arrays {4} MiB"},
    {"perf.tip.gpu_memory",
     "What the program keeps on the graphics card: the pictures of the models and menus, the buffers of "
     "each frame and the models kept there for the vertex stage."},
    {"perf.row.upload", "Sent to the card per frame"},
    {"perf.value.upload", "{1} KiB (another {2} KiB unchanged and not sent)"},
    {"perf.tip.upload",
     "The data sent to the graphics card for each frame. What did not change since the frame before is not "
     "sent again."},
    {"perf.row.draws", "Draw calls per frame"},
    {"perf.tip.draws",
     "How many times a frame asks the graphics card to draw. A few hundred are normal for this game."},
    {"perf.row.scene", "Scene per frame"},
    {"perf.value.scene", "{1} vertices, {2} triangles drawn"},
    {"perf.tip.scene",
     "The size of the 3D scene of a frame: the corners of the models' surfaces and the triangles that "
     "reach the picture."},
    {"perf.row.model_vertices", "Model vertices"},
    {"perf.value.model_vertices", "{1} on the graphics card, {2} on the processor (vertex stage: {3})"},
    {"perf.tip.model_vertices",
     "Where the models' corners are computed (the setting video.vertex_stage). Some models stay on the "
     "processor by design."},
    {"perf.row.vertex_work", "Vertex work per frame"},
    {"perf.value.vertex_work", "{1} ms on the processor, {2} ms on the graphics card"},
    {"perf.tip.vertex_work", "The time spent placing and lighting the models' corners."},
    {"perf.row.reads", "Game data read"},
    {"perf.value.reads", "{1} reads, {2} KiB, {3} ms"},
    {"perf.tip.reads",
     "The reads of the game's files during the last second: many while a place loads, none while the game "
     "plays."},
    {"perf.row.game", "Game"},
    {"perf.tip.game", "What the game is doing, in the game's words."},
    {"perf.frames.header", "Frame times"},
    {"perf.frames.work", "Game work of the last frames (the line: the {1} ms a frame may take)"},
    {"perf.tip.frames.work",
     "One point per game frame. Points above the line are frames that took longer than they may: the game "
     "falls behind there."},
    {"perf.frames.present", "Time between the last pictures (the line: {1} ms)"},
    {"perf.tip.frames.present", "One point per picture shown. A flat line is smooth motion; a peak is a stutter."},
    {"perf.frames.adapter", "Graphics card: {1} ({2})"},
    {"perf.frames.errors", "Graphics errors: {1}"},
    {"perf.tip.frames.errors",
     "Errors that the graphics card's driver reported. Any error is a defect of the program: note what was "
     "on screen."},
    {"perf.frames.pipelines", "Drawing programs prepared: {1}"},
    {"perf.tip.frames.pipelines",
     "The combinations of drawing states prepared on the graphics card so far. Each new one costs a little "
     "time once."},
    {"speed.title", "Speed"},
    {"speed.help",
     "Pause the game, run it one frame at a time, slow it down or speed it up. Only the program's clock "
     "changes: the game itself does not know, and a recording or a deterministic run is not changed."},
    {"speed.unavailable.step",
     "A deterministic run (--step) has no game speed: every frame runs as soon as the one before it ends."},
    {"speed.rate.quarter", "a quarter of the normal speed"},
    {"speed.rate.half", "half the normal speed"},
    {"speed.rate.normal", "the normal speed"},
    {"speed.rate.double", "twice the normal speed"},
    {"speed.rate.quadruple", "four times the normal speed"},
    {"speed.state.normal", "The game runs at its normal speed."},
    {"speed.state.paused", "Paused at game frame {1}."},
    {"speed.state.slow", "Slow motion: {1}."},
    {"speed.state.fast", "Fast forward: {1}."},
    {"speed.status.paused", "Paused (game frame {1}). F5 goes on, F6 runs one frame"},
    {"speed.status.slow", "Slow motion: {1}"},
    {"speed.status.fast", "Fast forward: {1}"},
    {"speed.movie",
     "A movie is playing: it follows its own sound, so a speed other than normal applies after it. Pausing "
     "works."},
    {"speed.frame", "Game frame: {1}"},
    {"speed.tip.frame",
     "The number of the game's logic frame since the start. The game runs about 30 of them a second."},
    {"speed.button.pause", "Pause (F5)"},
    {"speed.button.resume", "Go on (F5)"},
    {"speed.button.step", "One frame (F6)"},
    {"speed.button.normal", "Normal speed"},
    {"speed.tip.pause",
     "Holds the game between two frames. The picture and these panels stay, the sound stops until the game "
     "goes on."},
    {"speed.tip.step", "Runs one game frame and pauses again. Pauses first when the game runs."},
    {"speed.tip.normal", "Goes back to the normal speed and goes on if paused."},
    {"speed.choose", "Speed (F7 slower, F8 faster):"},
    {"speed.keys", "Keys while the tester tools are on: F5 pause or go on, F6 one frame, F7 slower, F8 faster."},
    {"speed.sound",
     "Sound: silent while paused. At the other speeds the sound keeps its own pace: the music keeps its "
     "tempo and pitch, and the sounds of the game come when the game asks for them."},
    {"speed.action.pause", "Pause the game"},
    {"speed.action.pause.help",
     "Holds the game between two logic frames: speed.pause, or speed.pause seconds=5 to go on by itself "
     "after 5 seconds."},
    {"speed.action.resume", "Let the game go on"},
    {"speed.action.resume.help", "Ends a pause: the game goes on at the speed chosen."},
    {"speed.action.step", "Run game frames one at a time"},
    {"speed.action.step.help",
     "Runs this many logic frames and pauses again (speed.step, speed.step frames=10). Pauses first when "
     "the game runs."},
    {"speed.action.set", "Change the game speed"},
    {"speed.action.set.help",
     "Runs the game slower or faster: speed.set speed=quarter, half, normal, double or quadruple."},
    {"speed.action.normal", "Normal game speed"},
    {"speed.action.normal.help", "The normal speed, and the game goes on if it is paused."},
};

const char kLanguageFolder[] = "lang";

/* The folders that may hold language files, the user's first. */
std::vector<std::string> language_folders() {
    std::vector<std::string> folders;
    char folder[1024];
    if (zp_path(ZP_PATH_CONFIG, folder, sizeof(folder)) == Z_OK)
        folders.push_back(std::string(folder) + kLanguageFolder + "/");
    if (zp_path(ZP_PATH_EXECUTABLE, folder, sizeof(folder)) == Z_OK)
        folders.push_back(std::string(folder) + kLanguageFolder + "/");
    return folders;
}

/* A language code is letters, digits, '-' and '_': it names a file. */
bool valid_code(const std::string &code) {
    if (code.empty() || code.size() > 32)
        return false;
    for (char c : code) {
        if (!std::isalnum(static_cast<unsigned char>(c)) && c != '-' && c != '_')
            return false;
    }
    return true;
}

void log_problem(void *user, int problem, const char *key, int line, const char *message) {
    int log = *static_cast<int *>(user);
    if (key[0])
        zlog_write(log, ZLOG_WARN, "language file, line %d, '%s': %s", line, key, message);
    else
        zlog_write(log, ZLOG_WARN, "language file, line %d: %s", line, message);
    (void)problem;
}

void print_problem(void *, int problem, const char *key, int line, const char *message) {
    static const char *const kKinds[] = {"syntax",      "not text",    "empty",    "placeholders",
                                         "unknown key", "missing key", "not UTF-8"};
    const char *kind = problem >= 0 && problem < 7 ? kKinds[problem] : "problem";
    if (line > 0)
        std::printf("%s: line %d: %s: %s\n", kind, line, key, message);
    else
        std::printf("%s: %s: %s\n", kind, key, message);
}

/* Writes a TOML basic string. */
std::string quoted(const char *text) {
    std::string out = "\"";
    for (const char *c = text; *c; c++) {
        switch (*c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\t': out += "\\t"; break;
        default: out += *c;
        }
    }
    return out + "\"";
}

} // namespace

void ui_strings_register() {
    static std::once_flag once;
    std::call_once(once, [] {
        zstr_add_table(kStrings, static_cast<int>(sizeof(kStrings) / sizeof(kStrings[0])));
        input_register_strings();
        zdbg_register_strings();
    });
}

const char *ui_text(const char *key) {
    return zstr_get(key);
}

std::string ui_format(const char *key, std::initializer_list<std::string> args) {
    std::vector<const char *> pointers;
    for (const std::string &a : args)
        pointers.push_back(a.c_str());
    std::string out(256, '\0');
    size_t n = zstr_format(out.data(), out.size(), key, pointers.data(), static_cast<int>(pointers.size()));
    if (n >= out.size()) {
        out.resize(n + 1);
        zstr_format(out.data(), out.size(), key, pointers.data(), static_cast<int>(pointers.size()));
    }
    out.resize(n);
    return out;
}

std::string ui_label(const char *key, const char *id) {
    return std::string(zstr_get(key)) + "###" + id;
}

std::string ui_option_text_key(const ZcfgOption *o) {
    const char *key = zcfg_description_key(o);
    return key ? std::string(key) : std::string("settings.") + zcfg_key(o);
}

std::string ui_option_label(const ZcfgOption *o) {
    std::string key = ui_option_text_key(o) + ".label";
    return zstr_known(key.c_str()) ? zstr_get(key.c_str()) : zcfg_key(o);
}

std::string ui_option_description(const ZcfgOption *o) {
    std::string key = ui_option_text_key(o);
    if (zstr_known(key.c_str()))
        return zstr_get(key.c_str());
    const char *description = zcfg_description(o);
    return description ? description : "";
}

std::string ui_option_choice(const ZcfgOption *o, int value) {
    const char *name = zcfg_enum_name(o, value);
    if (!name)
        return "?";
    std::string key = ui_option_text_key(o) + ".choice." + name;
    return zstr_known(key.c_str()) ? zstr_get(key.c_str()) : name;
}

void ui_register_option_strings(ZcfgRegistry *r) {
    for (int i = 0; i < zcfg_count(r); i++) {
        ZcfgOption *o = zcfg_at(r, i);
        std::string key = ui_option_text_key(o);
        if (const char *description = zcfg_description(o))
            zstr_add(key.c_str(), description);
        for (int v = 0; zcfg_enum_name(o, v); v++)
            zstr_add((key + ".choice." + zcfg_enum_name(o, v)).c_str(), zcfg_enum_name(o, v));
    }
    int count = 0;
    const ZiAction *actions = zi_actions(&count);
    for (int i = 0; i < count; i++)
        zstr_add((std::string("input.action.") + actions[i].name).c_str(), actions[i].label);
}

void ui_register_options(ZcfgRegistry *r, UiOptions *o) {
    ZcfgMeta now = {"settings.ui.language", ZCFG_APPLY_NOW};
    o->language = zcfg_register_string(r, "ui.language", "auto", &now);
    zcfg_set_description(o->language,
                         "The language of the launcher and the overlay, by the code of its file (es for lang/es.toml "
                         "in the settings folder or beside the program). auto: the system's language when there is a "
                         "file for it, English otherwise. en: English. The game's own text does not change: a "
                         "translation of the game is an override (files.overrides).");
    now.description_key = "settings.ui.font";
    o->font = zcfg_register_string(r, "ui.font", "", &now);
    zcfg_set_description(o->font,
                         "A TrueType or OpenType font file for the launcher and the overlay. Empty: the built-in "
                         "font, which has the Latin letters with accents only. A language in another script, such as "
                         "Greek, Cyrillic, Japanese or Chinese, needs a font file that has its letters.");
    now.description_key = "settings.ui.font_size";
    o->font_size = zcfg_register_int(r, "ui.font_size", 0, 0, 64, &now);
    zcfg_set_description(o->font_size, "The size of the font file's letters in pixels. 0: the built-in size of 13.");
}

std::vector<UiLanguage> ui_languages() {
    std::vector<UiLanguage> languages = {
        {"en", zstr_english("language.name") ? zstr_english("language.name") : "English", ""}};
    for (const std::string &folder : language_folders()) {
        std::error_code ec;
        for (const auto &entry : std::filesystem::directory_iterator(folder, ec)) {
            if (entry.path().extension() != ".toml")
                continue;
            std::string code = entry.path().stem().string();
            if (!valid_code(code) || code == "en")
                continue;
            bool known = false;
            for (const UiLanguage &l : languages)
                known = known || l.code == code;
            if (known)
                continue; /* the user's file of a code wins */
            char name[128];
            std::string path = entry.path().string();
            if (zstr_file_language_name(path.c_str(), name, sizeof(name)) != Z_OK)
                std::snprintf(name, sizeof(name), "%s", code.c_str());
            languages.push_back({code, name, path});
        }
    }
    std::sort(languages.begin() + 1, languages.end(),
              [](const UiLanguage &a, const UiLanguage &b) { return a.code < b.code; });
    return languages;
}

UiLanguage ui_resolve_language(const char *setting, const char *system_languages) {
    std::vector<UiLanguage> languages = ui_languages();
    auto find = [&](const std::string &code) -> const UiLanguage * {
        for (const UiLanguage &l : languages) {
            if (l.code == code)
                return &l;
        }
        return nullptr;
    };
    std::string wanted = setting ? setting : "auto";
    if (wanted != "auto") {
        const UiLanguage *l = find(wanted);
        return l ? *l : languages.front();
    }
    /* Each of the system's languages with its region, then without it: es_MX, then es. */
    std::string list = system_languages ? system_languages : "";
    size_t at = 0;
    while (at < list.size()) {
        size_t end = list.find(',', at);
        if (end == std::string::npos)
            end = list.size();
        std::string code = list.substr(at, end - at);
        at = end + 1;
        if (const UiLanguage *l = find(code))
            return *l;
        size_t region = code.find_first_of("_-");
        if (region != std::string::npos) {
            if (const UiLanguage *l = find(code.substr(0, region)))
                return *l;
        }
    }
    return languages.front();
}

std::string ui_apply_language(const char *setting, int log) {
    char system[256] = "";
    zp_preferred_languages(system, sizeof(system));
    UiLanguage language = ui_resolve_language(setting, system);
    if (setting && std::strcmp(setting, "auto") != 0 && language.code != setting)
        zlog_write(log, ZLOG_WARN, "no language file for '%s': the interface is in English", setting);
    if (language.path.empty()) {
        zstr_use_english();
        return "en";
    }
    if (zstr_load_file(language.code.c_str(), language.path.c_str(), log_problem, &log) != Z_OK) {
        zlog_write(log, ZLOG_WARN, "the language file '%s' cannot be used: the interface is in English",
                   language.path.c_str());
        zstr_use_english();
        return "en";
    }
    zlog_write(log, ZLOG_INFO, "interface language %s (%s)", language.code.c_str(), language.path.c_str());
    return language.code;
}

std::string ui_apply_language_from_settings(int log) {
    ui_strings_register();
    ZcfgRegistry *registry = zcfg_registry_create();
    UiOptions options;
    ui_register_options(registry, &options);
    char folder[1024];
    if (zp_path(ZP_PATH_CONFIG, folder, sizeof(folder)) == Z_OK)
        zcfg_load(registry, (std::string(folder) + "settings.toml").c_str());
    std::string code = ui_apply_language(zcfg_get_string(options.language), log);
    zcfg_registry_destroy(registry);
    return code;
}

struct UiRuntime {
    UiOptions options;
    ZdbgOverlay *overlay = nullptr;
    int log = 0;
};

namespace {

void language_changed(void *user) {
    UiRuntime *rt = static_cast<UiRuntime *>(user);
    ui_apply_language(zcfg_get_string(rt->options.language), rt->log);
}

void font_changed(void *user) {
    UiRuntime *rt = static_cast<UiRuntime *>(user);
    if (!rt->overlay)
        return;
    const char *path = zcfg_get_string(rt->options.font);
    if (zdbg_overlay_set_font(rt->overlay, path, static_cast<float>(zcfg_get_int(rt->options.font_size))) != Z_OK)
        zlog_write(rt->log, ZLOG_WARN, "the font file '%s' cannot be read: the built-in font stays", path);
}

} // namespace

UiRuntime *ui_start(const UiOptions &o, ZdbgOverlay *overlay, int log) {
    UiRuntime *rt = new UiRuntime();
    rt->options = o;
    rt->overlay = overlay;
    rt->log = log;
    language_changed(rt);
    if (zcfg_get_string(o.font)[0])
        font_changed(rt);
    zcfg_on_change(o.language, language_changed, rt);
    zcfg_on_change(o.font, font_changed, rt);
    zcfg_on_change(o.font_size, font_changed, rt);
    return rt;
}

void ui_print_template() {
    std::printf("# Interface strings of the launcher and the overlay, with their English texts.\n"
                "# Save a translation as lang/CODE.toml in the settings folder or beside the program, and choose\n"
                "# it with the setting ui.language. Keep each {1}, {2} and so on: the program fills them in.\n");
    for (int i = 0; i < zstr_count(); i++) {
        const char *key = zstr_key_at(i);
        std::printf("%s = %s\n", quoted(key).c_str(), quoted(zstr_english(key)).c_str());
    }
}

int ui_check_language_file(const char *path) {
    int problems = zstr_check_file(path, print_problem, nullptr);
    if (problems == Z_ERROR_NOT_FOUND) {
        std::printf("the file '%s' cannot be read\n", path);
        return 1;
    }
    std::printf("%d problems in %s, %d keys in the program\n", problems, path, zstr_count());
    return problems;
}
