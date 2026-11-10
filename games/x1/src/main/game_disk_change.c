#include "common.h"
#include "shared.h"
#include "main/xgl_packet.h"
#include "main/game_disk_change.h"
#include "main/xgl_cd.h"
#include "main/xgl_dma.h"
#include "main/xgl_font.h"
#include "main/xgl_thread.h"
#include "x1_field_screens.h"

#define DISK_CHANGE_DISC_COUNT 3
#define DISK_CHANGE_TEXT_WHITE 0xFFFFFF
#define DISK_CHANGE_TEXT_X 0x40
#define DISK_CHANGE_TEXT_Y 0x40
#define DISK_CHANGE_PROMPT_Y 0x100

/* The backdrop: an opaque dark green sprite over the whole drawing space at depth 0, not
 * blended, the depth test always passing. */
#define DISK_CHANGE_BG_X0 0x6FF8
#define DISK_CHANGE_BG_Y0 0x71F7
#define DISK_CHANGE_BG_X1 0x8FF8
#define DISK_CHANGE_BG_Y1 0x8DF7
#define DISK_CHANGE_BG_GREEN 0x40
#define DISK_CHANGE_BG_ALPHA 0x80

extern const char x1_diskChangeFormat[24];
extern const unsigned char x1_disk1And2Text[16];
extern const unsigned char x1_detectingText[16];
extern const char x1_pressStartForceContinueText[40];
extern const char x1_diskChangeEffectControl[];
extern int x1_xglCdDiskCheck(void);
extern void x1_xglFontPrintDirectOT(int ot, const char *text);

const char x1_diskChangeFormat[24] = "GameDiskChange:%d %d\n";

/* JP: ＤＩＳＫ１＆２
 * EN: DISK 1 & 2 */
const unsigned char x1_disk1And2Text[16] = "\xA3\xC4\xA3\xC9\xA3\xD3\xA3\xCB\xA3\xB1\xA1\xF5\xA3\xB2";

/* JP: 認識中…
 * EN: Detecting... */
const unsigned char x1_detectingText[16] = "\xC7\xA7\xBC\xB1\xC3\xE6\xA1\xC4";

/* JP: ＳＴＡＲＴで強制続行
 * EN: Press START to force continuation */
const char x1_pressStartForceContinueText[40] =
    "\x19\x01\xA3\xD3\xA3\xD4\xA3\xC1\xA3\xD2\xA3\xD4\x19\x00\xA4\xC7\xB6\xAF\xC0\xA9\xC2\xB3\xB9\xD4";

static u8 mes00_1[55];

static u8 mes01_2[85];

static u8 mes02_3[41];

static char *tbl_4[8];

/* JP: ＤＩＳＣ１を取り出して、\n\nＤＩＳＣ２を挿入して下さい。
 * EN: Please remove DISC 1,\n\nand insert DISC 2. */
static u8 mes00_1[55] =
    "\xA3\xC4\xA3\xC9\xA3\xD3\xA3\xC3\xA3\xB1\xA4\xF2\xBC\xE8\xA4\xEA\xBD\xD0\xA4\xB7\xA4\xC6\xA1\xA2\n\n\xA3\xC4\xA3"
    "\xC9\xA3\xD3\xA3\xC3\xA3\xB2\xA4\xF2\xC1\xDE\xC6\xFE\xA4\xB7\xA4\xC6\xB2\xBC\xA4\xB5\xA4\xA4\xA1\xA3";

/* JP: ＤＩＳＣが違います。ＤＩＳＣを取り出して、\n\nゼノサーガのＤＩＳＣ２を挿入して下さい。
 * EN: Wrong DISC. Please remove the DISC,\n\nand insert Xenosaga DISC 2. */
static u8 mes01_2[85] =
    "\xA3\xC4\xA3\xC9\xA3\xD3\xA3\xC3\xA4\xAC\xB0\xE3\xA4\xA4\xA4\xDE\xA4\xB9\xA1\xA3\xA3\xC4\xA3\xC9\xA3\xD3\xA3\xC3"
    "\xA4\xF2\xBC\xE8\xA4\xEA\xBD\xD0\xA4\xB7\xA4\xC6\xA1\xA2\n\n\xA5\xBC\xA5\xCE\xA5\xB5\xA1\xBC\xA5\xAC\xA4\xCE\xA3"
    "\xC4\xA3\xC9\xA3\xD3\xA3\xC3\xA3\xB2\xA4\xF2\xC1\xDE\xC6\xFE\xA4\xB7\xA4\xC6\xB2\xBC\xA4\xB5\xA4\xA4\xA1\xA3";

/* JP: ゼノサーガのＤＩＳＣ２を挿入して下さい。
 * EN: Please insert Xenosaga DISC 2. */
