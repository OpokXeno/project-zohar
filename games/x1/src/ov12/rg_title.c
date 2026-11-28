/*
 * OV12 original TU 74: 0x00a3f230..0x00a40008 (12 functions)
 */
#include "x1_release.h"
#include "common.h"
#include "shared.h"
#include "ov12/rg_get_frame_time.h"
#include "ov12/assert_prog.h"
#include "ov12/rg_bxx.h"
#include "ov12/rg_error.h"
#include "ov12/rg_heap.h"
#include "ov12/rg_title.h"
#include "ov12/xrg_event.h"
#include "ov12/xrg_pad.h"
#include "ov12/xrg_paint2d.h"
#include "ov12/xrg_sound.h"

#define TITLE_BACKGROUND_COUNT 2
#define TITLE_BACKGROUND_COUNT_JAPAN 3
#define TITLE_CURSOR_Y 176
#define TITLE_GLOW_AMPLITUDE 64.0f
#define TITLE_GLOW_MIDPOINT 64
#define TITLE_ROTATION_STEP 0.09817477f
#define TITLE_PI 3.1415927f
#define TITLE_TWO_PI 6.2831855f

/* Full brightness of a blend colour component, in the GS 0-0x80 scale. */
#define TITLE_BRIGHTNESS_MAX 128
#define TITLE_BRIGHTNESS_SHIFT 7

/* Values of RgTitle.menu_state. */
enum { TITLE_STATE_SELECT, TITLE_STATE_DECIDED, TITLE_STATE_FADE_OUT, TITLE_STATE_DONE };

/* Values of RgTitle.cursor_id, in menu order. */
enum { TITLE_CURSOR_ONE_PLAYER, TITLE_CURSOR_VERSUS, TITLE_CURSOR_HELP, TITLE_CURSOR_EXIT, TITLE_CURSOR_COUNT };

/* Seconds the decided and fade-out states last. */
#define TITLE_DECIDED_TIME 1.0f
#define TITLE_FADE_OUT_TIME 0.5f

/* Slots of RgTitle.bxx, named after the archives loaded. */
enum {
    TITLE_BXX_BASE,
    TITLE_BXX_BASE_AG02,
    TITLE_BXX_BASE_VX01,
    TITLE_BXX_TITLE,
    TITLE_BXX_RED,
    TITLE_BXX_B1H,
    TITLE_BXX_VE,
    TITLE_BXX_CUR_1E,
    TITLE_BXX_CUR_VH
};

/* Slots of RgTitle.pictures, named after the pictures looked up. */
enum {
    TITLE_PIC_BG,
    TITLE_PIC_BG_AG02,
    TITLE_PIC_BG_VX10,
    TITLE_PIC_BLUE_E,
    TITLE_PIC_RED_ECPT,
    TITLE_PIC_SEL_BTN,
    TITLE_PIC_SEL_E1P,
    TITLE_PIC_SEL_EHLP,
    TITLE_PIC_SEL_EVS,
    TITLE_PIC_SEL_EEXT,
    TITLE_PIC_RED_1P,
    TITLE_PIC_RED_EXIT,
    TITLE_PIC_RED_HELP,
    TITLE_PIC_RED_VS
};

static void _InitTitle(RgTitle *pTitle, int count);
static void _DestructTitle(RgTitle *pTitle);
static void _disp_blight(float brightness);
static void _disp_add_blight(XrgPaint2D *paint, RgBxxPic *picture, int x, int y, int brightness);

