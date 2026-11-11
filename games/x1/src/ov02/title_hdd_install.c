/*
 * OV02 original TU 4: 0x00a017f0..0x00a023a8 (5 functions)
 * The hard disk install screen of the title, and the globals of the umn screens that share
 * this object file.
 *
 * The original reached TitleHddInstall from the title screen: its third entry (install or
 * uninstall, chosen by what xglHddMount reported about the disk) called
 * TitleHddInstall(cursor) and then showed the title again (ov02/title.c, Title, case
 * TITLE_CHOICE_HDD_INSTALL). The port has no hard disk: the hard disk layer (main/xgl_hdd.c)
 * answers as a console without one, so xglHddMount reports no disk, the title never shows
 * the entry and never calls this screen. The screen is kept as the original had it, on the
 * port's services, for that same layer: a call takes the "no hard disk" paths.
 */
#include "common.h"
#include "shared.h"
#include "main/xgl_render.h"
#include "main/xgl_thread.h"
#include "main/xgl_font.h"
#include "main/xgl_hdd.h"
#include "xgl_hdd.h"
#include "main/xgl_jpeg.h"
#include "main/xgl_cd.h"
#include "main/xgl_sound.h"
#include "main/xgl_dma.h"
#include "main/control_entry.h"
#include "ov02/ov02.h"
#include "ov02/title_hdd_install.h"
#include "ov02/umn_interface2.h"
#include "x1_picture.h"
#include "zohar/zr.h"

/* TitleHddInstall screens: the command the title passes for the state of the hard disk. */
#define HDD_SCREEN_INSTALL 0
#define HDD_SCREEN_UNINSTALL 1
#define HDD_SCREEN_MESSAGE_FIRST 2 /* mes_7[command - 2] */
#define HDD_SCREEN_MESSAGE_LAST 4
#define HDD_SCREEN_REACTIVATE 5

/* Frames the screens ignore the pad after they appear. */
#define HDD_INPUT_DELAY 4

/* Position of the screen's message and of the installer's progress text. */
#define HDD_MESSAGE_X 32
#define HDD_MESSAGE_Y 16
#define HDD_STATUS_X 84
#define HDD_STATUS_Y 208

/* The install archive: a 0x40-byte header, then one jpeg for every fifth of the progress. */
#define HDD_ARCHIVE_HEADER_SIZE 0x40
#define HDD_PROGRESS_IMAGES 5
#define HDD_PROGRESS_PERCENT_PER_IMAGE 20

/* The decoded jpeg: one picture of the whole screen, 32 bits per pixel. The original sent
 * it to the draw buffer in two halves of 0x7000 quadwords. */
#define HDD_PICTURE_WIDTH 512
#define HDD_PICTURE_HEIGHT 448
#define HDD_TRANSFER_BUFFER_SIZE (HDD_PICTURE_WIDTH * HDD_PICTURE_HEIGHT * 4)

struct HddInstallParams {
    u8 *image_data;
    u8 step;
    u8 unmodeled_05[3];
    u8 *transfer_buffer;
};

/* Gauge block read by tyaDrawGauge: the same layout as TyaGaugeArgs (src/main/tya_draw_gauge.h). */
struct HddInstallGauge {
    short x;
    short y;
    unsigned int vertex_attribute;
    short width;
    short height;
    unsigned short current;
    unsigned short maximum;
    unsigned char filled_color[4];
    unsigned char unfilled_color[4];
};

typedef JpegDecodeControl HddInstallJpegRequest;

