#include "common.h"
#include "main/save_screen.h"
#include "main/xgl_camera.h"
#include "shared.h"
#include "main/game_over.h"
#include "main/gr_screen.h"
#include "main/xgl_jpeg.h"
#include "main/fade_ctrl.h"
#include "main/xgl_thread.h"
#include "main/step_loop.h"
#include "main/xenoActor.h"
#include "main/xgl_render.h"
#include "main/xgl_cd.h"
#include "main/xgl_font.h"
#include "main/se_bank_load.h"
#include "main/pad.h"
#include "main/game_camera.h"
#include "main/game_data.h"
#include "main/ytachi_test.h"
#include "main/xgl_studio.h"
#include "main/res_get_path.h"
#include "x2_text.h"
#include "x2_draw.h"
#include "x2_frame.h"
#include "x2_picture.h"

void x2_DrawBack(int alpha);
void x2_redraw_frame(void *framebuffer);

/* The decoded 512x448 image (32-bit pixels) that DrawImage presents, and the buffer the JPEG file of the game-over
 * and ending screens is read into. The original used two fixed areas of memory, the file buffer directly after the
 * image (0x01000000 and 0x010E0000). The file buffer's size is not known from the original: 1 MiB holds a JPEG of
 * this size. */
#define IMAGE_FRAME_BYTES (512 * 448 * 4)
#define IMAGE_LOAD_BYTES 0x100000
static u8 gameOverFrameImage[IMAGE_FRAME_BYTES] __attribute__((aligned(64)));
static u8 gameOverJpegFile[IMAGE_LOAD_BYTES] __attribute__((aligned(64)));
#define IMAGE_LOAD_BUFFER gameOverJpegFile
#define IMAGE_FRAME_BUFFER gameOverFrameImage
/* Intermission and GameDiskChange load their image file this far past
 * the framebuffer. */
#define IMAGE_LOAD_OFFSET 0x100000
/* The GameEnd map: GameOver shows the ending screen when gameWork.mapId is this. */
#define MAP_ID_GAME_END 0x1B91
/* GameEnd's prompt outcome. */
#define END_CHOICE_SAVE 1
#define END_CHOICE_QUIT 2
/* Sound effects of the prompts. */
#define SE_DECIDE 0x1000002
#define SE_CANCEL 0x1000008

extern const char x2_GameEndImagePath[];
extern const char x2_gameOverBgmName[];
extern const char x2_GameOverImagePath[];
extern const char x2_intermissionArchivePath[];

void x2_GameSceneReset(void *framebuffer) {
    x2_xglStudioGetCamera2(0)->state = 1;
    x2_xglRenderClearDepth();
    x2_fadeReset();
    x2_xglRenderGlobalFadeInit();
    x2_XenoActorPoolInitDefault();
    x2_uwamonoResetRecords(-1, 1);
    x2_redraw_frame(framebuffer);
    x2_MenuFileMain(0);
}

/* The pictures these screens show: 512 x 448, 32-bit RGBA. */
#define GAME_OVER_PICTURE_WIDTH 512
#define GAME_OVER_PICTURE_HEIGHT 448
/* The corners of the sprites over the whole picture in the original's drawing space (sixteenths of a pixel, the
 * drawing origin added). */
#define GAME_OVER_SPRITE_X0 0x6FF8
#define GAME_OVER_SPRITE_Y0 0x71F8
#define GAME_OVER_SPRITE_X1 0x8FF8
#define GAME_OVER_SPRITE_Y1 0x8DF8
#define GAME_OVER_COLOR_NEUTRAL 0x80808080u

/* The image the decoded picture is shown with, and what it was filled from: the buffer and a check value of its
 * pixels. The screens draw the same buffer on every frame, and the image is filled again only when the buffer is
 * another one or its pixels changed (a new picture was decoded into it). */
static const char gameOverPictureKey = 0;
static const void *gameOverPictureSource;
static unsigned long long gameOverPictureCheck;

