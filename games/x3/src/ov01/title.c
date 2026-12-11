/*
 * OV01 title screen: loads the title's pictures, model and texture set, runs the menu over the background movie and
 * returns where to go next (TITLE_SELECT_ in main/control_entry.h).
 *
 * PORT: what changed for the port.
 * - The menu, its entries, the disc picture, the two pictures of the title and the fades were register lists added
 *   to the frame's packet. Each is a draw of the 2D services now (x3_draw.h), at the same place of the frame: the
 *   menu's draws before the models, the title picture in the text pass after them, as the original's packet had them.
 * - The pictures were decoded into upper memory and sent to texture memory a strip at a time. They are still decoded
 *   at the original's places in upper memory (x3_memory.h) and are images of the render services.
 * - The copies of the picture on show (titleSendFrameTags) are the capture slot of the work page
 *   (xglRenderCopyDisplayToWork). The original also made a copy at half size for the fade-in, which the port does not
 *   make: the fade-in samples the full copy.
 * - The disc picture shows the disc of the last save when both discs are converted (x3_last_save.h).
 * - The result names the screen to run (TITLE_SELECT_) instead of an overlay number and an address.
 */
#include "common.h"
#include "shared.h"
#include "ov01/frame_end_hook.h"
#include "ov01/logo.h"
#include "ov01/title.h"
#include "main/control_entry.h"
#include "main/gameLoop.h"
#include "main/messageRuntime.h"
#include "main/moviePlayer.h"
#include "main/nml_model_set.h"
#include "main/pad_data.h"
#include "main/sound_driver.h"
#include "main/xeno_actor_motion.h"
#include "main/xenoActor.h"
#include "main/xglDebugFile.h"
#include "main/xgl_2.h"
#include "main/xgl_cd.h"
#include "main/xgl_font.h"
#include "main/xgl_matrix_stack.h"
#include "main/xgl_mc_request.h"
#include "main/xgl_pad.h"
#include "main/xgl_render.h"
#include "main/step_loop.h"
#include "main/xgl_studio.h"
#include "main/xgl_thread.h"
#include "x3_draw.h"
#include "x3_frame.h"
#include "x3_last_save.h"
#include "x3_memory.h"
#include "x3_picture.h"
#include "x3_png.h"
#include "x3_saves.h"
#include "x3_step_audit.h"
#include "zohar/zlog.h"
#include "zohar/zr.h"
#include "zohar/zsv.h"

#include "main/filter.h"
/* Title screen constants (proven by the code that uses them). */
/* Full alpha of the menu and of the title pictures: menuAlpha and the fade level go up to it. */
#define TITLE_ALPHA_MAX 0x80
/* Frames the input stays locked after a cursor move. */
#define TITLE_INPUT_LOCKOUT_FRAMES 4
/* Number of menu rows (gTitleState.rowEntry, gTitleRowY). */
#define TITLE_MENU_ROWS 4
/* Texture coordinate stride of one menu name, in sixteenths of a texel: 18 rows. The disc pictures use the same. */
#define TITLE_SLOT_TEXTURE_STRIDE 0x120
/* Alignment of the title's file data in memory (rounded up). */
#define TITLE_DATA_ALIGN 64
/* Size of one picture region (the decoded 512 by 448 pixels), each followed by the next. */
#define TITLE_IMAGE_REGION_SIZE 0xE0000
/* The PNG decoder's work area of the original, in the picture's region. The port's decoder takes its own. */
#define TITLE_PNG_WORK_OFFSET 0x1E0000
/* The size of the two title pictures. */
#define TITLE_PICTURE_WIDTH 512
#define TITLE_PICTURE_HEIGHT 448
/* The title pictures were sent and drawn in strips of 112 rows. */
#define TITLE_STRIP_ROWS 0x70
/* Light counts: gTitleLightAngles holds the directions and gTitleLightColors the colours (lights[i + directions]). */
#define TITLE_LIGHT_DIRECTION_COUNT 7
#define TITLE_LIGHT_COLOR_COUNT 8
/* The clip digit of the movie when the title starts. */
#define TITLE_MOVIE_RESTART_INDEX '1'
/* Where the clip digit lies in the movie's file name. */
#define TITLE_MOVIE_DIGIT 7
/* Frames of the title before its music starts; the frame counter is then saturated at TITLE_FRAMES_DONE. */
#define TITLE_SOUND_START_FRAMES 150
#define TITLE_FRAMES_DONE 0x1000
/* System sound numbers (seVoiceStartDefault): the cursor move and the accept of an entry. */
#define TITLE_SOUND_CURSOR_MOVE 1
#define TITLE_SOUND_ACCEPT 2
/* The level of the sound effects the title sets (soundEffectReturnSet). */
#define TITLE_SOUND_EFFECT_LEVEL 0x3265
/* The card request that answers whether a slot holds a save of the game (save_found). */
#define TITLE_MC_REQUEST_EXIST 2
/* The size of the movie, and the line its top lies on. */
#define TITLE_MOVIE_WIDTH 512
#define TITLE_MOVIE_HEIGHT 448
#define TITLE_MOVIE_ORIGIN_Y 20
/* The sound work area behind the motion file. */
#define TITLE_SOUND_WORK_SIZE 0x80000
/* The music of the title, its level and the step of its ramp. */
#define TITLE_MUSIC_LEVEL 96
#define TITLE_MUSIC_RAMP 1
/* The menu bars and the entry under the cursor (texture words of the object texture: base block 0x3800, width 16,
 * 8-bit indices, the palettes at blocks 0x3B0C, 0x3B18 and 0x3B08, the texture's alpha used, modulated). */
#define TITLE_TEX_BAR_SELECTED 0x2007618669343800ULL
#define TITLE_TEX_BAR 0x2007630669343800ULL
#define TITLE_TEX_LABELS 0x2007610669343800ULL
/* The tests of the original's draws: depth test on and always passing, and the same with the alpha test that lets
 * only texels with an alpha above 0 through. The fade-in's test fails every pixel and writes colour alone. */
#define TITLE_TEST_DEPTH_ALWAYS 0x30000
#define TITLE_TEST_ALPHA_ABOVE_0 0x3000D
#define TITLE_TEST_COLOR_ONLY 0x31001
/* The colour that leaves texels as they are when it modulates them, without its alpha. */
#define TITLE_COLOR_NEUTRAL 0x808080u

