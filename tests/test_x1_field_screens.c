/* The screens of the field loop against the converted data: the pause prompt of a skipped
 * event, the pause shade, the defocus effects, a stage background and the game over screen.
 *
 * A known picture (colored bars with a white grid) is drawn into each frame first, then the
 * screen is drawn through the game's own entry points and the frame is stepped with the
 * render thread's step, which flushes the text queue and runs the defocus as its final
 * callback. The finished frame is read back and checked where each screen draws and where it
 * must leave the picture alone. Pictures are written to PICTURE_FOLDER for looking at.
 * Exit code 77 means that the packs or a graphics device are not there. */
#include "shared.h"
#include "main/game_bg_draw_type.h"
#include "main/game_defocus.h"
#include "main/game_loop_state.h"
#include "main/game_over.h"
#include "main/game_snap_shot.h"
#include "main/xgl_jpeg.h"
#include "main/game_pause_disp.h"
#include "x1_text.h"
#include "main/act_1.h"
#include "main/game_radar.h"
#include "main/save_block.h"
#include "main/xgl_cd.h"
#include "main/xgl_font.h"
#include "main/xgl_render.h"
#include "main/xgl_thread.h"
#include "x1_files.h"
#include "x1_font.h"
#include "x1_frame.h"
#include "x1_nml.h"
#include "x1_picture.h"
#include "zohar/zfs.h"
#include "zohar/zlog.h"
#include "zohar/zmem.h"
#include "zohar/zr.h"
#include "zohar/zrt.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC
#include "stb_image_write.h"

#include <stdlib.h>
#include <sys/stat.h>

#undef printf

#define MAIN_PACK "/home/pc/project-zohar/out/x1/main.zpk"
#ifndef RENDER_PACK
#define RENDER_PACK "/home/pc/project-zohar/out/x1/render.zpk"
#endif
#define PICTURE_FOLDER "/tmp/claude-1000/screens-check"
#define W ZR_GAME_WIDTH
#define H ZR_GAME_HEIGHT

void x1_xglRenderDispOn(void);
void x1_xglRenderClearFrame(void);
void x1_xglRenderClearColor(unsigned int color);
void x1_PauseMenu(void);
extern unsigned char x1_SnapDrawCreditFlag;
extern unsigned char x1_SaveData[];
unsigned char *x1_WindowTexAddrGet(int texture_slot);

/* The model library is not flushed here: its direct draws (the radar's) are drawn where they
 * are queued, and their records live in a buffer of the test. */
void x1_nmlModelDirectDraw(int mode, void (*draw)(void *user), void *user) {
    (void)mode;
    draw(user);
}
void *x1_nml_frame_alloc(size_t size) {
    static _Alignas(16) unsigned char buffer[64 * 1024];
    return size <= sizeof(buffer) ? buffer : 0;
}
int x1_GameDiskChange(int disk_number);

static int failures;
#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            failures++;                                                                                                \
            fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #condition);                              \
        }                                                                                                              \
    } while (0)

static ZrContext *context;
static unsigned char background[W * H * 4];
static unsigned char pixels[W * H * 4];
static ZrImage *background_image;
static int frames;

/* ---- Stand-ins for the parts of the game that are not ported or not wanted here ---- */
void x1_sefDrawEffect3D(void) {}
void x1_nmlModelFlush(void) {}
void x1_nmlModelFlushClear(void) {}
void x1_nmlModelConstruct(void) {}
int x1_nmlModelIsBackBufferRequest(void) {
    return 0;
}
int x1_nmlModelSendPacketChangeSignal(void) {
    return 0;
}
void x1_xglPacketInterpolate(void) {}
XglPacket *x1_xglPacketGetCurrent(void) {
    return 0;
}
void x1_xglSendSePacket(void) {}
void x1_xglPadRead(void) {}
void x1_xglPadInitial(void) {}
__attribute__((weak)) void x1_Logo(void) {}
__attribute__((weak)) int x1_WindowTexLoad(unsigned char *buffer, unsigned int request) {
    (void)buffer;
    (void)request;
    return 0;
}
/* The game over stream: nothing is played. Each call of the stream's main step is one frame
 * of the game over screen, which the test reads at chosen frames. */
