/* The launcher: lists the games of the program, converts a disc into a game's data and
 * starts a session in a new process. */
#include "app.h"
#include "display.h"
#include "input_options.h"
#include "input_screen.h"

#include "x1_convert.h"
#include "x1_save_card.h"
#include "zohar/zcfg.h"
#include "zohar/zd.h"
#include "zohar/zdbg.h"
#include "zohar/zi.h"
#include "zohar/zlog.h"
#include "zohar/zp.h"
#include "zohar/zr.h"
#include "zohar/zsv.h"
#include "zohar/zsv_card.h"

#include <imgui.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <memory>
#include <mutex>
#include <thread>

#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>

namespace {

struct Conversion {
    std::thread thread;
    std::atomic<bool> running{false}, cancel{false};
    std::atomic<uint64_t> bytes_done{0}, bytes_total{0};
    std::mutex mutex;
    std::string stage, message; /* message: the outcome of the last run */
    bool succeeded = false;
};

/* The saves screen: the port's save slots of the first game, import of the original's saves
 * from a card image, folder card or .psu file, export of a slot (x1_save_card.h). */
struct SavesScreen {
    bool loaded = false;
    std::vector<ZsvSlotInfo> slots;
    char source[1024] = "";
    char target[1024] = "";
    bool overwrite = false;
    int export_slot = 0;
    int export_format = 0; /* 0 .psu, 1 card image */
    std::string message;
};

/* The settings screen: the options of the settings file that the launcher shows, read when the
 * screen first opens and written at each change. A session started later reads them. */
struct SettingsScreen {
    ZcfgRegistry *registry = nullptr;
    DisplayOptions display;
    InputOptions input;
    InputRuntime *input_runtime = nullptr;
    InputScreen input_screen;
    std::string path;
    std::string message;
};

struct Launcher {
    ZpWindow *window = nullptr;
    ZrContext *render = nullptr;
    ZdbgOverlay *overlay = nullptr;
    AppArgs args;
    char disc_path[1024] = "";
    Conversion conversion;
    bool play_requested = false;
    const ZGameModule *play_game = nullptr;
    bool quit = false;
    int log = 0;
    SavesScreen saves;
    SettingsScreen settings;
    int frames = 0; /* drawn so far */
};

bool data_ready(const ZGameModule *game, uint64_t *entries) {
    int error = 0;
    ZpkPack *pack = zpk_open(app_pack_path(game).c_str(), &error);
    if (!pack)
        return false;
    if (entries)
        *entries = zpk_entry_count(pack);
    zpk_close(pack);
    return true;
}

void convert_thread(Launcher *l, const ZGameModule *game, std::string disc_path) {
    Conversion &c = l->conversion;
    std::string folder = app_pack_path(game);
    folder = folder.substr(0, folder.find_last_of("/\\"));
    std::error_code ec;
    std::filesystem::create_directories(folder, ec);
    std::string outcome;
    bool ok = false;
    int error = 0;
    ZdDisc *disc = zd_open(disc_path.c_str(), &error);
    if (!disc) {
        outcome = "This file is not a disc image the program can read.";
    } else {
        x1::ConvertOptions options;
        options.output_dir = folder;
        options.cancel = &c.cancel;
        options.progress = [&](const x1::ConvertProgress &p) {
            c.bytes_done.store(p.bytes_done);
            c.bytes_total.store(p.bytes_total);
            std::lock_guard<std::mutex> lock(c.mutex);
            c.stage = p.stage;
        };
        x1::ConvertReport report;
        int result = x1::convert_main_pack(disc, options, report);
        zd_close(disc);
        if (result == Z_OK) {
            std::string verify_error;
            result = x1::verify_pack(report.pack_path, options, verify_error);
            if (result == Z_OK) {
                ok = true;
                outcome = "The game data is ready.";
            } else {
                outcome = "The written data did not pass verification: " + verify_error;
            }
        } else if (result == Z_ERROR_BUSY) {
            outcome = "Stopped. Starting again continues where it stopped.";
        } else {
            outcome = report.error.empty() ? "The conversion failed." : report.error;
        }
    }
    std::lock_guard<std::mutex> lock(c.mutex);
    c.message = outcome;
    c.succeeded = ok;
    c.running.store(false);
}

void file_chosen(void *user, const char *path) {
    Launcher *l = static_cast<Launcher *>(user);
    if (path)
        std::snprintf(l->disc_path, sizeof(l->disc_path), "%s", path);
}

void saves_refresh(SavesScreen &screen) {
    screen.loaded = true;
    screen.slots.clear();
    ZsvStore *store = x1_save_card_store_open();
    if (!store) {
        screen.message = "The save folder of the user's data cannot be opened.";
        return;
    }
    for (int slot = 0; slot < zsv_slot_count(store); slot++) {
        ZsvSlotInfo info = {};
        zsv_slot_info(store, slot, &info);
        screen.slots.push_back(info);
    }
    zsv_store_close(store);
}

void saves_import(SavesScreen &screen) {
    ZsvStore *store = x1_save_card_store_open();
    if (!store) {
        screen.message = "The save folder of the user's data cannot be opened.";
        return;
    }
    std::unique_ptr<X1SaveImportReport> report(new X1SaveImportReport());
    int result = x1_save_card_import(store, screen.source, screen.overwrite ? 1 : 0, report.get());
    zsv_store_close(store);
    char text[512];
    if (result != Z_OK) {
        std::snprintf(text, sizeof(text), "The file cannot be read: %s", report->message);
    } else {
        int busy = 0, bad = 0;
        for (int i = 0; i < report->entry_count; i++) {
            busy += report->entries[i].result == Z_ERROR_BUSY;
            bad += report->entries[i].result != Z_OK && report->entries[i].result != Z_ERROR_BUSY;
        }
        std::snprintf(text, sizeof(text),
                      "Imported %d of %d saves of this game. %d slots already held a save (replace them with the "
                      "option above), %d saves were damaged or not readable.",
                      report->imported, report->entry_count, busy, bad);
    }
    screen.message = text;
    saves_refresh(screen);
}

void saves_export(SavesScreen &screen, const ZGameModule *game) {
    ZsvStore *store = x1_save_card_store_open();
    if (!store) {
        screen.message = "The save folder of the user's data cannot be opened.";
        return;
    }
    std::unique_ptr<X1SaveIcons> icons(new X1SaveIcons());
    int result = x1_save_icons_load(app_pack_path(game).c_str(), icons.get());
    if (result != Z_OK) {
        screen.message = "The icon files of a save come from the converted game data, which has none.";
    } else {
        result = x1_save_card_export(store, screen.export_slot, screen.target,
                                     screen.export_format == 0 ? X1_SAVE_CARD_PSU : X1_SAVE_CARD_IMAGE, icons.get());
        screen.message = result == Z_OK                ? "The save was written."
                         : result == Z_ERROR_NOT_FOUND ? "The slot is empty."
                         : result == Z_ERROR_RANGE     ? "The card image has no room for the save."
                         : result == Z_ERROR_FORMAT    ? "The target is not a card image."
                         : result == Z_ERROR_CORRUPT   ? "The slot or the card image is damaged."
                                                       : "The file could not be written.";
    }
    zsv_store_close(store);
}

void saves_source_chosen(void *user, const char *path) {
    SavesScreen *screen = static_cast<SavesScreen *>(user);
    if (path)
        std::snprintf(screen->source, sizeof(screen->source), "%s", path);
}

void draw_saves(Launcher *l, const ZGameModule *game) {
    SavesScreen &screen = l->saves;
    if (!ImGui::CollapsingHeader("Saves"))
        return;
    if (!screen.loaded)
        saves_refresh(screen);
    int used = 0;
    for (size_t slot = 0; slot < screen.slots.size(); slot++) {
        const ZsvSlotInfo &info = screen.slots[slot];
        if (info.state == ZSV_SLOT_ABSENT)
            continue;
        used++;
        if (info.state == ZSV_SLOT_CORRUPT) {
            ImGui::Text("Slot %2d: damaged", static_cast<int>(slot));
            continue;
        }
        ZsvCardTime t = zsv_card_time_from_unix(info.write_time);
        ImGui::Text("Slot %2d: written %04u-%02u-%02u %02u:%02u%s", static_cast<int>(slot), t.year, t.month, t.day,
                    t.hour, t.minute, info.from_backup ? " (from its backup)" : "");
    }
    if (used == 0)
        ImGui::TextUnformatted("No saves.");
    if (ImGui::Button("Update the list"))
        saves_refresh(screen);

    ImGui::SeparatorText("Import");
    ImGui::TextWrapped("Saves of the original game: a memory card image (with or without error correction), a "
                       "folder card or a .psu file. Each save goes to the slot of its number.");
    ImGui::InputText("Source", screen.source, sizeof(screen.source));
    ImGui::SameLine();
    if (ImGui::Button("Browse##saves"))
        zp_open_file_dialog(l->window, "Card image or save file", saves_source_chosen, &screen);
    ImGui::Checkbox("Replace saves in used slots", &screen.overwrite);
    ImGui::BeginDisabled(screen.source[0] == '\0');
    if (ImGui::Button("Import"))
        saves_import(screen);
    ImGui::EndDisabled();

    ImGui::SeparatorText("Export");
    ImGui::InputInt("Slot", &screen.export_slot);
    screen.export_slot = std::clamp(screen.export_slot, 0, X1_SAVE_CARD_SLOTS - 1);
    ImGui::RadioButton(".psu file", &screen.export_format, 0);
    ImGui::SameLine();
    ImGui::RadioButton("Card image (added to it, or a new 8 MB card)", &screen.export_format, 1);
    ImGui::InputText("Target", screen.target, sizeof(screen.target));
    ImGui::BeginDisabled(screen.target[0] == '\0');
    if (ImGui::Button("Export"))
        saves_export(screen, game);
    ImGui::EndDisabled();
    if (!screen.message.empty())
        ImGui::TextWrapped("%s", screen.message.c_str());
}

void settings_open(SettingsScreen &screen, int log) {
    char folder[1024];
    if (zp_path(ZP_PATH_CONFIG, folder, sizeof(folder)) == Z_OK)
        screen.path = std::string(folder) + "settings.toml";
    screen.registry = zcfg_registry_create();
    display_register_options(screen.registry, &screen.display);
    /* The bindings are named by the controls of the first game. */
    const ZGameModule *first = app_games().front();
    zi_set_actions(first->input_actions, first->input_action_count);
    input_register_options(screen.registry, screen.path.c_str(), &screen.input);
    /* Every game's options too, so that writing the file keeps them. */
    for (const ZGameModule *game : app_games()) {
        if (game->register_options)
            game->register_options(screen.registry);
    }
    if (!screen.path.empty())
        zcfg_load(screen.registry, screen.path.c_str());
    /* The input module runs in the launcher for the remapping screen: it knows the gamepads and
     * captures new sources. Each change there is written to the file at once. */
    screen.input_runtime = input_start(&screen.input, log);
    input_set_save_path(screen.input_runtime, screen.path);
}

/* Words of --launcher-open: a section's name, or input=PROFILE for the profile to show first,
 * or capture=ACTION for a capture of that action of that profile waiting from the start. */
bool open_word(const std::string &list, const std::string &word, std::string *value) {
    size_t at = 0;
    while (at <= list.size()) {
        size_t end = list.find(',', at);
        std::string item = list.substr(at, end == std::string::npos ? std::string::npos : end - at);
        at = end == std::string::npos ? list.size() + 1 : end + 1;
        size_t eq = item.find('=');
        if (item.substr(0, eq) != word)
            continue;
        if (value)
            *value = eq == std::string::npos ? "" : item.substr(eq + 1);
        return true;
    }
    return false;
}

/* One option as a widget, with its description below. Returns true when it was changed. */
bool option_widget(ZcfgOption *o) {
    const char *key = zcfg_key(o);
    bool changed = false;
    switch (zcfg_type(o)) {
    case ZCFG_BOOL: {
        bool value = zcfg_get_bool(o);
        if (ImGui::Checkbox(key, &value))
            changed = zcfg_set_bool(o, value) == Z_OK;
        break;
    }
    case ZCFG_ENUM: {
        int value = zcfg_get_int(o);
        if (ImGui::BeginCombo(key, zcfg_enum_name(o, value))) {
            for (int i = 0; zcfg_enum_name(o, i); i++) {
                if (ImGui::Selectable(zcfg_enum_name(o, i), i == value))
                    changed = zcfg_set_int(o, i) == Z_OK;
            }
            ImGui::EndCombo();
        }
        break;
    }
    case ZCFG_INT: {
        int value = zcfg_get_int(o);
        if (ImGui::InputInt(key, &value, 1, 10, ImGuiInputTextFlags_EnterReturnsTrue))
            changed = zcfg_set_int(o, value) == Z_OK;
        break;
    }
    case ZCFG_STRING: {
        char text[256];
        std::snprintf(text, sizeof(text), "%s", zcfg_get_string(o));
        if (ImGui::InputText(key, text, sizeof(text), ImGuiInputTextFlags_EnterReturnsTrue))
            changed = zcfg_set_string(o, text) == Z_OK;
        break;
    }
    default: break;
    }
    if (const char *description = zcfg_description(o)) {
        ImGui::Indent();
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyle().Colors[ImGuiCol_TextDisabled]);
        ImGui::TextWrapped("%s", description);
        ImGui::PopStyleColor();
        ImGui::Unindent();
    }
    return changed;
}

