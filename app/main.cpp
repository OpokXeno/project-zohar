/* Program entry. For now it opens a window, draws a test picture into a game-sized
 * target and presents it with the debug overlay. The launcher and the game sessions
 * arrive with later modules. */
#include "zohar/zcfg.h"
#include "zohar/zdbg.h"
#include "zohar/zlog.h"
#include "zohar/zp.h"
#include "zohar/zr_gpu.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

static const char *const kWindowModes[] = {"windowed", "borderless", "exclusive"};
static const char *const kBackends[] = {"default", "vulkan", "opengl", "metal", "dx12"};
static const int kGameWidth = 512, kGameHeight = 448;
static const int kScancodeF1 = 58, kScancodeF11 = 68;

/* The largest 4:3 rectangle centred in the window. */
static void fit_picture(int window_w, int window_h, ZrGpuPresentDesc *desc) {
    int w = window_w, h = window_w * 3 / 4;
    if (h > window_h) {
        h = window_h;
        w = window_h * 4 / 3;
    }
    desc->dest_x = (window_w - w) / 2;
    desc->dest_y = (window_h - h) / 2;
    desc->dest_w = w;
    desc->dest_h = h;
}

static void draw_test_picture(ZrGpuDevice *gpu, ZrGpuTexture *target, ZrGpuTexture *depth, int frame) {
    ZrGpuClear clear = {true, true, true, 0.02f, 0.02f, 0.06f, 0.0f, 0, 0};
    zr_gpu_pass_begin(gpu, target, depth, &clear);
    ZrGpuPipelineDesc opaque = {};
    opaque.color_mask = ZR_COLOR_MASK_RGB | ZR_COLOR_MASK_ALPHA;
    opaque.has_depth = 1;
    ZrGpuPipelineDesc additive = opaque;
    additive.blend_enable = 1;
    additive.blend_a = ZR_BLEND_CS;
    additive.blend_b = ZR_BLEND_ZERO;
    additive.blend_c = ZR_BLEND_AS;
    additive.blend_d = ZR_BLEND_CD;
    std::vector<ZrGpuVertex> v;
    auto quad = [&](float x0, float y0, float x1, float y1, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
        ZrGpuVertex c[4] = {{x0, y0, 0, 1, 0, 0, r, g, b, a, 1},
                            {x1, y0, 0, 1, 0, 0, r, g, b, a, 1},
                            {x0, y1, 0, 1, 0, 0, r, g, b, a, 1},
                            {x1, y1, 0, 1, 0, 0, r, g, b, a, 1}};
        for (int i : {0, 1, 2, 2, 1, 3})
            v.push_back(c[i]);
    };
    /* Color bars and a moving additive square. */
    static const uint8_t bars[8][3] = {{255, 255, 255}, {255, 255, 0}, {0, 255, 255}, {0, 255, 0},
                                       {255, 0, 255},   {255, 0, 0},   {0, 0, 255},   {32, 32, 32}};
    for (int i = 0; i < 8; i++)
        quad(i * 64.0f, 64, (i + 1) * 64.0f, 384, bars[i][0], bars[i][1], bars[i][2], 128);
    uint32_t first = zr_gpu_vertices(gpu, v.data(), static_cast<uint32_t>(v.size()));
    zr_gpu_draw(gpu, zr_gpu_pipeline_get(gpu, &opaque), nullptr, 0, first, static_cast<uint32_t>(v.size()), nullptr);
    v.clear();
    float x = 224.0f + 200.0f * std::sin(static_cast<float>(frame) * 0.03f);
    quad(x, 192, x + 64, 256, 128, 128, 128, 64);
    first = zr_gpu_vertices(gpu, v.data(), static_cast<uint32_t>(v.size()));
    zr_gpu_draw(gpu, zr_gpu_pipeline_get(gpu, &additive), nullptr, 0, first, static_cast<uint32_t>(v.size()), nullptr);
    zr_gpu_pass_end(gpu);
}