void x3_xglFontPrintDirect(const char *text);
unsigned short x3_xglSRand(void);
s32 x3_soundEffectReturnSet(s32 requestedVolume);
void *x3_soundWorkSource(s32 soundSlotNumber, void *workBuffer, s32 workBufferSize);
unsigned char *x3_XenoActorPoolInitDefault(void);
XenoActor *x3_XenoActorAlloc(void);
void x3_XenoActorDoit(void);
void x3_XenoActorDisp(void);
void x3_pxySetFieldMode(s32 enabled);
void x3_pxyModelRenderStateLoadLight(const void *lightSet);
void x3_pxyEnableFlag800000(void);
void x3_nmlModelSetFlagBit80000(void);
s32 x3_saveScreenRun(s32 mode);
int x3_saveScreenOptionsRun(void);

/* A decoded title picture: its pixels in upper memory and the image the render services draw. */
typedef struct TitlePicture {
    u8 *pixels;
    ZrImage *image;
} TitlePicture;

/* The state of the title screen. */
typedef struct TitleState {
    TitlePicture titlePicture;      /* the decoded title1.png, drawn in the text pass */
    TitlePicture backgroundPicture; /* the decoded titlebg.png, drawn with the menu */
    void *textures;                 /* the texture set titleobj.xtx */
    XenoActor *actor;
    u8 *model;
    u8 *modelB;
    u8 *modelC;
    u8 *motion;
    s32 cursorRow; /* menu row under the cursor */
    s32 unk_24;
    short fade_level;
    short unk_2A;
    short menuAlpha;
    unsigned char unk_2E;
    unsigned char disc;      /* the disc number */
    signed char rowEntry[4]; /* entry shown in each menu row, -1 for none */
    float lights[24][4];
} TitleState;

static TitleState gTitleState;

/* PORT: the entry of the options, which the port adds after the entries of the disc. The object texture has no row
 * for it: its picture is made from a table (titleOptionsImage). */
#define TITLE_ENTRY_OPTIONS 3
#define TITLE_OPTIONS_WIDTH 120
#define TITLE_OPTIONS_HEIGHT 18
#include "title_options_label.inc"

/* PORT: the title comes back to the options entry when the options that it opened close. */
static int titleBackToOptions;

/* Result of the title's cursor row -2 case: always 0. */
int x3_titleZeroResult(void) {
    return 0;
}

/* Kept the picture on show: the original copied the page on show into the work page (used by
 * titleFadeTransition), and at half size into aux_page (read by the title menu's fade-in). Keep a
 * separate copy in X3_FRAME_CAPTURE_AUX so the title model's glow pass drawing into X3_PAGE_WORK
 * (X3_FRAME_CAPTURE_FLIP) does not overwrite the fade-in picture on frame 0. */
void x3_titleSendFrameTags(void) {
    ZrFrame *frame;

    x3_xglRenderCopyDisplayToWork();
    frame = x3_frame_current();
    if (frame != 0) {
        zr_target_capture(frame, X3_FRAME_CAPTURE_AUX);
    }
}

/* Per-frame hook of the title loop; empty in this build. */
void x3_titleFrameHookNoOp(void) {}

/*
 * PORT: the pictures between two logic frames. The fade of the kept picture and the alpha of the
 * title and its entries move by a small step once per logic frame; a picture at the part r of a
 * logic frame shows each on its way from the value that the logic frame before drew. A value that
 * jumps shows the logic frame's value.
 */
static s16 titleDrawnFade;
static s16 titleDrawnMenuAlpha;

static int titleShown(int before, int now, int step) {
    if (now - before > step || before - now > step) {
        return now;
    }
    return x3_StepShownBetween(before, now, x3_StepShown);
}

static void titleKeepDrawn(void) {
    titleDrawnFade = gTitleState.fade_level;
    titleDrawnMenuAlpha = gTitleState.menuAlpha;
}

/* Draws a title picture as the original drew it: four strips of 112 rows over the whole 512 by 448 picture, at the
 * given depth, the texels with their own alpha multiplied by the menu's alpha (the last strip at full alpha), only
 * texels with an alpha above 0, mixed as (Cs - Cd) * As + Cd. Each texel lies on one pixel. */
void x3_titleSendBackground(const TitlePicture *picture, u32 depth) {
    ZrState state;
    X3DrawVertex corners[2];
    int alpha;
    int stripRow;
    int stripTop = 0;

    if (picture->image == 0) {
        return;
    }
    x3_draw_state(&state);
    x3_draw_test_word(&state, TITLE_TEST_ALPHA_ABOVE_0);
    x3_draw_blend(&state, 0, 1, 0, 1, 0);
    state.texture.kind = ZR_TEXTURE_IMAGE;
    state.texture.image = picture->image;
    state.texture_function = ZR_TFX_MODULATE;
    state.texture_alpha = 1;
    /* The sampling of the menu entries drawn before stays: clamped, linear. */
    state.clamp_u = 1;
    state.clamp_v = 1;
    x3_draw_filter(&state, 1);
    alpha = titleShown(titleDrawnMenuAlpha, gTitleState.menuAlpha, 16);
    for (stripRow = -0xE0; stripRow < 0xE0; stripRow += TITLE_STRIP_ROWS) {
        if (stripRow == TITLE_STRIP_ROWS) {
            alpha = TITLE_ALPHA_MAX;
        }
        memset(corners, 0, sizeof(corners));
        corners[0].x = X3_DRAW_X(0x6FF8);
        corners[0].y = X3_DRAW_Y(stripRow * 16 + 0x7FF7);
        corners[0].z = depth;
        corners[0].v = stripTop << 4;
        corners[1].x = X3_DRAW_X(0x8FF8);
        corners[1].y = X3_DRAW_Y(stripRow * 16 + 0x86F7);
        corners[1].z = depth;
        corners[1].rgba = TITLE_COLOR_NEUTRAL | ((u32)alpha << 24);
        corners[1].u = TITLE_PICTURE_WIDTH << 4;
        corners[1].v = (stripTop + TITLE_STRIP_ROWS) << 4;
        x3_draw_primitives(&state, X3_DRAW_SPRITES, corners, 2, TITLE_PICTURE_WIDTH, TITLE_PICTURE_HEIGHT);
        stripTop += TITLE_STRIP_ROWS;
    }
}

/* Text pass callback (xglFontPrintExtFunc): draws the title picture title1.png over the models, at the nearest
 * depth. The original closed the text's open direct block, added the strips of the picture and opened it again. */
void x3_titleVifPacketReopen(FontDrawCursor *cursor, void *argument) {
    (void)cursor;
    (void)argument;
    x3_frame_layer_begin(ZR_LAYER_INTERFACE);
    x3_titleSendBackground(&gTitleState.titlePicture, 0xFFFFFFu);
    /* PORT: the title is two pictures of the original's width with the models between them. Beside them a wider
     * picture is black. */
    x3_picture_black_sides();
    x3_frame_layer_end();
}

/* One vertex of the menu's bands: x and y as the original's registers had them, the colour, and whether the vertex
 * only starts a new strip (the drawing kick of the vertex was off). */