const char x1_titleAssertPaintNotNil[] = "pPaint != NIL";
const char x1_titleSourcePath[] = "../rg_title.euc.c";
const char x1_titleAssertPicNotNil[] = "pPic != NIL";
const char x1_titleAssertTitleNotNil[] = "pTitle != NIL";
const char x1_titleBaseBxxFileName[] = "top_base.bxx";
const char x1_titleBaseAg02BxxFileName[] = "top_base_ag02.bxx";
const char x1_titleBaseVx01BxxFileName[] = "top_base_vx01.bxx";
const char x1_titleTitleBxxFileName[] = "top_title.bxx";
const char x1_titleRedBxxFileName[] = "top_red.bxx";
const char x1_titleB1hBxxFileName[] = "top_b1h.bxx";
const char x1_titleVeBxxFileName[] = "top_ve.bxx";
const char x1_titleCursor1eBxxFileName[] = "top_cur_1e.bxx";
const char x1_titleCursorVhBxxFileName[] = "top_cur_vh.bxx";
const char x1_titleBackgroundPicName[] = "bg.bmp";
const char x1_titleBackgroundAg02PicName[] = "bg_ag02.bmp";
const char x1_titleBackgroundVx10PicName[] = "bg_vx10.bmp";
const char x1_titleBlueEnglishPicName[] = "blue_e.bmp";
const char x1_titleRedEcptPicName[] = "red_ecpt.bmp";
const char x1_titleRed1pPicName[] = "red_1p.bmp";
const char x1_titleRedExitPicName[] = "red_exit.bmp";
const char x1_titleRedHelpPicName[] = "red_help.bmp";
const char x1_titleRedVsPicName[] = "red_vs.bmp";
const char x1_titleSelectButtonPicName[] = "sel_btn.bmp";
const char x1_titleSelectEnglish1pPicName[] = "sel_e1p.bmp";
const char x1_titleSelectEnglishHelpPicName[] = "sel_ehlp.bmp";
const char x1_titleSelectEnglishVsPicName[] = "sel_evs.bmp";
const char x1_titleSelectEnglishExitPicName[] = "sel_eext.bmp";
/* The pictures of the Japanese release's archives that stand in the place of the English ones. */
static const char titleBlueJapanPicName[] = "blue.bmp";
static const char titleRedCaptJapanPicName[] = "red_capt.bmp";
static const char titleSelect1pJapanPicName[] = "sel_1p.bmp";
static const char titleSelectHelpJapanPicName[] = "sel_help.bmp";
static const char titleSelectVsJapanPicName[] = "sel_vs.bmp";
static const char titleSelectExitJapanPicName[] = "sel_exit.bmp";
const char x1_titleCannotFindPicFormat[] = "cannot find %d pic";

/* The blend colour: full-range red, green and blue in the GS 0-0x80 scale,
 * alpha one unit short of it. */
static XrgPaint2DRGBA s_aCol = {128, 128, 128, 127};

/* Sets the red, green and blue blend components to brightness (0.0 to 1.0) in the GS 0-0x80 scale. */
static void _disp_blight(float brightness) {
    float clamped_brightness;
    int component;

    if (brightness < 0.0f) {
        clamped_brightness = 0.0f;
    } else {
        clamped_brightness = 1.0f;
        if (!(brightness > 1.0f)) {
            clamped_brightness = brightness;
        }
    }

    component = (int)(clamped_brightness * 128.0f);
    s_aCol.b = component;
    s_aCol.g = component;
    s_aCol.r = component;
}

static void _disp_normal(XrgPaint2D *pPaint, RgBxxPic *pPic, int x, int y) {
    if (pPaint == 0) {
        x1_assert_prog(x1_titleAssertPaintNotNil, x1_titleSourcePath, 101);
    }
    if (pPic == 0) {
        x1_assert_prog(x1_titleAssertPicNotNil, x1_titleSourcePath, 102);
    }
    x1_XrgPaint2DUseTexture(pPaint, pPic);
    x1_XrgPaint2DColor(pPaint, &s_aCol);
    x1_XrgPaint2DDrawXYWH(pPaint, XRG_PAINT2D_MODE_PIC_SIZE, x, y, 0, 0);
}

