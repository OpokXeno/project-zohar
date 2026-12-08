/*
 * OV02 original TU 2: 0x00a00858..0x00a017a0 (4 functions)
 *
 * The title screen. The original built one hardware packet per frame: an image transfer of
 * the decoded background picture into the picture buffer, an upload of a small dot texture
 * and one sprite per snow particle, an upload of the menu label texture and one sprite per
 * menu entry, and a sprite over the whole picture that mixed in the picture kept from
 * before the title. Here the same layers are drawn into the frame of the render services,
 * with the states of those packets. The pictures are runtime images: the background from
 * the game's JPEG decoder, the labels from the twin of the title's texture set, the dot
 * from the pixel table of the original upload.
 */
#include "common.h"
#include "x1_release.h"
#include "shared.h"
#include "main/xgl_2.h"
#include "main/xgl_render.h"
#include "ov02/ov02.h"
#include "ov02/title_game_init.h"
#include "title.h"
#include "main/xgl_cd.h"
#include "main/xgl_mc.h"
#include "main/xgl_jpeg.h"
#include "main/xgl_hdd.h"
#include "main/xgl_thread.h"
#include "main/step_loop.h"
#include "main/xgl_sound.h"
#include "main/xgl_dma.h"
#include "main/control_entry.h"
#include "main/file.h"
#include "main/menu_system.h"
#include "xgl_mc.h"
#include "x1_autosave.h"
#include "x1_boot.h"
#include "x1_frame.h"
#include "x1_picture.h"
#include "zohar/zmem.h"
#include "zohar/zsv.h"

/* Options of the title menu (flag in Title). The original's third entry installed the game on
 * the hard disk, which the port has not: the port's third entry opens the options screen. */
#define TITLE_CHOICE_NEW_GAME 0
#define TITLE_CHOICE_CONTINUE 1
#define TITLE_CHOICE_OPTIONS 2
#define TITLE_CHOICE_COUNT 3

/* Frames without input before the title leaves, and the frames a press is ignored after startup or a move. */
#define TITLE_TIMEOUT_FRAMES 600
#define TITLE_PREROLL_FRAMES 4

/* The weight of the kept picture starts at TITLE_FADE_MAX and drops TITLE_FADE_STEP per frame. */
#define TITLE_FADE_MAX 128
#define TITLE_FADE_STEP 4

/* Snow particles. */
#define TITLE_PARTICLE_COUNT 256

/* The decoded background: the size of the picture buffer, 4 bytes per pixel. The original
 * sent these 0xE0000 bytes in two halves of 0x7000 quadwords. */
#define TITLE_PICTURE_BYTES (OV02_SCREEN_WIDTH * OV02_SCREEN_HEIGHT * 4)

/* Size of a sector of the disc: a file read fills whole sectors. */
#define TITLE_SECTOR_BYTES 2048

/* The corner of the picture in packet coordinates, as the fixed sprites of the original
 * had it: half a pixel left of the picture and nine sixteenths above it. */
#define TITLE_SPRITE_ORIGIN_Y (OV02_GS_ORIGIN_Y * 16 - 9)

/* The dot texture of the snow: 8 by 8 pixels. */
#define TITLE_DOT_SIZE 8

/*
 * The menu label texture. The original uploaded every rectangle of the texture set at word
 * address 0xE0000 plus the rectangle's own address and sampled the labels from block 0x3800
 * with a buffer width of 512 pixels and 32-bit pixels. The twin names the picture by the
 * same window, counted from the set's load address.
 */
#define TITLE_LABEL_BASE_BLOCK 0
#define TITLE_LABEL_BUFFER_WIDTH 8
/* Texels of one label row, with 4 fraction bits: 18 rows of pixels, and the right edge the
 * original gave the sprites (0x77F). */
#define TITLE_LABEL_ROW_TEXELS 288
#define TITLE_LABEL_RIGHT_TEXEL 1919
/* The label of the options entry, which the disc's set has not: a row of the same size, drawn to
 * match the others (tools/port/x1_title_label_gen.py). */
#define TITLE_LABEL_WIDTH 120
#define TITLE_LABEL_HEIGHT 18
static const u8 sOptionsLabelGrey[TITLE_LABEL_WIDTH * TITLE_LABEL_HEIGHT] = {
#include "title_options_label.inc"
};
static u32 sOptionsLabelPixels[TITLE_LABEL_WIDTH * TITLE_LABEL_HEIGHT];
/* The entry the title shows chosen when it comes back from the options screen. */
static int sReturnToOptions;