typedef struct TitleBandVertex {
    u16 x;
    u16 y;
    u8 rgba[4];
    u8 startsStrip;
} TitleBandVertex;

/* The menu's bands: one triangle strip of 20 vertices with gouraud shading over the whole width, which the two
 * strip breaks cut into three strips (the top band, the middle band, the bottom band). In the original's packet
 * both priming vertices of each new strip had the GS no-drawing-kick bit set; startsStrip marks only the first
 * vertex of each new strip. */
#define TITLE_BAND_VERTICES 20
static const TitleBandVertex titleBands[TITLE_BAND_VERTICES] = {
    {0x6FF8, 0x71F7, {255, 255, 255, 128}, 0}, {0x8FF8, 0x71F7, {255, 255, 255, 128}, 0},
    {0x6FF8, 0x7337, {255, 255, 255, 128}, 0}, {0x8FF8, 0x7337, {255, 255, 255, 128}, 0},
    {0x6FF8, 0x7767, {192, 192, 192, 0}, 0},   {0x8FF8, 0x7767, {192, 192, 192, 0}, 0},
    {0x6FF8, 0x7337, {255, 255, 255, 128}, 1}, {0x8FF8, 0x7337, {255, 255, 255, 128}, 0},
    {0x6FF8, 0x7977, {192, 192, 192, 77}, 0},  {0x8FF8, 0x7977, {192, 192, 192, 77}, 0},
    {0x6FF8, 0x80F7, {192, 192, 192, 77}, 0},  {0x8FF8, 0x80F7, {192, 192, 192, 77}, 0},
    {0x6FF8, 0x8737, {255, 255, 255, 128}, 0}, {0x8FF8, 0x8737, {255, 255, 255, 128}, 0},
    {0x6FF8, 0x8307, {192, 192, 192, 0}, 1},   {0x8FF8, 0x8307, {192, 192, 192, 0}, 0},
    {0x6FF8, 0x8737, {255, 255, 255, 128}, 0}, {0x8FF8, 0x8737, {255, 255, 255, 128}, 0},
    {0x6FF8, 0x8DF7, {255, 255, 255, 128}, 0}, {0x8FF8, 0x8DF7, {255, 255, 255, 128}, 0}};

/* Draws the menu's bands: depth test always passing, depth 0, mixed as (Cs - Cd) * As + Cd. They run across the
 * whole picture, a wide one too. */
static void titleDrawBands(void) {
    X3DrawVertex strip[TITLE_BAND_VERTICES];
    ZrState state;
    int count = 0;
    int i;

    x3_draw_state(&state);
    x3_draw_test_word(&state, TITLE_TEST_DEPTH_ALWAYS);
    x3_draw_blend(&state, 0, 1, 0, 1, 0);
    state.anchor = ZR_ANCHOR_SPAN;
    for (i = 0; i <= TITLE_BAND_VERTICES; i++) {
        if (i == TITLE_BAND_VERTICES || (titleBands[i].startsStrip && count > 0)) {
            x3_draw_primitives(&state, X3_DRAW_TRIANGLE_STRIP, strip, count, 0, 0);
            count = 0;
            if (i == TITLE_BAND_VERTICES) {
                break;
            }
        }
        memset(&strip[count], 0, sizeof(strip[count]));
        strip[count].x = X3_DRAW_X(titleBands[i].x);
        strip[count].y = X3_DRAW_Y(titleBands[i].y);
        strip[count].rgba = (u32)titleBands[i].rgba[0] | ((u32)titleBands[i].rgba[1] << 8) |
                            ((u32)titleBands[i].rgba[2] << 16) | ((u32)titleBands[i].rgba[3] << 24);
        count++;
    }
}

/* One sprite of the object texture (a menu bar, a menu name or the disc picture): corners in the original's
 * register coordinates, v0 and v1 the rows in sixteenths of a texel, u from 0 to u1. Clamped, linear, the texels'
 * alpha multiplied by the menu's alpha, mixed as (Cs - Cd) * As + Cd, depth test always passing, depth 0. */
static void titleSpriteDraw(ZrState *state, int x0, int y0, int x1, int y1, int u1, int v0, int v1, int width,
                            int height);

static void titleSlotSprite(u64 tex0, int x0, int y0, int x1, int y1, int u1, int v0, int v1) {
    ZrState state;
    int width;
    int height;

    x3_draw_state(&state);
    if (!x3_draw_texture_word(&state, tex0, &width, &height)) {
        return;
    }
    titleSpriteDraw(&state, x0, y0, x1, y1, u1, v0, v1, width, height);
}

/* The sprite of titleSlotSprite with the texture that state names, of width by height texels. */
static void titleSpriteDraw(ZrState *state, int x0, int y0, int x1, int y1, int u1, int v0, int v1, int width,
                            int height) {
    X3DrawVertex corners[2];

    x3_draw_test_word(state, TITLE_TEST_DEPTH_ALWAYS);
    x3_draw_blend(state, 0, 1, 0, 1, 0);
    state->clamp_u = 1;
    state->clamp_v = 1;
    x3_draw_filter(state, 1);
    memset(corners, 0, sizeof(corners));
    corners[0].x = X3_DRAW_X(x0);
    corners[0].y = X3_DRAW_Y(y0);
    corners[0].v = v0;
    corners[1].x = X3_DRAW_X(x1);
    corners[1].y = X3_DRAW_Y(y1);
    corners[1].rgba = TITLE_COLOR_NEUTRAL | ((u32)titleShown(titleDrawnMenuAlpha, gTitleState.menuAlpha, 16) << 24);
    corners[1].u = u1;
    corners[1].v = v1;
    x3_draw_primitives(state, X3_DRAW_SPRITES, corners, 2, width, height);
}

/* PORT: the picture of the options entry, as the rows of the object texture are: the colour of the letters with their
 * coverage as alpha, on the original's scale (128 opaque). Filled when it is made: x3_Title releases it. */
static ZrImage *titleOptionsFilled;

static ZrImage *titleOptionsImage(void) {
    static unsigned char pixels[sizeof(titleOptionsAlpha) * 4];
    ZrImage *image = x3_picture_image(titleOptionsAlpha, TITLE_OPTIONS_WIDTH, TITLE_OPTIONS_HEIGHT);
    size_t i;

    if (image == 0 || image == titleOptionsFilled) {
        return image;
    }
    for (i = 0; i < sizeof(titleOptionsAlpha); i++) {
        unsigned char *texel = &pixels[i * 4];

        texel[0] = texel[1] = texel[2] = TITLE_OPTIONS_INK;
        texel[3] = (unsigned char)((titleOptionsAlpha[i] * 128 + 127) / 255);
    }
    zr_image_update(image, pixels);
    titleOptionsFilled = image;
    return image;
}