void draw_settings(Launcher *l) {
    SettingsScreen &screen = l->settings;
    if (open_word(l->args.launcher_open, "display", nullptr) && l->frames == 0)
        ImGui::SetNextItemOpen(true);
    if (!ImGui::CollapsingHeader("Display settings"))
        return;
    ImGui::TextWrapped("These take effect when a game starts. Each is described in the settings file too.");
    bool changed = false;
    for (int i = 0; i < zcfg_count(screen.registry); i++) {
        ZcfgOption *o = zcfg_at(screen.registry, i);
        if (std::strncmp(zcfg_key(o), "video.", 6) != 0)
            continue;
        ImGui::PushID(i);
        changed |= option_widget(o);
        ImGui::PopID();
    }
    if (ImGui::Button("Back to the defaults")) {
        for (int i = 0; i < zcfg_count(screen.registry); i++) {
            ZcfgOption *o = zcfg_at(screen.registry, i);
            if (!std::strncmp(zcfg_key(o), "video.", 6) && !zcfg_is_default(o)) {
                zcfg_reset(o);
                changed = true;
            }
        }
    }
    if (changed && !screen.path.empty())
        screen.message =
            zcfg_save(screen.registry, screen.path.c_str()) == Z_OK ? "Saved." : "The settings file cannot be written.";
    if (!screen.message.empty())
        ImGui::TextUnformatted(screen.message.c_str());
}

