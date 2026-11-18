/* The launcher: lists the games of the program, converts a disc into a game's data and
 * starts a session in a new process. */
#include "app.h"
#include "debug_wiring.h"
#include "problem_report.h"
#include "display.h"
#include "input_options.h"
#include "input_screen.h"
#include "overrides.h"
#include "perf_stats.h"
#include "settings_view.h"
#include "ui_strings.h"

#include "x1_convert.h"
#include "x1_save_card.h"
#include "zohar/zcfg.h"
#include "zohar/zd.h"
#include "zohar/zdbg.h"
#include "zohar/zi.h"
#include "zohar/zlog.h"
#include "zohar/zp.h"
#include "zohar/zstr.h"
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
    std::string stage, message; /* message: the outcome of the last run, a key of the strings */
    std::string detail;         /* the converter's own words for a failure, shown after it */
    bool succeeded = false;
};

/* The saves screen: the port's save slots of the first game, import of the original's saves
 * from a card image, folder card, .psu or .max file, export of a slot (x1_save_card.h). */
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

/* The settings screen: every option of the settings file, read when the launcher opens and
 * written at each change. A session started later reads them. */
struct SettingsScreen {
    ZcfgRegistry *registry = nullptr;
    DisplayOptions display;
    InputOptions input;
    UiOptions ui;
    InputRuntime *input_runtime = nullptr;
    SettingsAutosave *autosave = nullptr;
    SettingsView view;
    std::string path;
};

/* The pages of the launcher's window, chosen in the bar at its left. */
enum Page { PAGE_PLAY = 0, PAGE_SAVES, PAGE_SETTINGS, PAGE_ABOUT, PAGE_COUNT };

struct Launcher {
    int page = PAGE_PLAY;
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
    uint64_t memory_checked_ns = 0;  /* watch_memory */
    uint64_t memory_limit_mib = 512; /* the size that watch_memory reports next */
    /* A conversion asked for on the command line (--launcher-open convert=DISC or render): the
     * launcher starts it on its first frame and quits when it ends, with its outcome as the
     * exit status. */
    bool automatic = false, automatic_started = false;
};

/* The main pack opens: the files of the disc are converted. */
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

std::string render_pack_path(const ZGameModule *game) {
    std::string path = app_pack_path(game);
    return path.substr(0, path.find_last_of("/\\") + 1) + "render.zpk";
}

/* The render pack beside the main pack opens as one. The builder writes the pack's header
 * last and deletes the file when it is stopped, so a build that did not finish never opens. */
bool render_ready(const ZGameModule *game) {
    int error = 0;
    ZpkPack *pack = zpk_open(render_pack_path(game).c_str(), &error);
    if (!pack)
        return false;
    bool ok = zpk_kind(pack) == ZPK_KIND_RENDER;
    zpk_close(pack);
    return ok;
}

/* Converts the disc into the main pack, checks it and builds the render pack from it. With
 * an empty disc path only the render pack is built, from the main pack that is there. The
 * render pack builder cannot continue an interrupted build: a stopped build leaves no file
 * and the next one starts from the beginning. */
