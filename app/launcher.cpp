/* The launcher: lists the games of the program, converts a disc into a game's data and
 * starts a session in a new process. */
#include "app.h"
#include "autosave.h"
#include "conversion.h"
#include "debug_wiring.h"
#include "problem_report.h"
#include "audio_options.h"
#include "display.h"
#include "input_options.h"
#include "input_screen.h"
#include "mods.h"
#include "perf_stats.h"
#include "settings_view.h"
#include "speed_control.h"
#include "ui_strings.h"

#include "x1_save_card.h"
#include "x1_saves.h"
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

/* A conversion on its own thread: a disc into a game's data, or the render pack alone. One runs
 * at a time. */
struct Conversion {
    std::thread thread;
    std::atomic<bool> running{false}, cancel{false};
    std::atomic<uint64_t> bytes_done{0}, bytes_total{0};
    std::mutex mutex;
    std::string stage;
    const ZGameModule *game = nullptr; /* the game whose data it makes, null until the disc says it */
    int disc = -1;                     /* the disc being converted, -1 while not known */
    /* The outcome of the last run: a key of the strings, its arguments and the converter's own
     * words for a failure, shown after it. */
    std::string message;
    std::vector<std::string> message_args;
    std::string detail;
    bool succeeded = false;
};

/* The disc field of a game's section. */
struct DiscField {
    char path[1024] = "";
};

/* The saves screen: the port's save slots of the first game, import of the original's saves
 * from a card image, folder card, .psu or .max file, export of a slot (x1_save_card.h). */
struct SavesScreen {
    bool loaded = false;
    std::vector<ZsvSlotInfo> slots;
    ZsvSlotInfo autosave = {}; /* the automatic save's slot (zsv.h, ZSV_SLOT_AUTOSAVE) */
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
    AudioOptions audio;
    InputOptions input;
    UiOptions ui;
    InputRuntime *input_runtime = nullptr;
    SettingsAutosave *autosave = nullptr;
    SettingsView view;
    std::string path;
};

/* The mods page: for each game, the mods its folder holds, read again when the page opens and at
 * the Rescan button, and the conflicts of the enabled ones, worked out again when the list of
 * enabled mods changes. */
struct ModsGame {
    ModsFound found;
    bool scanned = false;
    std::vector<ModsConflictRow> conflicts;
    std::string conflicts_for; /* the enabled ids the conflicts were worked out for */
    bool conflicts_stale = true;
};
/* What a system dialog of the page chose. The dialog's callback may run on another thread, so it
 * only leaves the path here, and the page takes it at its next frame. */
struct ModsDialog {
    std::mutex mutex;
    bool open = false;  /* a dialog is on the screen */
    bool ready = false; /* it ended: path is its choice, empty when cancelled */
    std::string path;
    size_t game = 0;
};
/* What the page waits for besides the user's next click. */
enum ModsStage {
    MODS_STAGE_IDLE = 0,
    MODS_STAGE_ASK_REPLACE, /* the question of replacing an installed mod */
    MODS_STAGE_COPYING,     /* a mod is being copied on a thread of its own */
    MODS_STAGE_ASK_REMOVE   /* the question of deleting an installed mod */
};
struct ModsScreen {
    std::vector<std::unique_ptr<ModsGame>> games; /* in the order of app_games() */
    bool shown = false;                          /* the page was drawn in the last frame */
    int select = -1;                             /* the game whose tab is chosen at the next frame */
    std::string message;
    ModsDialog dialog;
    int stage = MODS_STAGE_IDLE;
    size_t stage_game = 0; /* the game the stage is about */
    bool question_open = false; /* the question's window was opened for this stage */
    ModsAddPlan plan;      /* the mod being added */
    std::unique_ptr<ModsAddJob> job;
    std::string remove_path, remove_id, remove_name; /* the mod the user asked to delete */
    /* A test only: --launcher-open add=PATH adds that path as if the dialog had chosen it,
     * remove=ID asks to remove the mod with that id, and yes answers a question with its yes
     * button (Replace, Remove). */
    std::string test_add, test_remove;
    bool test_yes = false;
};

/* The pages of the launcher's window, chosen in the bar at its left. */
enum Page { PAGE_PLAY = 0, PAGE_SAVES, PAGE_MODS, PAGE_SETTINGS, PAGE_ABOUT, PAGE_COUNT };

struct Launcher {
    int page = PAGE_PLAY;
    ZpWindow *window = nullptr;
    ZrContext *render = nullptr;
    ZdbgOverlay *overlay = nullptr;
    AppArgs args;
    std::vector<DiscField> disc_fields; /* one per game, in the order of app_games() */
    Conversion conversion;
    /* What of each game's data is there, read again after a conversion and every few seconds. */
    std::vector<GameDataState> data;
    uint64_t data_read_ns = 0;
    bool data_stale = false; /* a conversion ran since the data were read */
    bool play_requested = false;
    bool layer_started = false; /* the generated layer of the mods of play_game is being looked for */
    const ZGameModule *play_game = nullptr;
    /* The game that plays now, in a process of its own: the launcher goes on beside it, so that a
     * disc the game waits for can be converted from here. */
    ZpProcess *session = nullptr;
    bool quit = false;
    int log = 0;
    SavesScreen saves;
    ModsScreen mods;
    SettingsScreen settings;
    int frames = 0;                  /* drawn so far */
    uint64_t memory_checked_ns = 0;  /* watch_memory */
    uint64_t memory_limit_mib = 512; /* the size that watch_memory reports next */
    /* A conversion asked for on the command line (--launcher-open convert=DISC or render): the
     * launcher starts it on its first frame and quits when it ends, with its outcome as the
     * exit status. */
    bool automatic = false, automatic_started = false;
};

/* The game's data folder, where its packs are. */
std::string game_folder(const ZGameModule *game) {
    std::string path = app_pack_path(game);
    size_t slash = path.find_last_of("/\\");
    return slash == std::string::npos ? std::string(".") : path.substr(0, slash);
}

std::vector<const ZGameConverter *> game_converters() {
    std::vector<const ZGameConverter *> converters;
    for (const ZGameModule *game : app_games())
        converters.push_back(game->converter);
    return converters;
}

/* "Disc 2": discs are named by their number in the interface. */
std::string disc_name(int disc) {
    return ui_format("launcher.disc_number", {std::to_string(disc + 1)});
}

/* The text of a key with {1}, {2} and on replaced by the arguments. */
std::string message_text(const std::string &key, const std::vector<std::string> &args) {
    std::string text = ui_text(key.c_str());
    for (size_t i = 0; i < args.size(); i++) {
        std::string mark = "{" + std::to_string(i + 1) + "}";
        for (size_t at = text.find(mark); at != std::string::npos; at = text.find(mark, at + args[i].size()))
            text.replace(at, mark.size(), args[i]);
    }
    return text;
}

/* Reads again what of each game's data is there: after a conversion, at the start and every few
 * seconds, for packs that were put in place by hand. */
