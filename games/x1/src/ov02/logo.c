/*
 * OV02 original TU 0: 0x00a00000..0x00a00850 (6 functions)
 */
#include "common.h"
#include "shared.h"
#include "main/xgl_2.h"
#include "main/xgl_dma.h"
#include "main/xgl_font.h"
#include "main/xgl_mc.h"
#include "main/xgl_render.h"
#include "main/xgl_sound.h"
#include "main/xgl_thread.h"
#include "ov02/ov02.h"

/* Position of the message the device checks print. */
#define LOGO_MESSAGE_X 16
#define LOGO_MESSAGE_Y 64

/* Frames xglMcMain is polled for after the memory cards settle. */
#define LOGO_CARD_SETTLE_FRAMES 8

/* Movie stream buffer base and size, and the base of the buffer the movie frames are displayed from. */
#define LOGO_MOVIE_STREAM_BASE 0x01000000
#define LOGO_MOVIE_STREAM_SIZE 0x80000
#define LOGO_MOVIE_DISPLAY_BASE 0x01100000

/* Quadwords of TestEnv_1_00A0F690 sent to the GIF. */
#define LOGO_TEST_ENV_QWC 9

typedef struct HddCheckRequest {
    int result;
    u8 *buffer;
    int size;
} HddCheckRequest;

typedef struct HddNameTable {
    const char *name[3];
} HddNameTable;

typedef union McSlotState {
    int value;
    struct {
        s16 slot0;
        s16 slot1;
    } slot;
} McSlotState;

typedef struct McCheckRequest {
    int status;
    unsigned char unmodeled_04[4];
    unsigned char *workspace_end;
    unsigned char unmodeled_0c[4];
} McCheckRequest;

typedef struct LogoMovieInfo {
    u8 unmodeled_00[0x48];
    u32 frame_width;
    u8 unmodeled_4c[0x44];
    u32 stream_base;
    u32 stream_size;
    u8 unmodeled_98[0x18];
    u32 display_base;
    u32 display_end;
    u8 unmodeled_b8[0x11];
    u8 stopped;
    u8 unmodeled_ca[6];
} LogoMovieInfo;

typedef struct LogoGifTag {
    u32 control_low;
    u32 control_high;
    u32 registers_low;
    u32 registers_high;
} LogoGifTag;

typedef struct LogoGifAdCommand {
    u64 value;
    u32 register_address;
    u32 unused;
} LogoGifAdCommand;

typedef struct LogoGifRgbaq {
    u32 red;
    u32 green;
    u32 blue;
    u32 alpha;
} LogoGifRgbaq;

typedef struct LogoGifUv {
    u32 u;
    u32 v;
    u32 unused_08;
    u32 unused_0c;
} LogoGifUv;

typedef struct LogoGifXyz2 {
    u16 x;
    u16 unused_x;
    u16 y;
    u16 unused_y;
    u32 z;
    u32 unused;
} LogoGifXyz2;

typedef struct LogoTestEnvironment {
    LogoGifTag tag;
    LogoGifAdCommand flush_texture_cache;
    LogoGifAdCommand set_clamp_1;
    u64 command;
    u32 set_tex0_register_address;
    u32 set_tex0_unused;
    LogoGifRgbaq color;
    LogoGifUv texture_coordinates_0;
    LogoGifXyz2 vertex_0;
    LogoGifUv texture_coordinates_1;
    LogoGifXyz2 vertex_1;
} LogoTestEnvironment;