static u8 mes02_3[41] = "\xA5\xBC\xA5\xCE\xA5\xB5\xA1\xBC\xA5\xAC\xA4\xCE\xA3\xC4\xA3\xC9\xA3\xD3\xA3\xC3\xA3\xB2\xA4"
                        "\xF2\xC1\xDE\xC6\xFE\xA4\xB7\xA4\xC6\xB2\xBC\xA4\xB5\xA4\xA4\xA1\xA3";

static char *tbl_4[8] = {(char *)x1_detectingText, (char *)mes02_3, (char *)mes01_2,       (char *)mes02_3,
                         (char *)mes01_2,       (char *)mes01_2, (char *)x1_disk1And2Text, (char *)mes01_2};

/* Text: {reset}{effect 3} */
const char x1_diskChangeEffectControl[4] = "\x0B\x0D\x03";

u8 x1_GameDiskChangeT10K = 0;

/* Draws the backdrop that the prompt is printed over. The original sent it as a fixed
 * packet into the current packet list. */
static void drawbg(void) {
    ZrFrame *frame = x1_screen_frame();
    ZrState state;
    Zr2dVertex corners[2];
    uint32_t color = x1_screen_rgba(0, DISK_CHANGE_BG_GREEN, 0, DISK_CHANGE_BG_ALPHA);

    if (frame == 0) {
        return;
    }
    zr_state_default(&state);
    state.depth_test = ZR_DEPTH_ALWAYS;
    state.depth_write = 1;
    zr_2d_set_state(frame, &state);
    x1_screen_vertex(&corners[0], DISK_CHANGE_BG_X0, DISK_CHANGE_BG_Y0, 0, color, 0.0f, 0.0f);
    x1_screen_vertex(&corners[1], DISK_CHANGE_BG_X1, DISK_CHANGE_BG_Y1, 0, color, 0.0f, 0.0f);
    zr_2d_sprite(frame, corners);
}

/* Replaces each fullwidth-digit placeholder in `str` with the digit for `disk_number`. */
static void replace(u8 *str, int disk_number) {
    u8 *ch;

    ch = str;
    if (*ch != 0) {
        do {
            /* The placeholder is a fullwidth digit: 0xA3 followed by 0xB0 to 0xBF. */
            if (ch[0] == 0xA3 && (ch[1] & 0xF0) == 0xB0) {
                ch[1] = (u8)(disk_number - 0x50);
            }
            ch += 2;
        } while (*ch != 0);
    }
}

/*
 * Waits until disc `disk_number` (1 to 3) is in the drive, showing the prompt meanwhile;
 * START skips the wait.  Returns -1 for an invalid disc number, otherwise 0.
 */
int x1_GameDiskChange(int disk_number) {
    int disk_check;
    int retry;

    printf(x1_diskChangeFormat, disk_number, x1_GameDiskChangeT10K);

    if (disk_number < 1 || disk_number > DISK_CHANGE_DISC_COUNT) {
        return -1;
    }

    disk_check = x1_xglCdDiskCheck();
    switch (disk_check) {
    case CD_DISC_FLAG_DISC1:
        /* Low byte of the Shift-JIS fullwidth digit (0xA3 0xB1) naming the disc in the drive. */
        mes00_1[9] = 0xB1;
        break;
    case CD_DISC_FLAG_DISC2: mes00_1[9] = 0xB2; break;
    case CD_DISC_FLAG_DISC3: mes00_1[9] = 0xB3; break;
    case CD_DISC_FLAGS_DUAL_LAYER: return 0;
    default: break;
    }

    retry = 0;
    replace(&mes00_1[0x10], disk_number);
    replace(mes01_2, disk_number);
    replace(mes02_3, disk_number);

    /* From here on the requested disc is held as its bit in the drive's disc mask. */
    disk_number = 1 << (disk_number - 1);
    /* Redraw the prompt each frame until the wanted disc is found or START is pressed. */
    while ((disk_check = x1_xglCdDiskCheck()) <= 0 || !(disk_check & disk_number)) {
        if (disk_check == CD_CHECK_SHELL_OPEN) {
            retry = 1;
        }
        drawbg();
        x1_xglFontPrintDirectOT(DISK_CHANGE_TEXT_WHITE, x1_diskChangeEffectControl);
        if (retry == 0) {
            x1_xglFontPrint(DISK_CHANGE_TEXT_X, DISK_CHANGE_TEXT_Y, DISK_CHANGE_TEXT_WHITE, (const char *)mes00_1);
        } else {
            x1_xglFontPrint(DISK_CHANGE_TEXT_X, DISK_CHANGE_TEXT_Y, DISK_CHANGE_TEXT_WHITE, tbl_4[disk_check + 3]);
        }
        x1_xglFontPrint(DISK_CHANGE_TEXT_X, DISK_CHANGE_PROMPT_Y, DISK_CHANGE_TEXT_WHITE, x1_pressStartForceContinueText);
        if (x1_PadData.half_2a & PAD_START) {
            break;
        }
        x1_xglSleep();
    }

    x1_xglCdArcCheck();
    x1_xglSleep();
    return 0;
}
