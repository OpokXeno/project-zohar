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
#include "x1_text.h"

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
extern const char x1_createPartitionLabel[];
extern const char x1_writeResourceLabel[];
extern const char x1_createSubPartitionFormat[];
extern const char x1_formatPartitionLabel[];
extern const char x1_mountPartitionLabel[];
extern const char x1_startInstallLabel[];
extern const char x1_checkFileCreateLabel[];
extern const char x1_checkFileWriteLabel[];
extern const char x1_checkFileCloseLabel[];
extern const char x1_checkFileUnmountLabel[];
extern const char x1_checkFileMountLabel[];
extern const char x1_installCallbackFormat[];
extern const char x1_installErrorFormat[];
static char anim_4[4];
static char sztmp_5[3];
static char sztmp_6[6];
static const char *mes_7[3];
extern const char x1_installArchivePath[];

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
    x1_xglFontPrintDirectOT(-1, x1_text(X1_TEXT_OV02_TITLE_HDD_INSTALL_INSTALL_SCREEN_FONT_TEXT));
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
    x1_xglFontPrint(HDD_MESSAGE_X, HDD_MESSAGE_Y, -1, x1_text(X1_TEXT_OV02_INSTALLING_TEXT));
    switch (command) {
    case HDD_INSTALL_STAGE_BEGIN:
        x1_xglFontDebugPrintf(HDD_STATUS_X, HDD_STATUS_Y, x1_text(X1_TEXT_OV02_INSTALL_START_LABEL));
        break;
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
        x1_xglFontPrint(HDD_MESSAGE_X, 80, -1, x1_text(X1_TEXT_OV02_INSTALL_ABORT_BUTTON_TEXT));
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
                x1_xglFontPrint(HDD_MESSAGE_X, HDD_MESSAGE_Y, -1, x1_text(X1_TEXT_OV02_INSTALL_ABORT_PROMPT_TEXT));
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
    case HDD_INSTALL_STAGE_DONE:
        x1_xglFontDebugPrintf(HDD_STATUS_X, HDD_STATUS_Y, x1_text(X1_TEXT_OV02_INSTALL_COMPLETE_LABEL));
        break;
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
            x1_xglFontPrint(HDD_MESSAGE_X, HDD_MESSAGE_Y, -1, x1_text(X1_TEXT_OV02_INSTALL_START_PROMPT_TEXT));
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
                x1_xglFontPrint(HDD_MESSAGE_X, HDD_MESSAGE_Y, -1, x1_text(X1_TEXT_OV02_INSTALL_COMPLETE_TEXT));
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
            x1_xglFontPrint(HDD_MESSAGE_X, HDD_MESSAGE_Y, -1, x1_text(X1_TEXT_OV02_INSTALL_FAILED_TEXT));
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
            x1_xglFontPrint(HDD_MESSAGE_X, HDD_MESSAGE_Y, -1, x1_text(X1_TEXT_OV02_UNINSTALL_START_PROMPT_TEXT));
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
                x1_xglFontPrint(HDD_MESSAGE_X, HDD_MESSAGE_Y, -1, x1_text(X1_TEXT_OV02_UNINSTALL_COMPLETE_TEXT));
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
            x1_xglFontPrint(HDD_MESSAGE_X, HDD_MESSAGE_Y, -1, x1_text(X1_TEXT_OV02_UNINSTALL_FAILED_TEXT));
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
    x1_xglFontPrintDirectOT(-1, x1_text(X1_TEXT_OV02_TITLE_HDD_INSTALL_INSTALL_SCREEN_FONT_TEXT));
    switch (command) {
    case HDD_SCREEN_INSTALL: TitleHddInstallSubInstall(); break;
    case HDD_SCREEN_UNINSTALL: TitleHddInstallSubUninstall(); break;
    case HDD_SCREEN_MESSAGE_FIRST:
    case HDD_SCREEN_MESSAGE_FIRST + 1:
    case HDD_SCREEN_MESSAGE_LAST:
        count = HDD_INPUT_DELAY;
        for (;;) {
            x1_xglFontPrint(HDD_MESSAGE_X, HDD_MESSAGE_Y, -1, mes_7[command - HDD_SCREEN_MESSAGE_FIRST]);
            x1_xglFontPrintDirectOT(-1, x1_text(X1_TEXT_OV02_INSTALL_CANCEL_TEXT));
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
            x1_xglFontPrint(HDD_MESSAGE_X, HDD_MESSAGE_Y, -1, x1_text(X1_TEXT_OV02_INSTALL_ACCESS_FAIL_TEXT));
            x1_xglFontPrintDirectOT(-1, x1_text(X1_TEXT_OV02_UNINSTALL_CANCEL_TEXT));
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

static char anim_4[4] = "-\177|/";

static char sztmp_5[3] = "%c";

static char sztmp_6[6] = "%3d\033\022";

static const char *mes_7[3] = {X1_TEXT_CELL(X1_TEXT_OV02_INSTALL_ACCESS_FAIL_TEXT),
                               X1_TEXT_CELL(X1_TEXT_OV02_INSTALL_UNFORMATTED_TEXT),
                               X1_TEXT_CELL(X1_TEXT_OV02_INSTALL_NO_SPACE_TEXT)};

int x1_UmnVecMat = 0;

int x1_UmnModel[320] = {0};

u32 x1_UmnBackRgba = 0;

const char x1_createPartitionLabel[24] = "Create Partition";

const char x1_writeResourceLabel[16] = "Write Resource";

const char x1_createSubPartitionFormat[32] = "Create Sub Partition %1d";

const char x1_formatPartitionLabel[24] = "Format Partition";

const char x1_mountPartitionLabel[16] = "Mount Partition";

const char x1_startInstallLabel[16] = "Start Install";

const char x1_checkFileCreateLabel[24] = "CheckFile Create";

const char x1_checkFileWriteLabel[16] = "CheckFile Write";

const char x1_checkFileCloseLabel[16] = "CheckFile Close";

const char x1_checkFileUnmountLabel[24] = "CheckFile Unmount";

const char x1_checkFileMountLabel[16] = "CheckFile Mount";

const char x1_installCallbackFormat[16] = "%d:%d(%08x)\n";

const char x1_installErrorFormat[24] = "Error %2d/%8x";

const char x1_installArchivePath[24] = "data\\yajima\\hddi.bin";

static unsigned char count_3;

/* TEXT: cells of the tables of this file that x1_text_mount fills. */
static const X1TextCell x1_text_cells[] = {
    X1_TEXT_POINTER_CELL(mes_7[0], X1_TEXT_OV02_INSTALL_ACCESS_FAIL_TEXT),
    X1_TEXT_POINTER_CELL(mes_7[1], X1_TEXT_OV02_INSTALL_UNFORMATTED_TEXT),
    X1_TEXT_POINTER_CELL(mes_7[2], X1_TEXT_OV02_INSTALL_NO_SPACE_TEXT),
};
X1_TEXT_CELLS(x1_text_cells)