extern int x1_xglHddMount(void);
extern int x1_xglHddMcExist(HddCheckRequest *request);
extern int x1_xglHddMcCheck(HddCheckRequest *request);
extern int x1_xglHddActivate(int state);
extern u8 *x1_WorkEnd;
static u8 carddata_0[16];
extern const HddNameTable x1_hddFullReasonTexts;
extern const HddNameTable x1_hddFullAdviceTexts;
extern const char x1_hddAppDataCorruptText[];
extern const char x1_hddUnformattedText[];
extern const char x1_hddFormatRequestText[];
extern const char x1_hddAccessErrorText[];
extern const char x1_hddSkipSavePromptText[];
extern const char x1_hddUseForSaveIntroText[];
extern const char x1_proceedButtonText[];
extern int x1_xglMcRequest(int card, int command, McCheckRequest *request, int *result);
extern const char x1_memoryCardCapacityWarningText[];
extern const char x1_memoryCardMissingText[];
extern const char x1_memoryCardSlot1FullText[];
extern const char x1_memoryCardSlot2FullText[];
extern const char x1_memoryCardBothSlotsFullText[];
extern const char x1_continueWithoutSavingPromptText[];
extern const char x1_insertMemoryCardPromptText[];
extern void x1_Logo(void);
extern const char x1_defaultFontModeText[];
extern void x1_xglMovieInfoInit(LogoMovieInfo *movie);
extern int x1_xglMovieOpen(LogoMovieInfo *movie, const char *path);
extern int x1_xglMoviePlay(LogoMovieInfo *movie);
extern int x1_xglMovieClose(LogoMovieInfo *movie);
extern void FlushCache(int mode);

static int ipuplay(const char *path);

/* Defined here: deviceCheckFontModeText, TestEnv_1_00A0F690, namcoLogoPath, msiLogoPath (data order is section order).
 */
const char x1_deviceCheckFontModeText[8] = "\x19\x03";

/* Runs one memory card check frame, then prints the device check font mode text. Returns the card status. */
static int device_check_sync(void) {
    int status;

    status = x1_xglMcMain();
    x1_xglSleep();
    x1_xglFontPrintDirectOT(-1, x1_deviceCheckFontModeText);
    return status;
}

/*
 * Checks the HDD mount and its save data, showing the matching message until the
 * player responds. Returns 0 when the save data needs no message, and 1 when the mount
 * failed or a message was shown.
 */
static int hdd_check(void) {
    int status;
    HddNameTable names_a;
    HddNameTable names_b;
    HddCheckRequest request;
    const char *text_a;
    const char *text_b;

    status = x1_xglHddMount();
    if (status == -1 || status == -99) {
        return 1;
    }

    /* Status -5: the app data is corrupt. The message stays until the player confirms. */
    for (;;) {
        if (status != -5) {
            break;
        }
        x1_xglFontPrint(LOGO_MESSAGE_X, LOGO_MESSAGE_Y, -1, x1_hddAppDataCorruptText);
        if (x1_PadData.half_2a & PAD_CIRCLE) {
            x1_xglSoundEffectNormalDirect(SE_DECIDE);
            break;
        }
        device_check_sync();
    }
    device_check_sync();

    /* Status -3: the device is unformatted, so the format request is shown. */
    if (status == -3) {
        text_a = x1_hddUnformattedText;
        text_b = x1_hddFormatRequestText;
    } else {
        names_a = x1_hddFullReasonTexts;
        names_b = x1_hddFullAdviceTexts;
        request.buffer = x1_WorkEnd;
        request.result = -1;
        if (x1_xglHddMcExist(&request) > 0) {
            return 0;
        }
        request.size = MC_SAVE_DATA_SIZE;
        request.buffer = carddata_0;
        status = x1_xglHddMcCheck(&request);
        if (status == -1) {
            for (;;) {
                x1_xglFontPrint(LOGO_MESSAGE_X, LOGO_MESSAGE_Y, -1, x1_hddAccessErrorText);
                if (x1_PadData.half_2a & PAD_CIRCLE) {
                    break;
                }
                device_check_sync();
            }
            x1_xglSoundEffectNormalDirect(SE_DECIDE);
            device_check_sync();
            x1_xglHddActivate(2);
            return 1;
        }
        if (status < -1) {
            text_a = names_a.name[-status - 2];
            text_b = names_b.name[-status - 2];
        } else {
            return 0;
        }
    }

    /* Circle skips saving. Cross shows the use-for-save text until the player confirms. */
    for (;;) {
        x1_xglFontPrint(LOGO_MESSAGE_X, LOGO_MESSAGE_Y, -1, text_a);
        x1_xglFontPrintDirectOT(-1, x1_hddSkipSavePromptText);
        if (x1_PadData.half_2a & PAD_CIRCLE) {
            x1_xglSoundEffectNormalDirect(SE_DECIDE);
            break;
        }
        if (x1_PadData.half_2a & PAD_CROSS) {
            x1_xglSoundEffectNormalDirect(SE_CANCEL);
            device_check_sync();
            for (;;) {
                x1_xglFontPrint(LOGO_MESSAGE_X, LOGO_MESSAGE_Y, -1, x1_hddUseForSaveIntroText);
                x1_xglFontPrintDirectOT(-1, text_b);
                x1_xglFontPrintDirectOT(-1, x1_proceedButtonText);
                if (x1_PadData.half_2a & PAD_CIRCLE) {
                    break;
                }
                device_check_sync();
            }
            x1_xglSoundEffectNormalDirect(SE_DECIDE);
            break;
        }
        device_check_sync();
    }
    device_check_sync();
    return 1;
}

