/* The launcher: lists the games of the program, converts a disc into a game's data and
 * starts a session in a new process. */
#include "app.h"
#include "autosave.h"
#include "conversion.h"
#include "debug_wiring.h"
#include "disc_choice.h"
#include "game_files.h"
#include "problem_report.h"
#include "audio_options.h"
#include "display.h"
#include "input_options.h"
#include "input_screen.h"
#include "launcher_home.h"
#include "launcher_mods.h"
#include "mods.h"
#include "mods_rows.h"
#include "perf_stats.h"
#include "settings_rows.h"
#include "settings_view.h"
#include "speed_control.h"
#include "texture_dump.h"
#include "ui_strings.h"
#include "ui_widgets.h"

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
#include "zohar/zsv_transfer.h"

#include <imgui.h>

#include <algorithm>
#include <cctype>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <memory>
#include <mutex>
#include <system_error>
#include <thread>
#include <utility>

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
    bool checking = false; /* it reads the packs that are there and writes nothing. The main thread's */
};

/* What the main screen's dialog shows of a game. */
enum SetupView {
    SETUP_VIEW_STEP = 0, /* the step the game is at */
    SETUP_VIEW_DATA,     /* its data: their size, checking and deleting them */
    SETUP_VIEW_DELETE    /* the question before they are deleted */
};

/* The disc field of a game's section. The file dialog's callback may run on another thread, so
 * it leaves a chosen path under mutex and the page copies it into path on its next frame. */
struct DiscField {
    char path[1024] = "";
    std::mutex mutex;
    std::string pending_path;
    bool pending_ready = false;
};

/* The saves page of one game: its save slots, the import of the original's saves from a card
 * image, a folder card, a .psu or a .max file, and the export of a slot (zohar/zsv_transfer.h).
 * The slots are read again each time the page opens. A chosen file waits in pending_ (guarded by
 * mutex because system dialog callbacks may run on another thread) until the page's next frame
 * acts on it. */