/* The neutral vertex color of the original's modulation. */
#define TITLE_COLOR_NEUTRAL 0x80808080u

/* The status of both card ports as xglMcMain returns it: port 1 in the low halfword, port 2 in the high one. */
#define MC_PORT_1(status) ((short)((status) & 0xffff))
#define MC_PORT_2(status) ((short)(((unsigned int)(status) >> 16) & 0xffff))

extern unsigned short x1_xglSRand(void);

static TitleParticleView sParticles[TITLE_PARTICLE_COUNT];

/*
 * What the picture shows of a particle: the place it was drawn at in the logic frame before
 * and in the last one, with the size and the random alpha of the last one. The original drew
 * each particle where it was and moved it after. A particle that started over is drawn where
 * it starts, not on its way there.
 */
typedef struct TitleParticleShown {
    s16 fromX, fromZ;
    s16 toX, toZ;
    u16 speed;
    u8 alpha;
    u8 jump;    /* the place before is not on the way */
    u8 started; /* the move of the last logic frame started the particle over */
} TitleParticleShown;

static TitleParticleShown sParticleShown[TITLE_PARTICLE_COUNT];

/* The identity of the background picture for x1_picture_image. */
static const char sTitlePictureKey = 0;

/*
 * The pixels of the dot (image_4 of the original, behind its two packet words): a white
 * round spot with full alpha on transparent black. Red is the low byte.
 */
#define DOT 0x80FFFFFFu
static const u32 sDotPixels[TITLE_DOT_SIZE * TITLE_DOT_SIZE] = {
    0,   0,   0, 0,   0,   0,   0,   0,   0,   0, 0, DOT, DOT, 0,   0,   0,   0,   0, DOT, DOT, DOT, DOT,
    0,   0,   0, DOT, DOT, DOT, DOT, DOT, DOT, 0, 0, DOT, DOT, DOT, DOT, DOT, DOT, 0, 0,   0,   DOT, DOT,
    DOT, DOT, 0, 0,   0,   0,   0,   DOT, DOT, 0, 0, 0,   0,   0,   0,   0,   0,   0, 0,   0,
};
#undef DOT

/* The width of the shade at each side of the title background, in pixels of the picture. */
#define TITLE_SHADE_WIDTH 96

/*
 * Keeps the picture that is on screen. The original copied the displayed buffer into the
 * draw buffer and into the flip buffer, so that the picture stayed visible while the title
 * loaded and could be mixed with the title afterwards. The render services keep the
 * picture of the frame before in the game target by themselves, so only the copy for the
 * later mix remains: the capture slot that stands for the flip buffer.
 */
static void copyframe(void) {
    ZrFrame *frame = x1_frame_current();

    if (frame != 0)
        zr_target_capture(frame, X1_FRAME_CAPTURE_FLIP);
}

/*
 * One sprite between two corners given in packet coordinates with 4 fraction bits. The
 * texture coordinates are fractions of the texture's size. Depth 0, as in the original's
 * vertices.
 */
static void title_sprite(ZrFrame *frame, int x0, int y0, int x1, int y1, float s0, float t0, float s1, float t1,
                         u32 rgba) {
    Zr2dVertex corners[2];

    memset(corners, 0, sizeof(corners));
    corners[0].x = x0 - OV02_GS_ORIGIN_X * 16;
    corners[0].y = y0 - OV02_GS_ORIGIN_Y * 16;
    corners[0].s = s0;
    corners[0].t = t0;
    corners[1].x = x1 - OV02_GS_ORIGIN_X * 16;
    corners[1].y = y1 - OV02_GS_ORIGIN_Y * 16;
    corners[1].s = s1;
    corners[1].t = t1;
    corners[0].rgba = corners[1].rgba = rgba;
    corners[0].q = corners[1].q = 1.0f;
    corners[0].fog = corners[1].fog = 255;
    zr_2d_sprite(frame, corners);
}