/* A check value of the picture's pixels: FNV-1a over its 32-bit words. */
static unsigned long long gameOverPictureChecksum(const void *pixels) {
    const u32 *word = pixels;
    unsigned long long check = 0xCBF29CE484222325ull;
    int count;

    for (count = 0; count < GAME_OVER_PICTURE_WIDTH * GAME_OVER_PICTURE_HEIGHT; count++) {
        check = (check ^ word[count]) * 0x100000001B3ull;
    }
    return check;
}

/*
 * Puts the 512x448 picture at pixels into the frame, over everything drawn before it in the frame, as the original's
 * image transfer into the buffer shown on screen (frameBufferBase) replaced it: the pixels as they are, no blending,
 * no tests, no depth written. The picture keeps its shape in the middle of a wider picture.
 */
static void gameOverEmitImageUpload(const void *pixels, int frameBufferBase) {
    ZrImage *image;
    unsigned long long check;

    (void)frameBufferBase;
    image = x2_picture_image(&gameOverPictureKey, GAME_OVER_PICTURE_WIDTH, GAME_OVER_PICTURE_HEIGHT);
    if (image == 0) {
        return;
    }
    check = gameOverPictureChecksum(pixels);
    if (pixels != gameOverPictureSource || check != gameOverPictureCheck) {
        zr_image_update(image, pixels);
        gameOverPictureSource = pixels;
        gameOverPictureCheck = check;
    }
    x2_frame_layer_begin(ZR_LAYER_INTERFACE);
    x2_picture_black_sides();
    x2_picture_draw(image, 0, 0, GAME_OVER_PICTURE_WIDTH, GAME_OVER_PICTURE_HEIGHT, 0, 0);
    x2_frame_layer_end();
}

void x2_DrawImage(void *framebuffer) {
    if (framebuffer == 0) {
        return;
    }

    gameOverEmitImageUpload(framebuffer, x2_sRender.display_buffer_base);
}

/* The panels the synopsis screen shows at once (outgoing and incoming), each with an image of its own. */
#define GAME_OVER_PANEL_SLOTS 2

typedef struct GameOverPanelImage {
    const void *pixels; /* the panel's pixels the image was filled from, null for a free slot */
    unsigned long long check;
} GameOverPanelImage;

static GameOverPanelImage gameOverPanelImages[GAME_OVER_PANEL_SLOTS];

/* The image of a panel's pixels, filled when they are new or changed. Null when there is none. */
static ZrImage *gameOverPanelImage(const void *pixels, int width, int height) {
    GameOverPanelImage *slot = 0;
    const u32 *word = pixels;
    unsigned long long check = 0xCBF29CE484222325ull;
    ZrImage *image;
    int count;
    int i;

    for (i = 0; i < GAME_OVER_PANEL_SLOTS; i++) {
        if (gameOverPanelImages[i].pixels == pixels) {
            slot = &gameOverPanelImages[i];
            break;
        }
    }
    if (slot == 0) {
        /* The panels of an earlier screen give their places to the new ones. */
        for (i = 0; i < GAME_OVER_PANEL_SLOTS && gameOverPanelImages[i].pixels != 0; i++) {
        }
        if (i == GAME_OVER_PANEL_SLOTS) {
            for (i = 0; i < GAME_OVER_PANEL_SLOTS; i++) {
                x2_picture_release(&gameOverPanelImages[i]);
                gameOverPanelImages[i].pixels = 0;
            }
            i = 0;
        }
        slot = &gameOverPanelImages[i];
        slot->check = 0;
    }
    image = x2_picture_image(slot, width, height);
    if (image == 0) {
        return 0;
    }
    for (count = 0; count < width * height; count++) {
        check = (check ^ word[count]) * 0x100000001B3ull;
    }
    if (slot->pixels != pixels || slot->check != check) {
        zr_image_update(image, pixels);
        slot->pixels = pixels;
        slot->check = check;
    }
    return image;
}