void draw_input(Launcher *l) {
    SettingsScreen &screen = l->settings;
    if (l->frames == 0) {
        std::string profile, action;
        if (open_word(l->args.launcher_open, "input", &profile)) {
            ImGui::SetNextItemOpen(true);
            screen.input_screen.select = profile;
        }
        if (open_word(l->args.launcher_open, "capture", &action)) {
            int count = 0;
            const ZiAction *actions = zi_actions(&count);
            for (int i = 0; i < count; i++) {
                if (action == actions[i].name)
                    input_capture_begin(screen.input_runtime, profile.empty() ? ZI_PROFILE_KEYBOARD : profile,
                                        actions[i].control, true, zp_time_ns());
            }
        }
    }
    if (!ImGui::CollapsingHeader("Input"))
        return;
    /* Opened from the command line: brought to the top of the window once its place is known. */
    if (l->frames == 1 && open_word(l->args.launcher_open, "input", nullptr))
        ImGui::SetScrollHereY(0.0f);
    input_screen_draw(&screen.input_screen, screen.input_runtime, zp_time_ns());
}

void draw(void *user) {
    Launcher *l = static_cast<Launcher *>(user);
    Conversion &c = l->conversion;
    for (const ZGameModule *game : app_games()) {
        ImGui::PushID(game->id);
        ImGui::SeparatorText(game->label);
        uint64_t entries = 0;
        bool ready = !c.running.load() && data_ready(game, &entries);
        if (ready) {
            ImGui::Text("Data ready (%llu files).", static_cast<unsigned long long>(entries));
            if (ImGui::Button("Play")) {
                l->play_requested = true;
                l->play_game = game;
            }
            if (!std::strcmp(game->id, "x1"))
                draw_saves(l, game);
        } else if (!c.running.load()) {
            ImGui::TextWrapped(
                "No data yet. Choose your own disc of this game (%s): an image file (iso, chd, cso, zso) "
                "or a folder with the disc's files.",
                game->discs[0].data_set_id);
        }
        if (c.running.load()) {
            uint64_t done = c.bytes_done.load(), total = c.bytes_total.load();
            std::string stage;
            {
                std::lock_guard<std::mutex> lock(c.mutex);
                stage = c.stage;
            }
            ImGui::Text("%s", stage == "verify" ? "Checking the written data" : "Reading the disc");
            ImGui::ProgressBar(total ? static_cast<float>(static_cast<double>(done) / static_cast<double>(total))
                                     : 0.0f);
            if (ImGui::Button("Stop"))
                c.cancel.store(true);
        } else {
            ImGui::InputText("Disc", l->disc_path, sizeof(l->disc_path));
            ImGui::SameLine();
            if (ImGui::Button("Browse"))
                zp_open_file_dialog(l->window, "Disc image", file_chosen, l);
            ImGui::BeginDisabled(l->disc_path[0] == '\0');
            if (ImGui::Button(ready ? "Convert again" : "Convert")) {
                if (c.thread.joinable())
                    c.thread.join();
                c.cancel.store(false);
                c.bytes_done.store(0);
                c.bytes_total.store(0);
                c.running.store(true);
                c.thread = std::thread(convert_thread, l, game, std::string(l->disc_path));
            }
            ImGui::EndDisabled();
            std::lock_guard<std::mutex> lock(c.mutex);
            if (!c.message.empty())
                ImGui::TextWrapped("%s", c.message.c_str());
        }
        ImGui::PopID();
    }
    ImGui::Separator();
    draw_settings(l);
    draw_input(l);
    ImGui::SeparatorText("About");
    ImGui::TextWrapped("Project Zohar is free software under the MIT license. It contains no game data: the data comes "
                       "from your own disc. Third-party libraries and their licenses are listed in the folder "
                       "third_party of the distribution.");
    if (ImGui::Button("Quit"))
        l->quit = true;
}