void read_data_state(Launcher *l, bool now) {
    const uint64_t t = zp_time_ns();
    if (l->data_stale && !l->conversion.running.load()) {
        l->data_stale = false;
        now = true;
    }
    if (!now && l->data_read_ns != 0 && t - l->data_read_ns < 3000000000ull)
        return;
    l->data_read_ns = t;
    l->data.clear();
    for (const ZGameModule *game : app_games())
        l->data.push_back(game_data_state(game, game_folder(game)));
}

/* Converts a disc into the data of its game, or with an empty disc path builds the render pack
 * of the game alone. game is the game whose section asked for it, or null for the game the disc
 * belongs to (--launcher-open convert=DISC). The steps are those of app/conversion.h: the disc's
 * packs, a check of each pack written, the render pack when the one there is not current. A
 * stopped conversion continues where it stopped, a stopped build of the render pack starts again
 * from the beginning. */
void convert_thread(Launcher *l, const ZGameModule *game, std::string disc_path) {
    Conversion &c = l->conversion;
    ConvertControl control;
    control.stop_requested = [&c]() { return c.cancel.load(); };
    control.progress = [&c](const ZGameConvertProgress &p) {
        c.bytes_done.store(p.bytes_done);
        c.bytes_total.store(p.bytes_total);
        std::lock_guard<std::mutex> lock(c.mutex);
        c.stage = p.stage;
    };
    std::string outcome, detail;
    std::vector<std::string> args;
    bool ok = false;
    std::vector<std::string> notices;
    auto finish = [&](const ConvertResult &result, int disc, const ZGameDiscIdentity *identity) {
        switch (result.outcome) {
        case ConvertOutcome::Ready:
            ok = true;
            /* A game of several discs names the disc, the list beside it says which are missing. */
            if (disc >= 0 && game->disc_count > 1) {
                outcome = "launcher.convert.disc_ready";
                args = {disc_name(disc)};
            } else {
                outcome = "launcher.convert.ready";
            }
            /* Data the catalog does not name are untested, and data of another program are
             * converted but not started. */
            if (identity && identity->variant[0] == '\0')
                notices.push_back(ui_text("launcher.convert.untested"));
            if (identity && !identity->supported)
                notices.push_back(message_text("launcher.convert.unsupported", {identity->release}));
            break;
        case ConvertOutcome::Incomplete:
            outcome = "launcher.convert.incomplete";
            args = {disc_name(disc)};
            break;
        case ConvertOutcome::Stopped: outcome = "launcher.convert.stopped"; break;
        case ConvertOutcome::Failed: outcome = "launcher.convert.failed"; break;
        case ConvertOutcome::NotVerified: outcome = "launcher.convert.not_verified"; break;
        case ConvertOutcome::RenderStopped: outcome = "launcher.convert.render_stopped"; break;
        case ConvertOutcome::RenderFailed: outcome = "launcher.convert.render_failed"; break;
        }
        if (!ok)
            detail = result.detail;
    };
    if (disc_path.empty()) {
        std::string folder = game_folder(game);
        finish(build_game_render_pack(game->converter, folder, control), -1, nullptr);
    } else {
        DiscMatch match;
        match_disc(disc_path, game_converters(), match);
        const ZGameModule *owner = match.game >= 0 ? app_games()[static_cast<size_t>(match.game)] : nullptr;
        if (!game)
            game = owner ? owner : app_games().front();
        {
            std::lock_guard<std::mutex> lock(c.mutex);
            c.game = game;
        }
        if (!match.disc) {
            outcome = "launcher.convert.not_a_disc";
        } else if (!owner) {
            outcome = "launcher.convert.no_game";
        } else if (owner != game) {
            /* A disc of another game is not converted from this game's section. */
            outcome = "launcher.convert.other_game";
            args = {disc_name(match.identity.disc), owner->label, match.identity.release};
        } else {
            {
                std::lock_guard<std::mutex> lock(c.mutex);
                c.disc = match.identity.disc;
            }
            std::string folder = game_folder(game);
            std::error_code ec;
            std::filesystem::create_directories(folder, ec);
            finish(convert_game_disc(match, game->converter, folder, control), match.identity.disc, &match.identity);
        }
    }
    std::lock_guard<std::mutex> lock(c.mutex);
    c.message = outcome;
    c.message_args = args;
    for (const std::string &notice : notices)
        detail += (detail.empty() ? "" : " ") + notice;
    c.detail = detail;
    c.succeeded = ok;
    c.running.store(false);
}