/*
 * Draws a synopsis panel: its width x height picture at image (32-bit RGBA, qwc quadwords) as one sprite from (x0, y0)
 * to (x1, y1), texels (0, 0) to (u1, v1) (the positions in the original's drawing space, sixteenths of a pixel with
 * the origin added, the texels in sixteenths), colour (0x80, 0x80, 0x80, alpha) modulating the picture with its
 * alpha, blended as (Cs - Cd) * As + Cd, the depth test always passing. The original sent the picture into texture
 * memory first; here it is the image of the panel.
 */
static void gameOverEmitSynopsisPanel(const void *image, int qwc, int width, int height, int alpha, int x0, int y0,
                                      int u1, int v1, int x1, int y1) {
    ZrState state;
    X2DrawVertex corners[2];
    ZrImage *picture;

    (void)qwc;
    if (width <= 0 || height <= 0) {
        return;
    }
    picture = gameOverPanelImage(image, width, height);
    if (picture == 0) {
        return;
    }
    x2_draw_state(&state);
    x2_draw_test(&state, 0, 0, 0, 0, 0, 0, 1, 1);
    x2_draw_blend(&state, 0, 1, 0, 1, 0);
    state.texture.kind = ZR_TEXTURE_IMAGE;
    state.texture.image = picture;
    state.texture_function = ZR_TFX_MODULATE;
    state.texture_alpha = 1;
    memset(corners, 0, sizeof(corners));
    corners[0].x = X2_DRAW_X(x0);
    corners[0].y = X2_DRAW_Y(y0);
    corners[1].x = X2_DRAW_X(x1);
    corners[1].y = X2_DRAW_Y(y1);
    corners[1].u = u1;
    corners[1].v = v1;
    corners[1].rgba = 0x808080u | ((u32)(alpha & 0xFF) << 24);
    x2_frame_layer_begin(ZR_LAYER_INTERFACE);
    x2_draw_primitives(&state, X2_DRAW_SPRITES, corners, 2, width, height);
    x2_frame_layer_end();
}

void x2_GameSynopsisDrawPanel(GameSynopsisPanel *panel, int x, int y, int alpha) {
    int origin_x;
    int origin_y;

    if (panel->image == 0) {
        return;
    }
    if (alpha == 0) {
        return;
    }
    origin_x = 0x6FF8;
    origin_y = 0x71F7;
    gameOverEmitSynopsisPanel(panel->image, panel->qwc, panel->width, panel->height, alpha, x * 16 + origin_x,
                              y * 16 + origin_y, panel->width * 16, panel->height * 16,
                              (x + panel->width) * 16 + origin_x, (y + panel->height) * 16 + origin_y);
}

/* One sprite over the whole picture with the given state and texture size, colour 0x80 in every channel: texels
 * (0, 0) to (0x2000, 0x1C00) in sixteenths, the whole 512 x 448 picture. */
static void gameOverScreenSprite(const ZrState *state, int width, int height) {
    X2DrawVertex corners[2];

    memset(corners, 0, sizeof(corners));
    corners[0].x = X2_DRAW_X(GAME_OVER_SPRITE_X0);
    corners[0].y = X2_DRAW_Y(GAME_OVER_SPRITE_Y0);
    corners[1].x = X2_DRAW_X(GAME_OVER_SPRITE_X1);
    corners[1].y = X2_DRAW_Y(GAME_OVER_SPRITE_Y1);
    corners[1].u = GAME_OVER_PICTURE_WIDTH << 4;
    corners[1].v = GAME_OVER_PICTURE_HEIGHT << 4;
    corners[1].rgba = GAME_OVER_COLOR_NEUTRAL;
    x2_frame_layer_begin(ZR_LAYER_POST);
    x2_draw_primitives(state, X2_DRAW_SPRITES, corners, 2, width, height);
    x2_frame_layer_end();
}

/*
 * Draws the picture kept by GameCopyFrame (the capture X2_FRAME_CAPTURE_FLIP, the original's work buffer) over the
 * whole picture, mixed as (Cs - Cd) * FIX + Cd with FIX = fix: 128 shows the kept picture only, 0 leaves the frame.
 * The depth test always passes and depth 0 is written. The kept picture covers the whole of a wider picture.
 */