static void _disp_linear(XrgPaint2D *pPaint, RgBxxPic *pPic, int x, int y) {
    if (pPaint == 0) {
        x1_assert_prog(x1_titleAssertPaintNotNil, x1_titleSourcePath, 110);
    }
    if (pPic == 0) {
        x1_assert_prog(x1_titleAssertPicNotNil, x1_titleSourcePath, 111);
    }
    x1_XrgPaint2DUseTexture(pPaint, pPic);
    x1_XrgPaint2DColor(pPaint, &s_aCol);
    x1_XrgPaint2DAlpha(pPaint, XRG_PAINT2D_BLEND_LINEAR);
    x1_XrgPaint2DDrawXYWH(pPaint, XRG_PAINT2D_MODE_PIC_SIZE, x, y, 0, 0);
}

static void _disp_add(XrgPaint2D *pPaint, RgBxxPic *pPic, int x, int y) {
    if (pPaint == 0) {
        x1_assert_prog(x1_titleAssertPaintNotNil, x1_titleSourcePath, 119);
    }
    if (pPic == 0) {
        x1_assert_prog(x1_titleAssertPicNotNil, x1_titleSourcePath, 120);
    }
    x1_XrgPaint2DUseTexture(pPaint, pPic);
    x1_XrgPaint2DColor(pPaint, &s_aCol);
    x1_XrgPaint2DAlpha(pPaint, XRG_PAINT2D_BLEND_ADD);
    x1_XrgPaint2DDrawXYWH(pPaint, XRG_PAINT2D_MODE_PIC_SIZE, x, y, 0, 0);
}

/* Draws a picture in additive blend with the blend colour scaled by brightness (0 to TITLE_BRIGHTNESS_MAX). */
static void _disp_add_blight(XrgPaint2D *pPaint, RgBxxPic *pPic, int x, int y, int brightness) {
    XrgPaint2DRGBA color;
    int maximum_brightness;

    if (pPaint == 0) {
        x1_assert_prog(x1_titleAssertPaintNotNil, x1_titleSourcePath, 129);
    }
    if (pPic == 0) {
        x1_assert_prog(x1_titleAssertPicNotNil, x1_titleSourcePath, 130);
    }

    maximum_brightness = TITLE_BRIGHTNESS_MAX;
    if (brightness < 0) {
        brightness = 0;
    } else {
        if (maximum_brightness < brightness) {
            brightness = maximum_brightness;
        }
    }

    color.r = (s_aCol.r * brightness) >> TITLE_BRIGHTNESS_SHIFT;
    color.g = (s_aCol.g * brightness) >> TITLE_BRIGHTNESS_SHIFT;
    color.b = (s_aCol.b * brightness) >> TITLE_BRIGHTNESS_SHIFT;
    color.a = (s_aCol.a * brightness) >> TITLE_BRIGHTNESS_SHIFT;

    x1_XrgPaint2DUseTexture(pPaint, pPic);
    x1_XrgPaint2DColor(pPaint, &color);
    x1_XrgPaint2DAlpha(pPaint, XRG_PAINT2D_BLEND_ADD);
    x1_XrgPaint2DDrawXYWH(pPaint, XRG_PAINT2D_MODE_PIC_SIZE, x, y, 0, 0);
}

/*
 * Creates the paint object, loads the title's bxx files and looks up every picture.
 * Reports an error when a picture is missing.
 */
