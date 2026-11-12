/* The render thread as a session uses it: a game thread builds and submits frames, taking
 * turns with the main thread (zrt_coop), whose turn reads the picture, changes the overlay and
 * its textures on the device, resizes the window and takes the present intervals. Every
 * picture read in a turn must be that of the frame submitted last, byte for byte the same as
 * without the thread, also with the game's float mode (round toward zero, flush to zero) on
 * the game thread. Images are updated and destroyed while the frame before is still in flight.
 * A hidden window gives the present path when the system has one. Built under the thread
 * sanitizer, this is the check for data races between the two sides. */
#include "zohar/zlog.h"
#include "zohar/zp.h"
#include "zohar/zr.h"
#include "zohar/zrt.h"
#include "ztest.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

namespace {

const int kFrames = 90;

ZrContext *ctx = nullptr;
int backend = ZR_GPU_BACKEND_DEFAULT;
ZpWindow *window = nullptr;
std::vector<uint64_t> hashes;      /* the picture after each frame, in order */
std::vector<uint8_t> pixels(ZR_GAME_WIDTH * ZR_GAME_HEIGHT * 4);
int frame_index = 0;
ZrImage *image = nullptr;
ZrGpuTexture *overlay_texture = nullptr;
std::vector<ZrGpuUiVertex> overlay_vertices;
std::vector<uint32_t> overlay_indices;
std::vector<ZrGpuUiCommand> overlay_commands;
uint64_t intervals_taken = 0;
int window_reads = 0;

uint32_t rgba(int r, int g, int b, int a) {
    return static_cast<uint32_t>(r) | (static_cast<uint32_t>(g) << 8) | (static_cast<uint32_t>(b) << 16) |
           (static_cast<uint32_t>(a) << 24);
}

void sprite(ZrFrame *f, int x0, int y0, int x1, int y1, uint32_t color) {
    Zr2dVertex corners[2] = {{x0 * 16, y0 * 16, 0, color, 0, 0, 1, 255}, {x1 * 16, y1 * 16, 0, color, 1, 1, 1, 255}};
    zr_2d_sprite(f, corners);
}

uint64_t fnv(const std::vector<uint8_t> &bytes) {
    uint64_t h = 1469598103934665603ull;
    for (uint8_t b : bytes)
        h = (h ^ b) * 1099511628211ull;
    return h;
}

/* One frame of the game side: a clear with a color that the float mode can round, sprites,
 * and an image that is rewritten every frame and replaced every seventh frame, its old self
 * destroyed while the frame before, which drew it, may still be in flight. */
void build_and_submit(int i) {
    ZrFrame *f = zr_frame_begin(ctx);
    if (i % 5 == 0)
        zr_clear(f, 1, 1, rgba(i * 3 % 256, 77, 200 - i, 0));
    ZrState state;
    zr_state_default(&state);
    state.blend = ZR_BLEND_NORMAL;
    zr_2d_set_state(f, &state);
    sprite(f, (i * 7) % 480, (i * 5) % 400, (i * 7) % 480 + 24, (i * 5) % 400 + 24, rgba(255 - i, i * 2, 90, 77));
    if (!image || i % 7 == 0) {
        zr_image_destroy(image);
        image = zr_image_create(ctx, 8, 8);
    }
    uint8_t texels[8 * 8 * 4];
    for (int t = 0; t < 8 * 8; t++) {
        texels[t * 4 + 0] = static_cast<uint8_t>(i * 11 + t);
        texels[t * 4 + 1] = static_cast<uint8_t>(t * 3);
        texels[t * 4 + 2] = static_cast<uint8_t>(255 - i);
        texels[t * 4 + 3] = 128;
    }
    zr_image_update(image, texels);
    zr_state_default(&state);
    state.texture.kind = ZR_TEXTURE_IMAGE;
    state.texture.image = image;
    zr_2d_set_state(f, &state);
    Zr2dVertex corners[2] = {{(i % 40) * 160, 300 * 16, 0, rgba(128, 128, 128, 128), 0, 0, 1, 255},
                             {(i % 40) * 160 + 64 * 16, 364 * 16, 0, rgba(128, 128, 128, 128), 1, 1, 1, 255}};
    zr_2d_sprite(f, corners);
    zr_frame_submit(f);
}

/* The main thread's turn after frame i, as the session's service: the picture, the overlay,
 * the window. */
void main_turn(int i) {
    ZTEST_CHECK_EQ(zr_context_submitted(ctx), static_cast<uint64_t>(i + 1));
    ZTEST_CHECK_EQ(zr_target_read(ctx, 0, 0, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, pixels.data()), Z_OK);
    ZTEST_CHECK_EQ(zr_context_frames(ctx), static_cast<uint64_t>(i + 1)); /* the read waited for it */
    hashes.push_back(fnv(pixels));
    if (!window)
        return;
    /* A new overlay texture every third turn: created and written on the device with the render
     * thread idle, the list naming it handed over, and the old texture freed. */
    if (i % 3 == 0) {
        zr_context_finish(ctx);
        ZrGpuDevice *gpu = zr_context_gpu(ctx);
        ZrGpuTexture *texture = zr_gpu_texture_create(gpu, 4, 4, ZR_GPU_FORMAT_RGBA8,
                                                      ZR_GPU_USAGE_SAMPLED | ZR_GPU_USAGE_COPY_DEST);
        uint8_t white[4 * 4 * 4];
        std::memset(white, 200 + i % 50, sizeof(white));
        zr_gpu_texture_write(gpu, texture, 0, 0, 4, 4, white);
        float x = static_cast<float>(10 + i);
        overlay_vertices = {{x, 10, 0, 0, 0xffffffffu}, {x + 100, 10, 1, 0, 0xffffffffu},
                            {x + 100, 60, 1, 1, 0xffffffffu}, {x, 60, 0, 1, 0xffffffffu}};
        overlay_indices = {0, 1, 2, 0, 2, 3};
        ZrGpuUiCommand command = {};
        command.texture = texture;
        command.index_count = 6;
        command.clip_w = 4096;
        command.clip_h = 4096;
        overlay_commands = {command};
        ZrGpuUiList list = {overlay_vertices.data(), static_cast<uint32_t>(overlay_vertices.size()),
                            overlay_indices.data(),  static_cast<uint32_t>(overlay_indices.size()),
                            overlay_commands.data(), static_cast<uint32_t>(overlay_commands.size())};
        zr_context_set_overlay(ctx, &list);
        if (overlay_texture)
            zr_gpu_texture_destroy(gpu, overlay_texture);
        overlay_texture = texture;
    }
    if (i % 4 == 2)
        zr_context_set_overlay(ctx, nullptr);
    if (i % 25 == 24)
        zr_context_resize(ctx, i % 2 ? 640 : 800, i % 2 ? 480 : 600);
    uint32_t intervals[64];
    int n;
    while ((n = zr_context_take_present_intervals(ctx, intervals, 64)) > 0)
        intervals_taken += static_cast<uint64_t>(n);
    if (i % 30 == 29) {
        int w = 0, h = 0;
        if (zr_context_read_window(ctx, &w, &h, nullptr) == Z_OK && w > 0 && h > 0) {
            std::vector<uint8_t> shown(static_cast<size_t>(w) * h * 4);
            ZTEST_CHECK_EQ(zr_context_read_window(ctx, &w, &h, shown.data()), Z_OK);
            window_reads++;
        }
    }
}

void game_entry() {
    for (frame_index = 0; frame_index < kFrames; frame_index++) {
        build_and_submit(frame_index);
        zrt_coop_yield(); /* the main thread's turn comes now */
    }
    zrt_coop_request_exit(0);
}

void coop_main_turn(void *) {
    main_turn(frame_index);
}

ZrContext *make_context(bool threaded) {
    ZrContextDesc desc = {};
    ZpNativeHandle native = {};
    if (window && zp_window_native_handle(window, &native) == Z_OK) {
        desc.window = &native;
        zp_window_get_drawable(window, &desc.window_width, &desc.window_height, nullptr);
    } else {
        desc.window_width = 640;
        desc.window_height = 480;
    }
    desc.threaded = threaded;
    desc.backend = backend;
    return zr_context_create(&desc);
}

void reset_run() {
    hashes.clear();
    image = nullptr;
    overlay_texture = nullptr;
}

void end_run() {
    zr_context_finish(ctx);
    zr_context_set_overlay(ctx, nullptr);
    if (overlay_texture)
        zr_gpu_texture_destroy(zr_context_gpu(ctx), overlay_texture);
    zr_image_destroy(image);
    zr_frame_submit(zr_frame_begin(ctx));
    ZTEST_CHECK_EQ(zr_gpu_error_count(zr_context_gpu(ctx)), 0);
    zr_context_destroy(ctx);
    ctx = nullptr;
}

} // namespace

