#include "common.h"
#include "shared.h"
#include "main/gr_screen.h"
#include "main/talk_script.h"
#include "main/msg_window_run.h"
#include "main/talk_window_frame.h"
#include "main/talk_draw_fade.h"
#include "main/xgl_cd.h"
#include "main/msg_slot_core.h"
#include "main/res_get_path.h"
#include "x2_draw.h"

/* (value * 30) - 30; the unit is not read yet (caller interpScrollBy, interp_update.c). */
int x2_interpLineScrollY(int value) {
    return (value * 30) - 30;
}

/* value - 80; the constant's meaning is not read yet (caller msgTextSlotFit, msg_slot_start.c). */
int x2_textSlotWrapWidth(int value) {
    return value - 80;
}

/* Entry that loads the talk texture; delegates to talkLoadOmiyaTexture. */
void x2_talkStartTextureLoad(void) {
    x2_talkLoadOmiyaTexture();
}

/* Closes the loaded talk texture, then clears the talk-active flag talkActive. */
void x2_talkEndTexture(void) {
    x2_talkCloseTexture();
    x2_talkActive = 0;
}

/*
 * Starts loading the XTX texture "omiya\talk01.xtx" into the handle
 * talkTextureHandle, then waits while the CD service reports work pending
 * (xglCdServiceIfPending, xgl_cd.c).
 */
void x2_talkLoadOmiyaTexture(void) {
    x2_GameResLoadName("omiya\\talk01.xtx", &x2_talkTextureHandle, 0, 0);
    while (x2_xglCdServiceIfPending() != 0) {
    }
}

/* Releases the texture handle talkTextureHandle and clears it. */
void x2_talkCloseTexture(void) {
    x2_GameResBlockFreeByBuffer(x2_talkTextureHandle);
    x2_talkTextureHandle = 0;
}

/* Clears the talk-active flag talkActive. */
void x2_talkDeactivate(void) {
    x2_talkActive = 0;
}

extern int x2_talkPendingValue;

/* Stores a pending value in talkPendingValue. */
void x2_talkSetPending(int value) {
    x2_talkPendingValue = value;
}

/* Returns the pending value in talkPendingValue and clears it. */
int x2_talkTakePending(void) {
    int value;

    value = x2_talkPendingValue;
    x2_talkPendingValue = 0;
    return value;
}

/* Draws the talk window frame of a slot for each pending flag (2, 4, 8). */
void x2_talkDrawFramesBasic(MsgSlot *slot) {
    x2_xglPacketTextureTrans(x2_talkTextureHandle);
    if (slot->flags & MSG_SLOT_CLOSING) {
        x2_talkWindowDrawFrame(slot, TALK_FRAME_CLOSING, x2_msgSlotOpenScale(slot));
    }
    if (slot->flags & MSG_SLOT_OPENING) {
        x2_talkWindowDrawFrame(slot, TALK_FRAME_OPENING, x2_msgSlotOpenScale(slot));
    }
    if (slot->flags & MSG_SLOT_OPEN) {
        x2_talkWindowDrawFrame(slot, TALK_FRAME_FULL, 1.0f);
    }
}

/* Draws the talk window frames of a slot for each pending flag (2, 4, 8), then talkDrawListFooterWindow
 * when the item list is bound (list_active); flag 8 ends with talkDrawListCursorBar unless talkDrawListFooterWindow ran
 * and item_count is 0. */
void x2_talkDrawFramesWithCursor(MsgSlot *slot) {
    x2_xglPacketTextureTrans(x2_talkTextureHandle);
    if (slot->flags & MSG_SLOT_CLOSING) {
        x2_talkWindowDrawFrame(slot, TALK_FRAME_CLOSING, x2_msgSlotOpenScale(slot));
        if (slot->u.list.list_active != 0) {
            x2_talkDrawListFooterWindow(slot);
        }
    }
    if (slot->flags & MSG_SLOT_OPENING) {
        x2_talkWindowDrawFrame(slot, TALK_FRAME_OPENING, x2_msgSlotOpenScale(slot));
        if (slot->u.list.list_active != 0) {
            x2_talkDrawListFooterWindow(slot);
        }
    }
    if (slot->flags & MSG_SLOT_OPEN) {
        if (slot->u.list.list_active == 0) {
            x2_talkWindowDrawFrame(slot, TALK_FRAME_FULL, 1.0f);
            x2_talkDrawListCursorBar(slot);
        } else {
            x2_talkWindowDrawFrame(slot, TALK_FRAME_FULL, 1.0f);
            x2_talkDrawListFooterWindow(slot);
            if (slot->u.list.item_count != 0) {
                x2_talkDrawListCursorBar(slot);
            }
        }
    }
}