/* Gives particle index a new start position, depth and speed. */
static void particle_reset(TitleParticleView *particles, int index) {
    int random_value;
    int y;

    if (index & 1) {
        particles[index].x = (s16)((x1_xglSRand() & 0x7ff) + 6656);
        particles[index].y = (s16)((x1_xglSRand() & 0x7f) + 8);
    } else {
        u16 random_x = (u16)(x1_xglSRand() & 0x7ff);
        particles[index].x = (u16)(random_x + (u16)0xfe00);
        particles[index].y = (s16) - ((x1_xglSRand() & 0x7f) + 8);
    }

    particles[index].z = (s16)(x1_xglSRand() & 0x1fff);
    y = particles[index].y;
    random_value = particles[index].z - 3584;
    if (random_value < 0)
        random_value = particles[index].z - 3073;
    if (y < 0)
        y = -y;
    random_value >>= 9;
    random_value *= y;
    if (random_value < 0)
        random_value += 15;
    particles[index].depth = (s16)(random_value >> 4);
    particles[index].speed = (s16)((x1_xglSRand() & 0x3f) + 16);
}

/*
 * Reads data\title.jpg and decodes it into the background image. The original read the file
 * into free memory behind the place of the decoded picture and decoded it there. Both
 * buffers now come from a scope of the game memory that is closed again once the image has
 * the pixels. Returns the image, or null when the picture cannot be shown.
 */
static ZrImage *load_background(void) {
    static const char path[] = "data\\title.jpg";
    ZmemScope *scope;
    JpegDecodeControl jpeg;
    ZrImage *image;
    u8 *source;
    u8 *pixels;
    int file_bytes;
    int width;
    int height;

    file_bytes = x1_xglCdGetFileSize(path);
    if (file_bytes <= 0)
        return 0;
    image = 0;
    scope = zmem_scope_open(ZMEM_SCREEN, "title picture");
    source = zmem_alloc(scope, ((size_t)file_bytes + TITLE_SECTOR_BYTES - 1) / TITLE_SECTOR_BYTES * TITLE_SECTOR_BYTES,
                        64, "title.jpg");
    pixels = zmem_alloc(scope, TITLE_PICTURE_BYTES, 64, "title picture");
    if (source != 0 && pixels != 0) {
        x1_xglCdReadFile(path, source, 0, CD_NOTIFY_NONE);
        memset(&jpeg, 0, sizeof(jpeg));
        jpeg.source = source;
        jpeg.destination = pixels;
        x1_xglJpegDecode(&jpeg);
        width = jpeg.imageLimits.width;
        height = jpeg.imageLimits.height;
        /* The original took the picture for one of the size of the picture buffer. */
        if (width > 0 && height > 0 && width * height * 4 <= TITLE_PICTURE_BYTES) {
            image = x1_picture_image(&sTitlePictureKey, width, height);
            if (image != 0)
                zr_image_update(image, pixels);
        }
    }
    zmem_scope_close(scope);
    return image;
}

/*
 * The snow of a logic frame: each particle takes its random alpha and is drawn where it is,
 * then moves, and starts over once it leaves the visible area. The random numbers are taken
 * in the original's order.
 */
static void title_move(void) {
    int particleIndex;

    for (particleIndex = 0; TITLE_PARTICLE_COUNT > particleIndex; particleIndex++) {
        TitleParticleView *particle = &sParticles[particleIndex];
        TitleParticleShown *shown = &sParticleShown[particleIndex];

        shown->alpha = (u8)(1 + (x1_xglSRand() & 0xf));
        shown->fromX = shown->toX;
        shown->fromZ = shown->toZ;
        shown->toX = (s16)particle->x;
        shown->toZ = (s16)particle->z;
        shown->speed = (u16)particle->speed;
        shown->jump = shown->started;
        shown->started = 0;
        particle->x = (u16)particle->x + (u16)particle->y;
        particle->z = (s16)((u16)particle->z + (u16)particle->depth);
        if (!(8193 > (u16)particle->x && 0 <= particle->z && 7169 > particle->z)) {
            particle_reset(sParticles, particleIndex);
            shown->started = 1;
        }
    }
}

/*
 * Draws one frame of the title: the background, the snow, the menu labels and the mix with
 * the kept picture. The snow is drawn reached of the way from its places of the logic frame
 * before to those of the last one.
 */
