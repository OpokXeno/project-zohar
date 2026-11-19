#include "common.h"
#include "shared.h"
#include "tya_display_setting.h"
#include "main/save_block.h"
#include "main/xgl_cd.h"
#include "main/xgl_font.h"
#include "main/xgl_jpeg.h"
#include "main/xgl_mc.h"
#include "main/xgl_pad.h"
#include "main/xgl_sound.h"
#include "main/xgl_thread.h"
#include "main/step_loop.h"
#include "xgl_render.h"
#include "x1_field_screens.h"
#include "x1_frame.h"
#include "x1_picture.h"
#include "zohar/zmem.h"

/*
 * Display adjustment screen: each step moves the picture by one scanline vertically or
 * TYA_DISPLAY_HORIZONTAL_STEP output dots sideways, up to TYA_DISPLAY_OFFSET_LIMIT steps
 * either way. The test picture is 512 by 448.
 *
 * The position is the one the console's display circuit put the picture at on a television.
 * The port keeps it where the original kept it, in the save block and in the display window
 * of DispEnv, but the picture of a PC window does not move with it: the render services
 * present the whole frame (xgl_render.h).
 */
#define TYA_DISPLAY_WIDTH 512
#define TYA_DISPLAY_HEIGHT 448
#define TYA_DISPLAY_OFFSET_LIMIT 20
#define TYA_DISPLAY_HORIZONTAL_STEP 5
#define TYA_PAD_ANY_DIRECTION (PAD_UP | PAD_RIGHT | PAD_DOWN | PAD_LEFT)

/* The position the default display settings give a 512 by 448 picture on an NTSC screen, the
 * position of the display window (RENDER_DISPLAY_X and RENDER_DISPLAY_Y of xgl_render.c). */
#define TYA_DISPLAY_DEFAULT_X 636
#define TYA_DISPLAY_DEFAULT_Y 50

/* The decoder may write up to 15 rows past the last one (xgl_jpeg.h). */
#define TYA_PICTURE_BYTES (TYA_DISPLAY_WIDTH * (TYA_DISPLAY_HEIGHT + 16) * 4)
#define TYA_SECTOR_BYTES 2048

extern XglPadRecord x1_PadData[2];

const char x1_displaySettingImagePath[24] = "data\\yajima\\mnt_set.jpg";

const char x1_displayHalfwordFormat[20] = "%04x %04x\n%04x %04x";

/* The identity of the decoded test picture for x1_picture_image. */
static const char sPictureKey = 0;

static short savedOffset(int field) {
    short value;

    memcpy(&value, &x1_SaveData[field], sizeof(value));
    return value;
}

static void storeOffset(int field, short value) {
    memcpy(&x1_SaveData[field], &value, sizeof(value));
}

/* Puts the display window at the default position moved by the offsets. */
static void setDisplayPosition(int horizontal, int vertical) {
    x1_DispEnv.display1.field.dx = TYA_DISPLAY_DEFAULT_X + horizontal * TYA_DISPLAY_HORIZONTAL_STEP;
    x1_DispEnv.display1.field.dy = TYA_DISPLAY_DEFAULT_Y + vertical;
}

/*
 * Reads the test picture and decodes it. The original read the file to the caller's buffer
 * 1 MiB past its start and decoded it to the start of the buffer. The port reads and decodes
 * in a scope of the game memory that is closed once the image has the pixels. Returns the
 * image, or null when the picture cannot be shown.
 */
static ZrImage *loadTestPicture(void) {
    ZmemScope *scope;
    JpegDecodeControl jpeg;
    ZrImage *image = 0;
    u8 *source;
    u8 *pixels;
    int file_bytes;

    file_bytes = x1_xglCdGetFileSize(x1_displaySettingImagePath);
    if (file_bytes <= 0) {
        return 0;
    }
    scope = zmem_scope_open(ZMEM_SCREEN, "display setting picture");
    source = zmem_alloc(scope, ((size_t)file_bytes + TYA_SECTOR_BYTES - 1) / TYA_SECTOR_BYTES * TYA_SECTOR_BYTES, 64,
                        "display setting jpeg");
    pixels = zmem_alloc(scope, TYA_PICTURE_BYTES, 64, "display setting picture");
    if (source != 0 && pixels != 0) {
        x1_xglCdReadFile(x1_displaySettingImagePath, source, 0, 1);
        memset(&jpeg, 0, sizeof(jpeg));
        jpeg.source = source;
        jpeg.destination = pixels;
        x1_xglJpegDecode(&jpeg);
        if (jpeg.imageLimits.width > 0 && jpeg.imageLimits.height > 0 &&
            jpeg.imageLimits.width <= TYA_DISPLAY_WIDTH && jpeg.imageLimits.height <= TYA_DISPLAY_HEIGHT) {
            image = x1_picture_image(&sPictureKey, jpeg.imageLimits.width, jpeg.imageLimits.height);
            if (image != 0) {
                zr_image_update(image, pixels);
            }
        }
    }
    zmem_scope_close(scope);
    return image;
}