/* PORT: the options entry at the corners of a menu name, drawn as the names of the object texture are. */
static void titleOptionsSprite(int x0, int y0, int x1, int y1) {
    ZrState state;
    ZrImage *image = titleOptionsImage();

    if (image == 0) {
        return;
    }
    x3_draw_state(&state);
    state.texture.kind = ZR_TEXTURE_IMAGE;
    state.texture.slot = 0;
    state.texture.image = image;
    state.texture_alpha = 1;
    state.texture_function = ZR_TFX_MODULATE;
    titleSpriteDraw(&state, x0, y0, x1, y1, TITLE_OPTIONS_WIDTH * 16, 0, TITLE_OPTIONS_HEIGHT * 16, TITLE_OPTIONS_WIDTH,
                    TITLE_OPTIONS_HEIGHT);
}

extern u16 x3_gTitleRowY[];

/* Draws the title menu: the bands, one bar and one name per menu row, the disc picture and the background picture,
 * queues the title picture for the text pass, sets the fade of the model, and draws the fade-in while it lasts. */
void x3_titleDrawMenu(void) {
    int rowIndex;
    int u1;
    u64 tex0;

    x3_frame_layer_begin(ZR_LAYER_INTERFACE);
    titleDrawBands();
    x3_xglPacketTextureTrans(gTitleState.textures);
    u1 = 0x8C0;
    for (rowIndex = 0; rowIndex < TITLE_MENU_ROWS; rowIndex++) {
        int posX;
        int posY;
        int width;
        int height;
        int u;
        int y;

        y = x3_gTitleRowY[rowIndex];
        tex0 = TITLE_TEX_BAR_SELECTED;
        height = 0x11;
        u = 0x700;
        posX = 0xB7;
        posY = y + 1;
        width = 0x8D;
        if (gTitleState.cursorRow != rowIndex) {
            tex0 = TITLE_TEX_BAR;
            posY = y + 4;
            u = 0x810;
            posX = 0xCF;
            width = 0x5D;
            height = 0xB;
        }
        if (gTitleState.rowEntry[rowIndex] != -1) {
            int xPos = posX * 16 + 0x6FF8;
            int yPos = posY * 16 + 0x71F7;

            titleSlotSprite(tex0, xPos, yPos, xPos + width * 16, yPos + height * 16, u1, u, u + 0x110);
        }
    }
    u1 = 0x780;
    tex0 = TITLE_TEX_LABELS;
    for (rowIndex = 0; rowIndex < 5; rowIndex++) {
        int posX;
        int posY;
        int width;
        int height;
        int slotIndex;

        posX = 0xC3;
        posY = x3_gTitleRowY[rowIndex];
        width = 0x78;
        height = 0x12;
        if (gTitleState.cursorRow != rowIndex) {
            posX = 0xD7;
            width = 0x50;
            posY += 3;
            height = 0xC;
        }
        if (rowIndex == 4) {
            break;
        }
        slotIndex = gTitleState.rowEntry[rowIndex];
        if (slotIndex != -1) {
            int slotOffset = slotIndex * TITLE_SLOT_TEXTURE_STRIDE;
            int xPos = posX * 16 + 0x6FF8;
            int yPos = posY * 16 + 0x71F7;

            if (slotIndex == TITLE_ENTRY_OPTIONS) {
                /* PORT: the options entry has a picture of its own, of the size of a row. */
                titleOptionsSprite(xPos, yPos, xPos + width * 16, yPos + height * 16);
            } else {
                titleSlotSprite(tex0, xPos, yPos, xPos + width * 16, yPos + height * 16, u1, slotOffset,
                                slotOffset + TITLE_SLOT_TEXTURE_STRIDE);
            }
        }
    }
    /* The disc picture: rows 0x36 + 18 * disc of the object texture, 120 by 18 pixels at (195, 312). */
    titleSlotSprite(tex0, 0x7C28, 0x8577, 0x83A8, 0x8697, u1, gTitleState.disc * TITLE_SLOT_TEXTURE_STRIDE + 0x360,
                    gTitleState.disc * TITLE_SLOT_TEXTURE_STRIDE + 0x480);
    x3_titleSendBackground(&gTitleState.backgroundPicture, 0);
    x3_frame_layer_end();
    x3_xglFontPrintExtFunc(0, x3_titleVifPacketReopen, 0);
    if (!x3_StepDrawRun) {
        if (gTitleState.menuAlpha < TITLE_ALPHA_MAX) {
            gTitleState.actor->drawFlags |= ACTOR_STATE_FADING;
            gTitleState.actor->alpha = gTitleState.menuAlpha * 0.0078125f;
        } else {
            gTitleState.actor->drawFlags &= ~ACTOR_STATE_FADING;
            gTitleState.actor->alpha = 1.0f;
        }
    }
    {
        const int fade = titleShown(titleDrawnFade, gTitleState.fade_level, 4);

        if (fade > 0) {
            /*
             * The fade-in: the kept picture over the whole frame, its texels as they are, mixed as (Cs - Cd) * FIX + Cd
             * with FIX the fade level, colour written alone. The original sampled its copy at half size, linearly. It
             * lies before the models and the title picture, which the text pass draws after it.
             */
            ZrFrame *frame = x3_frame_current();
            ZrState state;

            if (frame != 0) {
                x3_frame_layer_begin(ZR_LAYER_POST);
                x3_draw_state(&state);
                x3_draw_test_word(&state, TITLE_TEST_COLOR_ONLY);
                x3_draw_blend(&state, 0, 1, 2, 1, fade);
                state.texture_function = ZR_TFX_DECAL;
                state.texture_alpha = 1;
                state.clamp_u = 1;
                state.clamp_v = 1;
                x3_draw_filter(&state, 1);
                zr_fx_draw_capture(frame, X3_FRAME_CAPTURE_AUX, &state, 0, TITLE_COLOR_NEUTRAL | 0x80000000u);
                x3_frame_layer_end();
            }
        }
    }
}

#define TITLE_FADE_MAX 0x80

/* The kept picture over the whole frame, its colours multiplied by the three levels (128 leaves them as they are),
 * without mixing, depth test always passing. */
static void titleDrawFadeBuffer(int red, int green, int blue) {
    ZrFrame *frame = x3_frame_current();
    ZrState state;

    if (frame == 0) {
        return;
    }
    x3_frame_layer_begin(ZR_LAYER_POST);
    x3_draw_state(&state);
    x3_draw_test_word(&state, TITLE_TEST_DEPTH_ALWAYS);
    state.texture_function = ZR_TFX_MODULATE;
    state.texture_alpha = 0;
    zr_fx_draw_capture(frame, X3_FRAME_CAPTURE_FLIP, &state, 0,
                       (u32)red | ((u32)green << 8) | ((u32)blue << 16) | 0x80000000u);
    x3_frame_layer_end();
}