void convert_thread(Launcher *l, const ZGameModule *game, std::string disc_path) {
    Conversion &c = l->conversion;
    std::string folder = app_pack_path(game);
    folder = folder.substr(0, folder.find_last_of("/\\"));
    std::error_code ec;
    std::filesystem::create_directories(folder, ec);
    std::string outcome, detail;
    bool ok = false;
    int error = 0;
    x1::ConvertOptions options;
    options.output_dir = folder;
    options.cancel = &c.cancel;
    options.progress = [&](const x1::ConvertProgress &p) {
        c.bytes_done.store(p.bytes_done);
        c.bytes_total.store(p.bytes_total);
        std::lock_guard<std::mutex> lock(c.mutex);
        c.stage = p.stage;
    };
    auto render_phase = [&](const std::string &main_pack) {
        x1::RenderPackReport render_report;
        int result = x1::build_render_pack(main_pack, options, render_report);
        if (result == Z_OK) {
            ok = true;
            outcome = "launcher.convert.ready";
        } else if (result == Z_ERROR_BUSY) {
            outcome = "launcher.convert.render_stopped";
        } else {
            outcome = "launcher.convert.render_failed";
            detail = render_report.error;
        }
    };
    ZdDisc *disc = disc_path.empty() ? nullptr : zd_open(disc_path.c_str(), &error);
    if (disc_path.empty()) {
        render_phase(app_pack_path(game));
    } else if (!disc) {
        outcome = "launcher.convert.not_a_disc";
    } else {
        x1::ConvertReport report;
        int result = x1::convert_main_pack(disc, options, report);
        zd_close(disc);
        if (result == Z_OK) {
            std::string verify_error;
            result = x1::verify_pack(report.pack_path, options, verify_error);
            if (result == Z_OK) {
                render_phase(report.pack_path);
            } else {
                outcome = "launcher.convert.not_verified";
                detail = verify_error;
            }
        } else if (result == Z_ERROR_BUSY) {
            outcome = "launcher.convert.stopped";
        } else {
            outcome = "launcher.convert.failed";
            detail = report.error;
        }
    }
    std::lock_guard<std::mutex> lock(c.mutex);
    c.message = outcome;
    c.detail = detail;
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
        screen.message = ui_text("launcher.saves.no_folder");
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
        screen.message = ui_text("launcher.saves.no_folder");
        return;
    }
    std::unique_ptr<X1SaveImportReport> report(new X1SaveImportReport());
    int result = x1_save_card_import(store, screen.source, screen.overwrite ? 1 : 0, report.get());
    zsv_store_close(store);
    if (result != Z_OK) {
        screen.message = ui_format("launcher.saves.import_unreadable", {report->message});
    } else {
        int busy = 0, bad = 0;
        for (int i = 0; i < report->entry_count; i++) {
            busy += report->entries[i].result == Z_ERROR_BUSY;
            bad += report->entries[i].result != Z_OK && report->entries[i].result != Z_ERROR_BUSY;
        }
        screen.message =
            ui_format("launcher.saves.imported", {std::to_string(report->imported), std::to_string(report->entry_count),
                                                  std::to_string(busy), std::to_string(bad)});
        if (report->checksum < 0)
            screen.message += std::string(" ") + ui_text("launcher.saves.checksum_mismatch");
    }
    saves_refresh(screen);
}