/* Like talkDrawFramesBasic, then runs talkDrawSelectionBox when flag 0x40 is set after the 0x8 frame. */
void x2_talkDrawFramesWithBox(MsgSlot *slot) {
    x2_xglPacketTextureTrans(x2_talkTextureHandle);
    if (slot->flags & MSG_SLOT_CLOSING) {
        x2_talkWindowDrawFrame(slot, TALK_FRAME_CLOSING, x2_msgSlotOpenScale(slot));
    }
    if (slot->flags & MSG_SLOT_OPENING) {
        x2_talkWindowDrawFrame(slot, TALK_FRAME_OPENING, x2_msgSlotOpenScale(slot));
    }
    if (slot->flags & MSG_SLOT_OPEN) {
        x2_talkWindowDrawFrame(slot, TALK_FRAME_FULL, 1.0f);
        if (slot->flags & TIMECODE_FLAG_SELECT) {
            x2_talkDrawSelectionBox(slot);
        }
    }
}

/* Draws the slot rectangle (origin plus extent) once per pending flag (2, 4, 8). */
void x2_talkDrawFrameRects(MsgSlot *slot) {
    if (slot->flags & MSG_SLOT_CLOSING) {
        x2_talkDrawFadeRect(x2_msgSlotOpenScale(slot), slot->x, slot->y, slot->x + slot->extent_x,
                            slot->y + slot->extent_y, 0);
    }
    if (slot->flags & MSG_SLOT_OPENING) {
        x2_talkDrawFadeRect(x2_msgSlotOpenScale(slot), slot->x, slot->y, slot->x + slot->extent_x,
                            slot->y + slot->extent_y, 0);
    }
    if (slot->flags & MSG_SLOT_OPEN) {
        x2_talkDrawFadeRect(1.0f, slot->x, slot->y, slot->x + slot->extent_x, slot->y + slot->extent_y, 0);
    }
}

/* Draws the talk window frames of a slot; flag 0x400 adds a fade frame driven by the item counter
 * (MsgSlotItem.pending). */
void x2_talkDrawFramesWithFade(MsgSlot *slot) {
    x2_xglPacketTextureTrans(x2_talkTextureHandle);
    if (slot->flags & MSG_SLOT_CLOSING) {
        x2_talkWindowDrawFrame(slot, TALK_FRAME_CLOSING, x2_msgSlotOpenScale(slot));
    }
    if (slot->flags & MSG_SLOT_OPENING) {
        x2_talkWindowDrawFrame(slot, TALK_FRAME_OPENING, x2_msgSlotOpenScale(slot));
    }
    if (slot->flags & MSG_SLOT_OPEN) {
        x2_talkWindowDrawFrame(slot, TALK_FRAME_FULL, 1.0f);
    }
    if (slot->flags & MSG_SLOT_FADE) {
        x2_talkWindowDrawFrame(slot, TALK_FRAME_OPENING, x2_msgSlotFadeScale(slot));
        x2_talkWindowDrawFrame(slot, TALK_FRAME_SIZED, 1.0f - x2_msgSlotFadeScale(slot));
    }
}

/* Sets the talk-active flag talkActive, which hides the page cursor for one frame. */
void x2_talkSetActive(void) {
    x2_talkActive = 1;
}

/* Flags, screen rectangle, frame counter and RGBA (alpha 0x98) of the fixed window of talkDrawListFooterWindow. It sits
 * below the item list and holds the Sell and Close labels. Active and open, its counter at the open end of the 12-frame
 * animation. */
#define TALK_FIXED_WINDOW_FLAGS (MSG_SLOT_ACTIVE | MSG_SLOT_OPEN)
#define TALK_FIXED_WINDOW_OPEN_FRAMES 0xC
#define TALK_FOOTER_WINDOW_X 0x81
#define TALK_FOOTER_WINDOW_Y 0x13B
#define TALK_FOOTER_WINDOW_W 0xFB
#define TALK_FOOTER_WINDOW_H 0x51
#define TALK_FOOTER_WINDOW_COLOR 0x98808080

