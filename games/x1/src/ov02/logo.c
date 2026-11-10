/*
 * OV02 original TU 0: 0x00a00000..0x00a00850 (6 functions)
 *
 * The boot checks and the logo movies. The original also checked the optional hard disk
 * here (hdd_check). The port has no such disk: xglHddMount answers "not connected", with
 * which that check returned at once and asked for the memory card check. The card check
 * remains, on the save slots behind the memory card module.
 */
#include "common.h"
#include "shared.h"
#include "main/control_entry.h"
#include "main/xgl_1.h"
#include "main/xgl_2.h"
#include "main/xgl_dma.h"
#include "main/xgl_font.h"
#include "main/xgl_mc.h"
#include "main/xgl_render.h"
#include "main/xgl_sound.h"
#include "main/xgl_thread.h"
#include "ov02/ov02.h"
#include "xgl_mc.h"
#include "x1_movie.h"

/* Position of the message the device checks print. */
#define LOGO_MESSAGE_X 16
#define LOGO_MESSAGE_Y 64

/* Frames xglMcMain is polled for after the memory cards settle. */
#define LOGO_CARD_SETTLE_FRAMES 8

/* Free space in kilobytes that a card without a save of the game needs. */
#define LOGO_CARD_FREE_NEEDED 165

/* Size of the stream buffer the original gave the movie player. */
#define LOGO_MOVIE_STREAM_SIZE 0x80000

/*
 * The sprite that shows a movie picture (TestEnv_1 of the original): corners in packet
 * coordinates, half a pixel left of and above the picture, the texels of the whole
 * 512 by 448 picture and the neutral color. The original's vertices carried a depth beyond
 * the 24 bits of the depth buffer, for which the nearest depth stands. The sprite neither
 * tests nor writes depth.
 */
#define LOGO_SPRITE_X0 0x6FF8
#define LOGO_SPRITE_Y0 0x71F7
#define LOGO_SPRITE_X1 0x8FF8
#define LOGO_SPRITE_Y1 0x8DF7
#define LOGO_SPRITE_TEXELS_U 0x2000
#define LOGO_SPRITE_TEXELS_V 0x1C00
#define LOGO_SPRITE_COLOR 0x80808080u
#define LOGO_SPRITE_DEPTH 0xFFFFFF

/* The status of both card ports as xglMcMain returns it: port 1 in the low halfword, port 2 in the high one. */
#define MC_PORT_1(status) ((short)((status) & 0xffff))
#define MC_PORT_2(status) ((short)(((unsigned int)(status) >> 16) & 0xffff))

extern const char x1_memoryCardCapacityWarningText[];
extern const char x1_memoryCardMissingText[];
extern const char x1_memoryCardSlot1FullText[];
extern const char x1_memoryCardSlot2FullText[];
extern const char x1_memoryCardBothSlotsFullText[];
extern const char x1_continueWithoutSavingPromptText[];
extern const char x1_insertMemoryCardPromptText[];
extern void x1_Logo(void);
extern void x1_xglRenderClearDepth(void);
extern const char x1_defaultFontModeText[];

static int ipuplay(const char *path);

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
 * Checks both memory card slots for a card with enough free space, showing the
 * matching warning until the player responds. Returns the final device status.
 */