/*
 * Checks both memory card slots for a card with enough free space, showing the
 * matching warning until the player responds. Returns the final device status.
 */
static int mc_check(void) {
    McSlotState screen_state[4];
    int slot_status[2];
    McCheckRequest request;
    int free_space[2];
    McSlotState wait_state[4];
    const char *warning;
    const char *capacity_warning;
    int warning_mask;
    int i;

    for (i = LOGO_CARD_SETTLE_FRAMES - 1; i >= 0; i--) {
        screen_state[0].value = device_check_sync();
    }

    slot_status[0] = 0;
    slot_status[1] = 0;
    warning = 0;
    free_space[0] = 0;
    free_space[1] = 0;

    /* Each pass re-reads the free space and slot status and repeats until no warning is left. */
    for (;;) {
        x1_xglMcRequest(0, MC_REQUEST_FREE_SPACE, 0, &slot_status[0]);
        x1_xglMcRequest(1, MC_REQUEST_FREE_SPACE, 0, &slot_status[1]);
        request.status = -1;
        request.workspace_end = x1_WorkEnd;
        x1_xglMcRequest(0, MC_REQUEST_DIRECTORY, &request, &free_space[0]);
        x1_xglMcRequest(1, MC_REQUEST_DIRECTORY, &request, &free_space[1]);

        do {
            screen_state[0].value = device_check_sync();
        } while (screen_state[0].slot.slot0 == MC_STATUS_BUSY || screen_state[0].slot.slot0 == MC_STATUS_ERROR ||
                 screen_state[0].slot.slot1 == MC_STATUS_BUSY || screen_state[0].slot.slot1 == MC_STATUS_ERROR);

        for (i = LOGO_CARD_SETTLE_FRAMES - 1; i >= 0; i--) {
            screen_state[0].value = device_check_sync();
        }

        capacity_warning = x1_memoryCardCapacityWarningText;
        if (screen_state[0].slot.slot0 != MC_STATUS_READY && screen_state[0].slot.slot0 != MC_STATUS_UNFORMATTED &&
            screen_state[0].slot.slot1 != MC_STATUS_READY && screen_state[0].slot.slot1 != MC_STATUS_UNFORMATTED) {
            warning = x1_memoryCardMissingText;
        } else {
            warning_mask = 0;
            do {
                if (screen_state[0].slot.slot0 == MC_STATUS_UNFORMATTED ||
                    screen_state[0].slot.slot1 == MC_STATUS_UNFORMATTED) {
                    break;
                }
                if (screen_state[0].slot.slot0 == MC_STATUS_READY) {
                    if (free_space[0] <= 0 && slot_status[0] < 165) {
                        warning_mask = 1;
                    } else {
                        break;
                    }
                }
                if (screen_state[0].slot.slot1 == MC_STATUS_READY) {
                    if (free_space[1] <= 0 && slot_status[1] < 165) {
                        warning_mask = warning_mask | 2;
                    } else {
                        warning_mask = 0;
                    }
                }
            } while (0);
            switch (warning_mask) {
            case 0: warning = 0; break;
            case 1: warning = x1_memoryCardSlot1FullText; break;
            case 2: warning = x1_memoryCardSlot2FullText; break;
            case 3: warning = x1_memoryCardBothSlotsFullText; break;
            default: break;
            }
        }

        /* Warning prompt: circle continues without saving, cross waits for a card to be inserted. */
        while (warning != 0) {
            x1_xglFontPrint(LOGO_MESSAGE_X, LOGO_MESSAGE_Y, -1, warning);
            if (capacity_warning != 0) {
                x1_xglFontPrintDirectOT(-1, capacity_warning);
            }
            x1_xglFontPrintDirectOT(-1, x1_continueWithoutSavingPromptText);

            if (x1_PadData.half_2a & PAD_CIRCLE) {
                x1_xglSoundEffectNormalDirect(SE_DECIDE);
                warning = 0;
                break;
            }

            if (x1_PadData.half_2a & PAD_CROSS) {
                x1_xglSoundEffectNormalDirect(SE_CANCEL);
                do {
                    wait_state[0].value = device_check_sync();
                    x1_xglFontPrint(LOGO_MESSAGE_X, LOGO_MESSAGE_Y, -1, x1_insertMemoryCardPromptText);
                    if (x1_PadData.half_2a & PAD_CROSS) {
                        x1_xglSoundEffectNormalDirect(SE_DECIDE);
                        break;
                    }
                } while (screen_state[0].value == wait_state[0].value);
                break;
            }

            wait_state[0].value = device_check_sync();
            if (screen_state[0].value != wait_state[0].value) {
                break;
            }
        }

        if (warning == 0) {
            break;
        }
    }

    return device_check_sync();
}

