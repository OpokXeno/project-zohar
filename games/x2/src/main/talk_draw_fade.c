#include "common.h"
#include "main/xgl_packet_scratch.h"
#include "main/gr_screen.h"
#include "main/talk_script.h"
#include "main/talk_draw_fade.h"
#include "main/talk_text_box.h"
#include "main/msg_slot_core.h"
#include "main/msg_slot_center.h"
#include "x2_draw.h"
#include "x2_frame.h"

/*
 * The three functions below draw 2D sprites. Positions given to the emit functions are screen pixels. The original's
 * packets all began the same way: depth not written, draws limited to the whole screen (0..TALK_SCREEN_RIGHT,
 * 0..TALK_SCREEN_BOTTOM). "Normal blending" is (Cs - Cd) * As + Cd, "added" is Cs * As + Cd.
 *
 * The cursor bar and the selection box were drawn in two steps: a small shape into the work page (an off-screen
 * page), then that page drawn back over the picture with bilinear filtering, magnified, so the shape comes out soft.
 * The port draws the shape into the auxiliary target of the render services (zr_target_aux_begin) at the same
 * coordinates and then samples it the same way.
 */

/* The part of the work page the shapes are drawn into: they lie within its first 32 x 32 pixels. */
#define WORK_SHAPE_SIZE 32
/* The alpha test of the cursor bar and the selection box: pass where alpha is greater than 0. */
#define WORK_ALPHA_GREATER 6

/* A sprite of one colour from (x0, y0) to (x1, y1), in pixels. */
static void talkFadeSprite(const ZrState *state, int x0, int y0, int x1, int y1, int z, unsigned int rgba) {
    x2_draw_fill(state, x0, y0, x1, y1, (unsigned int)z & 0xFFFFFFu, rgba);
}

/* A sprite of the work page shape: texels (u0, v0) to (u1, v1), in sixteenths, over the pixels (x0, y0) to
 * (x1, y1). */
static void talkFadeWorkSprite(const ZrState *state, int x0, int y0, int x1, int y1, int u0, int v0, int u1, int v1,
                               int z, unsigned int rgba) {
    X2DrawVertex corners[2];

    memset(corners, 0, sizeof(corners));
    corners[0].x = x0 << 4;
    corners[0].y = y0 << 4;
    corners[0].u = u0;
    corners[0].v = v0;
    corners[1].x = x1 << 4;
    corners[1].y = y1 << 4;
    corners[1].u = u1;
    corners[1].v = v1;
    corners[0].z = corners[1].z = (unsigned int)z & 0xFFFFFFu;
    corners[0].rgba = corners[1].rgba = rgba;
    x2_draw_primitives(state, X2_DRAW_SPRITES, corners, 2, WORK_SHAPE_SIZE, WORK_SHAPE_SIZE);
}

/* The state that the cursor bar and the selection box begin with: no depth write, alpha test greater than 0, no
 * depth test, normal blending, texels repeated. */
static void talkFadeWorkState(ZrState *state) {
    x2_draw_state(state);
    x2_draw_depth_write(state, 0);
    x2_draw_test(state, 1, WORK_ALPHA_GREATER, 0, 0, 0, 0, 0, 0);
    x2_draw_blend(state, 0, 1, 0, 1, 0);
}

/* The state of the draw back from the work page: added, the shape sampled bilinearly and modulated by the vertex
 * colour, its alpha the vertex alpha. */
static void talkFadeWorkReadState(ZrState *state) {
    x2_draw_blend(state, 0, 2, 0, 1, 0);
    state->texture.kind = ZR_TEXTURE_AUX;
    state->texture.image = 0;
    state->texture_alpha = 0;
    state->texture_function = 0;
    x2_draw_filter(state, 1);
}

#define RECT_NEAREST_Z 0x7FFFFFFF /* nearest depth */
#define RECT_FADE_STEPS 64.0f

/*
 * One sprite without texture over the screen pixels (left, top) to (right, bottom) in color (its alpha already the
 * fade's), with normal blending, no tests, no depth write, at depth z.
 */
static void talkFadeRectEmitSprite(int left, int top, int right, int bottom, int z, unsigned int color) {
    ZrState state;

    x2_draw_state(&state);
    x2_draw_depth_write(&state, 0);
    x2_draw_test(&state, 0, 0, 0, 0, 0, 0, 0, 0);
    x2_draw_blend(&state, 0, 1, 0, 1, 0);
    x2_draw_scissor(&state, 0, TALK_SCREEN_RIGHT, 0, TALK_SCREEN_BOTTOM);
    talkFadeSprite(&state, left, top, right, bottom, z, color);
}

/*
 * Draws the screen rectangle (x0, y0)-(x1, y1) as one sprite in color. The alpha byte of
 * color is replaced by scale * 64; a scale below 1 shrinks the rectangle toward its centre
 * along the control points (grControlPointSet / grControlPointBlend).
 */
