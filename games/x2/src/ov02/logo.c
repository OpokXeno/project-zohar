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
#include "main/xgl_packet.h"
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
/* credit.bin is loaded at LOGO_CREDIT_FILE_BASE, its first words are the band table; decoded bands go to
 * LOGO_CREDIT_BAND_BASE, one LOGO_CREDIT_BAND_STRIDE apart. */
#define LOGO_CREDIT_FILE_BASE 0x01000000
#define LOGO_CREDIT_BAND_BASE 0x01100000
#define LOGO_CREDIT_BAND_STRIDE 0x100000
/* Brightness of a fully shown picture: the black cover over it has alpha LOGO_FADE_LEVELS - brightness. */
#define LOGO_FADE_LEVELS 128
#define LOGO_CREDIT_HALF_QWC 0x7000
/* sceVif1PkRef offset argument for each credit half (value of the original build). */
#define LOGO_CREDIT_HALF_VIF_OFFSET 0x51007000
#define LOGO_CREDIT_HALF_SIZE (LOGO_CREDIT_HALF_QWC * 16)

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

extern u16 sRenderDisplayBase;
extern u64 x2_logoCreditHeaderPacket[];
extern u64 x2_logoCreditHalfPacket[];
extern u64 x2_logoCreditTrailerPacket[];
/* Indices 0 to 27 are the blank-row packet; the words after them (up to 41) belong to the launcher table that
 * follows the packet in the data and are not part of it. */
extern u32 x2_logoCreditBlankRowsPacket[];

/* Draws one picture: its two 0x7000-QWC halves, then, below full brightness, a full-screen black sprite whose
 * alpha is LOGO_FADE_LEVELS - brightness. */
void x2_logoDrawFadedPicture(u8 *creditBand, int brightness) {
    XglPacket *packet;

    packet = x2_xglPacketGetCurrent();
    if (creditBand != 0) {
        x2_logoCreditHeaderPacket[4] = ((u64)sRenderDisplayBase << 37) | ((u64)0x8000 << 36);
        sceVif1PkCnt(packet, 0);
        sceVif1PkAddDataN(packet, x2_logoCreditHeaderPacket, 0x18);
        sceVif1PkRef(packet, x2_logoCreditHalfPacket, 2, 0, 0, 0);
        sceVif1PkRef(packet, creditBand, LOGO_CREDIT_HALF_QWC, 0, LOGO_CREDIT_HALF_VIF_OFFSET, 0);
        sceVif1PkRef(packet, x2_logoCreditHalfPacket, 2, 0, 0, 0);
        sceVif1PkRef(packet, creditBand + LOGO_CREDIT_HALF_SIZE, LOGO_CREDIT_HALF_QWC, 0, LOGO_CREDIT_HALF_VIF_OFFSET,
                     0);
        sceVif1PkRef(packet, x2_logoCreditTrailerPacket, 3, 0, 0, 0);
    }
    if (brightness < LOGO_FADE_LEVELS) {
        x2_logoCreditBlankRowsPacket[19] = LOGO_FADE_LEVELS - brightness;
        sceVif1PkCnt(packet, 0);
        sceVif1PkAddDataN(packet, x2_logoCreditBlankRowsPacket, 0x1C);
    }
}

extern const char x2_logoCreditPath[];

/* The decode request (JpegDecodeControl, main/xgl_jpeg.h): only source and destination are set here; the rest is zeroed
 * by memset. */
/* Loads credit.bin, decodes its pictures (whole 512 by 448 frames) and shows each one with a fade in, a hold and a
 * fade out. */