extern void x1_tyaDrawGauge(struct HddInstallGauge *gauge);
static unsigned char count_3;
extern const char x1_installingText[];
extern const char x1_installStartLabel[];
extern const char x1_createPartitionLabel[];
extern const char x1_writeResourceLabel[];
extern const char x1_createSubPartitionFormat[];
extern const char x1_formatPartitionLabel[];
extern const char x1_mountPartitionLabel[];
extern const char x1_startInstallLabel[];
extern const char x1_installAbortButtonText[];
extern const char x1_installAbortPromptText[];
extern const char x1_checkFileCreateLabel[];
extern const char x1_checkFileWriteLabel[];
extern const char x1_checkFileCloseLabel[];
extern const char x1_checkFileUnmountLabel[];
extern const char x1_checkFileMountLabel[];
extern const char x1_installCompleteLabel[];
extern const char x1_installCallbackFormat[];
extern const char x1_installErrorFormat[];
static char anim_4[4];
static char sztmp_5[3];
static char sztmp_6[6];
static const char *mes_7[3];
extern const char x1_installStartPromptText[];
extern const char x1_installCompleteText[];
extern const char x1_installFailedText[];
extern const char x1_uninstallStartPromptText[];
extern const char x1_uninstallCompleteText[];
extern const char x1_uninstallFailedText[];
extern const char x1_installArchivePath[];
extern const char x1_installAccessFailText[];
extern const char x1_installCancelText[];
extern const char x1_uninstallCancelText[];

/* The offset of picture index of the install archive: the header starts with one 32-bit
 * little-endian offset per picture. */
static int hdd_archive_offset(const u8 *archive, int index) {
    const u8 *word = archive + index * 4;

    return (int)((u32)word[0] | (u32)word[1] << 8 | (u32)word[2] << 16 | (u32)word[3] << 24);
}

/* The installer keeps one transfer-buffer pointer in its own BSS. */
static struct HddInstallParams *HddInstallParam;

UmnWorkData x1_UmnWork = {0};

unsigned char *x1_UmnWorkEnd = 0;
unsigned char *x1_UmnTexAddr = 0;
unsigned char *x1_UmnBgCubeXtx = 0;
unsigned char *x1_UmnBgCubeLex = 0;
MenuModelUnit *x1_UmnModelUkn = 0;
MenuModelUnit *x1_UmnModelSon = 0;
XglTaskScheduler *x1_task_xmx = 0;
XglTaskScheduler *x1_umn_task = 0;
unsigned char *x1_UmnMemory = 0;
unsigned char *x1_UmnWorkEndTop = 0;
UmnInterface2State *x1_UmnInterface2 = 0;
/* Font control bytes passed to the existing font-script renderer. */
static const char installScreenFontText[8] = "\x0f\x44\x00\x80\x0d\x03";

/*
 * Shows the decoded picture of the transfer buffer over the whole screen, ends the frame,
 * then draws the screen font.
 *
 * The original sent an image transfer of the buffer into the draw buffer: BITBLTBUF with
 * the draw buffer (DBP = sRender.draw_buffer_base << 5) 512 pixels wide in 32-bit pixels,
 * TRXPOS 0, 0, TRXREG 512 by 448, TRXDIR from memory, the two halves of the picture, then
 * TEXFLUSH. The port draws the picture as the image of the buffer with the state of a
 * plain transfer, at the back of the frame.
 */
static void HddInstallSync(void) {
    u8 *transfer_buffer;
    ZrImage *image;

    transfer_buffer = HddInstallParam->transfer_buffer;
    image = x1_picture_image(transfer_buffer, HDD_PICTURE_WIDTH, HDD_PICTURE_HEIGHT);
    if (image != 0) {
        zr_image_update(image, transfer_buffer);
        x1_picture_draw(image, 0, 0, HDD_PICTURE_WIDTH, HDD_PICTURE_HEIGHT, 0, 0);
    }
    x1_xglSleep();
    x1_xglFontPrintDirectOT(-1, installScreenFontText);
}

/*
 * Progress callback for xglHddInstall. Draws the stage text and the copy gauge,
 * decodes the next progress image and handles the abort prompt. Returns nonzero to
 * stop the install.
 */
