/* The launcher: lists the games of the program, converts a disc into a game's data and
 * starts a session in a new process. */
#include "app.h"

#include "x1_convert.h"
#include "zohar/zd.h"
#include "zohar/zdbg.h"
#include "zohar/zlog.h"
#include "zohar/zp.h"
#include "zohar/zr.h"

#include <imgui.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <thread>

namespace {

struct Conversion {
    std::thread thread;
    std::atomic<bool> running{false}, cancel{false};
    std::atomic<uint64_t> bytes_done{0}, bytes_total{0};
    std::mutex mutex;
    std::string stage, message; /* message: the outcome of the last run */
    bool succeeded = false;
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
    ImGui::SeparatorText("About");
    ImGui::TextWrapped("Project Zohar is free software under the MIT license. It contains no game data: the data comes "
                       "from your own disc. Third-party libraries and their licenses are listed in the folder "
                       "third_party of the distribution.");
    if (ImGui::Button("Quit"))
        l->quit = true;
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

    int frames = 0;
    while (!l.quit) {
        ZpEvent event;
        while (zp_poll_event(&event)) {
            zdbg_overlay_event(l.overlay, &event);
            if (event.type == ZP_EVENT_QUIT)
                l.quit = true;
            if (event.type == ZP_EVENT_RESIZED)
                zr_context_resize(l.render, event.a, event.b);
        }
        zr_context_set_overlay(l.render, zdbg_overlay_build(l.overlay));
        ZrFrame *frame = zr_frame_begin(l.render);
        zr_clear(frame, 1, 1, 0x00181410u);
        zr_frame_submit(frame); /* waits for the display, so the loop does not spin */
        if (args.launcher_frames > 0 && ++frames >= args.launcher_frames)
            l.quit = true;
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
    zdbg_overlay_destroy(l.overlay);
    zr_context_destroy(l.render);
    zp_window_destroy(l.window);
    zp_shutdown();
    return status;
}