static void gameOverEmitBack(int workBufferBase, int fix) {
    ZrState state;

    (void)workBufferBase;
    x2_draw_state(&state);
    x2_draw_test(&state, 0, 0, 0, 0, 0, 0, 1, 1);
    x2_draw_blend(&state, 0, 1, 2, 1, fix);
    state.texture.kind = ZR_TEXTURE_CAPTURE;
    state.texture.slot = X2_FRAME_CAPTURE_FLIP;
    state.texture_function = ZR_TFX_MODULATE;
    state.texture_alpha = 1;
    state.anchor = ZR_ANCHOR_FILL;
    gameOverScreenSprite(&state, GAME_OVER_PICTURE_WIDTH, GAME_OVER_PICTURE_HEIGHT);
}

/* Darkens the whole picture: a grey sprite taken off it as Cd - Cs * FIX with FIX = fix (at 255 the picture is
 * black). */
static void gameOverEmitFade(int fix) {
    ZrState state;

    x2_draw_state(&state);
    x2_draw_test(&state, 0, 0, 0, 0, 0, 0, 1, 1);
    x2_draw_blend(&state, 2, 0, 2, 1, fix);
    state.anchor = ZR_ANCHOR_FILL;
    gameOverScreenSprite(&state, 0, 0);
}

void x2_DrawBack(int alpha) {
    int nonnegative_alpha;

    nonnegative_alpha = alpha < 0 ? 0 : alpha;
    gameOverEmitBack(x2_sRender.vram.work_buffer_base, nonnegative_alpha);
}

/*
 * Keeps the picture for DrawBack. The original copied the buffer being drawn into the buffer shown and that into its
 * work buffer. The render services have one game target, which holds the picture of the frame before at this point
 * (the screens clear only the depth), and the work buffer is the capture slot X2_FRAME_CAPTURE_FLIP: the target is
 * captured into it.
 */
static void gameOverEmitCopyFrame(int drawPage, int displayPage, int workBufferBase) {
    ZrFrame *frame = x2_frame_current();

    (void)drawPage;
    (void)displayPage;
    (void)workBufferBase;
    if (frame != 0) {
        zr_target_capture(frame, X2_FRAME_CAPTURE_FLIP);
    }
}

/* Keeps the picture on screen for the cross-fade of the screens below (see gameOverEmitCopyFrame). */
void x2_GameCopyFrame(void) {
    gameOverEmitCopyFrame(x2_sRender.vram.draw_page, x2_sRender.vram.display_page, x2_sRender.vram.work_buffer_base);
}

void x2_redraw_frame(void *framebuffer) {
    x2_xglSleep();
    x2_DrawImage(framebuffer);
    x2_xglSleep();
    x2_DrawImage(framebuffer);
    x2_xglSleep();
}

/* PORT: the fades of these screens in a loop that advances by pieces (main/step_loop.h). The level steps once per logic
 * frame; a picture between two logic frames draws it on its way from the level that the logic frame before drew, and
 * a frame without a logic frame's start draws the image and the fade again. */
static void gameOverFadeDraw(u8 *framebuffer, int from, int to, int back) {
    const int shown = x2_StepShownBetween(from, to, x2_StepShown);

    x2_DrawImage(framebuffer);
    if (back) {
        x2_DrawBack(shown);
    } else {
        gameOverEmitFade(shown);
    }
}

static void gameOverFadeDrawRun(u8 *framebuffer, int from, int to, int back) {
    x2_StepLoopDrawRunBegin();
    gameOverFadeDraw(framebuffer, from, to, back);
    x2_StepLoopDrawRunEnd();
}

static u8 *gameOverFinishFramebuffer;
static int gameOverFinishFrom;
static int gameOverFinishTo;