/* Writes what the window shows, as PNG, for checking the launcher by its picture. */
void capture_window(ZrContext *render, const std::string &path, int log) {
    int width = 0, height = 0;
    std::vector<uint8_t> rgba;
    if (zr_context_read_window(render, &width, &height, nullptr) == Z_OK && width > 0 && height > 0) {
        rgba.resize(static_cast<size_t>(width) * height * 4);
        if (zr_context_read_window(render, &width, &height, rgba.data()) != Z_OK)
            rgba.clear();
    }
    if (rgba.empty() || !stbi_write_png(path.c_str(), width, height, 4, rgba.data(), width * 4))
        zlog_write(log, ZLOG_WARN, "the capture '%s' could not be written", path.c_str());
}

int start_session(Launcher *l, const ZGameModule *game) {
    std::vector<std::string> strings = {"--game", game->id};
    if (l->args.frame_limit > 0) {
        strings.push_back("--frames");
        strings.push_back(std::to_string(l->args.frame_limit));
    }
    if (l->args.hidden)
        strings.push_back("--hidden");
    if (l->args.overlay)
        strings.push_back("--overlay");
    if (!l->args.backend.empty()) {
        strings.push_back("--backend");
        strings.push_back(l->args.backend);
    }
    if (!l->args.data_dir.empty()) {
        strings.push_back("--data-dir");
        strings.push_back(l->args.data_dir);
    }
    if (!l->args.pack.empty()) {
        strings.push_back("--pack");
        strings.push_back(l->args.pack);
    }
    for (const std::string &setting : l->args.settings) {
        strings.push_back("--set");
        strings.push_back(setting);
    }
    for (const std::string &path : l->args.overrides) {
        strings.push_back("--override");
        strings.push_back(path);
    }
    std::vector<const char *> argv;
    for (const std::string &text : strings)
        argv.push_back(text.c_str());
    argv.push_back(nullptr);
    int exit_code = 0;
    if (zp_spawn_self(argv.data(), &exit_code) != Z_OK)
        return Z_EXIT_ERROR;
    zlog_write(l->log, ZLOG_INFO, "the session ended with reason %d", exit_code);
    return exit_code;
}

} // namespace

