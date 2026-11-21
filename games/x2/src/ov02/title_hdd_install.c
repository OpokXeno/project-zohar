/*
 * The install and uninstall screens of the title.
 *
 * The original reached TitleHddInstall from the title (ov02/title.c) when the mount of the
 * hard disk unit (xglHddMount) found a unit. The port has no unit: the hard disk layer
 * (main/xgl_hdd.c) answers as a console without one, so the title never shows the entry and
 * never calls this screen. The screens are kept as the original had them, on the port's
 * services, for that same layer: a call takes the "no unit" paths (the check fails, so the
 * message screen runs, and an install or uninstall request fails).
 */
#include "common.h"
#include "shared.h"
#include "main/xgl_thread.h"
#include "main/xgl_font.h"
#include "main/xgl_jpeg.h"
#include "main/tya_draw_gauge.h"

#include "main/pad.h"
#include "main/xgl_hdd.h"
#include "main/control_entry.h"
#include "ov02/title_hdd_install.h"
#include "main/xgl_cd.h"
#include "main/se_bank_load.h"
#include "x2_picture.h"
#include "zohar/zr.h"
#include "x2_text.h"

/* Frames the screens ignore the pad after they appear. */
#define HDD_INPUT_DELAY 4
/* Position of the screen message and of the installer's status text. */
#define HDD_MESSAGE_X 32
#define HDD_MESSAGE_Y 16
#define HDD_STATUS_X 84
#define HDD_STATUS_Y 208
/* Progress gauge box (tyaDrawGauge) and the texts drawn over it while an install copies its images. */
#define HDD_GAUGE_X 168
#define HDD_GAUGE_Y 416
#define HDD_GAUGE_WIDTH 320
#define HDD_GAUGE_HEIGHT 12
#define HDD_HINT_X 32
#define HDD_HINT_Y 80
#define HDD_COUNTER_X 152
#define HDD_COUNTER_Y 414
#define HDD_PERCENT_X 168
#define HDD_PERCENT_Y 400
/* The install archive: a 0x40-byte header, then one jpeg for every fifth of the progress. */
#define HDD_ARCHIVE_HEADER_SIZE 0x40
#define HDD_PROGRESS_IMAGES 5
#define HDD_PROGRESS_PERCENT_PER_IMAGE 20
/* Failures xglHddInstall reports to its callback as a negative command (the values of src/main/xgl_hdd.c). */
#define HDD_INSTALL_FAIL_RESOURCE (-1)
#define HDD_INSTALL_FAIL_PARTITION_OPEN (-2)
#define HDD_INSTALL_FAIL_WRITE_HEADER (-3)
#define HDD_INSTALL_FAIL_EXTEND (-4)
#define HDD_INSTALL_FAIL_PARTITION_CLOSE (-5)
#define HDD_INSTALL_FAIL_FORMAT (-6)
#define HDD_INSTALL_FAIL_MOUNT (-7)
#define HDD_INSTALL_FAIL_DATA_OPEN (-8)
#define HDD_INSTALL_FAIL_DATA_WRITE (-9)
#define HDD_INSTALL_FAIL_DATA_CLOSE (-10)
#define HDD_INSTALL_FAIL_CHECK_OPEN (-11)
#define HDD_INSTALL_FAIL_CHECK_WRITE (-12)
#define HDD_INSTALL_FAIL_CHECK_CLOSE (-13)
#define HDD_INSTALL_FAIL_UNMOUNT (-14)
#define HDD_INSTALL_FAIL_REMOUNT (-15)
/* Sound ids: CIRCLE plays the decide sound, CROSS the cancel sound. */
#define HDD_SE_DECIDE 0x1000002
#define HDD_SE_CANCEL 0x1000008

/* The decoded jpeg: one picture of the whole screen, 32 bits per pixel. The original sent it to
 * the draw buffer in two halves of 0x7000 quadwords; the port draws it as one image. */
#define HDD_PICTURE_WIDTH 512
#define HDD_PICTURE_HEIGHT 448
#define HDD_TRANSFER_BUFFER_SIZE (HDD_PICTURE_WIDTH * HDD_PICTURE_HEIGHT * 4)