/* Puts the test picture into the frame. The original sent it with the display settings in
 * a packet that replaced the picture of the frame. */
static void DrawImage(ZrImage *image) {
    if (image != 0 && x1_screen_frame() != 0) {
        x1_picture_draw(image, 0, 0, TYA_DISPLAY_WIDTH, TYA_DISPLAY_HEIGHT, 0, 0);
    }
}

/* Draws the adjust screen: the offsets as numbers and the test picture. Nothing on it moves, so a
 * draw run shows what the last pass showed. */
static void DrawAdjustScreen(ZrImage *image) {
    /* The test picture is 512 by 448 like the picture the console's display circuit moved, so it stays in the
     * middle of a wider picture and the sides are black. */
    x1_frame_anchor_set(ZR_ANCHOR_CENTRE);
    x1_xglFontDebugPrintf(8, 8, x1_displayHalfwordFormat, x1_DispEnv.display1.field.dx, x1_DispEnv.display1.field.dy,
                          savedOffset(X1_SAVE_DISPLAY_X), savedOffset(X1_SAVE_DISPLAY_Y));
    DrawImage(image);
}

/*
 * Display adjustment. TYA_DISPLAY_APPLY applies the saved offsets, TYA_DISPLAY_RESET resets
 * them to zero, and TYA_DISPLAY_ADJUST runs the adjust screen: the test picture is shown and
 * the pad moves the offsets until CIRCLE or CROSS is pressed.
 */
void x1_tyaDisplaySetting(TyaDisplayMode mode) {
    short saved_x;
    short saved_y;
    ZrImage *image;

    saved_x = savedOffset(X1_SAVE_DISPLAY_X);
    saved_y = savedOffset(X1_SAVE_DISPLAY_Y);

    if (mode == TYA_DISPLAY_APPLY) {
        setDisplayPosition(saved_x, saved_y);
        return;
    }
    if (mode == TYA_DISPLAY_RESET) {
        storeOffset(X1_SAVE_DISPLAY_X, 0);
        setDisplayPosition(0, 0);
        storeOffset(X1_SAVE_DISPLAY_Y, 0);
        return;
    }

    image = loadTestPicture();
    {
        short horizontal;
        short vertical;
        int directions;
        X1StepPass pass = X1_STEP_PASS_INIT;

        /* Adjust loop: one pass per logic frame and a draw run on the frames between, until CIRCLE
         * (confirm) or CROSS (cancel) is pressed (main/step_loop.h). */
        for (;;) {
            int run = x1_StepPassBegin(&pass);

            /* The screen is only the picture and its numbers, so it always draws on its own. */
            x1_StepPassDrawable(&pass, 1);
            if (!run) {
                if (x1_StepDrawRun) {
                    DrawAdjustScreen(image);
                }
                x1_StepPassEnd(&pass);
                continue;
            }
            horizontal = savedOffset(X1_SAVE_DISPLAY_X);
            vertical = savedOffset(X1_SAVE_DISPLAY_Y);
            directions = x1_PadData[0].direction_repeated;

            if (directions & TYA_PAD_ANY_DIRECTION) {
                x1_xglSoundEffectNormalDirect(SE_CURSOR);
                directions = x1_PadData[0].direction_repeated;
            }
            if (directions & PAD_RIGHT) {
                horizontal++;
            }
            if (directions & PAD_LEFT) {
                horizontal--;
            }
            if (directions & PAD_DOWN) {
                vertical++;
            }
            if (directions & PAD_UP) {
                vertical--;
            }

            {
                /* The pressed buttons are read again after the sound call. */
                int input_event = x1_PadData[0].pressed;

                if (input_event & PAD_SQUARE) {
                    x1_xglSoundEffectNormalDirect(SE_DECIDE);
                    input_event = x1_PadData[0].pressed;
                    horizontal = 0;
                    vertical = 0;
                }
                if (input_event & PAD_CROSS) {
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

                storeOffset(X1_SAVE_DISPLAY_X, horizontal);
                setDisplayPosition(horizontal, vertical);
                storeOffset(X1_SAVE_DISPLAY_Y, vertical);

                /* CIRCLE plays the decide sound and CROSS the cancel sound, and both leave the loop. */
                if (input_event & PAD_CIRCLE) {
                    x1_xglSoundEffectNormalDirect(SE_DECIDE);
                } else if (input_event & PAD_CROSS) {
                    x1_xglSoundEffectNormalDirect(SE_CANCEL);
                } else {
                    DrawAdjustScreen(image);
                    x1_StepPassEnd(&pass);
                    continue;
                }
                break;
            }
        }
        x1_StepPassLeave(&pass);
    }
    x1_picture_release(&sPictureKey);
    x1_xglSleep();
}
