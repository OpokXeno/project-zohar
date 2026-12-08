#include "common.h"
#include "main/xgl_camera.h"
#include "shared.h"
#include "main/xgl_thread.h"
#include "main/xgl_render.h"
#include "main/xgl_cd.h"
#include "main/xgl_font.h"
#include "main/se_bank_load.h"
#include "main/pad.h"
#include "main/game_data.h"
#include "main/game_over.h"
#include "main/xgl_jpeg.h"
#include "main/game_disk_change.h"
#include "main/fade_ctrl.h"
#include "main/xgl_flags.h"
#include "main/res_get_path.h"
#include "main/step_loop.h"
#include "x2_text.h"
#include "x2_files.h"

/* The image buffers lie at fixed places in the resource area (in the original at 0x01000000, 0x01E00000,
 * 0x01D00000 and 0x01C00000): the framebuffer GameDiskChange decodes into for a request of 0x10 and up, and the
 * buffers of the synopsis screen: the panel archive, the compressed background image and the decoded background.
 * They overwrite whatever resources the area held, as in the original. */
#define IMAGE_FRAME_BUFFER ((u8 *)x2_GameResourceArea())
#define SYNOPSIS_ARCHIVE ((u32 *)((u8 *)x2_GameResourceArea() + 0xE00000))
#define SYNOPSIS_IMAGE_BUFFER ((u8 *)x2_GameResourceArea() + 0xD00000)
#define SYNOPSIS_FRAME_BUFFER ((u8 *)x2_GameResourceArea() + 0xC00000)
/* The 8-bit story progress flag (GameSynopsis asks for disc 2 from 0x4C on). */
#define STORY_PROGRESS_FLAG 0x191
/* Intermission and GameDiskChange load their image file this far past
 * the framebuffer. */
#define IMAGE_LOAD_OFFSET 0x100000
/* The first map of a new game: Title's New Game writes it to gameWork.nextMap. */
#define MAP_ID_NEW_GAME 0x1B59
/* Map number 10 that the unreachable cursor-4 arm of Title() writes to nextMap; GameDiskChange and
 * GameSynopsisCrossfadeWait skip it. */
#define MAP_ID_DEBUG_START 10
/* Sound effects of the prompts. */
#define SE_DECIDE 0x1000002
#define SE_SYNOPSIS_OPEN 0x1000006

typedef struct GameSynopsisPanelSet {
    void *framebuffer;
    GameSynopsisPanel outgoing; /* archive image 0, shown first, fades out */
    GameSynopsisPanel incoming; /* archive image 1, fades in */
} GameSynopsisPanelSet;
extern const char x2_gameDiskChangeLogFormat[];
extern const char x2_gameDiskChangeImagePath[];
/* The disc messages; GameDiskSetDiscDigit rewrites their disc digit. */
extern u8 x2_gameDiskInsertText[];
/* "Please insert DISC 2 of\nXenosaga Episode II." */
extern u8 x2_gameDiskIncorrectText[];
/* "Incorrect disc.\n\nPlease insert DISC 2 ..." */
extern u8 x2_gameDiskMissingText[];
/* "There is no disc inserted.\n\nPlease insert DISC 2 ..." */
extern u8 x2_gameDiskCheckingText[];
/* "Checking disc..." */
/* Message by identification status -3..0: checking, insert, wrong disc, no disc. */
extern char *x2_gameDiskStatusTexts[4];
extern const char x2_gameFontStyleControl[];
void x2_GameDiskSetDiscDigit(u8 *text, int digit);
extern const char x2_gameSynopsisArchivePath[];
/* "yajima\synopsis\00.jpg": GameSynopsis writes the image number digits. */
extern char x2_gameSynopsisImagePath[];

static GameSynopsisPanelSet GameSynopsisPanels;

/* Draws the picture kept by GameCopyFrame back over the whole picture, as the original's xglRenderDrawFlipPk on the
 * current packet did: with nothing drawn since the depth clear, the frame shows the kept picture under the synopsis. */
static void gameSynopsisEmitFlip(void) {
    x2_xglRenderDrawFlipPk(0);
}
const char x2_gameDiskChangeLogFormat[24] = "GameDiskChange:%d\n";
const char x2_gameDiskChangeImagePath[24] = "yajima\\diskchg.jpg";
const char x2_gameSynopsisArchivePath[24] = "yajima\\synopsis.bin";