void file_chosen(void *user, const char *path) {
    DiscField *field = static_cast<DiscField *>(user);
    if (path)
        std::snprintf(field->path, sizeof(field->path), "%s", path);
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
    screen.autosave = {};
    zsv_slot_info(store, ZSV_SLOT_AUTOSAVE, &screen.autosave);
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
    /* The automatic save first, as the game's screens show it; it is loaded in the game. */
    if (screen.autosave.state == ZSV_SLOT_VALID) {
        ZsvCardTime t = zsv_card_time_from_unix(screen.autosave.write_time);
        char when[32];
        std::snprintf(when, sizeof(when), "%04u-%02u-%02u %02u:%02u", t.year, t.month, t.day, t.hour, t.minute);
        ImGui::TextUnformatted(
            ui_format(screen.autosave.from_backup ? "launcher.saves.autosave_backup" : "launcher.saves.autosave",
                      {when})
                .c_str());
    } else {
        ImGui::TextDisabled("%s",
                            ui_text(screen.autosave.state == ZSV_SLOT_ABSENT ? "launcher.saves.autosave_none"
                                                                             : "launcher.saves.autosave_damaged"));
    }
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
    audio_register_options(screen.registry, &screen.audio);
    ui_register_options(screen.registry, &screen.ui);
    /* The bindings are named by the controls of the first game. */
    const ZGameModule *first = app_games().front();
    zi_set_actions(first->input_actions, first->input_action_count);
    input_register_options(screen.registry, screen.path.c_str(), &screen.input, app_input_games());
    SpeedOptions speed;
    speed_register_options(screen.registry, &speed);
    std::vector<std::string> game_ids;
    for (const ZGameModule *game : app_games())
        game_ids.push_back(game->id);
    mods_register_options(screen.registry, game_ids);
    DebugOptions debug;
    debug_register_options(screen.registry, &debug);
    AutosaveOptions autosave;
    autosave_register_options(screen.registry, &autosave);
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
 * group whose tab is shown (display, input, or a group's id such as audio, ui or files), the profile of
 * the remapping screen and a capture that waits from the start. */
void apply_open_words(Launcher *l) {
    SettingsScreen &screen = l->settings;
    std::string open, profile, action;
    if (open_word(l->args.launcher_open, "display", nullptr))
        open += "video,";
    for (const char *group : {"audio", "ui", "files", "video", "debug"}) {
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
    std::string mods_game;
    if (open_word(l->args.launcher_open, "game", &mods_game)) {
        for (size_t i = 0; i < app_games().size(); i++) {
            if (mods_game == app_games()[i]->id)
                l->mods.select = static_cast<int>(i);
        }
    }
    if (open_word(l->args.launcher_open, "add", &l->mods.test_add) ||
        open_word(l->args.launcher_open, "remove", &l->mods.test_remove)) {
        l->mods.dialog.game = l->mods.select >= 0 ? static_cast<size_t>(l->mods.select) : 0;
        l->mods.test_yes = open_word(l->args.launcher_open, "yes", nullptr);
    }
    if (!open.empty() || open_word(l->args.launcher_open, "settings", nullptr))
        l->page = PAGE_SETTINGS;
    else if (open_word(l->args.launcher_open, "mods", nullptr))
        l->page = PAGE_MODS;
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
        c.game = game;
        c.disc = -1;
        c.message.clear();
        c.message_args.clear();
        c.detail.clear();
    }
    c.running.store(true);
    l->data_stale = true;
    c.thread = std::thread([l, game, disc = std::move(disc)]() mutable {
        zp_thread_set_name("convert");
        convert_thread(l, game, std::move(disc));
    });
}

/* Before a game starts: the generated layer of its active mods (mods.h), on the conversion's thread,
 * built when the cache folder does not have it so that the game does not build it at its start.
 * Its progress shows in the game's section like a conversion's. */
void start_mod_layer(Launcher *l, const ZGameModule *game) {
    const ZcfgOption *option = l->settings.registry ? mods_active_option(l->settings.registry, game->id) : nullptr;
    const std::string active = option ? zcfg_get_string(option) : "";
    const std::string pack = l->args.pack.empty() ? app_pack_path(game) : l->args.pack;
    const std::vector<std::string> extra = l->args.mods;
    Conversion &c = l->conversion;
    if (c.thread.joinable())
        c.thread.join();
    c.cancel.store(false);
    c.bytes_done.store(0);
    c.bytes_total.store(0);
    {
        std::lock_guard<std::mutex> lock(c.mutex);
        c.stage = "mods";
        c.game = game;
        c.disc = -1;
        c.message.clear();
        c.message_args.clear();
        c.detail.clear();
    }
    c.running.store(true);
    c.thread = std::thread([l, game, active, pack, extra]() {
        zp_thread_set_name("mods");
        Conversion &c = l->conversion;
        ZmodList *mods = mods_active(game, active.c_str(), extra, l->log);
        ZmodLayerJob job;
        int result = Z_OK;
        if (zmod_list_count(mods) > 0) {
            auto progress = [&c](const ZGameConvertProgress &p) {
                c.bytes_done.store(p.files_done);
                c.bytes_total.store(p.files_total);
            };
            result = mods_prepare_layer(game, mods, pack, job, progress, [&c]() { return c.cancel.load(); });
        }
        zmod_list_destroy(mods);
        {
            std::lock_guard<std::mutex> lock(c.mutex);
            c.succeeded = result == Z_OK;
            if (result != Z_OK && result != Z_ERROR_BUSY) {
                c.message = "launcher.mods.failed";
                c.detail = job.error;
            }
        }
        if (job.built)
            zlog_write(l->log, ZLOG_INFO, "mods: the generated layer of %s was built in %.2f s", game->id, job.seconds);
        c.running.store(false);
    });
}

/* The disc's path with its file dialog and the button that converts it. For a game of several
 * discs the one field takes any of them: the disc says which one it is. */
void draw_disc_row(Launcher *l, const ZGameModule *game, DiscField &field, bool ready) {
    const ImGuiStyle &style = ImGui::GetStyle();
    const char *convert = ready ? "launcher.convert_again" : "launcher.convert";
    float buttons = ImGui::CalcTextSize(ui_text("launcher.browse")).x + ImGui::CalcTextSize(ui_text(convert)).x +
                    style.FramePadding.x * 4.0f + style.ItemSpacing.x * 2.0f;
    ImGui::SetNextItemWidth(-buttons);
    ImGui::InputTextWithHint("##disc", ui_text(game->disc_count > 1 ? "launcher.discs_hint" : "launcher.disc_hint"),
                             field.path, sizeof(field.path));
    if (game->disc_count > 1)
        ImGui::SetItemTooltip("%s", ui_text("launcher.discs_help"));
    ImGui::SameLine();
    ImGui::BeginDisabled(l->conversion.running.load());
    if (ImGui::Button(ui_label("launcher.browse", "browse").c_str()))
        zp_open_file_dialog(l->window, ui_text("launcher.disc_dialog"), file_chosen, &field);
    ImGui::SameLine();
    ImGui::BeginDisabled(field.path[0] == '\0');
    if (ImGui::Button(ui_label(convert, "convert").c_str()))
        start_conversion(l, game, field.path);
    ImGui::EndDisabled();
    ImGui::EndDisabled();
}

/* The discs of a game of several discs, each with its data set and whether it is converted. */
void draw_disc_list(const ZGameModule *game, const GameDataState &state) {
    if (!ImGui::BeginTable("discs", 3, ImGuiTableFlags_SizingFixedFit))
        return;
    /* The widths from the texts, so that the table is whole on the first frame it is drawn. */
    float widths[3] = {0.0f, 0.0f, 0.0f};
    for (int disc = 0; disc < game->disc_count; disc++) {
        widths[0] = std::max(widths[0], ImGui::CalcTextSize(disc_name(disc).c_str()).x);
        widths[1] = std::max(widths[1], ImGui::CalcTextSize(game->discs[disc].product_code).x);
    }
    widths[2] = std::max(ImGui::CalcTextSize(ui_text("launcher.disc_converted")).x,
                         ImGui::CalcTextSize(ui_text("launcher.disc_missing")).x);
    for (float width : widths)
        ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, width);
    for (int disc = 0; disc < game->disc_count; disc++) {
        bool present = disc < static_cast<int>(state.discs.size()) && state.discs[static_cast<size_t>(disc)];
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(disc_name(disc).c_str());
        ImGui::TableNextColumn();
        ImGui::TextDisabled("%s", game->discs[disc].product_code);
        ImGui::TableNextColumn();
        if (present)
            ImGui::TextColored(ImVec4(0.45f, 0.80f, 0.50f, 1.0f), "%s", ui_text("launcher.disc_converted"));
        else
            ImGui::TextColored(ImVec4(0.90f, 0.70f, 0.35f, 1.0f), "%s", ui_text("launcher.disc_missing"));
    }
    ImGui::EndTable();
}

/* The page of the games: for each one, Play when its data is there, and otherwise the disc to
 * convert, the progress of a conversion and how the last one went. A game of several discs
 * lists its discs, which are converted one by one. */
void draw_play(Launcher *l) {
    Conversion &c = l->conversion;
    const ImVec2 kPlaySize(220.0f, 44.0f);
    const std::vector<const ZGameModule *> &games = app_games();
    if (l->automatic && !l->automatic_started) {
        /* convert=DISC converts into the data of the game the disc belongs to, or from the section
         * of the game game=ID names as a person would; render[=ID] builds the render pack of that
         * game or of the first game whose main pack is there. */
        l->automatic_started = true;
        std::string disc, id;
        if (open_word(l->args.launcher_open, "convert", &disc)) {
            const ZGameModule *section = nullptr;
            if (open_word(l->args.launcher_open, "game", &id))
                section = app_find_game(id);
            start_conversion(l, section, disc);
        } else {
            open_word(l->args.launcher_open, "render", &id);
            read_data_state(l, true);
            const ZGameModule *target = id.empty() ? nullptr : app_find_game(id);
            for (size_t i = 0; i < games.size() && !target && id.empty(); i++) {
                if (l->data[i].main)
                    target = games[i];
            }
            start_conversion(l, target ? target : games.front(), std::string());
        }
    }
    bool running = c.running.load();
    const ZGameModule *converting = nullptr;
    int converting_disc = -1;
    std::string stage, message, detail;
    {
        std::lock_guard<std::mutex> lock(c.mutex);
        converting = c.game;
        converting_disc = c.disc;
        stage = c.stage;
        if (!c.message.empty())
            message = message_text(c.message, c.message_args);
        detail = c.detail;
    }
    read_data_state(l, false);
    for (size_t index = 0; index < games.size(); index++) {
        const ZGameModule *game = games[index];
        const GameDataState &state = l->data[index];
        ImGui::PushID(game->id);
        ImGui::SeparatorText(game->label);
        ImGui::Spacing();
        /* The conversion is followed in the section of its game, or in the first one while the disc
         * has not said which game it belongs to. */
        if (running && (converting == game || (!converting && index == 0))) {
            uint64_t done = c.bytes_done.load(), total = c.bytes_total.load();
            const char *stage_text = stage == "verify"   ? "launcher.convert.verifying"
                                     : stage == "render" ? "launcher.convert.rendering"
                                     : stage == "mods"   ? "launcher.mods.building"
                                                         : "launcher.convert.reading";
            ImGui::TextUnformatted(ui_text(stage_text));
            if (game->disc_count > 1 && converting_disc >= 0) {
                ImGui::SameLine();
                ImGui::TextDisabled("%s", disc_name(converting_disc).c_str());
            }
            ImGui::ProgressBar(total ? static_cast<float>(static_cast<double>(done) / static_cast<double>(total))
                                     : 0.0f,
                               ImVec2(-FLT_MIN, 0.0f));
            if (ImGui::Button(ui_label("launcher.convert.stop", "stop").c_str()))
                c.cancel.store(true);
            ImGui::PopID();
            continue;
        }
        const bool several = game->disc_count > 1;
        const bool ready = state.can_start();
        /* Data of a program the game's code does not follow are converted but not started, unless
         * the user forces it. */
        const bool refused = ready && state.unsupported() && !l->args.start_unsupported;
        if (ready) {
            if (state.unsupported())
                ImGui::TextWrapped("%s",
                                   ui_format(refused ? "launcher.unsupported_program" : "launcher.unsupported_forced",
                                             {state.identity.program, game->discs[0].product_code})
                                       .c_str());
            if (!refused) {
                ImGui::BeginDisabled(l->session != nullptr);
                if (ImGui::Button(ui_label("launcher.play", "play").c_str(), kPlaySize)) {
                    l->play_requested = true;
                    l->play_game = game;
                }
                ImGui::EndDisabled();
                ImGui::SameLine();
                ImGui::TextDisabled("%s", ui_format("launcher.data_ready", {std::to_string(state.entries)}).c_str());
            }
            if (state.identified) {
                /* Which data these are: the program and the catalog's name, or untested data. */
                std::string label = state.identity.program;
                const char *variant = state.identity.variant;
                if (variant[0] == '\0')
                    label += std::string(" (") + ui_text("launcher.data_untested") + ")";
                else if (label != variant)
                    label += std::string(" (") + variant + ")";
                ImGui::TextDisabled("%s", ui_format("launcher.data_of", {label}).c_str());
            }
        } else if (state.main && state.any_disc()) {
            /* The data read from the disc is there and only the render pack is missing or old. */
            ImGui::TextWrapped("%s", ui_text(state.render ? "launcher.render_pack_old" : "launcher.no_render_pack"));
            ImGui::BeginDisabled(running);
            if (ImGui::Button(ui_label("launcher.build_render_pack", "render").c_str(), ImVec2(0.0f, kPlaySize.y)))
                start_conversion(l, game, std::string());
            ImGui::EndDisabled();
        } else if (several) {
            std::string ids;
            for (int disc = 0; disc < game->disc_count; disc++)
                ids += std::string(disc ? ", " : "") + game->discs[disc].product_code;
            ImGui::TextWrapped("%s", ui_format("launcher.no_data_discs", {ids}).c_str());
        } else {
            ImGui::TextWrapped("%s", ui_format("launcher.no_data", {game->discs[0].product_code}).c_str());
        }
        if (several) {
            ImGui::Spacing();
            draw_disc_list(game, state);
            /* The game plays without a missing disc until the story reaches it, and then waits at
             * the screen that asks for that disc. */
            if (state.any_disc() && !state.every_disc()) {
                std::string missing;
                for (int disc = 0; disc < game->disc_count; disc++) {
                    if (!state.discs[static_cast<size_t>(disc)])
                        missing += (missing.empty() ? "" : ", ") + disc_name(disc);
                }
                ImGui::TextWrapped("%s", ui_format("launcher.disc_missing_play", {missing}).c_str());
            }
        }
        if (!message.empty() && converting == game) {
            std::string text = message;
            if (!detail.empty())
                text += " " + detail;
            ImGui::Spacing();
            ImGui::TextWrapped("%s", text.c_str());
        }
        ImGui::Spacing();
        /* With every disc's data in place a disc is asked for only to convert it again. */
        DiscField &field = l->disc_fields[index];
        if (!ready || (several && !state.every_disc()))
            draw_disc_row(l, game, field, false);
        else if (ImGui::CollapsingHeader(ui_label("launcher.data", "data").c_str()))
            draw_disc_row(l, game, field, true);
        ImGui::PopID();
    }
}

/* The saves of the first game, once its data is there. */
void draw_saves_page(Launcher *l) {
    read_data_state(l, false);
    for (size_t index = 0; index < app_games().size(); index++) {
        const ZGameModule *game = app_games()[index];
        if (std::strcmp(game->id, "x1") != 0)
            continue;
        ImGui::SeparatorText(game->label);
        /* The saves of the program of the converted data. */
        const GameDataState &state = l->data[index];
        x1_saves_set_program(state.identified ? state.identity.program : nullptr);
        if (!l->conversion.running.load() && state.can_start())
            draw_saves(l, game);
        else
            ImGui::TextDisabled("%s", ui_text("launcher.saves.need_data"));
    }
}

/* One mod of the list: its name, version, author, id and description, greyed when it cannot be used,
 * and the reason under it. With a Remove button (grey while can_remove is false) at the end of the id
 * line; returns whether it was pressed. */
bool draw_mod_text(const ZmodInfo &mod, bool usable, bool can_remove) {
    const ZmodManifest &m = mod.manifest;
    bool remove = false;
    ImGui::BeginGroup();
    ImGui::BeginDisabled(!usable);
    ImGui::TextUnformatted(m.name[0] ? m.name : (m.id[0] ? m.id : mod.path));
    if (m.version[0]) {
        ImGui::SameLine();
        ImGui::TextDisabled("%s", ui_format("launcher.mods.version", {m.version}).c_str());
    }
    if (m.author[0]) {
        ImGui::SameLine();
        ImGui::TextDisabled("%s", ui_format("launcher.mods.by", {m.author}).c_str());
    }
    if (m.id[0])
        ImGui::TextDisabled("%s", ui_format("launcher.mods.id", {m.id}).c_str());
    ImGui::EndDisabled();
    if (m.id[0])
        ImGui::SameLine();
    ImGui::BeginDisabled(!can_remove);
    remove = ImGui::SmallButton(ui_label("launcher.mods.remove", "mod_remove").c_str());
    ImGui::EndDisabled();
    ImGui::SetItemTooltip("%s", ui_text("launcher.mods.remove_help"));
    ImGui::BeginDisabled(!usable);
    if (m.description[0])
        ImGui::TextWrapped("%s", m.description);
    ImGui::EndDisabled();
    ImGui::EndGroup();
    return remove;
}

/* The text of a conflict: what both mods change and which one wins. */
std::string mods_conflict_text(const ModsConflictRow &c) {
    if (c.kind == ZMOD_CONFLICT_TEXT)
        return ui_format("launcher.mods.conflict.text", {c.id, c.path, c.winner, c.loser});
    if (c.kind == ZMOD_CONFLICT_TABLE)
        return ui_format("launcher.mods.conflict.table", {c.column, c.id, c.path, c.winner, c.loser});
    const char *key = c.kind == ZMOD_CONFLICT_MEMBER           ? "launcher.mods.conflict.member"
                      : c.kind == ZMOD_CONFLICT_IMAGE          ? "launcher.mods.conflict.image"
                      : c.kind == ZMOD_CONFLICT_FILE_AND_MEMBER ? "launcher.mods.conflict.file_and_member"
                                                               : "launcher.mods.conflict.file";
    return ui_format(key, {c.path, c.winner, c.loser});
}

/* The size of a copy, in MiB or GiB. */
std::string mods_size_text(uint64_t bytes) {
    char text[32];
    if (bytes >= (1ull << 30))
        std::snprintf(text, sizeof(text), "%.2f GiB", static_cast<double>(bytes) / static_cast<double>(1ull << 30));
    else
        std::snprintf(text, sizeof(text), "%.1f MiB", static_cast<double>(bytes) / static_cast<double>(1ull << 20));
    return text;
}

/* The mod's name for a message: its manifest's name, else its id. */
std::string mods_manifest_name(const ZmodManifest &m) {
    return m.name[0] ? m.name : m.id;
}

/* The question of deleting a mod of the game at index. */
void mods_ask_remove(ModsScreen &screen, size_t index, const ZmodInfo &mod) {
    screen.stage = MODS_STAGE_ASK_REMOVE;
    screen.stage_game = index;
    screen.question_open = false;
    screen.remove_path = mod.path;
    screen.remove_id = mod.manifest.id;
    screen.remove_name = mods_manifest_name(mod.manifest);
}

void mods_dialog_chosen(void *user, const char *path) {
    ModsDialog *dialog = static_cast<ModsDialog *>(user);
    std::lock_guard<std::mutex> lock(dialog->mutex);
    dialog->path = path ? path : "";
    dialog->ready = true;
}

/* Opens the system's chooser of a mod folder or of a .zpk pack for the game at index. */
void mods_choose(Launcher *l, size_t index, bool pack) {
    ModsDialog &dialog = l->mods.dialog;
    {
        std::lock_guard<std::mutex> lock(dialog.mutex);
        dialog.open = true;
        dialog.ready = false;
        dialog.game = index;
    }
    if (pack)
        zp_open_file_dialog_filtered(l->window, ui_text("launcher.mods.add_pack_dialog"), ui_text("launcher.mods.pack_filter"),
                                     "zpk", mods_dialog_chosen, &dialog);
    else
        zp_open_folder_dialog(l->window, ui_text("launcher.mods.add_folder_dialog"), mods_dialog_chosen, &dialog);
}

/* The message for a check that found the mod cannot be added. */
std::string mods_add_refusal(const ModsAddPlan &plan, const ZGameModule *game) {
    const std::string source = std::filesystem::path(plan.source).filename().string();
    switch (plan.status) {
    case MODS_ADD_NOT_FOUND: return ui_format("launcher.mods.add.not_found", {plan.source});
    case MODS_ADD_NOT_A_MOD: return ui_format("launcher.mods.add.not_a_mod", {source, plan.detail});
    case MODS_ADD_OTHER_GAME: {
        const ZGameModule *made_for = app_find_game(plan.manifest.game);
        return ui_format("launcher.mods.add.other_game", {source, made_for ? made_for->label : plan.manifest.game, game->label});
    }
    case MODS_ADD_ALREADY_HERE: return ui_format("launcher.mods.add.already_here", {source});
    case MODS_ADD_INSIDE: return ui_format("launcher.mods.add.inside", {plan.source});
    default:
        return ui_format("launcher.mods.add.name_taken", {std::filesystem::path(plan.target).filename().string(),
                                                          plan.manifest.id});
    }
}

void mods_start_copy(Launcher *l, size_t index) {
    ModsScreen &screen = l->mods;
    screen.stage = MODS_STAGE_COPYING;
    screen.stage_game = index;
    screen.question_open = false;
    screen.message.clear();
    screen.job = std::make_unique<ModsAddJob>(screen.plan, mods_folder(app_games()[index]));
}

/* A path was chosen for the game at index: reads and checks the mod, then copies it, asks about
 * replacing an installed one or says why it cannot be added. */
void mods_begin_add(Launcher *l, size_t index, const std::string &path) {
    ModsScreen &screen = l->mods;
    const ZGameModule *game = app_games()[index];
    ModsGame &g = *screen.games[index];
    g.found.scan(game);
    g.scanned = true;
    g.conflicts_stale = true;
    screen.plan = mods_add_check(mods_folder(game), game->id, g.found, path);
    screen.stage_game = index;
    if (screen.plan.status == MODS_ADD_OK || (screen.plan.status == MODS_ADD_REPLACE && screen.test_yes))
        mods_start_copy(l, index);
    else if (screen.plan.status == MODS_ADD_REPLACE) {
        screen.stage = MODS_STAGE_ASK_REPLACE;
        screen.question_open = false;
        screen.message.clear();
    } else {
        screen.message = mods_add_refusal(screen.plan, game);
    }
}

/* The end of a copy: rescans, enables the mod (a replaced one that was enabled keeps its place) and
 * says what happened. */
void mods_finish_add(Launcher *l) {
    ModsScreen &screen = l->mods;
    const size_t index = screen.stage_game;
    const ZGameModule *game = app_games()[index];
    ModsAddJob &job = *screen.job;
    job.wait();
    const ZmodManifest &m = job.plan.manifest;
    if (job.result == MODS_COPY_OK) {
        ZcfgOption *option = l->settings.registry ? mods_active_option(l->settings.registry, game->id) : nullptr;
        bool was_enabled = false;
        if (option) {
            std::vector<std::string> ids = mods_split_ids(zcfg_get_string(option));
            was_enabled = std::find(ids.begin(), ids.end(), m.id) != ids.end();
            if (mods_set_enabled(ids, m.id, true))
                zcfg_set_string(option, mods_join_ids(ids).c_str());
        }
        screen.message = ui_format(was_enabled ? "launcher.mods.add.replaced" : "launcher.mods.add.done",
                                   {mods_manifest_name(m), m.version});
        zlog_write(l->log, ZLOG_INFO, "mods: added %s to %s", m.id, job.plan.target.c_str());
    } else if (job.result == MODS_COPY_CANCELLED) {
        screen.message = ui_text("launcher.mods.add.cancelled");
    } else {
        screen.message = ui_format("launcher.mods.add.failed", {job.error});
        zlog_write(l->log, ZLOG_ERROR, "mods: adding %s failed: %s", m.id, job.error.c_str());
    }
    screen.games[index]->scanned = false;
    screen.job.reset();
    screen.stage = MODS_STAGE_IDLE;
}

/* The user confirmed deleting the mod asked for: deletes it, and takes its id off the list of the
 * enabled mods when no other mod of the folder has it. */
void mods_do_remove(Launcher *l) {
    ModsScreen &screen = l->mods;
    const size_t index = screen.stage_game;
    const ZGameModule *game = app_games()[index];
    ModsGame &g = *screen.games[index];
    std::string error;
    if (!mods_remove(mods_folder(game), screen.remove_path, error)) {
        screen.message = ui_format("launcher.mods.delete_failed", {screen.remove_name, error});
        zlog_write(l->log, ZLOG_ERROR, "mods: removing %s failed: %s", screen.remove_path.c_str(), error.c_str());
        return;
    }
    zlog_write(l->log, ZLOG_INFO, "mods: removed %s", screen.remove_path.c_str());
    g.found.scan(game);
    g.scanned = true;
    g.conflicts_stale = true;
    ZcfgOption *option = l->settings.registry ? mods_active_option(l->settings.registry, game->id) : nullptr;
    if (option && !g.found.find(screen.remove_id)) {
        std::vector<std::string> ids = mods_split_ids(zcfg_get_string(option));
        if (mods_set_enabled(ids, screen.remove_id, false))
            zcfg_set_string(option, mods_join_ids(ids).c_str());
    }
    screen.message = ui_format("launcher.mods.delete_done", {screen.remove_name});
}

/* Every frame, whatever page is shown: takes what a dialog chose, and ends a copy that is done. */
void mods_poll(Launcher *l) {
    ModsScreen &screen = l->mods;
    while (screen.games.size() < app_games().size())
        screen.games.push_back(std::make_unique<ModsGame>());
    std::string chosen;
    bool have = false;
    {
        std::lock_guard<std::mutex> lock(screen.dialog.mutex);
        if (screen.dialog.ready) {
            screen.dialog.ready = false;
            screen.dialog.open = false;
            chosen = std::move(screen.dialog.path);
            have = !chosen.empty();
        }
    }
    if (!have && !screen.test_add.empty()) {
        chosen = std::move(screen.test_add);
        screen.test_add.clear();
        have = true;
    }
    if (have && screen.stage == MODS_STAGE_IDLE)
        mods_begin_add(l, screen.dialog.game, chosen);
    if (!screen.test_remove.empty() && screen.stage == MODS_STAGE_IDLE) {
        ModsGame &g = *screen.games[screen.dialog.game];
        g.found.scan(app_games()[screen.dialog.game]);
        g.scanned = true;
        g.conflicts_stale = true;
        const ZmodInfo *mod = g.found.find(screen.test_remove);
        screen.test_remove.clear();
        if (mod) {
            mods_ask_remove(screen, screen.dialog.game, *mod);
            if (screen.test_yes) {
                screen.stage = MODS_STAGE_IDLE;
                mods_do_remove(l);
            }
        }
    }
    if (screen.stage == MODS_STAGE_COPYING && screen.job && screen.job->finished())
        mods_finish_add(l);
}

/* The question of replacing a mod or deleting one, over the page. */
void draw_mods_question(Launcher *l) {
    ModsScreen &screen = l->mods;
    const bool replace = screen.stage == MODS_STAGE_ASK_REPLACE;
    if (!replace && screen.stage != MODS_STAGE_ASK_REMOVE) {
        screen.question_open = false;
        return;
    }
    const ZGameModule *game = app_games()[screen.stage_game];
    const char *title = replace ? "launcher.mods.add.replace_title" : "launcher.mods.delete_title";
    if (!screen.question_open) {
        ImGui::OpenPopup("###mods_question");
        screen.question_open = true;
    }
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    const std::string label = std::string(ui_text(title)) + "###mods_question";
    if (!ImGui::BeginPopupModal(label.c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        /* Closed by the system of the window (Escape): the same as Cancel. */
        screen.stage = MODS_STAGE_IDLE;
        screen.question_open = false;
        return;
    }
    ImGui::PushTextWrapPos(ImGui::GetFontSize() * 32.0f);
    bool yes = false, no = false;
    if (replace) {
        const ModsAddPlan &plan = screen.plan;
        ImGui::TextWrapped("%s", ui_format("launcher.mods.add.replace_text", {plan.manifest.id}).c_str());
        ImGui::Spacing();
        ImGui::TextWrapped("%s", ui_format("launcher.mods.add.installed",
                                           {mods_manifest_name(plan.installed.manifest), plan.installed.manifest.version})
                                     .c_str());
        ImGui::TextWrapped("%s",
                           ui_format("launcher.mods.add.new", {mods_manifest_name(plan.manifest), plan.manifest.version}).c_str());
        const int order = mods_compare_versions(plan.manifest.version, plan.installed.manifest.version);
        ImGui::TextDisabled("%s", ui_text(order > 0 ? "launcher.mods.add.newer"
                                          : order < 0 ? "launcher.mods.add.older"
                                                      : "launcher.mods.add.same"));
        ImGui::Spacing();
        ImGui::TextWrapped("%s", ui_text("launcher.mods.add.replace_note"));
    } else {
        ImGui::TextWrapped("%s", ui_format("launcher.mods.delete_text", {screen.remove_name, screen.remove_path}).c_str());
        ImGui::TextDisabled("%s", ui_text("launcher.mods.delete_note"));
    }
    ImGui::PopTextWrapPos();
    ImGui::Spacing();
    yes = ImGui::Button(ui_label(replace ? "launcher.mods.add.replace" : "launcher.mods.remove", "mods_yes").c_str());
    ImGui::SameLine();
    no = ImGui::Button(ui_label("launcher.mods.add.cancel", "mods_no").c_str());
    if (yes || no)
        ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
    if (yes || no) {
        screen.question_open = false;
        const int asked = screen.stage;
        screen.stage = MODS_STAGE_IDLE;
        if (yes && asked == MODS_STAGE_ASK_REPLACE)
            mods_start_copy(l, screen.stage_game);
        else if (yes)
            mods_do_remove(l);
    }
    (void)game;
}

/* The mods of one game: the enabled ones in their order, the others, and the conflicts of the
 * enabled set. Each change is written to the setting files.mods.GAME at once, and the next start
 * of the game applies it. */
void draw_mods_game(Launcher *l, size_t index) {
    ModsScreen &screen = l->mods;
    const ZGameModule *game = app_games()[index];
    ModsGame &g = *screen.games[index];
    ZcfgOption *option = l->settings.registry ? mods_active_option(l->settings.registry, game->id) : nullptr;
    if (!option)
        return;
    const std::string folder = mods_folder(game);
    if (!g.scanned) {
        g.found.scan(game);
        g.scanned = true;
        g.conflicts_stale = true;
    }
    std::vector<std::string> ids = mods_split_ids(zcfg_get_string(option));
    const std::string enabled_text = mods_join_ids(ids);
    if (g.conflicts_stale || g.conflicts_for != enabled_text) {
        const std::string pack = l->args.pack.empty() ? app_pack_path(game) : l->args.pack;
        g.conflicts = mods_conflict_rows(game, pack, g.found, ids);
        g.conflicts_for = enabled_text;
        g.conflicts_stale = false;
    }

    ImGui::TextWrapped("%s", ui_text("launcher.mods.restart_note"));
    ImGui::TextDisabled("%s", ui_format("launcher.mods.folder", {folder}).c_str());
    if (ImGui::Button(ui_label("launcher.mods.open_folder", "open_folder").c_str())) {
        std::error_code ec;
        std::filesystem::create_directories(folder, ec);
        screen.message = zp_open_folder(folder.c_str()) ? std::string() : ui_text("launcher.mods.open_failed");
    }
    ImGui::SetItemTooltip("%s", ui_text("launcher.mods.open_folder_help"));
    ImGui::SameLine();
    if (ImGui::Button(ui_label("launcher.mods.rescan", "rescan").c_str()))
        g.scanned = false;
    /* A mod is added from a folder or a pack with the system's chooser, and copied into the folder. */
    bool dialog_open;
    {
        std::lock_guard<std::mutex> lock(screen.dialog.mutex);
        dialog_open = screen.dialog.open;
    }
    const bool busy = dialog_open || screen.stage != MODS_STAGE_IDLE;
    ImGui::BeginDisabled(busy);
    if (ImGui::Button(ui_label("launcher.mods.add_folder", "add_folder").c_str()))
        mods_choose(l, index, false);
    ImGui::SetItemTooltip("%s", ui_text("launcher.mods.add_folder_help"));
    ImGui::SameLine();
    if (ImGui::Button(ui_label("launcher.mods.add_pack", "add_pack").c_str()))
        mods_choose(l, index, true);
    ImGui::SetItemTooltip("%s", ui_text("launcher.mods.add_pack_help"));
    ImGui::EndDisabled();
    if (screen.stage == MODS_STAGE_COPYING && screen.stage_game == index && screen.job) {
        const uint64_t done = screen.job->state.done.load(), total = screen.job->state.total.load();
        ImGui::TextUnformatted(ui_format("launcher.mods.add.copying", {mods_manifest_name(screen.job->plan.manifest),
                                                                       mods_size_text(done), mods_size_text(total)})
                                   .c_str());
        ImGui::ProgressBar(total ? static_cast<float>(static_cast<double>(done) / static_cast<double>(total)) : 0.0f,
                           ImVec2(ImGui::GetContentRegionAvail().x * 0.6f, 0.0f));
        ImGui::SameLine();
        if (ImGui::Button(ui_label("launcher.mods.add.cancel", "add_cancel").c_str()))
            screen.job->stop();
    }
    if (!screen.message.empty())
        ImGui::TextWrapped("%s", screen.message.c_str());

    /* A change made by a button is applied after the lists are drawn. */
    bool changed = false;
    std::vector<std::string> next = ids;

    ImGui::SeparatorText(ui_format("launcher.mods.active_title", {std::to_string(ids.size())}).c_str());
    if (ids.empty())
        ImGui::TextDisabled("%s", ui_text("launcher.mods.none_active"));
    else
        ImGui::TextDisabled("%s", ui_text("launcher.mods.active_help"));
    for (size_t i = 0; i < ids.size(); i++) {
        const ZmodInfo *mod = g.found.find(ids[i]);
        const bool usable = mod && mod->valid;
        ImGui::PushID(static_cast<int>(i));
        ImGui::AlignTextToFramePadding();
        ImGui::Text("%2d.", static_cast<int>(i + 1));
        ImGui::SameLine();
        ImGui::BeginDisabled(i == 0);
        if (ImGui::ArrowButton("##up", ImGuiDir_Up))
            changed |= mods_move(next, i, -1);
        ImGui::EndDisabled();
        ImGui::SetItemTooltip("%s", ui_text("launcher.mods.up"));
        ImGui::SameLine();
        ImGui::BeginDisabled(i + 1 == ids.size());
        if (ImGui::ArrowButton("##down", ImGuiDir_Down))
            changed |= mods_move(next, i, 1);
        ImGui::EndDisabled();
        ImGui::SetItemTooltip("%s", ui_text("launcher.mods.down"));
        ImGui::SameLine();
        if (usable) {
            bool on = true;
            if (ImGui::Checkbox("##on", &on))
                changed |= mods_set_enabled(next, ids[i], false);
        } else if (ImGui::Button(ui_label("launcher.mods.disable", "disable").c_str())) {
            changed |= mods_set_enabled(next, ids[i], false);
        }
        ImGui::SameLine();
        if (mod) {
            if (draw_mod_text(*mod, usable, !busy)) {
                mods_ask_remove(screen, index, *mod);
            }
            if (!usable)
                ImGui::TextWrapped("%s", ui_format("launcher.mods.error", {mod->error}).c_str());
        } else {
            ImGui::TextDisabled("%s", ui_format("launcher.mods.missing", {ids[i]}).c_str());
        }
        ImGui::PopID();
        ImGui::Separator();
    }

    /* The conflicts of the enabled set, one line each, under a heading that counts them. */
    if (g.conflicts.empty()) {
        ImGui::TextDisabled("%s", ui_text("launcher.mods.conflicts_none"));
    } else {
        const std::string title =
            ui_format("launcher.mods.conflicts_title", {std::to_string(g.conflicts.size())}) + "###conflicts";
        if (ImGui::CollapsingHeader(title.c_str())) {
            ImGui::TextWrapped("%s", ui_text("launcher.mods.conflicts_help"));
            for (const ModsConflictRow &c : g.conflicts) {
                ImGui::Bullet();
                ImGui::TextWrapped("%s", mods_conflict_text(c).c_str());
            }
        }
    }

    /* The mods that are not enabled: the sound ones to enable, the others greyed with the reason. */
    int others = 0;
    for (int i = 0; i < zmod_list_count(g.found.list); i++) {
        const ZmodInfo *mod = zmod_list_at(g.found.list, i);
        others += !(std::find(ids.begin(), ids.end(), mod->manifest.id) != ids.end() && mod == g.found.find(mod->manifest.id));
    }
    ImGui::SeparatorText(ui_format("launcher.mods.available_title", {std::to_string(others)}).c_str());
    if (zmod_list_count(g.found.list) == 0)
        ImGui::TextDisabled("%s", ui_text("launcher.mods.none"));
    for (int i = 0; i < zmod_list_count(g.found.list); i++) {
        const ZmodInfo *mod = zmod_list_at(g.found.list, i);
        if (std::find(ids.begin(), ids.end(), mod->manifest.id) != ids.end() && mod == g.found.find(mod->manifest.id))
            continue;
        ImGui::PushID(i);
        ImGui::BeginDisabled(!mod->valid);
        bool on = false;
        if (ImGui::Checkbox("##on", &on) && on)
            changed |= mods_set_enabled(next, mod->manifest.id, true);
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (draw_mod_text(*mod, mod->valid, !busy)) {
            mods_ask_remove(screen, index, *mod);
        }
        if (!mod->valid) {
            if (g.found.other_game[static_cast<size_t>(i)]) {
                const ZGameModule *made_for = app_find_game(mod->manifest.game);
                ImGui::TextWrapped("%s",
                                   ui_format("launcher.mods.other_game", {made_for ? made_for->label : mod->manifest.game})
                                       .c_str());
            } else {
                ImGui::TextWrapped("%s", ui_format("launcher.mods.error", {mod->error}).c_str());
            }
        }
        ImGui::PopID();
        ImGui::Separator();
    }

    if (changed)
        zcfg_set_string(option, mods_join_ids(next).c_str());
}

/* The mods page: a tab for each game. */
void draw_mods(Launcher *l) {
    ModsScreen &screen = l->mods;
    while (screen.games.size() < app_games().size())
        screen.games.push_back(std::make_unique<ModsGame>());
    if (!screen.shown) {
        screen.shown = true;
        for (std::unique_ptr<ModsGame> &g : screen.games)
            g->scanned = false;
    }
    if (ImGui::BeginTabBar("##mods_games")) {
        for (size_t i = 0; i < app_games().size(); i++) {
            const std::string label = std::string(app_games()[i]->label) + "###mods." + app_games()[i]->id;
            const bool chosen = screen.select == static_cast<int>(i);
            if (ImGui::BeginTabItem(label.c_str(), nullptr, chosen ? ImGuiTabItemFlags_SetSelected : 0)) {
                draw_mods_game(l, i);
                ImGui::EndTabItem();
            }
        }
        ImGui::EndTabBar();
    }
    draw_mods_question(l);
    screen.select = -1;
}

void draw(void *user) {
    Launcher *l = static_cast<Launcher *>(user);
    /* A conversion asked for on the command line is started and followed on the games' page. */
    if (l->automatic)
        l->page = PAGE_PLAY;
    if (l->page != PAGE_MODS) {
        l->mods.shown = false;
        l->mods.question_open = false;
    }
    mods_poll(l);
    static const char *const kTitles[PAGE_COUNT] = {"launcher.play", "launcher.saves", "launcher.mods",
                                                    "launcher.settings", "launcher.about"};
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
    case PAGE_MODS: draw_mods(l); break;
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

/* Starts the game's session in a new process. With wait, returns when it has ended, with its exit
 * status; without, returns at once with Z_EXIT_QUIT, and the loop sees the session end. */
int start_session(Launcher *l, const ZGameModule *game, bool wait) {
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
    if (l->args.start_unsupported)
        strings.push_back("--start-unsupported");
    for (const std::string &setting : l->args.settings) {
        strings.push_back("--set");
        strings.push_back(setting);
    }
    for (const std::string &path : l->args.mods) {
        strings.push_back("--mod");
        strings.push_back(path);
    }
    std::vector<const char *> argv;
    for (const std::string &text : strings)
        argv.push_back(text.c_str());
    argv.push_back(nullptr);
    int exit_code = 0;
    if (!wait) {
        l->session = zp_spawn_self_start(argv.data());
        return l->session ? Z_EXIT_QUIT : Z_EXIT_ERROR;
    }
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
    if (args.data_dir.empty())
        display_own_shader_cache();
    log_file_start("launcher", l.log);

    l.automatic = open_word(args.launcher_open, "convert", nullptr) || open_word(args.launcher_open, "render", nullptr);
    l.disc_fields.resize(app_games().size());
    /* An automated run has no one to press Play: it starts the first game that has data. */
    if (!l.automatic && args.launcher_frames == 0 && (args.frame_limit > 0 || args.hidden)) {
        for (const ZGameModule *game : app_games()) {
            if (!args.pack.empty() || game_data_state(game, game_folder(game)).main)
                return start_session(&l, game, true) == Z_EXIT_ERROR ? Z_EXIT_ERROR : Z_EXIT_QUIT;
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
        ui_strings_register();
        const std::string english = ui_gpu_failure_text(true);
        zlog_write(l.log, ZLOG_ERROR, "%s", english.c_str());
        if (!args.hidden) {
            ui_apply_language_from_settings(l.log);
            zp_message_box("Project Zohar", ui_gpu_failure_text(false).c_str(), true);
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
        int session_exit = 0;
        if (l.session && zp_process_finished(l.session, &session_exit)) {
            zlog_write(l.log, ZLOG_INFO, "the session ended with reason %d", session_exit);
            zp_process_free(l.session);
            l.session = nullptr;
            settle = std::max(settle, kSettleFrames);
        }
        bool busy = l.automatic || l.conversion.running.load() || l.play_requested ||
                    l.mods.stage == MODS_STAGE_COPYING;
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
                       message_text(l.conversion.message, l.conversion.message_args).c_str(),
                       l.conversion.detail.empty() ? "" : " ", l.conversion.detail.c_str());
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
            if (!l.layer_started) {
                /* The mods' generated layer first, then the game. */
                l.layer_started = true;
                start_mod_layer(&l, l.play_game);
            } else {
                l.layer_started = false;
                l.play_requested = false;
                /* The launcher's window stays open beside the game and works: a disc that the game waits
                 * for can be converted here, and the game goes on by itself. A stopped build of the
                 * layer starts no game. */
                if (!l.conversion.cancel.load())
                    start_session(&l, l.play_game, false);
            }
        }
    }
    int status = l.automatic ? automatic_status : Z_EXIT_QUIT;
    if (args.launcher_frames > 0 && zr_gpu_error_count(zr_context_gpu(l.render)) != 0)
        status = Z_EXIT_ERROR;
    l.conversion.cancel.store(true);
    if (l.conversion.thread.joinable())
        l.conversion.thread.join();
    /* A game still playing goes on without the launcher. */
    if (l.session)
        zp_process_free(l.session);
    settings_autosave_flush(l.settings.autosave);
    input_stop(l.settings.input_runtime);
    zdbg_overlay_destroy(l.overlay);
    zr_context_destroy(l.render);
    zp_window_destroy(l.window);
    zp_shutdown();
    return status;
}
