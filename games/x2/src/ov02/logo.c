#include "common.h"
#include "shared.h"
#include "main/xgl_thread.h"
#include "main/xgl_font.h"
#include "main/xgl_jpeg.h"

#include "main/pad.h"
#include "main/xgl_mc_request.h"
#include "main/se_bank_load.h"

#include "main/xgl_render.h"

#include "main/xgl_camera.h"
#include "main/control_entry.h"
#include "ov02/logo.h"
#include "x2_frame.h"
#include "x2_picture.h"
#include "zohar/zmem.h"
#include "zohar/zr.h"
#include "main/xgl_cd.h"

/* Memory-card status and request codes read by mc_check. */
#define LOGO_MC_STATUS_READY 1
#define LOGO_MC_STATUS_UNFORMATTED 2
#define LOGO_MC_STATUS_ERROR 0x80
#define LOGO_MC_STATUS_BUSY 0xff
#define LOGO_MC_REQUEST_FREE_SPACE 1
#define LOGO_MC_REQUEST_DIRECTORY 2
/* Free space in KB the save data needs: the capacity text reads "requires 34KB of free space". */
#define LOGO_SAVE_MIN_FREE_KB 34
/* Position of the card messages and the number of frames the card state settles for. */
#define LOGO_MESSAGE_X 16
#define LOGO_MESSAGE_Y 64
#define LOGO_CARD_SETTLE_FRAMES 8
/* Sound ids: CIRCLE plays the decide sound, CROSS the cancel sound. */
#define LOGO_SE_DECIDE 0x1000002
#define LOGO_SE_CANCEL 0x1000008
#define LOGO_CLEAR_COLOR_BLACK 0x80000000
/* The memory a decoded picture of credit.bin gets: the original put them a megabyte apart. */
#define LOGO_CREDIT_BAND_STRIDE 0x100000
/* Brightness of a fully shown picture: the black cover over it has alpha LOGO_FADE_LEVELS - brightness. */
#define LOGO_FADE_LEVELS 128

/* Defined here: deviceCheckFontModeText, TestEnv_1_00A0F690, namcoLogoPath, msiLogoPath (data order is section order).
 */
extern const char x2_deviceCheckFontModeText[8];

int x2_device_check_sync(void) {
    int status;

    status = x2_xglMcMain();
    x2_xglSleep();
    x2_xglFontPrintDirectOT(-1, x2_deviceCheckFontModeText);
    return status;
}

/* Card-check gate of the logo screen: always returns 1 in this build, so the card check always runs. */
int x2_hdd_check(void) {
    return 1;
}

extern const char x2_logoSaveSpaceHeaderText[];
extern const char x2_logoNoCardText[];
extern const char x2_logoNoSpaceSlot1Text[];
extern const char x2_logoNoSpaceSlot2Text[];
extern const char x2_logoNoSpaceBothText[];
extern const char x2_logoStartGamePromptText[];
extern const char x2_logoInsertCardText[];

/* Two-halfword view of the device_check_sync result: slot0 is the first port's card state. */
typedef union McSlotState {
    int value;
    struct {
        short slot0;
        short slot1;
    } slot;
} McSlotState;

/* Memory-card check of the logo screen: queries both ports, waits for the slots to settle,
 * then shows the save-space warning until CIRCLE or CROSS is pressed or the card state changes. */