/* Runs the HDD and memory card checks, then shows the default font mode text and the logo. */
void x1_LogoFirst(void) {
    x1_xglRenderClearFrame();
    x1_xglRenderClearColor(OV02_CLEAR_COLOR_BLACK);
    x1_xglSleep();
    x1_xglRenderClearOff();
    if (hdd_check() != 0) {
        mc_check();
    }
    x1_xglFontPrintDirectOT(-1, x1_defaultFontModeText);
    x1_Logo();
}

static LogoTestEnvironment TestEnv_1_00A0F690 = {
    .tag = {0x00008001, 0x808B4000, 0x53531EEE, 0},
    .flush_texture_cache = {0, 0x3F, 0},
    .set_clamp_1 = {0x00000000007FFFF0ULL, 0x08, 0},
    .command = 0,
    .set_tex0_register_address = 0x06,
    .set_tex0_unused = 0,
    .color = {0x80, 0x80, 0x80, 0x80},
    .texture_coordinates_0 = {0, 0, 0, 0},
    .vertex_0 = {0x6FF8, 0, 0x71F7, 0, 0x40000000, 0},
    .texture_coordinates_1 = {0x2000, 0x1C00, 0, 0},
    .vertex_1 = {0x8FF8, 0, 0x8DF7, 0, 0x40000000, 0},
};

/* Plays the IPU movie at path until it ends or START is pressed. Returns 1 when the player skipped it. */
static int ipuplay(const char *path) {
    LogoMovieInfo movie;
    int skipped;
    u32 frame_buffer_base;

    skipped = 0;
    x1_xglMovieInfoInit(&movie);
    frame_buffer_base = LOGO_MOVIE_STREAM_BASE;
    movie.stream_base = frame_buffer_base;
    movie.stream_size = LOGO_MOVIE_STREAM_SIZE;
    movie.stopped = 0;
    frame_buffer_base = LOGO_MOVIE_DISPLAY_BASE;
    x1_xglMovieOpen(&movie, path);
    movie.display_base = frame_buffer_base;
    frame_buffer_base += movie.frame_width * 16;
    movie.display_end = frame_buffer_base;

    for (;;) {
        x1_xglSRand();
        x1_xglFRand();

        if (x1_PadData.half_2a & PAD_START) {
            skipped = 1;
            x1_xglSoundEffectNormalDirect(SE_DECIDE);
            break;
        }

        if (x1_xglMoviePlay(&movie) != 0) {
            break;
        }

        /* The display-buffer value occupies bits 5 and above of the low command word. */
        TestEnv_1_00A0F690.command = 0x2000000640000000ULL | (u64) ~(~0x24020000U & ~((u32)x1_sRender.flip_base << 5));
        FlushCache(0);
        x1_xglDmaDirectNormal(XGL_DMA_CHANNEL_GIF, (u32)&TestEnv_1_00A0F690, LOGO_TEST_ENV_QWC);
        x1_xglSleep();
    }

    x1_xglMovieClose(&movie);
    x1_xglSleep();
    return skipped;
}