/* Rewrites each '1' or '2' in the disc message text to the disc number digit. */
void x2_GameDiskSetDiscDigit(u8 *text, int digit) {
    u8 *cursor;
    u8 ch;

    cursor = text;
    ch = *cursor;
    if (ch != 0) {
        do {
            if (ch == '1' || ch == '2') {
                *cursor = digit + '0';
            }
            cursor += 1;
            ch = *cursor;
        } while (ch != 0);
    }
}

/* Asks for the disc number given in the low nibble of request (1 or 2)
 * over the disc-change image until the drive identifies it. A request
 * below 0x10 decodes the image into the free resource memory, 0x10 and up
 * (GameSynopsis passes 0x11 / 0x12) into the fixed framebuffer. Returns -1
 * for any other disc number, else 0. */
int x2_GameDiskChange(int request) {
    JpegDecodeControl jpeg;
    int fade;
    int disc;
    int disc_mask;
    u8 *framebuffer;
    u8 *image;
    int status;
    int retry;
    int checked;

    disc = request & 0xF;
    /* The mask of a rejected disc is never used. */
    disc_mask = (int)(1u << ((disc - 1) & 31)); /* the shift count is taken modulo 32, as the original's shift does */
    printf(x2_gameDiskChangeLogFormat, disc);
    if (disc < 1 || disc > 2) {
        return -1;
    }

    /* A block left with break once the requested disc is in the drive. */
    do {
        fade = x2_xglRenderGlobalFadeGet();
        x2_xglRenderGlobalFadeSetPacked(0);
        status = x2_xglCdDiskCheck();
        if (status == -2) {
            status = x2_xglCdDiskCheck();
        }
        if (status > 0 && (status & disc_mask)) {
            break;
        }
        if (request < 0x10) {
            framebuffer = x2_GameResourceGetFreeAddr(0);
        } else {
            framebuffer = IMAGE_FRAME_BUFFER;
        }
        image = framebuffer + IMAGE_LOAD_OFFSET;
        x2_xglCdReadFile(x2_gameDiskChangeImagePath, image, 4, CD_NOTIFY_DUMMY);
        memset(&jpeg, 0, sizeof(jpeg));
        jpeg.source = image;
        jpeg.destination = framebuffer;
        x2_xglJpegDecode(&jpeg);
        retry = 0;
        x2_GameDiskSetDiscDigit(x2_gameDiskInsertText, disc);
        x2_GameDiskSetDiscDigit(x2_gameDiskIncorrectText, disc);
        x2_GameDiskSetDiscDigit(x2_gameDiskMissingText, disc);
        checked = 0;

        /* The disc must be identified on two frames in a row; the
         * archive check runs between them. */
        for (;;) {
            x2_DrawImage(framebuffer);
            status = x2_xglCdDiskCheck();
            if (status == -2) {
                retry = 1;
            }
            if (status > 0 && (status & disc_mask)) {
                if (checked == 1) {
                    break;
                }
                x2_xglCdArcCheck();
                checked = 1;
            } else {
                if (checked) {
                    status = -3;
                }
                checked = 0;
                /* The console's drive was asked again and again, and a disc put in was found. The port
                 * looks again for the pack of the disc: one converted meanwhile is found, and the
                 * check above passes in the next frames. */
                x2_files_wait_for_disc(disc);
                x2_files_look_for_discs();
            }
            x2_xglFontPrintDirectOT(0xFFFFFF, x2_gameFontStyleControl);
            x2_xglFontPrint(0x20, 0x40, 0xFFFFFF,
                         retry == 0             ? (const char *)x2_gameDiskInsertText
                         : status <= 0          ? x2_gameDiskStatusTexts[status + 3]
                         : (status & disc_mask) ? (const char *)x2_gameDiskCheckingText
                                                : (const char *)x2_gameDiskIncorrectText);
            x2_xglSleep();
        }
    } while (0);
    x2_files_wait_for_disc(0);
    x2_xglRenderGlobalFadeSetPacked(fade);
    x2_xglSleep();
    x2_xglSleep();
    return 0;
}

/* The synopsis screen: asks for the disc that matches the story progress,
 * unpacks the synopsis panel archive and decodes the background image of
 * the current chapter, then draws the first frames. */