int main(int argc, char **argv) {
    zlog_add_console_sink();
    int log = zlog_channel("app");

    bool smoke_test = false, show_overlay = false;
    int frame_limit = 0;
    const char *backend_override = nullptr;
    for (int i = 1; i < argc; i++) {
        if (!std::strcmp(argv[i], "--smoke-test"))
            smoke_test = true;
        else if (!std::strcmp(argv[i], "--overlay"))
            show_overlay = true;
        else if (!std::strcmp(argv[i], "--frames") && i + 1 < argc)
            frame_limit = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--backend") && i + 1 < argc)
            backend_override = argv[++i];
        else if (!std::strcmp(argv[i], "--data-dir") && i + 1 < argc)
            zp_set_data_root(argv[++i]);
    }

    if (zp_init("zohar") != Z_OK) {
        zlog_write(log, ZLOG_ERROR, "the platform layer did not start");
        return 1;
    }

    ZcfgRegistry *settings = zcfg_registry_create();
    ZcfgMeta restart = {nullptr, ZCFG_APPLY_RESTART};
    ZcfgOption *opt_mode = zcfg_register_enum(settings, "video.window_mode", ZP_WINDOWED, kWindowModes, 3, nullptr);
    ZcfgOption *opt_width = zcfg_register_int(settings, "video.window_width", 1280, 320, 16384, nullptr);
    ZcfgOption *opt_height = zcfg_register_int(settings, "video.window_height", 960, 240, 16384, nullptr);
    ZcfgOption *opt_display = zcfg_register_int(settings, "video.display", -1, -1, 63, nullptr);
    ZcfgOption *opt_backend = zcfg_register_enum(settings, "video.backend", 0, kBackends, 5, &restart);
    ZcfgOption *opt_vsync = zcfg_register_bool(settings, "video.vsync", true, nullptr);
    ZcfgOption *opt_filter = zcfg_register_bool(settings, "video.linear_filter", true, nullptr);

    char folder[1024];
    std::string settings_path;
    if (zp_path(ZP_PATH_CONFIG, folder, sizeof(folder)) == Z_OK) {
        settings_path = std::string(folder) + "settings.toml";
        zcfg_load(settings, settings_path.c_str());
        zlog_write(log, ZLOG_INFO, "settings: %s%s", settings_path.c_str(), zp_is_portable() ? " (portable)" : "");
    }

    if (backend_override && zcfg_set_from_text(opt_backend, backend_override) != Z_OK)
        zlog_write(log, ZLOG_WARN, "unknown backend '%s'", backend_override);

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

    int drawable_w = 0, drawable_h = 0;
    zp_window_get_drawable(window, &drawable_w, &drawable_h, nullptr);
    ZpNativeHandle native = {};
    bool has_surface = zp_window_native_handle(window, &native) == Z_OK;
    ZrGpuDevice *gpu =
        zr_gpu_create(has_surface ? &native : nullptr, drawable_w, drawable_h, zcfg_get_int(opt_backend));
    if (!gpu && zcfg_get_int(opt_backend) != ZR_GPU_BACKEND_DEFAULT) {
        zlog_write(log, ZLOG_WARN, "backend '%s' is not available, using the default",
                   kBackends[zcfg_get_int(opt_backend)]);
        gpu = zr_gpu_create(has_surface ? &native : nullptr, drawable_w, drawable_h, ZR_GPU_BACKEND_DEFAULT);
    }
    if (!gpu) {
        zp_message_box("Project Zohar", "No usable graphics device was found.", true);
        return 1;
    }
    zr_gpu_set_vsync(gpu, zcfg_get_bool(opt_vsync));
    ZrGpuTexture *target = zr_gpu_texture_create(gpu, kGameWidth, kGameHeight, ZR_GPU_FORMAT_RGBA8,
                                                 ZR_GPU_USAGE_TARGET | ZR_GPU_USAGE_SAMPLED | ZR_GPU_USAGE_COPY_SOURCE);
    ZrGpuTexture *depth =
        zr_gpu_texture_create(gpu, kGameWidth, kGameHeight, ZR_GPU_FORMAT_DEPTH24_STENCIL8, ZR_GPU_USAGE_TARGET);
    ZdbgOverlay *overlay = has_surface ? zdbg_overlay_create(window, gpu) : nullptr;
    if (overlay && show_overlay)
        zdbg_overlay_set_visible(overlay, true);
    if (smoke_test && frame_limit == 0)
        frame_limit = 3;

    bool running = true;
    int frames = 0;
    const uint64_t frame_ns = 1001000000000ull / 30000ull; /* 29.97 frames per second */
    uint64_t next = zp_time_ns();
    uint64_t last_present = next;
    while (running) {
        uint64_t frame_start = zp_time_ns();
        ZpEvent event;
        while (zp_poll_event(&event)) {
            if (overlay && zdbg_overlay_event(overlay, &event))
                continue;
            if (event.type == ZP_EVENT_QUIT)
                running = false;
            if (event.type == ZP_EVENT_RESIZED) {
                drawable_w = event.a;
                drawable_h = event.b;
                zr_gpu_resize(gpu, drawable_w, drawable_h);
            }
            if (event.type == ZP_EVENT_KEY_DOWN && !event.b) {
                if (event.a == kScancodeF11) {
                    int mode = (zp_window_get_mode(window) + 1) % 3;
                    int set = zp_window_set_mode(window, mode, -1, 0, 0, 0);
                    zcfg_set_int(opt_mode, set);
                    zlog_write(log, ZLOG_INFO, "window mode asked %s, set %s", kWindowModes[mode], kWindowModes[set]);
                } else if (event.a == kScancodeF1 && overlay) {
                    zdbg_overlay_set_visible(overlay, !zdbg_overlay_visible(overlay));
                }
            }
        }

        draw_test_picture(gpu, target, depth, frames);
        ZrGpuPresentDesc present = {};
        present.filter = zcfg_get_bool(opt_filter) ? ZR_PRESENT_LINEAR : ZR_PRESENT_NEAREST;
        fit_picture(drawable_w, drawable_h, &present);
        present.ui = overlay ? zdbg_overlay_build(overlay) : nullptr;
        uint64_t work_done = zp_time_ns();
        zr_gpu_present(gpu, target, &present);
        uint64_t now = zp_time_ns();
        if (overlay)
            zdbg_frame_stats_add(overlay, now - last_present, work_done - frame_start);
        last_present = now;

        /* The frame clock: sleep to the next tick, and start over after a long stall. */
        next += frame_ns;
        if (now > next + frame_ns * 4)
            next = now;
        zp_sleep_until_ns(next);
        frames++;
        if (frame_limit > 0 && frames >= frame_limit)
            running = false;
    }

    if (frame_limit > 0) {
        /* A limited run checks itself: the white bar's pixel is white and nothing reported an error. */
        uint8_t pixel[4] = {};
        int result = zr_gpu_read(gpu, target, 32, 100, 1, 1, pixel);
        uint64_t errors = zr_gpu_error_count(gpu);
        if (result != Z_OK || pixel[0] != 255 || pixel[1] != 255 || pixel[2] != 255 || errors != 0) {
            zlog_write(log, ZLOG_ERROR, "self check failed: read %d, pixel %d %d %d, %llu graphics errors", result,
                       pixel[0], pixel[1], pixel[2], static_cast<unsigned long long>(errors));
            return 1;
        }
    }

    if (!settings_path.empty())
        zcfg_save(settings, settings_path.c_str());
    zdbg_overlay_destroy(overlay);
    zr_gpu_texture_destroy(gpu, target);
    zr_gpu_texture_destroy(gpu, depth);
    zr_gpu_destroy(gpu);
    zp_window_destroy(window);
    zcfg_registry_destroy(settings);
    zp_shutdown();
    return 0;
}
