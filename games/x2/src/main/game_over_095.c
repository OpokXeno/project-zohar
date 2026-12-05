#include "common.h"
#include "shared.h"
#include "main/game_over.h"
#include "main/game_over_095.h"
#include "main/xgl_cd.h"
#include "main/xgl_jpeg.h"
#include "main/bg_layer.h"
#include "main/control_entry.h"
#include "main/gr_screen.h"
#include "x2_draw.h"
#include "main/nml_model_set.h"
#include "x2_picture.h"

/* Offset of the scratch area past the destination in gameOverLoadFile. */
#define GAMEOVER_SCRATCH_OFFSET 0xE0000
/* Size of one of the two halves of a 512x448 PSMCT32 picture that DrawImage_0020CAB0 sends. */
#define GAMEOVER_IMAGE_HALF_BYTES 0x70000

void x2_DrawImage_0020CAB0(u8 *framebuffer);
/* The layer state bytes of bg_layer.c. */
extern u8 bgLayerState0[];

int x2_bgLayerReady(int index) {
    unsigned int done_flag;

    done_flag = bgLayerState0[index] & BG_LAYER_DONE;
    return done_flag != 0;
}

/* The game over screens are 512 x 448 pixels. */
#define GAMEOVER_SCREEN_WIDTH 512
#define GAMEOVER_SCREEN_HEIGHT 448
/* The original placed the translucent sprite of gameOverDrawSprite 4 pixels above its corners (origin y 0x71C0). */
#define GAMEOVER_SPRITE_RAISE 4

/* A black sprite over the whole screen whose alpha is the low byte of fade_value, mixed normally ((Cs - Cd) * As + Cd),
 * depth test always passing, depth not written; it covers a wider picture too. */
static void game_over_emit_fade_quad(u64 fade_value) {
    ZrState state;

    x2_draw_state(&state);
    x2_draw_test(&state, 0, 0, 0, 0, 0, 0, 1, 1);
    x2_draw_depth_write(&state, 0);
    x2_draw_blend(&state, 0, 1, 0, 1, 0x80);
    state.anchor = ZR_ANCHOR_FILL;
    x2_draw_fill(&state, 0, 0, GAMEOVER_SCREEN_WIDTH, GAMEOVER_SCREEN_HEIGHT, 0, (u32)(fade_value & 0xFF) << 24);
}

/* Draws the full-screen fade quad (the 512x448 sprite at the origin); the low byte of fade_value becomes the RGBAQ
 * alpha. */
void x2_screenFadeQuadDraw(u64 fade_value) {
    game_over_emit_fade_quad(fade_value);
}


/*
 * Reads the file at `path` into the scratch area 0xE0000 bytes past the
 * destination (the buffer, or WorkEnd when none is given), hands the read
 * target and the destination to xglJpegDecode and returns the destination.
 */
u8 *x2_gameOverLoadFile(const char *path, u8 *buffer) {
    u8 *base;
    u8 *read_target;
    JpegDecodeControl request;

    base = x2_WorkEnd;
    if (buffer != 0) {
        base = buffer;
    }
    read_target = base + GAMEOVER_SCRATCH_OFFSET;
    x2_xglCdReadFile(path, read_target, 0, CD_NOTIFY_DUMMY);
    memset(&request, 0, sizeof(request));
    request.source = read_target;
    request.destination = base;
    x2_xglJpegDecode(&request);
    return base;
}

/* The decoded picture (width x height pixels of 32 bits, firstHalf its top 224 rows and secondHalf the rest, which
 * follow in memory) put over the screen as the original's image transfer did (x2_picture_draw with the transfer
 * state): its image of the render services, named by the buffer, is filled from the pixels at each call. */
static void game_over_emit_frame_image(int displayBufferBase, const u8 *firstHalf, const u8 *secondHalf, int width,
                                       int height) {
    ZrImage *image;

    (void)displayBufferBase;
    (void)secondHalf;
    image = x2_picture_image(firstHalf, width, height);
    if (image == 0) {
        return;
    }
    zr_image_update(image, firstHalf);
    x2_picture_draw(image, 0, 0, width, height, 0, 0);
}

void x2_DrawImage_0020CAB0(u8 *framebuffer) {
    game_over_emit_frame_image(x2_sRender.display_buffer_base, framebuffer, framebuffer + GAMEOVER_IMAGE_HALF_BYTES, 512,
                               448);
}

/* A green sprite without texture (0, 0x80, 0, alpha 0x80) from (x0, y0) to (x1, y1) in pixels, 4 pixels higher on
 * screen (GAMEOVER_SPRITE_RAISE), mixed with the picture by the fixed amount 0x40 ((Cs - Cd) * FIX + Cd), at depth 0
 * with the depth test greater or equal (so only where nothing nearer was drawn) and depth not written. depthBase is
 * the depth buffer the original named. */
static void game_over_emit_sprite(int depthBase, int x0, int y0, int x1, int y1) {
    X2DrawVertex corners[2];
    ZrState state;

    (void)depthBase;
    x2_draw_state(&state);
    x2_draw_test(&state, 0, 0, 0, 0, 0, 0, 1, 2);
    x2_draw_depth_write(&state, 0);
    x2_draw_blend(&state, 0, 1, 2, 1, 0x40);
    memset(corners, 0, sizeof(corners));
    corners[0].x = x0 << 4;
    corners[0].y = (y0 - GAMEOVER_SPRITE_RAISE) << 4;
    corners[1].x = x1 << 4;
    corners[1].y = (y1 - GAMEOVER_SPRITE_RAISE) << 4;
    corners[0].rgba = corners[1].rgba = 0x80008000u;
    /* Queued for the group the model library plays after its cameras (key 4). */
    x2_nmlModelDirectPrimitives(4, &state, X2_DRAW_SPRITES, corners, 2, 0, 0);
}

/* Draws a translucent sprite between the corners (x0, y0) and (x1, y1) in pixels, queued with a deferred submit. */
void x2_gameOverDrawSprite(int x0, int y0, int x1, int y1) {
    game_over_emit_sprite(x2_sRender.vram.depth_base, x0, y0, x1, y1);
}