static int stream_steps;
static void game_over_frame(int step);
void x1_xglSoundStreamOpenVagStereoParam(int stream, const char *source, int pitch, int volume) {
    (void)stream;
    (void)source;
    (void)pitch;
    (void)volume;
}
int x1_xglSoundStreamMain(void) {
    game_over_frame(++stream_steps);
    return -1;
}
void x1_xglSoundStreamStop(int stream) {
    (void)stream;
}
void x1_SsdSetVagStreamVolume(int channel, int volume, int ticks) {
    (void)channel;
    (void)volume;
    (void)ticks;
}

/* ---- The known picture ---- */
static const unsigned char bar_colors[8][3] = {{200, 40, 40},  {40, 200, 40},  {40, 40, 200}, {200, 200, 40},
                                               {40, 200, 200}, {200, 40, 200}, {120, 120, 120}, {230, 150, 60}};

static void make_background(void) {
    int x, y;
    for (y = 0; y < H; y++) {
        for (x = 0; x < W; x++) {
            unsigned char *p = &background[(y * W + x) * 4];
            const unsigned char *bar = bar_colors[x / 64];
            int grid = (x % 32) == 16 || (y % 32) == 16;
            p[0] = grid ? 255 : bar[0];
            p[1] = grid ? 255 : bar[1];
            p[2] = grid ? 255 : bar[2];
            p[3] = 0x80;
        }
    }
}

static const unsigned char *bg_at(int x, int y) {
    return &background[(y * W + x) * 4];
}
static const unsigned char *px_at(int x, int y) {
    return &pixels[(y * W + x) * 4];
}

/* Draws the known picture into the frame being built. */
static void draw_background(void) {
    if (background_image == 0) {
        background_image = x1_picture_image(background, W, H);
        zr_image_update(background_image, background);
    }
    x1_picture_draw(background_image, 0, 0, W, H, 0, 0);
}

static void read_frame(void) {
    CHECK(zr_target_read(context, 0, 0, W, H, pixels) == 0);
}

static void write_picture(const char *name) {
    static unsigned char rgb[W * H * 3];
    char path[256];
    int i;
    for (i = 0; i < W * H; i++)
        memcpy(&rgb[i * 3], &pixels[i * 4], 3);
    mkdir(PICTURE_FOLDER, 0755);
    snprintf(path, sizeof(path), PICTURE_FOLDER "/%s", name);
    if (stbi_write_png(path, W, H, 3, rgb, W * 3))
        printf("picture: %s\n", path);
}

static int near(int a, int b, int tolerance) {
    return abs(a - b) <= tolerance;
}

/* The pixel is the background's times scale (1.0 = 128), within tolerance. */
static int scaled(int x, int y, int scale, int tolerance) {
    const unsigned char *p = px_at(x, y), *b = bg_at(x, y);
    int c;
    for (c = 0; c < 3; c++)
        if (!near(p[c], b[c] * scale / 128, tolerance))
            return 0;
    return 1;
}

/* Pixels of a rectangle that differ from the background's times scale. */
static int changed(int x0, int y0, int x1, int y1, int scale) {
    int x, y, count = 0;
    for (y = y0; y < y1; y++)
        for (x = x0; x < x1; x++)
            count += !scaled(x, y, scale, 4);
    return count;
}

/* Bright pixels (text) in a rectangle. */
static int bright(int x0, int y0, int x1, int y1) {
    int x, y, count = 0;
    for (y = y0; y < y1; y++)
        for (x = x0; x < x1; x++) {
            const unsigned char *p = px_at(x, y);
            count += p[0] > 170 && p[1] > 170 && p[2] > 170;
        }
    return count;
}

/* One frame: the known picture, then the screen, then the render thread's step. */
static void step(void (*screen)(void)) {
    draw_background();
    if (screen)
        screen();
    x1_xglSleep();
    frames++;
}