void saves_export(SavesScreen &screen, const ZGameModule *game) {
    ZsvStore *store = x1_save_card_store_open();
    if (!store) {
        screen.message = ui_text("launcher.saves.no_folder");
        return;
    }
    std::unique_ptr<X1SaveIcons> icons(new X1SaveIcons());
    int result = x1_save_icons_load(app_pack_path(game).c_str(), icons.get());
    if (result != Z_OK) {
        screen.message = ui_text("launcher.saves.no_icons");
    } else {
        result = x1_save_card_export(store, screen.export_slot, screen.target,
                                     screen.export_format == 0 ? X1_SAVE_CARD_PSU : X1_SAVE_CARD_IMAGE, icons.get());
        screen.message = ui_text(result == Z_OK                ? "launcher.saves.exported"
                                 : result == Z_ERROR_NOT_FOUND ? "launcher.saves.slot_empty"
                                 : result == Z_ERROR_RANGE     ? "launcher.saves.card_full"
                                 : result == Z_ERROR_FORMAT    ? "launcher.saves.not_a_card"
                                 : result == Z_ERROR_CORRUPT   ? "launcher.saves.damaged"
                                                               : "launcher.saves.not_written");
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
    if (!screen.loaded)
        saves_refresh(screen);
    int used = 0;
    for (size_t slot = 0; slot < screen.slots.size(); slot++) {
        const ZsvSlotInfo &info = screen.slots[slot];
        if (info.state == ZSV_SLOT_ABSENT)
            continue;
        used++;
        char number[8];
        std::snprintf(number, sizeof(number), "%2d", static_cast<int>(slot));
        if (info.state == ZSV_SLOT_CORRUPT) {
            ImGui::TextUnformatted(ui_format("launcher.saves.slot_damaged", {number}).c_str());
            continue;
        }
        if (info.state == ZSV_SLOT_OTHER_DATA_SET) {
            ImGui::TextUnformatted(ui_format("launcher.saves.slot_other_data_set", {number}).c_str());
            continue;
        }
        ZsvCardTime t = zsv_card_time_from_unix(info.write_time);
        char when[32];
        std::snprintf(when, sizeof(when), "%04u-%02u-%02u %02u:%02u", t.year, t.month, t.day, t.hour, t.minute);
        ImGui::TextUnformatted(
            ui_format(info.from_backup ? "launcher.saves.slot_backup" : "launcher.saves.slot", {number, when}).c_str());
    }
    if (used == 0)
        ImGui::TextDisabled("%s", ui_text("launcher.saves.none"));
    if (ImGui::Button(ui_label("launcher.saves.refresh", "refresh").c_str()))
        saves_refresh(screen);

    ImGui::SeparatorText(ui_text("launcher.saves.import_title"));
    float browse_width = ImGui::CalcTextSize(ui_text("launcher.browse")).x + ImGui::GetStyle().FramePadding.x * 2.0f;
    ImGui::SetNextItemWidth(-(browse_width + ImGui::GetStyle().ItemSpacing.x));
    ImGui::InputTextWithHint("##source", ui_text("launcher.saves.source"), screen.source, sizeof(screen.source));
    ImGui::SetItemTooltip("%s", ui_text("launcher.saves.import_help"));
    ImGui::SameLine();
    if (ImGui::Button(ui_label("launcher.browse", "browse_saves").c_str()))
        zp_open_file_dialog(l->window, ui_text("launcher.saves.source_dialog"), saves_source_chosen, &screen);
    ImGui::Checkbox(ui_label("launcher.saves.replace", "replace").c_str(), &screen.overwrite);
    ImGui::BeginDisabled(screen.source[0] == '\0');
    if (ImGui::Button(ui_label("launcher.saves.import", "import").c_str()))
        saves_import(screen);
    ImGui::EndDisabled();

    ImGui::SeparatorText(ui_text("launcher.saves.export_title"));
    ImGui::SetNextItemWidth(120.0f);
    ImGui::InputInt(ui_label("launcher.saves.export_slot", "slot").c_str(), &screen.export_slot);
    screen.export_slot = std::clamp(screen.export_slot, 0, X1_SAVE_CARD_SLOTS - 1);
    ImGui::RadioButton(ui_label("launcher.saves.format_psu", "psu").c_str(), &screen.export_format, 0);
    ImGui::SameLine();
    ImGui::RadioButton(ui_label("launcher.saves.format_card", "card").c_str(), &screen.export_format, 1);
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::InputTextWithHint("##target", ui_text("launcher.saves.target"), screen.target, sizeof(screen.target));
    ImGui::BeginDisabled(screen.target[0] == '\0');
    if (ImGui::Button(ui_label("launcher.saves.export", "export").c_str()))
        saves_export(screen, game);
    ImGui::EndDisabled();
    if (!screen.message.empty()) {
        ImGui::Spacing();
        ImGui::TextWrapped("%s", screen.message.c_str());
    }
}

void settings_open(SettingsScreen &screen, int log) {
    char folder[1024];
    if (zp_path(ZP_PATH_CONFIG, folder, sizeof(folder)) == Z_OK)
        screen.path = std::string(folder) + "settings.toml";
    screen.registry = zcfg_registry_create();
    display_register_options(screen.registry, &screen.display);
    ui_register_options(screen.registry, &screen.ui);
    /* The bindings are named by the controls of the first game. */
    const ZGameModule *first = app_games().front();
    zi_set_actions(first->input_actions, first->input_action_count);
    input_register_options(screen.registry, screen.path.c_str(), &screen.input);
    overrides_register_option(screen.registry);
    DebugOptions debug;
    debug_register_options(screen.registry, &debug);
    /* Every game's options too, so that the screen shows them and writing the file keeps them. */
    for (const ZGameModule *game : app_games()) {
        if (game->register_options)
            game->register_options(screen.registry);
    }
    if (!screen.path.empty())
        zcfg_load(screen.registry, screen.path.c_str());
    /* The input module runs in the launcher for the remapping screen: it knows the gamepads and
     * captures new sources. */
    screen.input_runtime = input_start(&screen.input, log);
    /* Each change is written to the file at once, whichever part of the screen made it. */
    screen.autosave = settings_autosave_start(screen.registry, screen.path);
    settings_view_init(&screen.view, screen.registry, screen.input_runtime, screen.autosave, false);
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

/* A third-party component of the program: its name, the version it is pinned at, its folder under
 * licenses/ and the license and notice texts in that folder. */
struct AboutComponent {
    const char *name, *version, *folder, *files;
};

const AboutComponent kAboutComponents[] = {
#include "about_components.inc"
};

/* About: the program's version and license, and the components with their versions and the
 * license and notice texts of each, as the release carries them under licenses/. */
void draw_about() {
    ImGui::TextUnformatted(ui_format("launcher.about_version", {ZOHAR_VERSION}).c_str());
    ImGui::Spacing();
    ImGui::TextWrapped("%s", ui_text("launcher.about_text"));
    ImGui::SeparatorText(ui_text("launcher.about_components"));
    if (ImGui::BeginTable("components", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH)) {
        /* Shares of the width, with every cell wrapped, so that large text never pushes a column out. */
        ImGui::TableSetupColumn(ui_text("launcher.about_component"), ImGuiTableColumnFlags_WidthStretch, 1.2f);
        ImGui::TableSetupColumn(ui_text("launcher.about_component_version"), ImGuiTableColumnFlags_WidthStretch, 1.5f);
        ImGui::TableSetupColumn(ui_text("launcher.about_notices"), ImGuiTableColumnFlags_WidthStretch, 2.3f);
        ImGui::TableHeadersRow();
        for (const AboutComponent &c : kAboutComponents) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextWrapped("%s", c.name);
            ImGui::TableNextColumn();
            ImGui::TextWrapped("%s", c.version);
            ImGui::TableNextColumn();
            ImGui::TextWrapped("licenses/%s/: %s", c.folder, c.files);
        }
        ImGui::EndTable();
    }
}

/* The words of --launcher-open, read before the first draw: the page shown first, the settings
 * group whose tab is shown (display, input, or a group's id such as ui or files), the profile of
 * the remapping screen and a capture that waits from the start. */
void apply_open_words(Launcher *l) {
    SettingsScreen &screen = l->settings;
    std::string open, profile, action;
    if (open_word(l->args.launcher_open, "display", nullptr))
        open += "video,";
    for (const char *group : {"ui", "files", "video", "debug"}) {
        if (open_word(l->args.launcher_open, group, nullptr))
            open += std::string(group) + ",";
    }
    for (const ZGameModule *game : app_games()) {
        std::string id = std::string("game.") + game->id;
        if (open_word(l->args.launcher_open, id, nullptr))
            open += id + ",";
    }
    if (open_word(l->args.launcher_open, "input", &profile)) {
        open += "input,";
        screen.view.input_screen.select = profile;
    }
    if (!open.empty())
        open.pop_back();
    screen.view.open = open;
    if (open_word(l->args.launcher_open, "capture", &action)) {
        int count = 0;
        const ZiAction *actions = zi_actions(&count);
        for (int i = 0; i < count; i++) {
            if (action == actions[i].name)
                input_capture_begin(screen.input_runtime, profile.empty() ? ZI_PROFILE_KEYBOARD : profile,
                                    actions[i].control, true, zp_time_ns());
        }
    }
    if (!open.empty() || open_word(l->args.launcher_open, "settings", nullptr))
        l->page = PAGE_SETTINGS;
    else if (open_word(l->args.launcher_open, "saves", nullptr))
        l->page = PAGE_SAVES;
    else if (open_word(l->args.launcher_open, "about", nullptr))
        l->page = PAGE_ABOUT;
}

void start_conversion(Launcher *l, const ZGameModule *game, std::string disc) {
    Conversion &c = l->conversion;
    if (c.thread.joinable())
        c.thread.join();
    c.cancel.store(false);
    c.bytes_done.store(0);
    c.bytes_total.store(0);
    {
        std::lock_guard<std::mutex> lock(c.mutex);
        c.stage.clear();
        c.message.clear();
        c.detail.clear();
    }
    c.running.store(true);
    c.thread = std::thread([l, game, disc = std::move(disc)]() mutable {
        zp_thread_set_name("convert");
        convert_thread(l, game, std::move(disc));
    });
}

/* The disc's path with its file dialog and the button that converts it. */
void draw_disc_row(Launcher *l, const ZGameModule *game, bool ready) {
    const ImGuiStyle &style = ImGui::GetStyle();
    const char *convert = ready ? "launcher.convert_again" : "launcher.convert";
    float buttons = ImGui::CalcTextSize(ui_text("launcher.browse")).x + ImGui::CalcTextSize(ui_text(convert)).x +
                    style.FramePadding.x * 4.0f + style.ItemSpacing.x * 2.0f;
    ImGui::SetNextItemWidth(-buttons);
    ImGui::InputTextWithHint("##disc", ui_text("launcher.disc_hint"), l->disc_path, sizeof(l->disc_path));
    ImGui::SameLine();
    if (ImGui::Button(ui_label("launcher.browse", "browse").c_str()))
        zp_open_file_dialog(l->window, ui_text("launcher.disc_dialog"), file_chosen, l);
    ImGui::SameLine();
    ImGui::BeginDisabled(l->disc_path[0] == '\0');
    if (ImGui::Button(ui_label(convert, "convert").c_str()))
        start_conversion(l, game, l->disc_path);
    ImGui::EndDisabled();
}

/* The page of the games: for each one, Play when its data is there, and otherwise the disc to
 * convert, the progress of a conversion and how the last one went. */
void draw_play(Launcher *l) {
    Conversion &c = l->conversion;
    const ImVec2 kPlaySize(220.0f, 44.0f);
    for (const ZGameModule *game : app_games()) {
        ImGui::PushID(game->id);
        ImGui::SeparatorText(game->label);
        ImGui::Spacing();
        bool running = c.running.load();
        uint64_t entries = 0;
        bool main_ready = !running && data_ready(game, &entries);
        bool ready = main_ready && render_ready(game);
        if (l->automatic && !l->automatic_started) {
            std::string disc;
            l->automatic_started = true;
            if (open_word(l->args.launcher_open, "convert", &disc))
                std::snprintf(l->disc_path, sizeof(l->disc_path), "%s", disc.c_str());
            start_conversion(l, game, disc);
            running = true;
        }
        if (running) {
            uint64_t done = c.bytes_done.load(), total = c.bytes_total.load();
            std::string stage;
            {
                std::lock_guard<std::mutex> lock(c.mutex);
                stage = c.stage;
            }
            /* The render pack builder names its own stages (fonts, texture sets, models...). */
            const char *stage_text = stage == "verify"                       ? "launcher.convert.verifying"
                                     : stage.empty() || stage == "convert" ? "launcher.convert.reading"
                                                                           : "launcher.convert.rendering";
            ImGui::TextUnformatted(ui_text(stage_text));
            ImGui::ProgressBar(total ? static_cast<float>(static_cast<double>(done) / static_cast<double>(total))
                                     : 0.0f,
                               ImVec2(-FLT_MIN, 0.0f));
            if (ImGui::Button(ui_label("launcher.convert.stop", "stop").c_str()))
                c.cancel.store(true);
            ImGui::PopID();
            continue;
        }
        if (ready) {
            if (ImGui::Button(ui_label("launcher.play", "play").c_str(), kPlaySize)) {
                l->play_requested = true;
                l->play_game = game;
            }
            ImGui::SameLine();
            ImGui::TextDisabled("%s", ui_format("launcher.data_ready", {std::to_string(entries)}).c_str());
        } else if (main_ready) {
            ImGui::TextWrapped("%s", ui_text("launcher.no_render_pack"));
            /* The data read from the disc is there and only the render pack is missing. */
            if (ImGui::Button(ui_label("launcher.build_render_pack", "render").c_str(), ImVec2(0.0f, kPlaySize.y)))
                start_conversion(l, game, std::string());
        } else {
            ImGui::TextWrapped("%s", ui_format("launcher.no_data", {game->discs[0].data_set_id}).c_str());
        }
        {
            std::lock_guard<std::mutex> lock(c.mutex);
            if (!c.message.empty()) {
                std::string text = ui_text(c.message.c_str());
                if (!c.detail.empty())
                    text += " " + c.detail;
                ImGui::Spacing();
                ImGui::TextWrapped("%s", text.c_str());
            }
        }
        ImGui::Spacing();
        /* With the data in place the disc is asked for only to convert it again. */
        if (!ready)
            draw_disc_row(l, game, false);
        else if (ImGui::CollapsingHeader(ui_label("launcher.data", "data").c_str()))
            draw_disc_row(l, game, true);
        ImGui::PopID();
    }
}

/* The saves of the first game, once its data is there. */
void draw_saves_page(Launcher *l) {
    for (const ZGameModule *game : app_games()) {
        if (std::strcmp(game->id, "x1") != 0)
            continue;
        ImGui::SeparatorText(game->label);
        if (!l->conversion.running.load() && data_ready(game, nullptr) && render_ready(game))
            draw_saves(l, game);
        else
            ImGui::TextDisabled("%s", ui_text("launcher.saves.need_data"));
    }
}

void draw(void *user) {
    Launcher *l = static_cast<Launcher *>(user);
    /* A conversion asked for on the command line is started and followed on the games' page. */
    if (l->automatic)
        l->page = PAGE_PLAY;
    static const char *const kTitles[PAGE_COUNT] = {"launcher.play", "launcher.saves", "launcher.settings",
                                                    "launcher.about"};
    const ImGuiStyle &style = ImGui::GetStyle();
    /* The bar and its entries grow with the text, so that no name is cut. */
    float bar_width = 170.0f;
    for (int page = 0; page < PAGE_COUNT; page++)
        bar_width = std::max(bar_width, ImGui::CalcTextSize(ui_text(kTitles[page])).x + 48.0f);
    const float kEntryHeight = std::max(30.0f, ImGui::GetFontSize() + 14.0f);
    ImGui::BeginChild("##bar", ImVec2(bar_width, 0.0f));
    ImGui::Spacing();
    ImGui::TextUnformatted("Project Zohar");
    ImGui::TextDisabled("%s", ZOHAR_VERSION);
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    ImGui::PushStyleVar(ImGuiStyleVar_SelectableTextAlign, ImVec2(0.0f, 0.5f));
    for (int page = 0; page < PAGE_COUNT; page++) {
        std::string label = std::string("  ") + ui_text(kTitles[page]) + "###page" + std::to_string(page);
        if (ImGui::Selectable(label.c_str(), l->page == page, 0, ImVec2(0.0f, kEntryHeight)))
            l->page = page;
    }
    float quit_y = ImGui::GetWindowHeight() - kEntryHeight - style.ItemSpacing.y;
    if (quit_y > ImGui::GetCursorPosY())
        ImGui::SetCursorPosY(quit_y);
    if (ImGui::Selectable((std::string("  ") + ui_text("launcher.quit") + "###quit").c_str(), false, 0,
                          ImVec2(0.0f, kEntryHeight)))
        l->quit = true;
    ImGui::PopStyleVar();
    ImGui::EndChild();
    ImGui::SameLine(0.0f, style.WindowPadding.x);
    ImGui::BeginChild("##page", ImVec2(0.0f, 0.0f));
    switch (l->page) {
    case PAGE_PLAY: draw_play(l); break;
    case PAGE_SAVES: draw_saves_page(l); break;
    case PAGE_SETTINGS: settings_view_draw(&l->settings.view, zp_time_ns()); break;
    case PAGE_ABOUT: draw_about(); break;
    }
    ImGui::EndChild();
    settings_autosave_flush(l->settings.autosave);
}

/* The launcher's own look over the overlay's: more room around the controls, soft corners and
 * no frame around the one window. */
void apply_style() {
    ImGuiStyle &style = ImGui::GetStyle();
    style.WindowPadding = ImVec2(14.0f, 12.0f);
    style.FramePadding = ImVec2(8.0f, 5.0f);
    style.ItemSpacing = ImVec2(8.0f, 7.0f);
    style.CellPadding = ImVec2(6.0f, 4.0f);
    style.WindowBorderSize = 0.0f;
    style.ChildBorderSize = 1.0f;
    style.FrameRounding = style.GrabRounding = style.TabRounding = style.ChildRounding = 4.0f;
    style.ScrollbarSize = 12.0f;
    style.SeparatorTextBorderSize = 1.0f;
    style.Colors[ImGuiCol_WindowBg] = ImVec4(0.075f, 0.082f, 0.098f, 1.0f);
    style.Colors[ImGuiCol_ChildBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
    style.Colors[ImGuiCol_Border] = ImVec4(0.22f, 0.25f, 0.30f, 1.0f);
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

/* The launcher needs a few hundred megabytes at most. Its resident memory is read twice a
 * minute, and a size that passes a limit is logged once per limit, each twice the one before, so
 * that a growth leaves its trace in the log with the time it took. */
void watch_memory(Launcher *l) {
    const uint64_t now = zp_time_ns();
    if (l->memory_checked_ns != 0 && now - l->memory_checked_ns < 30000000000ull)
        return;
    l->memory_checked_ns = now;
    const uint64_t mib = perf_resident_kib() / 1024;
    if (mib < l->memory_limit_mib)
        return;
    zlog_write(l->log, ZLOG_WARN, "memory: the launcher holds %llu MiB after %llu frames, more than it should",
               static_cast<unsigned long long>(mib), static_cast<unsigned long long>(l->frames));
    while (l->memory_limit_mib <= mib)
        l->memory_limit_mib *= 2;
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
    log_file_start("launcher", l.log);

    l.automatic = open_word(args.launcher_open, "convert", nullptr) || open_word(args.launcher_open, "render", nullptr);
    /* An automated run has no one to press Play: it starts the first game that has data. */
    if (!l.automatic && args.launcher_frames == 0 && (args.frame_limit > 0 || args.hidden)) {
        for (const ZGameModule *game : app_games()) {
            if (!args.pack.empty() || data_ready(game, nullptr))
                return start_session(&l, game) == Z_EXIT_ERROR ? Z_EXIT_ERROR : Z_EXIT_QUIT;
        }
        zlog_write(l.log, ZLOG_ERROR, "no game data was found");
        return Z_EXIT_ERROR;
    }

    ZpWindowDesc desc = {};
    desc.title = "Project Zohar";
    desc.width = 900;
    desc.height = 600;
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
        std::fprintf(stderr, "[error] launcher: %s\n", zstr_english("launcher.no_device"));
        if (!args.hidden) {
            ui_apply_language_from_settings(l.log);
            zp_message_box("Project Zohar", ui_text("launcher.no_device"), true);
        }
        return Z_EXIT_ERROR;
    }
    l.overlay = zdbg_overlay_create(l.window, zr_context_gpu(l.render));
    zdbg_overlay_set_single_panel(l.overlay, "Project Zohar", draw, &l);
    zdbg_overlay_set_visible(l.overlay, true);
    zi_init();
    ui_strings_register();
    apply_style();
    settings_open(l.settings, l.log);
    apply_open_words(&l);
    /* The interface language and the overlay's font, followed from now on. */
    ui_start(l.settings.ui, l.overlay, l.log);

    int automatic_status = Z_EXIT_QUIT;
    /* The launcher draws when something can have changed: for the first second, after an event
     * for a few frames that let the interface settle (hover, an opened list), and all the time
     * while a conversion goes on. Otherwise it sleeps until an event comes, and draws twice a
     * second for what moves with time alone. It never draws more often than 60 times a second,
     * so a hidden window or a display that does not wait cannot make it spin. */
    const uint64_t kIdleRedrawNs = 500000000ull, kShortestFrameNs = 1000000000ull / 60;
    const int kSettleFrames = 6, kStartFrames = 60;
    int settle = kStartFrames;
    uint64_t last_draw_ns = 0;
    while (!l.quit) {
        bool busy = l.automatic || l.conversion.running.load() || l.play_requested;
        if (!busy && settle == 0)
            zp_wait_event(kIdleRedrawNs);
        if (last_draw_ns)
            zp_sleep_until_ns(last_draw_ns + kShortestFrameNs);
        last_draw_ns = zp_time_ns();
        if (settle > 0)
            settle--;
        ZpEvent event;
        while (zp_poll_event(&event)) {
            settle = std::max(settle, kSettleFrames);
            /* A capture of a new binding takes the presses; everything else reaches both the
             * overlay and the input module, which follows the devices for the screen. */
            if (settings_view_route_event(&l.settings.view, &event))
                continue;
            zdbg_overlay_event(l.overlay, &event);
            zi_handle_event(&event);
            if (event.type == ZP_EVENT_QUIT)
                l.quit = true;
            if (event.type == ZP_EVENT_RESIZED)
                zr_context_resize(l.render, event.a, event.b);
        }
        /* Nothing is drawn while the window cannot be seen: it is minimised, or wholly covered. */
        if (!args.hidden && !zp_window_shown(l.window)) {
            settle = 0;
            watch_memory(&l);
            continue;
        }
        watch_memory(&l);
        zr_context_set_overlay(l.render, zdbg_overlay_build(l.overlay));
        ZrFrame *frame = zr_frame_begin(l.render);
        zr_clear(frame, 1, 1, 0x00181410u);
        zr_frame_submit(frame); /* waits for the display, so the loop does not spin */
        ++l.frames;
        if (l.automatic && l.automatic_started && !l.conversion.running.load()) {
            std::lock_guard<std::mutex> lock(l.conversion.mutex);
            automatic_status = l.conversion.succeeded ? Z_EXIT_QUIT : Z_EXIT_ERROR;
            zlog_write(l.log, l.conversion.succeeded ? ZLOG_INFO : ZLOG_ERROR, "conversion: %s%s%s",
                       ui_text(l.conversion.message.c_str()), l.conversion.detail.empty() ? "" : " ",
                       l.conversion.detail.c_str());
            l.quit = true;
            if (!args.capture_path.empty())
                capture_window(l.render, args.capture_path, l.log);
        }
        if (!l.automatic && args.launcher_frames > 0 && l.frames >= args.launcher_frames) {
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
    int status = l.automatic ? automatic_status : Z_EXIT_QUIT;
    if (args.launcher_frames > 0 && zr_gpu_error_count(zr_context_gpu(l.render)) != 0)
        status = Z_EXIT_ERROR;
    l.conversion.cancel.store(true);
    if (l.conversion.thread.joinable())
        l.conversion.thread.join();
    settings_autosave_flush(l.settings.autosave);
    input_stop(l.settings.input_runtime);
    zdbg_overlay_destroy(l.overlay);
    zr_context_destroy(l.render);
    zp_window_destroy(l.window);
    zp_shutdown();
    return status;
}