static void _InitTitle(RgTitle *pTitle, int count) {
    const int japanese = x1_release_is_japanese();
    unsigned int picture_index;

    if (pTitle == 0) {
        x1_assert_prog(x1_titleAssertTitleNotNil, x1_titleSourcePath, 147);
    }
    pTitle->count = count;
    pTitle->cursor_id = 0;
    pTitle->menu_state = 0;
    pTitle->paint = x1_CreateXrgPaint2D_sub(x1_titleSourcePath, 153);
    pTitle->bxx[TITLE_BXX_BASE] = x1_LoadRgBxx_sub(x1_titleBaseBxxFileName, x1_titleSourcePath, 155);
    pTitle->bxx[TITLE_BXX_BASE_AG02] = x1_LoadRgBxx_sub(x1_titleBaseAg02BxxFileName, x1_titleSourcePath, 156);
    pTitle->bxx[TITLE_BXX_BASE_VX01] = x1_LoadRgBxx_sub(x1_titleBaseVx01BxxFileName, x1_titleSourcePath, 157);
    pTitle->bxx[TITLE_BXX_TITLE] = x1_LoadRgBxx_sub(x1_titleTitleBxxFileName, x1_titleSourcePath, 158);
    pTitle->bxx[TITLE_BXX_RED] = x1_LoadRgBxx_sub(x1_titleRedBxxFileName, x1_titleSourcePath, 159);
    pTitle->bxx[TITLE_BXX_B1H] = x1_LoadRgBxx_sub(x1_titleB1hBxxFileName, x1_titleSourcePath, 160);
    pTitle->bxx[TITLE_BXX_VE] = x1_LoadRgBxx_sub(x1_titleVeBxxFileName, x1_titleSourcePath, 161);
    pTitle->bxx[TITLE_BXX_CUR_1E] = x1_LoadRgBxx_sub(x1_titleCursor1eBxxFileName, x1_titleSourcePath, 162);
    pTitle->bxx[TITLE_BXX_CUR_VH] = x1_LoadRgBxx_sub(x1_titleCursorVhBxxFileName, x1_titleSourcePath, 163);

    pTitle->pictures[TITLE_PIC_BG] = x1_RgBxxGetPic(pTitle->bxx[TITLE_BXX_BASE], x1_titleBackgroundPicName);
    pTitle->pictures[TITLE_PIC_BG_AG02] = x1_RgBxxGetPic(pTitle->bxx[TITLE_BXX_BASE_AG02], x1_titleBackgroundAg02PicName);
    pTitle->pictures[TITLE_PIC_BG_VX10] = x1_RgBxxGetPic(pTitle->bxx[TITLE_BXX_BASE_VX01], x1_titleBackgroundVx10PicName);
    pTitle->pictures[TITLE_PIC_BLUE_E] =
        x1_RgBxxGetPic(pTitle->bxx[TITLE_BXX_TITLE], japanese ? titleBlueJapanPicName : x1_titleBlueEnglishPicName);
    pTitle->pictures[TITLE_PIC_RED_ECPT] =
        x1_RgBxxGetPic(pTitle->bxx[TITLE_BXX_RED], japanese ? titleRedCaptJapanPicName : x1_titleRedEcptPicName);
    pTitle->pictures[TITLE_PIC_RED_1P] = x1_RgBxxGetPic(pTitle->bxx[TITLE_BXX_CUR_1E], x1_titleRed1pPicName);
    pTitle->pictures[TITLE_PIC_RED_EXIT] = x1_RgBxxGetPic(pTitle->bxx[TITLE_BXX_CUR_1E], x1_titleRedExitPicName);
    pTitle->pictures[TITLE_PIC_RED_HELP] = x1_RgBxxGetPic(pTitle->bxx[TITLE_BXX_CUR_VH], x1_titleRedHelpPicName);
    pTitle->pictures[TITLE_PIC_RED_VS] = x1_RgBxxGetPic(pTitle->bxx[TITLE_BXX_CUR_VH], x1_titleRedVsPicName);
    pTitle->pictures[TITLE_PIC_SEL_BTN] = x1_RgBxxGetPic(pTitle->bxx[TITLE_BXX_B1H], x1_titleSelectButtonPicName);
    pTitle->pictures[TITLE_PIC_SEL_E1P] = x1_RgBxxGetPic(
        pTitle->bxx[TITLE_BXX_B1H], japanese ? titleSelect1pJapanPicName : x1_titleSelectEnglish1pPicName);
    pTitle->pictures[TITLE_PIC_SEL_EHLP] = x1_RgBxxGetPic(
        pTitle->bxx[TITLE_BXX_B1H], japanese ? titleSelectHelpJapanPicName : x1_titleSelectEnglishHelpPicName);
    pTitle->pictures[TITLE_PIC_SEL_EVS] = x1_RgBxxGetPic(
        pTitle->bxx[TITLE_BXX_VE], japanese ? titleSelectVsJapanPicName : x1_titleSelectEnglishVsPicName);
    pTitle->pictures[TITLE_PIC_SEL_EEXT] = x1_RgBxxGetPic(
        pTitle->bxx[TITLE_BXX_VE], japanese ? titleSelectExitJapanPicName : x1_titleSelectEnglishExitPicName);

    for (picture_index = 0; picture_index < RG_TITLE_PICTURE_COUNT; picture_index++) {
        if (pTitle->pictures[picture_index] == 0) {
            x1_RgError(x1_titleCannotFindPicFormat, x1_titleSourcePath, 213, picture_index);
        }
    }
}