static void gameOverFadeFinishDraw(void) {
    gameOverFadeDraw(gameOverFinishFramebuffer, gameOverFinishFrom, gameOverFinishTo, 0);
}

/* The ending screen: fade the ending image in, ask whether to save, and
 * either reset the scene for the save or (after a second confirmation)
 * fade out. */
const char x2_GameEndImagePath[16] = "yajima\\end.jpg";
/* JP: Save Xenosaga Episode II clear data?\n\n○ button: Yes\n\n× button: No
 * EN: Save Xenosaga Episode II clear data?\n\n(O) button: Yes\n\n(X) button: No */
/* JP: Ending without saving.\n\nIs this okay?\n\n○ button: Yes\n\n× button: No
 * EN: Ending without saving.\n\nIs this okay?\n\n(O) button: Yes\n\n(X) button: No */
const char x2_gameOverBgmName[16] = "203_game_over";
const char x2_GameOverImagePath[24] = "yajima\\gameov1.jpg";
const char x2_intermissionArchivePath[16] = "yajima\\im.bin";
/* JP: Save game data?\n\n○ button: Yes\n\n× button: No
 * EN: Save game data?\n\n(O) button: Yes\n\n(X) button: No */

void x2_GameEnd(void) {
    JpegDecodeControl jpeg;
    u8 *framebuffer = IMAGE_FRAME_BUFFER;
    u8 *jpeg_source = IMAGE_LOAD_BUFFER;
    int alpha;
    /* The fade-in hold counter, then the prompt outcome: one variable in
     * the original (separate hold and outcome variables get other
     * registers). */
    int count;
    int buttons;
    int shownFrom;
    int drawn;

    x2_gameWork.resourceId = 10;
    x2_GameCopyFrame();
    x2_xglCdReadFile(x2_GameEndImagePath, jpeg_source, 0, CD_NOTIFY_DUMMY);
    memset(&jpeg, 0, sizeof(jpeg));
    jpeg.source = jpeg_source;
    jpeg.destination = framebuffer;
    x2_xglJpegDecode(&jpeg);
    x2_xglRenderDrawFlipPk(0);
    x2_xglSleep();

    /* Fade the image in, then hold it for 121 more frames. */
    alpha = 128;
    count = 0;
    shownFrom = alpha;
    for (;;) {
        if (!x2_StepLoopFrameBegin()) {
            gameOverFadeDrawRun(framebuffer, shownFrom, alpha, 1);
            continue;
        }
        shownFrom = alpha;
        if (alpha > 0) {
            alpha -= 2;
        } else {
            count += 1;
            if (count >= 121) {
                break;
            }
        }
        gameOverFadeDraw(framebuffer, shownFrom, alpha, 1);
        x2_StepLoopFrameEnd();
    }
    x2_StepLoopLeave();

    for (;;) {
        x2_DrawImage(framebuffer);
        x2_xglFontPrint(32, 32, -1, x2_text(X2_TEXT_MAIN_GAME_END_SAVE_QUESTION));
        buttons = x2_PadData[0].pressed;
        if (buttons & PAD_CIRCLE) {
            x2_seVoiceStartDefault(SE_DECIDE);
            x2_GameSceneReset(framebuffer);
            count = END_CHOICE_SAVE;
            break;
        }
        if (buttons & PAD_CROSS) {
            x2_seVoiceStartDefault(SE_CANCEL);
            do {
                x2_xglSleep();
                x2_DrawImage(framebuffer);
                x2_xglFontPrint(32, 32, -1, x2_text(X2_TEXT_MAIN_GAME_END_QUESTION));
            } while (!(x2_PadData[0].pressed & (PAD_CIRCLE | PAD_CROSS)));
            if (x2_PadData[0].pressed & PAD_CIRCLE) {
                x2_seVoiceStartDefault(SE_DECIDE);
                x2_redraw_frame(framebuffer);
                count = END_CHOICE_QUIT;
                break;
            }
            x2_seVoiceStartDefault(SE_CANCEL);
        }
        x2_xglSleep();
    }

    if (count == END_CHOICE_QUIT) {
        /* Fade to black. The original re-checks the outcome every frame
         * (bne on it after xglSleep), although nothing in the loop changes it. */
        alpha = 4;
        drawn = alpha;
        for (;;) {
            /* PORT: as the fade-in above; the level drawn is the one before its step. */
            if (!x2_StepLoopFrameBegin()) {
                gameOverFadeDrawRun(framebuffer, shownFrom, drawn, 0);
                continue;
            }
            shownFrom = drawn;
            drawn = alpha;
            gameOverFadeDraw(framebuffer, shownFrom, drawn, 0);
            x2_StepLoopFrameEnd();
            if (count != END_CHOICE_QUIT) {
                break;
            }
            if (alpha < 255) {
                alpha += 4;
                if (alpha > 255) {
                    alpha = 255;
                }
            } else {
                break;
            }
        }
        gameOverFinishFramebuffer = framebuffer;
        gameOverFinishFrom = shownFrom;
        gameOverFinishTo = drawn;
        x2_StepLoopFinish(gameOverFadeFinishDraw);
    }
    x2_GameCopyFrame();
    x2_xglSleep();
}

