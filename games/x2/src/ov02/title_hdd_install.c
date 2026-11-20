#include "common.h"
#include "shared.h"
#include "main/xgl_thread.h"
#include "main/xgl_font.h"
#include "main/xgl_camera.h"
#include "main/xgl_jpeg.h"
#include "main/tya_draw_gauge.h"

#include "main/pad.h"
#include "main/xgl_hdd.h"
#include "main/control_entry.h"
#include "ov02/title_hdd_install.h"
#include "main/xgl_packet.h"
#include "main/gr_screen.h"
#include "main/xgl_cd.h"
#include "main/se_bank_load.h"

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

/* The decoded jpeg is sent in two halves of HDD_TEXTURE_QWC quadwords. */
#define HDD_TEXTURE_QWC 0x7000
#define HDD_TEXTURE_HALF_SIZE (HDD_TEXTURE_QWC * 16)
/* sceVif1PkRef offset argument for each texture half (value of the original build). */
#define HDD_TEXTURE_VIF_OFFSET 0x51007000
/* Free-memory pointer is set this many bytes past the transfer buffer (the install's working area). */
#define HDD_WORK_AFTER_TRANSFER 0xE0000

struct HddInstallParams {
    u8 *image_data;
    u8 step;
    u8 unmodeled_05[3];
    u8 *transfer_buffer;
};

/* The installer keeps one transfer-buffer pointer in its own BSS. */
struct HddInstallParams *x2_HddInstallParam;
/* DMA/VIF tags followed by the GS register data sent by HddInstallSync. */
u64 x2_TestEnv_0_00A830A0[12] = {
    0, 0x5100000500000000, 0x1000000000000004, 0xE, 0, 0x50, 0, 0x51, 0x1C000000200, 0x52, 0, 0x53,
};
u64 x2_TransEnv_1_00A83100[4] = {0, 0x5100000100000000, 0x0800000000007000, 0};
u64 x2_FlushEnv_2_00A83120[6] = {0x0000000000000000ULL, 0x5100000200000000ULL, 0x1000000000008001ULL,
                              0x000000000000000eULL, 0x0000000000000000ULL, 0x000000000000003fULL};
signed char x2_hddSpinnerTable[8] = {0x2d, 0x7f, 0x7c, 0x2f, 0, 0, 0, 0};
char x2_hddSpinnerFormat[8] = "%c";

/* The install percentage format: "%3d" and two font control bytes. */
static char hddPercentFormat[8] = "%3d\033\022";

/* The message of each failure screen, HDD_SCREEN_MESSAGE_FIRST to HDD_SCREEN_MESSAGE_LAST (defined below). */
extern const char x2_hddNotAccessibleText[];
extern const char x2_hddNotFormattedText[];
extern const char x2_hddNoSpaceText[];
static const char *hddScreenMessages[4] = {x2_hddNotAccessibleText, x2_hddNotFormattedText, x2_hddNoSpaceText, 0};
/* Font control bytes passed to the existing font-script renderer. */
extern const char x2_installScreenFontText[8];

void x2_HddInstallSync(void) {
    XglPacket *packet;
    u8 *transfer_buffer;

    packet = x2_xglPacketGetCurrent();
    transfer_buffer = x2_HddInstallParam->transfer_buffer;
    x2_TestEnv_0_00A830A0[4] = ((u64)x2_sRender.display_buffer_base << 37) | ((u64)0x8000 << 36);
    sceVif1PkCnt(packet, 0);
    sceVif1PkAddDataN(packet, x2_TestEnv_0_00A830A0, 0x18);
    sceVif1PkRef(packet, x2_TransEnv_1_00A83100, 2, 0, 0, 0);
    sceVif1PkRef(packet, transfer_buffer, HDD_TEXTURE_QWC, 0, HDD_TEXTURE_VIF_OFFSET, 0);
    sceVif1PkRef(packet, x2_TransEnv_1_00A83100, 2, 0, 0, 0);
    sceVif1PkRef(packet, transfer_buffer + HDD_TEXTURE_HALF_SIZE, HDD_TEXTURE_QWC, 0, HDD_TEXTURE_VIF_OFFSET, 0);
    sceVif1PkRef(packet, x2_FlushEnv_2_00A83120, 3, 0, 0, 0);
    x2_xglSleep();
    x2_xglFontPrintDirectOT(-1, x2_installScreenFontText);
}