/* Releases the paint object and the bxx files of a title. */
static void _DestructTitle(RgTitle *pTitle) {
    if (pTitle == 0) {
        x1_assert_prog(x1_titleAssertTitleNotNil, x1_titleSourcePath, 218);
    }
    x1_DisposeXrgPaint2D_sub(pTitle->paint, x1_titleSourcePath, 219);
    x1_DisposeRgBxx_sub(pTitle->bxx[TITLE_BXX_BASE], x1_titleSourcePath, 221);
    x1_DisposeRgBxx_sub(pTitle->bxx[TITLE_BXX_BASE_AG02], x1_titleSourcePath, 222);
    x1_DisposeRgBxx_sub(pTitle->bxx[TITLE_BXX_BASE_VX01], x1_titleSourcePath, 223);
    x1_DisposeRgBxx_sub(pTitle->bxx[TITLE_BXX_TITLE], x1_titleSourcePath, 224);
    x1_DisposeRgBxx_sub(pTitle->bxx[TITLE_BXX_RED], x1_titleSourcePath, 225);
    x1_DisposeRgBxx_sub(pTitle->bxx[TITLE_BXX_B1H], x1_titleSourcePath, 226);
    x1_DisposeRgBxx_sub(pTitle->bxx[TITLE_BXX_VE], x1_titleSourcePath, 227);
    x1_DisposeRgBxx_sub(pTitle->bxx[TITLE_BXX_CUR_1E], x1_titleSourcePath, 228);
    x1_DisposeRgBxx_sub(pTitle->bxx[TITLE_BXX_CUR_VH], x1_titleSourcePath, 229);
}

RgTitle *x1_CreateRgTitle(int count) {
    RgTitle *pTitle;

    pTitle = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), sizeof(RgTitle), x1_titleSourcePath, 236);
    _InitTitle(pTitle, count);
    return pTitle;
}

void x1_DisposeRgTitle(RgTitle *pTitle) {
    if (pTitle == 0) {
        x1_assert_prog(x1_titleAssertTitleNotNil, x1_titleSourcePath, 244);
    }
    _DestructTitle(pTitle);
    x1_RgHeapFree(x1_InstanceOfRgHeap(), pTitle, x1_titleSourcePath, 246);
}

const char x1_titleUnknownCursorIdFormat[] = "unknown title cursor id %d";
static float s_fRot_0 = 0.0f;
static int s_nID_1 = 0;
/* The angle that the glow of the last logic frame was drawn from. */
static float s_fRotDrawn = 0.0f;

/*
 * Returns the result (RG_TITLE_RESULT_*) of the chosen menu item once the menu is done,
 * or RG_TITLE_RESULT_NONE while it is still running.
 */