struct HddInstallParams {
    u8 *image_data;
    u8 step;
    u8 unmodeled_05[3];
    u8 *transfer_buffer;
};

/* The installer keeps one transfer-buffer pointer in its own BSS. */
static struct HddInstallParams *HddInstallParam;
static signed char hddSpinnerTable[8] = {0x2d, 0x7f, 0x7c, 0x2f, 0, 0, 0, 0};
static char hddSpinnerFormat[8] = "%c";

/* The install percentage format: "%3d" and two font control bytes. */
static char hddPercentFormat[8] = "%3d\033\022";

/* The message of each failure screen, HDD_SCREEN_MESSAGE_FIRST to HDD_SCREEN_MESSAGE_LAST (defined below). */
static const char *hddScreenMessages[4] = {X2_TEXT_CELL(X2_TEXT_OV02_HDD_NOT_ACCESSIBLE_TEXT),
                                           X2_TEXT_CELL(X2_TEXT_OV02_HDD_NOT_FORMATTED_TEXT),
                                           X2_TEXT_CELL(X2_TEXT_OV02_HDD_NO_SPACE_TEXT), 0};
/* Font control bytes passed to the existing font-script renderer. */
extern const char x2_installScreenFontText[8];

/* The offset of picture index of the install archive: the header starts with one 32-bit
 * little-endian offset per picture. */
static int hdd_archive_offset(const u8 *archive, int index) {
    const u8 *word = archive + index * 4;

    return (int)((u32)word[0] | (u32)word[1] << 8 | (u32)word[2] << 16 | (u32)word[3] << 24);
}

/*
 * Shows the decoded picture of the transfer buffer over the whole screen, ends the frame, then
 * draws the screen font.
 *
 * The original sent an image transfer of the buffer into the draw buffer (the display buffer
 * 512 pixels wide in 32-bit pixels, 512 by 448 from the origin, in two halves), then a texture
 * flush. The port draws the picture as the image of the buffer with the state of a plain
 * transfer, at the back of the frame.
 */
void x2_HddInstallSync(void) {
    u8 *transfer_buffer;
    ZrImage *image;

    transfer_buffer = HddInstallParam->transfer_buffer;
    image = x2_picture_image(transfer_buffer, HDD_PICTURE_WIDTH, HDD_PICTURE_HEIGHT);
    if (image != 0) {
        zr_image_update(image, transfer_buffer);
        x2_picture_draw(image, 0, 0, HDD_PICTURE_WIDTH, HDD_PICTURE_HEIGHT, 0, 0);
    }
    x2_xglSleep();
    x2_xglFontPrintDirectOT(-1, x2_installScreenFontText);
}

/* Pad ports (main/pad.h PadRecord) of the main data; port 0 is the one the installer polls. */
/* Prompt strings of the install and uninstall dialogs. */
static u8 hddSpinnerCount;
extern const char x2_hddInstallImagePath[];
/* WorkEnd is the global of src/main/xgl_cd.c: the free-memory pointer
 * the installer reads its CD file into and restores when it returns. */
extern const char x2_hddInstallTraceFormat[];
extern const char x2_hddInstallErrorFormat[];

/* Installer status callback: prints the step text for `event` and draws the progress gauge for event 6. A nonzero
 * *param makes it sync and return that status. It does not wait on the pad; the wait is in
 * TitleHddInstallSubInstall. */
/* Text of the install screen, in the order the code draws it. */
const char x2_installScreenFontText[8] = "\017D\000\200\015\003";
/* JP: インストール中です。“ＰｌａｙＳｔａｔｉｏｎ２”本体の\n\n電源を切らないでください。
 * EN: Installing. Do not turn off the power of the console. */
/* JP: ×ボタン：中断
 * EN: (X) button: Abort */
/* JP: インストールはまだ完了していません。\n\n中断しますか？\n\n○ボタン：中断／×ボタン：継続
 * EN: The installation is not finished yet.\n\nAbort it?\n\n(O) button: Abort / (X) button: Continue */