/* The game-over screen: play the game-over music and fade the game-over
 * image in, hold it until a decide/START press after 121 frames, then fade
 * to black. */
void x2_GameOver(void) {
    JpegDecodeControl jpeg;
    u8 *framebuffer;
    u8 *jpeg_source;
    int alpha;
    int frame_count;
    int shownFrom;
    int drawn;

    if (x2_gameWork.control & CONTROL_SOFT_RESET) {
        return;
    }
    if (x2_gameWork.mapId == MAP_ID_GAME_END) {
        x2_GameEnd();
    } else {
        x2_xglRenderClearDepth();
        framebuffer = IMAGE_FRAME_BUFFER;
        jpeg_source = IMAGE_LOAD_BUFFER;
        x2_GameCopyFrame();
        x2_seBgmPlay(1, x2_gameOverBgmName, 0x19000);
        x2_xglCdReadFile(x2_GameOverImagePath, jpeg_source, 0, CD_NOTIFY_DUMMY);
        memset(&jpeg, 0, sizeof(jpeg));
        jpeg.source = jpeg_source;
        jpeg.destination = framebuffer;
        x2_xglJpegDecode(&jpeg);

        alpha = 128;
        x2_xglRenderDrawFlipPk(0);
        frame_count = 0;
        x2_xglSleep();

        shownFrom = alpha;
        for (;;) {
            /* PORT: a frame without a logic frame's start draws the fade again (gameOverFadeDraw). */
            if (!x2_StepLoopFrameBegin()) {
                gameOverFadeDrawRun(framebuffer, shownFrom, alpha, 1);
                continue;
            }
            shownFrom = alpha;
            if (alpha > 0) {
                alpha -= 2;
            } else {
                frame_count += 1;
                if (frame_count >= 121 && (x2_PadData[0].pressed & (PAD_CIRCLE | PAD_START))) {
                    break;
                }
            }
            gameOverFadeDraw(framebuffer, shownFrom, alpha, 1);
            x2_StepLoopFrameEnd();
        }
        x2_StepLoopLeave();
        x2_xglSleep();

        /* Fade the music out (volume 0, fade length 2) and the image to
         * black. */
        alpha = 4;
        x2_seVolumeSet(0, 2);
        drawn = alpha;
        for (;;) {
            /* PORT: as the fade-in above; the level drawn is the one before its step. */
            if (!x2_StepLoopFrameBegin()) {
                gameOverFadeDrawRun(framebuffer, shownFrom, drawn, 0);
                continue;
            }
            shownFrom = drawn;
            drawn = alpha;
            gameOverFadeDraw(framebuffer, shownFrom, drawn, 0);
            x2_StepLoopFrameEnd();
            if (alpha < 255) {
                alpha += 4;
                if (alpha > 255) {
                    alpha = 255;
                }
            } else {
                break;
            }
        }
        gameOverFinishFramebuffer = framebuffer;
        gameOverFinishFrom = shownFrom;
        gameOverFinishTo = drawn;
        x2_StepLoopFinish(gameOverFadeFinishDraw);
        x2_seBgmPlay(1, 0, 0x19000);
        x2_GameCopyFrame();
        x2_xglSleep();
        x2_xglSleep();
    }
}

