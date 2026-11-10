/* A game session: one run of a game in this process. */
#include "app.h"

#include "zohar/zcfg.h"
#include "zohar/zdbg.h"
#include "zohar/zi.h"
#include "zohar/zlog.h"
#include "zohar/zmem.h"
#include "zohar/zp.h"
#include "zohar/zr.h"
#include "zohar/zrt.h"

#include <cstdio>
#include <cstring>
#include <vector>

namespace {

const char *const kWindowModes[] = {"windowed", "borderless", "exclusive"};
const char *const kBackends[] = {"default", "vulkan", "opengl", "metal", "dx12"};
const char *const kScaleModes[] = {"fit", "integer", "square-pixels"};
const int kScancodeF1 = 58, kScancodeF11 = 68;

struct Session {
    ZpWindow *window = nullptr;
    ZrContext *render = nullptr;
    ZdbgOverlay *overlay = nullptr;
    ZcfgOption *opt_mode = nullptr;
    int log = 0;
    uint64_t last_turn_ns = 0;
    std::string capture_path;
    uint64_t capture_frame = 0;
};

/* The main thread's turn, once per round of the game's threads. */
bool service(void *user) {
    Session *s = static_cast<Session *>(user);
    bool keep_running = true;
    ZpEvent event;
    while (zp_poll_event(&event)) {
        bool used = s->overlay && zdbg_overlay_event(s->overlay, &event);
        if (event.type == ZP_EVENT_QUIT)
            keep_running = false;
        if (event.type == ZP_EVENT_RESIZED)
            zr_context_resize(s->render, event.a, event.b);
        if (event.type == ZP_EVENT_KEY_DOWN && !event.b) {
            if (event.a == kScancodeF11) {
                int mode = (zp_window_get_mode(s->window) + 1) % 3;
                int set = zp_window_set_mode(s->window, mode, -1, 0, 0, 0);
                zcfg_set_int(s->opt_mode, set);
                zlog_write(s->log, ZLOG_INFO, "window mode asked %s, set %s", kWindowModes[mode], kWindowModes[set]);
                continue;
            }
            if (event.a == kScancodeF1 && s->overlay) {
                zdbg_overlay_set_visible(s->overlay, !zdbg_overlay_visible(s->overlay));
                continue;
            }
        }
        if (event.type == ZP_EVENT_GAMEPAD_ADDED) {
            char name[128] = "";
            zp_gamepad_name(event.a, name, sizeof(name));
            zlog_write(s->log, ZLOG_INFO, "gamepad connected: %s (device %d)", name, event.a);
        }
        if (event.type == ZP_EVENT_GAMEPAD_REMOVED)
            zlog_write(s->log, ZLOG_INFO, "gamepad disconnected (device %d)", event.a);
        /* Device changes always reach the input module. Presses do not while the overlay uses them. */
        if (!used || event.type == ZP_EVENT_GAMEPAD_ADDED || event.type == ZP_EVENT_GAMEPAD_REMOVED ||
            event.type == ZP_EVENT_KEY_UP || event.type == ZP_EVENT_FOCUS_LOST)
            zi_handle_event(&event);
    }
    if (s->overlay) {
        zi_set_blocked(zdbg_overlay_visible(s->overlay));
        uint64_t now = zp_time_ns();
        if (s->last_turn_ns)
            zdbg_frame_stats_add(s->overlay, now - s->last_turn_ns, 0);
        s->last_turn_ns = now;
        zr_context_set_overlay(s->render, zdbg_overlay_build(s->overlay));
    }
    /* A capture of the game target, for checking a run by its picture. */
    if (!s->capture_path.empty() && zr_context_frames(s->render) >= s->capture_frame) {
        std::vector<uint8_t> rgba(static_cast<size_t>(ZR_GAME_WIDTH) * ZR_GAME_HEIGHT * 4);
        if (zr_target_read(s->render, 0, 0, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, rgba.data()) == Z_OK) {
            if (std::FILE *f = std::fopen(s->capture_path.c_str(), "wb")) {
                std::fprintf(f, "P6\n%d %d\n255\n", ZR_GAME_WIDTH, ZR_GAME_HEIGHT);
                for (size_t i = 0; i < rgba.size(); i += 4)
                    std::fwrite(&rgba[i], 1, 3, f);
                std::fclose(f);
            }
        }
        s->capture_path.clear();
    }
    zi_frame_advance();
    return keep_running;
}

} // namespace