static int HddInstallCB(int command, int offset, void *param) {
    int *status = param;
    struct HddInstallGauge gauge;
    FontPrintArgument print_args[2];
    HddInstallJpegRequest jpeg_request;
    int percent;
    int step;
    u8 *base;
    PadPrefix *pad;

    if (*status != 0) {
        HddInstallSync();
        return *status;
    }
    x1_xglFontPrint(HDD_MESSAGE_X, HDD_MESSAGE_Y, -1, x1_installingText);
    switch (command) {
    case HDD_INSTALL_STAGE_BEGIN: x1_xglFontDebugPrintf(HDD_STATUS_X, HDD_STATUS_Y, x1_installStartLabel); break;
    case HDD_INSTALL_STAGE_RESOURCE_READ: x1_xglFontDebugPrintf(HDD_STATUS_X, HDD_STATUS_Y, x1_createPartitionLabel); break;
    case HDD_INSTALL_STAGE_PARTITION_OPEN: x1_xglFontDebugPrintf(HDD_STATUS_X, HDD_STATUS_Y, x1_writeResourceLabel); break;
    case HDD_INSTALL_STAGE_EXTEND:
        x1_xglFontDebugPrintf(HDD_STATUS_X, HDD_STATUS_Y, x1_createSubPartitionFormat, offset);
        break;
    case HDD_INSTALL_STAGE_FORMAT: x1_xglFontDebugPrintf(HDD_STATUS_X, HDD_STATUS_Y, x1_formatPartitionLabel); break;
    case HDD_INSTALL_STAGE_MOUNT: x1_xglFontDebugPrintf(HDD_STATUS_X, HDD_STATUS_Y, x1_mountPartitionLabel); break;
    case HDD_INSTALL_STAGE_COPY:
        if (offset == 0) {
            x1_xglFontDebugPrintf(HDD_STATUS_X, HDD_STATUS_Y, x1_startInstallLabel);
            break;
        }
        gauge.x = 168;
        gauge.y = 416;
        gauge.vertex_attribute = -1;
        gauge.width = 320;
        gauge.height = 12;
        gauge.current = offset;
        gauge.maximum = offset >> 16;
        gauge.filled_color[0] = 0x80;
        gauge.filled_color[1] = 0xC0;
        gauge.filled_color[2] = 0x80;
        gauge.filled_color[3] = 0x80;
        gauge.unfilled_color[0] = 0x40;
        gauge.unfilled_color[1] = 0x40;
        gauge.unfilled_color[2] = 0x40;
        gauge.unfilled_color[3] = 0x80;
        x1_tyaDrawGauge(&gauge);
        x1_xglFontPrint(HDD_MESSAGE_X, 80, -1, x1_installAbortButtonText);
        print_args[0].text = sztmp_5;
        print_args[1].integer = (u32)anim_4[(count_3 >> 3) & 3];
        x1_xglFontPrintf(152, 414, -1, print_args);
        count_3++;
        print_args[0].text = sztmp_6;
        percent = ((offset & 0xFFFF) * 100) / (offset >> 16);
        print_args[1].integer = percent;
        x1_xglFontPrintf(168, 400, -1, print_args);
        step = (int)print_args[1].integer / HDD_PROGRESS_PERCENT_PER_IMAGE;
        if (step != HddInstallParam->step && step < HDD_PROGRESS_IMAGES) {
            base = HddInstallParam->image_data;
            memset(&jpeg_request, 0, sizeof(jpeg_request));
            HddInstallParam->step = step;
            jpeg_request.source = base + hdd_archive_offset(base, step) + HDD_ARCHIVE_HEADER_SIZE;
            jpeg_request.destination = HddInstallParam->transfer_buffer;
            x1_xglJpegDecode(&jpeg_request);
        }
        /* Cross asks for an abort: Circle aborts, Cross resumes the copy. */
        pad = &x1_PadData;
        if ((pad->half_2a & PAD_CROSS) != 0) {
            x1_xglSoundEffectNormalDirect(SE_CANCEL);
            HddInstallSync();
            while (1) {
                x1_xglFontPrint(HDD_MESSAGE_X, HDD_MESSAGE_Y, -1, x1_installAbortPromptText);
                if ((x1_PadData.half_2a & PAD_CIRCLE) != 0) {
                    x1_xglSoundEffectNormalDirect(SE_DECIDE);
                    *status = 1;
                    return 1;
                }
                if ((x1_PadData.half_2a & PAD_CROSS) != 0) {
                    x1_xglSoundEffectNormalDirect(SE_CANCEL);
                    if (x1_xglHddCheck() < 0) {
                        *status = 2;
                        return 2;
                    }
                    break;
                } else {
                    HddInstallSync();
                }
            }
        }
        break;
    case HDD_INSTALL_STAGE_FINISH:
        switch (offset) {
        case 0: x1_xglFontDebugPrintf(HDD_STATUS_X, HDD_STATUS_Y, x1_checkFileCreateLabel); break;
        case 1: x1_xglFontDebugPrintf(HDD_STATUS_X, HDD_STATUS_Y, x1_checkFileWriteLabel); break;
        case 2: x1_xglFontDebugPrintf(HDD_STATUS_X, HDD_STATUS_Y, x1_checkFileCloseLabel); break;
        case 3: x1_xglFontDebugPrintf(HDD_STATUS_X, HDD_STATUS_Y, x1_checkFileUnmountLabel); break;
        case 4: x1_xglFontDebugPrintf(HDD_STATUS_X, HDD_STATUS_Y, x1_checkFileMountLabel); break;
        }
        break;
    case HDD_INSTALL_STAGE_DONE: x1_xglFontDebugPrintf(HDD_STATUS_X, HDD_STATUS_Y, x1_installCompleteLabel); break;
    case HDD_INSTALL_FAIL_REMOUNT:
    case HDD_INSTALL_FAIL_UNMOUNT:
    case HDD_INSTALL_FAIL_CHECK_CLOSE:
    case HDD_INSTALL_FAIL_CHECK_WRITE:
    case HDD_INSTALL_FAIL_CHECK_OPEN:
    case HDD_INSTALL_FAIL_DATA_CLOSE:
    case HDD_INSTALL_FAIL_DATA_WRITE:
    case HDD_INSTALL_FAIL_DATA_OPEN:
    case HDD_INSTALL_FAIL_MOUNT:
    case HDD_INSTALL_FAIL_FORMAT:
    case HDD_INSTALL_FAIL_PARTITION_CLOSE:
    case HDD_INSTALL_FAIL_EXTEND:
    case HDD_INSTALL_FAIL_WRITE_HEADER:
    case HDD_INSTALL_FAIL_PARTITION_OPEN:
    case HDD_INSTALL_FAIL_RESOURCE:
        printf(x1_installCallbackFormat, command, offset, offset);
        x1_xglFontDebugPrintf(HDD_STATUS_X, HDD_STATUS_Y, x1_installErrorFormat, command, offset);
        break;
    }
    HddInstallSync();
    return 0;
}