const char x1_namcoLogoPath[] = "data\\namco.ipu";
const char x1_msiLogoPath[24] = "data\\logo_msi.ipu";

/* Plays the Namco logo movie and, unless it was skipped, the MSI logo movie after it. */
void x1_Logo(void) {
    x1_xglRenderClearFrame();
    x1_xglRenderClearColor(OV02_CLEAR_COLOR_BLACK);
    x1_xglSleep();
    x1_xglRenderClearDepth();
    if (ipuplay(x1_namcoLogoPath) == 0) {
        /*
         * The original calls ipuplay with jal and returns through the shared
         * epilogue. The do/while (0) keeps the call out of tail position; as the
         * block's last statement the call alone compiles to a jump.
         */
        do {
            ipuplay(x1_msiLogoPath);
        } while (0);
    }
}

int x1_logoUnusedWords[3] = {0, 0, 0};

static u8 carddata_0[16] = {8, 0, 0, 0, 0, 4, 0, 0, 192, 26, 1, 0, 0, 0, 0, 0};

const char x1_hddAppDataCorruptText[264] =
    "\245\317\241\274\245\311\245\307\245\243\245\271\245\257\245\311\245\351\245\244\245\326\244\313\244\242\244\353"
    "\245\274\245\316\245\265\241\274\245\254\244\316\n\n\245\242\245\327\245\352\245\261\241\274\245\267\245\347\245"
    "\363\245\307\241\274\245\277\244\317\307\313\302\273\244\267\244\306\244\244\244\336\244\271\241\243\n\n\n\n\245"
    "\317\241\274\245\311\245\307\245\243\245\271\245\257\245\311\245\351\245\244\245\326\244\362\273\310\315\321\244"
    "\267\244\306\245\327\245\354\245\244\244\271\244\353\276\354\271\347\241\242\n\n\260\354\305\331\245\274\245\316"
    "\245\265\241\274\245\254\244\316\245\242\245\327\245\352\245\261\241\274\245\267\245\347\245\363\245\307\241\274"
    "\245\277\244\362\n\n\245\242\245\363\245\244\245\363\245\271\245\310\241\274\245\353\244\267\244\306\244\253\244"
    "\351\245\244\245\363\245\271\245\310\241\274\245\353\244\267\304\276\244\267\244\306\n\n\262\274\244\265\244\244"
    "\241\243\n\n\n\n\014\200  \241\373\014\200\200\200\245\334\245\277\245\363\241\247\302\263\271\324";

const char x1_hddUnformattedText[96] =
    "\245\317\241\274\245\311\245\307\245\243\245\271\245\257\245\311\245\351\245\244\245\326\244\254\245\325\245\251"
    "\241\274\245\336\245\303\245\310\244\265\244\354\244\306\n\n\244\244\244\312\244\244\244\316\244\307\245\262\241"
    "\274\245\340\244\316\305\323\303\346\267\320\262\341\244\362\245\273\241\274\245\326\244\307\244\255\244\336\244"
    "\273\244\363\241\243";