int main(int argc, char **argv) {
    zlog_add_console_sink();
    /* The backend from the first argument: default, vulkan or gl. */
    const std::string name = argc > 1 ? argv[1] : "default";
    backend = name == "gl" ? ZR_GPU_BACKEND_GL : name == "vulkan" ? ZR_GPU_BACKEND_VULKAN : ZR_GPU_BACKEND_DEFAULT;
    /* No window for the GL backend: on Wayland a hidden window is never shown, and a GL swap
     * that waits for the display can wait for it for ever. */
    if (backend != ZR_GPU_BACKEND_GL && zp_init("test_zr_render_thread") == Z_OK) {
        ZpWindowDesc desc = {};
        desc.title = "render thread";
        desc.width = 640;
        desc.height = 480;
        desc.display = -1;
        desc.hidden = true;
        window = zp_window_create(&desc);
    }
    std::printf("%s\n", window ? "with a hidden window" : "without a window");

    /* ---- Without the thread, the frames and turns in order on a thread in the game's float mode ---- */
    ctx = make_context(false);
    if (!ctx) {
        std::printf("no graphics device, skipped\n");
        return 77;
    }
    reset_run();
    std::thread reference([] {
        zrt_float_mode_enter();
        for (int i = 0; i < kFrames; i++) {
            build_and_submit(i);
            main_turn(i);
        }
    });
    reference.join();
    std::vector<uint64_t> expected = hashes;
    ZTEST_CHECK_EQ(zr_context_threaded(ctx), 0);
    end_run();

    /* ---- With the thread, the game on a cooperative thread taking turns with this one ---- */
    ctx = make_context(true);
    ZTEST_CHECK(ctx != nullptr);
    if (!ctx)
        ZTEST_END();
    ZTEST_CHECK_EQ(zr_context_threaded(ctx), 1);
    reset_run();
    intervals_taken = 0;
    void (*const entries[1])(void) = {game_entry};
    const size_t stacks[1] = {0};
    ZrtCoop *coop = zrt_coop_create(1, entries, stacks);
    zrt_coop_set_main_turn(coop, coop_main_turn, nullptr);
    zrt_coop_run(coop);
    ZTEST_CHECK_EQ(hashes.size(), expected.size());
    int differing = 0;
    for (size_t i = 0; i < hashes.size() && i < expected.size(); i++) {
        if (hashes[i] != expected[i]) {
            if (differing == 0)
                std::fprintf(stderr, "the picture after frame %zu differs from the one without the thread\n", i);
            differing++;
        }
    }
    ZTEST_CHECK_EQ(differing, 0);
    if (window) {
        ZTEST_CHECK(intervals_taken > 0);
        ZTEST_CHECK(window_reads > 0);
    }
    std::printf("%zu pictures compared, %llu present intervals, %d window reads\n", hashes.size(),
                static_cast<unsigned long long>(intervals_taken), window_reads);
    end_run();
    ZTEST_END();
}