/*
 * Runs the install screen: the start prompt, the install, then the completion or
 * failure prompt. Returns when the player leaves the screen.
 */
static void TitleHddInstallSubInstall(void) {
    int installStatus;
    int result;
    int frames;
    u16 pad;

    for (;;) {
        installStatus = 0;
        frames = HDD_INPUT_DELAY;
        for (;;) {
            x1_xglFontPrint(HDD_MESSAGE_X, HDD_MESSAGE_Y, -1, x1_installStartPromptText);
            HddInstallSync();
            if (frames > 0) {
                frames--;
                continue;
            }
            pad = x1_PadData.half_2a;
            if (pad & PAD_CIRCLE) {
                break;
            }
            if (pad & PAD_CROSS) {
                x1_xglSoundEffectNormalDirect(SE_CANCEL);
                return;
            }
        }
        /* Check the disk, then run the install when the check passed. */
        x1_xglSoundEffectNormalDirect(SE_DECIDE);
        result = x1_xglHddCheck();
        if (result == 0) {
            result = x1_xglHddInstall(HddInstallCB, &installStatus);
        }
        if (result == 1) {
            HddInstallSync();
            return;
        }
        if (result == 0) {
            x1_xglHddActivate(1);
            result = x1_xglHddActivate(-1);
        } else {
            result = 0;
        }
        HddInstallSync();
        frames = HDD_INPUT_DELAY;
        if (result == 1) {
            for (;;) {
                x1_xglFontPrint(HDD_MESSAGE_X, HDD_MESSAGE_Y, -1, x1_installCompleteText);
                HddInstallSync();
                if (frames > 0) {
                    frames--;
                    continue;
                }
                pad = x1_PadData.half_2a;
                if (pad & PAD_CIRCLE) {
                    x1_xglSoundEffectNormalDirect(SE_DECIDE);
                    return;
                }
            }
        }
        /* Failure prompt: Circle leaves the screen, Cross returns to the start prompt. */
        for (;;) {
            x1_xglFontPrint(HDD_MESSAGE_X, HDD_MESSAGE_Y, -1, x1_installFailedText);
            HddInstallSync();
            if (frames > 0) {
                frames--;
                continue;
            }
            pad = x1_PadData.half_2a;
            if (pad & PAD_CIRCLE) {
                x1_xglSoundEffectNormalDirect(SE_DECIDE);
                return;
            }
            if (pad & PAD_CROSS) {
                break;
            }
        }
        x1_xglSoundEffectNormalDirect(SE_CANCEL);
        HddInstallSync();
    }
}