const char x1_hddFormatRequestText[80] =
    "\260\354\305\331\245\262\241\274\245\340\244\362\310\264\244\261\244\306\n\n\245\317\241\274\245\311\245\307\245"
    "\243\245\271\245\257\245\311\245\351\245\244\245\326\244\316\245\325\245\251\241\274\245\336\245\303\245\310\244"
    "\362\271\324\244\303\244\306\n\n\262\274\244\265\244\244\241\243";

const char x1_hddFolderLimitText[] =
    "\245\317\241\274\245\311\245\307\245\243\245\271\245\257\245\311\245\351\245\244\245\326\244\313\272\356\300\256"
    "\262\304\307\275\244\312\245\325\245\251\245\353\245\300\277\364\n\n\244\316\276\345\270\302\244\362\304\266\244"
    "\250\244\306\244\244\244\336\244\271\241\243\244\263\244\354\260\312\276\345\244\316\245\325\245\251\245\353\245"
    "\300\244\362\n\n\272\356\300\256\244\307\244\255\244\336\244\273\244\363\241\243";

const char x1_hddSaveLimitText[] =
    "\245\317\241\274\245\311\245\307\245\243\245\271\245\257\245\311\245\351\245\244\245\326\244\313\245\273\241\274"
    "\245\326\262\304\307\275\244\312\270\304\277\364\244\316\n\n\276\345\270\302\244\362\304\266\244\250\244\306\244"
    "\244\244\336\244\271\241\243\244\263\244\354\260\312\276\345\244\316\245\273\241\274\245\326\245\307\241\274\245"
    "\277\244\362\n\n\272\356\300\256\244\307\244\255\244\336\244\273\244\363\241\243";

const char x1_hddNoSpaceText[] =
    "\245\317\241\274\245\311\245\307\245\243\245\271\245\257\245\311\245\351\245\244\245\326\244\313\245\274\245\316"
    "\245\265\241\274\245\254\244\316\245\273\241\274\245\326\244\313\n\n\311\254\315\327\244\312\266\365\244\255\316"
    "\316\260\350\244\254\311\324\302\255\244\267\244\306\244\244\244\336\244\271\241\243\n\n\241\312\266\365\244\255"
    "\315\306\316\314\244\310\244\267\244\306\243\262\243\262\243\265\243\313\243\302\260\312\276\345\311\254\315\327"
    "\244\307\244\271\241\243\241\313";

const HddNameTable x1_hddFullReasonTexts = {{x1_hddFolderLimitText, x1_hddSaveLimitText, x1_hddNoSpaceText}};

const char x1_hddDeleteFoldersText[] = "\245\317\241\274\245\311\245\307\245\243\245\271\245\257\n\n\245\311\245\351\245"
                                    "\244\245\326\306\342\244\316\311\324\315\327\244\312\245\325\245\251\245\353\245"
                                    "\300\244\362\272\357\275\374\244\267\244\306\262\274\244\265\244\244\241\243";

const char x1_hddDeleteSavesText[] =
    "\245\317\241\274\245\311\245\307\245\243\245\271\245\257\n\n\245\311\245\351\245\244\245\326\306\342\244\316\311"
    "\324\315\327\244\312\245\273\241\274\245\326\245\325\245\241\245\244\245\353\244\362\272\357\275\374\244\267\244"
    "\306\n\n\262\274\244\265\244\244\241\243";

const char x1_hddFreeSpaceText[] =
    "\245\317\241\274\245\311\245\307\245\243\245\271\245\257\n\n\245\311\245\351\245\244\245\326\306\342\244\316\311"
    "\324\315\327\244\312\245\307\241\274\245\277\244\362\272\357\275\374\244\267\244\306\241\242\243\262\243\262\243"
    "\265\243\313\243\302\n\n\260\312\276\345\244\316\266\365\244\255\315\306\316\314\244\362\263\316\312\335\244\267"
    "\244\306\262\274\244\265\244\244\241\243";

const HddNameTable x1_hddFullAdviceTexts = {{x1_hddDeleteFoldersText, x1_hddDeleteSavesText, x1_hddFreeSpaceText}};