void x2_GameSynopsis(void) {
    u32 *archive;
    u8 *data;

    if (x2_gameWork.nextMap == MAP_ID_DEBUG_START) {
        return;
    }
    if (x2_xglFlagsGet8(STORY_PROGRESS_FLAG) < 0x4C) {
        x2_GameDiskChange(0x11);
    } else {
        x2_GameDiskChange(0x12);
    }
    x2_xglRenderClearDepth();
    x2_GameCopyFrame();
    x2_xglCdReadFile(x2_gameSynopsisArchivePath, SYNOPSIS_ARCHIVE, 0, CD_NOTIFY_DUMMY);

    /* The same archive layout as Intermission's: a header size, then
     * offsets relative to the 64-byte aligned end of the header. The
     * original rewrote the words in place into addresses (word 0 into the
     * data address itself); the 32-bit words cannot hold host addresses,
     * so the two images are located from the offsets instead: image 0 at
     * the data address, image 1 at the data address plus word 1. */
    archive = SYNOPSIS_ARCHIVE;
    data = (u8 *)archive + ((archive[0] + 63) & ~63);

    /* Each panel image follows a 0x50-byte header. */
    GameSynopsisPanels.outgoing.image = data + 0x50;
    GameSynopsisPanels.incoming.image = data + archive[1] + 0x50;
    GameSynopsisPanels.outgoing.width = 0x200;
    GameSynopsisPanels.outgoing.height = 0x40;
    GameSynopsisPanels.outgoing.qwc = 0x2000;
    GameSynopsisPanels.incoming.width = 0x200;
    GameSynopsisPanels.incoming.height = 0x40;
    GameSynopsisPanels.incoming.qwc = 0x2000;

    if (x2_gameWork.nextMap == MAP_ID_NEW_GAME) {
        x2_xglRenderClearFrame();
        GameSynopsisPanels.framebuffer = 0;
    } else {
        /* The background image number: one past the first progress
         * threshold the story progress is below, with two special cases. */
        int chapter = 0;
        u8 progress = x2_xglFlagsGet8(STORY_PROGRESS_FLAG);
        u8 thresholds[21] = {9, 13, 21, 23, 30, 37, 43, 51, 59, 66, 68, 76, 78, 81, 88, 91, 96, 102, 112, 122, 255};
        JpegDecodeControl jpeg;

        /* 255 ends the table for every progress value but 255 itself: the
         * original has no bound, so a progress of 255 would read past it. */
        while (progress >= thresholds[chapter]) {
            chapter++;
        }
        chapter++;
        /* The two special cases (their story meaning is not known yet):
         * progress exactly 0x87 shows image 20, and the 1-bit flag 0x279
         * shows image 22 over anything else. */
        if (progress == 0x87) {
            chapter = 20;
        }
        if (x2_xglFlagsGet1(0x279)) {
            chapter = 22;
        }
        x2_gameSynopsisImagePath[16] = chapter / 10 + '0';
        x2_gameSynopsisImagePath[17] = chapter % 10 + '0';
        memset(&jpeg, 0, sizeof(jpeg));
        GameSynopsisPanels.framebuffer = SYNOPSIS_FRAME_BUFFER;
        jpeg.destination = SYNOPSIS_FRAME_BUFFER;
        jpeg.source = SYNOPSIS_IMAGE_BUFFER;
        x2_xglCdReadFile(x2_gameSynopsisImagePath, SYNOPSIS_IMAGE_BUFFER, 0, CD_NOTIFY_DUMMY);
        x2_xglJpegDecode(&jpeg);
    }
    gameSynopsisEmitFlip();
    x2_fadeReset();
    x2_fadeClear();
    x2_xglSleep();
    x2_DrawImage(GameSynopsisPanels.framebuffer);
    x2_GameSynopsisDrawPanel(&GameSynopsisPanels.outgoing, 0x200 - GameSynopsisPanels.outgoing.width,
                          0x1C0 - GameSynopsisPanels.outgoing.height, 128);
    x2_xglSleep();
    x2_DrawImage(GameSynopsisPanels.framebuffer);
    x2_GameSynopsisDrawPanel(&GameSynopsisPanels.outgoing, 0x200 - GameSynopsisPanels.outgoing.width,
                          0x1C0 - GameSynopsisPanels.outgoing.height, 128);
    x2_xglSleep();
    x2_xglRenderClearDepth();
}