void x2_talkDrawFadeRect(float scale, int x0, int y0, int x1, int y1, unsigned int color) {
    int left;
    int top;
    int right;
    int bottom;
    int blend_x;
    int blend_y;
    int width;
    int height;
    int center_x;
    int center_y;
    int half_w;
    int half_h;

    color = ((unsigned int)zgs_console_to_uint(scale * RECT_FADE_STEPS) << 24) | (color & 0xFFFFFF);
    center_x = (x1 + x0) >> 1;
    center_y = (y1 + y0) >> 1;
    width = x1 - x0;
    height = y1 - y0;
    half_w = width >> 1;
    half_h = height >> 1;
    if (scale < 1.0f) {
        x2_grControlPointSet(0, 0, 0);
        x2_grControlPointSet(1, width >> 2, 0);
        x2_grControlPointSet(2, half_w, half_h);
        x2_grControlPointBlend(&blend_x, &blend_y, scale);
        left = center_x - blend_x;
        right = center_x + blend_x;
        top = center_y - blend_y;
        bottom = center_y + blend_y;
        talkFadeRectEmitSprite(left, top, right, bottom, RECT_NEAREST_Z, color);
    } else {
        talkFadeRectEmitSprite(x0, y0, x1, y1, RECT_NEAREST_Z, color);
    }
}

/* Geometry and colors of the slot frame, in pixels from the slot rectangle. */
#define FRAME_SCISSOR_X1 (TALK_SCREEN_RIGHT + 1)
#define FRAME_BASE_Y 0x20       /* top of the bar below the scrolled slot origin */
#define FRAME_BASE_Y_PAGER 0x48 /* the same when the bound item list adds its header band */
#define FRAME_BAR_HEIGHT 0x25
#define FRAME_BAR_TOP_MARGIN 4
#define FRAME_SIDE_LEFT 0x15
#define FRAME_SIDE_RIGHT 0x16
#define FRAME_CLIP_INSET 0x23 /* the panel is clipped this far inside the slot top and bottom */
#define FRAME_STEPS_MIN 3
#define FRAME_STEPS_MAX 6
#define FRAME_ALPHA_MIN 0x10
#define FRAME_ALPHA_MAX 0x45
#define FRAME_RGB 0x804040
/* Texture corners of the panel and box sprites, in 16ths of a texel (10.0 and 13.0 texels). */
#define SLOT_UV_MIN 0xA0
#define SLOT_UV_MAX 0xD0

/*
 * The cursor bar. Into the work page, with normal blending: a black shadow (alpha 0x80) from (7, 7) to (steps + 13,
 * shadow_y1), then a white bar (alpha 0x80) from (11, 11) to (steps + 9, bar_y1), both at depth z. Then that page is
 * added to the picture within clip_left..clip_right, clip_top..clip_bottom: texels (10, 10) to (tex_u, 14) stretched
 * over (left, top) to (right, bottom) in color, bilinearly filtered, so the bar comes out as a soft band with its edges
 * running into the shadow.
 */
static void talkListCursorBarEmit(int left, int top, int right, int bottom, int z, int steps, int tex_u,
                                  unsigned int color, int shadow_y1, int bar_y1, int clip_left, int clip_right,
                                  int clip_top, int clip_bottom) {
    ZrFrame *frame = x2_frame_current();
    ZrState state;

    if (frame == 0) {
        return;
    }
    talkFadeWorkState(&state);
    zr_target_aux_begin(frame, WORK_SHAPE_SIZE, WORK_SHAPE_SIZE);
    talkFadeSprite(&state, 7, 7, steps + 13, shadow_y1, z, 0x80000000u);
    talkFadeSprite(&state, 11, 11, steps + 9, bar_y1, z, 0x80FFFFFFu);
    zr_target_aux_end(frame);
    talkFadeWorkReadState(&state);
    x2_draw_scissor(&state, clip_left, clip_right, clip_top, clip_bottom);
    talkFadeWorkSprite(&state, left, top, right, bottom, SLOT_UV_MIN, SLOT_UV_MIN, tex_u << 4, 0xE0, z, color);
}

/*
 * Draws the cursor bar of a list window slot (state 2) as one packet: a shadowed bar at the
 * cursor row (the sweep position less the scroll slide), a textured end piece and a blended panel (its
 * width is the slot width in 64 pixel steps, clamped to 3..6, its opacity the clamped highlight pulse).
 */
