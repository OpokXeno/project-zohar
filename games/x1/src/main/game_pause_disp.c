#include "common.h"
#include "shared.h"
#include "game_pause_disp.h"
#include "main/game_loop_state.h"
#include "main/game_pause_disp.h"
#include "main/game_snap_shot.h"
#include "main/xgl_font.h"
#include "main/xgl_render.h"
#include "x1_field_screens.h"
#include "x1_frame.h"
#include "x1_window.h"
#include "zohar/zlog.h"
#include "x1_text.h"
#include "x1_buttons.h"

/* GameLoopState.debug_menu.fields.page is the pause mode: 0 shows the pause screen; once the
 * credit overlay has been drawn for two frames, 102 saves the snapshot and returns to 0. */
#define PAUSE_MODE_SCREEN 0
#define PAUSE_MODE_CREDIT_FIRST 100
#define PAUSE_MODE_CREDIT_SECOND 101
#define PAUSE_MODE_SNAPSHOT 102

/* Font draw orders of the pause screen layers. */
#define PAUSE_TEXT_ORDER 0x00FFFFFF
#define PAUSE_CREDIT_ORDER 0xFFFFFFFF

/* The shade over the whole picture: black with alpha 0x40, mixed as (Cs - Cd) * As + Cd, so
 * the picture keeps half its brightness. The corners are those of the drawing space. */
#define PAUSE_SHADE_ALPHA 0x40
#define PAUSE_SHADE_DEPTH 0x40000000u
#define PAUSE_SHADE_X0 0x6FF8
#define PAUSE_SHADE_Y0 0x71F7
#define PAUSE_SHADE_X1 0x8FF8
#define PAUSE_SHADE_Y1 0x8DF7

/* The credit line of a snapshot: texels (256, 27) to (672, 47) of the window texture, drawn
 * at the bottom right of the picture. */
#define PAUSE_CREDIT_X0 30072
#define PAUSE_CREDIT_Y0 0x8C37
#define PAUSE_CREDIT_X1 0x8F78
#define PAUSE_CREDIT_Y1 0x8D77
#define PAUSE_CREDIT_U0 256
#define PAUSE_CREDIT_V0 27
#define PAUSE_CREDIT_U1 672
#define PAUSE_CREDIT_V1 47
#define PAUSE_CREDIT_DEPTH 0xFFFFFFFFu
/* The palette of the credit inside the window texture, in blocks from where the set was
 * loaded. */
#define PAUSE_CREDIT_PALETTE 0x36C
#define PAUSE_COLOR_NEUTRAL 0x80

/* In-band font commands precede the English pause captions. */
static char pause_0[13] = X1_TEXT_ARRAY(X1_TEXT_MAIN_GAME_PAUSE_DISP_PAUSE_0);

/* JP: △  Button : Skip and proceed
 * EN: Triangle Button : Skip and proceed */
static char msg1_1[44] = X1_TEXT_ARRAY(X1_TEXT_MAIN_GAME_PAUSE_DISP_MSG1_1);

/* Text: {reset}{effect 3}{style 3}START Button : Cancel PAUSE{style 2} */
static char msg2_2[35] = X1_TEXT_ARRAY(X1_TEXT_MAIN_GAME_PAUSE_DISP_MSG2_2);

/*
 * Draws the shade into a frame. The original sent the fixed packet ShadowEnv: an untextured
 * sprite with blending on, an alpha test that never passes and then writes the color and
 * alpha only, and a depth test "greater" at a depth beyond the buffer, which the buffer took
 * as its largest value.
 */
static void DrawShade(ZrFrame *frame) {
    ZrState state;
    Zr2dVertex corners[2];
    uint32_t rgba = x1_screen_rgba(0, 0, 0, PAUSE_SHADE_ALPHA);

    zr_state_default(&state);
    state.blend = ZR_BLEND_NORMAL;
    state.alpha_test = ZR_ATEST_NEVER;
    state.alpha_fail = ZR_AFAIL_COLOR_ONLY;
    state.depth_test = ZR_DEPTH_GREATER;
    state.depth_write = 0;
    /* The shade belongs to the pause screen's interface, whoever draws it. */
    zr_frame_layer_begin(frame, ZR_LAYER_INTERFACE);
    /* The shade covers the whole picture and has no shape to distort. */
    x1_frame_anchor_apply(ZR_ANCHOR_FILL);
    zr_2d_set_state(frame, &state);
    x1_screen_vertex(&corners[0], PAUSE_SHADE_X0, PAUSE_SHADE_Y0, PAUSE_SHADE_DEPTH, rgba, 0.0f, 0.0f);
    x1_screen_vertex(&corners[1], PAUSE_SHADE_X1, PAUSE_SHADE_Y1, PAUSE_SHADE_DEPTH, rgba, 0.0f, 0.0f);
    zr_2d_sprite(frame, corners);
    x1_frame_anchor_apply(x1_frame_anchor());
    zr_frame_layer_end(frame);
}