/* Draws a fixed window (a stack slot with state 0, so it gets no page cursor) at the slot's depth, once for
 * each pending flag (4, 8, 2) of the slot; talkDrawFramesWithCursor adds it to a list window with a bound item list. */
void x2_talkDrawListFooterWindow(MsgSlot *slot) {
    MsgSlot window = {TALK_FIXED_WINDOW_FLAGS, TALK_FOOTER_WINDOW_X, TALK_FOOTER_WINDOW_Y,          slot->z,
                      TALK_FOOTER_WINDOW_W,    TALK_FOOTER_WINDOW_H, TALK_FIXED_WINDOW_OPEN_FRAMES, 0,
                      TALK_FOOTER_WINDOW_COLOR};
    float scale;

    scale = x2_msgSlotOpenScale(slot);
    if (slot->flags & MSG_SLOT_OPENING) {
        x2_talkWindowDrawFrame(&window, TALK_FRAME_OPENING, scale);
    }
    if (slot->flags & MSG_SLOT_OPEN) {
        x2_talkWindowDrawFrame(&window, TALK_FRAME_FULL, 1.0f);
    }
    if (slot->flags & MSG_SLOT_CLOSING) {
        x2_talkWindowDrawFrame(&window, TALK_FRAME_CLOSING, scale);
    }
}

/* Frame geometry (pixels from the window rectangle): the corner pieces are 0x20 square, the edge
 * pieces start TALK_EDGE inside the rectangle (TALK_TOP_EDGE at the top) and the gradient strips are
 * inset TALK_STRIP_INSET from the top and bottom. */
#define TALK_CORNER 0x20
#define TALK_EDGE 4
#define TALK_TOP_EDGE 7
#define TALK_STRIP_INSET 0x14

/* Page cursor: its texture and palette offsets above the font texture base, its size in pixels, and the
 * bob (it rises TALK_CURSOR_BOB pixels in the second half of the 16 frame counter). */
#define TALK_CURSOR_TEXTURE 0x208
#define TALK_CURSOR_CLUT 0x228
#define TALK_CURSOR_WIDTH 0x14
#define TALK_CURSOR_HEIGHT 0xF
#define TALK_CURSOR_BOB_FRAME 8
#define TALK_CURSOR_BOB 4

/* Screen positions given to the emit functions below are pixels; the original turned them into drawing coordinates
 * as ((x + 1792) * 16, (y + 1824) * 16) (12.4 fixed point around the centre 2048 of the drawing space). UVs are in
 * 16ths of a texel. Texture and palette offsets are in 64-word blocks above the font texture base of sRender
 * (vram.texture_base * 32 words). */
#define TALK_COLOR_NEUTRAL 0x80808080 /* colour that leaves the texture colours unchanged */
#define TALK_COLOR_BLACK 0x80000000   /* black with alpha 0x80 */
#define TALK_ABS(value) ((value) < 0 ? -(value) : (value))

/* One piece of the frame: textured corners and edges (kind 0..13), the
 * gradient-masked middle strips (14..18) and blend changes (19..23); kind
 * TALK_PIECE_END closes the list. */
typedef struct TalkPiece {
    int kind;
    int texture_offset; /* TBP0 above the font texture base */
    int clut_offset;    /* CBP above the font texture base */
    int repeat;         /* region repeat instead of region clamp */
    int u_limit;
    int v_limit;
    int u;
    int v;
} TalkPiece;

enum {
    TALK_PIECE_STRIP_FIRST = 14,
    TALK_PIECE_STRIP_LEFT_INNER = 15,
    TALK_PIECE_MIDDLE = 16,
    TALK_PIECE_STRIP_RIGHT_INNER = 17,
    TALK_PIECE_COLOR = 19,
    TALK_PIECE_BLEND_ONE_A = 20, /* alpha mode 1 */
    TALK_PIECE_BLEND_ZERO = 21,  /* alpha mode 0 */
    TALK_PIECE_BLEND_ONE_B = 22, /* alpha mode 1 */
    TALK_PIECE_BLEND_ONE_C = 23, /* alpha mode 1 */
    TALK_PIECE_END = 24,
    TALK_RECT_COUNT = 19,
};