/*
 * PORT: the fade when the title is left runs as a loop of pieces: each picture shows the levels of the kept picture on
 * their way from the logic frame before's to the logic frame's (the first logic frame shows its own levels).
 */
static int titleFadeFrom[3];
static int titleFadeTo[3];

static void titleDrawFadeShown(void) {
    titleDrawFadeBuffer(x3_StepShownBetween(titleFadeFrom[0], titleFadeTo[0], x3_StepShown),
                        x3_StepShownBetween(titleFadeFrom[1], titleFadeTo[1], x3_StepShown),
                        x3_StepShownBetween(titleFadeFrom[2], titleFadeTo[2], x3_StepShown));
}

/* The pictures before the next logic frame's start, then the frame that holds it. */
static void titleFadeFrameBegin(void) {
    while (!x3_StepLoopFrameBegin()) {
        x3_StepLoopDrawRunBegin();
        titleDrawFadeShown();
        x3_StepLoopDrawRunEnd();
    }
}

/* The levels of the logic frame: the levels before are those of the logic frame before, or these for the first. */
static void titleFadeLevels(int red, int green, int blue, int first) {
    titleFadeFrom[0] = first ? red : titleFadeTo[0];
    titleFadeFrom[1] = first ? green : titleFadeTo[1];
    titleFadeFrom[2] = first ? blue : titleFadeTo[2];
    titleFadeTo[0] = red;
    titleFadeTo[1] = green;
    titleFadeTo[2] = blue;
}

/* Title fade: steps the fade level down to zero and draws the kept picture darkened by it each frame (mode 0 grey,
 * mode 1 toward blue, mode -1 one step), then keeps the last picture. */
void x3_titleFadeTransition(int fadeMode) {
    int fullLevel;
    int levels[3];
    int first = 1;

    gTitleState.fade_level = TITLE_FADE_MAX;
    if (fadeMode < 0) {
        gTitleState.fade_level = 1;
    }
    if (gTitleState.fade_level > 0) {
        do {
            titleFadeFrameBegin();
            fullLevel = TITLE_FADE_MAX;
            if (fadeMode == 0) {
                gTitleState.fade_level -= 16;
            } else {
                gTitleState.fade_level -= 4;
            }
            if (gTitleState.fade_level < 0) {
                gTitleState.fade_level = 0;
            }
            if (fadeMode == 0) {
                levels[2] = gTitleState.fade_level;
                levels[1] = gTitleState.fade_level;
                levels[0] = gTitleState.fade_level;
            } else {
                int progress = fullLevel - gTitleState.fade_level;
                int scaledProgress = progress * 3;

                levels[2] = gTitleState.fade_level;
                levels[0] = fullLevel - progress * 2;
                if (levels[0] < 0) {
                    levels[0] = 0;
                }
                levels[1] = fullLevel - scaledProgress / 2;
                if (levels[1] < 0) {
                    levels[1] = 0;
                }
            }
            titleFadeLevels(levels[0], levels[1], levels[2], first);
            first = 0;
            titleDrawFadeShown();
            x3_StepLoopFrameEnd();
            if (gTitleState.fade_level == 0) {
                titleFadeFrameBegin();
                titleFadeLevels(levels[0], levels[1], levels[2], 0);
                titleDrawFadeShown();
                x3_StepLoopFrameEnd();
            }
        } while (gTitleState.fade_level > 0);
    }
    if (zstep_active() && x3_step_freeze()) {
        /* PORT: under X3_STEP_FREEZE=1, x3_StepReached is already 1.0f so x3_StepLoopFinish returns
         * immediately without draining the remaining display frames of the last fade logic frame. */
        while (!x3_xglStepRoundTick()) {
            if (x3_StepLoopFrameBegin()) {
                break;
            }
            x3_StepLoopDrawRunBegin();
            titleDrawFadeShown();
            x3_StepLoopDrawRunEnd();
        }
        x3_StepLoopLeave();
    } else {
        x3_StepLoopFinish(titleDrawFadeShown);
    }
    x3_titleSendFrameTags();
    x3_xglSleep();
}

/* The file name of the title movie. Its clip digit, at TITLE_MOVIE_DIGIT, changes from clip to clip. */
extern char x3_gTitleMovieName[];
/* The clips that may follow each clip, two for each of the digits 1, 2 and 3. */
extern const char x3_gTitleMovieSuccessors[];

/* Starts the title movie: clip 1 when the title starts, else one of the two clips that may follow the current one,
 * picked by xglSRand() & 1.
 *
 * The original wrote the digit into the literal of the name, and read the successors through a table address placed
 * 0x62 bytes (twice the digit '1') before the string "231312". */
void x3_titleAdvanceMovie(MoviePlayerRecord *movie, s32 restartClip) {
    if (restartClip != 0) {
        x3_gTitleMovieName[TITLE_MOVIE_DIGIT] = TITLE_MOVIE_RESTART_INDEX;
    } else {
        x3_gTitleMovieName[TITLE_MOVIE_DIGIT] =
            x3_gTitleMovieSuccessors[(x3_gTitleMovieName[TITLE_MOVIE_DIGIT] - '1') * 2 + (x3_xglSRand() & 1)];
    }
    x3_moviePlayerStartFile(movie, x3_gTitleMovieName);
}

extern const char x3_gTitleFontModeText[];
extern char x3_gTitleTexturePath[];
extern char x3_gTitleMenuTexturePath[];
extern const char x3_gTitleBackgroundPath[];
extern const char x3_gTitleModelPath[];
extern const char x3_gTitleMotionPath[];
extern float x3_gTitleLightAngles[TITLE_LIGHT_DIRECTION_COUNT][2];
extern Vector4 x3_gTitleLightColors[TITLE_LIGHT_COLOR_COUNT];
extern Vector4 x3_gTitleLightDirection;

/* The size of a file rounded up to TITLE_DATA_ALIGN. */
static u32 titleAligned(int fileSize) {
    return ((u32)fileSize + (TITLE_DATA_ALIGN - 1)) & (u32)-TITLE_DATA_ALIGN;
}

/* Reads a PNG picture of the title and decodes it into its region: the file goes to the region after it, the pixels
 * to the region itself. Then makes the image the frames draw. Nothing when the disc has no such file. */