/* Font-draw callback: the shade, drawn in the order of the text queue. The draw changed the
 * frame's state, so the font module gets its own back. */
static void DrawShadow(FontDrawCursor *x1_cursor, void *argument) {
    (void)argument;
    if (x1_cursor->frame == 0) {
        return;
    }
    DrawShade(x1_cursor->frame);
    x1_xglFontReloadTexture(x1_cursor, 0);
}

/*
 * Font-draw callback: the credit line that a snapshot carries. The original drew texels
 * (256, 27) to (672, 47) of the window texture, read as 8-bit indices through the palette at
 * block 0x36C of the set, as a sprite with blending on, the alpha test "greater than 0" and
 * the depth test "greater" at the largest depth. The twin of the window texture holds that
 * window once for each palette the game reads it through.
 */
static void DrawCredit(FontDrawCursor *x1_cursor, void *argument) {
    static int noted;
    ZrImage *image;
    ZrState state;
    Zr2dVertex corners[2];
    uint32_t rgba = x1_screen_rgba(PAUSE_COLOR_NEUTRAL, PAUSE_COLOR_NEUTRAL, PAUSE_COLOR_NEUTRAL, PAUSE_COLOR_NEUTRAL);
    int width;
    int height;

    (void)argument;
    if (x1_cursor->frame == 0) {
        return;
    }
    image = x1_window_texture_palette(PAUSE_CREDIT_PALETTE, &width, &height);
    if (image == 0) {
        if (!noted) {
            noted = 1;
            zlog_write(zlog_channel("x1"), ZLOG_WARN,
                       "the snapshot credit is not drawn: no picture of the window texture with palette 0x%x",
                       PAUSE_CREDIT_PALETTE);
        }
        return;
    }
    zr_state_default(&state);
    state.blend = ZR_BLEND_NORMAL;
    state.alpha_test = ZR_ATEST_GREATER;
    state.alpha_ref = 0;
    state.alpha_fail = ZR_AFAIL_KEEP;
    state.depth_test = ZR_DEPTH_GREATER;
    state.depth_write = 1;
    state.texture.kind = ZR_TEXTURE_IMAGE;
    state.texture.image = image;
    state.texture_function = ZR_TFX_MODULATE;
    state.texture_alpha = 1;
    /* PORT: filter high-resolution replacement pictures (scale > 1) linearly. */
    state.filter_linear = zr_image_scale(image) > 1;
    zr_2d_set_state(x1_cursor->frame, &state);
    x1_screen_vertex(&corners[0], PAUSE_CREDIT_X0, PAUSE_CREDIT_Y0, PAUSE_CREDIT_DEPTH, rgba,
                     (float)PAUSE_CREDIT_U0 / (float)width, (float)PAUSE_CREDIT_V0 / (float)height);
    x1_screen_vertex(&corners[1], PAUSE_CREDIT_X1, PAUSE_CREDIT_Y1, PAUSE_CREDIT_DEPTH, rgba,
                     (float)PAUSE_CREDIT_U1 / (float)width, (float)PAUSE_CREDIT_V1 / (float)height);
    zr_2d_sprite(x1_cursor->frame, corners);
    x1_xglFontReloadTexture(x1_cursor, 0);
}

/*
 * Runs one frame of the pause state machine. Draws the pause screen or the credit overlay; in
 * snapshot mode it saves the snapshot and restores the scan line setting.
 *
 * The original encoded the snapshot behind WorkEnd, rounded up to the 64-byte line of the
 * data cache it then flushed. The encoder writes with the processor here, so the snapshot
 * starts at WorkEnd itself.
 */