int x1_RgTitleGetResult(RgTitle *pTitle) {
    int cursor_id;

    if (pTitle == 0) {
        x1_assert_prog(x1_titleAssertTitleNotNil, x1_titleSourcePath, 256);
    }

    if (pTitle->menu_state == TITLE_STATE_DONE) {
        cursor_id = pTitle->cursor_id;
        switch ((unsigned int)cursor_id) {
        case TITLE_CURSOR_VERSUS: return RG_TITLE_RESULT_VERSUS;
        case TITLE_CURSOR_ONE_PLAYER:
            if (!x1_XrgPadIsSelectLevelLR() || x1_XrgEventGetLevel() < 2) {
                return RG_TITLE_RESULT_ONE_PLAYER;
            }
            return RG_TITLE_RESULT_ONE_PLAYER_LEVEL_SELECT;
        case TITLE_CURSOR_HELP: return RG_TITLE_RESULT_HELP;
        case TITLE_CURSOR_EXIT: return RG_TITLE_RESULT_EXIT;
        default: x1_RgError(x1_titleUnknownCursorIdFormat, x1_titleSourcePath, 274, cursor_id); break;
        }
    }
    return RG_TITLE_RESULT_NONE;
}

/*
 * Advances the title menu by delta seconds: pad input moves the cursor while the menu
 * is selecting, then the decided and fade-out states run their timers.
 */
void x1_RgTitlePassTime(RgTitle *pTitle, float delta) {
    if (pTitle == 0) {
        x1_assert_prog(x1_titleAssertTitleNotNil, x1_titleSourcePath, 287);
    }

    x1_XrgPadSetID(0);

    if (pTitle->menu_state != TITLE_STATE_DECIDED) {
        if (pTitle->menu_state != TITLE_STATE_SELECT) {
            if (pTitle->menu_state != TITLE_STATE_FADE_OUT) {
                return;
            }
        } else {
            if (x1_XrgPadIsUp() != 0 && pTitle->cursor_id != TITLE_CURSOR_ONE_PLAYER) {
                pTitle->cursor_id--;
                x1_XrgSoundSystemCursor();
            }
            if (x1_XrgPadIsDown() != 0 && (unsigned int)pTitle->cursor_id < TITLE_CURSOR_EXIT) {
                pTitle->cursor_id++;
                x1_XrgSoundSystemCursor();
            }

            if (x1_XrgPadIsMaru() != 0 || x1_XrgPadIsStart() != 0) {
                pTitle->menu_state = TITLE_STATE_DECIDED;
                pTitle->transition_time = TITLE_DECIDED_TIME;
                if (pTitle->cursor_id == TITLE_CURSOR_EXIT) {
                    x1_XrgSoundSystemCancel();
                } else {
                    x1_XrgSoundSystemOk();
                }
            }
            return;
        }
    } else {
        pTitle->transition_time -= delta;
        if (pTitle->transition_time < 0.0f) {
            pTitle->menu_state = TITLE_STATE_FADE_OUT;
            pTitle->transition_time = TITLE_FADE_OUT_TIME;
        }
        return;
    }

    pTitle->transition_time -= delta;
    if (pTitle->transition_time < 0.0f) {
        pTitle->menu_state = TITLE_STATE_DONE;
    }
}