void x2_logoShowSlides(void) {
    u32 *credit_table;
    u32 file_size;
    int band_count;
    u32 band_dest;
    u32 jpeg_base;
    JpegDecodeControl jpeg_request;
    int band_index;
    void *band;
    int phase;
    int row;
    int brightness;
    int align_mask;

    credit_table = (u32 *)LOGO_CREDIT_FILE_BASE;
    band_dest = LOGO_CREDIT_BAND_BASE;
    x2_xglRenderClearDepth();
    x2_xglCdReadFile(x2_logoCreditPath, (void *)LOGO_CREDIT_FILE_BASE, 0, CD_NOTIFY_DUMMY);
    file_size = credit_table[0];
    credit_table[0] = 0;
    band_count = file_size >> 2;
    jpeg_base = ((file_size + 0x43) & ~0x3F) + LOGO_CREDIT_FILE_BASE;
    if (band_count != 0) {
        align_mask = -64;
        band_index = band_count;
        do {
            band_index -= 1;
            memset(&jpeg_request, 0, sizeof(jpeg_request));
            jpeg_request.source = (u8 *)(jpeg_base + ((*credit_table + 0x3F) & align_mask));
            jpeg_request.destination = (u8 *)band_dest;
            x2_xglJpegDecode(&jpeg_request);
            *credit_table = band_dest;
            band_dest += LOGO_CREDIT_BAND_STRIDE;
            credit_table++;
        } while (band_index != 0);
    }
    band_index = 0;
    if (band_count != 0) {
        do {
            band = (void *)((u32 *)LOGO_CREDIT_FILE_BASE)[band_index];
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
                    x2_logoDrawFadedPicture(band, brightness);
                    if (row < LOGO_FADE_LEVELS) {
                        break;
                    }
                    row = 30;
                    phase = 2;
                    /* fall through */
                case 2:
                    x2_logoDrawFadedPicture(band, LOGO_FADE_LEVELS);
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
                    x2_logoDrawFadedPicture(band, brightness);
                    if (row <= 0) {
                        phase = 4;
                    }
                    break;
                }
                x2_xglSleep();
            } while (phase != 4);
            band_index++;
        } while (band_index < band_count);
    }
    x2_logoDrawFadedPicture(0, 0);
    x2_xglSleep();
    x2_logoDrawFadedPicture(0, 0);
    x2_xglSleep();
}

/* .data of this TU (address order). */
u64 x2_logoCreditPacketLeadWord[1] = {0};
u64 x2_logoCreditHeaderPacket[12] = {0x0000000000000000ULL, 0x5100000500000000ULL, 0x1000000000000004ULL,
                                  0x000000000000000eULL, 0x0000000000000000ULL, 0x0000000000000050ULL,
                                  0x0000000000000000ULL, 0x0000000000000051ULL, 0x000001c000000200ULL,
                                  0x0000000000000052ULL, 0x0000000000000000ULL, 0x0000000000000053ULL};
u64 x2_logoCreditHalfPacket[4] = {0x0000000000000000ULL, 0x5100000100000000ULL, 0x0800000000007000ULL,
                               0x0000000000000000ULL};
u64 x2_logoCreditTrailerPacket[6] = {0x0000000000000000ULL, 0x5100000200000000ULL, 0x1000000000008001ULL,
                                  0x000000000000000eULL, 0x0000000000000000ULL, 0x000000000000003fULL};
u32 x2_logoCreditBlankRowsPacket[42] = {
    0x00000000, 0x00000000, 0x00000000, 0x51000006, 0x00008001, 0x50234000, 0x000551EE, 0x00000000, 0x00030000,
    0x00000000, 0x00000047, 0x00000000, 0x00000044, 0x00000000, 0x00000042, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000080, 0x00006FF8, 0x000071F7, 0x00000000, 0x00000000, 0x00008FF8, 0x00008DF7, 0x00000000,
    0x00000000, 0x00000000, 0x631EDA80, 0x01AAAB80, 0x011EECD8, 0x0123C600, 0x0123CF78, 0x01251E30, 0x01AAAD50,
    0x0123E978, 0x00000000, 0x63A81EF0, 0x63A82600, 0x63A828E4, 0x00000000};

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