/* Screen rectangle of a piece (a mirrored piece has right < left). */
typedef struct TalkRect {
    x2_s64 top;
    x2_s64 left;
    x2_s64 right;
    x2_s64 bottom;
} TalkRect;

extern TalkPiece x2_talkWindowPieces[];

/*
 * The draws of a talk window's frame. In the original, x2_talkWindowDrawFrame built one list of drawing registers
 * from the parts below, in the order they are called, and sent it at the end. Here each part is drawn as it comes
 * (x2_draw.h), with the state the parts before it set.
 */

/* The frame's pieces are 8-bit pictures of 32 texels across with a palette of their own. */
#define TALK_PIECE_FORMAT 0x13
#define TALK_PIECE_BUFFER_WIDTH 8

extern unsigned int x2_draw_texture_base_blocks(void);

static struct {
    ZrState state;      /* blend, scissor: what the pieces are drawn with */
    unsigned int color; /* the colour of the pieces that follow */
} talkFrame;

/* Sets the texture of a piece into state; 0 when no uploaded set holds it. */
static int talkFramePieceTexture(ZrState *state, int texture_offset, int clut_offset, int *width, int *height) {
    unsigned int base = x2_draw_texture_base_blocks();

    return x2_draw_texture(state, base + (unsigned int)texture_offset, TALK_PIECE_BUFFER_WIDTH, TALK_PIECE_FORMAT,
                           base + (unsigned int)clut_offset, 1, 0, width, height);
}

/*
 * The start of a frame: no depth write, no tests, nearest sampling, normal blending ((Cs - Cd) * As + Cd), draws
 * limited to the opening rectangle of the window (scissor_left..scissor_right, scissor_top..scissor_bottom).
 * color is the frame colour after talkColorFadeAlpha, used by the pieces below.
 */
static void talkFrameEmitSetup(int scissor_left, int scissor_top, int scissor_right, int scissor_bottom,
                               unsigned int color) {
    x2_draw_state(&talkFrame.state);
    x2_draw_depth_write(&talkFrame.state, 0);
    x2_draw_blend(&talkFrame.state, 0, 1, 0, 1, 0);
    x2_draw_scissor(&talkFrame.state, scissor_left, scissor_right, scissor_top, scissor_bottom);
    talkFrame.color = color;
}

/* The original told the hardware here that the texture changes, at the start of every entry of talkWindowPieces. */
static void talkFrameEmitTexFlush(void) {
}

/*
 * One textured corner or edge piece: the 8-bit picture at texture_offset with its palette at clut_offset, texel
 * (u, v) at (left, top), one texel a pixel, to (right, bottom) (a mirrored piece has right < left). With repeat the
 * texels wrap by the masks u_limit and v_limit, else they stay within u..u_limit and v..v_limit.
 */
static void talkFrameEmitPiece(int texture_offset, int clut_offset, int repeat, int u_limit, int v_limit, int u, int v,
                               int left, int top, int right, int bottom, int width, int height, int z) {
    ZrState state = talkFrame.state;
    int texture_width, texture_height;

    (void)width;
    (void)height;
    if (!talkFramePieceTexture(&state, texture_offset, clut_offset, &texture_width, &texture_height)) {
        return;
    }
    x2_draw_sprite_region(&state, left, top, right, bottom, u, v, repeat, u_limit, v_limit, (unsigned int)z,
                          talkFrame.color, texture_width, texture_height);
}

/*
 * One middle strip: the strip picture at texture_offset (repeated by the masks u_limit and v_limit from its origin)
 * over (s_left, s_top)..(s_right, s_bottom), added to the picture (Cs * As + Cd) in the frame colour, at full
 * strength between fade_top and fade_bottom and fading to nothing towards s_top and s_bottom, within the window's
 * opening rectangle.
 *
 * The original built it in the work page: it cleared the strip's rectangle there, drew the strip picture into it,
 * darkened it above fade_top and below fade_bottom with a black gradient, and then added the rectangle of the work
 * page to the picture. Here the same result is drawn directly: the picture in three bands whose colour runs from
 * black at the strip's edge to the frame colour at the fade line.
 */