static void gameSynopsisCrossfadeDraw(int from, int to) {
    const int shown = x2_StepShownBetween(from, to, x2_StepShown);

    x2_DrawImage(GameSynopsisPanels.framebuffer);
    x2_GameSynopsisDrawPanel(&GameSynopsisPanels.outgoing, 0x200 - GameSynopsisPanels.outgoing.width,
                             0x1C0 - GameSynopsisPanels.outgoing.height, 128 - shown);
    x2_GameSynopsisDrawPanel(&GameSynopsisPanels.incoming, 0x200 - GameSynopsisPanels.incoming.width,
                             0x1C0 - GameSynopsisPanels.incoming.height, shown);
}

/* Cross-fades the synopsis panels (the outgoing panel fades out while the
 * incoming one fades in) and waits for decide. Returns 1 when the soft-reset
 * button combination was pressed (and sets CONTROL_SOFT_RESET for it), else
 * 0; does nothing for MAP_ID_DEBUG_START and MAP_ID_NEW_GAME. */
int x2_GameSynopsisCrossfadeWait(void) {
    int alpha;
    int shownFrom;

    alpha = 0;
    if (x2_gameWork.nextMap == MAP_ID_DEBUG_START) {
        return 0;
    }
    if (x2_gameWork.nextMap == MAP_ID_NEW_GAME) {
        return 0;
    }
    x2_seVoiceStartDefault(SE_SYNOPSIS_OPEN);
    shownFrom = alpha;
    for (;;) {
        if (!x2_StepLoopFrameBegin()) {
            x2_StepLoopDrawRunBegin();
            gameSynopsisCrossfadeDraw(shownFrom, alpha);
            x2_StepLoopDrawRunEnd();
            continue;
        }
        shownFrom = alpha;
        alpha += 4;
        if (alpha > 128) {
            alpha = 128;
        }
        gameSynopsisCrossfadeDraw(shownFrom, alpha);
        if ((x2_PadData[0].heldAndPressed & PAD_SOFT_RESET) == PAD_SOFT_RESET) {
            x2_StepLoopLeave();
            x2_gameWork.control |= CONTROL_SOFT_RESET;
            return 1;
        }
        if (!(x2_PadData[0].pressed & PAD_CIRCLE)) {
            x2_StepLoopFrameEnd();
            continue;
        }
        x2_StepLoopLeave();
        x2_seVoiceStartDefault(SE_DECIDE);
        x2_xglSleep();
        x2_DrawImage(GameSynopsisPanels.framebuffer);
        x2_xglSleep();
        x2_DrawImage(GameSynopsisPanels.framebuffer);
        x2_xglSleep();
        return 0;
    }
}

u8 x2_gameDiskInsertText[48] = X2_TEXT_ARRAY(X2_TEXT_MAIN_GAME_DISK_INSERT_TEXT);

u8 x2_gameDiskIncorrectText[64] = X2_TEXT_ARRAY(X2_TEXT_MAIN_GAME_DISK_INCORRECT_TEXT);

u8 x2_gameDiskMissingText[80] = X2_TEXT_ARRAY(X2_TEXT_MAIN_GAME_DISK_MISSING_TEXT);

u8 x2_gameDiskCheckingText[24] = X2_TEXT_ARRAY(X2_TEXT_MAIN_GAME_DISK_CHECKING_TEXT);

char *x2_gameDiskStatusTexts[4] = {x2_gameDiskCheckingText, x2_gameDiskInsertText, x2_gameDiskIncorrectText, x2_gameDiskMissingText};

char x2_gameSynopsisImagePath[24] = "yajima\\synopsis\\00.jpg";

/* TEXT: cells of the tables of this file that x2_text_mount fills. */
static const X2TextCell x2_text_cells[] = {
    X2_TEXT_ARRAY_CELL(x2_gameDiskInsertText, X2_TEXT_MAIN_GAME_DISK_INSERT_TEXT),
    X2_TEXT_ARRAY_CELL(x2_gameDiskIncorrectText, X2_TEXT_MAIN_GAME_DISK_INCORRECT_TEXT),
    X2_TEXT_ARRAY_CELL(x2_gameDiskMissingText, X2_TEXT_MAIN_GAME_DISK_MISSING_TEXT),
    X2_TEXT_ARRAY_CELL(x2_gameDiskCheckingText, X2_TEXT_MAIN_GAME_DISK_CHECKING_TEXT),
};
X2_TEXT_CELLS(x2_text_cells)