struct SavesScreen {
    bool loaded = false;
    std::string program; /* the program of the converted data the slots were read for */
    std::vector<std::pair<int, ZsvSlotInfo>> slots; /* the slots that hold something */
    ZsvSlotInfo autosave = {};                      /* the automatic save's slot (ZSV_SLOT_AUTOSAVE) */
    bool overwrite = false;
    std::mutex mutex;
    std::string pending_import;
    std::string pending_export;
    int pending_export_slot = -1;
    int pending_export_format = 0;
    std::string message;
    bool message_ok = false;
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
    MODS_STAGE_ASK_REMOVE,  /* the question of deleting an installed mod */
    MODS_STAGE_ASK_KIND     /* the Mods screen's question of a folder or a pack */
};
struct ModsScreen {
    std::vector<std::unique_ptr<ModsGame>> games; /* in the order of app_games() */
    bool shown = false;                          /* the page was drawn in the last frame */
    int select = -1;                             /* the game whose tab is chosen at the next frame */
    std::string message;
    bool failed = false; /* the message says what went wrong: the Mods screen shows it in a dialog */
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

/* A disc chosen in the system's dialog, whose callback may run on another thread. */
struct SetupPick {
    std::mutex mutex;
    bool open = false;  /* the dialog is on the screen */
    bool ready = false; /* it ended: path is its choice, empty when cancelled */
    std::string path;
    size_t game = 0; /* the game it was opened for */
};
/* A file or folder chosen for a setting in the same way. */
struct PathPick {
    std::mutex mutex;
    bool ready = false;
    std::string path;             /* empty when cancelled */
    ZcfgOption *option = nullptr; /* the setting, while the dialog is open */
};
/* Which disc a chosen path is, read on a thread of its own. The results are the main thread's once
 * running is false. */
struct SetupCheck {
    std::thread thread;
    std::atomic<bool> running{false};
    bool started = false; /* running, or its results not taken yet */
    size_t game = 0;
    std::string path;
    bool readable = false;
    int owner = -1; /* the game the disc is of, -1 for none */
    ZGameDiscIdentity identity = {};
};
/* Setting a game up from the main screen: the discs chosen for each game, by its index in
 * app_games(), and the dialog that asks for them and converts them. */
struct SetupScreen {
    std::vector<std::vector<std::string>> chosen; /* the path of each disc, empty for none (disc_choice.h) */
    std::vector<std::vector<bool>> present;       /* and whether it is there now */
    bool open = false;                            /* the dialog shows */
    size_t game = 0;                              /* for this game */
    std::string message;                          /* what went wrong in the last step, or a warning */
    std::string good; /* the last message that says something went well: shown as such while it is the message */
    bool converting = false;                      /* a conversion started here has not been reported */
    size_t converting_game = 0;
    SetupView view = SETUP_VIEW_STEP;
    std::vector<uint64_t> bytes; /* the size of each game's converted data (game_files.h) */
    uint64_t bytes_free = 0;     /* on the drive of the dialog's game, 0 when not known */
    int64_t test_free = -1;      /* tests only, --launcher-open free=BYTES: the room a conversion finds */
    int waiting_before = 0; /* the discs that waited when the last one was started */
    SetupPick pick;
    SetupCheck check;
};

/* The pages of the launcher's window, chosen in the bar at its left. */
enum Page { PAGE_PLAY = 0, PAGE_SAVES, PAGE_MODS, PAGE_SETTINGS, PAGE_ABOUT, PAGE_COUNT };

struct Launcher {
    int page = PAGE_PLAY;
    ZpWindow *window = nullptr;
    ZrContext *render = nullptr;
    ZdbgOverlay *overlay = nullptr;
    AppArgs args;
    std::vector<std::unique_ptr<DiscField>> disc_fields; /* one per game, in the order of app_games() */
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
    std::vector<std::unique_ptr<SavesScreen>> saves; /* one per game, by its index in app_games() */
    int saves_select = -1;          /* the game whose saves tab is chosen at the next frame */
    /* Tests only: --launcher-open import=PATH and export=SLOT:PATH act on the chosen game's saves as
     * if the system's dialog had chosen that file. */
    std::string saves_test_import, saves_test_export;
    int saves_test_game = 0;
    /* Tests only: --launcher-open mouse=XxY holds the pointer at that point of the window, so that
     * a hidden run's picture shows what the pointer's hover does. */
    float test_mouse_x = -1.0f, test_mouse_y = -1.0f;
    bool test_click = false; /* click=XxY: and clicks there once, on the main screen */
    ModsScreen mods;
    SettingsScreen settings;
    int frames = 0;                  /* drawn so far */
    int width = 0, height = 0;       /* of the window, in pixels, as it was last drawn */
    uint64_t drawn_ns = 0;           /* when that was */
    uint64_t memory_checked_ns = 0;  /* watch_memory */
    uint64_t memory_limit_mib = 512; /* the size that watch_memory reports next */
    /* A conversion asked for on the command line (--launcher-open convert=DISC or render): the
     * launcher starts it on its first frame and quits when it ends, with its outcome as the
     * exit status. */
    bool automatic = false, automatic_started = false;
    /* The main screen, drawn with RmlUi, and whether it shows rather than the pages. Null when its
     * files are missing: the pages show alone, as before. */
    LauncherHome *home = nullptr;
    bool on_home = true;
    SetupScreen setup;
    PathPick path_pick;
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
 * seconds, for packs that were put in place by hand. Returns whether it read them. */
bool read_data_state(Launcher *l, bool now) {
    const uint64_t t = zp_time_ns();
    if (l->data_stale && !l->conversion.running.load()) {
        l->data_stale = false;
        now = true;
    }
    if (!now && l->data_read_ns != 0 && t - l->data_read_ns < 3000000000ull)
        return false;
    l->data_read_ns = t;
    l->data.clear();
    for (const ZGameModule *game : app_games())
        l->data.push_back(game_data_state(game, game_folder(game)));
    return true;
}

/* A size in MiB or GiB. */
std::string size_text(uint64_t bytes) {
    char text[32];
    if (bytes >= (1ull << 30))
        std::snprintf(text, sizeof(text), "%.2f GiB", static_cast<double>(bytes) / static_cast<double>(1ull << 30));
    else
        std::snprintf(text, sizeof(text), "%.1f MiB", static_cast<double>(bytes) / static_cast<double>(1ull << 20));
    return text;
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
    control.test_free_bytes = l->setup.test_free;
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
        case ConvertOutcome::NoSpace:
            outcome = "launcher.convert.no_space";
            args = {size_text(result.bytes_needed), size_text(result.bytes_free)};
            break;
        }
        if (!ok && result.outcome != ConvertOutcome::Stopped && result.outcome != ConvertOutcome::RenderStopped)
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
    if (!path)
        return;
    std::lock_guard<std::mutex> lock(field->mutex);
    field->pending_path = path;
    field->pending_ready = true;
}

void saves_refresh(SavesScreen &screen, const ZGameModule *game, const std::string &program) {
    screen.loaded = true;
    screen.program = program;
    screen.slots.clear();
    screen.autosave = {};
    const ZsvTransfer *t = game->save_transfer;
    ZsvStore *store = t->store_open(program.empty() ? nullptr : program.c_str());
    if (!store) {
        screen.message = ui_text("launcher.saves.no_folder");
        screen.message_ok = false;
        return;
    }
    for (int slot = t->slot_first; slot < t->slot_first + t->slot_count; slot++) {
        ZsvSlotInfo info = {};
        if (zsv_slot_info(store, slot, &info) == Z_OK && info.state != ZSV_SLOT_ABSENT)
            screen.slots.emplace_back(slot, info);
    }
    zsv_slot_info(store, ZSV_SLOT_AUTOSAVE, &screen.autosave);
    zsv_store_close(store);
}

void saves_import(SavesScreen &screen, const ZGameModule *game, const std::string &source) {
    const ZsvTransfer *t = game->save_transfer;
    ZsvStore *store = t->store_open(screen.program.empty() ? nullptr : screen.program.c_str());
    screen.message_ok = false;
    if (!store) {
        screen.message = ui_text("launcher.saves.no_folder");
        return;
    }
    std::unique_ptr<ZsvTransferReport> report(new ZsvTransferReport());
    int result = zsv_transfer_import(t, store, source.c_str(), screen.overwrite ? 1 : 0, report.get());
    zsv_store_close(store);
    if (result != Z_OK) {
        screen.message = ui_format("launcher.saves.import_unreadable", {report->message});
    } else {
        int busy = 0, damaged = 0;
        for (int i = 0; i < report->entry_count; i++) {
            busy += report->entries[i].result == Z_ERROR_BUSY;
            damaged += report->entries[i].result != Z_OK && report->entries[i].result != Z_ERROR_BUSY;
        }
        if (report->entry_count == 0) {
            screen.message = ui_text("launcher.saves.import_none");
        } else {
            screen.message = ui_format("launcher.saves.imported",
                                       {std::to_string(report->imported), std::to_string(report->entry_count)});
            if (busy)
                screen.message += std::string(" ") + ui_format("launcher.saves.import_busy", {std::to_string(busy)});
            if (damaged)
                screen.message += std::string(" ") + ui_format("launcher.saves.import_damaged", {std::to_string(damaged)});
            screen.message_ok = busy == 0 && damaged == 0;
        }
        if (report->checksum < 0)
            screen.message += std::string(" ") + ui_text("launcher.saves.checksum_mismatch");
    }
    screen.loaded = false;
}

void saves_export(SavesScreen &screen, const ZGameModule *game, const std::string &export_path, int export_slot,
                  int export_format) {
    const ZsvTransfer *t = game->save_transfer;
    ZsvStore *store = t->store_open(screen.program.empty() ? nullptr : screen.program.c_str());
    screen.message_ok = false;
    if (!store) {
        screen.message = ui_text("launcher.saves.no_folder");
        return;
    }
    std::string target = export_path;
    /* The kind of file from its name, else from the kind chosen in the dialog, else a .psu file. */
    std::string lower = target;
    for (char &c : lower)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    auto ends = [&](const char *tail) {
        const size_t n = std::strlen(tail);
        return lower.size() >= n && lower.compare(lower.size() - n, n, tail) == 0;
    };
    const bool image_name = ends(".mcd") || ends(".mc2") || ends(".bin");
    const int format = ends(".psu") ? ZSV_TRANSFER_PSU
                       : image_name || export_format == 1 ? ZSV_TRANSFER_IMAGE
                                                          : ZSV_TRANSFER_PSU;
    /* A name without the kind's extension gets it, except a card image's own name of another kind. */
    if (format == ZSV_TRANSFER_PSU && !ends(".psu"))
        target += ".psu";
    const int result = zsv_transfer_export(t, store, export_slot, target.c_str(), format,
                                           app_pack_path(game).c_str());
    zsv_store_close(store);
    screen.message_ok = result == Z_OK;
    screen.message = result == Z_OK                ? ui_format("launcher.saves.exported", {target})
                     : result == Z_ERROR_NOT_FOUND ? ui_text("launcher.saves.no_icons")
                     : result == Z_ERROR_RANGE     ? ui_text("launcher.saves.card_full")
                     : result == Z_ERROR_FORMAT    ? ui_text("launcher.saves.not_a_card")
                     : result == Z_ERROR_CORRUPT   ? ui_text("launcher.saves.damaged")
                                                   : ui_text("launcher.saves.not_written");
}

void saves_import_chosen(void *user, const char *path) {
    SavesScreen *screen = static_cast<SavesScreen *>(user);
    if (!path)
        return;
    std::lock_guard<std::mutex> lock(screen->mutex);
    screen->pending_import = path;
}

void saves_export_chosen(void *user, const char *path, int filter) {
    SavesScreen *screen = static_cast<SavesScreen *>(user);
    std::lock_guard<std::mutex> lock(screen->mutex);
    if (path) {
        screen->pending_export = path;
        screen->pending_export_format = filter;
    } else {
        screen->pending_export_slot = -1;
    }
}

/* The date and time of a save, as the list shows it. */
std::string save_time(uint64_t write_time) {
    /* In the computer's own time zone: the card's times run in the console's Japan time. */
    const std::time_t seconds = static_cast<std::time_t>(write_time);
    std::tm local = {};
#ifdef _WIN32
    localtime_s(&local, &seconds);
#else
    localtime_r(&seconds, &local);
#endif
    char when[32];
    std::strftime(when, sizeof(when), "%Y-%m-%d %H:%M", &local);
    return when;
}

/* What a slot holds, as one line: when it was written, or why it is not read. */
std::string save_state(const ZsvSlotInfo &info) {
    switch (info.state) {
    case ZSV_SLOT_ABSENT: return ui_text("launcher.saves.state_empty");
    case ZSV_SLOT_CORRUPT: return ui_text("launcher.saves.state_damaged");
    case ZSV_SLOT_OTHER_DATA_SET: return ui_text("launcher.saves.state_other");
    default:
        return ui_format(info.from_backup ? "launcher.saves.written_backup" : "launcher.saves.written",
                         {save_time(info.write_time)});
    }
}

/* A slot by the number the game's save screen shows for it. */
std::string slot_name(const ZsvTransfer *t, int slot) {
    return ui_format("launcher.saves.slot_name", {std::to_string(slot - t->slot_first + 1)});
}

void draw_saves(Launcher *l, SavesScreen &screen, const ZGameModule *game, const std::string &program) {
    const ZsvTransfer *t = game->save_transfer;
    if (!screen.loaded || screen.program != program)
        saves_refresh(screen, game, program);
    /* A file the system's dialog chose last frame. */
    std::string import_path, export_path;
    int pending_slot = -1, pending_format = 0;
    {
        std::lock_guard<std::mutex> lock(screen.mutex);
        if (!screen.pending_import.empty()) {
            import_path = std::move(screen.pending_import);
            screen.pending_import.clear();
        }
        if (!screen.pending_export.empty() && screen.pending_export_slot >= 0) {
            export_path = std::move(screen.pending_export);
            pending_slot = screen.pending_export_slot;
            pending_format = screen.pending_export_format;
            screen.pending_export.clear();
            screen.pending_export_slot = -1;
        }
    }
    if (!import_path.empty()) {
        saves_import(screen, game, import_path);
        saves_refresh(screen, game, program);
    }
    if (!export_path.empty() && pending_slot >= 0)
        saves_export(screen, game, export_path, pending_slot, pending_format);

    /* Import first: the one thing a player who comes from the console wants here. */
    ui_muted(ui_text("launcher.saves.import_help"));
    ImGui::Dummy(ImVec2(0.0f, kUiSpaceSmall));
    if (ui_primary_button(ui_label("launcher.saves.import_file", "import_file").c_str()))
        zp_open_file_dialog(l->window, ui_text("launcher.saves.source_dialog"), saves_import_chosen, &screen);
    ImGui::SameLine(0.0f, kUiSpace);
    if (ImGui::Button(ui_label("launcher.saves.import_folder", "import_folder").c_str()))
        zp_open_folder_dialog(l->window, ui_text("launcher.saves.source_dialog"), saves_import_chosen, &screen);
    ImGui::Checkbox(ui_label("launcher.saves.replace", "replace").c_str(), &screen.overwrite);
    if (!screen.message.empty()) {
        ImGui::Dummy(ImVec2(0.0f, kUiSpaceSmall));
        ui_colored(screen.message_ok ? ui_color_ok() : ui_color_warning(), screen.message.c_str());
    }

    /* The saves: the automatic one first, as the game's screens show it, then each slot that holds
     * something, with its export at the end of the row. */
    ui_heading(ui_text("launcher.saves.list_title"));
    const float width = std::min(ImGui::GetContentRegionAvail().x, ImGui::GetFontSize() * 46.0f);
    if (ImGui::BeginTable("##saves", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit,
                          ImVec2(width, 0.0f))) {
        ImGui::TableSetupColumn("##slot", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 9.0f);
        ImGui::TableSetupColumn("##state", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("##export", ImGuiTableColumnFlags_WidthFixed,
                                ui_button_width(ui_text("launcher.saves.export_row")));
        auto row = [&](const std::string &name, const std::string &state, bool muted, int export_slot) {
            ImGui::TableNextRow(0, ImGui::GetFrameHeight() + ImGui::GetStyle().CellPadding.y * 2.0f);
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(name.c_str());
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            if (muted)
                ImGui::TextDisabled("%s", state.c_str());
            else
                ImGui::TextUnformatted(state.c_str());
            ImGui::TableNextColumn();
            if (export_slot >= 0) {
                ImGui::PushID(export_slot);
                if (ImGui::Button(ui_text("launcher.saves.export_row"))) {
                    const char *const names[2] = {ui_text("launcher.saves.filter_psu"),
                                                         ui_text("launcher.saves.filter_card")};
                    static const char *const extensions[2] = {"psu", "mcd;mc2;bin"};
                    char folder[33];
                    zsv_transfer_folder_name(t, export_slot, folder);
                    {
                        std::lock_guard<std::mutex> lock(screen.mutex);
                        screen.pending_export_slot = export_slot;
                        screen.pending_export.clear();
                    }
                    zp_save_file_dialog(l->window, ui_text("launcher.saves.export_dialog"),
                                        (std::string(folder) + ".psu").c_str(), names, extensions, 2,
                                        saves_export_chosen, &screen);
                }
                ImGui::PopID();
            }
        };
        row(ui_text("launcher.saves.autosave_name"),
            screen.autosave.state == ZSV_SLOT_ABSENT ? ui_text("launcher.saves.state_none")
                                                     : save_state(screen.autosave),
            screen.autosave.state != ZSV_SLOT_VALID, -1);
        for (const auto &[slot, info] : screen.slots)
            row(slot_name(t, slot), save_state(info), info.state != ZSV_SLOT_VALID,
                info.state == ZSV_SLOT_VALID ? slot : -1);
        ImGui::EndTable();
    }
    if (screen.slots.empty())
        ui_muted(ui_text("launcher.saves.none"));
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
    texture_dump_register_option(screen.registry);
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
    /* The launcher lists the categories in its bar. */
    screen.view.outside_list = true;
    for (const ZGameModule *game : app_games())
        settings_set_game_label(game->id, game->label);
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
    ui_page_title(ui_text("launcher.about"));
    ImGui::TextUnformatted(ui_format("launcher.about_version", {ZOHAR_VERSION}).c_str());
    ImGui::Dummy(ImVec2(0.0f, kUiSpaceSmall));
    ui_muted(ui_text("launcher.about_text"));
    ui_heading(ui_text("launcher.about_components"));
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
            ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
            ImGui::TextWrapped("%s", c.version);
            ImGui::TableNextColumn();
            ImGui::TextWrapped("licenses/%s/: %s", c.folder, c.files);
            ImGui::PopStyleColor();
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
    /* A category by its id or by a namespace's word (video, files, debug, speed, saves, game.ID). A word
     * that also names a page (saves, mods) names the category only beside the word settings. */
    const bool settings_word = open_word(l->args.launcher_open, "settings", nullptr);
    for (const char *word : {"display", "graphics", "audio", "game", "ui", "advanced", "video", "files", "debug",
                             "speed", "saves", "mods"}) {
        /* game=ID chooses the tab of the Mods page, and is not the word game. */
        const bool page_word = !std::strcmp(word, "saves") || !std::strcmp(word, "mods");
        std::string value;
        if ((settings_word || !page_word) && open_word(l->args.launcher_open, word, &value) && value.empty())
            open += std::string(word) + ",";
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
                l->mods.select = l->saves_select = l->saves_test_game = static_cast<int>(i);
        }
    }
    if (open_word(l->args.launcher_open, "add", &l->mods.test_add) ||
        open_word(l->args.launcher_open, "remove", &l->mods.test_remove)) {
        l->mods.dialog.game = l->mods.select >= 0 ? static_cast<size_t>(l->mods.select) : 0;
        l->mods.test_yes = open_word(l->args.launcher_open, "yes", nullptr);
    }
    std::string mouse;
    if (open_word(l->args.launcher_open, "mouse", &mouse))
        std::sscanf(mouse.c_str(), "%fx%f", &l->test_mouse_x, &l->test_mouse_y);
    if (open_word(l->args.launcher_open, "click", &mouse))
        l->test_click = std::sscanf(mouse.c_str(), "%fx%f", &l->test_mouse_x, &l->test_mouse_y) == 2;
    std::string room;
    if (open_word(l->args.launcher_open, "free", &room))
        l->setup.test_free = std::atoll(room.c_str());
    std::string setup_game;
    if (open_word(l->args.launcher_open, "setup", &setup_game)) {
        for (size_t i = 0; i < app_games().size(); i++) {
            if (setup_game == app_games()[i]->id) {
                l->setup.open = true;
                l->setup.game = l->setup.pick.game = i;
            }
        }
        if (open_word(l->args.launcher_open, "data", nullptr))
            l->setup.view = SETUP_VIEW_DATA;
        l->setup.pick.ready = l->setup.pick.open = open_word(l->args.launcher_open, "disc", &l->setup.pick.path);
    }
    open_word(l->args.launcher_open, "import", &l->saves_test_import);
    open_word(l->args.launcher_open, "export", &l->saves_test_export);
    if (!open.empty() || open_word(l->args.launcher_open, "settings", nullptr))
        l->page = PAGE_SETTINGS;
    else if (open_word(l->args.launcher_open, "mods", nullptr))
        l->page = PAGE_MODS;
    else if (open_word(l->args.launcher_open, "saves", nullptr))
        l->page = PAGE_SAVES;
    else if (open_word(l->args.launcher_open, "about", nullptr))
        l->page = PAGE_ABOUT;
    else if (!open_word(l->args.launcher_open, "play", nullptr))
        return;
    /* A page named opens that page rather than the main screen. */
    l->on_home = false;
}

void start_conversion(Launcher *l, const ZGameModule *game, std::string disc) {
    Conversion &c = l->conversion;
    if (c.thread.joinable())
        c.thread.join();
    c.checking = false;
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

/* Reads every pack of the game's data back on the conversion's thread, as a conversion does with the
 * packs it wrote. */
void start_data_check(Launcher *l, const ZGameModule *game) {
    Conversion &c = l->conversion;
    if (c.thread.joinable())
        c.thread.join();
    c.checking = true;
    c.cancel.store(false);
    c.bytes_done.store(0);
    c.bytes_total.store(0);
    {
        std::lock_guard<std::mutex> lock(c.mutex);
        c.stage = "verify";
        c.game = game;
        c.disc = -1;
        c.message.clear();
        c.message_args.clear();
        c.detail.clear();
    }
    c.running.store(true);
    c.thread = std::thread([l, game]() {
        zp_thread_set_name("data check");
        Conversion &c = l->conversion;
        /* One bar for all the packs, each as long as its file. */
        std::vector<std::pair<std::string, uint64_t>> packs;
        uint64_t total = 0, before = 0;
        for (const std::string &name : game_pack_names(game)) {
            std::error_code ec;
            const std::string path = game_folder(game) + "/" + name;
            const uintmax_t size = std::filesystem::file_size(path, ec);
            if (!ec) {
                packs.emplace_back(path, static_cast<uint64_t>(size));
                total += static_cast<uint64_t>(size);
            }
        }
        c.bytes_total.store(total);
        int result = packs.empty() ? Z_ERROR_NOT_FOUND : Z_OK;
        std::string error;
        for (size_t i = 0; i < packs.size() && result == Z_OK; i++) {
            const uint64_t size = packs[i].second;
            ConvertControl control;
            control.stop_requested = [&c]() { return c.cancel.load(); };
            control.progress = [&c, before, size](const ZGameConvertProgress &p) {
                const double part =
                    p.bytes_total ? static_cast<double>(p.bytes_done) / static_cast<double>(p.bytes_total) : 1.0;
                c.bytes_done.store(before + static_cast<uint64_t>(part * static_cast<double>(size)));
            };
            result = verify_pack(packs[i].first, control, error);
            before += size;
        }
        std::lock_guard<std::mutex> lock(c.mutex);
        c.succeeded = result == Z_OK;
        if (result != Z_ERROR_BUSY) {
            c.message = result == Z_OK ? "launcher.setup.data_good" : "launcher.setup.data_bad";
            c.detail = error;
        }
        c.running.store(false);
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
    c.checking = false;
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
        ZmodLayerJob job = {};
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

/* The disc's path with its label, its file dialog and the button that converts it. For a game of
 * several discs the one field takes any of them: the disc says which one it is. */
void draw_disc_row(Launcher *l, const ZGameModule *game, DiscField &field, bool ready) {
    {
        std::lock_guard<std::mutex> lock(field.mutex);
        if (field.pending_ready) {
            std::snprintf(field.path, sizeof(field.path), "%s", field.pending_path.c_str());
            field.pending_path.clear();
            field.pending_ready = false;
        }
    }
    const ImGuiStyle &style = ImGui::GetStyle();
    const char *convert = ready ? "launcher.convert_again" : "launcher.convert";
    const bool several = game->disc_count > 1;
    ui_wrapped(ui_text(several ? "launcher.discs_label" : "launcher.disc_label"));
    const float buttons =
        ui_button_width(ui_text("launcher.browse")) + ui_button_width(ui_text(convert)) + style.ItemSpacing.x * 2.0f;
    ImGui::SetNextItemWidth(std::min(ImGui::GetContentRegionAvail().x, ImGui::GetFontSize() * 52.0f) - buttons);
    ImGui::InputTextWithHint("##disc", ui_text(several ? "launcher.discs_hint" : "launcher.disc_hint"), field.path,
                             sizeof(field.path));
    if (several)
        ImGui::SetItemTooltip("%s", ui_text("launcher.discs_help"));
    ImGui::SameLine();
    ImGui::BeginDisabled(l->conversion.running.load());
    if (ImGui::Button(ui_label("launcher.browse", "browse").c_str()))
        zp_open_file_dialog(l->window, ui_text("launcher.disc_dialog"), file_chosen, &field);
    ImGui::SameLine();
    ImGui::BeginDisabled(field.path[0] == '\0');
    /* Converting is the page's action while the game has no data; converting again is not. */
    const bool pressed = ready ? ImGui::Button(ui_label(convert, "convert").c_str())
                               : ui_primary_button(ui_label(convert, "convert").c_str());
    if (pressed)
        start_conversion(l, game, field.path);
    ImGui::EndDisabled();
    ImGui::EndDisabled();
}

/* The discs of a game of several discs, each with its product code and whether it is converted. */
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
        ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, width + kUiSpace);
    for (int disc = 0; disc < game->disc_count; disc++) {
        bool present = disc < static_cast<int>(state.discs.size()) && state.discs[static_cast<size_t>(disc)];
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(disc_name(disc).c_str());
        ImGui::TableNextColumn();
        ImGui::TextDisabled("%s", game->discs[disc].product_code);
        ImGui::TableNextColumn();
        if (present)
            ImGui::TextColored(ui_color_ok(), "%s", ui_text("launcher.disc_converted"));
        else
            ImGui::TextColored(ui_color_warning(), "%s", ui_text("launcher.disc_missing"));
    }
    ImGui::EndTable();
}

/* The page of the games: for each one its name, Play when its data is there, and otherwise the
 * disc to convert, the progress of a conversion and how the last one went. A game of several discs
 * lists its discs while one is missing; they are converted one by one. */
void draw_play(Launcher *l) {
    Conversion &c = l->conversion;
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
    bool succeeded = false;
    {
        std::lock_guard<std::mutex> lock(c.mutex);
        converting = c.game;
        converting_disc = c.disc;
        stage = c.stage;
        if (!c.message.empty())
            message = message_text(c.message, c.message_args);
        detail = c.detail;
        succeeded = c.succeeded;
    }
    read_data_state(l, false);
    const ImVec2 kPlaySize(ImGui::GetFontSize() * 13.0f, ImGui::GetFontSize() * 3.0f);
    for (size_t index = 0; index < games.size(); index++) {
        const ZGameModule *game = games[index];
        const GameDataState &state = l->data[index];
        ImGui::PushID(game->id);
        if (index > 0)
            ImGui::Dummy(ImVec2(0.0f, kUiSpaceSection));
        ui_page_title(game->label);
        /* The conversion is followed in the section of its game, or in the first one while the disc
         * has not said which game it belongs to. */
        if (running && (converting == game || (!converting && index == 0))) {
            uint64_t done = c.bytes_done.load(), total = c.bytes_total.load();
            const char *stage_text = stage == "verify"   ? "launcher.convert.verifying"
                                     : stage == "render" ? "launcher.convert.rendering"
                                     : stage == "mods"   ? "launcher.mods.building"
                                                         : "launcher.convert.reading";
            ui_wrapped(ui_text(stage_text));
            if (game->disc_count > 1 && converting_disc >= 0)
                ImGui::TextDisabled("%s", disc_name(converting_disc).c_str());
            ImGui::ProgressBar(total ? static_cast<float>(static_cast<double>(done) / static_cast<double>(total))
                                     : 0.0f,
                               ImVec2(std::min(ImGui::GetContentRegionAvail().x, ImGui::GetFontSize() * 40.0f), 0.0f));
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
                ui_colored(ui_color_warning(),
                           ui_format(refused ? "launcher.unsupported_program" : "launcher.unsupported_forced",
                                     {state.identity.program, game->discs[0].product_code})
                               .c_str());
            if (!refused) {
                ImGui::BeginDisabled(l->session != nullptr);
                if (ui_primary_button(ui_label("launcher.play", "play").c_str(), kPlaySize)) {
                    l->play_requested = true;
                    l->play_game = game;
                }
                ImGui::EndDisabled();
            }
            /* A known release needs no line; untested data name their disc and say so. */
            if (state.identified && state.identity.variant[0] == '\0') {
                std::string label = std::string(state.identity.program) + " (" + ui_text("launcher.data_untested") + ")";
                ui_muted(ui_format("launcher.data_summary", {label, std::to_string(state.entries)}).c_str());
            } else if (!state.identified) {
                ui_muted(ui_format("launcher.data_ready", {std::to_string(state.entries)}).c_str());
            }
        } else if (state.main && state.any_disc()) {
            /* The data read from the disc is there and only the render pack is missing or old. */
            ui_wrapped(ui_text(state.render ? "launcher.render_pack_old" : "launcher.no_render_pack"));
            ImGui::Dummy(ImVec2(0.0f, kUiSpaceSmall));
            ImGui::BeginDisabled(running);
            if (ui_primary_button(ui_label("launcher.build_render_pack", "render").c_str(), ImVec2(0.0f, kPlaySize.y)))
                start_conversion(l, game, std::string());
            ImGui::EndDisabled();
        } else if (several) {
            std::string ids;
            for (int disc = 0; disc < game->disc_count; disc++)
                ids += std::string(disc ? ", " : "") + game->discs[disc].product_code;
            ui_wrapped(ui_format("launcher.no_data_discs", {ids}).c_str());
        } else {
            ui_wrapped(ui_format("launcher.no_data", {game->discs[0].product_code}).c_str());
        }
        /* The discs while one is missing: the game plays without a missing disc until the story
         * reaches it, and then waits at the screen that asks for that disc. */
        if (several && !state.every_disc()) {
            ImGui::Dummy(ImVec2(0.0f, kUiSpaceSmall));
            draw_disc_list(game, state);
            if (state.any_disc()) {
                std::string missing;
                for (int disc = 0; disc < game->disc_count; disc++) {
                    if (!state.discs[static_cast<size_t>(disc)])
                        missing += (missing.empty() ? "" : ", ") + disc_name(disc);
                }
                ui_muted(ui_format("launcher.disc_missing_play", {missing}).c_str());
            }
        }
        if (!message.empty() && converting == game) {
            std::string text = message;
            if (!detail.empty())
                text += " " + detail;
            ImGui::Dummy(ImVec2(0.0f, kUiSpaceSmall));
            ui_colored(succeeded ? ui_color_ok() : ui_color_warning(), text.c_str());
        }
        ImGui::Dummy(ImVec2(0.0f, kUiSpaceSmall));
        /* With every disc's data in place a disc is asked for only to convert it again, behind a fold. */
        DiscField &field = *l->disc_fields[index];
        if (!ready || (several && !state.every_disc())) {
            draw_disc_row(l, game, field, false);
        } else {
            ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
            const bool open = ui_fold(ui_label("launcher.data", "data").c_str());
            ImGui::PopStyleColor();
            if (open) {
                draw_disc_row(l, game, field, true);
                ImGui::TreePop();
            }
        }
        ImGui::PopID();
    }
}

/* The saves of the first game, once its data is there. */
void draw_saves_page(Launcher *l) {
    read_data_state(l, false);
    ui_page_title(ui_text("launcher.saves"));
    while (l->saves.size() < app_games().size())
        l->saves.push_back(std::make_unique<SavesScreen>());
    if (!ImGui::BeginTabBar("##saves_games"))
        return;
    for (size_t index = 0; index < app_games().size(); index++) {
        const ZGameModule *game = app_games()[index];
        if (!game->save_transfer)
            continue;
        const bool chosen = l->saves_select == static_cast<int>(index);
        const std::string label = std::string(game->label) + "###saves." + game->id;
        if (!ImGui::BeginTabItem(label.c_str(), nullptr, chosen ? ImGuiTabItemFlags_SetSelected : 0))
            continue;
        SavesScreen &screen = *l->saves[index];
        const bool tested = l->saves_test_game == static_cast<int>(index);
        if (tested && !l->saves_test_import.empty()) {
            std::lock_guard<std::mutex> lock(screen.mutex);
            screen.pending_import = l->saves_test_import;
            l->saves_test_import.clear();
        }
        if (tested && !l->saves_test_export.empty()) {
            const size_t colon = l->saves_test_export.find(':');
            if (colon != std::string::npos) {
                std::lock_guard<std::mutex> lock(screen.mutex);
                screen.pending_export_slot = std::atoi(l->saves_test_export.substr(0, colon).c_str());
                screen.pending_export = l->saves_test_export.substr(colon + 1);
            }
            l->saves_test_export.clear();
        }
        ImGui::Dummy(ImVec2(0.0f, kUiSpaceSmall));
        /* The saves of the program of the converted data. */
        const GameDataState &state = l->data[index];
        if (!l->conversion.running.load() && state.can_start())
            draw_saves(l, screen, game, state.identified ? state.identity.program : "");
        else
            ui_muted(ui_text("launcher.saves.need_data"));
        ImGui::EndTabItem();
    }
    ImGui::EndTabBar();
    l->saves_select = -1;
}

/* The words of one mod of the list: its name with its version and author, its description, and its
 * id, greyed when it cannot be used. A mod without a name or an id is named by its folder. */
void draw_mod_text(const ZmodInfo &mod, bool usable) {
    const ZmodManifest &m = mod.manifest;
    ImGui::BeginDisabled(!usable);
    const std::string folder = std::filesystem::path(mod.path).filename().string();
    ImGui::TextUnformatted(m.name[0] ? m.name : (m.id[0] ? m.id : folder.c_str()));
    if (m.version[0]) {
        ImGui::SameLine(0.0f, kUiSpace);
        ImGui::TextDisabled("%s", ui_format("launcher.mods.version", {m.version}).c_str());
    }
    if (m.author[0]) {
        ImGui::SameLine(0.0f, kUiSpace);
        ImGui::TextDisabled("%s", ui_format("launcher.mods.by", {m.author}).c_str());
    }
    if (m.description[0]) {
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextUnformatted(m.description);
        ImGui::PopTextWrapPos();
    }
    if (m.id[0])
        ImGui::TextDisabled("%s", ui_format("launcher.mods.id", {m.id}).c_str());
    ImGui::EndDisabled();
}

/* The Remove button at a row's end; returns whether it was pressed. */
bool draw_mod_remove(bool can_remove) {
    ImGui::BeginDisabled(!can_remove);
    const bool remove = ui_small_button(ui_label("launcher.mods.remove", "mod_remove").c_str());
    ImGui::EndDisabled();
    ImGui::SetItemTooltip("%s", ui_text("launcher.mods.remove_help"));
    return remove;
}

/* A table of mod rows: the order and its arrows, the switch, the words, the Remove button. */
bool begin_mod_table(const char *id, bool ordered) {
    ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(6.0f, 7.0f));
    const bool open = ImGui::BeginTable(id, 4, ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingFixedFit);
    ImGui::PopStyleVar();
    if (!open)
        return false;
    const float arrows =
        ordered ? ImGui::CalcTextSize("00.").x + ImGui::GetFrameHeight() * 2.0f + kUiSpace * 2.0f : 0.0f;
    ImGui::TableSetupColumn("##order", ImGuiTableColumnFlags_WidthFixed, arrows);
    ImGui::TableSetupColumn("##on", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFrameHeight());
    ImGui::TableSetupColumn("##text", ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableSetupColumn("##remove", ImGuiTableColumnFlags_WidthFixed,
                            ui_button_width(ui_text("launcher.mods.remove")));
    return true;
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
        screen.failed = true;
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
        screen.failed = true;
        zlog_write(l->log, ZLOG_ERROR, "mods: adding %s failed: %s", m.id, job.error.c_str());
    }
    screen.games[index]->scanned = false;
    if (LauncherMods *shown = l->home ? home_mods(l->home) : nullptr) {
        launcher_mods_reload(shown, job.result == MODS_COPY_OK ? m.id : "");
        if (job.result == MODS_COPY_OK)
            launcher_mods_changed(shown);
    }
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
        screen.failed = true;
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
    if (LauncherMods *shown = l->home ? home_mods(l->home) : nullptr) {
        launcher_mods_reload(shown, "");
        launcher_mods_changed(shown);
    }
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

/* Reads a game's folder and works out the conflicts of its enabled mods, where either is out of date. */
void mods_look(Launcher *l, size_t index, const std::vector<std::string> &ids, bool conflicts) {
    const ZGameModule *game = app_games()[index];
    ModsGame &g = *l->mods.games[index];
    if (!g.scanned) {
        g.found.scan(game);
        g.scanned = true;
        g.conflicts_stale = true;
    }
    const std::string enabled = mods_join_ids(ids);
    if (conflicts && (g.conflicts_stale || g.conflicts_for != enabled)) {
        const std::string pack = l->args.pack.empty() ? app_pack_path(game) : l->args.pack;
        g.conflicts = mods_conflict_rows(game, pack, g.found, ids);
        g.conflicts_for = enabled;
        g.conflicts_stale = false;
    }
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
    std::vector<std::string> ids = mods_split_ids(zcfg_get_string(option));
    mods_look(l, index, ids, true);

    /* The actions first: adding a mod from a folder or a pack with the system's chooser, which copies it
     * into the mods folder; then the folder itself, to open or read again. */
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
        ui_wrapped(ui_format("launcher.mods.add.copying", {mods_manifest_name(screen.job->plan.manifest),
                                                           size_text(done), size_text(total)})
                       .c_str());
        ImGui::ProgressBar(
            total ? static_cast<float>(static_cast<double>(done) / static_cast<double>(total)) : 0.0f,
            ImVec2(std::min(ImGui::GetContentRegionAvail().x * 0.6f, ImGui::GetFontSize() * 30.0f), 0.0f));
        ImGui::SameLine();
        if (ImGui::Button(ui_label("launcher.mods.add.cancel", "add_cancel").c_str()))
            screen.job->stop();
    }
    if (!screen.message.empty())
        ui_wrapped(screen.message.c_str());
    ImGui::Dummy(ImVec2(0.0f, kUiSpaceSmall));
    ui_muted(ui_text("launcher.mods.restart_note"));
    ui_muted(ui_format("launcher.mods.folder", {folder}).c_str());
    if (ui_small_button(ui_label("launcher.mods.open_folder", "open_folder").c_str())) {
        std::error_code ec;
        std::filesystem::create_directories(folder, ec);
        screen.message = zp_open_folder(folder.c_str()) ? std::string() : ui_text("launcher.mods.open_failed");
    }
    ImGui::SetItemTooltip("%s", ui_text("launcher.mods.open_folder_help"));
    ImGui::SameLine();
    if (ui_small_button(ui_label("launcher.mods.rescan", "rescan").c_str()))
        g.scanned = false;

    /* A change made by a button is applied after the lists are drawn. */
    bool changed = false;
    std::vector<std::string> next = ids;

    ui_heading(ui_format("launcher.mods.active_title", {std::to_string(ids.size())}).c_str());
    ui_muted(ui_text(ids.empty() ? "launcher.mods.none_active" : "launcher.mods.active_help"));
    if (!ids.empty() && begin_mod_table("##enabled", true)) {
        for (size_t i = 0; i < ids.size(); i++) {
            const ZmodInfo *mod = g.found.find(ids[i]);
            const bool usable = mod && mod->valid;
            ImGui::PushID(static_cast<int>(i));
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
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
            ImGui::TableNextColumn();
            /* A mod that cannot be used stays in the list until it is switched off. */
            bool on = true;
            if (ImGui::Checkbox("##on", &on))
                changed |= mods_set_enabled(next, ids[i], false);
            ImGui::SetItemTooltip("%s", ui_text("launcher.mods.disable"));
            ImGui::TableNextColumn();
            if (mod) {
                draw_mod_text(*mod, usable);
                if (!usable)
                    ui_colored(ui_color_warning(), ui_format("launcher.mods.error", {mod->error}).c_str());
            } else {
                ui_colored(ui_color_warning(), ui_format("launcher.mods.missing", {ids[i]}).c_str());
            }
            ImGui::TableNextColumn();
            if (mod && draw_mod_remove(!busy))
                mods_ask_remove(screen, index, *mod);
            ImGui::PopID();
        }
        ImGui::EndTable();
    }

    /* The conflicts of the enabled set, one line each, under a heading that counts them. */
    if (g.conflicts.empty()) {
        if (ids.size() > 1)
            ui_muted(ui_text("launcher.mods.conflicts_none"));
    } else {
        ImGui::Dummy(ImVec2(0.0f, kUiSpaceSmall));
        const std::string title =
            ui_format("launcher.mods.conflicts_title", {std::to_string(g.conflicts.size())}) + "###conflicts";
        ImGui::PushStyleColor(ImGuiCol_Text, ui_color_warning());
        const bool open = ui_fold(title.c_str());
        ImGui::PopStyleColor();
        if (open) {
            ui_muted(ui_text("launcher.mods.conflicts_help"));
            for (const ModsConflictRow &c : g.conflicts) {
                ImGui::Bullet();
                ui_wrapped(mods_conflict_text(c).c_str());
            }
            ImGui::TreePop();
        }
    }

    /* The mods that are not enabled: the sound ones to enable, the others greyed with the reason. */
    int others = 0;
    for (int i = 0; i < zmod_list_count(g.found.list); i++) {
        const ZmodInfo *mod = zmod_list_at(g.found.list, i);
        others += !(std::find(ids.begin(), ids.end(), mod->manifest.id) != ids.end() && mod == g.found.find(mod->manifest.id));
    }
    ui_heading(ui_format("launcher.mods.available_title", {std::to_string(others)}).c_str());
    if (zmod_list_count(g.found.list) == 0)
        ui_muted(ui_text("launcher.mods.none"));
    if (others > 0 && begin_mod_table("##others", false)) {
        for (int i = 0; i < zmod_list_count(g.found.list); i++) {
            const ZmodInfo *mod = zmod_list_at(g.found.list, i);
            if (std::find(ids.begin(), ids.end(), mod->manifest.id) != ids.end() &&
                mod == g.found.find(mod->manifest.id))
                continue;
            ImGui::PushID(i);
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TableNextColumn();
            ImGui::BeginDisabled(!mod->valid);
            bool on = false;
            if (ImGui::Checkbox("##on", &on) && on)
                changed |= mods_set_enabled(next, mod->manifest.id, true);
            ImGui::EndDisabled();
            ImGui::TableNextColumn();
            draw_mod_text(*mod, mod->valid);
            if (!mod->valid) {
                if (g.found.other_game[static_cast<size_t>(i)]) {
                    const ZGameModule *made_for = app_find_game(mod->manifest.game);
                    ui_colored(ui_color_warning(),
                               ui_format("launcher.mods.other_game", {made_for ? made_for->label : mod->manifest.game})
                                   .c_str());
                } else {
                    ui_colored(ui_color_warning(), ui_format("launcher.mods.error", {mod->error}).c_str());
                }
            }
            ImGui::TableNextColumn();
            if (draw_mod_remove(!busy))
                mods_ask_remove(screen, index, *mod);
            ImGui::PopID();
        }
        ImGui::EndTable();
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
    ui_page_title(ui_text("launcher.mods"));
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

void go_home(Launcher *l) {
    l->on_home = true;
    home_reset_focus(l->home);
}

/* The mods for the Mods screen, with the setting files.mods.GAME behind it. */
ModsSource mods_source(Launcher *l) {
    const auto option = [l](int game) {
        return mods_active_option(l->settings.registry, app_games()[static_cast<size_t>(game)]->id);
    };
    const auto enabled = [option](int game) { return mods_split_ids(zcfg_get_string(option(game))); };
    ModsSource source;
    for (const ZGameModule *game : app_games())
        source.games.push_back(game->label);
    source.scan = [l]() {
        while (l->mods.games.size() < app_games().size())
            l->mods.games.push_back(std::make_unique<ModsGame>());
        for (std::unique_ptr<ModsGame> &g : l->mods.games)
            g->scanned = false;
    };
    source.rows = [l, enabled](int game, bool settled) {
        const std::vector<std::string> ids = enabled(game);
        mods_look(l, static_cast<size_t>(game), ids, settled);
        const ModsGame &g = *l->mods.games[static_cast<size_t>(game)];
        return mods_rows_list(g.found, ids, g.conflicts, [](const char *id) -> std::string {
            const ZGameModule *made_for = app_find_game(id);
            return made_for ? made_for->label : id;
        });
    };
    source.enable = [option, enabled](int game, const std::string &id, bool on) {
        std::vector<std::string> ids = enabled(game);
        if (mods_set_enabled(ids, id, on))
            zcfg_set_string(option(game), mods_join_ids(ids).c_str());
    };
    source.move = [option, enabled](int game, int order, int step) {
        std::vector<std::string> ids = enabled(game);
        if (order < 0 || !mods_move(ids, static_cast<size_t>(order), step))
            return false;
        zcfg_set_string(option(game), mods_join_ids(ids).c_str());
        return true;
    };
    return source;
}

/* The buttons of the Mods screen's dialogs. */
enum { MODS_BUTTON_NO = 1, MODS_BUTTON_YES, MODS_BUTTON_FOLDER, MODS_BUTTON_PACK };

/* What the Mods screen asks or tells, in the main screen's dialog. Returns false for nothing. */
bool mods_dialog(Launcher *l, HomeDialog *d) {
    ModsScreen &screen = l->mods;
    const ModsAddPlan &plan = screen.plan;
    switch (screen.stage) {
    case MODS_STAGE_ASK_KIND:
        d->title = ui_text("launcher.mods.add_title");
        d->text = ui_text("launcher.mods.add_text");
        d->buttons = {{MODS_BUTTON_FOLDER, ui_text("launcher.mods.add_folder")},
                      {MODS_BUTTON_PACK, ui_text("launcher.mods.add_pack")},
                      {MODS_BUTTON_NO, ui_text("launcher.mods.add.cancel")}};
        return true;
    case MODS_STAGE_ASK_REPLACE: {
        const int order = mods_compare_versions(plan.manifest.version, plan.installed.manifest.version);
        d->title = ui_text("launcher.mods.add.replace_title");
        d->text = ui_format("launcher.mods.add.replace_text", {plan.manifest.id}) + " " +
                  ui_format("launcher.mods.add.installed",
                            {mods_manifest_name(plan.installed.manifest), plan.installed.manifest.version}) +
                  ". " + ui_format("launcher.mods.add.new", {mods_manifest_name(plan.manifest), plan.manifest.version}) +
                  ".";
        d->message = ui_text(order > 0   ? "launcher.mods.add.newer"
                             : order < 0 ? "launcher.mods.add.older"
                                         : "launcher.mods.add.same");
        d->message_good = order > 0;
        d->buttons = {{MODS_BUTTON_NO, ui_text("launcher.mods.add.cancel")},
                      {MODS_BUTTON_YES, ui_text("launcher.mods.add.replace")}};
        return true;
    }
    case MODS_STAGE_COPYING: {
        const uint64_t done = screen.job->state.done.load(), total = screen.job->state.total.load();
        d->title = ui_text("launcher.mods.add_title");
        d->text = ui_format("launcher.mods.add.copying",
                            {mods_manifest_name(screen.job->plan.manifest), size_text(done), size_text(total)});
        d->progress = total ? static_cast<float>(static_cast<double>(done) / static_cast<double>(total)) : 0.0f;
        d->buttons = {{MODS_BUTTON_NO, ui_text("launcher.mods.add.cancel")}};
        return true;
    }
    case MODS_STAGE_ASK_REMOVE:
        /* Cancel first: the focus starts on it. */
        d->title = ui_text("launcher.mods.delete_title");
        d->text = ui_format("launcher.mods.delete_text", {screen.remove_name, screen.remove_path});
        d->message = ui_text("launcher.mods.delete_note");
        d->buttons = {{MODS_BUTTON_NO, ui_text("launcher.mods.add.cancel")},
                      {MODS_BUTTON_YES, ui_text("launcher.mods.remove")}};
        return true;
    default: break;
    }
    if (!screen.failed)
        return false;
    d->title = ui_text("launcher.mods");
    d->text = screen.message;
    d->buttons = {{MODS_BUTTON_NO, ui_text("launcher.mods.ok")}};
    return true;
}

/* The answer to it. */
void mods_answer(Launcher *l, int choice) {
    ModsScreen &screen = l->mods;
    if (choice == HOME_DIALOG_NONE)
        return;
    const int asked = screen.stage;
    if (asked == MODS_STAGE_COPYING) {
        screen.job->stop(); /* mods_poll ends it */
        return;
    }
    screen.stage = MODS_STAGE_IDLE;
    screen.failed = false;
    screen.message.clear();
    if (choice == MODS_BUTTON_FOLDER || choice == MODS_BUTTON_PACK)
        mods_choose(l, screen.stage_game, choice == MODS_BUTTON_PACK);
    else if (choice == MODS_BUTTON_YES && asked == MODS_STAGE_ASK_REPLACE)
        mods_start_copy(l, screen.stage_game);
    else if (choice == MODS_BUTTON_YES && asked == MODS_STAGE_ASK_REMOVE)
        mods_do_remove(l);
}

/* What was chosen on the Mods screen. */
void mods_request(Launcher *l, LauncherMods *shown) {
    ModsScreen &screen = l->mods;
    ModsRow row;
    const ModsRequest request = launcher_mods_take_request(shown, &row);
    bool dialog_open;
    {
        std::lock_guard<std::mutex> lock(screen.dialog.mutex);
        dialog_open = screen.dialog.open;
    }
    if (request == MODS_REQUEST_NONE || dialog_open || screen.stage != MODS_STAGE_IDLE)
        return;
    const size_t index = static_cast<size_t>(launcher_mods_game(shown));
    if (request == MODS_REQUEST_ADD) {
        screen.stage = MODS_STAGE_ASK_KIND;
        screen.stage_game = index;
    } else if (request == MODS_REQUEST_REMOVE) {
        screen.stage = MODS_STAGE_ASK_REMOVE;
        screen.stage_game = index;
        screen.remove_path = row.path;
        screen.remove_id = row.id;
        screen.remove_name = row.name;
    } else {
        const std::string folder = mods_folder(app_games()[index]);
        std::error_code ec;
        std::filesystem::create_directories(folder, ec);
        screen.failed = !zp_open_folder(folder.c_str());
        screen.message = screen.failed ? ui_text("launcher.mods.open_failed") : "";
    }
}

/* An entry of the page bar: the whole row is its hit area. Returns whether it was chosen. */
bool bar_entry(const std::string &label, const char *id, bool selected, float height, float indent) {
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + indent);
    return ImGui::Selectable((label + "###" + id).c_str(), selected, 0, ImVec2(0.0f, height));
}

void draw(void *user) {
    Launcher *l = static_cast<Launcher *>(user);
    if (l->test_mouse_x >= 0.0f)
        ImGui::GetIO().AddMousePosEvent(l->test_mouse_x, l->test_mouse_y);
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
    SettingsView &view = l->settings.view;
    const std::vector<SettingsGroup> groups = settings_groups(l->settings.registry);
    /* The bar and its entries grow with the text, so that no name is cut. The categories of the
     * settings are listed under Settings while it is shown. */
    const float indent = ImGui::GetFontSize() * 1.2f;
    float bar_width = ImGui::GetFontSize() * 12.0f;
    for (int page = 0; page < PAGE_COUNT; page++)
        bar_width = std::max(bar_width, ImGui::CalcTextSize(ui_text(kTitles[page])).x + 48.0f);
    for (const SettingsGroup &g : groups)
        bar_width = std::max(bar_width, ImGui::CalcTextSize(g.title.c_str()).x + indent + 48.0f);
    /* The entries are as tall as the window lets them be, so that Quit stays in sight in a low window. */
    const int sub_entries = l->page == PAGE_SETTINGS ? static_cast<int>(groups.size()) : 0;
    const float header = ImGui::GetFontSize() * 6.0f;
    const int entries = PAGE_COUNT + 1 + (l->home ? 1 : 0);
    const float room = (ImGui::GetContentRegionAvail().y - header - 2.0f * static_cast<float>(entries + sub_entries)) /
                       (static_cast<float>(entries) + 0.8f * static_cast<float>(sub_entries));
    const float kEntryHeight =
        std::clamp(room, ImGui::GetFontSize() + 6.0f, std::max(30.0f, ImGui::GetFontSize() + 14.0f));
    const float kSubEntryHeight =
        std::clamp(room * 0.8f, ImGui::GetFontSize() + 4.0f, std::max(24.0f, ImGui::GetFontSize() + 9.0f));
    ImGui::BeginChild("##bar", ImVec2(bar_width, 0.0f), 0, ImGuiWindowFlags_NoScrollbar);
    ImGui::Dummy(ImVec2(0.0f, kUiSpaceSmall));
    ImGui::PushFont(nullptr, style.FontSizeBase * 1.15f);
    ImGui::TextUnformatted("Project Zohar");
    ImGui::PopFont();
    ImGui::TextDisabled("%s", ZOHAR_VERSION);
    ImGui::Dummy(ImVec2(0.0f, kUiSpace));
    ImGui::PushStyleVar(ImGuiStyleVar_SelectableTextAlign, ImVec2(0.0f, 0.5f));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(style.ItemSpacing.x, 2.0f));
    /* Back to the main screen: its entry, Escape or the right face button, unless a text is typed or
     * a dialog is open. */
    if (l->home) {
        const bool back =
            !ImGui::GetIO().WantTextInput && !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId) &&
            (ImGui::IsKeyPressed(ImGuiKey_Escape, false) || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false));
        if (bar_entry(std::string("  ") + ui_text("launcher.home"), "home", false, kEntryHeight, 0.0f) || back)
            go_home(l);
    }
    for (int page = 0; page < PAGE_COUNT; page++) {
        const std::string id = "page" + std::to_string(page);
        /* Settings stays marked by its open categories rather than by a bar of its own. */
        const bool selected = l->page == page && page != PAGE_SETTINGS;
        if (bar_entry(std::string("  ") + ui_text(kTitles[page]), id.c_str(), selected, kEntryHeight, 0.0f)) {
            /* The mods have a screen of their own beside the main one. */
            if (page == PAGE_MODS && l->home) {
                go_home(l);
                home_show_mods(l->home, std::max(0, home_selected(l->home)));
            } else {
                l->page = page;
            }
        }
        if (page != PAGE_SETTINGS || l->page != PAGE_SETTINGS)
            continue;
        for (const SettingsGroup &g : groups) {
            const bool chosen = view.current == g.id && view.search[0] == '\0';
            ImGui::PushStyleColor(ImGuiCol_Text,
                                  ImGui::GetStyleColorVec4(chosen ? ImGuiCol_Text : ImGuiCol_TextDisabled));
            if (bar_entry(std::string("  ") + g.title, ("group." + g.id).c_str(), chosen, kSubEntryHeight, indent)) {
                view.current = g.id;
                view.search[0] = '\0';
            }
            ImGui::PopStyleColor();
        }
        ImGui::Dummy(ImVec2(0.0f, kUiSpaceSmall));
    }
    float quit_y = ImGui::GetWindowHeight() - kEntryHeight - style.ItemSpacing.y;
    if (quit_y > ImGui::GetCursorPosY())
        ImGui::SetCursorPosY(quit_y);
    if (bar_entry(std::string("  ") + ui_text("launcher.quit"), "quit", false, kEntryHeight, 0.0f))
        l->quit = true;
    ImGui::PopStyleVar(2);
    ImGui::EndChild();
    ImGui::SameLine(0.0f, kUiSpaceSection);
    ImGui::BeginChild("##page", ImVec2(0.0f, 0.0f));
    ImGui::Dummy(ImVec2(0.0f, kUiSpaceSmall));
    /* The saves are read again each time their page opens. */
    if (l->page != PAGE_SAVES)
        for (std::unique_ptr<SavesScreen> &screen : l->saves)
            screen->loaded = false;
    switch (l->page) {
    case PAGE_PLAY: draw_play(l); break;
    case PAGE_SAVES: draw_saves_page(l); break;
    case PAGE_MODS: draw_mods(l); break;
    case PAGE_SETTINGS: settings_view_draw(&view, zp_time_ns()); break;
    case PAGE_ABOUT: draw_about(); break;
    }
    ImGui::EndChild();
    settings_autosave_flush(l->settings.autosave);
}