void x2_mc_check(void) {
    McSlotState screen_state[4];
    int free_kb[2];
    McRequestParam directory_request;
    McRequestParam *request;
    int save_count[2];
    McSlotState wait_state[4];
    const char *warning;
    const char *capacity_warning;
    int warning_mask;
    int i;

    for (i = LOGO_CARD_SETTLE_FRAMES - 1; i >= 0; i--) {
        screen_state[0].value = x2_device_check_sync();
    }

    free_kb[0] = 0;
    free_kb[1] = 0;
    warning = 0;
    save_count[0] = 0;
    save_count[1] = 0;
    request = &directory_request;

    for (;;) {
        x2_xglMcRequest(0, LOGO_MC_REQUEST_FREE_SPACE, 0, &free_kb[0]);
        x2_xglMcRequest(1, LOGO_MC_REQUEST_FREE_SPACE, 0, &free_kb[1]);
        directory_request.file = -1;
        directory_request.data = x2_WorkEnd;
        x2_xglMcRequest(0, LOGO_MC_REQUEST_DIRECTORY, request, &save_count[0]);
        x2_xglMcRequest(1, LOGO_MC_REQUEST_DIRECTORY, request, &save_count[1]);

        do {
            screen_state[0].value = x2_device_check_sync();
        } while (
            screen_state[0].slot.slot0 == LOGO_MC_STATUS_BUSY || screen_state[0].slot.slot0 == LOGO_MC_STATUS_ERROR ||
            screen_state[0].slot.slot1 == LOGO_MC_STATUS_BUSY || screen_state[0].slot.slot1 == LOGO_MC_STATUS_ERROR);

        for (i = LOGO_CARD_SETTLE_FRAMES - 1; i >= 0; i--) {
            screen_state[0].value = x2_device_check_sync();
        }

        capacity_warning = x2_logoSaveSpaceHeaderText;
        if (screen_state[0].slot.slot0 != LOGO_MC_STATUS_READY &&
            screen_state[0].slot.slot0 != LOGO_MC_STATUS_UNFORMATTED &&
            screen_state[0].slot.slot1 != LOGO_MC_STATUS_READY &&
            screen_state[0].slot.slot1 != LOGO_MC_STATUS_UNFORMATTED) {
            warning = x2_logoNoCardText;
        } else {
            warning_mask = 0;
            do {
                if (screen_state[0].slot.slot0 == LOGO_MC_STATUS_UNFORMATTED ||
                    screen_state[0].slot.slot1 == LOGO_MC_STATUS_UNFORMATTED) {
                    break;
                }
                if (screen_state[0].slot.slot0 == LOGO_MC_STATUS_READY) {
                    if (save_count[0] <= 0 && free_kb[0] < LOGO_SAVE_MIN_FREE_KB) {
                        warning_mask = 1;
                    } else {
                        break;
                    }
                }
                if (screen_state[0].slot.slot1 == LOGO_MC_STATUS_READY) {
                    if (save_count[1] <= 0 && free_kb[1] < LOGO_SAVE_MIN_FREE_KB) {
                        warning_mask = warning_mask | 2;
                    } else {
                        warning_mask = 0;
                    }
                }
            } while (0);
            switch (warning_mask) {
            case 0: warning = 0; break;
            case 1: warning = x2_logoNoSpaceSlot1Text; break;
            case 2: warning = x2_logoNoSpaceSlot2Text; break;
            case 3: warning = x2_logoNoSpaceBothText; break;
            default: break;
            }
        }

        while (warning != 0) {
            x2_xglFontPrint(LOGO_MESSAGE_X, LOGO_MESSAGE_Y, -1, warning);
            if (capacity_warning != 0) {
                x2_xglFontPrintDirectOT(-1, capacity_warning);
            }
            x2_xglFontPrintDirectOT(-1, x2_logoStartGamePromptText);

            if (x2_PadData[0].pressed & PAD_CIRCLE) {
                x2_seVoiceStartDefault(LOGO_SE_DECIDE);
                warning = 0;
                break;
            }

            if (x2_PadData[0].pressed & PAD_CROSS) {
                x2_seVoiceStartDefault(LOGO_SE_CANCEL);
                do {
                    wait_state[0].value = x2_device_check_sync();
                    x2_xglFontPrint(LOGO_MESSAGE_X, LOGO_MESSAGE_Y, -1, x2_logoInsertCardText);
                    if (x2_PadData[0].pressed & PAD_CROSS) {
                        x2_seVoiceStartDefault(LOGO_SE_DECIDE);
                        break;
                    }
                } while (screen_state[0].value == wait_state[0].value);
                break;
            }

            wait_state[0].value = x2_device_check_sync();
            if (screen_state[0].value != wait_state[0].value) {
                break;
            }
        }

        if (warning == 0) {
            break;
        }
    }

    x2_device_check_sync();
}

extern const char x2_logoFontModeText[];
/* Logo screen entry: clears the frame, runs the card check, then shows the credit.bin pictures. */
void x2_LogoFirst(void) {
    x2_xglRenderClearFrame();
    x2_xglRenderClearColor(LOGO_CLEAR_COLOR_BLACK);
    x2_xglSleep();
    if (x2_hdd_check() != 0) {
        x2_mc_check();
    }
    x2_xglFontPrintDirectOT(-1, x2_logoFontModeText);
    x2_logoShowSlides();
}

/* One picture of credit.bin, decoded: rows of its own width, four bytes per pixel. */
typedef struct LogoPicture {
    u8 *pixels;
    ZrImage *image;
    int width;
    int height;
} LogoPicture;

/*
 * Draws one picture over the whole frame and then, below full brightness, a black sprite over
 * the whole picture whose alpha is LOGO_FADE_LEVELS - brightness, mixed with the usual blend.
 * A null picture draws only the cover.
 *
 * The original sent the picture's pixels straight into the picture buffer in two halves and
 * added the cover as a sprite from (-0.5, -0.5625) to (511.5, 447.4375), with the depth test
 * always passing.
 */