void x2_talkDrawListCursorBar(MsgSlot *slot) {
    int top;
    int left;
    int bottom;
    int tex_u;
    int right;
    int steps;
    unsigned int color;
    int z;
    int base;
    int clip_left;
    int clip_right;
    int clip_top;
    int clip_bottom;
    int shadow_y1 = 17; /* bottom edge of the shadow bar */
    int bar_y1 = 13;    /* bottom edge of the bar */

    if (slot->u.list.list_active == 0) {
        base = slot->y - slot->u.list.slide_pos + slot->u.list.sweep_value + FRAME_BASE_Y;
    } else {
        base = slot->y - slot->u.list.slide_pos + slot->u.list.sweep_value + FRAME_BASE_Y_PAGER;
    }
    top = base - FRAME_BAR_TOP_MARGIN;
    bottom = base + FRAME_BAR_HEIGHT;
    left = slot->x - FRAME_SIDE_LEFT;
    right = slot->x + slot->extent_x + FRAME_SIDE_RIGHT;
    z = slot->z;
    steps = x2_xglClampInt((right - left) >> 6, FRAME_STEPS_MIN, FRAME_STEPS_MAX);
    clip_left = 0;
    clip_right = FRAME_SCISSOR_X1;
    clip_top = slot->y + FRAME_CLIP_INSET;
    clip_bottom = slot->y + slot->extent_y - FRAME_CLIP_INSET;
    tex_u = steps + 10;
    color = (x2_xglClampInt(slot->u.list.pulse_value, FRAME_ALPHA_MIN, FRAME_ALPHA_MAX) << 24) | FRAME_RGB;
    talkListCursorBarEmit(left, top, right, bottom, z, steps, tex_u, color, shadow_y1, bar_y1, clip_left, clip_right,
                          clip_top, clip_bottom);
}

#define BOX_MARK_Z 100
#define BOX_MARGIN 12
#define BOX_GLOW_OFFSET 3
#define BOX_SMALL_SIZE 0x14  /* width and height of the small box */
#define BOX_LARGE_WIDTH 0x32 /* size of the large box (timecode modes 1 and 2) */
#define BOX_LARGE_HEIGHT 0x19

/*
 * The selection box. Into the work page, without blending, at depth BOX_MARK_Z: a black square (alpha 0x80) from
 * (shadow_min, shadow_min) to (shadow_max, shadow_max) and a grey dot (0x80, alpha 0x80) from (dot_min, dot_min) to
 * (dot_max, dot_max). Then that page is added to the picture five times in the colour (0x40, 0x40, 0x60, 0x7F),
 * texels (10, 10) to (13, 13) bilinearly filtered over (left, top) to (right, bottom) and over the same rectangle moved
 * by (+3, +3), (-3, -3), (-3, +3) and (+3, -3), at depth z: the dot magnified into a soft glow.
 */
static void talkSelectionBoxEmit(int left, int top, int right, int bottom, int z, int shadow_min, int shadow_max,
                                 int dot_min, int dot_max) {
    static const int glow[5][2] = {{0, 0},
                                   {BOX_GLOW_OFFSET, BOX_GLOW_OFFSET},
                                   {-BOX_GLOW_OFFSET, -BOX_GLOW_OFFSET},
                                   {-BOX_GLOW_OFFSET, BOX_GLOW_OFFSET},
                                   {BOX_GLOW_OFFSET, -BOX_GLOW_OFFSET}};
    ZrFrame *frame = x2_frame_current();
    ZrState state;
    int i;

    if (frame == 0) {
        return;
    }
    talkFadeWorkState(&state);
    x2_draw_blend(&state, 0, 0, 0, 0, 0);
    zr_target_aux_begin(frame, WORK_SHAPE_SIZE, WORK_SHAPE_SIZE);
    talkFadeSprite(&state, shadow_min, shadow_min, shadow_max, shadow_max, BOX_MARK_Z, 0x80000000u);
    talkFadeSprite(&state, dot_min, dot_min, dot_max, dot_max, BOX_MARK_Z, 0x80808080u);
    zr_target_aux_end(frame);
    talkFadeWorkReadState(&state);
    for (i = 0; i < 5; i++) {
        talkFadeWorkSprite(&state, left + glow[i][0], top + glow[i][1], right + glow[i][0], bottom + glow[i][1],
                           SLOT_UV_MIN, SLOT_UV_MIN, SLOT_UV_MAX, SLOT_UV_MAX, z, 0x7F604040u);
    }
}

/*
 * Draws the selection box around a slot's talk text as one packet: a small marker
 * (a dark square with a grey centre) and the textured box sprite, drawn once at the box and four
 * more times offset diagonally by 3 pixels for a glow. In main it is reached only from timecodeSlotDraw
 * (timecode_window.c, state 3): the timecode modes 1 and 2 (hours/minutes/seconds, minutes/seconds/frames)
 * use the larger box.
 */
void x2_talkDrawSelectionBox(MsgSlot *slot) {
    int z;
    int shadow_min = 9; /* marker square corners */
    int shadow_max = 14;
    int dot_min = 11;
    int dot_max = 12;
    int left;
    int top;
    int right;
    int bottom;

    left = x2_talkGetBoxLayoutX(slot);
    top = x2_talkGetBoxLayoutY(slot);
    z = slot->z;
    switch (slot->u.timecode.mode) {
    case 0:
    default:
        right = left + BOX_SMALL_SIZE;
        bottom = top + BOX_SMALL_SIZE;
        break;
    case 1:
    case 2:
        right = left + BOX_LARGE_WIDTH;
        bottom = top + BOX_LARGE_HEIGHT;
        break;
    }
    left -= BOX_MARGIN;
    top -= BOX_MARGIN;
    right += BOX_MARGIN;
    bottom += BOX_MARGIN;
    talkSelectionBoxEmit(left, top, right, bottom, z, shadow_min, shadow_max, dot_min, dot_max);
}