static void talkFrameEmitStrip(int texture_offset, int clut_offset, int u_limit, int v_limit, int s_left, int s_top,
                               int s_right, int s_bottom, int width, int height, int fade_top, int fade_bottom, int z,
                               int scissor_left, int scissor_top, int scissor_right, int scissor_bottom,
                               unsigned int color) {
    ZrState state = talkFrame.state;
    int texture_width, texture_height;
    int tile_u = u_limit + 1, tile_v = v_limit + 1;
    int band_y[4];
    unsigned int band_color[4];
    const int dir = s_right < s_left ? -1 : 1;
    const int across = (s_right - s_left) * dir;
    int column, y, band;

    (void)width;
    (void)height;
    if (!talkFramePieceTexture(&state, texture_offset, clut_offset, &texture_width, &texture_height)) {
        return;
    }
    x2_draw_blend(&state, 0, 2, 0, 1, 0);
    x2_draw_scissor(&state, scissor_left, scissor_right, scissor_top, scissor_bottom);
    if (tile_u <= 0 || tile_v <= 0) {
        return;
    }
    band_y[0] = s_top;
    band_y[1] = fade_top < s_top ? s_top : fade_top;
    band_y[2] = fade_bottom > s_bottom ? s_bottom : fade_bottom;
    band_y[3] = s_bottom;
    band_color[0] = color & 0xFF000000u;
    band_color[1] = color;
    band_color[2] = color;
    band_color[3] = color & 0xFF000000u;
    /* Columns of one tile across; down each column the three bands, cut at the tile's rows. A strip whose right
     * edge lies left of its left edge runs leftwards from the left edge with its texels mirrored. */
    for (column = 0; column < across; column += tile_u) {
        int x = s_left + dir * column;
        int x_end = s_left + dir * (column + tile_u > across ? across : column + tile_u);

        for (band = 0; band < 3; band++) {
            for (y = band_y[band]; y < band_y[band + 1];) {
                int v0 = (y - s_top) & v_limit;
                int y_end = y + (tile_v - v0);
                X2DrawVertex strip[4];
                int i;

                if (y_end > band_y[band + 1]) {
                    y_end = band_y[band + 1];
                }
                memset(strip, 0, sizeof(strip));
                for (i = 0; i < 4; i++) {
                    int at_y = i < 2 ? y : y_end;
                    int span = band_y[band + 1] - band_y[band];
                    unsigned int from = band_color[band], to = band_color[band + 1];
                    int k = span > 0 ? ((at_y - band_y[band]) * 256) / span : 0;
                    unsigned int rgba = from & 0xFF000000u;
                    int shift;

                    for (shift = 0; shift < 24; shift += 8) {
                        int a = (int)((from >> shift) & 0xFF), b = (int)((to >> shift) & 0xFF);

                        rgba |= (unsigned int)((a + ((b - a) * k) / 256) & 0xFF) << shift;
                    }
                    strip[i].x = ((i & 1) ? x_end : x) << 4;
                    strip[i].y = at_y << 4;
                    strip[i].z = (unsigned int)z;
                    strip[i].rgba = rgba;
                    strip[i].u = ((i & 1) ? (x_end - x) * dir : 0) << 4;
                    strip[i].v = (v0 + (at_y - y)) << 4;
                }
                x2_draw_primitives(&state, X2_DRAW_TRIANGLE_STRIP, strip, 4, texture_width, texture_height);
                y = y_end;
            }
        }
    }
}

/* The colour of the pieces that follow, with normal blending. */
static void talkFrameEmitColor(unsigned int color) {
    talkFrame.color = color;
    x2_draw_blend(&talkFrame.state, 0, 1, 0, 1, 0);
}

/* The blend of the pieces that follow: added (Cs * As + Cd) when additive is set, else normal. */
static void talkFrameEmitBlend(int additive) {
    if (additive) {
        x2_draw_blend(&talkFrame.state, 0, 2, 0, 1, 0);
    } else {
        x2_draw_blend(&talkFrame.state, 0, 1, 0, 1, 0);
    }
}

/*
 * The page cursor, two sprites of the picture at texture_offset in its own colours, limited to the rows
 * clip_top..clip_bottom: texels (20, 165)..(40, 181) at (x, first_y) and texels (0, 165)..(20, 181) at
 * (x, second_y), each width x height pixels.
 */