static void title_draw(ZrImage *background, ZrImage *dot, ZrImage *labels, ZrImage *optionsLabel, int labelWidth,
                       int labelHeight, int flag, int fade, float reached) {
    ZrFrame *frame;
    ZrState state;
    int particleIndex;
    int m;

    frame = x1_frame_current();
    if (frame == 0)
        return;

    /* The background is white with a shade that darkens toward each side, and everything on it
     * lies between the two shades. In a wider picture each shade is drawn again from its inner end
     * out to the picture's edge, so the background covers the picture and nothing on it changes
     * its shape. */
    if (x1_frame_picture_extend() != 0 && background != 0) {
        const int extend = x1_frame_picture_extend();
        int side;

        x1_picture_transfer_state(&state);
        state.texture.kind = ZR_TEXTURE_IMAGE;
        state.texture.image = background;
        for (side = 0; side < 3; side++) {
            /* The left shade, the right shade, and the part between them at its own place. */
            static const short from[3] = {0, OV02_SCREEN_WIDTH - TITLE_SHADE_WIDTH, TITLE_SHADE_WIDTH};
            static const short to[3] = {TITLE_SHADE_WIDTH, OV02_SCREEN_WIDTH, OV02_SCREEN_WIDTH - TITLE_SHADE_WIDTH};
            Zr2dVertex corners[2];

            memset(corners, 0, sizeof(corners));
            corners[0].x = (side == 0 ? -extend : from[side]) * 16;
            corners[1].x = (side == 1 ? OV02_SCREEN_WIDTH + extend : to[side]) * 16;
            corners[1].y = OV02_SCREEN_HEIGHT * 16;
            corners[0].s = (float)from[side] / OV02_SCREEN_WIDTH;
            corners[1].s = (float)to[side] / OV02_SCREEN_WIDTH;
            corners[1].t = 1.0f;
            corners[0].rgba = corners[1].rgba = 0x80808080u;
            corners[0].q = corners[1].q = 1.0f;
            corners[0].fog = corners[1].fog = 255;
            /* The shades are smoothed over their new width, the rest is the transfer it was. */
            state.filter_linear = side != 2;
            zr_2d_set_state(frame, &state);
            zr_2d_sprite(frame, corners);
        }
    }
    /* The background of the original picture: a plain transfer of the decoded picture into the
     * picture buffer. */
    if (background != 0 && x1_frame_picture_extend() == 0)
        x1_picture_draw(background, 0, 0, OV02_SCREEN_WIDTH, OV02_SCREEN_HEIGHT, 0, 0);

    /*
     * Snow particles: move each one and reset it once it leaves the visible area. Each is a
     * sprite of the dot texture, added to the picture as Cs * As + Cd with a random alpha
     * of 1 to 16. The depth test always passes, the filter is linear, the texture repeats.
     */
    zr_state_default(&state);
    state.blend = ZR_BLEND_ADD;
    state.depth_test = ZR_DEPTH_ALWAYS;
    state.depth_write = 1;
    state.mask_write = ZR_MASK_CLEAR;
    state.texture_function = ZR_TFX_MODULATE;
    state.texture_alpha = 1;
    state.filter_linear = 1;
    state.clamp_u = 0;
    state.clamp_v = 0;
    state.texture.kind = dot != 0 ? ZR_TEXTURE_IMAGE : ZR_TEXTURE_NONE;
    state.texture.image = dot;
    zr_2d_set_state(frame, &state);
    for (particleIndex = 0; TITLE_PARTICLE_COUNT > particleIndex; particleIndex++) {
        const TitleParticleShown *shown = &sParticleShown[particleIndex];
        int x;
        int y;
        int sideShift;

        if (shown->jump) {
            x = OV02_GS_VERTEX_X + shown->toX;
            y = OV02_GS_VERTEX_Y + shown->toZ;
        } else {
            x = OV02_GS_VERTEX_X + x1_StepBetween(shown->fromX, shown->toX, reached);
            y = OV02_GS_VERTEX_Y + x1_StepBetween(shown->fromZ, shown->toZ, reached);
        }
        /*
         * The snow falls along the two sides of the picture: the particles of even index start
         * at its left edge and drift left, those of odd index start at its right edge and drift
         * right. On a wider picture each kind keeps its distance to its own edge of the whole
         * picture, in the picture's own coordinates, so the density does not change and the
         * random numbers stay those of the original.
         */
        sideShift = (particleIndex & 1) ? x1_frame_picture_extend() * 2 * 16 : 0;
        x1_frame_anchor_set(ZR_ANCHOR_PICTURE);
        title_sprite(frame, x + sideShift, y, x + sideShift + shown->speed, y + shown->speed, 0.0f, 0.0f, 1.0f, 1.0f,
                     0x808080u | ((u32)shown->alpha << 24));
    }
    x1_frame_anchor_set(ZR_ANCHOR_CENTRE);

    /*
     * Menu entries: the selected entry is drawn larger. The disc's label texture holds one row of
     * 18 pixels per entry, the options entry has a picture of its own of the same size. The sprites
     * replace the picture (the original's blend (Cs - Cd) * FIX + Cd with FIX at 1.0), with a
     * linear filter and clamped texture coordinates.
     */
    zr_frame_layer_begin(frame, ZR_LAYER_INTERFACE);
    {
        const int japanese = x1_release_is_japanese();

        zr_state_default(&state);
        state.blend = ZR_BLEND_FIXED;
        state.fixed_alpha = 0x80;
        state.depth_test = ZR_DEPTH_ALWAYS;
        state.depth_write = 1;
        state.mask_write = ZR_MASK_FROM_ALPHA;
        state.texture_function = ZR_TFX_MODULATE;
        state.texture_alpha = 1;
        state.filter_linear = 1;
        state.clamp_u = 1;
        state.clamp_v = 1;
        state.texture.kind = ZR_TEXTURE_IMAGE;

        for (m = 0; TITLE_CHOICE_COUNT > m; m++) {
            ZrImage *image = m == TITLE_CHOICE_OPTIONS ? optionsLabel : labels;
            /* The options label is the only row of its picture, which has the size of a row. */
            const int row = m == TITLE_CHOICE_OPTIONS ? 0 : m;
            const int width = m == TITLE_CHOICE_OPTIONS ? TITLE_LABEL_WIDTH : labelWidth;
            const int height = m == TITLE_CHOICE_OPTIONS ? TITLE_LABEL_HEIGHT : labelHeight;
            /* The Japanese release's label picture holds narrower labels: they are drawn at its
             * own places and widths. The options label is drawn as the others' release's are. */
            const int narrow = japanese && m != TITLE_CHOICE_OPTIONS;
            int w9;
            int w3;
            int w8;
            int w6;

            if (image == 0)
                continue;
            w9 = narrow ? 196 : 166;
            w8 = 288 + m * 18;
            w3 = narrow ? 120 : 180;
            w6 = 18;
            if (flag != m) {
                w9 = narrow ? 216 : 186;
                w3 = narrow ? 80 : 140;
                w8 = 291 + m * 18;
                w6 = 12;
            }
            {
                int selRow = row * TITLE_LABEL_ROW_TEXELS;
                int row9 = w9 * 16 + OV02_GS_VERTEX_X;
                int row8 = w8 * 16 + TITLE_SPRITE_ORIGIN_Y;

                state.texture.image = image;
                zr_2d_set_state(frame, &state);
                title_sprite(frame, row9, row8, row9 + w3 * 16, row8 + w6 * 16, 0.0f,
                             (float)selRow / (float)(height * 16),
                             (float)TITLE_LABEL_RIGHT_TEXEL / (float)(width * 16),
                             (float)(selRow + TITLE_LABEL_ROW_TEXELS) / (float)(height * 16), TITLE_COLOR_NEUTRAL);
            }
        }
    }
    zr_frame_layer_end(frame);

    /*
     * The picture kept by copyframe, over the whole frame, mixed as (Cs - Cd) * FIX + Cd
     * with FIX the fade value: the title appears out of the picture that was shown before
     * it. The original sampled the flip buffer as a texture without alpha and drew the
     * sprite in every frame, also with a weight of 0.
     */
    zr_frame_layer_begin(frame, ZR_LAYER_POST);
    zr_state_default(&state);
    state.blend = ZR_BLEND_FIXED;
    state.fixed_alpha = (u8)fade;
    state.depth_test = ZR_DEPTH_ALWAYS;
    state.depth_write = 1;
    state.mask_write = ZR_MASK_SET;
    state.texture_function = ZR_TFX_MODULATE;
    state.texture_alpha = 0;
    state.filter_linear = 1;
    state.clamp_u = 1;
    state.clamp_v = 1;
    state.texture.kind = ZR_TEXTURE_CAPTURE;
    state.texture.slot = X1_FRAME_CAPTURE_FLIP;
    zr_2d_set_state(frame, &state);
    /* The mix covers the whole wide picture. */
    x1_frame_anchor_set(ZR_ANCHOR_FILL);
    title_sprite(frame, OV02_GS_VERTEX_X, TITLE_SPRITE_ORIGIN_Y, OV02_GS_VERTEX_X + OV02_SCREEN_WIDTH * 16,
                 TITLE_SPRITE_ORIGIN_Y + OV02_SCREEN_HEIGHT * 16, 0.0f, 0.0f, 1.0f, 1.0f, TITLE_COLOR_NEUTRAL);
    x1_frame_anchor_set(ZR_ANCHOR_CENTRE);
    zr_frame_layer_end(frame);
}