/* Pad ports (main/pad.h PadRecord) of the main data; port 0 is the one the installer polls. */
/* Prompt strings of the install and uninstall dialogs (splat D_ names). */
extern const char x2_hddInstallStartPromptText[];
extern const char x2_hddInstallDoneText[];
extern const char x2_hddInstallFailedPromptText[];
extern const char x2_hddUninstallStartPromptText[];
extern const char x2_hddUninstallDoneText[];
extern const char x2_hddUninstallFailedPromptText[];
static u8 hddSpinnerCount;
extern const char x2_hddInstallImagePath[];
extern const char x2_hddInstallAbortedText[];
extern const char x2_hddUninstallAbortedText[];
/* WorkEnd is the global of src/main/xgl_cd.c: the free-memory pointer
 * the installer reads its CD file into and restores when it returns. */
extern const char x2_hddInstallingText[];
extern const char x2_hddAbortHintText[];
extern const char x2_hddAbortConfirmText[];
extern const char x2_hddInstallTraceFormat[];
extern const char x2_hddInstallErrorFormat[];
extern const char x2_hddStepInstallStartText[];
extern const char x2_hddStepCreatePartitionText[];
extern const char x2_hddStepWriteResourceText[];
extern const char x2_hddStepCreateSubPartitionText[];
extern const char x2_hddStepFormatPartitionText[];
extern const char x2_hddStepMountPartitionText[];
extern const char x2_hddStepStartInstallText[];
extern const char x2_hddCheckFileCreateText[];
extern const char x2_hddCheckFileWriteText[];
extern const char x2_hddCheckFileCloseText[];
extern const char x2_hddCheckFileUnmountText[];
extern const char x2_hddCheckFileMountText[];
extern const char x2_hddInstallCompleteText[];
long long __udivdi3(long long percent, int count);

/* Installer status callback: prints the step text for `event` and draws the progress gauge for event 6. A nonzero
 * *param makes it sync and return that status. It does not wait on the pad; the wait is in
 * TitleHddInstallSubInstall. */
/* Text of the install screen, in the order the code draws it. */
const char x2_installScreenFontText[8] = "\017D\000\200\015\003";
/* JP: インストール中です。“ＰｌａｙＳｔａｔｉｏｎ２”本体の\n\n電源を切らないでください。
 * EN: Installing. Do not turn off the power of the "PlayStation 2"\n\nconsole. */
const char x2_hddInstallingText[96] =
    "\031\001\245\244\245\363\245\271\245\310\241\274\245\353\303\346\244\307\244\271\241\243\241\310\243\320\243\354"
    "\243\341\243\371\243\323\243\364\243\341\243\364\243\351\243\357\243\356\010\210\000\010\243\262\241\311\313\334"
    "\302\316\244\316\n\n\305\305\270\273\244\362\300\332\244\351\244\312\244\244\244\307\244\257\244\300\244\265\244"
    "\244\241\243";
const char x2_hddStepInstallStartText[16] = "Install Start";
const char x2_hddStepCreatePartitionText[24] = "Create Partition";
const char x2_hddStepWriteResourceText[16] = "Write Resource";
const char x2_hddStepCreateSubPartitionText[32] = "Create Sub Partition %1d";
const char x2_hddStepFormatPartitionText[24] = "Format Partition";
const char x2_hddStepMountPartitionText[16] = "Mount Partition";
const char x2_hddStepStartInstallText[16] = "Start Install";
/* JP: ×ボタン：中断
 * EN: (X) button: Abort */
const char x2_hddAbortHintText[32] =
    "\031\000\014  \200\241\337\014\200\200\200\245\334\245\277\245\363\241\247\303\346\303\307";
/* JP: インストールはまだ完了していません。\n\n中断しますか？\n\n○ボタン：中断／×ボタン：継続
 * EN: The installation is not finished yet.\n\nAbort it?\n\n(O) button: Abort / (X) button: Continue */