static void talkFrameEmitPageCursor(int texture_offset, int clut_offset, int clip_top, int clip_bottom, int x,
                                    int first_y, int second_y, int width, int height, int z) {
    ZrState state = talkFrame.state;
    int texture_width, texture_height;
    X2DrawVertex corners[4];

    if (!talkFramePieceTexture(&state, texture_offset, clut_offset, &texture_width, &texture_height)) {
        return;
    }
    x2_draw_scissor(&state, 0, TALK_SCREEN_RIGHT, clip_top, clip_bottom);
    memset(corners, 0, sizeof(corners));
    corners[0].x = x << 4;
    corners[0].y = first_y << 4;
    corners[0].u = 0x140;
    /* The texture is 64 by 32 texels and its rows repeat: the original's rows 165 and 181 are rows 5 and 21. */
    corners[0].v = 0x050;
    corners[1].x = (x + width) << 4;
    corners[1].y = (first_y + height) << 4;
    corners[1].u = 0x280;
    corners[1].v = 0x150;
    corners[2].x = x << 4;
    corners[2].y = second_y << 4;
    corners[2].u = 0;
    corners[2].v = 0x050;
    corners[3].x = (x + width) << 4;
    corners[3].y = (second_y + height) << 4;
    corners[3].u = 0x140;
    corners[3].v = 0x150;
    corners[0].z = corners[1].z = corners[2].z = corners[3].z = (unsigned int)z;
    corners[0].rgba = corners[1].rgba = corners[2].rgba = corners[3].rgba = TALK_COLOR_NEUTRAL;
    x2_draw_primitives(&state, X2_DRAW_SPRITES, corners, 4, texture_width, texture_height);
}

/* The end of a frame: the original sent its list here. */
static void talkFrameEmitEnd(void) {
}

/*
 * Draws a talk window: the frame pieces of talkWindowPieces around the rectangles below, then the page cursor when
 * the window shows one.
 */