const char x2_hddInstallTraceFormat[16] = "%d:%d(%08x)\n";
const char x2_hddInstallErrorFormat[24] = "Error %2d/%8x";

int x2_HddInstallCB(int command, int offset, void *param) {
    int *status = param;
    TyaGaugeArgs gauge;
    FontPrintArgument print_args[2];
    int progress_max;
    int step;

    if (*status) {
        x2_HddInstallSync();
        return *status;
    }

    x2_xglFontPrint(HDD_MESSAGE_X, HDD_MESSAGE_Y, -1, x2_text(X2_TEXT_OV02_HDD_INSTALLING_TEXT));
    switch (command) {
    case 0: x2_xglFontDebugPrintf(HDD_STATUS_X, HDD_STATUS_Y, x2_text(X2_TEXT_OV02_HDD_STEP_INSTALL_START_TEXT)); break;
    case 1:
        x2_xglFontDebugPrintf(HDD_STATUS_X, HDD_STATUS_Y, x2_text(X2_TEXT_OV02_HDD_STEP_CREATE_PARTITION_TEXT));
        break;
    case 2:
        x2_xglFontDebugPrintf(HDD_STATUS_X, HDD_STATUS_Y, x2_text(X2_TEXT_OV02_HDD_STEP_WRITE_RESOURCE_TEXT));
        break;
    case 3:
        x2_xglFontDebugPrintf(HDD_STATUS_X, HDD_STATUS_Y, x2_text(X2_TEXT_OV02_HDD_STEP_CREATE_SUB_PARTITION_TEXT),
                              offset);
        break;
    case 4:
        x2_xglFontDebugPrintf(HDD_STATUS_X, HDD_STATUS_Y, x2_text(X2_TEXT_OV02_HDD_STEP_FORMAT_PARTITION_TEXT));
        break;
    case 5:
        x2_xglFontDebugPrintf(HDD_STATUS_X, HDD_STATUS_Y, x2_text(X2_TEXT_OV02_HDD_STEP_MOUNT_PARTITION_TEXT));
        break;
    case 6:
        if (offset == 0) {
            x2_xglFontDebugPrintf(HDD_STATUS_X, HDD_STATUS_Y, x2_text(X2_TEXT_OV02_HDD_STEP_START_INSTALL_TEXT));
            break;
        }
        gauge.x = HDD_GAUGE_X;
        gauge.y = HDD_GAUGE_Y;
        gauge.vertex_attribute = -1;
        gauge.width = HDD_GAUGE_WIDTH;
        gauge.current = offset;
        gauge.filled_color[0] = 0x80;
        gauge.filled_color[2] = 0x80;
        gauge.filled_color[3] = 0x80;
        gauge.unfilled_color[0] = 0x40;
        gauge.unfilled_color[1] = 0x40;
        gauge.unfilled_color[2] = 0x40;
        gauge.unfilled_color[3] = 0x80;
        gauge.height = HDD_GAUGE_HEIGHT;
        gauge.filled_color[1] = 0xc0;
        progress_max = offset >> 16;
        gauge.maximum = progress_max;
        x2_tyaDrawGauge(&gauge);
        x2_xglFontPrint(HDD_HINT_X, HDD_HINT_Y, -1, x2_text(X2_TEXT_OV02_HDD_ABORT_HINT_TEXT));
        print_args[0].text = hddSpinnerFormat;
        print_args[1].integer = (u32)hddSpinnerTable[(hddSpinnerCount >> 3) & 3];
        x2_xglFontPrintf(HDD_COUNTER_X, HDD_COUNTER_Y, -1, print_args);
        hddSpinnerCount += 1;
        print_args[0].text = hddPercentFormat;
        print_args[1].integer = (u16)offset * 100 / progress_max;
        x2_xglFontPrintf(HDD_PERCENT_X, HDD_PERCENT_Y, -1, print_args);
        step = (int)print_args[1].integer / HDD_PROGRESS_PERCENT_PER_IMAGE;
        if (step != HddInstallParam->step && step < HDD_PROGRESS_IMAGES) {
            JpegDecodeControl jpeg;
            u8 *image_data;

            image_data = HddInstallParam->image_data;
            memset(&jpeg, 0, sizeof(jpeg));
            HddInstallParam->step = step;
            jpeg.source = image_data + hdd_archive_offset(image_data, step) + HDD_ARCHIVE_HEADER_SIZE;
            jpeg.destination = HddInstallParam->transfer_buffer;
            x2_xglJpegDecode(&jpeg);
        }
        if ((x2_PadData[0].pressed & PAD_CROSS) == 0) {
            break;
        }
        x2_seVoiceStartDefault(HDD_SE_CANCEL);
        x2_HddInstallSync();
        while (1) {
            u16 pressed;

            x2_xglFontPrint(HDD_MESSAGE_X, HDD_MESSAGE_Y, -1, x2_text(X2_TEXT_OV02_HDD_ABORT_CONFIRM_TEXT));
            pressed = x2_PadData[0].pressed;
            if ((pressed & PAD_CIRCLE) != 0) {
                x2_seVoiceStartDefault(HDD_SE_DECIDE);
                *status = 1;
                return 1;
            }
            if ((pressed & PAD_CROSS) != 0) {
                x2_seVoiceStartDefault(HDD_SE_CANCEL);
                if (x2_xglHddCheck() >= 0) {
                    x2_HddInstallSync();
                    return 0;
                }
                *status = 2;
                return 2;
            }
            x2_HddInstallSync();
        }
    case 7:
        switch (offset) {
        case 0:
            x2_xglFontDebugPrintf(HDD_STATUS_X, HDD_STATUS_Y, x2_text(X2_TEXT_OV02_HDD_CHECK_FILE_CREATE_TEXT));
            break;
        case 1:
            x2_xglFontDebugPrintf(HDD_STATUS_X, HDD_STATUS_Y, x2_text(X2_TEXT_OV02_HDD_CHECK_FILE_WRITE_TEXT));
            break;
        case 2:
            x2_xglFontDebugPrintf(HDD_STATUS_X, HDD_STATUS_Y, x2_text(X2_TEXT_OV02_HDD_CHECK_FILE_CLOSE_TEXT));
            break;
        case 3:
            x2_xglFontDebugPrintf(HDD_STATUS_X, HDD_STATUS_Y, x2_text(X2_TEXT_OV02_HDD_CHECK_FILE_UNMOUNT_TEXT));
            break;
        case 4:
            x2_xglFontDebugPrintf(HDD_STATUS_X, HDD_STATUS_Y, x2_text(X2_TEXT_OV02_HDD_CHECK_FILE_MOUNT_TEXT));
            break;
        }
        break;
    case 8: x2_xglFontDebugPrintf(HDD_STATUS_X, HDD_STATUS_Y, x2_text(X2_TEXT_OV02_HDD_INSTALL_COMPLETE_TEXT)); break;
    case HDD_INSTALL_FAIL_RESOURCE:
    case HDD_INSTALL_FAIL_PARTITION_OPEN:
    case HDD_INSTALL_FAIL_WRITE_HEADER:
    case HDD_INSTALL_FAIL_EXTEND:
    case HDD_INSTALL_FAIL_PARTITION_CLOSE:
    case HDD_INSTALL_FAIL_FORMAT:
    case HDD_INSTALL_FAIL_MOUNT:
    case HDD_INSTALL_FAIL_DATA_OPEN:
    case HDD_INSTALL_FAIL_DATA_WRITE:
    case HDD_INSTALL_FAIL_DATA_CLOSE:
    case HDD_INSTALL_FAIL_CHECK_OPEN:
    case HDD_INSTALL_FAIL_CHECK_WRITE:
    case HDD_INSTALL_FAIL_CHECK_CLOSE:
    case HDD_INSTALL_FAIL_UNMOUNT:
    case HDD_INSTALL_FAIL_REMOUNT:
        printf(x2_hddInstallTraceFormat, command, offset, offset);
        x2_xglFontDebugPrintf(HDD_STATUS_X, HDD_STATUS_Y, x2_hddInstallErrorFormat, command, offset);
        break;
    }
    x2_HddInstallSync();
    return 0;
}