static void titleLoadPicture(TitlePicture *picture, const char *path, u8 *region) {
    X3PngContext pngContext;
    int width;
    int height;

    picture->pixels = region;
    picture->image = 0;
    if (x3_xglCdGetFileSize(path) <= 0) {
        return;
    }
    pngContext.source = region + TITLE_IMAGE_REGION_SIZE;
    pngContext.pixels = region;
    x3_xglCdReadFile(path, pngContext.source, 0, 0);
    x3_pngContextInit(&pngContext, region + TITLE_PNG_WORK_OFFSET);
    x3_pngContextReadInfo(&pngContext, TITLE_IMAGE_REGION_SIZE);
    x3_pngContextReadImage(&pngContext, region);
    width = pngContext.width;
    height = pngContext.height;
    if (width <= 0 || height <= 0) {
        return;
    }
    picture->image = x3_picture_image(region, width, height);
    if (picture->image != 0) {
        zr_image_update(picture->image, region);
    }
}

/* PORT: whether the store holds a valid automatic save, which is a save to continue from too. */
static int titleAutosaveFound(void) {
    ZsvStore *store = x3_saves_store();
    ZsvSlotInfo info;

    return store != 0 && zsv_slot_info(store, ZSV_SLOT_AUTOSAVE, &info) == Z_OK && info.state == ZSV_SLOT_VALID;
}

/*
 * PORT: a frame that holds no start of a logic frame draws the title scene again as the logic frame
 * before it left it, with no time gone by (x3_StepDrawRun): the background movie's current frame,
 * the cameras and the actors at the part of the logic frame that the picture shows, the settings of
 * the model library's frame and light that the logic frame gave, and the title menu and its text
 * callback at the interpolated fade and alpha.
 */
static void titleDrawRun(MoviePlayerRecord *movie) {
    x3_StepDrawRun = 1;
    x3_StepShown = x3_StepReached;
    x3_xglStudioStepShow(x3_StepReached);
    x3_pxyFrameSettingsAgain();
    x3_moviePlayerPause(movie, 1);
    x3_moviePlayerUpdate(movie);
    x3_moviePlayerPause(movie, 0);
    x3_pxyModelRenderStateLoadLight(gTitleState.lights);
    x3_XenoActorDrawAgainBegin();
    x3_XenoActorDisp();
    x3_titleDrawMenu();
    x3_xglRenderFontAgain = 1;
    x3_xglSleepFrame();
    x3_xglRenderFontAgain = 0;
    x3_StepDrawRun = 0;
}

/* The title screen: loads the title data, runs the menu loop until an entry is accepted, then returns the screen to run
 * next (TITLE_SELECT_ in main/control_entry.h). */
