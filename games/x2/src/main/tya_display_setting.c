#include "common.h"
#include "main/xgl_camera.h"
#include "main/gr_screen.h"
#include "main/xgl_render.h"
#include "shared.h"
#include "main/game_over.h"
#include "main/tya_display_setting.h"
#include "main/game_data.h"
#include "x2_frame.h"
#include "x2_picture.h"

/* Size of one of the two halves of the 512x448 PSMCT32 picture that DrawImage_001EE618 sends. */
#define TYA_IMAGE_HALF_BYTES 0x70000

void x2_DrawImage_001EE618(u8 *framebuffer);

/* The image the test picture is shown with, and what it was filled from: the buffer and a check value of its pixels.
 * The screen draws the same buffer on every frame, and the image is filled again only when the buffer is another one
 * or its pixels changed. */
static const char tyaPictureKey = 0;
static ZrImage *tyaPictureImage;
static ZrContext *tyaPictureContext;
static const u8 *tyaPictureSource;
static unsigned long long tyaPictureCheck;

/*
 * Puts the 512x448 test picture into the frame as the original's image transfer into the buffer shown on screen
 * (displayBufferBase) replaced it: the pixels as they are, no blending, no tests, no depth written. The two halves
 * (the top and bottom 224 rows) follow each other in memory and go into one image. The test picture has the size of
 * the picture the console's display circuit moved, so it stays in the middle of a wider picture.
 */
static void tya_emit_frame_image(int displayBufferBase, const u8 *firstHalf, const u8 *secondHalf, int width,
                                 int height) {
    const ZGameRunArgs *session = x2_frame_session();
    ZrContext *context = session != 0 ? session->render : 0;
    const u32 *word = (const u32 *)firstHalf;
    unsigned long long check = 0xCBF29CE484222325ull;
    ZrImage *image;
    int count;

    (void)displayBufferBase;
    (void)secondHalf;
    image = x2_picture_image(&tyaPictureKey, width, height);
    if (image == 0) {
        return;
    }
    for (count = 0; count < width * height; count++) {
        check = (check ^ word[count]) * 0x100000001B3ull;
    }
    if (image != tyaPictureImage || context != tyaPictureContext || firstHalf != tyaPictureSource ||
        check != tyaPictureCheck) {
        zr_image_update(image, firstHalf);
        tyaPictureImage = image;
        tyaPictureContext = context;
        tyaPictureSource = firstHalf;
        tyaPictureCheck = check;
    }
    x2_frame_layer_begin(ZR_LAYER_INTERFACE);
    x2_picture_black_sides();
    x2_picture_draw(image, 0, 0, width, height, 0, 0);
    x2_frame_layer_end();
}

void x2_DrawImage_001EE618(u8 *framebuffer) {
    tya_emit_frame_image(x2_sRender.display_buffer_base, framebuffer, framebuffer + TYA_IMAGE_HALF_BYTES, 512, 448);
}

#include "main/xgl_thread.h"
#include "main/pad.h"
#include "main/se_bank_load.h"
#include "main/game_camera.h"
#include "main/xgl_mc_request.h"
#include "main/menu_draw.h"
#include "main/xgl_cd.h"
#include "main/xgl_font.h"
#include "main/xgl_jpeg.h"
#include "main/gs_display.h"
/* Sound effects played with seVoiceStartDefault (the ids game_over.c and cursor_buffer.c use). */
#define SE_DISPLAY_CURSOR_MOVE 0x01000001
#define SE_DISPLAY_DECIDE 0x01000002
#define SE_DISPLAY_RESET 0x01000002
#define SE_DISPLAY_CANCEL 0x01000008
#define TYA_DISPLAY_OFFSET_LIMIT 20


/*
 * Display adjustment screen (tyaDisplaySetting in X1, src/main/tya_display_setting.c,
 * same image path and debug format strings): loads data\yajima\mnt_set.jpg into
 * the framebuffer, moves the picture with the pad and draws DrawImage_001EE618
 * each frame. The offset it applies is SaveData +0x32 (horizontal) and +0x34
 * (vertical), the same fields as X1.
 */