/* ---- The pause screens ---- */
static void check_pause(void) {
    int count;

    step(0);
    step(0);
    read_frame();
    write_picture("00-background.png");
    CHECK(changed(0, 0, W, H, 128) == 0);

    /* The event pause: the shade over everything, the caption and the two button lines. */
    step(x1_GamePauseDispEvent);
    read_frame();
    write_picture("01-pause-event.png");
    /* Away from the text the picture keeps half its brightness. */
    CHECK(scaled(10, 10, 64, 4));
    CHECK(scaled(500, 440, 64, 4));
    CHECK(scaled(100, 150, 64, 4));
    CHECK(changed(0, 0, W, 190, 64) == 0);
    CHECK(changed(0, 320, W, H, 64) == 0);
    /* The text lies in its rows, centred. */
    count = bright(200, 195, 312, 225);
    printf("pause caption: %d bright pixels\n", count);
    CHECK(count > 100);
    count = bright(100, 250, 412, 280);
    printf("skip line: %d bright pixels\n", count);
    CHECK(count > 300);
    count = bright(100, 282, 412, 312);
    printf("cancel line: %d bright pixels\n", count);
    CHECK(count > 300);
    CHECK(bright(0, 195, 100, 312) == 0);

    /* The shade alone. */
    step(x1_GamePauseDispBG);
    read_frame();
    write_picture("02-pause-bg.png");
    CHECK(changed(0, 0, W, H, 64) == 0);

    /* The pause menu's screen mode: the shade from the text queue and the direct one. */
    x1_GameLoopState.debug_menu.fields.page = 0;
    step(x1_PauseMenu);
    read_frame();
    write_picture("03-pause-menu.png");
    CHECK(scaled(10, 10, 32, 4));
    CHECK(bright(200, 195, 312, 225) > 100);
}

/* ---- The credit of a snapshot and the radar ---- */
static struct RadarOrigin radar_origin = {100, 100, 0x100000, 128, 128, 128, 128};

static void radar_screen(void) {
    x1_GameRadarDraw(&radar_origin);
}

static void check_credit_and_radar(void) {
    int count;

    /* The window texture read to its buffer, as WindowTexLoad does in the field. */
    CHECK(x1_picture_set_load(x1_WindowTexAddrGet(0), "data\\endou\\cfwin.xtx") > 1);

    /* The credit: texels (256, 27) to (672, 47) of the window texture through its own palette,
     * at the bottom right of the picture, pixels (88, 419) to (504, 439). */
    x1_SnapDrawCreditFlag = 1;
    x1_GameLoopState.debug_menu.fields.page = 100;
    step(x1_PauseMenu);
    read_frame();
    write_picture("05-snapshot-credit.png");
    x1_GameLoopState.debug_menu.fields.page = 0;
    x1_SnapDrawCreditFlag = 0;
    count = changed(88, 419, 504, 440, 128);
    printf("snapshot credit: %d pixels changed\n", count);
    CHECK(count > 1000);
    CHECK(changed(0, 0, W, 418, 128) == 0);
    CHECK(changed(0, 441, W, H, 128) == 0);

    /* The radar at (100, 100): the grid from (107, 107) to (235, 235) and the bars beside it
     * through the other palette, fading in over a few frames. */
    static Actor player;
    x1_SaveData[X1_SAVE_RADAR] = 1;
    x1_GameLoopState.flags |= 0x80000;
    x1_GameLoopState.controlled_actor = &player;
    x1_GameRadarInit();
    for (count = 0; count < 8; count++)
        step(radar_screen);
    read_frame();
    write_picture("06-radar.png");
    count = changed(107, 107, 235, 235, 128);
    printf("radar grid: %d pixels changed\n", count);
    CHECK(count > 4000);
    count = changed(99, 99, 107, 243, 128) + changed(235, 99, 243, 243, 128);
    printf("radar bars: %d pixels changed\n", count);
    CHECK(count > 300);
    CHECK(changed(300, 0, W, H, 128) == 0);
    x1_GameLoopState.flags &= ~0x80000;
    x1_SaveData[X1_SAVE_RADAR] = 0;
}