/* TitleHddInstall install arm: start prompt, then the install and its completion or failure prompt. */
/* Messages and paths of the install and uninstall screens. */
/* JP: ゼノサーガのインストールを開始します。\n\nよろしいですか？\n\n○ボタン：開始／×ボタン：キャンセル
 * EN: Starting the installation of the game.\n\nIs this okay?\n\n(O) button: Start / (X) button: Cancel */
/* JP: インストールが正常に終了しました。\n\n○ボタン：タイトルに戻る
 * EN: The installation finished successfully.\n\n(O) button: Return to title */
/* JP: インストールに失敗しました。\n\nインストールを中止しますか？\n\n○ボタン：はい／×ボタン：いいえ
 * EN: The installation failed.\n\nCancel the installation?\n\n(O) button: Yes / (X) button: No */
/* JP: ゼノサーガのアンインストールを開始します。\n\nよろしいですか？\n\n○ボタン：開始／×ボタン：キャンセル
 * EN: Starting the uninstallation of the game.\n\nIs this okay?\n\n(O) button: Start / (X) button: Cancel */
/* JP: アンインストールが正常に終了しました。\n\n○ボタン：タイトルに戻る
 * EN: The uninstallation finished successfully.\n\n(O) button: Return to title */
/* JP: アンインストールに失敗しました。\n\nアンインストールを中止しますか？\n\n○ボタン：はい／×ボタン：いいえ
 * EN: The uninstallation failed.\n\nCancel the uninstallation?\n\n(O) button: Yes / (X) button: No */
