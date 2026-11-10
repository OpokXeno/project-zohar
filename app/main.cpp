/* Program entry. For now it opens a window, lists the displays and folders
 * and runs an empty frame loop. The launcher and the game sessions arrive
 * with later modules. */
#include "zohar/zcfg.h"
#include "zohar/zlog.h"
#include "zohar/zp.h"

#include <cstdio>
#include <cstring>
#include <string>

static const char *const kWindowModes[] = {"windowed", "borderless", "exclusive"};

int main(int argc, char **argv) {
    zlog_add_console_sink();
    int log = zlog_channel("app");

    bool smoke_test = false;
    for (int i = 1; i < argc; i++) {
        if (!std::strcmp(argv[i], "--smoke-test"))
            smoke_test = true;
        else if (!std::strcmp(argv[i], "--data-dir") && i + 1 < argc)
            zp_set_data_root(argv[++i]);
    }

    if (zp_init("zohar") != Z_OK) {
        zlog_write(log, ZLOG_ERROR, "the platform layer did not start");
        return 1;
    }

    ZcfgRegistry *settings = zcfg_registry_create();
    ZcfgOption *opt_mode = zcfg_register_enum(settings, "video.window_mode", ZP_WINDOWED, kWindowModes, 3, nullptr);
    ZcfgOption *opt_width = zcfg_register_int(settings, "video.window_width", 1280, 320, 16384, nullptr);
    ZcfgOption *opt_height = zcfg_register_int(settings, "video.window_height", 896, 224, 16384, nullptr);
    ZcfgOption *opt_display = zcfg_register_int(settings, "video.display", -1, -1, 63, nullptr);

    char folder[1024];
    std::string settings_path;
    if (zp_path(ZP_PATH_CONFIG, folder, sizeof(folder)) == Z_OK) {
        settings_path = std::string(folder) + "settings.toml";
        zcfg_load(settings, settings_path.c_str());
        zlog_write(log, ZLOG_INFO, "settings: %s%s", settings_path.c_str(), zp_is_portable() ? " (portable)" : "");
    }

    ZpDisplayInfo displays[16];
    int display_count = zp_display_list(displays, 16);
    for (int i = 0; i < display_count && i < 16; i++)
        zlog_write(log, ZLOG_INFO, "display %d: %s %dx%d %.3f Hz scale %.2f, %d modes", i, displays[i].name,
                   displays[i].width, displays[i].height, displays[i].refresh_millihertz / 1000.0,
                   static_cast<double>(displays[i].content_scale), displays[i].mode_count);

    ZpWindowDesc desc = {};
    desc.title = "Project Zohar";
    desc.width = zcfg_get_int(opt_width);
    desc.height = zcfg_get_int(opt_height);
    desc.mode = zcfg_get_int(opt_mode);
    desc.display = zcfg_get_int(opt_display);
    desc.hidden = smoke_test;
    ZpWindow *window = zp_window_create(&desc);
    if (!window) {
        zp_message_box("Project Zohar", "The window could not be created.", true);
        return 1;
    }

    bool running = true;
    int frames = 0;
    const uint64_t frame_ns = 1001000000000ull / 30000ull; /* 29.97 frames per second */
    uint64_t next = zp_time_ns();
    while (running) {
        ZpEvent event;
        while (zp_poll_event(&event)) {
            if (event.type == ZP_EVENT_QUIT)
                running = false;
            /* F11 walks through the three window modes. Scancode 68 is F11. */
            if (event.type == ZP_EVENT_KEY_DOWN && event.a == 68 && !event.b) {
                int mode = (zp_window_get_mode(window) + 1) % 3;
                int set = zp_window_set_mode(window, mode, -1, 0, 0, 0);
                zcfg_set_int(opt_mode, set);
                zlog_write(log, ZLOG_INFO, "window mode asked %s, set %s", kWindowModes[mode], kWindowModes[set]);
            }
        }
        next += frame_ns;
        zp_sleep_until_ns(next);
        if (smoke_test && ++frames >= 3)
            running = false;
    }

    if (!settings_path.empty())
        zcfg_save(settings, settings_path.c_str());
    zp_window_destroy(window);
    zcfg_registry_destroy(settings);
    zp_shutdown();
    return 0;
}
