#include "common.h"
#include "shared.h"
#include "main/xgl_packet.h"
#include "main/game_disk_change.h"
#include "main/xgl_cd.h"
#include "main/xgl_dma.h"
#include "main/xgl_font.h"
#include "main/xgl_thread.h"
#include "main/step_loop.h"
#include "x1_field_screens.h"
#include "x1_text.h"
#include "x1_frame.h"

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
extern const char x1_diskChangeEffectControl[];
extern int x1_xglCdDiskCheck(void);
extern void x1_xglFontPrintDirectOT(int ot, const char *text);

const char x1_diskChangeFormat[24] = "GameDiskChange:%d %d\n";

static u8 mes00_1[55];

static u8 mes01_2[85];

static u8 mes02_3[41];

static char *tbl_4[8];

/* JP: ＤＩＳＣ１を取り出して、\n\nＤＩＳＣ２を挿入して下さい。
 * EN: Please remove DISC 1,\n\nand insert DISC 2. */
static u8 mes00_1[55] = X1_TEXT_ARRAY(X1_TEXT_MAIN_GAME_DISK_CHANGE_MES00_1);

/* JP: ＤＩＳＣが違います。ＤＩＳＣを取り出して、\n\nゼノサーガのＤＩＳＣ２を挿入して下さい。
 * EN: Wrong DISC. Please remove the DISC,\n\nand insert Xenosaga DISC 2. */
static u8 mes01_2[85] = X1_TEXT_ARRAY(X1_TEXT_MAIN_GAME_DISK_CHANGE_MES01_2);

/* JP: ゼノサーガのＤＩＳＣ２を挿入して下さい。
 * EN: Please insert Xenosaga DISC 2. */
static u8 mes02_3[41] = X1_TEXT_ARRAY(X1_TEXT_MAIN_GAME_DISK_CHANGE_MES02_3);

static char *tbl_4[8] = {X1_TEXT_CELL(X1_TEXT_MAIN_DETECTING_TEXT),
                         (char *)mes02_3,
                         (char *)mes01_2,
                         (char *)mes02_3,
                         (char *)mes01_2,
                         (char *)mes01_2,
                         X1_TEXT_CELL(X1_TEXT_MAIN_DISK1_AND2_TEXT),
                         (char *)mes01_2};

/* Text: {reset}{effect 3} */
const char x1_diskChangeEffectControl[4] = "\x0B\x0D\x03";

u8 x1_GameDiskChangeT10K = 0;

/* Draws the backdrop that the prompt is printed over. The original sent it as a fixed
 * packet into the current packet list. */
static void drawbg_plain(void) {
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
    /* The backdrop is a plain colour over the whole wide picture. */
    x1_frame_anchor_set(ZR_ANCHOR_FILL);
    zr_2d_sprite(frame, corners);
    x1_frame_anchor_set(ZR_ANCHOR_CENTRE);
}

/* The backdrop is interface, drawn by the game thread under the prompt. */
static void drawbg(void) {
    x1_frame_layer_begin(ZR_LAYER_INTERFACE);
    drawbg_plain();
    x1_frame_layer_end();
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
    X1StepFrame frame = X1_STEP_FRAME_INIT;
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
    /* Redraw the prompt each frame until the wanted disc is found or START is pressed. The
     * drive is asked once per logic frame, the prompt is drawn and START read on every frame
     * (main/step_loop.h). */
    for (;;) {
        const XglPadRecord *pad;

        x1_StepFrameBegin(&frame);
        x1_StepPadTaken(0, 0xffff, 0xffff);
        pad = x1_StepPad(0);
        if (frame.tick) {
            disk_check = x1_xglCdDiskCheck();
            if (!(disk_check <= 0 || !(disk_check & disk_number))) {
                break;
            }
            if (disk_check == CD_CHECK_SHELL_OPEN) {
                retry = 1;
            }
        }
        drawbg();
        x1_xglFontPrintDirectOT(DISK_CHANGE_TEXT_WHITE, x1_diskChangeEffectControl);
        if (retry == 0) {
            x1_xglFontPrint(DISK_CHANGE_TEXT_X, DISK_CHANGE_TEXT_Y, DISK_CHANGE_TEXT_WHITE, (const char *)mes00_1);
        } else {
            x1_xglFontPrint(DISK_CHANGE_TEXT_X, DISK_CHANGE_TEXT_Y, DISK_CHANGE_TEXT_WHITE, tbl_4[disk_check + 3]);
        }
        x1_xglFontPrint(DISK_CHANGE_TEXT_X, DISK_CHANGE_PROMPT_Y, DISK_CHANGE_TEXT_WHITE,
                        x1_text(X1_TEXT_MAIN_PRESS_START_FORCE_CONTINUE_TEXT));
        if (pad->pressed & PAD_START) {
            break;
        }
        x1_StepFrameEnd(&frame);
    }

    x1_xglCdArcCheck();
    x1_xglSleep();
    return 0;
}

/* TEXT: cells of the tables of this file that x1_text_mount fills. */
static const X1TextCell x1_text_cells[] = {
    X1_TEXT_ARRAY_CELL(mes00_1, X1_TEXT_MAIN_GAME_DISK_CHANGE_MES00_1),
    X1_TEXT_ARRAY_CELL(mes01_2, X1_TEXT_MAIN_GAME_DISK_CHANGE_MES01_2),
    X1_TEXT_ARRAY_CELL(mes02_3, X1_TEXT_MAIN_GAME_DISK_CHANGE_MES02_3),
    X1_TEXT_POINTER_CELL(tbl_4[0], X1_TEXT_MAIN_DETECTING_TEXT),
    X1_TEXT_POINTER_CELL(tbl_4[6], X1_TEXT_MAIN_DISK1_AND2_TEXT),
};
X1_TEXT_CELLS(x1_text_cells)