const char x2_hddInstallImagePath[24] = "data\\yajima\\hddi.bin";
/* JP:
 * ハードディスクドライブに、ゼノサーガの\n\nインストールに必要な空き容量が足りません。\n\n（空き容量として１７９２ＭＢ以上必要です。）\n\n\n\n他のアプリケーションをアンインストールすると、\n\nインストールできるようになる可能性があります。
 * EN: The hard disk drive does not have enough free space\n\nto install the game.\n\n(At least 1792 MB of free space is
 * required.)\n\n\n\nUninstalling other applications\n\nmay make the installation possible. */
/* JP: ハードディスクドライブがフォーマットされて\n\nいません。
 * EN: The hard disk drive is not\n\nformatted. */
/* JP: ハードディスクドライブにアクセスできません。
 * EN: Cannot access the hard disk drive. */
/* JP: \n\n\n\nインストールを中止します。\n\n○ボタン：タイトルに戻る
 * EN: \n\n\n\nThe installation is canceled.\n\n(O) button: Return to title */

void x2_TitleHddInstallSubInstall(void) {
    int installStatus;
    int result;
    int frames;
    u16 pad;

    for (;;) {
        installStatus = 0;
        frames = HDD_INPUT_DELAY;
        for (;;) {
            x2_xglFontPrint(HDD_MESSAGE_X, HDD_MESSAGE_Y, -1, x2_text(X2_TEXT_OV02_HDD_INSTALL_START_PROMPT_TEXT));
            x2_HddInstallSync();
            if (frames > 0) {
                frames--;
                continue;
            }
            pad = x2_PadData[0].pressed;
            if (pad & PAD_CIRCLE) {
                break;
            }
            if (pad & PAD_CROSS) {
                x2_seVoiceStartDefault(HDD_SE_CANCEL);
                return;
            }
        }
        x2_seVoiceStartDefault(HDD_SE_DECIDE);
        result = x2_xglHddCheck();
        if (result == 0) {
            result = x2_xglHddInstall(x2_HddInstallCB, &installStatus);
        }
        if (result == 1) {
            x2_HddInstallSync();
            return;
        }
        if (result == 0) {
            x2_xglHddActivate(1);
            result = x2_xglHddActivate(-1);
        } else {
            result = 0;
        }
        x2_HddInstallSync();
        frames = HDD_INPUT_DELAY;
        if (result == 1) {
            for (;;) {
                x2_xglFontPrint(HDD_MESSAGE_X, HDD_MESSAGE_Y, -1, x2_text(X2_TEXT_OV02_HDD_INSTALL_DONE_TEXT));
                x2_HddInstallSync();
                if (frames > 0) {
                    frames--;
                    continue;
                }
                pad = x2_PadData[0].pressed;
                if (pad & PAD_CIRCLE) {
                    x2_seVoiceStartDefault(HDD_SE_DECIDE);
                    return;
                }
            }
        }
        for (;;) {
            x2_xglFontPrint(HDD_MESSAGE_X, HDD_MESSAGE_Y, -1, x2_text(X2_TEXT_OV02_HDD_INSTALL_FAILED_PROMPT_TEXT));
            x2_HddInstallSync();
            if (frames > 0) {
                frames--;
                continue;
            }
            pad = x2_PadData[0].pressed;
            if (pad & PAD_CIRCLE) {
                x2_seVoiceStartDefault(HDD_SE_DECIDE);
                return;
            }
            if (pad & PAD_CROSS) {
                break;
            }
        }
        x2_seVoiceStartDefault(HDD_SE_CANCEL);
        x2_HddInstallSync();
    }
}