/* The launcher's own look over the overlay's: the overlay's dark theme and blue accent, with more
 * room around the controls, soft corners and no frame around the one window. Fields and buttons
 * are told apart: fields are a dark neutral well, buttons a quiet blue, and the one primary button
 * of a page is filled with the accent (ui_primary_button). Muted text keeps a readable contrast. */
void apply_style() {
    ImGuiStyle &style = ImGui::GetStyle();
    style.WindowPadding = ImVec2(16.0f, 12.0f);
    style.FramePadding = ImVec2(10.0f, 6.0f);
    style.ItemSpacing = ImVec2(8.0f, 8.0f);
    style.ItemInnerSpacing = ImVec2(8.0f, 4.0f);
    style.CellPadding = ImVec2(8.0f, 4.0f);
    style.WindowBorderSize = 0.0f;
    style.ChildBorderSize = 0.0f;
    style.FrameBorderSize = 1.0f;
    style.FrameRounding = style.GrabRounding = style.TabRounding = style.ChildRounding = style.PopupRounding = 5.0f;
    style.ScrollbarSize = 12.0f;
    style.ScrollbarRounding = 6.0f;
    style.GrabMinSize = 12.0f;
    style.SeparatorTextBorderSize = 1.0f;
    ImVec4 *c = style.Colors;
    c[ImGuiCol_WindowBg] = ImVec4(0.075f, 0.082f, 0.098f, 1.0f);
    c[ImGuiCol_ChildBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
    c[ImGuiCol_PopupBg] = ImVec4(0.10f, 0.11f, 0.13f, 0.98f);
    c[ImGuiCol_Border] = ImVec4(0.22f, 0.25f, 0.30f, 1.0f);
    c[ImGuiCol_Separator] = ImVec4(0.22f, 0.25f, 0.30f, 1.0f);
    c[ImGuiCol_Text] = ImVec4(0.90f, 0.92f, 0.95f, 1.0f);
    c[ImGuiCol_TextDisabled] = ImVec4(0.60f, 0.64f, 0.70f, 1.0f);
    /* Fields: a well a little lighter than the page, with a faint edge. */
    c[ImGuiCol_FrameBg] = ImVec4(0.11f, 0.125f, 0.15f, 1.0f);
    c[ImGuiCol_FrameBgHovered] = ImVec4(0.14f, 0.16f, 0.20f, 1.0f);
    c[ImGuiCol_FrameBgActive] = ImVec4(0.16f, 0.19f, 0.24f, 1.0f);
    /* Buttons: the accent's hue, low in strength. */
    c[ImGuiCol_Button] = ImVec4(0.16f, 0.22f, 0.31f, 1.0f);
    c[ImGuiCol_ButtonHovered] = ImVec4(0.21f, 0.30f, 0.43f, 1.0f);
    c[ImGuiCol_ButtonActive] = ImVec4(0.18f, 0.26f, 0.37f, 1.0f);
    /* The bar's chosen entry, a list's chosen row, an open fold. */
    c[ImGuiCol_Header] = ImVec4(0.16f, 0.27f, 0.42f, 1.0f);
    c[ImGuiCol_HeaderHovered] = ImVec4(0.17f, 0.22f, 0.30f, 1.0f);
    c[ImGuiCol_HeaderActive] = ImVec4(0.19f, 0.31f, 0.48f, 1.0f);
    c[ImGuiCol_CheckMark] = ImVec4(0.45f, 0.70f, 1.0f, 1.0f);
    c[ImGuiCol_SliderGrab] = ImVec4(0.36f, 0.58f, 0.92f, 1.0f);
    c[ImGuiCol_SliderGrabActive] = ImVec4(0.45f, 0.70f, 1.0f, 1.0f);
    c[ImGuiCol_Tab] = ImVec4(0.11f, 0.125f, 0.15f, 1.0f);
    c[ImGuiCol_TabHovered] = ImVec4(0.21f, 0.30f, 0.43f, 1.0f);
    c[ImGuiCol_TabSelected] = ImVec4(0.16f, 0.27f, 0.42f, 1.0f);
    c[ImGuiCol_TabSelectedOverline] = ImVec4(0.45f, 0.70f, 1.0f, 1.0f);
    c[ImGuiCol_TableHeaderBg] = ImVec4(0.11f, 0.125f, 0.15f, 1.0f);
    c[ImGuiCol_TableRowBgAlt] = ImVec4(1.0f, 1.0f, 1.0f, 0.025f);
    c[ImGuiCol_TableBorderLight] = ImVec4(0.17f, 0.19f, 0.23f, 1.0f);
    c[ImGuiCol_PlotHistogram] = ImVec4(0.36f, 0.58f, 0.92f, 1.0f);
    c[ImGuiCol_NavCursor] = ImVec4(0.45f, 0.70f, 1.0f, 1.0f);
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

/* ---- Setting a game up from the main screen ----
 *
 * A game without data asks for the player's disc, then offers to convert it, shows the conversion
 * and what went wrong, and then plays. The dialog of the main screen shows the step the selected
 * game is at: the step follows from its data, the discs chosen and the conversion, and is worked out
 * again every frame. */

/* How far a game is. */
enum SetupStep {
    SETUP_CONVERTING = 0, /* its data are being made, or its mods prepared */
    SETUP_READY,
    SETUP_UNSUPPORTED,   /* the data are of a release the game does not start from */
    SETUP_GRAPHICS,      /* only the render pack is missing or old */
    SETUP_NOT_CONVERTED, /* a disc was chosen and not converted */
    SETUP_NO_DISC        /* no data and no disc: greyed in the list */
};

enum SetupButton {
    SETUP_BUTTON_FILE = 1,
    SETUP_BUTTON_FOLDER,
    SETUP_BUTTON_CONVERT,
    SETUP_BUTTON_GRAPHICS,
    SETUP_BUTTON_PLAY,
    SETUP_BUTTON_STOP,
    SETUP_BUTTON_CHECK,
    SETUP_BUTTON_OPEN_FOLDER,
    SETUP_BUTTON_DELETE, /* asks first */
    SETUP_BUTTON_DELETE_YES,
    SETUP_BUTTON_DELETE_NO,
    SETUP_BUTTON_HIDE, /* Close, while a conversion goes on */
    SETUP_BUTTON_CLOSE
};

/* The data are there and the game does not start from them. */
bool setup_refused(const Launcher *l, size_t index) {
    const GameDataState &state = l->data[index];
    return state.can_start() && state.unsupported() && !l->args.start_unsupported;
}

bool setup_disc_converted(const Launcher *l, size_t index, int disc) {
    return l->data[index].discs[static_cast<size_t>(disc)] && !setup_refused(l, index);
}

/* The chosen discs that are there and not converted, in their order. */
std::vector<int> setup_waiting_discs(const Launcher *l, size_t index) {
    std::vector<int> discs;
    for (int disc = 0; disc < app_games()[index]->disc_count; disc++)
        if (l->setup.present[index][static_cast<size_t>(disc)] && !setup_disc_converted(l, index, disc))
            discs.push_back(disc);
    return discs;
}

/* The game whose data are being made now, null for none. A disc asked for on the command line has
 * no game until it was read. */
const ZGameModule *setup_converting_game(Launcher *l) {
    if (!l->conversion.running.load())
        return nullptr;
    std::lock_guard<std::mutex> lock(l->conversion.mutex);
    return l->conversion.game;
}

SetupStep setup_step(Launcher *l, size_t index) {
    const GameDataState &state = l->data[index];
    if (setup_converting_game(l) == app_games()[index])
        return SETUP_CONVERTING;
    if (state.can_start() && !setup_refused(l, index))
        return SETUP_READY;
    if (!setup_waiting_discs(l, index).empty())
        return SETUP_NOT_CONVERTED;
    if (state.can_start())
        return SETUP_UNSUPPORTED;
    return state.main && state.any_disc() ? SETUP_GRAPHICS : SETUP_NO_DISC;
}

/* The discs of a game of several that are not converted: "Disc 2", empty for none. */
std::string setup_missing_discs(const Launcher *l, size_t index) {
    std::string missing;
    for (int disc = 0; disc < app_games()[index]->disc_count; disc++)
        if (!setup_disc_converted(l, index, disc))
            missing += (missing.empty() ? "" : ", ") + disc_name(disc);
    return missing;
}

/* The part of the conversion's present stage that is done, 0 to 1. */
float setup_progress(const Conversion &c) {
    const uint64_t done = c.bytes_done.load(), total = c.bytes_total.load();
    return total ? std::min(1.0f, static_cast<float>(static_cast<double>(done) / static_cast<double>(total))) : 0.0f;
}

std::string setup_percent(const Conversion &c) {
    return std::to_string(static_cast<int>(setup_progress(c) * 100.0f)) + "%";
}

const char *setup_stage_key(const std::string &stage) {
    return stage == "verify"   ? "launcher.convert.verifying"
           : stage == "render" ? "launcher.convert.rendering"
           : stage == "mods"   ? "launcher.mods.building"
                               : "launcher.convert.reading";
}

/* The line of the bar for a game. */
std::string setup_status(Launcher *l, size_t index) {
    const ZGameModule *game = app_games()[index];
    const bool several = game->disc_count > 1;
    const std::string missing = setup_missing_discs(l, index);
    switch (setup_step(l, index)) {
    case SETUP_CONVERTING: {
        if (l->play_requested)
            return ui_text("launcher.mods.building");
        return std::string(ui_text(l->conversion.checking ? "launcher.home.checking" : "launcher.home.converting")) + " " + setup_percent(l->conversion);
    }
    case SETUP_READY:
        if (l->session && l->play_game == game)
            return ui_text("launcher.home.playing");
        return missing.empty() ? ui_text("launcher.home.ready") : ui_format("launcher.home.ready_missing", {missing});
    case SETUP_UNSUPPORTED: return ui_text("launcher.home.unsupported");
    case SETUP_GRAPHICS: return ui_text("launcher.home.not_finished");
    case SETUP_NOT_CONVERTED:
        return ui_text(several ? "launcher.home.not_converted_discs" : "launcher.home.not_converted");
    case SETUP_NO_DISC: break;
    }
    return ui_text(several ? "launcher.home.no_discs" : "launcher.home.no_disc");
}

/* Which of the chosen discs are there now, and the room the data take. */
void setup_look(Launcher *l) {
    SetupScreen &s = l->setup;
    for (size_t i = 0; i < s.chosen.size(); i++)
        for (size_t disc = 0; disc < s.chosen[i].size(); disc++)
            s.present[i][disc] = disc_choice_present(s.chosen[i][disc]);
    s.bytes.clear();
    for (const ZGameModule *game : app_games())
        s.bytes.push_back(game_files_bytes(game, game_folder(game)));
    if (!folder_bytes_free(game_folder(app_games()[s.game]), s.bytes_free))
        s.bytes_free = 0;
}

void setup_start(Launcher *l) {
    SetupScreen &s = l->setup;
    for (const ZGameModule *game : app_games()) {
        s.chosen.push_back(disc_choices_read(game_folder(game), game->disc_count));
        s.present.emplace_back(static_cast<size_t>(game->disc_count), false);
    }
    setup_look(l);
}

void setup_open(Launcher *l, size_t index) {
    SetupScreen &s = l->setup;
    if (!s.open || s.game != index)
        s.message.clear();
    s.view = SETUP_VIEW_STEP;
    s.open = true;
    s.game = index;
}

/* The game plays from its data now. */
bool setup_playing(const Launcher *l, size_t index) {
    return l->session && l->play_game == app_games()[index];
}

void setup_open_data(Launcher *l, size_t index) {
    setup_open(l, index);
    l->setup.view = SETUP_VIEW_DATA;
    setup_look(l);
}

/* Deletes the converted data of the dialog's game. The dialog then shows what the game needs next: its
 * disc, or the conversion of the one chosen before. */
void setup_delete(Launcher *l) {
    SetupScreen &s = l->setup;
    const ZGameModule *game = app_games()[s.game];
    s.view = SETUP_VIEW_DATA;
    if (l->conversion.running.load() || l->play_requested || setup_playing(l, s.game))
        return;
    std::string failed;
    const bool removed = game_files_remove(game, game_folder(game), failed);
    read_data_state(l, true);
    setup_look(l);
    if (removed) {
        s.view = SETUP_VIEW_STEP;
        s.message = s.good = ui_text("launcher.setup.delete_done");
        zlog_write(l->log, ZLOG_INFO, "setup: the data of %s were deleted", game->id);
    } else {
        s.message = ui_format("launcher.setup.delete_failed", {failed});
        zlog_write(l->log, ZLOG_WARN, "setup: %s of %s could not be deleted", failed.c_str(), game->id);
    }
}

/* The system's dialog may answer on another thread: it leaves the path for setup_poll. */
void setup_chosen(void *user, const char *path) {
    SetupPick *pick = static_cast<SetupPick *>(user);
    std::lock_guard<std::mutex> lock(pick->mutex);
    pick->path = path ? path : "";
    pick->ready = true;
}

void setup_choose(Launcher *l, bool folder) {
    SetupPick &pick = l->setup.pick;
    {
        std::lock_guard<std::mutex> lock(pick.mutex);
        if (pick.open)
            return;
        pick.open = true;
        pick.ready = false;
        pick.game = l->setup.game;
    }
    if (folder)
        zp_open_folder_dialog(l->window, ui_text("launcher.disc_dialog"), setup_chosen, &pick);
    else
        zp_open_file_dialog_filtered(l->window, ui_text("launcher.disc_dialog"), ui_text("launcher.setup.filter"),
                                     "iso;chd;cso;zso", setup_chosen, &pick);
}

/* Reads on a thread of its own which disc the path is: a drive or a network folder can be slow. */
void setup_check(Launcher *l, size_t index, const std::string &path) {
    SetupCheck &check = l->setup.check;
    if (check.thread.joinable())
        check.thread.join();
    check.game = index;
    check.path = path;
    check.started = true;
    check.running.store(true);
    check.thread = std::thread([&check]() {
        zp_thread_set_name("disc check");
        DiscMatch match;
        match_disc(check.path, game_converters(), match);
        check.readable = match.disc != nullptr;
        check.owner = match.game;
        check.identity = match.identity;
        check.running.store(false);
    });
}

/* The converter's words, at a length the dialog holds. The log has all of them. */
std::string setup_detail(const Launcher *l, std::string text) {
    while (!text.empty() && (text.back() == '\n' || text.back() == ' '))
        text.pop_back();
    if (text.empty())
        return text;
    zlog_write(l->log, ZLOG_WARN, "setup: %s", text.c_str());
    const size_t kLongest = 240;
    if (text.size() > kLongest) {
        size_t end = kLongest;
        while (end > 0 && (static_cast<unsigned char>(text[end]) & 0xC0) == 0x80)
            end--;
        text = text.substr(0, end) + "\xE2\x80\xA6";
    }
    std::replace(text.begin(), text.end(), '\n', ';');
    return " (" + text + ")";
}

/* Takes the disc that was read when it is one of the game's, and says why not otherwise. */
void setup_take_disc(Launcher *l) {
    SetupScreen &s = l->setup;
    const SetupCheck &check = s.check;
    const ZGameModule *game = app_games()[check.game];
    const ZGameDiscIdentity &identity = check.identity;
    setup_open(l, check.game);
    if (!check.readable) {
        s.message = ui_text("launcher.convert.not_a_disc");
    } else if (check.owner < 0) {
        s.message = ui_text("launcher.convert.no_game");
    } else if (check.owner != static_cast<int>(check.game)) {
        const ZGameModule *owner = app_games()[static_cast<size_t>(check.owner)];
        s.message = ui_format("launcher.setup.other_game", {disc_name(identity.disc), owner->label, game->label});
    } else if (!identity.complete) {
        s.message =
            ui_format("launcher.setup.incomplete", {disc_name(identity.disc)}) + setup_detail(l, identity.notes);
    } else if (!identity.supported && !l->args.start_unsupported) {
        s.message = ui_format("launcher.setup.unsupported", {identity.release});
    } else {
        const size_t disc = static_cast<size_t>(identity.disc);
        s.chosen[check.game][disc] = check.path;
        setup_look(l);
        s.message = identity.variant[0] == '\0' ? ui_text("launcher.convert.untested") : "";
        if (!disc_choices_write(game_folder(game), s.chosen[check.game]))
            zlog_write(l->log, ZLOG_WARN, "setup: the chosen disc of %s could not be remembered", game->id);
        if (setup_disc_converted(l, check.game, identity.disc))
            s.message = ui_format("launcher.setup.already", {disc_name(identity.disc)});
    }
}

/* Converts the chosen discs of the game one after the other. */
void setup_convert(Launcher *l, size_t index) {
    SetupScreen &s = l->setup;
    const std::vector<int> waiting = setup_waiting_discs(l, index);
    if (l->conversion.running.load() || waiting.empty())
        return;
    s.message.clear();
    s.converting = true;
    s.converting_game = index;
    start_conversion(l, app_games()[index], s.chosen[index][static_cast<size_t>(waiting.front())]);
}

/* What happened since the last frame, on whichever page: a disc was chosen, read or converted. */
void setup_poll(Launcher *l) {
    SetupScreen &s = l->setup;
    std::string path;
    size_t game = 0;
    {
        std::lock_guard<std::mutex> lock(s.pick.mutex);
        if (s.pick.ready && !s.check.started) {
            s.pick.ready = s.pick.open = false;
            path.swap(s.pick.path);
            game = s.pick.game;
        }
    }
    if (!path.empty())
        setup_check(l, game, path);
    if (s.check.started && !s.check.running.load()) {
        s.check.thread.join();
        s.check.started = false;
        read_data_state(l, true);
        setup_take_disc(l);
    }
    if (!s.converting || l->conversion.running.load())
        return;
    s.converting = false;
    bool succeeded = false;
    std::string message, detail;
    {
        std::lock_guard<std::mutex> lock(l->conversion.mutex);
        succeeded = l->conversion.succeeded;
        if (!l->conversion.message.empty())
            message = message_text(l->conversion.message, l->conversion.message_args);
        detail = l->conversion.detail;
    }
    read_data_state(l, true);
    setup_look(l);
    if (l->conversion.checking) {
        /* A check that was stopped says nothing. */
        if (message.empty() && !s.open)
            return;
        setup_open_data(l, s.converting_game);
        s.message = message + setup_detail(l, detail);
        s.good = succeeded ? s.message : "";
        return;
    }
    if (!succeeded) {
        s.message.clear();
        setup_open(l, s.converting_game);
        s.message = message + setup_detail(l, detail);
        return;
    }
    /* The next disc, when it was not this one that stays unconverted. */
    const std::vector<int> waiting = setup_waiting_discs(l, s.converting_game);
    if (!waiting.empty() && static_cast<int>(waiting.size()) < s.waiting_before) {
        s.waiting_before = static_cast<int>(waiting.size());
        setup_convert(l, s.converting_game);
        return;
    }
}

/* The dialog for the step the game is at. */
HomeDialog setup_dialog(Launcher *l) {
    SetupScreen &s = l->setup;
    Conversion &c = l->conversion;
    const ZGameModule *game = app_games()[s.game];
    const GameDataState &state = l->data[s.game];
    const bool several = game->disc_count > 1;
    HomeDialog d;
    const auto button = [&d](int id, const char *key) { d.buttons.push_back({id, ui_text(key)}); };
    const SetupStep step = setup_step(l, s.game);
    if (step == SETUP_CONVERTING) {
        std::string stage;
        int disc = -1;
        {
            std::lock_guard<std::mutex> lock(c.mutex);
            stage = c.stage;
            disc = c.disc;
        }
        d.title = ui_format("launcher.setup.converting", {game->label});
        d.text = ui_text("launcher.setup.converting_text");
        d.progress = setup_progress(c);
        d.step = std::string(ui_text(setup_stage_key(stage))) + "  " + setup_percent(c);
        if (several && disc >= 0)
            d.step = disc_name(disc) + "  " + d.step;
        if (c.checking) {
            d.title = ui_format("launcher.setup.data_checking", {game->label});
            d.text = ui_text("launcher.setup.data_checking_text");
        }
        button(SETUP_BUTTON_HIDE, "launcher.setup.hide");
        button(SETUP_BUTTON_STOP, "launcher.convert.stop");
        return d;
    }
    d.message = s.message;
    d.message_good = !s.message.empty() && s.message == s.good;
    if (s.check.started) {
        d.title = ui_text("launcher.setup.checking");
        d.message.clear();
        return d;
    }
    const bool busy = c.running.load() || l->play_requested, playing = setup_playing(l, s.game);
    if (s.view == SETUP_VIEW_DELETE) {
        /* Cancel first: the focus starts on it. */
        d.title = ui_format("launcher.setup.delete_title", {game->label});
        d.text = ui_format("launcher.setup.delete_text", {size_text(s.bytes[s.game])});
        button(SETUP_BUTTON_DELETE_NO, "launcher.setup.delete_no");
        if (!busy && !playing)
            button(SETUP_BUTTON_DELETE_YES, "launcher.setup.delete_yes");
        return d;
    }
    if (s.view == SETUP_VIEW_DATA) {
        d.title = ui_format("launcher.setup.data", {game->label});
        d.text = ui_text("launcher.setup.data_text");
        for (int disc = 0; several && disc < game->disc_count; disc++) {
            const bool there = state.discs[static_cast<size_t>(disc)];
            d.rows.push_back(
                {disc_name(disc), ui_text(there ? "launcher.disc_converted" : "launcher.disc_missing"), there});
        }
        d.rows.push_back({ui_text("launcher.setup.data_size"), size_text(s.bytes[s.game]), false});
        if (s.bytes_free)
            d.rows.push_back({ui_text("launcher.setup.data_free"), size_text(s.bytes_free), false});
        if (d.message.empty() && playing)
            d.message = ui_text("launcher.setup.data_playing");
        else if (d.message.empty() && c.running.load())
            d.message = ui_text("launcher.setup.other_running");
        if (!busy && state.main)
            button(SETUP_BUTTON_CHECK, "launcher.setup.data_check");
        button(SETUP_BUTTON_OPEN_FOLDER, "launcher.setup.data_folder");
        if (!busy && !playing && s.bytes[s.game])
            button(SETUP_BUTTON_DELETE, "launcher.setup.data_delete");
        button(SETUP_BUTTON_CLOSE, "launcher.setup.close");
        return d;
    }
    const std::vector<int> waiting = setup_waiting_discs(l, s.game);
    const std::string missing = setup_missing_discs(l, s.game);
    if (several || !waiting.empty()) {
        for (int disc = 0; disc < game->disc_count; disc++) {
            const size_t i = static_cast<size_t>(disc);
            HomeDialogRow row;
            row.name = several ? disc_name(disc) : ui_text("launcher.disc");
            const std::string name = disc_choice_name(s.chosen[s.game][i], 44);
            if (setup_disc_converted(l, s.game, disc)) {
                row.value = ui_text("launcher.disc_converted");
                row.good = true;
            } else if (s.present[s.game][i]) {
                row.value = name;
            } else {
                row.value = s.chosen[s.game][i].empty() ? std::string(ui_text("launcher.setup.not_chosen"))
                                                        : ui_format("launcher.setup.not_found", {name});
            }
            d.rows.push_back(row);
        }
    }
    const bool other_running = c.running.load();
    switch (step) {
    case SETUP_READY:
        d.title = ui_format("launcher.setup.ready", {game->label});
        if (!missing.empty())
            d.text = ui_format("launcher.setup.missing_text", {missing});
        else
            d.rows.clear();
        if (!l->session && !other_running)
            button(SETUP_BUTTON_PLAY, "launcher.play");
        break;
    case SETUP_NOT_CONVERTED:
        d.title = ui_format(several ? "launcher.setup.convert_discs" : "launcher.setup.convert_disc", {game->label});
        d.text = ui_text("launcher.setup.convert_text");
        break;
    case SETUP_GRAPHICS:
        d.title = ui_format("launcher.setup.graphics", {game->label});
        d.text = ui_text(state.render ? "launcher.render_pack_old" : "launcher.no_render_pack");
        d.rows.clear();
        if (!other_running)
            button(SETUP_BUTTON_GRAPHICS, "launcher.build_render_pack");
        break;
    case SETUP_UNSUPPORTED:
    case SETUP_NO_DISC:
    case SETUP_CONVERTING: {
        d.title = ui_format(several ? "launcher.setup.choose_discs" : "launcher.setup.choose_disc", {game->label});
        std::string codes;
        for (int disc = 0; disc < game->disc_count; disc++)
            codes += std::string(disc ? ", " : "") + game->discs[disc].product_code;
        d.text = step == SETUP_UNSUPPORTED
                     ? ui_format("launcher.unsupported_program", {state.identity.program, game->discs[0].product_code})
                     : ui_format(several ? "launcher.setup.choose_discs_text" : "launcher.setup.choose_disc_text", {codes});
        /* A disc chosen before that is gone. */
        const std::string &before = s.chosen[s.game][0];
        if (!several && step == SETUP_NO_DISC && !before.empty() && d.message.empty())
            d.message = ui_format("launcher.setup.not_found", {disc_choice_name(before, 44)});
        break;
    }
    }
    if (!waiting.empty() && !other_running)
        button(SETUP_BUTTON_CONVERT, waiting.size() > 1 ? "launcher.setup.convert_all" : "launcher.convert");
    if (other_running && d.message.empty())
        d.message = ui_text("launcher.setup.other_running");
    /* A finished game asks for no disc, and one whose graphics are missing has its discs. */
    if (step != SETUP_GRAPHICS && (step != SETUP_READY || !missing.empty())) {
        button(SETUP_BUTTON_FILE, waiting.empty() ? "launcher.setup.choose_file" : "launcher.setup.choose_another");
        button(SETUP_BUTTON_FOLDER, "launcher.setup.choose_folder");
    }
    button(SETUP_BUTTON_CLOSE, "launcher.setup.close");
    return d;
}

void setup_play(Launcher *l, size_t index) {
    l->setup.open = false;
    l->play_requested = true;
    l->play_game = app_games()[index];
}

/* Play on the main screen: starts a game that is ready and opens the dialog of one that is not. */
void setup_press_play(Launcher *l, size_t index) {
    if (l->play_requested)
        return;
    const bool ready = setup_step(l, index) == SETUP_READY;
    if (ready && setup_missing_discs(l, index).empty()) {
        if (l->session)
            return;
        /* One conversion at a time, and the mods of a game are prepared on its thread. */
        if (!l->conversion.running.load()) {
            setup_play(l, index);
            return;
        }
    }
    setup_open(l, index);
}

void setup_button(Launcher *l, int id) {
    SetupScreen &s = l->setup;
    switch (id) {
    case SETUP_BUTTON_FILE: setup_choose(l, false); break;
    case SETUP_BUTTON_FOLDER: setup_choose(l, true); break;
    case SETUP_BUTTON_CONVERT:
        s.waiting_before = static_cast<int>(setup_waiting_discs(l, s.game).size());
        setup_convert(l, s.game);
        break;
    case SETUP_BUTTON_GRAPHICS:
        if (l->conversion.running.load())
            break;
        s.message.clear();
        s.converting = true;
        s.waiting_before = 0;
        s.converting_game = s.game;
        start_conversion(l, app_games()[s.game], std::string());
        break;
    case SETUP_BUTTON_PLAY:
        if (!l->session && !l->play_requested && !l->conversion.running.load())
            setup_play(l, s.game);
        break;
    case SETUP_BUTTON_STOP: l->conversion.cancel.store(true); break;
    case SETUP_BUTTON_CHECK:
        if (l->conversion.running.load() || l->play_requested)
            break;
        s.message.clear();
        s.converting = true;
        s.converting_game = s.game;
        start_data_check(l, app_games()[s.game]);
        break;
    case SETUP_BUTTON_OPEN_FOLDER:
        s.message =
            zp_open_folder(game_folder(app_games()[s.game]).c_str()) ? "" : ui_text("launcher.setup.data_no_folder");
        break;
    case SETUP_BUTTON_DELETE:
        s.message.clear();
        s.view = SETUP_VIEW_DELETE;
        break;
    case SETUP_BUTTON_DELETE_YES: setup_delete(l); break;
    case SETUP_BUTTON_DELETE_NO: s.view = SETUP_VIEW_DATA; break;
    case SETUP_BUTTON_HIDE:
    case SETUP_BUTTON_CLOSE:
    case HOME_DIALOG_BACK:
        /* Back from the question goes to the data it was asked from. */
        if (id == HOME_DIALOG_BACK && s.view == SETUP_VIEW_DELETE)
            s.view = SETUP_VIEW_DATA;
        else
            s.open = false;
        break;
    default: break;
    }
}

} // namespace

/* Tests only (click=XxY): the pointer's events of one click, a frame apart, once the screen is laid out. */
void test_click(Launcher *l) {
    const int step = l->frames - 30;
    if (!l->test_click || step < 0 || step > 2)
        return;
    ZpEvent event = {};
    event.type = step == 0 ? ZP_EVENT_MOUSE_MOVE : ZP_EVENT_MOUSE_BUTTON;
    event.x = l->test_mouse_x;
    event.y = l->test_mouse_y;
    if (step > 0) {
        event.a = 1;
        event.b = step == 1;
    }
    home_event(l->home, &event);
}

/* The dialog's callback, which may run on another thread: the main screen's next frame sets the option. */
void path_chosen(void *user, const char *path) {
    PathPick *pick = static_cast<PathPick *>(user);
    std::lock_guard<std::mutex> lock(pick->mutex);
    pick->path = path ? path : "";
    pick->ready = true;
}

void take_path(PathPick &pick) {
    std::lock_guard<std::mutex> lock(pick.mutex);
    if (!pick.ready)
        return;
    pick.ready = false;
    if (pick.option && !pick.path.empty())
        zcfg_set_string(pick.option, pick.path.c_str());
    pick.option = nullptr;
}

/* What a row of the settings screen asks for: a file or folder, or one of the pages with what the
 * screen does not have. */
void follow_link(Launcher *l, int link) {
    ZcfgRegistry *r = l->settings.registry;
    PathPick &pick = l->path_pick;
    if (link == SETTINGS_LINK_FONT || link == SETTINGS_LINK_DUMP) {
        if (pick.option)
            return; /* a dialog is open */
        pick.option = zcfg_find(r, link == SETTINGS_LINK_FONT ? "ui.font" : "files.dump_textures");
    }
    switch (link) {
    case SETTINGS_LINK_FONT:
        zp_open_file_dialog_filtered(l->window, ui_text("launcher.options.choose_font"),
                                     ui_text("launcher.options.fonts"), "ttf;otf;ttc", path_chosen, &pick);
        return;
    case SETTINGS_LINK_DUMP:
        zp_open_folder_dialog(l->window, ui_text("launcher.options.choose_dump"), path_chosen, &pick);
        return;
    case SETTINGS_LINK_CONTROLS:
        l->page = PAGE_SETTINGS;
        l->settings.view.current = "input";
        break;
    case SETTINGS_LINK_SAVES: l->page = PAGE_SAVES; break;
    case SETTINGS_LINK_ABOUT: l->page = PAGE_ABOUT; break;
    default: return;
    }
    l->on_home = false;
}

/* The main screen's frame: its list of episodes from the games' data, the dialog that sets a game up,
 * and what was chosen on them. */
void home_frame(Launcher *l) {
    if (read_data_state(l, false))
        setup_look(l);
    const std::vector<const ZGameModule *> &games = app_games();
    std::vector<HomeEpisode> episodes;
    for (size_t i = 0; i < games.size(); i++) {
        const std::string subtitle_key = std::string("launcher.home.subtitle.") + games[i]->id;
        const std::string subtitle = zstr_known(subtitle_key.c_str()) ? ui_text(subtitle_key.c_str()) : "";
        episodes.push_back({games[i]->id, games[i]->label, subtitle, true, setup_step(l, i) == SETUP_NO_DISC});
    }
    /* The bar at the bottom shows the state of the selected episode. */
    const int selected = home_selected(l->home);
    const bool listed = selected >= 0 && selected < static_cast<int>(games.size());
    const size_t index = listed ? static_cast<size_t>(selected) : 0;
    home_update(l->home, episodes, listed ? setup_status(l, index) : std::string(),
                listed && l->setup.bytes[index] > 0);

    const int choice = home_take_dialog(l->home);
    mods_poll(l);
    if (home_settings_shown(l->home))
        home_settings_answer(l->home, choice);
    else if (home_mods(l->home))
        mods_answer(l, choice);
    else
        setup_button(l, choice);
    take_path(l->path_pick);
    follow_link(l, home_take_link(l->home));
    if (LauncherMods *shown = home_mods(l->home))
        mods_request(l, shown);
    switch (home_take_action(l->home)) {
    case HOME_PLAY:
        if (listed)
            setup_press_play(l, index);
        break;
    case HOME_EPISODE:
        /* A click on a game that cannot be played yet goes on with setting it up. */
        if (listed && setup_step(l, index) != SETUP_READY)
            setup_open(l, index);
        break;
    case HOME_DATA:
        if (listed)
            setup_open_data(l, index);
        break;
    case HOME_SETTINGS:
        l->on_home = false;
        l->page = PAGE_SETTINGS;
        break;
    case HOME_MODS:
        l->on_home = false;
        l->page = PAGE_MODS;
        if (selected >= 0)
            l->mods.select = selected;
        break;
    case HOME_QUIT: l->quit = true; break;
    case HOME_NONE: break;
    }
    HomeDialog question;
    if (home_settings_shown(l->home)) {
        home_set_dialog(l->home, home_settings_question(l->home, &question) ? &question : nullptr);
    } else if (home_mods(l->home)) {
        home_set_dialog(l->home, mods_dialog(l, &question) ? &question : nullptr);
    } else if (l->setup.open && l->on_home) {
        home_select(l->home, static_cast<int>(l->setup.game));
        const HomeDialog dialog = setup_dialog(l);
        home_set_dialog(l->home, &dialog);
    } else {
        home_set_dialog(l->home, nullptr);
    }
    settings_autosave_flush(l->settings.autosave);
}

/* Draws the launcher at the size the window has now. */
void draw_frame(Launcher *l) {
    int w = 0, h = 0;
    zp_window_get_drawable(l->window, &w, &h, nullptr);
    if (w <= 0 || h <= 0)
        return;
    if (w != l->width || h != l->height) {
        l->width = w;
        l->height = h;
        zr_context_resize_quietly(l->render, w, h);
        if (l->home)
            home_resize(l->home, w, h);
    }
    if (l->home && l->on_home) {
        test_click(l);
        home_frame(l);
        zr_context_set_overlay(l->render, nullptr);
        zr_context_set_interface(l->render, home_build(l->home));
    } else {
        zr_context_set_interface(l->render, nullptr);
        zr_context_set_overlay(l->render, zdbg_overlay_build(l->overlay));
    }
    ZrFrame *frame = zr_frame_begin(l->render);
    zr_clear(frame, 1, 1, 0x00181410u);
    zr_frame_submit(frame); /* waits for the display, so the loop does not spin */
    l->drawn_ns = zp_time_ns();
}

/* zp_set_window_redraw_callback: the window has a new size, or Windows holds this thread while the user
 * drags the window. The frame is on the screen before this returns, so that the system never shows the
 * window's new size with a picture of the old one. */
void redraw_held(void *user) {
    Launcher *l = static_cast<Launcher *>(user);
    if (!l->args.hidden && !zp_window_shown(l->window))
        return;
    int w = 0, h = 0;
    zp_window_get_drawable(l->window, &w, &h, nullptr);
    /* With the same size it is only the animation and a conversion's progress that go on. */
    if (w == l->width && h == l->height && zp_time_ns() - l->drawn_ns < 1000000000ull / 60)
        return;
    setup_poll(l);
    draw_frame(l);
    zr_context_finish(l->render);
}

/* --launcher-open options=CATEGORY opens the settings screen there and modlist=GAME the Mods screen, down=N
 * moves N rows down. */
void open_screen(Launcher *l) {
    std::string category, down;
    int index = 0;
    if (open_word(l->args.launcher_open, "options", &category)) {
        for (int i = 0; settings_rows_category(i); i++)
            index = category == settings_rows_category(i) ? i : index;
        home_show_settings(l->home, index);
    } else if (open_word(l->args.launcher_open, "modlist", &category)) {
        for (size_t i = 0; i < app_games().size(); i++)
            index = category == app_games()[i]->id ? static_cast<int>(i) : index;
        home_show_mods(l->home, index);
    } else {
        return;
    }
    ZiBinding key = {};
    if (!open_word(l->args.launcher_open, "down", &down) || zi_source_parse("key:Down", &key) != Z_OK)
        return;
    ZpEvent event = {};
    event.type = ZP_EVENT_KEY_DOWN;
    event.a = key.code;
    for (int i = 0; i < std::atoi(down.c_str()); i++)
        home_event(l->home, &event);
}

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
    while (l.disc_fields.size() < app_games().size())
        l.disc_fields.push_back(std::make_unique<DiscField>());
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
    /* window=WxH: another size, to see the pages in a small window. */
    std::string size;
    if (open_word(args.launcher_open, "window", &size))
        std::sscanf(size.c_str(), "%dx%d", &desc.width, &desc.height);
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
    render_desc.menus_only = true;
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
    setup_start(&l);
    apply_open_words(&l);
    /* The interface language and the overlay's font, followed from now on. */
    ui_start(l.settings.ui, l.overlay, l.log);
    if (!l.automatic)
        l.home = home_create(zr_context_gpu(l.render), w, h, l.log);
    if (l.home) {
        SettingsRows rows;
        rows.registry = l.settings.registry;
        rows.input = l.settings.input_runtime;
        for (const ZGameModule *game : app_games())
            rows.games.push_back({game->id, game->label});
        home_set_settings(l.home, rows);
        home_set_mods(l.home, mods_source(&l));
        open_screen(&l);
    }

    l.width = w;
    l.height = h;
    zp_set_window_redraw_callback(l.window, redraw_held, &l);

    int automatic_status = Z_EXIT_QUIT;
    /* The launcher draws when something can have changed: for the first second, after an event
     * for a few frames that let the interface settle (hover, an opened list), and all the time
     * while a conversion goes on or the main screen moves (its highlight and shine). Otherwise it sleeps until an event comes, and draws twice a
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
        const bool home_moves = l.home && l.on_home && home_moving(l.home);
        bool busy = l.automatic || l.conversion.running.load() || l.play_requested ||
                    l.mods.stage == MODS_STAGE_COPYING || l.setup.check.started || home_moves;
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
            if (event.type == ZP_EVENT_QUIT)
                l.quit = true;
            /* The main screen takes the menu's keys, buttons and the pointer. */
            if (l.home && l.on_home) {
                /* The input module first: the press that starts a capture is not the one captured. */
                const bool capturing = home_capturing(l.home);
                zi_handle_event(&event);
                if (!capturing)
                    home_event(l.home, &event);
                continue;
            }
            if (settings_view_route_event(&l.settings.view, &event))
                continue;
            zdbg_overlay_event(l.overlay, &event);
            zi_handle_event(&event);
        }
        setup_poll(&l);
        /* Nothing is drawn while the window cannot be seen: it is minimised, or wholly covered. */
        if (!args.hidden && !zp_window_shown(l.window)) {
            settle = 0;
            watch_memory(&l);
            continue;
        }
        watch_memory(&l);
        draw_frame(&l);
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
    zp_set_window_redraw_callback(nullptr, nullptr, nullptr);
    int status = l.automatic ? automatic_status : Z_EXIT_QUIT;
    if (args.launcher_frames > 0 && zr_gpu_error_count(zr_context_gpu(l.render)) != 0)
        status = Z_EXIT_ERROR;
    l.conversion.cancel.store(true);
    if (l.conversion.thread.joinable())
        l.conversion.thread.join();
    if (l.setup.check.thread.joinable())
        l.setup.check.thread.join();
    /* A game still playing goes on without the launcher. */
    if (l.session)
        zp_process_free(l.session);
    settings_autosave_flush(l.settings.autosave);
    input_stop(l.settings.input_runtime);
    home_destroy(l.home);
    zdbg_overlay_destroy(l.overlay);
    zr_context_destroy(l.render);
    zp_window_destroy(l.window);
    zp_shutdown();
    return status;
}