int x3_Title(void) {
    MoviePlayerRecord movie;
    int save_found[3];
    McSlotState mcStatus[4];
    McFileRequest directoryRequest;
    McFileRequest *directoryRequestPtr;
    CameraTravel *travel;
    XenoActor *actor;
    u8 *region;
    s32 modelOffsets[5];
    int fileSize;
    int inputLockout;
    int moveDir;
    int padRepeat;
    int nextRow;
    int frames;
    int i;
    int disc;

    frames = 0;
    memset(&x3_gGameLoopRuntimeStorage, 0, sizeof(x3_gGameLoopRuntimeStorage));
    x3_xglPadSetDefaults();
    x3_xglRenderGlobalFadeReset();
    x3_slotReleaseFixedSlots();
    x3_xglRenderClearDepth();
    x3_soundEffectReturnSet(TITLE_SOUND_EFFECT_LEVEL);
    x3_xglFontPrintDirect(x3_gTitleFontModeText);
    x3_titleSendFrameTags();
    do {
        mcStatus[0].value = x3_xglMcMain();
    } while (mcStatus[0].pair.slot0 == LOGO_MC_STATUS_BUSY || mcStatus[0].pair.slot0 == LOGO_MC_STATUS_ERROR ||
             mcStatus[0].pair.slot1 == LOGO_MC_STATUS_BUSY || mcStatus[0].pair.slot1 == LOGO_MC_STATUS_ERROR);
    directoryRequestPtr = &directoryRequest;
    /* PORT: the original left the size and the callback of the request as its stack held them. */
    memset(&directoryRequest, 0, sizeof(directoryRequest));
    directoryRequest.saveNumber = -1;
    directoryRequest.bufferAddress = x3_gMcDirectoryBuffer;
    x3_xglMcRequest(0, TITLE_MC_REQUEST_EXIST, directoryRequestPtr, &save_found[0]);
    x3_xglMcRequest(1, TITLE_MC_REQUEST_EXIST, directoryRequestPtr, &save_found[1]);
    save_found[2] = -1;
    x3_xglFontLoad(1, 0);
    for (;;) {
        disc = x3_xglCdDiskCheck();
        /* PORT: with both discs converted the title shows the disc of the last save, or disc 1 without a save. */
        if (disc == CD_DISC_FLAGS_BOTH) {
            disc = x3_last_save_disc();
        }
        if (disc == 1 || disc == 2) {
            gTitleState.disc = disc;
            break;
        }
    }
    while (x3_xglCdServiceIfPending() != 0) {
    }
    x3_xglGetLanguageCode(x3_gTitleTexturePath + 4);
    x3_xglGetLanguageCode(x3_gTitleMenuTexturePath + 4);
    gTitleState.textures = x3_memUpperAt(X3_UPPER_TITLE_ASSETS);
    fileSize = x3_xglCdGetFileSize(x3_gTitleMenuTexturePath);
    x3_xglCdReadFile(x3_gTitleMenuTexturePath, gTitleState.textures, 0, 0);
    x3_picture_set_load(gTitleState.textures, x3_gTitleMenuTexturePath);
    region = (u8 *)gTitleState.textures + titleAligned(fileSize);
    titleLoadPicture(&gTitleState.titlePicture, x3_gTitleTexturePath, region);
    region += TITLE_IMAGE_REGION_SIZE;
    titleLoadPicture(&gTitleState.backgroundPicture, x3_gTitleBackgroundPath, region);
    region += TITLE_IMAGE_REGION_SIZE;
    gTitleState.model = region;
    fileSize = x3_xglCdGetFileSize(x3_gTitleModelPath);
    gTitleState.motion = gTitleState.model + titleAligned(fileSize);
    fileSize = x3_xglCdGetFileSize(x3_gTitleMotionPath);
    x3_soundWorkSource(0, gTitleState.motion + titleAligned(fileSize), TITLE_SOUND_WORK_SIZE);
    {
        u8 *modelBase = gTitleState.model;

        x3_xglCdReadFile(x3_gTitleModelPath, modelBase, 0, 0);
        /* The model file's table at 0x40: the offsets of its three parts in words 0, 2 and 4, from the table. */
        modelBase += 0x40;
        memcpy(modelOffsets, modelBase, sizeof(modelOffsets));
        gTitleState.model = modelBase + modelOffsets[0];
        gTitleState.modelB = modelBase + modelOffsets[2];
        gTitleState.modelC = modelBase + modelOffsets[4];
    }
    x3_xglCdReadFile(x3_gTitleMotionPath, gTitleState.motion, 0, 0);
    x3_XenoActorPoolInitDefault();
    actor = x3_XenoActorAlloc();
    gTitleState.actor = actor;
    actor->position.x = actor->position.y = actor->position.z = 0.0f;
    actor->rotation.x = actor->rotation.y = actor->rotation.z = 0.0f;
    actor->rsrc[0] = gTitleState.model;
    actor->rsrc[1] = gTitleState.modelB;
    actor->rsrc[2] = gTitleState.modelC;
    actor->rsrc[4] = gTitleState.motion;
    x3_XenoActorRebuildBuffers(actor);
    x3_XenoActorSetMode(actor, 0);
    travel = &x3_xglStudioGetCamera2(0)->travel;
    travel->fov = 0.69813174f;
    travel->position.x = -0.13f;
    travel->position.y = -1.3f;
    travel->position.z = 10.0f;
    travel->fov_velocity = 0.0f;
    travel->scale = 0.0f;
    travel->rotation.x = 0.0f;
    travel->rotation.y = 0.0f;
    travel->rotation.z = 0.0f;
    for (i = 0; i < TITLE_LIGHT_DIRECTION_COUNT; i++) {
        Vector4 direction;
        Matrix4 matrix;

        x3_xglMatrixStackUnit();
        x3_xglMatrixStackRotX(x3_gTitleLightAngles[i][0]);
        x3_xglMatrixStackRotY(x3_gTitleLightAngles[i][1]);
        x3_xglMatrixStackSave(matrix);
        x3_xglVectorMulMat(&direction, matrix, &x3_gTitleLightDirection);
        gTitleState.lights[i][0] = direction.x;
        gTitleState.lights[i][1] = direction.y;
        gTitleState.lights[i][2] = direction.z;
    }
    for (i = 0; i < TITLE_LIGHT_COLOR_COUNT; i++) {
        gTitleState.lights[i + TITLE_LIGHT_DIRECTION_COUNT][0] = x3_gTitleLightColors[i].x;
        gTitleState.lights[i + TITLE_LIGHT_DIRECTION_COUNT][1] = x3_gTitleLightColors[i].y;
        gTitleState.lights[i + TITLE_LIGHT_DIRECTION_COUNT][2] = x3_gTitleLightColors[i].z;
    }
    x3_pxySetFieldMode(1);
    do {
        x3_xglSleep();
        mcStatus[0].value = x3_xglMcMain();
    } while (mcStatus[0].pair.slot0 == LOGO_MC_STATUS_BUSY || mcStatus[0].pair.slot0 == LOGO_MC_STATUS_ERROR ||
             mcStatus[0].pair.slot1 == LOGO_MC_STATUS_BUSY || mcStatus[0].pair.slot1 == LOGO_MC_STATUS_ERROR);
    /* PORT: an automatic save is a save to continue from too. */
    if (save_found[0] > 0 || save_found[1] > 0 || save_found[2] > 0 || titleAutosaveFound()) {
        gTitleState.cursorRow = 1;
    } else {
        gTitleState.cursorRow = 0;
    }
    gTitleState.unk_24 = -1;
    gTitleState.rowEntry[0] = 0;
    gTitleState.rowEntry[1] = 1;
    gTitleState.rowEntry[2] = 2;
    /* PORT: the options entry after the others, chosen again when the options that it opened close. */
    gTitleState.rowEntry[3] = TITLE_ENTRY_OPTIONS;
    if (titleBackToOptions) {
        gTitleState.cursorRow = 3;
        titleBackToOptions = 0;
    }
    inputLockout = TITLE_INPUT_LOCKOUT_FRAMES;
    x3_titleSendFrameTags();
    gTitleState.fade_level = TITLE_FADE_MAX;
    gTitleState.unk_2A = 96;
    gTitleState.menuAlpha = TITLE_ALPHA_MAX;
    gTitleState.unk_2E = 0;
    x3_moviePlayerSetDimensions(TITLE_MOVIE_WIDTH, TITLE_MOVIE_HEIGHT);
    x3_moviePlayerSetupObject(&movie, x3_memUpperAt(X3_UPPER_MOVIE_WORK), 0);
    movie.origin_y = TITLE_MOVIE_ORIGIN_Y;
    movie.volume = 0;
    x3_titleAdvanceMovie(&movie, 1);
    titleKeepDrawn();
    for (;;) {
        /* PORT: a frame that holds no start of a logic frame draws the title scene again at the part of
         * the logic frame it shows (titleDrawRun). */
        if (!x3_xglStepFrameBegin()) {
            titleDrawRun(&movie);
            continue;
        }
        x3_StepShown = x3_StepReached;
        titleKeepDrawn();
        if (x3_PadData[0].held & PAD_SQUARE) {
            gTitleState.menuAlpha -= 16;
            if (gTitleState.menuAlpha < 0) {
                gTitleState.menuAlpha = 0;
            }
        } else {
            gTitleState.menuAlpha += 16;
            if (gTitleState.menuAlpha > TITLE_ALPHA_MAX) {
                gTitleState.menuAlpha = TITLE_ALPHA_MAX;
            }
        }
        if (gTitleState.menuAlpha == TITLE_ALPHA_MAX) {
            if (inputLockout > 0) {
                inputLockout--;
            } else if (gTitleState.fade_level == 0 && (x3_PadData[0].pressed & (PAD_START | PAD_CIRCLE)) != 0 &&
                       (x3_PadData[0].held & PAD_SOFT_RESET_HELD) == 0) {
                goto accepted; /* kept: a break here changes the code */
            }
            moveDir = 0;
            padRepeat = x3_PadData[0].directionRepeated;
            if ((padRepeat & PAD_UP) != 0) {
                moveDir = -1;
            }
            if ((padRepeat & PAD_DOWN) != 0) {
                moveDir = 1;
            }
            if (moveDir != 0) {
                nextRow = gTitleState.cursorRow;
                for (;;) {
                    nextRow += moveDir;
                    if (nextRow < 0) {
                        nextRow = 0;
                        break;
                    }
                    if (nextRow >= TITLE_MENU_ROWS) {
                        nextRow = gTitleState.cursorRow;
                        break;
                    }
                    if (gTitleState.rowEntry[nextRow] != -1) {
                        break;
                    }
                }
                if (nextRow != gTitleState.cursorRow) {
                    gTitleState.cursorRow = nextRow;
                    x3_seVoiceStartDefault(TITLE_SOUND_CURSOR_MOVE);
                    if (inputLockout < TITLE_INPUT_LOCKOUT_FRAMES) {
                        inputLockout = TITLE_INPUT_LOCKOUT_FRAMES;
                    }
                }
            }
        }
        if (gTitleState.fade_level > 0) {
            gTitleState.fade_level -= 4;
            if (gTitleState.fade_level < 0) {
                gTitleState.fade_level = 0;
            }
        }
        x3_titleFrameHookNoOp();
        if (frames < TITLE_FRAMES_DONE) {
            frames++;
            if (frames > TITLE_SOUND_START_FRAMES) {
                frames = TITLE_FRAMES_DONE;
                x3_soundSlotStop(0);
                x3_soundSlotStartNumbered(0, "M78");
                x3_soundSlotSetVolume(0, 0, 0);
                x3_soundSlotSetVolume(0, TITLE_MUSIC_LEVEL, TITLE_MUSIC_RAMP);
            }
        }
        if (x3_moviePlayerUpdate(&movie) != 0) {
            x3_titleAdvanceMovie(&movie, 0);
        }
        x3_pxyModelRenderStateLoadLight(gTitleState.lights);
        x3_pxyEnableFlag800000();
        x3_nmlModelSetFlagBit80000();
        x3_pxyEnableFlag8();
        x3_XenoActorDoit();
        /* PORT: keep the model library's pre-draw frame settings before XenoActorDisp so per-actor
         * drawFlags bits are not leaked into the start of draw runs. */
        if (zstep_active()) {
            x3_pxyFrameSettingsKeep();
        }
        /* PORT: keep and apply the picture camera before XenoActorDisp so model/map culling matches
         * the camera pxyFlush draws with, and notify the renderer on camera cuts. */
        x3_xglStudioStepKeep(x3_xglStepLogicFrame());
        if (x3_xglStudioStepCut(0)) {
            x3_frame_camera_cut();
        }
        x3_xglStudioStepShow(x3_StepReached);
        x3_XenoActorDisp();
        x3_titleDrawMenu();
        x3_frameEndHook();
        x3_xglSleepFrame();
    }
accepted:
    x3_StepShown = 1.0f;
    x3_seVoiceStartDefault(TITLE_SOUND_ACCEPT);
    x3_moviePlayerReleaseHandle(&movie);
    x3_soundWorkSource(0, 0, 0);
    x3_XenoActorPoolInitDefault();
    x3_titleSendFrameTags();
    x3_xglSleep();
    /* PORT: the title's pictures and texture set are no longer drawn. */
    x3_picture_release(gTitleState.titlePicture.pixels);
    x3_picture_release(gTitleState.backgroundPicture.pixels);
    x3_picture_release(titleOptionsAlpha);
    titleOptionsFilled = 0;
    gTitleState.titlePicture.image = 0;
    gTitleState.backgroundPicture.image = 0;
    x3_picture_set_release(gTitleState.textures);
    /* Cursor rows -2, -1 and 4 and the entry value 4 cannot be produced by the menu logic; they stay as shipped. */
    switch (gTitleState.cursorRow) {
    case -2: x3_gGameBootMode = -2; return x3_titleZeroResult();
    case -1: return TITLE_SELECT_LOGO_SLIDES;
    case 0:
    case 1:
    case 2:
    case 3:
        switch (i = gTitleState.rowEntry[gTitleState.cursorRow]) {
        case 0:
            x3_titleFadeTransition(0);
            x3_gGameBootMode = 0;
            if (x3_saveScreenRun(2) == 0) {
                return TITLE_SELECT_NONE;
            }
            x3_titleSendFrameTags();
            x3_titleFadeTransition(0);
            return TITLE_SELECT_GAME;
        case 1:
            x3_titleFadeTransition(0);
            x3_gGameBootMode = 1;
            if (x3_saveScreenRun(1) == 0) {
                return TITLE_SELECT_NONE;
            }
            return TITLE_SELECT_GAME;
        case 2:
            x3_titleFadeTransition(0);
            x3_gGameBootMode = 2;
            return TITLE_SELECT_DATA_MODE;
        case TITLE_ENTRY_OPTIONS:
            /* PORT: the game's options with the program's settings beside them. The title runs again afterwards. */
            x3_titleFadeTransition(0);
            titleBackToOptions = x3_saveScreenOptionsRun();
            return TITLE_SELECT_NONE;
        case 4: x3_titleFadeTransition(1); return TITLE_SELECT_UNUSED_SLOT;
        default: return TITLE_SELECT_NONE;
        }
    case 4:
        x3_titleFadeTransition(-1);
        x3_gGameBootMode = -1;
        return TITLE_SELECT_GAME;
    default: return TITLE_SELECT_NONE;
    }
}