/* TitleHddInstall uninstall arm: same prompt flow as the install arm, without the install callback. */
void x2_TitleHddInstallSubUninstall(void) {
    int result;
    int frames;
    u16 pad;

    for (;;) {
        frames = HDD_INPUT_DELAY;
        for (;;) {
            x2_xglFontPrint(HDD_MESSAGE_X, HDD_MESSAGE_Y, -1, x2_text(X2_TEXT_OV02_HDD_UNINSTALL_START_PROMPT_TEXT));
            x2_HddInstallSync();
            if (frames > 0) {
                frames--;
                continue;
            }
            pad = x2_PadData[0].pressed;
            if (pad & PAD_CIRCLE) {
                break;
            }
            if (pad & PAD_CROSS) {
                x2_seVoiceStartDefault(HDD_SE_CANCEL);
                return;
            }
        }
        x2_seVoiceStartDefault(HDD_SE_DECIDE);
        result = x2_xglHddCheck2();
        if (result == 0) {
            result = x2_xglHddUninstall();
        }
        frames = HDD_INPUT_DELAY;
        x2_HddInstallSync();
        if (result == 0) {
            for (;;) {
                x2_xglFontPrint(HDD_MESSAGE_X, HDD_MESSAGE_Y, -1, x2_text(X2_TEXT_OV02_HDD_UNINSTALL_DONE_TEXT));
                x2_HddInstallSync();
                if (frames > 0) {
                    frames--;
                    continue;
                }
                pad = x2_PadData[0].pressed;
                if (pad & PAD_CIRCLE) {
                    x2_seVoiceStartDefault(HDD_SE_DECIDE);
                    return;
                }
            }
        }
        for (;;) {
            x2_xglFontPrint(HDD_MESSAGE_X, HDD_MESSAGE_Y, -1, x2_text(X2_TEXT_OV02_HDD_UNINSTALL_FAILED_PROMPT_TEXT));
            x2_HddInstallSync();
            if (frames > 0) {
                frames--;
                continue;
            }
            pad = x2_PadData[0].pressed;
            if (pad & PAD_CIRCLE) {
                x2_seVoiceStartDefault(HDD_SE_DECIDE);
                x2_xglHddCheck();
                return;
            }
            if (pad & PAD_CROSS) {
                break;
            }
        }
        x2_seVoiceStartDefault(HDD_SE_CANCEL);
        x2_HddInstallSync();
    }
}