/* Runs the uninstall screen with the same prompt flow as the install screen. */
static void TitleHddInstallSubUninstall(void) {
    int result;
    int frames;
    u16 pad;

    for (;;) {
        frames = HDD_INPUT_DELAY;
        for (;;) {
            x1_xglFontPrint(HDD_MESSAGE_X, HDD_MESSAGE_Y, -1, x1_uninstallStartPromptText);
            HddInstallSync();
            if (frames > 0) {
                frames--;
                continue;
            }
            pad = x1_PadData.half_2a;
            if (pad & PAD_CIRCLE) {
                break;
            }
            if (pad & PAD_CROSS) {
                x1_xglSoundEffectNormalDirect(SE_CANCEL);
                return;
            }
        }
        x1_xglSoundEffectNormalDirect(SE_DECIDE);
        result = x1_xglHddCheck2();
        if (result == 0) {
            result = x1_xglHddUninstall();
        }
        frames = HDD_INPUT_DELAY;
        HddInstallSync();
        if (result == 0) {
            for (;;) {
                x1_xglFontPrint(HDD_MESSAGE_X, HDD_MESSAGE_Y, -1, x1_uninstallCompleteText);
                HddInstallSync();
                if (frames > 0) {
                    frames--;
                    continue;
                }
                pad = x1_PadData.half_2a;
                if (pad & PAD_CIRCLE) {
                    x1_xglSoundEffectNormalDirect(SE_DECIDE);
                    return;
                }
            }
        }
        for (;;) {
            x1_xglFontPrint(HDD_MESSAGE_X, HDD_MESSAGE_Y, -1, x1_uninstallFailedText);
            HddInstallSync();
            if (frames > 0) {
                frames--;
                continue;
            }
            pad = x1_PadData.half_2a;
            if (pad & PAD_CIRCLE) {
                x1_xglSoundEffectNormalDirect(SE_DECIDE);
                x1_xglHddCheck();
                return;
            }
            if (pad & PAD_CROSS) {
                break;
            }
        }
        x1_xglSoundEffectNormalDirect(SE_CANCEL);
        HddInstallSync();
    }
}

/*
 * Entry point of the HDD install screen. Reads the install archive, decodes its first
 * image, then shows the install, uninstall or message screen selected by command.
 */