/* ---- The snapshot thumbnail ---- */
static void check_thumbnail(void) {
    static unsigned char file[64 * 1024];
    static unsigned char decoded[128 * (112 + 16) * 4];
    JpegDecodeControl jpeg;
    unsigned int size;
    int x, y, mismatch = 0;

    /* The last finished frame holds the known picture. */
    step(0);
    size = x1_GameSnapShotSaveThumbnail(50, file);
    printf("thumbnail: %u bytes\n", size);
    CHECK(size > 200 && size < sizeof(file) && file[0] == 0xFF && file[1] == 0xD8);
    memset(&jpeg, 0, sizeof(jpeg));
    jpeg.source = file;
    jpeg.destination = decoded;
    x1_xglJpegDecode(&jpeg);
    CHECK(jpeg.imageLimits.width == 128 && jpeg.imageLimits.height == 112);
    /* Away from the grid lines each pixel has its bar's color. */
    for (y = 1; y < 112; y += 8) {
        for (x = 2; x < 128; x += 16) {
            const unsigned char *p = &decoded[(y * 128 + x) * 4];
            const unsigned char *bar = bar_colors[x * 4 / 64];
            mismatch += !near(p[0], bar[0], 24) || !near(p[1], bar[1], 24) || !near(p[2], bar[2], 24);
        }
    }
    printf("thumbnail: %d samples differ from their bar\n", mismatch);
    CHECK(mismatch == 0);
    {
        static unsigned char rgb[128 * 112 * 3];
        int i;
        for (i = 0; i < 128 * 112; i++)
            memcpy(&rgb[i * 3], &decoded[i * 4], 3);
        stbi_write_png(PICTURE_FOLDER "/04-thumbnail.png", 128, 112, 3, rgb, 128 * 3);
    }
}

/* ---- The defocus ---- */
static void defocus_steps(int count, const char *name) {
    int i;
    for (i = 0; i < count; i++)
        step(0);
    read_frame();
    write_picture(name);
}