void x2_talkWindowDrawFrame(MsgSlot *window, int mode, float scale) {
    int left = window->x;
    int top = window->y;
    int right = left + window->extent_x;
    int bottom = top + window->extent_y;
    int z = window->z;
    unsigned int color = window->frame_color;
    TalkPiece *piece = x2_talkWindowPieces;
    int middleFits = 1;
    int cursor_x;
    int cursor_y;
    int first_cursor_y;
    int scissor_left;
    int scissor_top;
    int scissor_bottom;
    int scissor_right;
    /* Screen rectangle of each piece. */
    TalkRect rect[TALK_RECT_COUNT] = {
        {top + TALK_TOP_EDGE, left + TALK_EDGE, left + TALK_CORNER, top + TALK_CORNER},
        {bottom - TALK_EDGE, left + TALK_EDGE, left + TALK_CORNER, bottom - TALK_CORNER},
        {top + TALK_TOP_EDGE, right - TALK_EDGE, right - TALK_CORNER, top + TALK_CORNER},
        {bottom - TALK_EDGE, right - TALK_EDGE, right - TALK_CORNER, bottom - TALK_CORNER},
        {top + TALK_TOP_EDGE, left + TALK_CORNER, right - TALK_CORNER, top + TALK_CORNER},
        {bottom - TALK_EDGE, left + TALK_CORNER, right - TALK_CORNER, bottom - TALK_CORNER},
        {top + TALK_CORNER, left + TALK_EDGE, left + TALK_CORNER, bottom - TALK_CORNER},
        {top + TALK_CORNER, right - TALK_EDGE, right - TALK_CORNER, bottom - TALK_CORNER},
        {top + TALK_CORNER, left + TALK_CORNER, right - TALK_CORNER, bottom - TALK_CORNER},
        {bottom - TALK_CORNER, left + TALK_EDGE, left + TALK_CORNER, bottom - TALK_EDGE},
        {top + TALK_TOP_EDGE, right - TALK_CORNER, right - TALK_EDGE, top + TALK_CORNER},
        {bottom - TALK_CORNER, right - TALK_CORNER, right - TALK_EDGE, bottom - TALK_EDGE},
        {top + TALK_CORNER, right - TALK_CORNER, right - TALK_EDGE, bottom - TALK_CORNER},
        {bottom - TALK_CORNER, left + TALK_CORNER, right - TALK_CORNER, bottom - TALK_EDGE},
        {top + TALK_STRIP_INSET, left + TALK_EDGE, left + TALK_CORNER, bottom - TALK_STRIP_INSET},
        /* The strip ends at left + 0x40 and right - 0x3E (not mirrored). */
        {top + TALK_STRIP_INSET, left + TALK_CORNER, left + 0x40, bottom - TALK_STRIP_INSET},
        {top + TALK_STRIP_INSET, left + 0x40, right - 0x3E, bottom - TALK_STRIP_INSET},
        {top + TALK_STRIP_INSET, right - TALK_CORNER, right - 0x3E, bottom - TALK_STRIP_INSET},
        {top + TALK_STRIP_INSET, right - TALK_EDGE, right - TALK_CORNER, bottom - TALK_STRIP_INSET},
    };

    cursor_x = 0;
    cursor_y = 0;
    /* Too narrow for the middle piece: the pieces beside it meet halfway. */
    if (rect[TALK_PIECE_MIDDLE].left >= rect[TALK_PIECE_MIDDLE].right) {
        middleFits = 0;
        rect[TALK_PIECE_STRIP_LEFT_INNER].right = rect[TALK_PIECE_STRIP_RIGHT_INNER].right = (left + right) >> 1;
    }
    cursor_x = 0;
    cursor_y = 0;
    /* Too narrow for the middle piece: the pieces beside it meet halfway. */
    if (rect[TALK_PIECE_MIDDLE].left >= rect[TALK_PIECE_MIDDLE].right) {
        middleFits = 0;
        rect[TALK_PIECE_STRIP_LEFT_INNER].right = rect[TALK_PIECE_STRIP_RIGHT_INNER].right = (left + right) >> 1;
    }
    if (window->slot_type == 1 && (window->flags & MSG_SLOT_OPEN) && !(window->flags & INTERP_FLAG_SCAN) &&
        x2_talkActive == 0) {
        x2_talkWindowCursorPos(&cursor_x, &cursor_y, window);
    }
    x2_talkWindowFrameRect(&scissor_left, &scissor_top, &scissor_bottom, &scissor_right, window, mode, scale);
    color = x2_talkColorFadeAlpha(color, scale);
    talkFrameEmitSetup(scissor_left, scissor_top, scissor_right, scissor_bottom, color);

    if (piece->kind != TALK_PIECE_END) {
        do {
            talkFrameEmitTexFlush();
            if (piece->kind < TALK_PIECE_STRIP_FIRST) {
                int u = piece->u;
                int v = piece->v;
                int r_top;
                int r_right;
                int r_left;
                int r_bottom;
                int dx;
                int dy;
                int width;
                int height;

                r_left = rect[piece->kind].left;
                r_top = rect[piece->kind].top;
                r_right = rect[piece->kind].right;
                r_bottom = rect[piece->kind].bottom;
                dx = r_right - r_left;
                dy = r_bottom - r_top;
                width = TALK_ABS(dx);
                height = TALK_ABS(dy);
                talkFrameEmitPiece(piece->texture_offset, piece->clut_offset, piece->repeat, piece->u_limit,
                                   piece->v_limit, u, v, r_left, r_top, r_right, r_bottom, width, height, z);
            } else if ((unsigned int)(piece->kind - TALK_PIECE_STRIP_FIRST) < 5) {
                if (piece->kind != TALK_PIECE_MIDDLE || middleFits == 1) {
                    int s_left;
                    int s_top;
                    int s_right;
                    int s_bottom;
                    int fade_top;
                    int middle;
                    int eighth;
                    int fade_bottom;
                    int width;
                    int height;

                    s_left = rect[piece->kind].left;
                    if (s_left < 0) {
                        s_left = 0;
                    }
                    s_top = rect[piece->kind].top;
                    s_right = rect[piece->kind].right;
                    s_bottom = rect[piece->kind].bottom;
                    fade_top = (top + bottom) >> 1;
                    middle = fade_top;
                    eighth = (bottom - top) >> 3;
                    fade_top -= eighth;
                    fade_bottom = middle + eighth;
                    width = s_right - s_left;
                    height = s_bottom - s_top;
                    width = TALK_ABS(width);
                    height = TALK_ABS(height);
                    talkFrameEmitStrip(piece->texture_offset, piece->clut_offset, piece->u_limit, piece->v_limit,
                                       s_left, s_top, s_right, s_bottom, width, height, fade_top, fade_bottom, z,
                                       scissor_left, scissor_top, scissor_right, scissor_bottom, color);
                }
            } else {
                switch (piece->kind) {
                case TALK_PIECE_COLOR: talkFrameEmitColor(color); break;
                case TALK_PIECE_BLEND_ZERO: talkFrameEmitBlend(0); break;
                case TALK_PIECE_BLEND_ONE_A:
                case TALK_PIECE_BLEND_ONE_B:
                case TALK_PIECE_BLEND_ONE_C: talkFrameEmitBlend(1); break;
                }
            }
            piece++;
        } while (piece->kind != TALK_PIECE_END);
    }
    /* Same flag test as above. */
    if (window->slot_type == 1 && (window->flags & MSG_SLOT_OPEN) && !(window->flags & INTERP_FLAG_SCAN) &&
        x2_talkActive == 0) {
        first_cursor_y = cursor_y;
        if (window->u.text.frame_counter >= TALK_CURSOR_BOB_FRAME) {
            cursor_y -= TALK_CURSOR_BOB;
        }
        talkFrameEmitPageCursor(TALK_CURSOR_TEXTURE, TALK_CURSOR_CLUT, window->y + TALK_CORNER + 1,
                                window->y + window->extent_y - TALK_CORNER, cursor_x, first_cursor_y, cursor_y,
                                TALK_CURSOR_WIDTH, TALK_CURSOR_HEIGHT, z);
    }
    talkFrameEmitEnd();
}