/* HDD install dispatcher called from Title: shows the install or uninstall arm, or the message screens. */
void x2_TitleHddInstall(int command) {
    struct HddInstallParams params;
    JpegDecodeControl request;
    u8 *saved_work_end;
    u8 *buffer;
    u8 *transfer_buffer;
    int size;

    saved_work_end = x2_WorkEnd;
    if (command == HDD_SCREEN_INSTALL) {
        if (x2_xglHddCheck()) {
            command = HDD_SCREEN_MESSAGE_FIRST;
        }
    } else if (command == HDD_SCREEN_UNINSTALL) {
        if (x2_xglHddCheck2()) {
            x2_xglHddActivate(0);
            command = HDD_SCREEN_REACTIVATE;
        }
    }

    buffer = x2_WorkEnd;
    size = x2_xglCdReadFile(x2_hddInstallImagePath, buffer, 0, CD_NOTIFY_DUMMY);
    transfer_buffer = __builtin_align_up(buffer + size, 64);
    x2_WorkEnd = transfer_buffer + HDD_TRANSFER_BUFFER_SIZE;

    params.image_data = buffer;
    params.step = 0;
    params.transfer_buffer = transfer_buffer;
    memset(&request, 0, sizeof(request));
    request.source = &buffer[HDD_ARCHIVE_HEADER_SIZE];
    request.destination = transfer_buffer;
    x2_xglJpegDecode(&request);
    HddInstallParam = &params;
    x2_HddInstallSync();
    x2_xglFontPrintDirectOT(-1, x2_installScreenFontText);

    switch (command) {
    case HDD_SCREEN_INSTALL: x2_TitleHddInstallSubInstall(); break;
    case HDD_SCREEN_UNINSTALL: x2_TitleHddInstallSubUninstall(); break;
    case HDD_SCREEN_MESSAGE_LAST:
    case HDD_SCREEN_MESSAGE_FIRST + 1:
    case HDD_SCREEN_MESSAGE_FIRST: {
        PadRecord *pad = &x2_PadData[0];
        int frames = HDD_INPUT_DELAY;

        while (1) {
            x2_xglFontPrint(HDD_MESSAGE_X, HDD_MESSAGE_Y, -1, hddScreenMessages[command - HDD_SCREEN_MESSAGE_FIRST]);
            x2_xglFontPrintDirectOT(-1, x2_text(X2_TEXT_OV02_HDD_INSTALL_ABORTED_TEXT));
            x2_HddInstallSync();
            if (frames > 0) {
                frames--;
                continue;
            }
            if ((pad->pressed & PAD_CIRCLE) != 0) {
                break;
            }
        }
        x2_seVoiceStartDefault(HDD_SE_DECIDE);
    } break;
    case HDD_SCREEN_REACTIVATE: {
        PadRecord *pad = &x2_PadData[0];
        int frames = HDD_INPUT_DELAY;

        while (1) {
            x2_xglFontPrint(HDD_MESSAGE_X, HDD_MESSAGE_Y, -1, x2_text(X2_TEXT_OV02_HDD_NOT_ACCESSIBLE_TEXT));
            x2_xglFontPrintDirectOT(-1, x2_text(X2_TEXT_OV02_HDD_UNINSTALL_ABORTED_TEXT));
            x2_HddInstallSync();
            if (frames > 0) {
                frames--;
                continue;
            }
            if ((pad->pressed & PAD_CIRCLE) != 0) {
                break;
            }
        }
        x2_seVoiceStartDefault(HDD_SE_DECIDE);
        x2_xglHddActivate(0x103);
        x2_xglHddCheck();
    } break;
    }

    x2_HddInstallSync();
    x2_picture_release(transfer_buffer);
    HddInstallParam = 0;
    x2_WorkEnd = saved_work_end;
}

/* TEXT: cells of the tables of this file that x2_text_mount fills. */
static const X2TextCell x2_text_cells[] = {
    X2_TEXT_POINTER_CELL(hddScreenMessages[0], X2_TEXT_OV02_HDD_NOT_ACCESSIBLE_TEXT),
    X2_TEXT_POINTER_CELL(hddScreenMessages[1], X2_TEXT_OV02_HDD_NOT_FORMATTED_TEXT),
    X2_TEXT_POINTER_CELL(hddScreenMessages[2], X2_TEXT_OV02_HDD_NO_SPACE_TEXT),
};
X2_TEXT_CELLS(x2_text_cells)