static void check_defocus(void) {
    int x, y, mismatch, settings[16];
    const unsigned char *p;

    /* Preset 1: the picture over itself, shifted right then down by the strength, at half
     * alpha. Left of the shift and far from an edge nothing changes; next to a bar edge the
     * colors mix. */
    x1_GameDefocusQuickSet(0, 1, 0x100, 8);
    defocus_steps(1, "10-defocus-1-8.png");
    CHECK(scaled(4, 4, 128, 4));
    CHECK(scaled(40, 100, 128, 6));
    p = px_at(66, 100);
    printf("defocus 1/8 at the edge of the first two bars: %d %d %d\n", p[0], p[1], p[2]);
    CHECK(near(p[0], (200 + 40) / 2, 8) && near(p[1], (40 + 200) / 2, 8));

    x1_GameDefocusQuickSet(0, 1, 0x100, 2);
    defocus_steps(1, "11-defocus-1-2.png");
    p = px_at(65, 100);
    CHECK(near(p[0], (200 + 40) / 2, 8));
    CHECK(scaled(72, 100, 128, 6));

    /* Preset 2: the picture copied into the flip buffer and spread three times. */
    x1_GameDefocusQuickSet(0, 2, 0, 6);
    defocus_steps(1, "12-defocus-2-6.png");
    CHECK(scaled(40, 100, 128, 6));
    p = px_at(67, 100);
    printf("defocus 2/6 next to the edge: %d %d %d\n", p[0], p[1], p[2]);
    CHECK(!near(p[0], 40, 10) && !near(p[0], 200, 10));

    /* Preset 5: blocks of 8 by 8 pixels with the color of their corner. */
    x1_GameDefocusQuickSet(0, 5, 0x100, 7);
    defocus_steps(1, "13-defocus-mosaic-8.png");
    mismatch = 0;
    for (y = 0; y < H; y++)
        for (x = 0; x < W; x++) {
            const unsigned char *corner = bg_at(x & ~7, y & ~7);
            p = px_at(x, y);
            mismatch += !near(p[0], corner[0], 4) || !near(p[1], corner[1], 4) || !near(p[2], corner[2], 4);
        }
    printf("mosaic: %d pixels differ from their block's corner\n", mismatch);
    CHECK(mismatch == 0);

    /* Preset 6: the negative. */
    x1_GameDefocusQuickSet(0, 6, 0x100, 0);
    defocus_steps(1, "14-defocus-negative.png");
    mismatch = 0;
    for (y = 0; y < H; y += 3)
        for (x = 0; x < W; x += 3) {
            const unsigned char *b = bg_at(x, y);
            p = px_at(x, y);
            mismatch += !near(p[0], 255 - b[0], 3) || !near(p[1], 255 - b[1], 3) || !near(p[2], 255 - b[2], 3);
        }
    printf("negative: %d pixels differ\n", mismatch);
    CHECK(mismatch == 0);

    /* Type 11: the wave over the flip buffer, after a copy into it (type 2 in layer 0). */
    x1_GameDefocusQuickSet(0, 0, 0, 0);
    memset(settings, 0, sizeof(settings));
    x1_GameDefocusSet(0, 2, settings);
    settings[0] = 0x100;
    settings[1] = 0x80808080;
    settings[2] = 96; /* amplitude along x, in sixteenths of a pixel */
    settings[3] = 1200;
    settings[4] = 300;
    settings[5] = 96;
    settings[6] = 900;
    settings[7] = 200;
    x1_GameDefocusSet(1, 11, settings);
    defocus_steps(3, "15-defocus-wave.png");
    CHECK(changed(0, 0, W, H, 128) > 2000);

    /* Type 7: the radial zoom of the flip buffer around the centre. */
    x1_GameDefocusSet(1, 0, 0);
    memset(settings, 0, sizeof(settings));
    settings[0] = 0x100;
    settings[1] = 0x80808080;
    settings[2] = 256;
    settings[3] = 224;
    settings[4] = 200;
    settings[5] = 200;
    settings[6] = 64;
    x1_GameDefocusSet(1, 7, settings);
    defocus_steps(1, "16-defocus-radial.png");
    CHECK(scaled(4, 4, 128, 4));
    CHECK(changed(80, 50, 432, 400, 128) > 2000);

    x1_GameDefocusSet(-1, 0, 0);
    CHECK(x1_sRender.final_packet_callback[4] == 0);
    defocus_steps(1, "17-defocus-off.png");
    CHECK(changed(0, 0, W, H, 128) == 0);
}

/* ---- A stage background ---- */
static void background_type2(void) {
    x1_GameLoopState.clear_callback();
}

static void background_type1(void) {
    x1_GameLoopState.clear_callback();
}

static void check_background(void) {
    int dark = 0, lit = 0, x, y;

    /* Type 1: the streaks out of the centre over a cleared picture. */
    x1_GameBgDrawType1Entry();
    for (x = 0; x < 30; x++)
        step(background_type1);
    read_frame();
    write_picture("19-background-type1.png");
    CHECK(changed(0, 0, W, H, 128) > W * H / 2);
    CHECK(bright(0, 0, W, H) > 50);

    x1_GameBgDrawType2Entry(0, 0);
    CHECK(x1_GameLoopState.clear_callback == x1_GameBgDrawType2);
    for (x = 0; x < 40; x++)
        step(background_type2);
    read_frame();
    write_picture("20-background-type2.png");
    for (y = 0; y < H; y++)
        for (x = 0; x < W; x++) {
            const unsigned char *p = px_at(x, y);
            dark += p[0] < 8 && p[1] < 8 && p[2] < 8;
            lit += p[0] + p[1] + p[2] > 60;
        }
    printf("background type 2: %d dark pixels, %d lit pixels\n", dark, lit);
    /* The clear took the known picture away, and stars are drawn on the bands. */
    CHECK(changed(0, 0, W, H, 128) > W * H / 2);
    CHECK(lit > 50);
    x1_GameLoopState.clear_callback = 0;
}