/*
 * Runs the title screen: reads the memory cards and the HDD, loads and decodes the
 * title data, then loops over the menu until an entry is chosen or the timeout ends.
 * Returns the selection for the control thread (X1TitleSelection): the play session, the
 * logo movies after the timeout, or none when nothing starts.
 */
int x1_Title(void) {
    int mcResult[3];
    McRequestArguments mc;
    struct HddExistRequest hddRequest;
    int portStatus;
    X1TextureSet *objects;
    ZrImage *background;
    ZrImage *dot;
    ZrImage *labels;
    ZrImage *optionsLabel;
    int labelWidth;
    int labelHeight;
    int frameTimer;
    int preroll;
    int flag;
    int fade;
    int timedOut;
    int i;
    int r;

    copyframe();
    memset(&mc, 0, sizeof(mc));
    mc.buffer = x1_WorkEnd;
    mc.slot = -1;
    frameTimer = TITLE_TIMEOUT_FRAMES;
    x1_xglMcRequest(0, MC_REQUEST_DIRECTORY, &mc, &mcResult[0]);
    x1_xglMcRequest(1, MC_REQUEST_DIRECTORY, &mc, &mcResult[1]);
    hddRequest.found = x1_WorkEnd;
    hddRequest.card = -1;
    mcResult[2] = x1_xglHddMcExist(&hddRequest);
    x1_xglFontLoad(1, 1);
    /* The status is READY again after the first directory. The console kept polling while the
     * font's disc read ran, and the port's reads end at once: the loop also waits for the
     * queue, so the second card's directory is in mcResult[1] before it is read below and is
     * not written after this function has returned. */
    do {
        /* xglMcMain returns both ports' status halfwords as one word. */
        portStatus = x1_xglMcMain();
        x1_xglSleep();
    } while (0 != x1_xglCdSync() || MC_STATUS_BUSY == MC_PORT_1(portStatus) ||
             MC_STATUS_ERROR == MC_PORT_1(portStatus) || MC_STATUS_BUSY == MC_PORT_2(portStatus) ||
             MC_STATUS_ERROR == MC_PORT_2(portStatus) || x1_xglMcQueued());
    /* PORT: an autosave (x1_autosave.h) is a save to continue from too. */
    if (mcResult[0] > 0 || mcResult[1] > 0 || mcResult[2] > 0 || x1_autosave_slot_state(0) == ZSV_SLOT_VALID)
        flag = TITLE_CHOICE_CONTINUE;
    else
        flag = TITLE_CHOICE_NEW_GAME;
    /* PORT: back from the options screen, the options entry stays chosen. */
    if (sReturnToOptions) {
        sReturnToOptions = 0;
        flag = TITLE_CHOICE_OPTIONS;
    }

    /*
     * The title data. The original read data\yajima\title_obj.xtx, the texture set with the
     * menu labels, and uploaded its rectangles every frame. The labels now come from the
     * set's twin in the render pack, so the file itself is not read.
     */
    objects = x1_texture_set_open("data\\yajima\\title_obj.xtx");
    labelWidth = 1;
    labelHeight = 1;
    labels = x1_texture_set_image(objects, TITLE_LABEL_BASE_BLOCK, TITLE_LABEL_BUFFER_WIDTH, X1_TEXTURE_FORMAT_32,
                                  &labelWidth, &labelHeight);
    background = load_background();
    optionsLabel = x1_picture_image(sOptionsLabelGrey, TITLE_LABEL_WIDTH, TITLE_LABEL_HEIGHT);
    if (optionsLabel != 0) {
        /* Grey levels to opaque pixels, red in the low byte, alpha on the original scale. */
        for (i = 0; i < TITLE_LABEL_WIDTH * TITLE_LABEL_HEIGHT; i++) {
            u32 grey = sOptionsLabelGrey[i];

            sOptionsLabelPixels[i] = 0x80000000u | grey << 16 | grey << 8 | grey;
        }
        zr_image_update(optionsLabel, sOptionsLabelPixels);
    }
    dot = x1_picture_image(sDotPixels, TITLE_DOT_SIZE, TITLE_DOT_SIZE);
    if (dot != 0)
        zr_image_update(dot, sDotPixels);
    for (i = 0; TITLE_PARTICLE_COUNT > i; i++) {
        particle_reset(sParticles, i);
        sParticleShown[i].started = 1;
    }
    copyframe();
    fade = TITLE_FADE_MAX;
    preroll = TITLE_PREROLL_FRAMES;
    timedOut = 0;

    /* Per-frame loop: handles input, then draws the frame. The counts, the fade and the snow
     * advance once per logic frame, the buttons are read on every frame and the picture is
     * drawn on every frame (main/step_loop.h). */
    {
        X1StepFrame stepFrame = X1_STEP_FRAME_INIT;
        int fadeFrom = fade;

        for (;;) {
            const XglPadRecord *pad;
            int step;
            int maxFlag;
            u16 repeat;
            int decide;

            x1_StepFrameBegin(&stepFrame);
            pad = x1_StepPad(0);
            /* The loop reads every press from the frame pads. */
            x1_StepPadTaken(0, 0xffff, 0xffff);
            decide = 0;
            if (stepFrame.tick) {
                frameTimer--;
                if (0 >= frameTimer) {
                    timedOut = 1;
                    break;
                }
                if (0 < preroll) {
                    preroll--;
                } else {
                    decide = 1;
                }
            } else {
                decide = 0 == preroll;
            }
            if (decide && fade == 0 && (pad->pressed & (PAD_START | PAD_CIRCLE))) {
                x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                copyframe();
                x1_xglSleep();
                break;
            }

            repeat = pad->direction_repeated;
            maxFlag = TITLE_CHOICE_COUNT - 1;
            step = 0;
            if (repeat & PAD_UP)
                step = 0 < flag ? -1 : 0;
            if (repeat & PAD_DOWN)
                step = maxFlag > flag ? 1 : step;
            if (0 != step) {
                flag += step;
                x1_xglSoundEffectNormalID(SE_CURSOR, 0);
                if (preroll < TITLE_PREROLL_FRAMES)
                    preroll = TITLE_PREROLL_FRAMES;
                frameTimer = TITLE_TIMEOUT_FRAMES;
            }
            if (stepFrame.tick) {
                fadeFrom = fade;
                if (0 < fade) {
                    fade -= TITLE_FADE_STEP;
                    fade = 0 > fade ? 0 : fade;
                }
                title_move();
            }

            title_draw(background, dot, labels, optionsLabel, labelWidth, labelHeight, flag,
                       x1_StepBetween(fadeFrom, fade, stepFrame.reached), stepFrame.reached);
            x1_StepFrameEnd(&stepFrame);
        }
    }

    /* The title's pictures are not drawn again: the last frame stays in the game target. */
    x1_picture_release(&sTitlePictureKey);
    x1_picture_release(sDotPixels);
    x1_picture_release(sOptionsLabelGrey);
    x1_texture_set_close(objects);
    if (timedOut)
        return X1_TITLE_SELECT_LOGO;

    /* Starts the chosen option. */
    switch (flag) {
    case TITLE_CHOICE_NEW_GAME:
        x1_TitleGameInit();
        x1_GameLoopState.current_event_id = 0x100003E8;
        x1_GameLoopState.kindDetail = 0;
        return X1_TITLE_SELECT_GAME;
    case TITLE_CHOICE_CONTINUE:
        x1_TitleGameInit();
        r = x1_MenuFileMain(1);
        if (r == flag) {
            x1_GameLoopState.kindDetail = r;
            return X1_TITLE_SELECT_GAME;
        }
        return X1_TITLE_SELECT_NONE;
    case TITLE_CHOICE_OPTIONS:
        /* The game's options screen, with the state of a new game behind it as the load screen
         * has. The title comes back after it. */
        x1_TitleGameInit();
        x1_MenuSystemTitle();
        sReturnToOptions = 1;
        return X1_TITLE_SELECT_NONE;
    default: return X1_TITLE_SELECT_NONE;
    }
}