int app_run_session(const AppArgs &args) {
    /* The game's address range comes first, before anything else takes address space. */
    if (zmem_reserve(ZMEM_DEFAULT_RANGE) != Z_OK) {
        zp_message_box("Project Zohar", "The memory range for the game could not be reserved.", true);
        return Z_EXIT_ERROR;
    }
    Session s;
    s.capture_path = args.capture_path;
    s.capture_frame = static_cast<uint64_t>(args.capture_frame);
    s.log = zlog_channel("session");
    const ZGameModule *game = app_find_game(args.game);
    if (!game) {
        zlog_write(s.log, ZLOG_ERROR, "no game '%s' in this program", args.game.c_str());
        return Z_EXIT_ERROR;
    }
    if (zp_init("zohar") != Z_OK)
        return Z_EXIT_ERROR;

    ZcfgRegistry *settings = zcfg_registry_create();
    ZcfgMeta restart = {nullptr, ZCFG_APPLY_RESTART};
    s.opt_mode = zcfg_register_enum(settings, "video.window_mode", ZP_WINDOWED, kWindowModes, 3, nullptr);
    ZcfgOption *opt_width = zcfg_register_int(settings, "video.window_width", 1280, 320, 16384, nullptr);
    ZcfgOption *opt_height = zcfg_register_int(settings, "video.window_height", 960, 240, 16384, nullptr);
    ZcfgOption *opt_display = zcfg_register_int(settings, "video.display", -1, -1, 63, nullptr);
    ZcfgOption *opt_backend = zcfg_register_enum(settings, "video.backend", 0, kBackends, 5, &restart);
    ZcfgOption *opt_vsync = zcfg_register_bool(settings, "video.vsync", true, nullptr);
    ZcfgOption *opt_filter = zcfg_register_bool(settings, "video.linear_filter", true, nullptr);
    ZcfgOption *opt_scale = zcfg_register_enum(settings, "video.scale", ZR_SCALE_FIT, kScaleModes, 3, nullptr);
    if (game->register_options)
        game->register_options(settings);
    char folder[1024];
    std::string settings_path;
    if (zp_path(ZP_PATH_CONFIG, folder, sizeof(folder)) == Z_OK) {
        settings_path = std::string(folder) + "settings.toml";
        zcfg_load(settings, settings_path.c_str());
    }
    if (!args.backend.empty() && zcfg_set_from_text(opt_backend, args.backend.c_str()) != Z_OK)
        zlog_write(s.log, ZLOG_WARN, "unknown backend '%s'", args.backend.c_str());

    /* The game's data. */
    ZfsSystem *files = zfs_create(2);
    std::string pack = args.pack.empty() ? app_pack_path(game) : args.pack;
    int mounted = zfs_mount_pack(files, pack.c_str(), 0, nullptr);
    if (mounted != Z_OK) {
        zlog_write(s.log, ZLOG_ERROR, "the game data is missing or damaged: %s (%d)", pack.c_str(), mounted);
        zp_message_box("Project Zohar", "The game data was not found. Add the game's disc in the launcher first.",
                       true);
        return Z_EXIT_ERROR;
    }
    zlog_write(s.log, ZLOG_INFO, "game %s, data %s", game->id, pack.c_str());
    /* The render pack holds what the converter decoded for drawing. It sits beside the main pack. */
    std::string render_pack = pack.substr(0, pack.find_last_of("/\\") + 1) + "render.zpk";
    if (zfs_mount_pack(files, render_pack.c_str(), 0, nullptr) != Z_OK)
        zlog_write(s.log, ZLOG_WARN, "no render pack at %s: text and textures will be missing", render_pack.c_str());

    ZpWindowDesc desc = {};
    desc.title = "Project Zohar";
    desc.width = zcfg_get_int(opt_width);
    desc.height = zcfg_get_int(opt_height);
    desc.mode = zcfg_get_int(s.opt_mode);
    desc.display = zcfg_get_int(opt_display);
    desc.hidden = args.hidden;
    s.window = zp_window_create(&desc);
    if (!s.window) {
        zp_message_box("Project Zohar", "The window could not be created.", true);
        return Z_EXIT_ERROR;
    }
    int drawable_w = 0, drawable_h = 0;
    zp_window_get_drawable(s.window, &drawable_w, &drawable_h, nullptr);
    ZpNativeHandle native = {};
    bool has_surface = zp_window_native_handle(s.window, &native) == Z_OK;
    ZrContextDesc render_desc = {};
    render_desc.window = has_surface ? &native : nullptr;
    render_desc.window_width = drawable_w;
    render_desc.window_height = drawable_h;
    render_desc.backend = zcfg_get_int(opt_backend);
    s.render = zr_context_create(&render_desc);
    if (!s.render && render_desc.backend != ZR_GPU_BACKEND_DEFAULT) {
        zlog_write(s.log, ZLOG_WARN, "backend '%s' is not available, using the default",
                   kBackends[render_desc.backend]);
        render_desc.backend = ZR_GPU_BACKEND_DEFAULT;
        s.render = zr_context_create(&render_desc);
    }
    if (!s.render) {
        zp_message_box("Project Zohar", "No usable graphics device was found.", true);
        return Z_EXIT_ERROR;
    }
    ZrPresentOptions present = {zcfg_get_int(opt_scale), zcfg_get_bool(opt_filter), zcfg_get_bool(opt_vsync)};
    zr_context_set_present(s.render, &present);
    if (has_surface) {
        s.overlay = zdbg_overlay_create(s.window, zr_context_gpu(s.render));
        zdbg_overlay_set_visible(s.overlay, args.overlay);
    }
    zi_init();
    if (!args.replay.empty()) {
        int result = zi_replay_start(args.replay.c_str());
        if (result != Z_OK) {
            zlog_write(s.log, ZLOG_ERROR, "the input recording '%s' cannot be played (%d)", args.replay.c_str(),
                       result);
            return Z_EXIT_ERROR;
        }
        zlog_write(s.log, ZLOG_INFO, "playing the input recording '%s'", args.replay.c_str());
    }
    zrt_clock_set_field_period_ns(1000000000000ull / static_cast<uint64_t>(game->discs[0].field_rate_millihertz));

    ZGameRunArgs run = {};
    run.files = files;
    run.config = settings;
    run.render = s.render;
    run.overlay = s.overlay;
    run.service = service;
    run.service_user = &s;
    run.frame_limit = args.frame_limit;
    int reason = game->run(&run);

    /* The game's threads stay parked, so nothing they could touch is torn down except what
     * must reach the disk. The process ends right after. */
    int status = reason;
    if (args.frame_limit > 0) {
        uint64_t errors = zr_gpu_error_count(zr_context_gpu(s.render));
        uint64_t frames = zr_context_frames(s.render);
        zlog_write(s.log, ZLOG_INFO, "limited run: %llu frames, %llu graphics errors",
                   static_cast<unsigned long long>(frames), static_cast<unsigned long long>(errors));
        if (errors != 0 || frames < static_cast<uint64_t>(args.frame_limit))
            status = Z_EXIT_ERROR;
    }
    if (!settings_path.empty())
        zcfg_save(settings, settings_path.c_str());
    return status;
}