u16 x3_gTitleRowY[8] = {340, 357, 374, 391, 391, 0, 0, 0};

char x3_gTitleMovieName[16] = "titlebg1.sfd";
const char x3_gTitleMovieSuccessors[8] = "231312";

/* The text Title prints first to reset the font mode. */
const char x3_gTitleFontModeText[] = "$init;";

/* The title resources; the "xx" of the texture paths is replaced by the language code. */
char x3_gTitleTexturePath[24] = "mnu\\xx\\title1.png";
char x3_gTitleMenuTexturePath[24] = "mnu\\xx\\titleobj.xtx";
const char x3_gTitleBackgroundPath[] = "mnu\\titlebg.png";
const char x3_gTitleModelPath[] = "mdl\\obj\\E3obj288.chr";
const char x3_gTitleMotionPath[] = "mnu\\obj288.xap";

float x3_gTitleLightAngles[7][2] = {{5.82561588f, 5.38277721f},
                                    {2.35619402f, 1.36335599f},
                                    {0.359865993f, 3.87982798f},
                                    {0.0f, 0.0f},
                                    {0.0f, 0.0f},
                                    {0.0f, 0.0f},
                                    {1.57079601f, 0.0f}};

Vector4 x3_gTitleLightColors[8] = {{0.800000012f, 0.800000012f, 0.800000012f, 0.0f},
                                   {0.5f, 0.5f, 0.5f, 0.0f},
                                   {0.5f, 0.5f, 0.5f, 0.0f},
                                   {0.0f, 0.0f, 0.0f, 0.0f},
                                   {0.0f, 0.0f, 0.0f, 0.0f},
                                   {0.0f, 0.0f, 0.0f, 0.0f},
                                   {0.25f, 0.25f, 0.25f, 0.0f},
                                   {0.25f, 0.25f, 0.25f, 0.0f}};

Vector4 x3_gTitleLightDirection = {0.0f, 0.0f, 1.0f, 1.0f};

unsigned char x3_gMcDirectoryBuffer[0x2000] = {0};