void x1_TitleHddInstall(int command) {
    struct HddInstallParams params;
    HddInstallJpegRequest request;
    u8 *buffer;
    u8 *saved_work_end;
    u8 *transfer_buffer;
    int size;
    int count;

    saved_work_end = x1_WorkEnd;
    if (command == HDD_SCREEN_INSTALL) {
        if (x1_xglHddCheck() != 0) {
            command = HDD_SCREEN_MESSAGE_FIRST;
        }
    } else if (command == HDD_SCREEN_UNINSTALL) {
        if (x1_xglHddCheck2() != 0) {
            x1_xglHddActivate(0);
            command = HDD_SCREEN_REACTIVATE;
        }
    }
    /* Read the archive into the free work area and place the transfer buffer after it. */
    buffer = x1_WorkEnd;
    size = x1_xglCdReadFile(x1_installArchivePath, buffer, 0, 1);
    transfer_buffer = __builtin_align_up(buffer + size, 64);
    x1_WorkEnd = transfer_buffer + HDD_TRANSFER_BUFFER_SIZE;
    params.image_data = buffer;
    params.step = 0;
    params.transfer_buffer = transfer_buffer;
    memset(&request, 0, sizeof(request));
    request.source = buffer + HDD_ARCHIVE_HEADER_SIZE;
    request.destination = transfer_buffer;
    x1_xglJpegDecode(&request);
    HddInstallParam = &params;
    HddInstallSync();
    x1_xglFontPrintDirectOT(-1, installScreenFontText);
    switch (command) {
    case HDD_SCREEN_INSTALL: TitleHddInstallSubInstall(); break;
    case HDD_SCREEN_UNINSTALL: TitleHddInstallSubUninstall(); break;
    case HDD_SCREEN_MESSAGE_FIRST:
    case HDD_SCREEN_MESSAGE_FIRST + 1:
    case HDD_SCREEN_MESSAGE_LAST:
        count = HDD_INPUT_DELAY;
        for (;;) {
            x1_xglFontPrint(HDD_MESSAGE_X, HDD_MESSAGE_Y, -1, mes_7[command - HDD_SCREEN_MESSAGE_FIRST]);
            x1_xglFontPrintDirectOT(-1, x1_installCancelText);
            HddInstallSync();
            if (count > 0) {
                count--;
            } else if ((x1_PadData.half_2a & PAD_CIRCLE) != 0) {
                x1_xglSoundEffectNormalDirect(SE_DECIDE);
                break;
            }
        }
        break;
    case HDD_SCREEN_REACTIVATE:
        count = HDD_INPUT_DELAY;
        for (;;) {
            x1_xglFontPrint(HDD_MESSAGE_X, HDD_MESSAGE_Y, -1, x1_installAccessFailText);
            x1_xglFontPrintDirectOT(-1, x1_uninstallCancelText);
            HddInstallSync();
            if (count > 0) {
                count--;
            } else if ((x1_PadData.half_2a & PAD_CIRCLE) != 0) {
                x1_xglSoundEffectNormalDirect(SE_DECIDE);
                break;
            }
        }
        x1_xglHddActivate(259);
        x1_xglHddCheck();
        break;
    }
    HddInstallSync();
    x1_picture_release(transfer_buffer);
    x1_WorkEnd = saved_work_end;
}

extern const char x1_installUnformattedText[56];
extern const char x1_installNoSpaceText[];
extern const char x1_installAccessFailText[];

static char anim_4[4] = "-\177|/";

static char sztmp_5[3] = "%c";

static char sztmp_6[6] = "%3d\033\022";

static const char *mes_7[3] = {x1_installAccessFailText, x1_installUnformattedText, x1_installNoSpaceText};

int x1_UmnVecMat = 0;

int x1_UmnModel[320] = {0};

u32 x1_UmnBackRgba = 0;

const char x1_installingText[96] =
    "\031\001\245\244\245\363\245\271\245\310\241\274\245\353\303\346\244\307\244\271\241\243\241\310\243\320\243\354"
    "\243\341\243\371\243\323\243\364\243\341\243\364\243\351\243\357\243\356\010\210\000\010\243\262\241\311\313\334"
    "\302\316\244\316\n\n\305\305\270\273\244\362\300\332\244\351\244\312\244\244\244\307\244\257\244\300\244\265\244"
    "\244\241\243";

const char x1_installStartLabel[16] = "Install Start";

