/* The balloon work page on the render services (x3_balloon.h). */
#include "x3_balloon.h"

#include "x3_draw.h"
#include "x3_frame.h"
#include "zohar/zr.h"

#define WORK_WIDTH 512
#define WORK_HEIGHT 448

/* The alpha test and depth test of the original's paste (test word 0x3000D): pass where alpha is not 0, depth always. */
#define PASTE_TEST_WORD 0x3000Du

static int sWorkOpen;
static int sWorkRgbOnly;
static int sWorkAnchor;
static uint32_t sWorkDrawn;

/* A new frame starts with the game target, not the auxiliary target. */
static void balloonWorkSync(void) {
    if (sWorkOpen && sWorkDrawn != x3_frame_drawn()) {
        sWorkOpen = 0;
        sWorkRgbOnly = 0;
    }
}

void x3_balloonWorkBegin(void) {
    ZrFrame *frame;

    balloonWorkSync();
    if (sWorkOpen) {
        return;
    }
    frame = x3_frame_current();
    if (frame == 0) {
        return;
    }
    sWorkAnchor = x3_frame_anchor();
    x3_frame_anchor_set(ZR_ANCHOR_CENTRE);
    zr_target_aux_begin(frame, WORK_WIDTH, WORK_HEIGHT);
    sWorkOpen = 1;
    sWorkRgbOnly = 0;
    sWorkDrawn = x3_frame_drawn();
}

void x3_balloonWorkEnd(void) {
    ZrFrame *frame;

    balloonWorkSync();
    if (!sWorkOpen) {
        return;
    }
    sWorkOpen = 0;
    sWorkRgbOnly = 0;
    frame = x3_frame_current();
    if (frame != 0) {
        zr_target_aux_end(frame);
    }
    x3_frame_anchor_set(sWorkAnchor);
}

int x3_balloonWorkIsOpen(void) {
    balloonWorkSync();
    return sWorkOpen;
}

void x3_balloonWorkLockAlpha(void) {
    sWorkRgbOnly = 1;
}

int x3_balloonWorkRgbOnly(void) {
    balloonWorkSync();
    return sWorkRgbOnly && sWorkOpen;
}

void x3_balloonWorkSprite(uint64_t tex0, int u0, int v0, int u1, int v1, int x0, int y0, int x1, int y1, uint32_t rgba) {
    ZrState state;
    X3DrawVertex vertices[2];
    int width = 0;
    int height = 0;

    x3_draw_state(&state);
    x3_draw_test(&state, 0, 0, 0, 0, 0, 0, 0, 0);
    x3_draw_texture_word(&state, tex0, &width, &height);
    vertices[0].x = X3_DRAW_X(x0);
    vertices[0].y = X3_DRAW_Y(y0);
    vertices[0].z = 0;
    vertices[0].rgba = rgba;
    vertices[0].u = u0;
    vertices[0].v = v0;
    vertices[1].x = X3_DRAW_X(x1);
    vertices[1].y = X3_DRAW_Y(y1);
    vertices[1].z = 0;
    vertices[1].rgba = rgba;
    vertices[1].u = u1;
    vertices[1].v = v1;
    x3_draw_primitives(&state, X3_DRAW_SPRITES, vertices, 2, width, height);
}

/* The state of a sprite that reads the work page. */
static void pasteState(ZrState *state) {
    x3_draw_state(state);
    state->texture.kind = ZR_TEXTURE_AUX;
    state->texture_function = ZR_TFX_MODULATE;
    state->texture_alpha = 1;
    state->filter_linear = 1;
    state->depth_write = 0;
}

void x3_balloonPasteSprite(const float *uv, const float *rect, int alpha) {
    ZrState state;
    X3DrawVertex vertices[2];

    pasteState(&state);
    /* (Cs - Cd) * FIX + Cd: the page over the picture by the fixed alpha. */
    x3_draw_blend(&state, 0, 1, 2, 1, alpha);
    x3_draw_test_word(&state, PASTE_TEST_WORD);
    state.depth_write = 0;
    vertices[0].x = X3_DRAW_X((int32_t)rect[0]);
    vertices[0].y = X3_DRAW_Y((int32_t)rect[1]);
    vertices[0].z = 0;
    vertices[0].rgba = 0x80808080u;
    vertices[0].u = (int32_t)(uv[0] * 16.0f);
    vertices[0].v = (int32_t)(uv[1] * 16.0f);
    vertices[1].x = X3_DRAW_X((int32_t)rect[2]);
    vertices[1].y = X3_DRAW_Y((int32_t)rect[3]);
    vertices[1].z = 0;
    vertices[1].rgba = 0x80808080u;
    vertices[1].u = (int32_t)(uv[2] * 16.0f);
    vertices[1].v = (int32_t)(uv[3] * 16.0f);
    x3_frame_layer_begin(ZR_LAYER_INTERFACE);
    x3_draw_primitives(&state, X3_DRAW_SPRITES, vertices, 2, WORK_WIDTH, WORK_HEIGHT);
    x3_frame_layer_end();
}

void x3_balloonPasteFlash(const float *uv, const float *rect, float grow, unsigned alpha, unsigned red, unsigned green,
                          unsigned blue) {
    ZrFrame *frame = x3_frame_current();
    ZrState state;
    Zr2dVertex corners[2];

    if (frame == 0) {
        return;
    }
    pasteState(&state);
    /* Normal alpha blend. The fog factor of the corners is 0, so the colour is the fog colour whole, and the texture
     * only gives the alpha. */
    x3_draw_blend(&state, 0, 1, 0, 1, 0);
    state.fog = 1;
    state.fog_color[0] = (uint8_t)red;
    state.fog_color[1] = (uint8_t)green;
    state.fog_color[2] = (uint8_t)blue;
    corners[0].x = X3_DRAW_X((int32_t)(rect[0] - grow));
    corners[0].y = X3_DRAW_Y((int32_t)(rect[1] - grow));
    corners[0].z = 0;
    corners[0].rgba = 0;
    corners[0].s = uv[0] / WORK_WIDTH;
    corners[0].t = uv[1] / WORK_HEIGHT;
    corners[0].q = 1.0f;
    corners[0].fog = 0;
    corners[1].x = X3_DRAW_X((int32_t)(rect[2] + grow));
    corners[1].y = X3_DRAW_Y((int32_t)(rect[3] + grow));
    corners[1].z = 0;
    corners[1].rgba = (uint32_t)(alpha << 24);
    corners[1].s = uv[2] / WORK_WIDTH;
    corners[1].t = uv[3] / WORK_HEIGHT;
    corners[1].q = 1.0f;
    corners[1].fog = 0;
    x3_frame_layer_begin(ZR_LAYER_INTERFACE);
    zr_2d_set_state(frame, &state);
    zr_2d_sprite(frame, corners);
    x3_frame_layer_end();
}

int x3_balloonTextBegin(void) {
    int anchor = x3_frame_anchor();

    x3_frame_anchor_set(ZR_ANCHOR_CENTRE);
    return anchor;
}

void x3_balloonTextEnd(int anchor) {
    x3_frame_anchor_set(anchor);
}