const char x1_hddAccessErrorText[248] =
    "\245\317\241\274\245\311\245\307\245\243\245\271\245\257\245\311\245\351\245\244\245\326\244\313\245\242\245\257"
    "\245\273\245\271\244\307\244\255\244\336\244\273\244\363\241\243\n\n\n\n\245\317\241\274\245\311\245\307\245\243"
    "\245\271\245\257\245\311\245\351\245\244\245\326\244\313\311\325\302\260\244\316\274\350\244\352\260\267\244\244"
    "\300\342\314\300\275\361\244\316\n\n\273\330\274\250\244\313\275\276\244\303\244\306\241\242\245\317\241\274\245"
    "\311\245\307\245\243\245\271\245\257\245\311\245\351\245\244\245\326\244\316\275\244\311\374\244\362\n\n\271\324"
    "\244\303\244\306\262\274\244\265\244\244\241\243\n\n\n\n\245\317\241\274\245\311\245\307\245\243\245\271\245\257"
    "\245\311\245\351\245\244\245\326\244\362\273\310\315\321\244\273\244\272\244\313\245\262\241\274\245\340\244\362\n"
    "\n\273\317\244\341\244\336\244\271\241\243\n\n\n\n\014\200  "
    "\241\373\014\200\200\200\245\334\245\277\245\363\241\247\302\263\271\324";

const char x1_hddSkipSavePromptText[160] =
    "\n\n\n\n\245\262\241\274\245\340\244\316\305\323\303\346\267\320\262\341\244\316\245\273\241\274\245\326\244\313"
    "\241\242\245\317\241\274\245\311\245\307\245\243\245\271\245\257\n\n\245\311\245\351\245\244\245\326\244\362\273"
    "\310\315\321\244\267\244\312\244\244\244\307\245\262\241\274\245\340\244\362\263\253\273\317\244\267\244\336\244"
    "\271\244\253\241\251\n\n\n\n\014\200  "
    "\241\373\014\200\200\200\245\334\245\277\245\363\241\247\273\310\315\321\244\267\244\312\244\244\241\277\014  "
    "\200\241\337\014\200\200\200\245\334\245\277\245\363\241\247\273\310\315\321\244\271\244\353";

const char x1_hddUseForSaveIntroText[72] =
    "\245\262\241\274\245\340\244\316\305\323\303\346\267\320\262\341\244\316\245\273\241\274\245\326\244\313\245\317"
    "\241\274\245\311\245\307\245\243\245\271\245\257\n\n\245\311\245\351\245\244\245\326\244\362\273\310\315\321\244"
    "\271\244\353\276\354\271\347\244\317\241\242";

const char x1_proceedButtonText[32] =
    "\n\n\n\n\014\200  \241\373\014\200\200\200\245\334\245\277\245\363\241\247\277\312\244\340";

const char x1_memoryCardCapacityWarningText[112] =
    "\n\nThis game requires a Memory Card (PS2) with at least\n\n165KB of free space in order to save your progress.";

const char x1_memoryCardMissingText[32] = "No Memory Card (PS2) detected.";

const char x1_memoryCardSlot1FullText[72] = "Insufficient space on the Memory Card (PS2)\n\nin MEMORY CARD slot 1.";

const char x1_memoryCardSlot2FullText[72] = "Insufficient space on the Memory Card (PS2)\n\nin MEMORY CARD slot 2.";

const char x1_memoryCardBothSlotsFullText[80] =
    "Insufficient space on the Memory Card (PS2)\n\nin MEMORY CARD slot 1 and slot 2.";

const char x1_continueWithoutSavingPromptText[88] =
    "\n\nDo you wish to continue without saving\?\n\n\014\200  \241\373\014\200\200\200 Button:YES / \014  "
    "\200\241\337\014\200\200\200 Button:NO";

const char x1_insertMemoryCardPromptText[128] =
    "Please insert a Memory Card (PS2) with at least\n\n165KB available into MEMORY CARD slot 1 or slot 2.\n\n\n\n\014 "
    " \200\241\337\014\200\200\200Button\241\247Cancel";

const char x1_defaultFontModeText[8] = "\031";