const char x1_createPartitionLabel[24] = "Create Partition";

const char x1_writeResourceLabel[16] = "Write Resource";

const char x1_createSubPartitionFormat[32] = "Create Sub Partition %1d";

const char x1_formatPartitionLabel[24] = "Format Partition";

const char x1_mountPartitionLabel[16] = "Mount Partition";

const char x1_startInstallLabel[16] = "Start Install";

const char x1_installAbortButtonText[32] =
    "\031\000\014  \200\241\337\014\200\200\200\245\334\245\277\245\363\241\247\303\346\303\307";

const char x1_installAbortPromptText[104] =
    "\245\244\245\363\245\271\245\310\241\274\245\353\244\317\244\336\244\300\264\260\316\273\244\267\244\306\244\244"
    "\244\336\244\273\244\363\241\243\n\n\303\346\303\307\244\267\244\336\244\271\244\253\241\251\n\n\014\200  "
    "\241\373\014\200\200\200\245\334\245\277\245\363\241\247\303\346\303\307\241\277\014  "
    "\200\241\337\014\200\200\200\245\334\245\277\245\363\241\247\267\321\302\263";

const char x1_checkFileCreateLabel[24] = "CheckFile Create";

const char x1_checkFileWriteLabel[16] = "CheckFile Write";

const char x1_checkFileCloseLabel[16] = "CheckFile Close";

const char x1_checkFileUnmountLabel[24] = "CheckFile Unmount";

const char x1_checkFileMountLabel[16] = "CheckFile Mount";

const char x1_installCompleteLabel[24] = "Install Complete";

const char x1_installCallbackFormat[16] = "%d:%d(%08x)\n";

const char x1_installErrorFormat[24] = "Error %2d/%8x";

const char x1_installStartPromptText[112] =
    "\245\274\245\316\245\265\241\274\245\254\244\316\245\244\245\363\245\271\245\310\241\274\245\353\244\362\263\253"
    "\273\317\244\267\244\336\244\271\241\243\n\n\244\350\244\355\244\267\244\244\244\307\244\271\244\253\241\251\n\n"
    "\014\200  \241\373\014\200\200\200\245\334\245\277\245\363\241\247\263\253\273\317\241\277\014  "
    "\200\241\337\014\200\200\200\245\334\245\277\245\363\241\247\245\255\245\343\245\363\245\273\245\353";

const char x1_installCompleteText[72] =
    "\245\244\245\363\245\271\245\310\241\274\245\353\244\254\300\265\276\357\244\313\275\252\316\273\244\267\244\336"
    "\244\267\244\277\241\243\n\n\014\200  "
    "\241\373\014\200\200\200\245\334\245\277\245\363\241\247\245\277\245\244\245\310\245\353\244\313\314\341\244\353";

const char x1_installFailedText[112] =
    "\245\244\245\363\245\271\245\310\241\274\245\353\244\313\274\272\307\324\244\267\244\336\244\267\244\277\241\243\n"
    "\n\245\244\245\363\245\271\245\310\241\274\245\353\244\362\303\346\273\337\244\267\244\336\244\271\244\253\241\251"
    "\n\n\014\200  \241\373\014\200\200\200\245\334\245\277\245\363\241\247\244\317\244\244\241\277\014  "
    "\200\241\337\014\200\200\200\245\334\245\277\245\363\241\247\244\244\244\244\244\250";

const char x1_uninstallStartPromptText[120] =
    "\245\274\245\316\245\265\241\274\245\254\244\316\245\242\245\363\245\244\245\363\245\271\245\310\241\274\245\353"
    "\244\362\263\253\273\317\244\267\244\336\244\271\241\243\n\n\244\350\244\355\244\267\244\244\244\307\244\271\244"
    "\253\241\251\n\n\014\200  \241\373\014\200\200\200\245\334\245\277\245\363\241\247\263\253\273\317\241\277\014  "
    "\200\241\337\014\200\200\200\245\334\245\277\245\363\241\247\245\255\245\343\245\363\245\273\245\353";