static void logoDrawFadedPicture(const LogoPicture *picture, int brightness) {
    ZrFrame *frame = x2_frame_session() != 0 ? x2_frame_current() : 0;

    if (frame == 0)
        return;
    if (picture != 0 && picture->image != 0)
        x2_picture_draw(picture->image, 0, 0, picture->width, picture->height, 0, 0);
    if (brightness < LOGO_FADE_LEVELS) {
        ZrState state;
        Zr2dVertex corners[2];

        zr_state_default(&state);
        state.blend = ZR_BLEND_NORMAL;
        state.depth_test = ZR_DEPTH_ALWAYS;
        state.depth_write = 0;
        zr_2d_set_state(frame, &state);
        memset(corners, 0, sizeof(corners));
        corners[0].x = -(x2_frame_picture_extend() << 4);
        corners[0].y = 0;
        corners[1].x = (ZR_GAME_WIDTH + x2_frame_picture_extend()) << 4;
        corners[1].y = ZR_GAME_HEIGHT << 4;
        corners[0].rgba = corners[1].rgba = (u32)(LOGO_FADE_LEVELS - brightness) << 24;
        corners[0].q = corners[1].q = 1.0f;
        corners[0].fog = corners[1].fog = 255;
        zr_2d_sprite(frame, corners);
    }
}

extern const char x2_logoCreditPath[];

/*
 * Loads credit.bin, decodes its pictures (whole frames of 512 by 448) and shows each one with
 * a fade in, a hold and a fade out.
 *
 * The file starts with a table of 32-bit words, one per picture. The first word is the size of
 * the table in bytes and stands for offset 0. Every other word is the offset of its picture.
 * The pictures follow the table, each at its offset rounded up to 64 bytes, counted from the
 * end of the table rounded up to 64 bytes.
 *
 * The original read the file to the start of the resource memory and decoded each picture to a
 * megabyte of its own behind it. The port takes that memory for the time of the slides.
 */
void x2_logoShowSlides(void) {
    ZmemScope *scope;
    u8 *file;
    u32 table_size;
    int band_count;
    int file_size;
    u32 jpeg_base;
    LogoPicture *pictures;
    JpegDecodeControl jpeg_request;
    int band_index;
    int phase;
    int row;
    int brightness;

    x2_xglRenderClearDepth();
    file_size = x2_xglCdGetFileSize(x2_logoCreditPath);
    scope = zmem_scope_open(ZMEM_SCREEN, "x2 logo slides");
    file = file_size > 0 ? zmem_alloc(scope, (size_t)((file_size + 2047) & ~2047), 64, "credit file") : 0;
    band_count = 0;
    pictures = 0;
    if (file != 0) {
        x2_xglCdReadFile(x2_logoCreditPath, file, 0, CD_NOTIFY_DUMMY);
        memcpy(&table_size, file, sizeof(table_size));
        band_count = (int)(table_size >> 2);
        jpeg_base = (table_size + 0x43) & ~0x3Fu;
        if (table_size > (u32)file_size || jpeg_base > (u32)file_size)
            band_count = 0;
        if (band_count != 0)
            pictures = zmem_alloc(scope, sizeof(LogoPicture) * (size_t)band_count, 16, "credit pictures");
        if (pictures == 0)
            band_count = 0;
    }
    for (band_index = 0; band_index < band_count; band_index++) {
        LogoPicture *picture = &pictures[band_index];
        u32 offset = 0;

        if (band_index != 0)
            memcpy(&offset, file + band_index * 4, sizeof(offset));
        memset(picture, 0, sizeof(*picture));
        offset = jpeg_base + ((offset + 0x3F) & ~0x3Fu);
        if (offset >= (u32)file_size)
            continue;
        picture->pixels = zmem_alloc(scope, LOGO_CREDIT_BAND_STRIDE, 64, "credit picture");
        if (picture->pixels == 0)
            continue;
        memset(&jpeg_request, 0, sizeof(jpeg_request));
        jpeg_request.source = file + offset;
        jpeg_request.destination = picture->pixels;
        x2_xglJpegDecode(&jpeg_request);
        picture->width = jpeg_request.imageLimits.width;
        picture->height = jpeg_request.imageLimits.height;
        /* The picture needs four bytes per pixel of the megabyte the original gave it. */
        if (picture->width <= 0 || picture->height <= 0 ||
            (size_t)picture->width * (size_t)((picture->height + 15) & ~15) * 4 > LOGO_CREDIT_BAND_STRIDE) {
            picture->width = picture->height = 0;
            continue;
        }
        picture->image = x2_picture_image(picture->pixels, picture->width, picture->height);
        if (picture->image != 0)
            zr_image_update(picture->image, picture->pixels);
    }
    for (band_index = 0; band_index < band_count; band_index++) {
        const LogoPicture *band = &pictures[band_index];

        phase = 0;
        row = 0;
        do {
            switch (phase) {
            case 0:
                row = 0;
                phase = 1;
                /* fall through */
            case 1:
                brightness = row;
                row += 16;
                logoDrawFadedPicture(band, brightness);
                if (row < LOGO_FADE_LEVELS) {
                    break;
                }
                row = 30;
                phase = 2;
                /* fall through */
            case 2:
                logoDrawFadedPicture(band, LOGO_FADE_LEVELS);
                if (row > 0) {
                    row -= 1;
                    break;
                }
                row = LOGO_FADE_LEVELS;
                phase = 3;
                /* fall through */
            case 3:
                brightness = row;
                row -= 16;
                logoDrawFadedPicture(band, brightness);
                if (row <= 0) {
                    phase = 4;
                }
                break;
            }
            x2_xglSleep();
        } while (phase != 4);
    }
    logoDrawFadedPicture(0, 0);
    x2_xglSleep();
    logoDrawFadedPicture(0, 0);
    x2_xglSleep();
    for (band_index = 0; band_index < band_count; band_index++) {
        if (pictures[band_index].pixels != 0)
            x2_picture_release(pictures[band_index].pixels);
    }
    zmem_scope_close(scope);
}