/* Scalar and array data of the original .data and .sdata sections, in address order. */
TalkPiece x2_talkWindowPieces[39] = {
    {19, 0, 0, 0, 0, 0, 0, 0},       {0, 0, 32, 1, 31, 31, 0, 0},     {1, 0, 32, 1, 31, 31, 0, 0},
    {2, 0, 32, 1, 31, 31, 0, 0},     {3, 0, 32, 1, 31, 31, 0, 0},     {6, 8, 32, 1, 31, 31, 0, 0},
    {4, 4, 32, 1, 31, 31, 0, 0},     {8, 12, 32, 1, 31, 31, 0, 0},    {7, 8, 32, 1, 31, 31, 0, 0},
    {5, 4, 32, 1, 31, 31, 0, 0},     {20, 0, 0, 0, 0, 0, 0, 0},       {0, 16, 40, 1, 31, 31, 0, 0},
    {1, 16, 40, 1, 31, 31, 0, 0},    {2, 16, 40, 1, 31, 31, 0, 0},    {3, 16, 40, 1, 31, 31, 0, 0},
    {6, 24, 40, 1, 31, 31, 0, 0},    {4, 20, 40, 1, 31, 31, 0, 0},    {8, 28, 40, 1, 31, 31, 0, 0},
    {7, 24, 40, 1, 31, 31, 0, 0},    {5, 20, 40, 1, 31, 31, 0, 0},    {21, 0, 0, 0, 0, 0, 0, 0},
    {9, 516, 544, 0, 31, 31, 0, 5},  {13, 528, 544, 0, 31, 31, 0, 5}, {11, 532, 544, 0, 31, 31, 6, 5},
    {12, 284, 544, 0, 31, 31, 6, 0}, {10, 276, 544, 0, 31, 31, 6, 0}, {22, 0, 0, 0, 0, 0, 0, 0},
    {9, 512, 288, 0, 31, 31, 0, 5},  {6, 264, 288, 0, 31, 31, 0, 0},  {0, 256, 288, 0, 31, 31, 0, 0},
    {4, 260, 288, 0, 31, 31, 0, 0},  {10, 272, 288, 0, 31, 31, 6, 0}, {23, 0, 0, 0, 0, 0, 0, 0},
    {14, 536, 296, 1, 31, 3, 0, 0},  {15, 524, 296, 1, 31, 3, 0, 0},  {16, 520, 296, 1, 31, 3, 0, 0},
    {17, 524, 296, 1, 31, 3, 0, 0},  {18, 536, 296, 1, 31, 3, 0, 0},  {24, 0, 0, 0, 0, 0, 0, 0},
};
int x2_talkPendingValue = 0;
/* Handle of the talk01.xtx window frame texture (despite the name, not a script). */
void *x2_talkTextureHandle = 0;
/* Talk-active flag: while set, the page cursor is hidden for one frame. */
int x2_talkActive = 0;