const char x1_uninstallCompleteText[80] =
    "\245\242\245\363\245\244\245\363\245\271\245\310\241\274\245\353\244\254\300\265\276\357\244\313\275\252\316\273"
    "\244\267\244\336\244\267\244\277\241\243\n\n\014\200  "
    "\241\373\014\200\200\200\245\334\245\277\245\363\241\247\245\277\245\244\245\310\245\353\244\313\314\341\244\353";

const char x1_uninstallFailedText[120] =
    "\245\242\245\363\245\244\245\363\245\271\245\310\241\274\245\353\244\313\274\272\307\324\244\267\244\336\244\267"
    "\244\277\241\243\n\n\245\242\245\363\245\244\245\363\245\271\245\310\241\274\245\353\244\362\303\346\273\337\244"
    "\267\244\336\244\271\244\253\241\251\n\n\014\200  "
    "\241\373\014\200\200\200\245\334\245\277\245\363\241\247\244\317\244\244\241\277\014  "
    "\200\241\337\014\200\200\200\245\334\245\277\245\363\241\247\244\244\244\244\244\250";

const char x1_installArchivePath[24] = "data\\yajima\\hddi.bin";

const char x1_installNoSpaceText[240] =
    "\245\317\241\274\245\311\245\307\245\243\245\271\245\257\245\311\245\351\245\244\245\326\244\313\241\242\245\274"
    "\245\316\245\265\241\274\245\254\244\316\n\n\245\244\245\363\245\271\245\310\241\274\245\353\244\313\311\254\315"
    "\327\244\312\266\365\244\255\315\306\316\314\244\254\302\255\244\352\244\336\244\273\244\363\241\243\n\n\010\210"
    "\377\370\241\312\266\365\244\255\315\306\316\314\244\310\244\267\244\306\031\001\243\261\243\267\243\271\243\262"
    "\243\315\243\302\031\000\260\312\276\345\311\254\315\327\244\307\244\271\241\243\010\210\377\370\241\313\n\n\n\n"
    "\302\276\244\316\245\242\245\327\245\352\245\261\241\274\245\267\245\347\245\363\244\362\245\242\245\363\245\244"
    "\245\363\245\271\245\310\241\274\245\353\244\271\244\353\244\310\241\242\n\n\245\244\245\363\245\271\245\310\241"
    "\274\245\353\244\307\244\255\244\353\244\350\244\246\244\313\244\312\244\353\262\304\307\275\300\255\244\254\244"
    "\242\244\352\244\336\244\271\241\243";

const char x1_installUnformattedText[56] =
    "\245\317\241\274\245\311\245\307\245\243\245\271\245\257\245\311\245\351\245\244\245\326\244\254\245\325\245\251"
    "\241\274\245\336\245\303\245\310\244\265\244\354\244\306\n\n\244\244\244\336\244\273\244\363\241\243";

const char x1_installAccessFailText[48] =
    "\245\317\241\274\245\311\245\307\245\243\245\271\245\257\245\311\245\351\245\244\245\326\244\313\245\242\245\257"
    "\245\273\245\271\244\307\244\255\244\336\244\273\244\363\241\243";

const char x1_installCancelText[72] =
    "\n\n\n\n\245\244\245\363\245\271\245\310\241\274\245\353\244\362\303\346\273\337\244\267\244\336\244\271\241\243\n"
    "\n\014\200  "
    "\241\373\014\200\200\200\245\334\245\277\245\363\241\247\245\277\245\244\245\310\245\353\244\313\314\341\244\353";

const char x1_uninstallCancelText[72] =
    "\n\n\n\n\245\242\245\363\245\244\245\363\245\271\245\310\241\274\245\353\244\362\303\346\273\337\244\267\244\336"
    "\244\271\241\243\n\n\014\200  "
    "\241\373\014\200\200\200\245\334\245\277\245\363\241\247\245\277\245\244\245\310\245\353\244\313\314\341\244\353";

static unsigned char count_3;