/* .rodata of this TU (address order). */

const char x2_deviceCheckFontModeText[8] = "\031\003";
const char x2_logoSaveSpaceHeaderText[72] = "\n\n\031\003Xenosaga Episode II requires 34KB of free space to\nsave data.";
/* JP: No memory card (8MB) (for PlayStationぅ2)\nin MEMORY CARD slot 1 and MEMORY CARD slot 2.
 * EN: No memory card (8MB) (for PlayStation 2)\nin MEMORY CARD slot 1 and MEMORY CARD slot 2. */
const char x2_logoNoCardText[96] =
    "\031\003No memory card (8MB) (for PlayStation\244\2452)\nin MEMORY CARD slot 1 and MEMORY CARD slot 2.";
/* JP: Insufficient space on\nmemory card (8MB) (for PlayStationぅ2)\nin MEMORY CARD slot 1.
 * EN: Insufficient space on\nmemory card (8MB) (for PlayStation 2)\nin MEMORY CARD slot 1. */
const char x2_logoNoSpaceSlot1Text[88] =
    "\031\003Insufficient space on\nmemory card (8MB) (for PlayStation\244\2452)\nin MEMORY CARD slot 1.";
/* JP: Insufficient space on\nmemory card (8MB) (for PlayStationぅ2)\nin MEMORY CARD slot 2.
 * EN: Insufficient space on\nmemory card (8MB) (for PlayStation 2)\nin MEMORY CARD slot 2. */
const char x2_logoNoSpaceSlot2Text[88] =
    "\031\003Insufficient space on\nmemory card (8MB) (for PlayStation\244\2452)\nin MEMORY CARD slot 2.";
/* JP: Insufficient space on\nmemory card (8MB) (for PlayStationぅ2)\nin MEMORY CARD slot 1 and MEMORY CARD slot 2.
 * EN: Insufficient space on\nmemory card (8MB) (for PlayStation 2)\nin MEMORY CARD slot 1 and MEMORY CARD slot 2. */
const char x2_logoNoSpaceBothText[112] = "\031\003Insufficient space on\nmemory card (8MB) (for PlayStation\244\2452)\nin "
                                      "MEMORY CARD slot 1 and MEMORY CARD slot 2.";
/* JP: \n\nStart game?\n\n○ button: Yes/× button: No
 * EN: \n\nStart game?\n\n(O) button: Yes / (X) button: No */
const char x2_logoStartGamePromptText[72] =
    "\n\n\031\003Start game?\n\n\014\200  \031\000\241\373\031\003\014\200\200\200 button: Yes/\014  "
    "\200\031\000\241\337\031\003\014\200\200\200 button: No";
/* JP: Please insert a memory card (8MB) (for PlayStationぅ2)\nwith at least 34KB of free space into\nMEMORY CARD slot 1
 * or MEMORY CARD slot 2.\n\n× button: Cancel EN: Please insert a memory card (8MB) (for PlayStation 2)\nwith at least
 * 34KB of free space into\nMEMORY CARD slot 1 or MEMORY CARD slot 2.\n\n(X) button: Cancel */
const char x2_logoInsertCardText[168] =
    "\031\003Please insert a memory card (8MB) (for PlayStation\244\2452)\nwith at least 34KB of free space "
    "into\nMEMORY CARD slot 1 or MEMORY CARD slot 2.\n\n\014  \200\241\337\014\200\200\200 button: Cancel";
const char x2_logoFontModeText[8] = "\031";
const char x2_logoCreditPath[16] = "credit.bin";