void x1_PauseMenu(void) {
    int pause_mode = x1_GameLoopState.debug_menu.fields.page;
    unsigned char *snapshot_work;
    int snapshot_size;
    int scanline_value;

    switch (pause_mode) {
    case PAUSE_MODE_SCREEN:
        x1_xglFontPrintExtFunc(PAUSE_TEXT_ORDER, DrawShadow, 0);
        x1_GamePauseDispCf();
        return;
    case PAUSE_MODE_CREDIT_FIRST:
    case PAUSE_MODE_CREDIT_SECOND:
        if (x1_SnapDrawCreditFlag != 0) {
            x1_xglFontPrintExtFunc(PAUSE_CREDIT_ORDER, DrawCredit, 0);
        }
        x1_GameLoopState.debug_menu.fields.page = x1_GameLoopState.debug_menu.fields.page + 1;
        return;
    case PAUSE_MODE_SNAPSHOT: break;
    default: return;
    }
    snapshot_work = x1_WorkEnd;
    snapshot_size = x1_GameSnapShotSave(x1_GameLoopState.snapshot_slot, snapshot_work);
    x1_GameSnapShotSaveFile(-1, snapshot_work, snapshot_size);
    x1_xglFontSetFlags(x1_GameLoopState.debug_work.pause.snapshot_flags);
    scanline_value = x1_GameLoopState.debug_work.pause.scanline_value;
    x1_GameLoopState.debug_menu.fields.page = PAUSE_MODE_SCREEN;
    x1_ScanLineInterpolate = scanline_value;
}

/* The shade over the picture, at this place of the frame. The original referenced the
 * ShadowEnv packet from the current packet list. */
void x1_GamePauseDispBG(void) {
    ZrFrame *frame = x1_screen_frame();

    if (frame != 0) {
        DrawShade(frame);
    }
}

/* The PAUSE caption, centred, and the shade. */
void x1_GamePauseDispCf(void) {
    x1_xglFontPrint(256 - x1_xglFontGetStringWidth(pause_0) / 2, 200, PAUSE_TEXT_ORDER, pause_0);
    x1_GamePauseDispBG();
}

/* PORT: the pause screens of events and movies are drawn when they open and then stand as a
 * picture. So that they follow the button symbols shown (x1_buttons.h), the picture under the
 * pause screen is kept when it opens, and when the set of symbols changes the screen is drawn
 * again over it, on two frames as when it opened. */
static int sKeptSymbols;
static int sDrawAgain;

void x1_GamePauseDispKeep(void) {
    zr_target_capture(x1_frame_current(), X1_FRAME_CAPTURE_PAUSE);
    sKeptSymbols = x1_buttons_xbox();
    sDrawAgain = 0;
}

void x1_GamePauseDispFollow(void) {
    if (x1_buttons_xbox() != sKeptSymbols) {
        sKeptSymbols = x1_buttons_xbox();
        sDrawAgain = 2;
        zr_fx_draw_capture(x1_frame_current(), X1_FRAME_CAPTURE_PAUSE, 0, 0, 0x80808080u);
    }
    if (sDrawAgain != 0) {
        sDrawAgain--;
        x1_GamePauseDispEvent();
    }
}

/* Draws the pause caption and the two button messages. */
void x1_GamePauseDispEvent(void) {
    x1_GamePauseDispCf();
    x1_xglFontPrint(256 - x1_xglFontGetStringWidth(msg1_1) / 2, 256, PAUSE_TEXT_ORDER, msg1_1);
    x1_xglFontPrint(256 - x1_xglFontGetStringWidth(msg2_2) / 2, 288, PAUSE_TEXT_ORDER, msg2_2);
}

/* TEXT: cells of the tables of this file that x1_text_mount fills. */
static const X1TextCell x1_text_cells[] = {
    X1_TEXT_ARRAY_CELL(pause_0, X1_TEXT_MAIN_GAME_PAUSE_DISP_PAUSE_0),
    X1_TEXT_ARRAY_CELL(msg1_1, X1_TEXT_MAIN_GAME_PAUSE_DISP_MSG1_1),
    X1_TEXT_ARRAY_CELL(msg2_2, X1_TEXT_MAIN_GAME_PAUSE_DISP_MSG2_2),
};
X1_TEXT_CELLS(x1_text_cells)