int app_run_launcher(const AppArgs &args) {
    Launcher l;
    l.args = args;
    l.log = zlog_channel("launcher");
    if (zp_init("zohar") != Z_OK)
        return Z_EXIT_ERROR;

    /* An automated run has no one to press Play: it starts the first game that has data. */
    if (args.launcher_frames == 0 && (args.frame_limit > 0 || args.hidden)) {
        for (const ZGameModule *game : app_games()) {
            if (!args.pack.empty() || data_ready(game, nullptr))
                return start_session(&l, game) == Z_EXIT_ERROR ? Z_EXIT_ERROR : Z_EXIT_QUIT;
        }
        zlog_write(l.log, ZLOG_ERROR, "no game data was found");
        return Z_EXIT_ERROR;
    }

    ZpWindowDesc desc = {};
    desc.title = "Project Zohar";
    desc.width = 760;
    desc.height = 520;
    desc.mode = ZP_WINDOWED;
    desc.display = -1;
    desc.hidden = args.hidden;
    l.window = zp_window_create(&desc);
    if (!l.window)
        return Z_EXIT_ERROR;
    int w = 0, h = 0;
    zp_window_get_drawable(l.window, &w, &h, nullptr);
    ZpNativeHandle native = {};
    if (zp_window_native_handle(l.window, &native) != Z_OK)
        return Z_EXIT_ERROR;
    ZrContextDesc render_desc = {};
    render_desc.window = &native;
    render_desc.window_width = w;
    render_desc.window_height = h;
    l.render = zr_context_create(&render_desc);
    if (!l.render) {
        std::fprintf(stderr, "[error] launcher: No usable graphics device was found.\n");
        if (!args.hidden)
            zp_message_box("Project Zohar", "No usable graphics device was found.", true);
        return Z_EXIT_ERROR;
    }
    l.overlay = zdbg_overlay_create(l.window, zr_context_gpu(l.render));
    zdbg_overlay_set_single_panel(l.overlay, "Project Zohar", draw, &l);
    zdbg_overlay_set_visible(l.overlay, true);
    zi_init();
    settings_open(l.settings, l.log);

    while (!l.quit) {
        ZpEvent event;
        while (zp_poll_event(&event)) {
            /* A capture of a new binding takes the presses; everything else reaches both the
             * overlay and the input module, which follows the devices for the screen. */
            if (input_screen_route_event(&l.settings.input_screen, l.settings.input_runtime, &event))
                continue;
            zdbg_overlay_event(l.overlay, &event);
            zi_handle_event(&event);
            if (event.type == ZP_EVENT_QUIT)
                l.quit = true;
            if (event.type == ZP_EVENT_RESIZED)
                zr_context_resize(l.render, event.a, event.b);
        }
        zr_context_set_overlay(l.render, zdbg_overlay_build(l.overlay));
        ZrFrame *frame = zr_frame_begin(l.render);
        zr_clear(frame, 1, 1, 0x00181410u);
        zr_frame_submit(frame); /* waits for the display, so the loop does not spin */
        if (args.launcher_frames > 0 && ++l.frames >= args.launcher_frames) {
            l.quit = true;
            if (!args.capture_path.empty())
                capture_window(l.render, args.capture_path, l.log);
        }
        if (l.play_requested && !l.conversion.running.load()) {
            l.play_requested = false;
            /* The launcher's window stays open behind the game and is used again when the session ends. */
            start_session(&l, l.play_game);
        }
    }
    int status = Z_EXIT_QUIT;
    if (args.launcher_frames > 0 && zr_gpu_error_count(zr_context_gpu(l.render)) != 0)
        status = Z_EXIT_ERROR;
    l.conversion.cancel.store(true);
    if (l.conversion.thread.joinable())
        l.conversion.thread.join();
    input_stop(l.settings.input_runtime);
    zdbg_overlay_destroy(l.overlay);
    zr_context_destroy(l.render);
    zp_window_destroy(l.window);
    zp_shutdown();
    return status;
}