const char x2_hddAbortConfirmText[104] =
    "\245\244\245\363\245\271\245\310\241\274\245\353\244\317\244\336\244\300\264\260\316\273\244\267\244\306\244\244"
    "\244\336\244\273\244\363\241\243\n\n\303\346\303\307\244\267\244\336\244\271\244\253\241\251\n\n\014\200  "
    "\241\373\014\200\200\200\245\334\245\277\245\363\241\247\303\346\303\307\241\277\014  "
    "\200\241\337\014\200\200\200\245\334\245\277\245\363\241\247\267\321\302\263";
const char x2_hddCheckFileCreateText[24] = "CheckFile Create";
const char x2_hddCheckFileWriteText[16] = "CheckFile Write";
const char x2_hddCheckFileCloseText[16] = "CheckFile Close";
const char x2_hddCheckFileUnmountText[24] = "CheckFile Unmount";
const char x2_hddCheckFileMountText[16] = "CheckFile Mount";
const char x2_hddInstallCompleteText[24] = "Install Complete";
const char x2_hddInstallTraceFormat[16] = "%d:%d(%08x)\n";
const char x2_hddInstallErrorFormat[24] = "Error %2d/%8x";

int x2_HddInstallCB(int command, int offset, void *param) {
    int *status = param;
    TyaGaugeArgs gauge;
    u64 print_args[2];
    int progress_max;
    int step;

    if (*status) {
        x2_HddInstallSync();
        return *status;
    }

    x2_xglFontPrint(HDD_MESSAGE_X, HDD_MESSAGE_Y, -1, x2_hddInstallingText);
    switch (command) {
    case 0: x2_xglFontDebugPrintf(HDD_STATUS_X, HDD_STATUS_Y, x2_hddStepInstallStartText); break;
    case 1: x2_xglFontDebugPrintf(HDD_STATUS_X, HDD_STATUS_Y, x2_hddStepCreatePartitionText); break;
    case 2: x2_xglFontDebugPrintf(HDD_STATUS_X, HDD_STATUS_Y, x2_hddStepWriteResourceText); break;
    case 3: x2_xglFontDebugPrintf(HDD_STATUS_X, HDD_STATUS_Y, x2_hddStepCreateSubPartitionText, offset); break;
    case 4: x2_xglFontDebugPrintf(HDD_STATUS_X, HDD_STATUS_Y, x2_hddStepFormatPartitionText); break;
    case 5: x2_xglFontDebugPrintf(HDD_STATUS_X, HDD_STATUS_Y, x2_hddStepMountPartitionText); break;
    case 6:
        if (offset == 0) {
            x2_xglFontDebugPrintf(HDD_STATUS_X, HDD_STATUS_Y, x2_hddStepStartInstallText);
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
        x2_xglFontPrint(HDD_HINT_X, HDD_HINT_Y, -1, x2_hddAbortHintText);
        print_args[0] = (u32)x2_hddSpinnerFormat;
        print_args[1] = (u32)x2_hddSpinnerTable[(hddSpinnerCount >> 3) & 3];
        x2_xglFontPrintf(HDD_COUNTER_X, HDD_COUNTER_Y, -1, print_args);
        hddSpinnerCount += 1;
        print_args[0] = (u32)hddPercentFormat;
        print_args[1] = (u16)offset * 100 / progress_max;
        x2_xglFontPrintf(HDD_PERCENT_X, HDD_PERCENT_Y, -1, print_args);
        step = __udivdi3(print_args[1], HDD_PROGRESS_PERCENT_PER_IMAGE);
        if (step != x2_HddInstallParam->step && step < HDD_PROGRESS_IMAGES) {
            JpegDecodeControl jpeg;
            u8 *image_data;

            image_data = x2_HddInstallParam->image_data;
            memset(&jpeg, 0, sizeof(jpeg));
            x2_HddInstallParam->step = step;
            jpeg.source = image_data + ((u32 *)image_data)[step] + HDD_ARCHIVE_HEADER_SIZE;
            jpeg.destination = x2_HddInstallParam->transfer_buffer;
            x2_xglJpegDecode(&jpeg);
        }
        if ((x2_PadData[0].pressed & PAD_CROSS) == 0) {
            break;
        }
        x2_seVoiceStartDefault(HDD_SE_CANCEL);
        x2_HddInstallSync();
        while (1) {
            u16 pressed;

            x2_xglFontPrint(HDD_MESSAGE_X, HDD_MESSAGE_Y, -1, x2_hddAbortConfirmText);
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
        case 0: x2_xglFontDebugPrintf(HDD_STATUS_X, HDD_STATUS_Y, x2_hddCheckFileCreateText); break;
        case 1: x2_xglFontDebugPrintf(HDD_STATUS_X, HDD_STATUS_Y, x2_hddCheckFileWriteText); break;
        case 2: x2_xglFontDebugPrintf(HDD_STATUS_X, HDD_STATUS_Y, x2_hddCheckFileCloseText); break;
        case 3: x2_xglFontDebugPrintf(HDD_STATUS_X, HDD_STATUS_Y, x2_hddCheckFileUnmountText); break;
        case 4: x2_xglFontDebugPrintf(HDD_STATUS_X, HDD_STATUS_Y, x2_hddCheckFileMountText); break;
        }
        break;
    case 8: x2_xglFontDebugPrintf(HDD_STATUS_X, HDD_STATUS_Y, x2_hddInstallCompleteText); break;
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
 * EN: Starting the Xenosaga installation.\n\nIs this okay?\n\n(O) button: Start / (X) button: Cancel */
const char x2_hddInstallStartPromptText[112] =
    "\245\274\245\316\245\265\241\274\245\254\244\316\245\244\245\363\245\271\245\310\241\274\245\353\244\362\263\253"
    "\273\317\244\267\244\336\244\271\241\243\n\n\244\350\244\355\244\267\244\244\244\307\244\271\244\253\241\251\n\n"
    "\014\200  \241\373\014\200\200\200\245\334\245\277\245\363\241\247\263\253\273\317\241\277\014  "
    "\200\241\337\014\200\200\200\245\334\245\277\245\363\241\247\245\255\245\343\245\363\245\273\245\353";
/* JP: インストールが正常に終了しました。\n\n○ボタン：タイトルに戻る
 * EN: The installation finished successfully.\n\n(O) button: Return to title */
const char x2_hddInstallDoneText[72] =
    "\245\244\245\363\245\271\245\310\241\274\245\353\244\254\300\265\276\357\244\313\275\252\316\273\244\267\244\336"
    "\244\267\244\277\241\243\n\n\014\200  "
    "\241\373\014\200\200\200\245\334\245\277\245\363\241\247\245\277\245\244\245\310\245\353\244\313\314\341\244\353";
/* JP: インストールに失敗しました。\n\nインストールを中止しますか？\n\n○ボタン：はい／×ボタン：いいえ
 * EN: The installation failed.\n\nCancel the installation?\n\n(O) button: Yes / (X) button: No */
const char x2_hddInstallFailedPromptText[112] =
    "\245\244\245\363\245\271\245\310\241\274\245\353\244\313\274\272\307\324\244\267\244\336\244\267\244\277\241\243\n"
    "\n\245\244\245\363\245\271\245\310\241\274\245\353\244\362\303\346\273\337\244\267\244\336\244\271\244\253\241\251"
    "\n\n\014\200  \241\373\014\200\200\200\245\334\245\277\245\363\241\247\244\317\244\244\241\277\014  "
    "\200\241\337\014\200\200\200\245\334\245\277\245\363\241\247\244\244\244\244\244\250";
/* JP: ゼノサーガのアンインストールを開始します。\n\nよろしいですか？\n\n○ボタン：開始／×ボタン：キャンセル
 * EN: Starting the Xenosaga uninstallation.\n\nIs this okay?\n\n(O) button: Start / (X) button: Cancel */
const char x2_hddUninstallStartPromptText[120] =
    "\245\274\245\316\245\265\241\274\245\254\244\316\245\242\245\363\245\244\245\363\245\271\245\310\241\274\245\353"
    "\244\362\263\253\273\317\244\267\244\336\244\271\241\243\n\n\244\350\244\355\244\267\244\244\244\307\244\271\244"
    "\253\241\251\n\n\014\200  \241\373\014\200\200\200\245\334\245\277\245\363\241\247\263\253\273\317\241\277\014  "
    "\200\241\337\014\200\200\200\245\334\245\277\245\363\241\247\245\255\245\343\245\363\245\273\245\353";
/* JP: アンインストールが正常に終了しました。\n\n○ボタン：タイトルに戻る
 * EN: The uninstallation finished successfully.\n\n(O) button: Return to title */
const char x2_hddUninstallDoneText[80] =
    "\245\242\245\363\245\244\245\363\245\271\245\310\241\274\245\353\244\254\300\265\276\357\244\313\275\252\316\273"
    "\244\267\244\336\244\267\244\277\241\243\n\n\014\200  "
    "\241\373\014\200\200\200\245\334\245\277\245\363\241\247\245\277\245\244\245\310\245\353\244\313\314\341\244\353";
/* JP: アンインストールに失敗しました。\n\nアンインストールを中止しますか？\n\n○ボタン：はい／×ボタン：いいえ
 * EN: The uninstallation failed.\n\nCancel the uninstallation?\n\n(O) button: Yes / (X) button: No */
const char x2_hddUninstallFailedPromptText[120] =
    "\245\242\245\363\245\244\245\363\245\271\245\310\241\274\245\353\244\313\274\272\307\324\244\267\244\336\244\267"
    "\244\277\241\243\n\n\245\242\245\363\245\244\245\363\245\271\245\310\241\274\245\353\244\362\303\346\273\337\244"
    "\267\244\336\244\271\244\253\241\251\n\n\014\200  "
    "\241\373\014\200\200\200\245\334\245\277\245\363\241\247\244\317\244\244\241\277\014  "
    "\200\241\337\014\200\200\200\245\334\245\277\245\363\241\247\244\244\244\244\244\250";
const char x2_hddInstallImagePath[24] = "data\\yajima\\hddi.bin";
/* JP:
 * ハードディスクドライブに、ゼノサーガの\n\nインストールに必要な空き容量が足りません。\n\n（空き容量として１７９２ＭＢ以上必要です。）\n\n\n\n他のアプリケーションをアンインストールすると、\n\nインストールできるようになる可能性があります。
 * EN: The hard disk drive does not have enough free space\n\nto install Xenosaga.\n\n(At least 1792 MB of free space is
 * required.)\n\n\n\nUninstalling other applications\n\nmay make the installation possible. */
const char x2_hddNoSpaceText[240] =
    "\245\317\241\274\245\311\245\307\245\243\245\271\245\257\245\311\245\351\245\244\245\326\244\313\241\242\245\274"
    "\245\316\245\265\241\274\245\254\244\316\n\n\245\244\245\363\245\271\245\310\241\274\245\353\244\313\311\254\315"
    "\327\244\312\266\365\244\255\315\306\316\314\244\254\302\255\244\352\244\336\244\273\244\363\241\243\n\n\010\210"
    "\377\370\241\312\266\365\244\255\315\306\316\314\244\310\244\267\244\306\031\001\243\261\243\267\243\271\243\262"
    "\243\315\243\302\031\000\260\312\276\345\311\254\315\327\244\307\244\271\241\243\010\210\377\370\241\313\n\n\n\n"
    "\302\276\244\316\245\242\245\327\245\352\245\261\241\274\245\267\245\347\245\363\244\362\245\242\245\363\245\244"
    "\245\363\245\271\245\310\241\274\245\353\244\271\244\353\244\310\241\242\n\n\245\244\245\363\245\271\245\310\241"
    "\274\245\353\244\307\244\255\244\353\244\350\244\246\244\313\244\312\244\353\262\304\307\275\300\255\244\254\244"
    "\242\244\352\244\336\244\271\241\243";
/* JP: ハードディスクドライブがフォーマットされて\n\nいません。
 * EN: The hard disk drive is not\n\nformatted. */
const char x2_hddNotFormattedText[56] =
    "\245\317\241\274\245\311\245\307\245\243\245\271\245\257\245\311\245\351\245\244\245\326\244\254\245\325\245\251"
    "\241\274\245\336\245\303\245\310\244\265\244\354\244\306\n\n\244\244\244\336\244\273\244\363\241\243";
/* JP: ハードディスクドライブにアクセスできません。
 * EN: Cannot access the hard disk drive. */
const char x2_hddNotAccessibleText[48] =
    "\245\317\241\274\245\311\245\307\245\243\245\271\245\257\245\311\245\351\245\244\245\326\244\313\245\242\245\257"
    "\245\273\245\271\244\307\244\255\244\336\244\273\244\363\241\243";
/* JP: \n\n\n\nインストールを中止します。\n\n○ボタン：タイトルに戻る
 * EN: \n\n\n\nThe installation is canceled.\n\n(O) button: Return to title */
const char x2_hddInstallAbortedText[72] =
    "\n\n\n\n\245\244\245\363\245\271\245\310\241\274\245\353\244\362\303\346\273\337\244\267\244\336\244\271\241\243\n"
    "\n\014\200  "
    "\241\373\014\200\200\200\245\334\245\277\245\363\241\247\245\277\245\244\245\310\245\353\244\313\314\341\244\353";
/* JP: \n\n\n\nアンインストールを中止します。\n\n○ボタン：タイトルに戻る
 * EN: \n\n\n\nThe uninstallation is canceled.\n\n(O) button: Return to title */
const char x2_hddUninstallAbortedText[72] =
    "\n\n\n\n\245\242\245\363\245\244\245\363\245\271\245\310\241\274\245\353\244\362\303\346\273\337\244\267\244\336"
    "\244\271\241\243\n\n\014\200  "
    "\241\373\014\200\200\200\245\334\245\277\245\363\241\247\245\277\245\244\245\310\245\353\244\313\314\341\244\353";

void x2_TitleHddInstallSubInstall(void) {
    int installStatus;
    int result;
    int frames;
    u16 pad;

    for (;;) {
        installStatus = 0;
        frames = HDD_INPUT_DELAY;
        for (;;) {
            x2_xglFontPrint(HDD_MESSAGE_X, HDD_MESSAGE_Y, -1, x2_hddInstallStartPromptText);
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
                x2_xglFontPrint(HDD_MESSAGE_X, HDD_MESSAGE_Y, -1, x2_hddInstallDoneText);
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
            x2_xglFontPrint(HDD_MESSAGE_X, HDD_MESSAGE_Y, -1, x2_hddInstallFailedPromptText);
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
            x2_xglFontPrint(HDD_MESSAGE_X, HDD_MESSAGE_Y, -1, x2_hddUninstallStartPromptText);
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
                x2_xglFontPrint(HDD_MESSAGE_X, HDD_MESSAGE_Y, -1, x2_hddUninstallDoneText);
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
            x2_xglFontPrint(HDD_MESSAGE_X, HDD_MESSAGE_Y, -1, x2_hddUninstallFailedPromptText);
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
    transfer_buffer = (u8 *)(((u32)buffer + size + 0x3f) & ~0x3f);
    x2_WorkEnd = &transfer_buffer[HDD_WORK_AFTER_TRANSFER];

    params.image_data = buffer;
    params.step = 0;
    params.transfer_buffer = transfer_buffer;
    memset(&request, 0, sizeof(request));
    request.source = &buffer[HDD_ARCHIVE_HEADER_SIZE];
    request.destination = transfer_buffer;
    x2_xglJpegDecode(&request);
    x2_HddInstallParam = &params;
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
            x2_xglFontPrintDirectOT(-1, x2_hddInstallAbortedText);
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
            x2_xglFontPrint(HDD_MESSAGE_X, HDD_MESSAGE_Y, -1, x2_hddNotAccessibleText);
            x2_xglFontPrintDirectOT(-1, x2_hddUninstallAbortedText);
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
    x2_WorkEnd = saved_work_end;
}