/* Draws the title screen: background, glowing picture, and the menu items with their cursor highlight. */
void x1_RgTitleDisp(RgTitle *pTitle) {
    float rotation;
    int glow;
    int highlight = 1;

    if (pTitle == 0) {
        x1_assert_prog(x1_titleAssertTitleNotNil, x1_titleSourcePath, 333);
    }
    if (pTitle->menu_state == TITLE_STATE_DONE) {
        return;
    }
    if (pTitle->menu_state == TITLE_STATE_FADE_OUT) {
        float before = pTitle->transition_time + RG_FRAME_TIME;

        /* The countdown runs once per logic frame: a picture between two shows it on its way. */
        if (before > TITLE_FADE_OUT_TIME) {
            before = TITLE_FADE_OUT_TIME;
        }
        _disp_blight(x1_RgShownBetween(before, pTitle->transition_time) * 2.0f);
    } else {
        _disp_blight(1.0f);
    }

    /* The Japanese release shows the plain background as a third one. */
    switch (pTitle->count % (x1_release_is_japanese() ? TITLE_BACKGROUND_COUNT_JAPAN : TITLE_BACKGROUND_COUNT)) {
    case 0: _disp_normal(pTitle->paint, pTitle->pictures[TITLE_PIC_BG_VX10], 0, 0); break;
    case 1: _disp_normal(pTitle->paint, pTitle->pictures[TITLE_PIC_BG_AG02], 0, 0); break;
    case 2: _disp_normal(pTitle->paint, pTitle->pictures[TITLE_PIC_BG], 0, 0); break;
    }

    if (x1_RgShownTick) {
        s_fRotDrawn = s_fRot_0;
    }
    glow = (int)(sinf(x1_RgShownBetweenAngle(s_fRotDrawn - TITLE_ROTATION_STEP, s_fRotDrawn)) * TITLE_GLOW_AMPLITUDE) +
           TITLE_GLOW_MIDPOINT;
    /* Advance the rotation angle, wrapped into [-pi, pi], once per logic frame. */
    if (x1_RgShownTick) {
        rotation = s_fRot_0 + TITLE_ROTATION_STEP;
        while (rotation > TITLE_PI) {
            rotation -= TITLE_TWO_PI;
        }
        if (rotation < -TITLE_PI) {
            do {
                rotation += TITLE_TWO_PI;
            } while (rotation < -TITLE_PI);
        }
        s_fRot_0 = rotation;
    }
    _disp_add_blight(pTitle->paint, pTitle->pictures[TITLE_PIC_RED_ECPT], 0, 0, glow);
    _disp_add(pTitle->paint, pTitle->pictures[TITLE_PIC_BLUE_E], 0, 0);

    /* Blink the highlight while the menu item is decided or fading out. */
    if ((unsigned int)(pTitle->menu_state - TITLE_STATE_DECIDED) < 2) {
        if (x1_RgShownTick) {
            s_nID_1++;
        }
        highlight = s_nID_1 & 1;
    }

    /* Draw the selected menu item in linear blend, then its highlight in additive blend. */
    switch ((unsigned int)pTitle->cursor_id) {
    case TITLE_CURSOR_ONE_PLAYER:
        _disp_linear(pTitle->paint, pTitle->pictures[TITLE_PIC_SEL_E1P], 0, TITLE_CURSOR_Y);
        if (highlight) {
            _disp_add(pTitle->paint, pTitle->pictures[TITLE_PIC_RED_1P], 0, TITLE_CURSOR_Y);
        }
        break;
    case TITLE_CURSOR_VERSUS:
        _disp_linear(pTitle->paint, pTitle->pictures[TITLE_PIC_SEL_EVS], 0, TITLE_CURSOR_Y);
        if (highlight) {
            _disp_add(pTitle->paint, pTitle->pictures[TITLE_PIC_RED_VS], 0, TITLE_CURSOR_Y);
        }
        break;
    case TITLE_CURSOR_HELP:
        _disp_linear(pTitle->paint, pTitle->pictures[TITLE_PIC_SEL_EHLP], 0, TITLE_CURSOR_Y);
        if (highlight) {
            _disp_add(pTitle->paint, pTitle->pictures[TITLE_PIC_RED_HELP], 0, TITLE_CURSOR_Y);
        }
        break;
    case TITLE_CURSOR_EXIT:
        _disp_linear(pTitle->paint, pTitle->pictures[TITLE_PIC_SEL_EEXT], 0, TITLE_CURSOR_Y);
        if (highlight) {
            _disp_add(pTitle->paint, pTitle->pictures[TITLE_PIC_RED_EXIT], 0, TITLE_CURSOR_Y);
        }
        break;
    default: x1_RgError(x1_titleUnknownCursorIdFormat, x1_titleSourcePath, 403, pTitle->cursor_id); break;
    }
    x1_XrgPaint2DFlush(pTitle->paint);
}