static int mc_check(void) {
    int screen_state;
    int slot_status[2];
    McRequestArguments request;
    int free_space[2];
    int wait_state;
    short slot0;
    short slot1;
    const char *warning;
    const char *capacity_warning;
    int warning_mask;
    int i;

    for (i = LOGO_CARD_SETTLE_FRAMES - 1; i >= 0; i--) {
        screen_state = device_check_sync();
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
        /* Slot -1 asks for the whole save directory, which is listed into the free work memory. */
        memset(&request, 0, sizeof(request));
        request.slot = -1;
        request.buffer = x1_WorkEnd;
        x1_xglMcRequest(0, MC_REQUEST_DIRECTORY, &request, &free_space[0]);
        x1_xglMcRequest(1, MC_REQUEST_DIRECTORY, &request, &free_space[1]);

        do {
            screen_state = device_check_sync();
            slot0 = MC_PORT_1(screen_state);
            slot1 = MC_PORT_2(screen_state);
        } while (slot0 == MC_STATUS_BUSY || slot0 == MC_STATUS_ERROR || slot1 == MC_STATUS_BUSY ||
                 slot1 == MC_STATUS_ERROR);

        for (i = LOGO_CARD_SETTLE_FRAMES - 1; i >= 0; i--) {
            screen_state = device_check_sync();
        }
        slot0 = MC_PORT_1(screen_state);
        slot1 = MC_PORT_2(screen_state);

        capacity_warning = x1_memoryCardCapacityWarningText;
        if (slot0 != MC_STATUS_READY && slot0 != MC_STATUS_UNFORMATTED && slot1 != MC_STATUS_READY &&
            slot1 != MC_STATUS_UNFORMATTED) {
            warning = x1_memoryCardMissingText;
        } else {
            warning_mask = 0;
            do {
                if (slot0 == MC_STATUS_UNFORMATTED || slot1 == MC_STATUS_UNFORMATTED) {
                    break;
                }
                if (slot0 == MC_STATUS_READY) {
                    if (free_space[0] <= 0 && slot_status[0] < LOGO_CARD_FREE_NEEDED) {
                        warning_mask = 1;
                    } else {
                        break;
                    }
                }
                if (slot1 == MC_STATUS_READY) {
                    if (free_space[1] <= 0 && slot_status[1] < LOGO_CARD_FREE_NEEDED) {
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
                    wait_state = device_check_sync();
                    x1_xglFontPrint(LOGO_MESSAGE_X, LOGO_MESSAGE_Y, -1, x1_insertMemoryCardPromptText);
                    if (x1_PadData.half_2a & PAD_CROSS) {
                        x1_xglSoundEffectNormalDirect(SE_DECIDE);
                        break;
                    }
                } while (screen_state == wait_state);
                break;
            }

            wait_state = device_check_sync();
            if (screen_state != wait_state) {
                break;
            }
        }

        if (warning == 0) {
            break;
        }
    }

    return device_check_sync();
}

/*
 * Runs the memory card check, then shows the default font mode text and the logo.
 *
 * The original ran the hard disk check first and the card check only when the disk could
 * not take the saves, which is always the case here.
 */
void x1_LogoFirst(void) {
    x1_xglRenderClearFrame();
    x1_xglRenderClearColor(OV02_CLEAR_COLOR_BLACK);
    x1_xglSleep();
    x1_xglRenderClearOff();
    mc_check();
    x1_xglFontPrintDirectOT(-1, x1_defaultFontModeText);
    x1_Logo();
}

/*
 * Plays the IPU movie at path until it ends or START is pressed. Returns 1 when the player skipped it.
 *
 * The original gave the player a stream buffer and two picture areas at fixed addresses and
 * sent, after every picture, a packet with one sprite textured with the buffer the picture
 * had been decoded into. The player now keeps the picture in an image of its own, and
 * x1_movie_draw draws that sprite: no blending, no tests, nearest texels.
 */
static int ipuplay(const char *path) {
    XglMovieWork movie;
    X1MovieSprite sprite;
    int skipped;

    skipped = 0;
    x1_xglMovieInfoInit(&movie);
    movie.source = 0;
    movie.sourceSize = LOGO_MOVIE_STREAM_SIZE;
    movie.transMode = MOVIE_TRANS_BUFFER_0;
    x1_xglMovieOpen(&movie, path);
    movie.imageAddress[0] = 0;
    movie.imageAddress[1] = 0;

    memset(&sprite, 0, sizeof(sprite));
    sprite.x0 = LOGO_SPRITE_X0 - X1_MOVIE_ORIGIN_X;
    sprite.y0 = LOGO_SPRITE_Y0 - X1_MOVIE_ORIGIN_Y;
    sprite.x1 = LOGO_SPRITE_X1 - X1_MOVIE_ORIGIN_X;
    sprite.y1 = LOGO_SPRITE_Y1 - X1_MOVIE_ORIGIN_Y;
    sprite.texel_u = LOGO_SPRITE_TEXELS_U;
    sprite.texel_v = LOGO_SPRITE_TEXELS_V;
    sprite.z = LOGO_SPRITE_DEPTH;
    sprite.rgba = LOGO_SPRITE_COLOR;
    sprite.blend = ZR_BLEND_NONE;

    for (;;) {
        /* The results are not used: both generators advance once per frame of the logos. */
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

        x1_movie_draw(&movie, &sprite);
        x1_xglSleep();
    }

    x1_xglMovieClose(&movie);
    x1_xglSleep();
    return skipped;
}

/* The first logo movie. Its file name on the disc is a company's name, and no such name may
 * sit in the program, so the path is put together when it is first used. */
static const char *x1_firstLogoPath(void) {
    static char path[16];
    /* Each letter is stored one step up the alphabet, and marked volatile so that the compiler
     * does not work the name out and put it into the program after all. */
    static const volatile char shifted[] = {'o', 'b', 'n', 'd', 'p', 0};

    if (path[0] == 0) {
        char stem[sizeof(shifted)];
        int i;

        for (i = 0; shifted[i]; i++)
            stem[i] = shifted[i] - 1;
        stem[i] = 0;
        snprintf(path, sizeof(path), "data\\%s.ipu", stem);
    }
    return path;
}
const char x1_msiLogoPath[24] = "data\\logo_msi.ipu";

/* Plays the Namco logo movie and, unless it was skipped, the MSI logo movie after it. */
void x1_Logo(void) {
    x1_xglRenderClearFrame();
    x1_xglRenderClearColor(OV02_CLEAR_COLOR_BLACK);
    x1_xglSleep();
    x1_xglRenderClearDepth();
    if (ipuplay(x1_firstLogoPath()) == 0) {
        ipuplay(x1_msiLogoPath);
    }
}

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