void x2_tyaDisplaySetting(u8 *framebuffer_or_mode) {
    short saved_x;
    short saved_y;
    short horizontal;
    short vertical;

    saved_x = x2_SaveData.displayOffsetX;
    saved_y = x2_SaveData.displayOffsetY;

    if (framebuffer_or_mode == TYA_DISPLAY_APPLY) {
        x2_DispEnv.display1.field.dx = x2_DispEnv.display1Base.field.dx + saved_x * 5;
        x2_DispEnv.display1.field.dy = x2_DispEnv.display1Base.field.dy + saved_y;
        return;
    }
    if (framebuffer_or_mode == TYA_DISPLAY_RESET) {
        x2_SaveData.displayOffsetX = 0;
        x2_SaveData.displayOffsetY = 0;
        x2_DispEnv.display1.field.dx = x2_DispEnv.display1Base.field.dx;
        x2_DispEnv.display1.field.dy = x2_DispEnv.display1Base.field.dy;
        return;
    }
    {
        u8 *image_source = framebuffer_or_mode + 0xE0000;
        JpegDecodeControl request;

        do {
        } while (x2_xglCdServiceIfPending() != 0);
        x2_xglCdReadFile("yajima\\mnt_set.jpg", image_source, 0, CD_NOTIFY_DUMMY);
        memset(&request, 0, sizeof(request));
        request.source = image_source;
        request.destination = framebuffer_or_mode;
        x2_xglJpegDecode(&request);
    }

    while (1) {
        if ((x2_PadData[0].heldAndPressed & PAD_SOFT_RESET) == PAD_SOFT_RESET) {
            x2_SaveData.displayOffsetY = saved_y;
            x2_DispEnv.display1.field.dx = x2_DispEnv.display1Base.field.dx + saved_x * 5;
            x2_DispEnv.display1.field.dy = x2_DispEnv.display1Base.field.dy + saved_y;
            x2_SaveData.displayOffsetX = saved_x;
            x2_gameWork.control |= CONTROL_SOFT_RESET;
            break;
        }

        horizontal = x2_SaveData.displayOffsetX;
        vertical = x2_SaveData.displayOffsetY;

        if (x2_PadData[0].directionRepeated & PAD_RIGHT) {
            horizontal++;
        }
        if (x2_PadData[0].directionRepeated & PAD_LEFT) {
            horizontal--;
        }
        if (x2_PadData[0].directionRepeated & PAD_DOWN) {
            vertical++;
        }
        if (x2_PadData[0].directionRepeated & PAD_UP) {
            vertical--;
        }
        if (x2_PadData[0].pressed & PAD_SQUARE) {
            horizontal = 0;
            vertical = 0;
            x2_seVoiceStartDefault(SE_DISPLAY_RESET);
        }
        if (x2_PadData[0].pressed & PAD_CROSS) {
            horizontal = saved_x;
            vertical = saved_y;
        }
        if (horizontal < -TYA_DISPLAY_OFFSET_LIMIT) {
            horizontal = -TYA_DISPLAY_OFFSET_LIMIT;
        }
        if (vertical < -TYA_DISPLAY_OFFSET_LIMIT) {
            vertical = -TYA_DISPLAY_OFFSET_LIMIT;
        }
        if (horizontal > TYA_DISPLAY_OFFSET_LIMIT) {
            horizontal = TYA_DISPLAY_OFFSET_LIMIT;
        }
        if (vertical > TYA_DISPLAY_OFFSET_LIMIT) {
            vertical = TYA_DISPLAY_OFFSET_LIMIT;
        }
        if (x2_SaveData.displayOffsetX != horizontal || x2_SaveData.displayOffsetY != vertical) {
            if (x2_PadData[0].directionHeld & 0xF000) {
                x2_seVoiceStartDefault(SE_DISPLAY_CURSOR_MOVE);
            }
        }

        x2_SaveData.displayOffsetX = horizontal;
        x2_SaveData.displayOffsetY = vertical;
        x2_DispEnv.display1.field.dx = x2_DispEnv.display1Base.field.dx + horizontal * 5;
        x2_DispEnv.display1.field.dy = x2_DispEnv.display1Base.field.dy + vertical;

        if (x2_PadData[0].pressed & PAD_CIRCLE) {
            x2_seVoiceStartDefault(SE_DISPLAY_DECIDE);
            break;
        }
        if (x2_PadData[0].pressed & PAD_CROSS) {
            x2_seVoiceStartDefault(SE_DISPLAY_CANCEL);
            break;
        }
        x2_xglFontDebugPrintf(8, 8, "%04x %04x\n%04x %04x", x2_DispEnv.display1.field.dx, x2_DispEnv.display1.field.dy,
                           x2_SaveData.displayOffsetX, x2_SaveData.displayOffsetY);
        x2_DrawImage_001EE618(framebuffer_or_mode);
        x2_xglSleep();
    }
    x2_xglSleep();
}

/*
 * Applies the display offset to DispEnv: dx = the base dx + 5 * horizontal, dy =
 * the base dy + vertical (the mode-0 arithmetic of X1 tyaDisplaySetting).
 */
void x2_tyaSetDisplayOffset(int horizontal, int vertical) {
    x2_DispEnv.display1.field.dx = x2_DispEnv.display1Base.field.dx + horizontal * 5;
    x2_DispEnv.display1.field.dy = x2_DispEnv.display1Base.field.dy + vertical;
}