/* ---- The game over screen ---- */
static int game_over_checked;

static void game_over_frame(int step_number) {
    /* The stream's step comes after the frame's draws and before its turn, so the target
     * holds the frame before. */
    if (step_number == 20) {
        read_frame();
        write_picture("30-game-over-fade-in.png");
    } else if (step_number == 100) {
        read_frame();
        write_picture("31-game-over.png");
        game_over_checked = 1;
        /* The picture covers the known one. */
        CHECK(changed(0, 0, W, H, 128) > W * H / 2);
    } else if (step_number == 215) {
        read_frame();
        write_picture("32-game-over-fade-out.png");
    }
}

static void check_game_over(void) {
    int frames_before = frames, x, y, sum = 0;

    x1_GameLoopState.current_event_id = 0;
    x1_GameOver();
    read_frame();
    write_picture("33-game-over-end.png");
    for (y = 0; y < H; y += 4)
        for (x = 0; x < W; x += 4)
            sum += px_at(x, y)[0] + px_at(x, y)[1] + px_at(x, y)[2];
    printf("game over: %d stream steps, average brightness at the end %d\n", stream_steps,
           sum / ((W / 4) * (H / 4) * 3));
    CHECK(game_over_checked);
    (void)frames_before;
}

/* The control thread. Each x1_xglSleep is one turn of the render thread, so one frame. */
void x1_ControlEntry(void *argument) {
    (void)argument;
    zrt_float_mode_enter();
    x1_xglSleep();

    x1_xglFontInitial();
    CHECK(x1_font_twin_ready());
    x1_xglRenderDispOn();
    x1_xglRenderClearFrame();
    x1_xglRenderClearColor(0x80000000u);
    x1_xglSleep();

    make_background();
    check_pause();
    check_thumbnail();
    check_credit_and_radar();
    check_defocus();
    check_background();
    check_game_over();
    /* The packs hold every disc: the disc change returns at once. */
    CHECK(x1_GameDiskChange(2) == 0);
    CHECK(zr_gpu_error_count(zr_context_gpu(context)) == 0);

    zrt_coop_request_exit(0);
}

static int file_exists(const char *path) {
    FILE *probe = fopen(path, "rb");
    if (probe)
        fclose(probe);
    return probe != 0;
}

int main(void) {
    ZrContextDesc desc;
    ZGameRunArgs args;
    ZfsSystem *files;

    zrt_float_mode_enter();
    zlog_add_console_sink();
    if (!file_exists(MAIN_PACK) || !file_exists(RENDER_PACK)) {
        printf("skipped: %s or %s does not exist\n", MAIN_PACK, RENDER_PACK);
        return 77;
    }
    memset(&desc, 0, sizeof(desc));
    context = zr_context_create(&desc);
    if (!context) {
        printf("no graphics device, skipped\n");
        return 77;
    }
    if (zmem_reserve(ZMEM_DEFAULT_RANGE) != 0) {
        printf("cannot reserve the game memory\n");
        return 1;
    }
    files = zfs_create(2);
    if (!files || zfs_mount_pack(files, MAIN_PACK, 0, 0) != 0 || zfs_mount_pack(files, RENDER_PACK, 0, 0) != 0) {
        printf("cannot mount the packs\n");
        return 1;
    }
    /* The pause prompts are game text: the project data pack the build writes holds them. */
    if (zfs_mount_pack(files, X1_PROJECT_PACK, -1, 0) != 0 || x1_text_mount(files, X1_TEXT_LANGUAGE) != 0) {
        printf("cannot read the game text of %s\n", X1_PROJECT_PACK);
        return 1;
    }
    memset(&args, 0, sizeof(args));
    args.render = context;
    args.files = files;
    x1_frame_session_set(&args);
    x1_files_set_system(files);
    zrt_clock_set_mode(ZRT_CLOCK_STEP);

    x1_xglCdInitial();
    x1_xglThreadInitial();
    x1_xglThreadRotate();

    printf("%d frames, %d failures\n", frames, failures);
    return failures ? 1 : 0;
}