/* The chapter intermission: unpack the intermission image archive, fade
 * the chapter's image in, then ask whether to save (decide resets the
 * scene for the save menu, cancel asks again). */
void x2_Intermission(int chapter) {
    JpegDecodeControl jpeg;
    u8 *framebuffer;
    u32 *archive;
    /* The archive's header size, and the image data that follows the header. */
    u32 header_size;
    u8 *data;
    int alpha;
    int count;
    int buttons;
    int shownFrom;

    if (x2_gameWork.loadStage == 1) {
        return;
    }
    x2_gameWork.resourceId = chapter + 1;
    x2_GameCopyFrame();
    framebuffer = x2_GameResourceGetFreeAddr(0);
    archive = (u32 *)(framebuffer + IMAGE_LOAD_OFFSET);
    x2_xglCdReadFile(x2_intermissionArchivePath, archive, 0, CD_NOTIFY_DUMMY);

    /* The archive starts with its header size and a table of image
     * offsets relative to the 64-byte aligned end of the header. The
     * original turned the table into 32-bit addresses in place (word 0
     * became the data address, each offset after it data + offset); the
     * table keeps its offsets here and the address is made where it is
     * read. */
    header_size = archive[0];
    data = (u8 *)archive + ((header_size + 63) & ~63u);

    memset(&jpeg, 0, sizeof(jpeg));
    alpha = 128;
    count = 0;
    jpeg.source = chapter == 0 ? data : data + archive[chapter];
    jpeg.destination = framebuffer;
    x2_xglJpegDecode(&jpeg);
    x2_xglRenderDrawFlipPk(0);
    x2_xglSleep();

    shownFrom = alpha;
    for (;;) {
        /* PORT: a frame without a logic frame's start draws the fade again (gameOverFadeDraw). */
        if (!x2_StepLoopFrameBegin()) {
            gameOverFadeDrawRun(framebuffer, shownFrom, alpha, 1);
            continue;
        }
        shownFrom = alpha;
        if (alpha > 0) {
            alpha -= 2;
        } else {
            count += 1;
            if (count >= 6) {
                break;
            }
        }
        gameOverFadeDraw(framebuffer, shownFrom, alpha, 1);
        x2_StepLoopFrameEnd();
    }
    x2_StepLoopLeave();

    for (;;) {
        x2_DrawImage(framebuffer);
        x2_xglFontPrint(32, 32, -1, x2_text(X2_TEXT_MAIN_INTERMISSION_SAVE_QUESTION));
        buttons = x2_PadData[0].pressed;
        if (buttons & PAD_CIRCLE) {
            x2_seVoiceStartDefault(SE_DECIDE);
            x2_gameWork.mapId = x2_gameWork.nextMap;
            x2_GameSceneReset(framebuffer);
            break;
        }
        if (buttons & PAD_CROSS) {
            x2_seVoiceStartDefault(SE_CANCEL);
            do {
                x2_xglSleep();
                x2_DrawImage(framebuffer);
                x2_xglFontPrint(32, 32, -1, x2_text(X2_TEXT_MAIN_INTERMISSION_NO_SAVE_QUESTION));
            } while (!(x2_PadData[0].pressed & (PAD_CIRCLE | PAD_CROSS)));
            if (x2_PadData[0].pressed & PAD_CIRCLE) {
                x2_seVoiceStartDefault(SE_DECIDE);
                x2_redraw_frame(framebuffer);
                break;
            }
            x2_seVoiceStartDefault(SE_CANCEL);
        }
        x2_xglSleep();
    }
    x2_GameCopyFrame();
    x2_xglSleep();
}
