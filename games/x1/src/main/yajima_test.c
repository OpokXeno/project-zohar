/*
 * YajimaTest: the developers' test menu of fonts, UML pages, the hard disk, the memory card,
 * the keyword database, the movie player and the XTX decoder. The original reached it from
 * the title through the table of test programs (x1_boot.h, test=YajimaTest).
 *
 * The port keeps every screen. Differences from the original:
 * - The tests used the free console memory from 0x01000000 to the end of the 32 MB as
 *   scratch. That is one session block of game memory of the same size here
 *   (yajima_work), with the original's offsets inside it.
 * - The hard disk test talked to the console's hard disk device. The port's hard disk layer
 *   is that of a console without a connected disk (main/xgl_hdd.c), so the device answers
 *   as such a console answered: the status query reports "not connected" and the test
 *   returns at once with the original's message. The device operations behind its menu
 *   (format, partitions, mount, folders, zone queries) have no counterpart: each reports
 *   that through the log and returns the console's "no such device" error.
 * - The XTX decoder read files from the developer's PC (host0:), uploaded them to the
 *   console's texture memory and read the memory back to write BMP files there. Neither the
 *   PC file system nor a readback of texture memory has a counterpart (the converter decodes
 *   texture sets offline). The screen, its argument check and its messages are kept, and the
 *   decoding of a named file reports that it has no counterpart.
 * - FontTestSub wrote its kanji table to the developer's PC (host0:nisui.txt). Its input
 *   files are not on the retail disc, so the original did nothing there, and neither does
 *   the port. Were they present, the table is written to the log instead.
 * - Primitives that the original sent as hand-built GS packets (the test lines of the third
 *   font page, the rectangle of UmlDispTestSub and the font sheet of testfunc) are drawn with
 *   the 2D interface through the model library's direct draws, field by field as the comments
 *   decode them.
 */
#include "common.h"
#include "shared.h"
#include "yajima_test.h"
#include "main/xgl_menu.h"
#include "main/control_entry.h"
#include "main/end_print.h"
#include "main/game_movie.h"
#include "main/game_snap_shot.h"
#include "main/nml_model_set.h"
#include "main/save_block.h"
#include "main/tya.h"
#include "main/tya_display_setting.h"
#include "tya_draw_gauge.h"
#include "main/tya_draw_gauge.h"
#include "window_tex_load.h"
#include "main/tya_elevator_task.h"
#include "main/xgl_2.h"
#include "main/xgl_cd.h"
#include "main/xgl_flags.h"
#include "main/xgl_font.h"
#include "main/xgl_hdd.h"
#include "main/xgl_mc.h"
#include "main/xgl_pad.h"
#include "main/xgl_render.h"
#include "main/xgl_thread.h"
#include "ov02/tya_uml.h"
#include "xgl_mc.h"
#include "x1_field_screens.h"
#include "x1_font.h"
#include "x1_nml.h"
#include "zohar/zlog.h"
#include "zohar/zmem.h"
#include "zohar/zr.h"

#include <stdio.h>
#include <string.h>

#define hdd_mkdir_status_format fileLineFormat

/* The pad records: pad 1 drives the tests, the third font page reads the repeat of pad 2. */
extern XglPadRecord x1_PadData[2];
#define PAD1 (x1_PadData[0])
#define PAD2 (x1_PadData[1])

/* Stick dead zone the test menu sets on pad 1. */
#define YAJIMA_PAD_DEAD_ZONE 0x40

/* Colours handed to xglRenderClearColor and the font printer. */
#define CLEAR_COLOR_BLACK 0x80000000
#define CLEAR_COLOR_MENU 0x80004000
#define FONT_COLOR_WHITE 0xFFFFFF

/* The free console memory the tests used as scratch, from 0x01000000 to the end of the
 * 32 MB, and the places of the buffers inside it. */
#define DEBUG_BUFFER_SIZE 0x1000000
#define DEBUG_FONT_TEXT_OFFSET 0x100
#define DEBUG_UML_WINDOW_TEX_1_OFFSET 0x100000
#define DEBUG_UML_WINDOW_TEX_2_OFFSET 0x200000
#define MC_CARDDATA_OFFSET 0x2000
#define OVERLAY_OV02 2

/* The error code of the console's file functions for a device that does not exist. */
#define HDD_ERROR_NO_DEVICE (-19)

/* Device control commands for the hdd0 and pfs devices. */
#define HDIOC_DEV9OFF 0x4806
#define HDIOC_STATUS 0x4807
#define PDIOC_ZONESZ 0x5001
#define PDIOC_ZONEFREE 0x5002
#define PDIOC_CLOSEALL 0x5003
/* Control command of a partition: add a sub-partition of the size string. */
#define HIOCADDSUB 0x6801
/* The answer of HDIOC_STATUS on a console without a connected hard disk. */
#define HDD_STATUS_NOT_CONNECTED 3
/* Zone size the format gives the pfs "__common" partition. */
#define PFS_ZONE_SIZE 0x2000
/* Zones left unwritten by the dummy fill. */
#define HDD_DUMMY_RESERVED_ZONES 3
#define HDD_TEST_SAVE_FOLDER_COUNT 1024
#define HDD_TEST_DUMMY_FOLDER_COUNT 256
/* The 1024-folder test prints every 32nd mkdir. */
#define HDD_TEST_PRINT_INTERVAL_MASK 31

/* Memory-card test: xglMcRequest operations. */
#define MC_REQ_FREE_SPACE 1
#define MC_REQ_EXIST 2
#define MC_REQ_LOAD 4
#define MC_REQ_SAVE 6
#define MC_REQ_CREATE 8
#define MC_REQ_FORMAT 9
#define MC_REQ_UNFORMAT 10

/* xglMcMain per-port status halfwords. */
#define MC_PORT_READY 1
#define MC_PORT_BUSY 0xFF

/* Ports 0 and 1 are the memory-card slots; the HDD is listed as port 2. */
#define MC_PORT_HDD 2
#define MC_PORT_COUNT 3
#define MC_SAVE_FILE_COUNT 100
/* Load/Save/Format/Unformat and, for the HDD, Load/Save. */
#define MC_MENU_ITEM_COUNT 4
#define MC_HDD_MENU_ITEM_COUNT 2
#define SAVE_DATA_SIZE MC_SAVE_DATA_SIZE
/* Size of the memory card icon record. */
#define MC_ICON_SYS_SIZE 964
#define MC_EASY_SAVE_DUMMY_SIZE 0x77D800
#define MC_CREATE_PROGRESS_STEPS 14
#define SAVE_FLAGS_COUNT 128

/* MemcardTest state machine: the high nibble selects the screen family. */
enum MemcardTestState {
    MCTEST_STATE_INIT = 0x00,
    MCTEST_STATE_SELECT_PORT = 0x01,
    MCTEST_STATE_MENU_INIT = 0x10,
    MCTEST_STATE_MENU = 0x11,
    MCTEST_STATE_LOAD_LIST = 0x20,
    MCTEST_STATE_LOAD_CHECKING = 0x21,
    MCTEST_STATE_LOAD_NO_FILE = 0x22,
    MCTEST_STATE_LOAD_SELECT = 0x23,
    MCTEST_STATE_LOAD_READING = 0x24,
    MCTEST_STATE_SAVE_QUERY_FREE = 0x30,
    MCTEST_STATE_SAVE_CHECKING_FREE = 0x31,
    MCTEST_STATE_SAVE_SELECT_FILE = 0x32,
    MCTEST_STATE_SAVE_CREATE_CONFIRM = 0x33,
    MCTEST_STATE_SAVE_CREATING = 0x34,
    MCTEST_STATE_SAVE_CHECKING_FILE = 0x35,
    MCTEST_STATE_SAVE_OVERWRITE_CONFIRM = 0x36,
    MCTEST_STATE_SAVE_START = 0x37,
    MCTEST_STATE_SAVE_WRITING = 0x38,
    MCTEST_STATE_FORMAT_INIT = 0x40,
    MCTEST_STATE_FORMAT_CONFIRM = 0x41,
    MCTEST_STATE_FORMATTING = 0x42,
    MCTEST_STATE_FORMAT_DONE = 0x43,
    MCTEST_STATE_UNFORMAT_INIT = 0x50,
    MCTEST_STATE_UNFORMAT_CONFIRM = 0x51,
    MCTEST_STATE_UNFORMATTING = 0x52,
    MCTEST_STATE_UNFORMAT_DONE = 0x53,
    MCTEST_STATE_HDD_MENU_INIT = 0x60,
    MCTEST_STATE_HDD_MENU = 0x61,
    MCTEST_STATE_HDD_LOAD_LIST = 0x70,
    MCTEST_STATE_HDD_LOAD_NO_FILE = 0x71,
    MCTEST_STATE_HDD_LOAD_SELECT = 0x72,
    MCTEST_STATE_HDD_SAVE_INIT = 0x80,
    MCTEST_STATE_HDD_SAVE_SELECT_FILE = 0x81,
    MCTEST_STATE_HDD_SAVE_CREATE_CONFIRM = 0x82,
    MCTEST_STATE_HDD_SAVE_OVERWRITE_CONFIRM = 0x83,
    MCTEST_STATE_HDD_SAVE_WRITE = 0x84
};

/* Top-level test menu: row i dispatches func_51[i - 1]. */
enum YajimaMenuAction {
    YAJIMA_MENU_FONT = 1,
    YAJIMA_MENU_UMLDISP,
    YAJIMA_MENU_HDD,
    YAJIMA_MENU_MEMCARD,
    YAJIMA_MENU_DATABASE,
    YAJIMA_MENU_MOVIE,
    YAJIMA_MENU_XTXDECODE,
    YAJIMA_MENU_COUNT = 7
};

/* Movie player list length (name_43). */
#define MOVIE_NAME_COUNT 103

/* umn_flags bit that suppresses the UMN text shake effect (ov02 tya_uml.c reads it). */
#define UMN_FLAG_SHAKE_OFF 0x10
#define UML_FILE_COUNT 10000
#define UML_FILE_FAST_STEP 100
#define UML_SCROLL_STEP 8

/* JP: エンセフェロン
 * EN: Encephalon */
#define MC_MAP_NAME_ENCEPHALON "\xA5\xA8\xA5\xF3\xA5\xBB\xA5\xD5\xA5\xA7\xA5\xED\xA5\xF3"

/* JP: シミュレーター内
 * EN: Inside the simulator */
#define MC_MAP_NAME_SIMULATOR "\xA5\xB7\xA5\xDF\xA5\xE5\xA5\xEC\xA1\xBC\xA5\xBF\xA1\xBC\xC6\xE2"

/* JP: メモカテスト
 * EN: Memory card test */
#define MC_TEXT_TITLE "\x0B\xA5\xE1\xA5\xE2\xA5\xAB\xA5\xC6\xA5\xB9\xA5\xC8"

/* JP: ポート選択
 * EN: Select port */
#define MC_TEXT_SELECT_PORT "\xA5\xDD\xA1\xBC\xA5\xC8\xC1\xAA\xC2\xF2"

/* JP: フォーマット
 * EN: Format */
#define MC_TEXT_FORMAT "\xA5\xD5\xA5\xA9\xA1\xBC\xA5\xDE\xA5\xC3\xA5\xC8"

/* JP: アンフォーマット
 * EN: Unformat */
#define MC_TEXT_UNFORMAT "\xA5\xA2\xA5\xF3\xA5\xD5\xA5\xA9\xA1\xBC\xA5\xDE\xA5\xC3\xA5\xC8"
/* JP: ロード　ファイル確認中
 * EN: Load: Checking file */
#define MC_TEXT_LOAD_CHECKING                                                                                          \
    "\xA5\xED\xA1\xBC\xA5\xC9\xA1\xA1\xA5\xD5\xA5\xA1\xA5\xA4\xA5\xEB"                                                 \
    "\xB3\xCE\xC7\xA7\xC3\xE6"

/* JP: ロード　ファイルがありません\n\nＯ：戻る
 * EN: Load: No file found\n\nO: Return */
#define MC_TEXT_LOAD_NO_FILE                                                                                           \
    "\xA5\xED\xA1\xBC\xA5\xC9\xA1\xA1\xA5\xD5\xA5\xA1\xA5\xA4\xA5\xEB"                                                 \
    "\xA4\xAC\xA4\xA2\xA4\xEA\xA4\xDE\xA4\xBB\xA4\xF3\n\n\xA3\xCF\xA1"                                                 \
    "\xA7\xCC\xE1\xA4\xEB"

/* JP: ファイル番号 %2d/99
 * EN: File number %2d/99 */
#define MC_TEXT_FILE_OF_99 "\xA5\xD5\xA5\xA1\xA5\xA4\xA5\xEB\xC8\xD6\xB9\xE6 %2d/99"

/* JP: ファイルなし
 * EN: No file */
#define MC_TEXT_FILE_ABSENT "\xA5\xD5\xA5\xA1\xA5\xA4\xA5\xEB\xA4\xCA\xA4\xB7"

/* JP: ファイルあり
 * EN: File exists */
#define MC_TEXT_FILE_PRESENT "\xA5\xD5\xA5\xA1\xA5\xA4\xA5\xEB\xA4\xA2\xA4\xEA"

/* JP: ロード　ファイル%d読み込み中
 * EN: Load: Reading file %d */
#define MC_TEXT_LOAD_READING                                                                                           \
    "\xA5\xED\xA1\xBC\xA5\xC9\xA1\xA1\xA5\xD5\xA5\xA1\xA5\xA4\xA5\xEB"                                                 \
    "%d\xC6\xC9\xA4\xDF\xB9\xFE\xA4\xDF\xC3\xE6"

/* JP: セーブ　空き容量：確認中
 * EN: Save: Checking free space */
#define MC_TEXT_SAVE_CHECKING_FREE                                                                                     \
    "\xA5\xBB\xA1\xBC\xA5\xD6\xA1\xA1\xB6\xF5\xA4\xAD\xCD\xC6\xCE\xCC"                                                 \
    "\xA1\xA7\xB3\xCE\xC7\xA7\xC3\xE6"

/* JP: セーブ　空き容量：%5dKbyte
 * EN: Save: Free space: %5dKbyte */
#define MC_TEXT_SAVE_FREE                                                                                              \
    "\xA5\xBB\xA1\xBC\xA5\xD6\xA1\xA1\xB6\xF5\xA4\xAD\xCD\xC6\xCE\xCC"                                                 \
    "\xA1\xA7%5dKbyte"

/* JP: ファイル番号 %2d
 * EN: File number %2d */
#define MC_TEXT_FILE_NUMBER "\xA5\xD5\xA5\xA1\xA5\xA4\xA5\xEB\xC8\xD6\xB9\xE6 %2d"

/* JP: 新規作成します\n\nＯ：はい　　Ｘ：いいえ
 * EN: Create a new file\n\nO: Yes    X: No */
#define MC_TEXT_CREATE_CONFIRM                                                                                         \
    "\xBF\xB7\xB5\xAC\xBA\xEE\xC0\xAE\xA4\xB7\xA4\xDE\xA4\xB9\n\n\xA3"                                                 \
    "\xCF\xA1\xA7\xA4\xCF\xA4\xA4\xA1\xA1\xA1\xA1\xA3\xD8\xA1\xA7\xA4"                                                 \
    "\xA4\xA4\xA4\xA4\xA8"

/* JP: セーブ　新規作成中
 * EN: Save: Creating a new file */
#define MC_TEXT_SAVE_CREATING                                                                                          \
    "\xA5\xBB\xA1\xBC\xA5\xD6\xA1\xA1\xBF\xB7\xB5\xAC\xBA\xEE\xC0\xAE"                                                 \
    "\xC3\xE6"

/* JP: セーブ　ファイル%d確認中
 * EN: Save: Checking file %d */
#define MC_TEXT_SAVE_CHECKING_FILE                                                                                     \
    "\xA5\xBB\xA1\xBC\xA5\xD6\xA1\xA1\xA5\xD5\xA5\xA1\xA5\xA4\xA5\xEB"                                                 \
    "%d\xB3\xCE\xC7\xA7\xC3\xE6"

/* JP: セーブ　ファイル%d
 * EN: Save: File %d */
#define MC_TEXT_SAVE_FILE "\xA5\xBB\xA1\xBC\xA5\xD6\xA1\xA1\xA5\xD5\xA5\xA1\xA5\xA4\xA5\xEB%d"

/* JP: 上書きしてよろしいですか？\n\nＯ：はい　　Ｘ：いいえ
 * EN: Overwrite the file?\n\nO: Yes    X: No */
#define MC_TEXT_OVERWRITE_CONFIRM                                                                                      \
    "\xBE\xE5\xBD\xF1\xA4\xAD\xA4\xB7\xA4\xC6\xA4\xE8\xA4\xED\xA4\xB7"                                                 \
    "\xA4\xA4\xA4\xC7\xA4\xB9\xA4\xAB\xA1\xA9\n\n\xA3\xCF\xA1\xA7\xA4"                                                 \
    "\xCF\xA4\xA4\xA1\xA1\xA1\xA1\xA3\xD8\xA1\xA7\xA4\xA4\xA4\xA4\xA4"                                                 \
    "\xA8"

/* JP: セーブ　ファイル%d書き込み中
 * EN: Save: Writing file %d */
#define MC_TEXT_SAVE_WRITING                                                                                           \
    "\xA5\xBB\xA1\xBC\xA5\xD6\xA1\xA1\xA5\xD5\xA5\xA1\xA5\xA4\xA5\xEB"                                                 \
    "%d\xBD\xF1\xA4\xAD\xB9\xFE\xA4\xDF\xC3\xE6"

/* JP: フォーマットしてよろしいですか？\n\nＯ：はい　　×：いいえ
 * EN: Format?\n\nO: Yes    Cross: No */
#define MC_TEXT_FORMAT_CONFIRM                                                                                         \
    "\xA5\xD5\xA5\xA9\xA1\xBC\xA5\xDE\xA5\xC3\xA5\xC8\xA4\xB7\xA4\xC6"                                                 \
    "\xA4\xE8\xA4\xED\xA4\xB7\xA4\xA4\xA4\xC7\xA4\xB9\xA4\xAB\xA1\xA9"                                                 \
    "\n\n\xA3\xCF\xA1\xA7\xA4\xCF\xA4\xA4\xA1\xA1\xA1\xA1\xA1\xDF\xA1"                                                 \
    "\xA7\xA4\xA4\xA4\xA4\xA4\xA8"

/* JP: フォーマット中・・・
 * EN: Formatting... */
#define MC_TEXT_FORMATTING                                                                                             \
    "\xA5\xD5\xA5\xA9\xA1\xBC\xA5\xDE\xA5\xC3\xA5\xC8\xC3\xE6\xA1\xA6"                                                 \
    "\xA1\xA6\xA1\xA6"

/* JP: フォーマットが終了しました\n\nＯ：戻る
 * EN: Formatting complete\n\nO: Return */
#define MC_TEXT_FORMAT_DONE                                                                                            \
    "\xA5\xD5\xA5\xA9\xA1\xBC\xA5\xDE\xA5\xC3\xA5\xC8\xA4\xAC\xBD\xAA"                                                 \
    "\xCE\xBB\xA4\xB7\xA4\xDE\xA4\xB7\xA4\xBF\n\n\xA3\xCF\xA1\xA7\xCC"                                                 \
    "\xE1\xA4\xEB"

/* JP: アンフォーマットしてよろしいですか？\n\nＯ：はい　　×：いいえ
 * EN: Unformat?\n\nO: Yes    Cross: No */
#define MC_TEXT_UNFORMAT_CONFIRM                                                                                       \
    "\xA5\xA2\xA5\xF3\xA5\xD5\xA5\xA9\xA1\xBC\xA5\xDE\xA5\xC3\xA5\xC8"                                                 \
    "\xA4\xB7\xA4\xC6\xA4\xE8\xA4\xED\xA4\xB7\xA4\xA4\xA4\xC7\xA4\xB9"                                                 \
    "\xA4\xAB\xA1\xA9\n\n\xA3\xCF\xA1\xA7\xA4\xCF\xA4\xA4\xA1\xA1\xA1"                                                 \
    "\xA1\xA1\xDF\xA1\xA7\xA4\xA4\xA4\xA4\xA4\xA8"

/* JP: アンフォーマット中・・・
 * EN: Unformatting... */
#define MC_TEXT_UNFORMATTING                                                                                           \
    "\xA5\xA2\xA5\xF3\xA5\xD5\xA5\xA9\xA1\xBC\xA5\xDE\xA5\xC3\xA5\xC8"                                                 \
    "\xC3\xE6\xA1\xA6\xA1\xA6\xA1\xA6"

/* JP: アンフォーマットが終了しました\n\nＯ：戻る
 * EN: Unformatting complete\n\nO: Return */
#define MC_TEXT_UNFORMAT_DONE                                                                                          \
    "\xA5\xA2\xA5\xF3\xA5\xD5\xA5\xA9\xA1\xBC\xA5\xDE\xA5\xC3\xA5\xC8"                                                 \
    "\xA4\xAC\xBD\xAA\xCE\xBB\xA4\xB7\xA4\xDE\xA4\xB7\xA4\xBF\n\n\xA3"                                                 \
    "\xCF\xA1\xA7\xCC\xE1\xA4\xEB"

/* JP: ＨＤＤロード　ファイルがありません\n\nＯ：戻る
 * EN: HDD load: No file found\n\nO: Return */
#define MC_TEXT_HDD_LOAD_NO_FILE                                                                                       \
    "\xA3\xC8\xA3\xC4\xA3\xC4\xA5\xED\xA1\xBC\xA5\xC9\xA1\xA1\xA5\xD5"                                                 \
    "\xA5\xA1\xA5\xA4\xA5\xEB\xA4\xAC\xA4\xA2\xA4\xEA\xA4\xDE\xA4\xBB"                                                 \
    "\xA4\xF3\n\n\xA3\xCF\xA1\xA7\xCC\xE1\xA4\xEB"

/* JP: ＨＤＤロード
 * EN: HDD load */
#define MC_TEXT_HDD_LOAD "\xA3\xC8\xA3\xC4\xA3\xC4\xA5\xED\xA1\xBC\xA5\xC9"

/* JP: ＨＤＤセーブ　空き容量：%5dKbyte
 * EN: HDD save: Free space: %5dKbyte */
#define MC_TEXT_HDD_SAVE_FREE                                                                                          \
    "\xA3\xC8\xA3\xC4\xA3\xC4\xA5\xBB\xA1\xBC\xA5\xD6\xA1\xA1\xB6\xF5"                                                 \
    "\xA4\xAD\xCD\xC6\xCE\xCC\xA1\xA7%5dKbyte"

/* JP: ロード
 * EN: Load */
#define MC_TEXT_LOAD "\xA5\xED\xA1\xBC\xA5\xC9"

/* JP: セーブ
 * EN: Save */
#define MC_TEXT_SAVE "\xA5\xBB\xA1\xBC\xA5\xD6"

/* One record of data\umn\header.lst as the file holds it: the size of the rest of the record,
 * the page id, header bytes the test does not read, then the title text and the file name
 * text, each ending with a zero. */
typedef struct UmlHeaderRecord {
    int32_t size;
    int32_t id;
    unsigned char unmodeled_08[0x60];
    unsigned char text[1];
} UmlHeaderRecord;

typedef struct MemcardTestWork {
    int result;
    int check;
    int file;
} MemcardTestWork;

/* A line of the third font page, drawn by the model library's flush in the place of the
 * original's direct data. */
typedef struct FontTestLineRecord {
    int x0, x1, y;
} FontTestLineRecord;

/* The rectangle of UmlDispTestSub. */
typedef struct UmlDispRectRecord {
    int x0, y0, x1, y1;
    uint32_t z;
} UmlDispRectRecord;

/* Device name strings: "hdd0:" (hdd_device), "hdd:" (hdd_device_name) and "pfs:" (pfs_device_name). */
static char hdd_device[];

static char hdd_device_name[];
static char pfs_device_name[];
static const char hdd_common_device[];
static const char hdd_format_start_message[];
static const char hdd_format_result_format[];
static const char hdd_pfs_format_result_format[];
static const char hdd_shutdown_message[];
static const char hdd_full_path[];
static const char hdd_create_partition_format[];
static char hdd_partition_size[];
static const char hdd_subcommand_format[];
static const char hdd_close_result_format[];

/* Mount point string "pfs1:", used by the mount, unmount and zone-size queries. */
static char hdd_mount_point[];

static const char hdd_mount_result_format[];
static const char hdd_unmount_result_format[];
static const char hdd_your_saves_directory[];

/* "make YourSaves:%d\n" format. */
static const char hdd_mkdir_result_format[];

static const char hdd_zone_size_format[];
static const char hdd_zone_free_format[];
static char hdd_1024_directory_name[];
static const char hdd_chstat_failure_format[];
static char hdd_dummy_folder_name[];
extern char x1_hddFormatLabel[8];
extern const char x1_shutdownLabel[16];
extern const char x1_hddFullLabel[16];
extern const char x1_save1024Label[16];
extern const char x1_dummyFolderLabel[16];
extern const char x1_commonFullLabel[16];
extern const char x1_makeYourSavesLabel[16];
extern const char x1_port1Label[16];
extern const char x1_port2Label[16];
extern char x1_hddText[8];
static HddTestMenuEntry hdd_test_menu[];
static const char hdd_status_format[];
static const char hdd_status_error_format[];
static const char hdd_free_format[];
static const char hdd_test_title[];
static char hdd_use_title[];
static const char hdd_no_use_title[];
static char menu_cursor[];
static const char *name_47[];

/*
 * "%s:%d\n" format, the per-directory mkdir report of HddTest1024Save and
 * HddTestDummyFolder. It is a different string from hdd_mkdir_result_format,
 * so it is named apart here.
 */
static char fileLineFormat[];

extern const char x1_xtxListPathFormat[];
extern const char x1_xtxReadFormat[];
extern const char x1_xtxFilePathFormat[];
extern const char x1_xtxTbwFormat[];
extern const char x1_xtxEntryFormat[];
static const char zoneStatusFormat[];
static const char chunkStepFormat[];
static const char dummySaveFolderPath[];
static const char mkdirStatusFormat[];
static const char dummySaveFilePath[];
static const char openHandleFormat[];
static char counterWroteFormat[];
static const char xtxDecodeText[];
static const char specifyFileNameText[];
static const char xtxFinishedText[];
static char selectText[];
static const char clockDateTimeFormat[];
extern const char x1_databaseLabel[16];
extern const char x1_xtxDecodeLabel[16];
const char x1_movieLabel[];
const char x1_memcardLabel[];
const char x1_umlDispLabel[];
const char x1_fontLabel[];
const char x1_hddLabel[];
static XglMenuRow i1_52[];
extern const char x1_nisuiFontPath[];
extern const char x1_scenarioTextPath[];
extern const char x1_nisuiHostPath[];
extern char x1_fontTestWidthFormat[];
extern char x1_fontTestSpacingControl[];
extern const char x1_fontTestEffectControl[];
extern const char x1_characterSizeFormat[];
extern const char x1_smallCharacterTestText[];
extern const char x1_test000Text[];
extern const char x1_test001Text[];
extern const char x1_hesitationText[];
extern const char x1_umlDispFormat[];
extern const char x1_umnHeaderPath[];
extern const char x1_umnRecordFormat[];
extern const char x1_fileSelectFormat[];
extern const char x1_scrollPositionFormat[];
extern char x1_umlBitsFormat[];
extern char x1_umnModeSoundName[];
extern char x1_databaseIndexFormat[];
extern const char x1_moviePlaybackHelpText[];
extern const char x1_movieFilePathFormat[];
extern const char x1_movie3050C1_9Name[16];
extern const char x1_prologueMovieName[16];
extern const char x1_movie3058DName[8];
extern const char x1_movie3058BName[8];
extern const char x1_movie3058AName[8];
extern const char x1_movie3056CName[8];
extern const char x1_movie3056BName[8];
extern const char x1_movie3056AName[8];
extern const char x1_movie3055_1Name[8];
extern const char x1_movie3054B2Name[8];
extern const char x1_movie3052Name[8];
extern const char x1_movie3050C2Name[8];
extern const char x1_movie3048Name[8];
extern const char x1_movie3047DName[8];
extern const char x1_movie3047CName[8];
extern const char x1_movie3047BName[8];
extern const char x1_movie3046BName[8];
extern const char x1_movie3046AName[8];
extern const char x1_movie3045Name[8];
extern const char x1_movie3042Name[8];
extern const char x1_movie3040Name[8];
extern const char x1_movie3039CName[8];
extern const char x1_movie3039B_1Name[8];
extern const char x1_movie3039AName[8];
extern const char x1_movie3037Name[8];
extern const char x1_movie3036IName[8];
extern const char x1_movie3035Name[8];
extern const char x1_movie3028BName[8];
extern const char x1_movie3027_1Name[8];
extern const char x1_movie3026AName[8];
extern const char x1_movie3022Name[8];
extern const char x1_movie3021_1Name[8];
extern const char x1_movie3020Name[8];
extern const char x1_movie3017_1Name[8];
extern const char x1_movie3016_1Name[8];
extern const char x1_movie3015Name[8];
extern const char x1_movie3014_1Name[8];
extern const char x1_movie3011Name[8];
extern const char x1_movie3010Name[8];
extern const char x1_movie3009DName[8];
extern const char x1_movie3008BName[8];
extern const char x1_movie3008AName[8];
extern const char x1_movie3007Name[8];
extern const char x1_movie3003EName[8];
extern const char x1_movie3003AName[8];
extern const char x1_movie3000Name[8];
extern const char x1_movie2064_2Name[8];
extern const char x1_movie2064_1Name[8];
extern const char x1_movie2058AName[8];
extern const char x1_movie2057Name[8];
extern const char x1_movie2056AName[8];
extern const char x1_movie2055Name[8];
extern const char x1_movie2053Name[8];
extern const char x1_movie2051Name[8];
extern const char x1_movie2048Name[8];
extern const char x1_movie2046Name[8];
extern const char x1_movie2044AName[8];
extern const char x1_movie2034Name[8];
extern const char x1_movie2033BName[8];
extern const char x1_movie2033AName[8];
extern const char x1_movie2032Name[8];
extern const char x1_movie2031_2Name[8];
extern const char x1_movie2031_1Name[8];
extern const char x1_movie2018Name[8];
extern const char x1_movie2017Name[8];
extern const char x1_movie2015Name[8];
extern const char x1_movie2012BName[8];
extern const char x1_movie2010Name[8];
extern const char x1_movie2007C_2Name[8];
extern const char x1_movie2007C_1Name[8];
extern const char x1_movie2007BName[8];
extern const char x1_movie2007Name[8];
extern const char x1_movie2006_1Name[8];
extern const char x1_movie2004D_2Name[8];
extern const char x1_movie2004C_1Name[8];
extern const char x1_movie2002B_1Name[8];
extern const char x1_movie2001A_1Name[8];
extern const char x1_movie2000_1Name[8];
extern const char x1_movie1044BName[8];
extern const char x1_movie1043_1Name[8];
extern const char x1_movie1041_1Name[8];
extern const char x1_movie1040Name[8];
extern const char x1_movie1039BName[8];
extern const char x1_movie1039Name[8];
extern const char x1_resource1038BName[8];
extern const char x1_resource1035Name[8];
extern const char x1_resource1033Name[8];
extern const char x1_resource1032Name[8];
extern const char x1_resource1028Name[8];
extern const char x1_resource1022Name[8];
extern const char x1_resource1020AltName[8];
extern const char x1_resource1019AltName[8];
extern const char x1_resource1017Name[8];
extern const char x1_resource1011AltName[8];
extern const char x1_resource1010AltName[8];
extern const char x1_resource1008AltName[8];
extern const char x1_resource1006Name[8];
extern const char x1_resource1005Name[8];
extern const char x1_resource1004AltName[8];
extern const char x1_resource1003B2Name[8];
extern const char x1_resource10B01AltName[8];
extern const char x1_resource1001AltName[8];
extern const char x1_resource10OpName[8];

static void HddTestFormat(void);
static void HddTestShutdown(void);
static void HddTestHddFull(void);
static void HddTest1024Save(void);
static void HddTestDummyFolder(void);
static void HddTestDummySave(void);
static void HddTestMakeYS(void);
static void HddTestMountCommon(void);
static void HddTestMakeYourSaves(void);
static void HddTestUnmountCommon(void);

static int xtxdec_sleep(void);
static int xtxdec_sub(char *filename);

void x1_nmlModelDirectDraw(int mode, void (*draw)(void *user), void *user);
void x1_xglSoundLoadRequestSmd(const char *file_name, void *buffer);
int x1_xglHddMcLoad(void *save);
int x1_WindowTexLoad(unsigned char *buffer, unsigned int request);

static void FontTest(void);
static void UmlDispTest(void);
static void MemcardTest(void);
static void DatabaseTest(void);
static void XenoMovieCheck(void);
static void HddTest(void);
static void XtxDecode(void);
static void FontTestSub(void);
unsigned char x1_xglFontLoad(int font_index, int load_flags);
/* xglFontDebugHex comes from window_tex_load.h, which declares its value as int. */
static void FontTestP0(void);
static void FontTestP1(void);
static void FontTestP2(void);
void x1_GameResourceInit(int unused_area, int size);
const char x1_nisuiFontPath[24] = "data\\yajima\\nisui.euc";

const char x1_scenarioTextPath[32] = "data\\yajima\\scenario.txt";

const char x1_nisuiHostPath[16] = "host0:nisui.txt";

/* JP: 縮小文字のテストっす拡大菩薩魔法嵐闘\n\n菩薩魔法嵐闘\n改行テスト
 * EN: Small character test; enlarge; bodhisattva, magic, storm, battle\n\nbodhisattva, magic, storm, battle\nLine break
 * test */
const char x1_smallCharacterTestText[80] =
    "\r\003\022\014\014\275\314\276\256\312\270\273\372\244\316\245\306\245\271\245\310\244\303\244\271\022  "
    "\263\310\302\347\022\014\014\312\356\273\247\313\342\313\241\315\362\306\256\022\n\n\312\356\273\247\313\342\313"
    "\241\315\362\306\256\n\262\376\271\324\245\306\245\271\245\310";

/* JP: テスト（０）
 * EN: Test (0) */
const char x1_test000Text[24] = "\r\002\016\004\004\000\000\000\245\306\245\271\245\310\241\312\243\260\241\313";

/* JP: テスト（１）
 * EN: Test (1) */
const char x1_test001Text[16] = "\r\001\245\306\245\271\245\310\241\312\243\261\241\313";

/* JP: ええと──　ああ　マークⅡ㌢
 * EN: Um... ah... mark II, centi */
const char x1_hesitationText[32] =
    "\244\250\244\250\244\310\250\241\250\241\241\241\244\242\244\242\241\241\245\336\241\274\245\257\255\266\255\302";

/* Text: {reset}{effect 2}{line height 12}{char width 8} */
const char x1_fontTestEffectControl[16] = "\013\r\002\025\002\001\014\025\002\002\010";

const char x1_characterSizeFormat[16] = "%3d:%04x\n";

const char x1_umlDispFormat[16] = "UMLDISP %4x";

const char x1_umnHeaderPath[24] = "data\\umn\\header.lst";

const char x1_umnRecordFormat[16] = "%04d[%s][%s]\n";

const char x1_fileSelectFormat[16] = "FILE SELECT\n%4d";

const char x1_scrollPositionFormat[16] = "%4d,%4d,%3d,%6x";

const char x1_databaseLabel[16] = "DATABASE";

const char x1_movie3050C1_9Name[16] = "3050C1_9";

const char x1_prologueMovieName[16] = "prologue";

/* JP:
 * ムービープレーヤー\n\n\n%s\n\n上下で選択。\n\n○ボタンを押すと黒画面で待機します。\n\nその状態でさらに○ボタンで再生開始。\n\n再生中はゲーム中と同じ操作が可能。\n\n再生が終了するとまた黒画面で待機。\n\nそこで○ボタンを押すとこの画面に戻ります。
 * EN: Movie player\n\n\n%s\n\nUse up/down to select.\n\nPress the circle button to wait on a black screen.\n\nPress the
 * circle button again to start playback.\n\nThe usual in-game controls are available during playback.\n\nAfter playback
 * ends, wait on a black screen again.\n\nPress the circle button there to return to this screen. */
const char x1_moviePlaybackHelpText[240] =
    "\013\025\002\001\010\245\340\241\274\245\323\241\274\245\327\245\354\241\274\245\344\241\274\n\n\n%"
    "s\n\n\276\345\262\274\244\307\301\252\302\362\241\243\n\n\241\373\245\334\245\277\245\363\244\362\262\241\244\271"
    "\244\310\271\365\262\350\314\314\244\307\302\324\265\241\244\267\244\336\244\271\241\243\n\n\244\275\244\316\276"
    "\365\302\326\244\307\244\265\244\351\244\313\241\373\245\334\245\277\245\363\244\307\272\306\300\270\263\253\273"
    "\317\241\243\n\n\272\306\300\270\303\346\244\317\245\262\241\274\245\340\303\346\244\310\306\261\244\270\301\340"
    "\272\356\244\254\262\304\307\275\241\243\n\n\272\306\300\270\244\254\275\252\316\273\244\271\244\353\244\310\244"
    "\336\244\277\271\365\262\350\314\314\244\307\302\324\265\241\241\243\n\n\244\275\244\263\244\307\241\373\245\334"
    "\245\277\245\363\244\362\262\241\244\271\244\310\244\263\244\316\262\350\314\314\244\313\314\341\244\352\244\336"
    "\244\271\241\243";

const char x1_movieFilePathFormat[24] = "data\\movie\\mpeg2\\%s.pss";

static const char hdd_format_start_message[16] = "format HDD\n";

static const char hdd_format_result_format[16] = " result:%d\n";

static const char hdd_common_device[16] = "hdd0:__common";

static const char hdd_pfs_format_result_format[24] = " format __common:%d\n";

static const char hdd_shutdown_message[16] = "shutdown hdd\n";

static const char hdd_full_path[40] = "hdd0:PP.SLPS-99999.DUMMY.DUMMY,,,1G,PFS";

static const char hdd_create_partition_format[24] = "create partition:%d\n";

static const char hdd_subcommand_format[16] = "sub%d:%d\n";

static const char hdd_close_result_format[16] = "close:%d\n";

static const char hdd_mount_result_format[16] = "mount:%d\n";

static const char hdd_unmount_result_format[16] = "umount:%d\n";

static const char hdd_your_saves_directory[24] = "pfs1:/Your Saves";

static const char hdd_mkdir_result_format[24] = "make YourSaves:%d\n";

static const char hdd_zone_size_format[16] = "zonesz:%d\n";

static const char hdd_zone_free_format[16] = "zonefree:%d\n";

static const char hdd_chstat_failure_format[16] = "chstat:%d\n";

static const char zoneStatusFormat[16] = "zone:%d,%d\n";

static const char chunkStepFormat[16] = "step:%d\n";

static const char dummySaveFolderPath[16] = "pfs1:/999";

static const char mkdirStatusFormat[16] = "mkdir:%d\n";

static const char dummySaveFilePath[16] = "pfs1:/999/dummy";

static const char openHandleFormat[16] = "open:%d\n";

const char x1_makeYourSavesLabel[16] = "MAKE YOURSAVES";

const char x1_commonFullLabel[16] = "COMMON FULL";

const char x1_dummyFolderLabel[16] = "DUMMY FOLDER";

const char x1_save1024Label[16] = "1024 SAVE";

const char x1_hddFullLabel[16] = "HDD FULL";

const char x1_shutdownLabel[16] = "SHUTDOWN";

static const char hdd_status_format[24] = "HDIOC_STATUS:%d\n";

/* JP: HDDデバイスが存在しません:%d\n
 * EN: HDD device does not exist: %d\n */
static const char hdd_status_error_format[32] =
    "HDD\xA5\xC7\xA5\xD0\xA5\xA4\xA5\xB9\xA4\xAC\xC2\xB8\xBA\xDF\xA4\xB7\xA4\xDE\xA4\xBB\xA4\xF3:%d\n";

static const char hdd_free_format[24] = "xglHddMcGetFree:%d\n";

/* JP: ＨＤＤテスト
 * EN: HDD test */
static const char hdd_test_title[16] = "\x0B\xA3\xC8\xA3\xC4\xA3\xC4\xA5\xC6\xA5\xB9\xA5\xC8";

static const char hdd_no_use_title[16] = "HDD NoUse";

/* JP: ポート２
 * EN: Port 2 */
const char x1_port2Label[16] = "\245\335\241\274\245\310\243\262";

/* JP: ポート１
 * EN: Port 1 */
const char x1_port1Label[16] = "\245\335\241\274\245\310\243\261";


static void (*func_51[YAJIMA_MENU_COUNT])(void);


static char test00_26[51];

static char test01_27[51];

static char test02_28[51];

static char test03_29[51];

static char test04_30[51];

static char test05_31[51];

static char test06_32[51];

static char test07_33[56];

static int width_35;

static char test_36[6];

static char test0_37[40];

static char test1_38[19];

static char test2_39[20];

static char test3_40[36];

static char test4_41[35];

static int rate_2_004D9F60;

static int dir_3;

static int rate_8;

static int dir_9;

static unsigned char test_1[22];

static char test_4[16];

static char test_5[16];

static char test1_6[33];

static char test2_7[15];

static char test_10[13];

static unsigned char txt_11[15];

static unsigned char xy3_12[12];

static unsigned char xy5_13[28];

static unsigned char xy7_14[52];

static unsigned char xy9_15[84];

static char test_16[25];

static char test_17[43];

static char test_18[40];

static char test_19[31];

static char init_20[13];

static char test_21[33];

static char test_22[21];

static char test_23[33];

static char test_24[31];

static char test_25[26];


static char *name_43[MOVIE_NAME_COUNT];


/* JP: アルファ
 * EN: Alpha */
static unsigned char test_1[22] = "\017\000\000\000\r\002\016\004\004\000\000\000\245\242\245\353\245\325\245\241\013";

/* JP: 縁どり
 * EN: Outline */
static char test_4[16] = "\r\003\016\002\002\000\000\000\261\357\244\311\244\352\013";

/* JP: 縁どり
 * EN: Outline */
static char test_5[16] = "\r\003\016\001\001\000\000\000\261\357\244\311\244\352\013";

/* JP: ルビのテストヴＡＢＣ０１２
 * EN: Ruby annotation test: vu ABC012 */
static char test1_6[33] = "\r\003\030\001\245\353\245\323\244\316\245\306\245\271\245\310\245\364\243\301\243\302\243"
                          "\303\243\260\243\261\243\262\030";

/* JP: 漢字との対比
 * EN: Comparison with kanji */
static char test2_7[15] = "\r\003\264\301\273\372\244\310\244\316\302\320\310\346";

/* Text: {effect 0}{effect params}{blend} */
static char test_10[13] = "\r\000\016\000\000\000\000\000\017D\000\200";

/* JP: 文字テスト
 * EN: Character test */
static unsigned char txt_11[15] = "\001\200\005\000\312\270\273\372\245\306\245\271\245\310";

static unsigned char xy3_12[12] = {5, 0, 1, 0, 0, 1, 1, 1, 2, 1, 1, 2};

static unsigned char xy5_13[28] = {13, 0, 2, 0, 1, 1, 2, 1, 3, 1, 0, 2, 1, 2, 2, 2, 3, 2, 4, 2, 1, 3, 2, 3, 3, 3, 2, 4};

static unsigned char xy7_14[52] = {25, 0, 3, 0, 2, 1, 3, 1, 4, 1, 1, 2, 2, 2, 3, 2, 4, 2, 5, 2, 0, 3, 1, 3, 2, 3,
                                   3,  3, 4, 3, 5, 3, 6, 3, 1, 4, 2, 4, 3, 4, 4, 4, 5, 4, 2, 5, 3, 5, 4, 5, 3, 6};

static unsigned char xy9_15[84] = {41, 0, 4, 0, 3, 1, 4, 1, 5, 1, 2, 2, 3, 2, 4, 2, 5, 2, 6, 2, 1, 3, 2, 3, 3, 3, 4, 3,
                                   5,  3, 6, 3, 7, 3, 0, 4, 1, 4, 2, 4, 3, 4, 4, 4, 5, 4, 6, 4, 7, 4, 8, 4, 1, 5, 2, 5,
                                   3,  5, 4, 5, 5, 5, 6, 5, 7, 5, 2, 6, 3, 6, 4, 6, 5, 6, 6, 6, 3, 7, 4, 7, 5, 7, 4, 8};

/* JP: Ｎｏｒｍａｌ．０１２３
 * EN: Normal.0123 */
static char test_16[25] =
    "\031\000\243\316\243\357\243\362\243\355\243\341\243\354\241\245\243\260\243\261\243\262\243\263";

/* JP: Ｐｒｏｐｏｒｔｉｏｎａｌ．０１２３АВЕ
 * EN: Proportional.0123ABE */
static char test_17[43] = "\031\001\243\320\243\362\243\357\243\360\243\357\243\362\243\364\243\351\243\357\243\356\243"
                          "\341\243\354\241\245\243\260\243\261\243\262\243\263\247\241\247\243\247\246";

/* JP: テストテスト漢字テスト漢字
 * EN: Test; test kanji; test kanji */
static char test_18[40] = "\r\000\245\306\245\271\245\310\r\004\245\306\245\271\245\310\264\301\273\372\r\003\016\001"
                          "\001\200\200\200\245\306\245\271\245\310\264\301\273\372\013";

/* JP: ωАБВЯабвя─│┌╂\xAD\xA1\xAD\xA2
 * EN: Glyph test: Greek, Cyrillic and box-drawing characters */
static char test_19[31] = "\246\330\247\241\247\242\247\243\247\301\247\321\247\322\247\323\247\361\250\241\250\242\250"
                          "\243\250\300\255\241\255\242";

/* Text: {effect 3}{effect params}{color #808080} */
static char init_20[13] = "\r\003\016\002\002\030\030\030\014\200\200\200";

/* Text: {proportional 0}{style 3}{char width 8}Half-width iiiiii test */
static char test_21[33] = "\025\002\004\000\031\003\025\002\002\010Half-width iiiiii test";

/* JP: 全角文字列と一緒に…
 * EN: Together with a full-width character string... */
static char test_22[21] = "\301\264\263\321\312\270\273\372\316\363\244\310\260\354\275\357\244\313\241\304";

/* Text: {proportional 1}{style 3}{char width 8}Half-width iiiiii test */
static char test_23[33] = "\025\002\004\001\031\003\025\002\002\010Half-width iiiiii test";

/* Text: {style 3}{char width 8}{shift 6}Itaric Text TEST{shift 0} */
static char test_24[31] = "\031\003\025\002\002\010\025\002\005\006Itaric Text TEST\025\002\005";

/* Text: {style 3}{char width 8}{shift 10}More Itaric{shift 0} */
static char test_25[26] = "\031\003\025\002\002\010\025\002\005\nMore Itaric\025\002\005";

/* Text: {style 2}#00#01#02#03#04#05#06#07#08#09#0a#0b#0c#0d#0e#0f */
static char test00_26[51] = "\031\002#00#01#02#03#04#05#06#07#08#09#0a#0b#0c#0d#0e#0f";

/* Text: {style 2}#10#11#12#13#14#15#16#17#18#19#1a#1b#1c#1d#1e#1f */
static char test01_27[51] = "\031\002#10#11#12#13#14#15#16#17#18#19#1a#1b#1c#1d#1e#1f";

/* Text: {style 2}#20#21#22#23#24#25#26#27#28#29#2a#2b#2c#2d#2e#2f */
static char test02_28[51] = "\031\002#20#21#22#23#24#25#26#27#28#29#2a#2b#2c#2d#2e#2f";

/* Text: {style 2}#30#31#32#33#34#35#36#37#38#39#3a#3b#3c#3d#3e#3f */
static char test03_29[51] = "\031\002#30#31#32#33#34#35#36#37#38#39#3a#3b#3c#3d#3e#3f";

/* Text: {style 2}#40#41#42#43#44#45#46#47#48#49#4a#4b#4c#4d#4e#4f */
static char test04_30[51] = "\031\002#40#41#42#43#44#45#46#47#48#49#4a#4b#4c#4d#4e#4f";

/* Text: {style 2}#50#51#52#53#54#55#56#57#58#59#5a#5b#5c#5d#5e#5f */
static char test05_31[51] = "\031\002#50#51#52#53#54#55#56#57#58#59#5a#5b#5c#5d#5e#5f";

/* Text: {style 2}#60#61#62#63#64#65#66#67#68#69#6a#6b#6c#6d#6e#6f */
static char test06_32[51] = "\031\002#60#61#62#63#64#65#66#67#68#69#6a#6b#6c#6d#6e#6f";

/* Text: {style 2}#70#71#72#73#74#75#76#77#78#79#7a#7b#7c#7d#7e#7f###00 */
static char test07_33[56] = "\031\002#70#71#72#73#74#75#76#77#78#79#7a#7b#7c#7d#7e#7f###00";


/* Text: {style 3}Proportional font auto linefeed test\n */
static char test0_37[40] = "\031\003Proportional font auto linefeed test\n";

/* Text: {style 3}!"#$%&'()*+,-./\n */
static char test1_38[19] = "\031\003!\"#$%&'()*+,-./\n";

/* Text: {style 3}0123456789:;<=>?\n */
static char test2_39[20] = "\031\0030123456789:;<=>\?\n";

/* Text: {style 3}@ABCDEFGHIJKLMNOPQRSTUVWXYZ[\]^_\n */
static char test3_40[36] = "\031\003@ABCDEFGHIJKLMNOPQRSTUVWXYZ[\\]^_\n";

/* Text: {style 3}`abcdefghijklmnopqrstuvwxyz{|}~\n */
static char test4_41[35] = "\031\003`abcdefghijklmnopqrstuvwxyz{|}~\n";


static char *name_43[MOVIE_NAME_COUNT] = {
    (char *)x1_prologueMovieName,   (char *)x1_resource10OpName,    (char *)x1_resource1001AltName, (char *)x1_resource10B01AltName,
    (char *)x1_resource1003B2Name,  (char *)x1_resource1004AltName, (char *)x1_resource1005Name,    (char *)x1_resource1006Name,
    (char *)x1_resource1008AltName, (char *)x1_resource1010AltName, (char *)x1_resource1011AltName, (char *)x1_resource1017Name,
    (char *)x1_resource1019AltName, (char *)x1_resource1020AltName, (char *)x1_resource1022Name,    (char *)x1_resource1028Name,
    (char *)x1_resource1032Name,    (char *)x1_resource1033Name,    (char *)x1_resource1035Name,    (char *)x1_resource1038BName,
    (char *)x1_movie1039Name,       (char *)x1_movie1039BName,      (char *)x1_movie1040Name,       (char *)x1_movie1041_1Name,
    (char *)x1_movie1043_1Name,     (char *)x1_movie1044BName,      (char *)x1_movie2000_1Name,     (char *)x1_movie2001A_1Name,
    (char *)x1_movie2002B_1Name,    (char *)x1_movie2004C_1Name,    (char *)x1_movie2004D_2Name,    (char *)x1_movie2006_1Name,
    (char *)x1_movie2007Name,       (char *)x1_movie2007BName,      (char *)x1_movie2007C_1Name,    (char *)x1_movie2007C_2Name,
    (char *)x1_movie2010Name,       (char *)x1_movie2012BName,      (char *)x1_movie2015Name,       (char *)x1_movie2017Name,
    (char *)x1_movie2018Name,       (char *)x1_movie2031_1Name,     (char *)x1_movie2031_2Name,     (char *)x1_movie2032Name,
    (char *)x1_movie2033AName,      (char *)x1_movie2033BName,      (char *)x1_movie2034Name,       (char *)x1_movie2044AName,
    (char *)x1_movie2046Name,       (char *)x1_movie2048Name,       (char *)x1_movie2051Name,       (char *)x1_movie2053Name,
    (char *)x1_movie2055Name,       (char *)x1_movie2056AName,      (char *)x1_movie2057Name,       (char *)x1_movie2058AName,
    (char *)x1_movie2064_1Name,     (char *)x1_movie2064_2Name,     (char *)x1_movie3000Name,       (char *)x1_movie3003AName,
    (char *)x1_movie3003EName,      (char *)x1_movie3007Name,       (char *)x1_movie3008AName,      (char *)x1_movie3008BName,
    (char *)x1_movie3009DName,      (char *)x1_movie3010Name,       (char *)x1_movie3011Name,       (char *)x1_movie3014_1Name,
    (char *)x1_movie3015Name,       (char *)x1_movie3016_1Name,     (char *)x1_movie3017_1Name,     (char *)x1_movie3020Name,
    (char *)x1_movie3021_1Name,     (char *)x1_movie3022Name,       (char *)x1_movie3026AName,      (char *)x1_movie3027_1Name,
    (char *)x1_movie3028BName,      (char *)x1_movie3035Name,       (char *)x1_movie3036IName,      (char *)x1_movie3037Name,
    (char *)x1_movie3039AName,      (char *)x1_movie3039B_1Name,    (char *)x1_movie3039CName,      (char *)x1_movie3040Name,
    (char *)x1_movie3042Name,       (char *)x1_movie3045Name,       (char *)x1_movie3046AName,      (char *)x1_movie3046BName,
    (char *)x1_movie3047BName,      (char *)x1_movie3047CName,      (char *)x1_movie3047DName,      (char *)x1_movie3048Name,
    (char *)x1_movie3050C1_9Name,   (char *)x1_movie3050C2Name,     (char *)x1_movie3052Name,       (char *)x1_movie3054B2Name,
    (char *)x1_movie3055_1Name,     (char *)x1_movie3056AName,      (char *)x1_movie3056BName,      (char *)x1_movie3056CName,
    (char *)x1_movie3058AName,      (char *)x1_movie3058BName,      (char *)x1_movie3058DName};

static char hdd_1024_directory_name[22] = "pfs1:/Your Saves/0000";

static char hdd_dummy_folder_name[10] = "pfs1:/000";

static HddTestMenuEntry hdd_test_menu[8] = {
    {x1_hddFormatLabel, HddTestFormat},        {x1_shutdownLabel, HddTestShutdown},
    {x1_hddFullLabel, HddTestHddFull},         {x1_save1024Label, HddTest1024Save},
    {x1_dummyFolderLabel, HddTestDummyFolder}, {x1_commonFullLabel, HddTestDummySave},
    {x1_makeYourSavesLabel, HddTestMakeYS},    {0, 0},
};

static const char *name_47[3] = {x1_port1Label, x1_port2Label, x1_hddText};

static void (*func_51[YAJIMA_MENU_COUNT])(void) = {
    FontTest, UmlDispTest, HddTest, MemcardTest, DatabaseTest, XenoMovieCheck, XtxDecode,
};

/* Leaf rows carry the action number as their result. */
static XglMenuRow i1_52[YAJIMA_MENU_COUNT] = {{x1_fontLabel, XGL_MENU_RESULT(YAJIMA_MENU_FONT)},
                                              {x1_umlDispLabel, XGL_MENU_RESULT(YAJIMA_MENU_UMLDISP)},
                                              {x1_hddLabel, XGL_MENU_RESULT(YAJIMA_MENU_HDD)},
                                              {x1_memcardLabel, XGL_MENU_RESULT(YAJIMA_MENU_MEMCARD)},
                                              {x1_databaseLabel, XGL_MENU_RESULT(YAJIMA_MENU_DATABASE)},
                                              {x1_movieLabel, XGL_MENU_RESULT(YAJIMA_MENU_MOVIE)},
                                              {x1_xtxDecodeLabel, XGL_MENU_RESULT(YAJIMA_MENU_XTXDECODE)}};

static XglMenuNode l1_53 = {YAJIMA_MENU_COUNT, {-1, XGL_MENU_NODE_WRAP, 8}, 0, {0, 0, 0}, 0, 0, {0, 0, 0, 0, 0, 0, 0, 0}, i1_52};

/* The list menu at (8, 16) with the default result -1. YajimaTest points result_out at its
 * selection before each opening. */
static XglMenuParams m_54 = {.type = XGL_MENU_TYPE_LIST,
                             .select_flags = 0,
                             .x = 8,
                             .y = 16,
                             .z = 0,
                             .default_result = -1,
                             .root = &l1_53,
                             .result_out = 0};

static int rate_2_004D9F60 = 128;

static int dir_3 = -1;

static int rate_8 = 128;

static int dir_9 = -1;

static int width_35 = 256;

char x1_fontTestWidthFormat[8] = "%3d";

/* Text: {spacing 1,0} */
static char test_36[6] = "\025\003\003\001";

/* Text: {spacing 0,0} */
char x1_fontTestSpacingControl[8] = "\025\003\003";

char x1_umlBitsFormat[8] = "%1x %1x";

char x1_umnModeSoundName[8] = "Umnmode";

char x1_databaseIndexFormat[8] = "%3d/%3d";

const char x1_movie3058DName[8] = "3058D";

const char x1_movie3058BName[8] = "3058B";

const char x1_movie3058AName[8] = "3058A";

const char x1_movie3056CName[8] = "3056C";

const char x1_movie3056BName[8] = "3056B";

const char x1_movie3056AName[8] = "3056A";

const char x1_movie3055_1Name[8] = "3055_1";

const char x1_movie3054B2Name[8] = "3054B2";

const char x1_movie3052Name[8] = "3052";

const char x1_movie3050C2Name[8] = "3050C2";

const char x1_movie3048Name[8] = "3048";

const char x1_movie3047DName[8] = "3047D";

const char x1_movie3047CName[8] = "3047C";

const char x1_movie3047BName[8] = "3047B";

const char x1_movie3046BName[8] = "3046B";

const char x1_movie3046AName[8] = "3046A";

const char x1_movie3045Name[8] = "3045";

const char x1_movie3042Name[8] = "3042";

const char x1_movie3040Name[8] = "3040";

const char x1_movie3039CName[8] = "3039C";

const char x1_movie3039B_1Name[8] = "3039B_1";

const char x1_movie3039AName[8] = "3039A";

const char x1_movie3037Name[8] = "3037";

const char x1_movie3036IName[8] = "3036I";

const char x1_movie3035Name[8] = "3035";

const char x1_movie3028BName[8] = "3028B";

const char x1_movie3027_1Name[8] = "3027_1";

const char x1_movie3026AName[8] = "3026A";

const char x1_movie3022Name[8] = "3022";

const char x1_movie3021_1Name[8] = "3021_1";

const char x1_movie3020Name[8] = "3020";

const char x1_movie3017_1Name[8] = "3017_1";

const char x1_movie3016_1Name[8] = "3016_1";

const char x1_movie3015Name[8] = "3015";

const char x1_movie3014_1Name[8] = "3014_1";

const char x1_movie3011Name[8] = "3011";

const char x1_movie3010Name[8] = "3010";

const char x1_movie3009DName[8] = "3009D";

const char x1_movie3008BName[8] = "3008B";

const char x1_movie3008AName[8] = "3008A";

const char x1_movie3007Name[8] = "3007";

const char x1_movie3003EName[8] = "3003E";

const char x1_movie3003AName[8] = "3003A";

const char x1_movie3000Name[8] = "3000";

const char x1_movie2064_2Name[8] = "2064_2";

const char x1_movie2064_1Name[8] = "2064_1";

const char x1_movie2058AName[8] = "2058A";

const char x1_movie2057Name[8] = "2057";

const char x1_movie2056AName[8] = "2056A";

const char x1_movie2055Name[8] = "2055";

const char x1_movie2053Name[8] = "2053";

const char x1_movie2051Name[8] = "2051";

const char x1_movie2048Name[8] = "2048";

const char x1_movie2046Name[8] = "2046";

const char x1_movie2044AName[8] = "2044A";

const char x1_movie2034Name[8] = "2034";

const char x1_movie2033BName[8] = "2033B";

const char x1_movie2033AName[8] = "2033A";

const char x1_movie2032Name[8] = "2032";

const char x1_movie2031_2Name[8] = "2031_2";

const char x1_movie2031_1Name[8] = "2031_1";

const char x1_movie2018Name[8] = "2018";

const char x1_movie2017Name[8] = "2017";

const char x1_movie2015Name[8] = "2015";

const char x1_movie2012BName[8] = "2012B";

const char x1_movie2010Name[8] = "2010";

const char x1_movie2007C_2Name[8] = "2007C_2";

const char x1_movie2007C_1Name[8] = "2007C_1";

const char x1_movie2007BName[8] = "2007B";

const char x1_movie2007Name[8] = "2007";

const char x1_movie2006_1Name[8] = "2006_1";

const char x1_movie2004D_2Name[8] = "2004D_2";

const char x1_movie2004C_1Name[8] = "2004C_1";

const char x1_movie2002B_1Name[8] = "2002B_1";

const char x1_movie2001A_1Name[8] = "2001A_1";

const char x1_movie2000_1Name[8] = "2000_1";

const char x1_movie1044BName[8] = "1044B";

const char x1_movie1043_1Name[8] = "1043_1";

const char x1_movie1041_1Name[8] = "1041_1";

const char x1_movie1040Name[8] = "1040";

const char x1_movie1039BName[8] = "1039B";

const char x1_movie1039Name[8] = "1039";

const char x1_resource1038BName[8] = "1038B";

const char x1_resource1035Name[8] = "1035";

const char x1_resource1033Name[8] = "1033";

const char x1_resource1032Name[8] = "1032";

const char x1_resource1028Name[8] = "1028";

const char x1_resource1022Name[8] = "1022";

const char x1_resource1020AltName[8] = "1020_1";

const char x1_resource1019AltName[8] = "1019_1";

const char x1_resource1017Name[8] = "1017";

const char x1_resource1011AltName[8] = "1011_2";

const char x1_resource1010AltName[8] = "1010_1";

const char x1_resource1008AltName[8] = "1008_2";

const char x1_resource1006Name[8] = "1006";

const char x1_resource1005Name[8] = "1005";

const char x1_resource1004AltName[8] = "1004_1";

const char x1_resource1003B2Name[8] = "1003B2";

const char x1_resource10B01AltName[8] = "10B01_1";

const char x1_resource1001AltName[8] = "1001_1";

const char x1_resource10OpName[8] = "10OP";

static char hdd_device[8] = "hdd0:";

static char pfs_device_name[8] = "pfs:";

static char hdd_device_name[8] = "hdd:";

static char hdd_partition_size[8] = "1G";

static char hdd_mount_point[8] = "pfs1:";

static char fileLineFormat[8] = "%s:%d\n";

static char counterWroteFormat[8] = "%d:%d\n";

char x1_hddFormatLabel[8] = "FORMAT";

static char hdd_use_title[8] = "HDD Use";

static char menu_cursor[8] = ">";

/* JP: ＨＤＤ
 * EN: HDD */
char x1_hddText[8] = "\243\310\243\304\243\304";

/* Defined here, not with the data above: in the original object it follows data that the functions above emit into the
 * same section. */
static char h_50[7];

static unsigned char tbl_49[4];

/* The scratch memory of the tests: the original's free console memory from 0x01000000 to the
 * end of the 32 MB, a block of game memory of the same size that lasts for the session.
 * Null when the game range has no room, which is logged. */
static unsigned char *yajima_work(void) {
    static ZmemScope *scope;
    static unsigned char *area;

    if (area == 0) {
        if (scope == 0)
            scope = zmem_scope_open(ZMEM_SESSION, "x1 yajima test");
        area = scope != 0 ? zmem_alloc(scope, DEBUG_BUFFER_SIZE, 128, "yajima test scratch") : 0;
        if (area == 0)
            zlog_write(zlog_channel("x1"), ZLOG_ERROR, "no memory for the scratch area of YajimaTest");
    }
    return area;
}

/* The work flags of the U.M.N. in the save block (u16, X1_SAVE_UMN_FLAGS). */
static unsigned short umn_flags_get(void) {
    unsigned short value;

    memcpy(&value, x1_SaveData + X1_SAVE_UMN_FLAGS, sizeof(value));
    return value;
}

static void umn_flags_set(unsigned short value) {
    memcpy(x1_SaveData + X1_SAVE_UMN_FLAGS, &value, sizeof(value));
}

/* The first SAVE_FLAGS_COUNT bytes of the game flags in the save block. */
static unsigned char *save_flags(void) {
    return x1_SaveData + X1_SAVE_FLAGS;
}

/*
 * Draws the font sheet as testfunc's packet did: a sprite with texture coordinates in texels
 * (PRIM 0x116), the depth test "greater" (TEST 0x70000) and the blend (Cs - Cd) As + Cd
 * (ALPHA 0x44) without the blend bit of the primitive, so opaque. TEX0 0x20070006A942B820 read
 * the kanji sheet of the font (texture block 0x3820, 4-bit texels with the palette at 0x3800,
 * which xglFontReloadTexture uploads), and the sprite showed its texels (0, 0) to (256, 128)
 * at (0x7A00, 0x8000) to (0x8A00, 0x8800) at the largest depth, with the color 0x80 in every
 * channel. The port draws the first sheet of the font's twin over the same rectangle.
 */
static void testfunc_draw(void *user) {
    ZrFrame *frame = x1_screen_frame();
    Zr2dVertex corners[2];
    ZrState state;
    ZrImage *image;
    int width;
    int height;

    (void)user;
    image = x1_font_twin_image(0);
    if (frame == 0 || image == 0 || x1_font_twin_sheets(&width, &height) <= 0)
        return;
    zr_state_default(&state);
    state.depth_test = ZR_DEPTH_GREATER;
    state.depth_write = 1;
    state.texture.kind = ZR_TEXTURE_IMAGE;
    state.texture.image = image;
    state.texture_function = ZR_TFX_MODULATE;
    state.texture_alpha = 1;
    zr_2d_set_state(frame, &state);
    x1_screen_vertex(&corners[0], 0x7A00, 0x8000, x1_screen_depth(0x40000000u), x1_screen_rgba(0x80, 0x80, 0x80, 0x80),
                     0.0f, 0.0f);
    x1_screen_vertex(&corners[1], 0x8A00, 0x8800, x1_screen_depth(0x40000000u), x1_screen_rgba(0x80, 0x80, 0x80, 0x80),
                     256.0f / (float)width, 128.0f / (float)height);
    zr_2d_sprite(frame, corners);
}

/* Shows the font sheet. No code of the original calls it. */
static __attribute__((unused)) void testfunc(void) {
    x1_nmlModelDirectDraw(1, testfunc_draw, 0);
}

/* Adds the two-byte characters of the scenario text that the nisui font table lacks,
 * then writes the table to nisuiHostPath. */
static void FontTestSub(void) {
    unsigned char *table = yajima_work();
    unsigned char *text;
    unsigned char *entry;
    unsigned char lead;
    unsigned char trail;
    int size;

    if (table == 0)
        return;
    if (x1_xglCdReadFile(x1_nisuiFontPath, table, 0, 0) > 0) {
        text = table + DEBUG_FONT_TEXT_OFFSET;
        size = x1_xglCdGetFileSize(x1_scenarioTextPath);
        x1_xglCdReadFile(x1_scenarioTextPath, text, 0, 0);
        text[size] = 0;
        text[size + 1] = 0;
        while (*text != 0) {
            lead = *text++;
            if (lead == '\n')
                continue;
            trail = *text++;
            if (lead <= 0xD0)
                continue;
            for (entry = table; *entry != 0; entry += 2) {
                if (entry[0] == lead && entry[1] == trail)
                    break;
            }
            if (*entry == 0) {
                entry[0] = lead;
                entry[1] = trail;
                entry[2] = 0;
                entry[3] = 0;
            }
        }
        entry = table;
        while (*entry != 0)
            ++entry;
        /* The original wrote the table to the developer's PC, which has no counterpart. */
        zlog_write(zlog_channel("x1"), ZLOG_INFO, "FontTestSub: %d bytes for %s (no PC file system, not written)",
                   (int)(entry - table), x1_nisuiHostPath);
    }
}

/* First font test page: sample strings, animated values and character grids. */
static void FontTestP0(void) {
    int i;
    int offset;
    unsigned char *table;

    if (PAD1.pressed & PAD_CIRCLE) {
        x1_xglFontLoad(0, 0);
    }
    if (PAD1.pressed & PAD_CROSS) {
        x1_xglFontLoad(1, 0);
    }
    if (PAD1.pressed & PAD_TRIANGLE) {
        FontTestSub();
    }
    x1_xglFontDebugPrintf(16, 16, x1_smallCharacterTestText);
    x1_xglFontDebugPrintf(16, 32, x1_test000Text);
    x1_xglFontDebugPrintf(16, 48, x1_test001Text);
    /* Bounce rate_2_004D9F60 between 0 and 128. */
    rate_2_004D9F60 += dir_3;
    if (rate_2_004D9F60 <= 0) {
        dir_3 = 1;
    }
    if (rate_2_004D9F60 >= 128) {
        dir_3 = -1;
    }
    test_1[3] = rate_2_004D9F60;
    test_1[1] = 68;
    test_1[2] = 0;
    /* The original flushed the data cache here so that the text bytes reached memory before
     * the font's transfer read them. */
    x1_xglFontDebugPrintf(16, 64, (char *)test_1);
    x1_xglFontDebugHex(0, 64, rate_2_004D9F60, 2);
    x1_xglFontDebugPrintf(48, 80, test_4);
    x1_xglFontDebugPrintf(16, 80, test_5);
    x1_xglFontDebugPrintf(20, 96, test1_6);
    x1_xglFontDebugPrintf(16, 99, test2_7);
    x1_xglFontPrint(0, 0, FONT_COLOR_WHITE, test_10);
    txt_11[1] = 32;
    txt_11[3] = 0;
    x1_xglFontPrint(0, 0, FONT_COLOR_WHITE, (char *)txt_11);
    /* Print each character of the four grid tables at its own offset. */
    table = xy3_12;
    for (i = 0, offset = 2; i < table[0]; i++, offset += 2) {
        txt_11[1] = table[offset] + 32;
        txt_11[3] = table[offset + 1] + 32;
        x1_xglFontPrint(0, 0, FONT_COLOR_WHITE, (char *)txt_11);
    }
    table = xy5_13;
    for (i = 0, offset = 2; i < table[0]; i++, offset += 2) {
        txt_11[1] = table[offset] + 32;
        txt_11[3] = table[offset + 1] + 64;
        x1_xglFontPrint(0, 0, FONT_COLOR_WHITE, (char *)txt_11);
    }
    table = xy7_14;
    for (i = 0, offset = 2; i < table[0]; i++, offset += 2) {
        txt_11[1] = table[offset] + 32;
        txt_11[3] = table[offset + 1] + 96;
        x1_xglFontPrint(0, 0, FONT_COLOR_WHITE, (char *)txt_11);
    }
    table = xy9_15;
    for (i = 0, offset = 2; i < table[0]; i++, offset += 2) {
        txt_11[1] = table[offset] + 32;
        txt_11[3] = table[offset + 1] + 128;
        x1_xglFontPrint(0, 0, FONT_COLOR_WHITE, (char *)txt_11);
    }
    /* Bounce rate_8 between 2 and 127. */
    rate_8 += dir_9;
    if (rate_8 < 2) {
        dir_9 = 1;
    }
    if (rate_8 >= 127) {
        dir_9 = -1;
    }
    x1_xglFontDebugHex(0, 128, rate_8, 2);
    x1_xglFontDebugPrintf(96, 32, test_16);
    x1_xglFontDebugPrintf(96, 48, test_17);
    x1_xglFontDebugPrintf(96, 64, test_18);
    x1_xglFontDebugPrintf(96, 80, test_19);
    x1_xglFontPrint(0, 0, 0x10000, init_20);
    x1_xglFontPrint(192, 192, 0x10000, x1_hesitationText);
    x1_xglFontDebugPrintf(96, 112, test_21);
    x1_xglFontDebugPrintf(96, 128, test_22);
    x1_xglFontDebugPrintf(96, 144, test_23);
    x1_xglFontDebugPrintf(96, 160, test_24);
    x1_xglFontDebugPrintf(96, 176, test_25);
}

/* Second font test page: the test strings test00_26 to test07_33. */
static void FontTestP1(void) {
    if (PAD1.pressed & PAD_CIRCLE) {
        x1_xglFontLoad(0, 0);
    }
    if (PAD1.pressed & PAD_CROSS) {
        x1_xglFontLoad(1, 0);
    }
    if (PAD1.pressed & PAD_TRIANGLE) {
        FontTestSub();
    }
    x1_xglFontDebugPrintf(16, 16, test00_26);
    x1_xglFontDebugPrintf(16, 28, test01_27);
    x1_xglFontDebugPrintf(16, 40, test02_28);
    x1_xglFontDebugPrintf(16, 52, test03_29);
    x1_xglFontDebugPrintf(16, 64, test04_30);
    x1_xglFontDebugPrintf(16, 76, test05_31);
    x1_xglFontDebugPrintf(16, 88, test06_32);
    x1_xglFontDebugPrintf(16, 100, test07_33);
}

/*
 * Draws one test line. The original's direct data (TestEnv_34) was a line strip of two
 * vertices (PRIM 2, no blending), the depth test "greater" (TEST 0x70000), the color
 * (192, 128, 128, 128) and both ends at the largest depth.
 */
static void FontTestLineDraw(void *user) {
    const FontTestLineRecord *line = user;
    ZrFrame *frame = x1_screen_frame();
    Zr2dVertex ends[2];
    ZrState state;
    uint32_t rgba = x1_screen_rgba(192, 128, 128, 128);

    if (frame == 0)
        return;
    zr_state_default(&state);
    state.depth_test = ZR_DEPTH_GREATER;
    state.depth_write = 1;
    zr_2d_set_state(frame, &state);
    x1_screen_vertex(&ends[0], line->x0, line->y, x1_screen_depth(0xFFFFFFFFu), rgba, 0.0f, 0.0f);
    x1_screen_vertex(&ends[1], line->x1, line->y, x1_screen_depth(0xFFFFFFFFu), rgba, 0.0f, 0.0f);
    zr_2d_lines(frame, ends, 2);
}

/* Sends a horizontal line from x0 to x0 + width * 16, on a row set by yIndex. */
static void FontTestLine(int xIndex, int yIndex, int width) {
    FontTestLineRecord *line = x1_nml_frame_alloc(sizeof(*line));

    if (line == 0)
        return;
    line->x0 = (xIndex * 0x10) + 0x6FF8;
    line->y = (yIndex * 0x10) + 0x71F7;
    line->x1 = line->x0 + (width * 0x10);
    x1_nmlModelDirectDraw(1, FontTestLineDraw, line);
}

/* Third font test page: left and right change width_35; test lines are drawn at that width and at each string's width.
 */
static void FontTestP2(void) {
    int character;

    x1_xglFontDebugPrintf(8, 8, x1_fontTestWidthFormat, width_35);
    if (PAD2.repeated & PAD_RIGHT) {
        width_35++;
    }
    if (PAD2.repeated & PAD_LEFT) {
        width_35--;
    }
    x1_xglFontPrint(64, 96, FONT_COLOR_WHITE, x1_fontTestEffectControl);
    test_36[3] = width_35 >> 8;
    test_36[4] = width_35;
    x1_xglFontPrintDirect(test_36);
    FontTestLine(64, 94, width_35);
    x1_xglFontPrint(64, 96, FONT_COLOR_WHITE, test0_37);
    FontTestLine(64, 96, x1_xglFontGetStringWidth(test0_37));
    x1_xglFontPrint(64, 256, FONT_COLOR_WHITE, test1_38);
    FontTestLine(64, 256, x1_xglFontGetStringWidth(test1_38));
    x1_xglFontPrint(64, 288, FONT_COLOR_WHITE, test2_39);
    FontTestLine(64, 288, x1_xglFontGetStringWidth(test2_39));
    x1_xglFontPrint(64, 320, FONT_COLOR_WHITE, test3_40);
    FontTestLine(64, 320, x1_xglFontGetStringWidth(test3_40));
    x1_xglFontPrint(64, 352, FONT_COLOR_WHITE, test4_41);
    FontTestLine(64, 352, x1_xglFontGetStringWidth(test4_41));
    x1_xglFontPrint(64, 96, FONT_COLOR_WHITE, x1_fontTestSpacingControl);
    if (PAD1.pressed & PAD_CIRCLE) {
        for (character = 0; character < 64; character++) {
            printf(x1_characterSizeFormat, character, x1_xglFontGetProportionalSize(character));
        }
    }
}

/* Font test loop: left and right on the pad switch the page until the exit combo is held. */
static void FontTest(void) {
    int page = 0;

    x1_GameSnapShotNumber(1);
    while ((PAD1.button_state & PAD_EXIT_COMBO) != PAD_EXIT_COMBO) {
        if (PAD1.pressed & PAD_RIGHT) {
            ++page;
        }
        if (PAD1.pressed & PAD_LEFT) {
            --page;
        }
        switch (page) {
        default: page = 0;
        case 0: FontTestP0(); break;
        case 1: FontTestP1(); break;
        case -1: page = 2;
        case 2: FontTestP2(); break;
        }
        x1_GameSnapShotCheck();
        x1_xglSleep();
    }
}

/*
 * Draws the rectangle of UmlDispTestSub. The original's direct data (TestEnv_42) set the depth
 * test "greater" (TEST 0x70000) and the blend (Cs - Cd) As + Cd (ALPHA 0x44), then gave the
 * color (0, 0, 0x20, 0x80) and two corners, without a primitive of its own: it drew with the
 * primitive the packet had before, a sprite for two corners. With the alpha 0x80 the blend
 * gives the color itself, so the rectangle is opaque either way.
 */
static void UmlDispRectDraw(void *user) {
    const UmlDispRectRecord *rect = user;
    ZrFrame *frame = x1_screen_frame();
    Zr2dVertex corners[2];
    ZrState state;
    uint32_t rgba = x1_screen_rgba(0, 0, 0x20, 0x80);

    if (frame == 0)
        return;
    zr_state_default(&state);
    state.blend = ZR_BLEND_NORMAL;
    state.depth_test = ZR_DEPTH_GREATER;
    state.depth_write = 1;
    zr_2d_set_state(frame, &state);
    x1_screen_vertex(&corners[0], rect->x0, rect->y0, x1_screen_depth(rect->z), rgba, 0.0f, 0.0f);
    x1_screen_vertex(&corners[1], rect->x1, rect->y1, x1_screen_depth(rect->z), rgba, 0.0f, 0.0f);
    zr_2d_sprite(frame, corners);
}

/* Draws a dark blue rectangle over the render rectangle of a page view, one step in front of
 * its depth. No code of the original calls it. */
static __attribute__((unused)) void UmlDispTestSub(const TyaUmlDispParam *param) {
    UmlDispRectRecord *rect = x1_nml_frame_alloc(sizeof(*rect));

    if (rect == 0)
        return;
    rect->x0 = param->render_x * 0x10;
    rect->y0 = param->render_y * 0x10;
    rect->x1 = (param->render_x + param->render_width) * 0x10;
    rect->y1 = (param->render_y + param->render_height) * 0x10;
    rect->z = (uint32_t)(param->color - 1);
    x1_nmlModelDirectDraw(1, UmlDispRectDraw, rect);
}

/*
 * UML display test. The file list selects a number (triangle dumps the UMN header
 * records); circle opens the selected file's detail view, which scrolls and draws it.
 */
static void UmlDispTest(void) {
    TyaUmlDispParam param;
    int detail = 0;
    int number = 0;
    UmlHeaderRecord *record;
    unsigned char *text;
    int id;
    int size;
    unsigned char character;
    int delta;
    short step;
    unsigned char *work = yajima_work();

    if (work == 0)
        return;
    x1_xglCdLoadOverlay(OVERLAY_OV02);
    x1_tyaUmlDispInit2(work);
    x1_xglFontLoad(1, 0);
    umn_flags_set(0);
    x1_tyaUmlDispParamReset(&param, 0);
    param.resource_id = 0;
    param.render_x = 1808;
    param.render_y = 1856;
    param.render_width = 480;
    param.render_height = 400;
    x1_xglSleep();
    while ((PAD1.button_state & PAD_EXIT_COMBO) != PAD_EXIT_COMBO) {
        x1_xglFontDebugPrintf(0, 0, x1_umlDispFormat, number);
        if (detail == 0) {
            /* File list: dump the header records on triangle, toggle flags on R1 and R2. */
            if (PAD1.pressed & PAD_TRIANGLE) {
                record = (UmlHeaderRecord *)work;
                x1_xglCdReadFile(x1_umnHeaderPath, record, 0, 0);
                size = record->size;
                if (size != 0) {
                    do {
                        id = record->id;
                        text = record->text;
                        while ((character = *text) != 0) {
                            if (character < 32) {
                                text += x1_xglFontGetSPcodeSize(character, text);
                            }
                            text++;
                        }
                        printf(x1_umnRecordFormat, id, record->text, text + 1);
                        record = (UmlHeaderRecord *)((unsigned char *)record + size + 4);
                        size = record->size;
                    } while (size != 0);
                }
            }
            if (PAD1.pressed & PAD_R1) {
                umn_flags_set(umn_flags_get() ^ UMN_FLAG_SHAKE_OFF);
            }
            if (PAD1.pressed & PAD_R2) {
                umn_flags_set(umn_flags_get() ^ 0x20);
            }
            x1_xglFontDebugPrintf(16, 40, x1_umlBitsFormat, (umn_flags_get() >> 4) & 1, (umn_flags_get() >> 5) & 1);
            x1_xglFontDebugPrintf(16, 16, x1_fileSelectFormat, number);
            delta = 0;
            if (PAD1.repeated & PAD_UP) {
                delta = -1;
            }
            if (PAD1.repeated & PAD_LEFT) {
                delta = -1;
            }
            if (PAD1.repeated & PAD_DOWN) {
                delta = 1;
            }
            if (PAD1.repeated & PAD_RIGHT) {
                delta = 1;
            }
            if (PAD1.buttons & PAD_SQUARE) {
                delta *= UML_FILE_FAST_STEP;
            }
            number = (number + delta + UML_FILE_COUNT) % UML_FILE_COUNT;
            if (PAD1.pressed & PAD_CIRCLE) {
                param.resource_id = number;
                detail = 1;
                param.clip_x = 0;
                param.clip_y = 0;
            }
        } else {
            /* Detail view: scroll with the pad, then draw the file. */
            if (PAD1.repeated & PAD_UP) {
                param.clip_y -= UML_SCROLL_STEP;
            }
            if (PAD1.repeated & PAD_DOWN) {
                param.clip_y += UML_SCROLL_STEP;
            }
            if (PAD1.repeated & PAD_LEFT) {
                param.clip_x -= UML_SCROLL_STEP;
            }
            if (PAD1.repeated & PAD_RIGHT) {
                param.clip_x += UML_SCROLL_STEP;
            }
            if (PAD1.pressed & PAD_CROSS) {
                detail = 0;
            }
            /* Square scrolls smoothly to the first "@*" mark of the page, when it has one. */
            if (param.mark_count != 0) {
                if (PAD1.pressed & PAD_SQUARE) {
                    param.render_scrolling = 1;
                }
                if (param.render_scrolling != 0) {
                    step = param.marks[0] - param.clip_y;
                    if (step == 0) {
                        param.render_scrolling = 0;
                    } else {
                        if ((unsigned short)step < 4) {
                            step = 4;
                        }
                        param.clip_y += step >> 2;
                    }
                }
            }
            x1_xglFontDebugPrintf(0, 8, x1_scrollPositionFormat, param.clip_x, param.clip_y, param.resource_id,
                                  param.bufferUsed);
            x1_tyaUmlDispMain(&param);
        }
        x1_xglSleep();
    }
}

/* Database browser test: runs tyaUmlDatabaseMain until the exit combo is held or it returns nonzero. */
static void DatabaseTest(void) {
    WindowDX window;
    MenuTopMenuPanel menu;
    ECursolMainData cursor_a;
    ECursolMainData cursor_b;
    TyaUmlDatabase param;
    int flag;
    unsigned char *work = yajima_work();

    if (work == 0)
        return;
    memset(&window, 0, sizeof(window));
    memset(&menu, 0, sizeof(menu));
    memset(&cursor_a, 0, sizeof(cursor_a));
    memset(&cursor_b, 0, sizeof(cursor_b));
    memset(&param, 0, sizeof(param));
    x1_xglCdLoadOverlay(OVERLAY_OV02);
    x1_tyaUmlDispInit2(work);
    x1_WindowTexLoad(work + DEBUG_UML_WINDOW_TEX_1_OFFSET, 1);
    x1_WindowTexLoad(work + DEBUG_UML_WINDOW_TEX_2_OFFSET, 2);
    x1_xglFontLoad(1, 0);
    x1_xglFlagsInitial();
    x1_tyaUmlDispParamReset(&param.display, 0);
    param.menu = &menu;
    param.cursorA = &cursor_a;
    param.cursorB = &cursor_b;
    param.display.render_x = 1800;
    param.display.render_y = 1856;
    param.display.render_width = 496;
    param.display.render_height = 360;
    param.window = &window;
    param.state = 0;
    for (flag = 0; flag < 500; flag++) {
        if (PAD1.buttons & PAD_R1) {
            if (x1_xglSRand() & 1) {
                x1_xglFlagsSet(flag, 1, 1);
            }
        } else {
            x1_xglFlagsSet(flag, 1, 1);
        }
    }
    x1_xglSoundLoadRequestSmd(x1_umnModeSoundName, work);
    x1_xglSleep();
    while ((PAD1.button_state & PAD_EXIT_COMBO) != PAD_EXIT_COMBO) {
        x1_xglFontDebugPrintf(0, 0, x1_databaseLabel);
        if (x1_tyaUmlDatabaseMain(&param) != 0) {
            break;
        }
        x1_xglFontDebugPrintf(80, 0, x1_databaseIndexFormat, param.fileIndex, param.foundCount);
        x1_endPrintExtFunc(0, END_PRINT_CMD_EXT_BASE + END_PRINT_EXT_FLUSH, 0);
        x1_xglSleep();
    }
    x1_xglSoundLoadRequestSmd(0, 0);
}

/* Movie player test: up and down select a movie from name_43, and circle plays it. */
static void XenoMovieCheck(void) {
    char path[256];
    int index = 0;

    /* The original gave the resource area the scratch memory at 0x01000000: the port's
     * resource area has its own memory and takes only the size. */
    x1_GameResourceInit(0, DEBUG_BUFFER_SIZE);
    x1_xglFontLoad(0, 0);
    while ((PAD1.button_state & PAD_EXIT_COMBO) != PAD_EXIT_COMBO) {
        x1_xglFontDebugPrintf(0, 0, x1_moviePlaybackHelpText, name_43[index]);
        if (PAD1.repeated & PAD_UP) {
            --index;
        }
        if (PAD1.repeated & PAD_DOWN) {
            ++index;
        }
        if (index < 0) {
            index = MOVIE_NAME_COUNT - 1;
        }
        if (index >= MOVIE_NAME_COUNT) {
            index = 0;
        }
        if (PAD1.pressed & PAD_CIRCLE) {
            x1_xglRenderClearColor(CLEAR_COLOR_BLACK);
            do {
                x1_xglSleep();
            } while (!(PAD1.pressed & PAD_CIRCLE));
            sprintf(path, x1_movieFilePathFormat, name_43[index]);
            x1_GameMpeg2Play(path, 0);
            x1_xglRenderClearFrame();
            do {
                x1_xglSleep();
            } while (!(PAD1.pressed & PAD_CIRCLE));
            x1_xglRenderClearColor(CLEAR_COLOR_MENU);
        }
        x1_xglSleep();
    }
    x1_xglFontLoad(1, 0);
}

/* ---- The hard disk device ----
 *
 * The console's device functions that the hard disk test called (device control, format,
 * open, partition control, mount, unmount, folder creation, status change, write and close on
 * the hdd0: and pfs: devices). The port has no hard disk (main/xgl_hdd.c answers as a console
 * whose disk is not connected), so the status query gives that answer and every other
 * operation reports that it has no counterpart and fails with "no such device". */

static int HddDeviceStatus(void) {
    return HDD_STATUS_NOT_CONNECTED;
}

static int HddDeviceCall(const char *operation, const char *target) {
    zlog_write(zlog_channel("x1"), ZLOG_WARN,
               "YajimaTest: %s of %s has no counterpart in the port (no hard disk device)", operation,
               target != 0 ? target : "the device");
    return HDD_ERROR_NO_DEVICE;
}

/* Formats the hdd device, then the pfs common partition. */
static void HddTestFormat(void) {
    int status;

    printf(hdd_format_start_message);
    status = HddDeviceCall("format", hdd_device);
    printf(hdd_format_result_format, status);
    /* The original gave the pfs format the zone size PFS_ZONE_SIZE. */
    status = HddDeviceCall("format", hdd_common_device);
    printf(hdd_pfs_format_result_format, status);
}

/* Closes all pfs partitions, then turns the HDD device off. */
static void HddTestShutdown(void) {
    printf(hdd_shutdown_message);
    HddDeviceCall("close all", pfs_device_name);
    HddDeviceCall("power off", hdd_device_name);
}

/* Opens hdd_full_path and adds sub-partitions of hdd_partition_size until the device reports an error. */
static void HddTestHddFull(void) {
    int handle;
    int status;
    int subcommand;

    handle = HddDeviceCall("create", hdd_full_path);
    printf(hdd_create_partition_format, handle);
    for (subcommand = 0;; subcommand++) {
        status = HddDeviceCall("add sub-partition", hdd_partition_size);
        printf(hdd_subcommand_format, subcommand, status);
        if (status < 0) {
            break;
        }
    }
    status = HddDeviceCall("close", hdd_full_path);
    printf(hdd_close_result_format, status);
}

/* Mounts the common partition at hdd_mount_point. */
static void HddTestMountCommon(void) {
    int status;

    status = HddDeviceCall("mount", hdd_common_device);
    printf(hdd_mount_result_format, status);
}

/* Unmounts hdd_mount_point. */
static void HddTestUnmountCommon(void) {
    int status;

    status = HddDeviceCall("unmount", hdd_mount_point);
    printf(hdd_unmount_result_format, status);
}

/* Creates the Your Saves directory, then prints the zone size and free zones of the mount point. */
static void HddTestMakeYourSaves(void) {
    int zone_size;
    int zone_free;

    zone_size = HddDeviceCall("mkdir", hdd_your_saves_directory);
    printf(hdd_mkdir_result_format, zone_size);
    zone_size = HddDeviceCall("zone size", hdd_mount_point);
    zone_free = HddDeviceCall("free zones", hdd_mount_point);
    printf(hdd_zone_size_format, zone_size);
    printf(hdd_zone_free_format, zone_free);
}

/* Mounts, creates 1024 numbered folders with their attribute set, then unmounts. Stops at the first failure. */
static void HddTest1024Save(void) {
    int status;
    int folder_number;
    int tens;
    int hundreds;
    int thousands;

    HddTestMountCommon();
    HddTestMakeYourSaves();
    for (folder_number = 0; folder_number < HDD_TEST_SAVE_FOLDER_COUNT;) {
        tens = folder_number / 10;
        hdd_1024_directory_name[20] = (folder_number % 10) + '0';
        hundreds = tens / 10;
        hdd_1024_directory_name[19] = (tens % 10) + '0';
        thousands = hundreds / 10;
        hdd_1024_directory_name[18] = (hundreds % 10) + '0';
        hdd_1024_directory_name[17] = (thousands % 10) + '0';
        status = HddDeviceCall("mkdir", hdd_1024_directory_name);
        if ((folder_number++ & HDD_TEST_PRINT_INTERVAL_MASK) == 0) {
            printf(hdd_mkdir_status_format, hdd_1024_directory_name, status);
        }
        if (status < 0) {
            printf(hdd_mkdir_status_format, hdd_1024_directory_name, status);
            break;
        }
        /* The original set the attribute word of the folder's status record to 0xc4a7. */
        status = HddDeviceCall("chstat", hdd_1024_directory_name);
        if (status < 0) {
            printf(hdd_chstat_failure_format, status);
            break;
        }
    }
    HddTestUnmountCommon();
}

/* Mounts, creates 256 numbered folders (stopping at the first failure), then unmounts. */
static void HddTestDummyFolder(void) {
    int folder_number;
    int tens;
    int hundreds;
    int mkdir_status;

    HddTestMountCommon();
    for (folder_number = 0; folder_number < HDD_TEST_DUMMY_FOLDER_COUNT; ++folder_number) {
        tens = folder_number / 10;
        hdd_dummy_folder_name[8] = (folder_number % 10) + '0';
        hundreds = tens / 10;
        hdd_dummy_folder_name[7] = (tens % 10) + '0';
        hdd_dummy_folder_name[6] = (hundreds % 10) + '0';
        mkdir_status = HddDeviceCall("mkdir", hdd_dummy_folder_name);
        printf(hdd_mkdir_status_format, hdd_dummy_folder_name, mkdir_status);
        if (mkdir_status < 0) {
            break;
        }
    }
    HddTestUnmountCommon();
}

/* Fills the free zones of the mount point with a dummy file, written in chunks from the scratch memory. */
static void HddTestDummySave(void) {
    int zone_size;
    int chunk_size;
    int remaining;
    int write_size;
    int counter;
    int handle;
    int wrote;
    int mkdir_status;
    int close_status;

    HddTestMountCommon();
    zone_size = HddDeviceCall("zone size", hdd_mount_point);
    remaining = HddDeviceCall("free zones", hdd_mount_point) - HDD_DUMMY_RESERVED_ZONES;
    chunk_size = zone_size != 0 ? DEBUG_BUFFER_SIZE / zone_size : 0;
    printf(zoneStatusFormat, remaining, zone_size);
    printf(chunkStepFormat, chunk_size);
    mkdir_status = HddDeviceCall("mkdir", dummySaveFolderPath);
    printf(mkdirStatusFormat, mkdir_status);
    handle = HddDeviceCall("create", dummySaveFilePath);
    printf(openHandleFormat, handle);

    counter = 0;
    for (;;) {
        if (remaining <= 0) {
            break;
        }
        if (chunk_size < remaining) {
            write_size = chunk_size * zone_size;
            remaining -= chunk_size;
        } else {
            write_size = remaining * zone_size;
            remaining = 0;
        }
        (void)write_size;
        wrote = HddDeviceCall("write", dummySaveFilePath);
        printf(counterWroteFormat, counter, wrote);
        counter++;
        if (wrote < 0) {
            break;
        }
    }

    close_status = HddDeviceCall("close", dummySaveFilePath);
    printf(hdd_close_result_format, close_status);
    HddTestUnmountCommon();
}

static void HddTestMakeYS(void) {
    HddTestMountCommon();
    HddTestMakeYourSaves();
    HddTestUnmountCommon();
}

/* HDD test menu: checks the HDD status, then runs the selected hdd_test_menu action until the exit combo. */
static void HddTest(void) {
    int status;
    int menu_count;
    int selection;
    int row;
    const char *use_title;

    status = HddDeviceStatus();
    printf(hdd_status_format, status);
    if ((unsigned int)status >= 2) {
        printf(hdd_status_error_format, status);
        return;
    }

    for (menu_count = 0; hdd_test_menu[menu_count].label != 0; menu_count++) {
    }
    selection = 0;
    printf(hdd_free_format, x1_xglHddMcGetFree());

    while ((PAD1.button_state & PAD_EXIT_COMBO) != PAD_EXIT_COMBO) {
        int item;

        x1_xglFontDebugPrintf(0, 0, hdd_test_title);
        if (PAD1.repeated & PAD_UP) {
            selection--;
        }
        if (PAD1.repeated & PAD_DOWN) {
            selection++;
        }
        if (selection < 0) {
            selection = menu_count - 1;
        }
        if (selection >= menu_count) {
            selection = 0;
        }
        if ((PAD1.pressed & PAD_CIRCLE) && hdd_test_menu[selection].action != 0) {
            hdd_test_menu[selection].action();
        }

        if (x1_xglHddActivate(-1)) {
            use_title = hdd_use_title;
        } else {
            use_title = hdd_no_use_title;
        }
        x1_xglFontDebugPrintf(16, 16, use_title);

        row = 32;
        for (item = 0; item < menu_count; item++) {
            if (item == selection) {
                x1_xglFontDebugPrintf(8, row, menu_cursor);
            }
            x1_xglFontDebugPrintf(16, row, hdd_test_menu[item].label);
            row += 8;
        }
        x1_xglSleep();
    }
}

static const char *mt_GetPortName(int port) {
    return name_47[port];
}

/*
 * Memory card and HDD test: a state machine over the card ports and the HDD.
 * Each state draws its screen and handles the pad; the states are listed in
 * MemcardTestState.
 */
static void MemcardTest(void) {
    unsigned short port_status[2];
    unsigned int status_word;
    MemcardTestWork work = {0, 0, 0};
    McRequestArguments list_request;
    McRequestArguments load_request;
    McRequestArguments check_request;
    McRequestArguments create_request;
    char progress[32];
    McRequestArguments save_request;
    struct HddExistRequest hdd_list_request;
    struct HddLoadRequest hdd_load_request;
    struct HddExistRequest hdd_check_request;
    struct HddCheckState hdd_create_request;
    struct HddSaveRequest hdd_save_request;
    int sync_command;
    int sync_result;
    unsigned char *scratch = yajima_work();
    struct HddTransferInfo *carddata;
    unsigned char *found;
    const char *name;
    char *bar;
    unsigned char *flags;
    unsigned char *shown_flags;
    int port;
    int hdd;
    int state;
    int dir;
    int menu_step;
    int save_file_step;
    int hdd_menu_step;
    int hdd_file_step;
    int done;
    int i;

    if (scratch == 0)
        return;
    carddata = (struct HddTransferInfo *)(scratch + MC_CARDDATA_OFFSET);
    found = scratch;
    memset(&list_request, 0, sizeof(list_request));
    memset(&load_request, 0, sizeof(load_request));
    memset(&check_request, 0, sizeof(check_request));
    memset(&create_request, 0, sizeof(create_request));
    memset(&save_request, 0, sizeof(save_request));
    memset(&hdd_list_request, 0, sizeof(hdd_list_request));
    memset(&hdd_load_request, 0, sizeof(hdd_load_request));
    memset(&hdd_check_request, 0, sizeof(hdd_check_request));
    memset(&hdd_create_request, 0, sizeof(hdd_create_request));
    memset(&hdd_save_request, 0, sizeof(hdd_save_request));
    port = -1;
    hdd = -99;
    state = MCTEST_STATE_INIT;
    printf("carddata:%p\n", (void *)carddata);
    x1_xglCdReadFile("data\\carddata.new", carddata, 0, 0);
    x1_xglMcSetMapName((const unsigned char *)MC_MAP_NAME_ENCEPHALON, (const unsigned char *)MC_MAP_NAME_SIMULATOR);
    /* The original printed the size under the development kit's name of the icon record. */
    printf("sizeof(McIconSys):%d\n", MC_ICON_SYS_SIZE);
    printf("sizeof(sSaveData):%d\n", SAVE_DATA_SIZE);
    printf("sizeof(carddata):%d\n", carddata->end - carddata->begin);

    while ((PAD1.button_state & PAD_EXIT_COMBO) != PAD_EXIT_COMBO) {
        x1_xglFontDebugPrintf(0, 0, MC_TEXT_TITLE);
        /* xglMcMain returns both ports' status halfwords as one word, port 1 in the low half. */
        status_word = (unsigned int)x1_xglMcMain();
        port_status[0] = (unsigned short)(status_word & 0xFFFF);
        port_status[1] = (unsigned short)(status_word >> 16);
        x1_xglFontDebugPrintf(64, 0, "%4x %4x", port_status[0], port_status[1]);
        /* A card port whose status is neither ready nor busy returns the test to INIT. */
        if (port >= 0 && port < MC_PORT_HDD) {
            if (port_status[port] != MC_PORT_READY && port_status[port] != MC_PORT_BUSY) {
                state = MCTEST_STATE_INIT;
            }
        }
        x1_xglFontDebugPrintf(0, 16, "%2x", state);

        /* Each case draws one screen and handles its pad input. */
        switch (state) {
        case MCTEST_STATE_INIT:
            state = MCTEST_STATE_SELECT_PORT;
            hdd = x1_xglHddCheck();
            /* fall through */
        case MCTEST_STATE_SELECT_PORT:
            x1_xglFontDebugPrintf(0, 32, MC_TEXT_SELECT_PORT);
            name = mt_GetPortName(0);
            if (port_status[0] == MC_PORT_READY) {
                x1_xglFontDebugPrintf(16, 48, "%s", name);
            } else {
                /* Text: {color #202020}%s */
                x1_xglFontDebugPrintf(16, 48, "\x0C   %s", name);
            }
            name = mt_GetPortName(1);
            if (port_status[1] == MC_PORT_READY) {
                x1_xglFontDebugPrintf(16, 64, "%s", name);
            } else {
                /* Text: {color #202020}%s */
                x1_xglFontDebugPrintf(16, 64, "\x0C   %s", name);
            }
            name = mt_GetPortName(2);
            if (hdd == 0) {
                x1_xglFontDebugPrintf(16, 80, "%s", name);
            } else {
                /* Text: {color #202020}%s */
                x1_xglFontDebugPrintf(16, 80, "\x0C   %s", name);
            }
            if (port_status[0] == MC_PORT_READY || port_status[1] == MC_PORT_READY || hdd == 0) {
                dir = 0;
                if (PAD1.pressed & PAD_UP) {
                    dir = -1;
                }
                if (PAD1.pressed & PAD_DOWN) {
                    dir = 1;
                }
                if (dir != 0) {
                    work.result += dir;
                } else {
                    dir = 1;
                }
                for (;;) {
                    work.result = (work.result + MC_PORT_COUNT) % MC_PORT_COUNT;
                    if ((port_status[0] != MC_PORT_READY && work.result == 0) ||
                        (port_status[1] != MC_PORT_READY && work.result == 1) ||
                        (hdd < 0 && work.result == MC_PORT_HDD)) {
                        work.result += dir;
                    } else {
                        break;
                    }
                }
            } else {
                work.result = -1;
            }
            if (work.result != -1 && (PAD1.pressed & PAD_CIRCLE)) {
                if (work.result == MC_PORT_HDD) {
                    port = MC_PORT_HDD;
                    state = MCTEST_STATE_HDD_MENU_INIT;
                } else {
                    port = work.result;
                    state = MCTEST_STATE_MENU_INIT;
                }
            }
            x1_xglFontDebugPrintf(8, work.result * 16 + 48, menu_cursor);
            break;

        case MCTEST_STATE_MENU_INIT:
            work.result = 0;
            state = MCTEST_STATE_MENU;
            /* fall through */
        case MCTEST_STATE_MENU:
            x1_xglFontDebugPrintf(0, 32, "%s", mt_GetPortName(port));
            x1_xglFontDebugPrintf(16, 48, MC_TEXT_LOAD);
            x1_xglFontDebugPrintf(16, 64, MC_TEXT_SAVE);
            x1_xglFontDebugPrintf(16, 80, MC_TEXT_FORMAT);
            x1_xglFontDebugPrintf(16, 96, MC_TEXT_UNFORMAT);
            menu_step = (PAD1.pressed & PAD_UP) ? -1 : 0;
            if (PAD1.pressed & PAD_DOWN) {
                menu_step = 1;
            }
            if (menu_step != 0) {
                work.result = (work.result + menu_step + MC_MENU_ITEM_COUNT) % MC_MENU_ITEM_COUNT;
            }
            x1_xglFontDebugPrintf(8, work.result * 16 + 48, menu_cursor);
            if (PAD1.pressed & PAD_CIRCLE) {
                static unsigned char tbl_48[4] = {MCTEST_STATE_LOAD_LIST, MCTEST_STATE_SAVE_QUERY_FREE,
                                                  MCTEST_STATE_FORMAT_INIT, MCTEST_STATE_UNFORMAT_INIT};

                if (PAD1.buttons & PAD_R1) {
                    state = MCTEST_STATE_INIT;
                    /* The original waited here for the card library's pending command and
                     * printed its number and result. The port's card requests
                     * complete inside xglMcMain, so none is pending: 0 and 0. */
                    sync_command = 0;
                    sync_result = 0;
                    printf("%d %d\n", sync_command, sync_result);
                    x1_xglMcEasySave("/BISLPS-99999Dummy", scratch, MC_EASY_SAVE_DUMMY_SIZE);
                } else {
                    state = tbl_48[work.result];
                }
            }
            if (PAD1.pressed & PAD_CROSS) {
                state = MCTEST_STATE_INIT;
            }
            break;

        /* Load flow: list the card, pick a file, then read it into SaveData. */
        case MCTEST_STATE_LOAD_LIST:
            list_request.slot = -1;
            list_request.buffer = found;
            x1_xglMcRequest(port, MC_REQ_EXIST, &list_request, &work.result);
            state = MCTEST_STATE_LOAD_CHECKING;
            break;

        case MCTEST_STATE_LOAD_CHECKING:
            x1_xglFontDebugPrintf(0, 32, MC_TEXT_LOAD_CHECKING);
            if (port_status[port] != MC_PORT_BUSY) {
                state = MCTEST_STATE_LOAD_NO_FILE;
                if (work.result >= 0) {
                    work.file = 0;
                    state = MCTEST_STATE_LOAD_SELECT;
                }
            }
            break;

        case MCTEST_STATE_LOAD_NO_FILE:
            x1_xglFontDebugPrintf(0, 32, MC_TEXT_LOAD_NO_FILE, work.file);
            if (PAD1.pressed & PAD_CIRCLE) {
                state = MCTEST_STATE_MENU_INIT;
            }
            break;

        case MCTEST_STATE_LOAD_SELECT:
            x1_xglFontDebugPrintf(0, 32, MC_TEXT_LOAD);
            dir = 0;
            if (PAD1.repeated & PAD_LEFT) {
                dir = -1;
            }
            if (PAD1.repeated & PAD_RIGHT) {
                dir = 1;
            }
            if (dir != 0) {
                work.file = (work.file + dir + MC_SAVE_FILE_COUNT) % MC_SAVE_FILE_COUNT;
            }
            x1_xglFontDebugPrintf(16, 48, MC_TEXT_FILE_OF_99, work.file);
            if (found[work.file] == 0) {
                x1_xglFontDebugPrintf(16, 64, MC_TEXT_FILE_ABSENT);
            } else {
                x1_xglFontDebugPrintf(16, 64, MC_TEXT_FILE_PRESENT);
            }
            if ((PAD1.pressed & PAD_CIRCLE) && found[work.file] != 0) {
                load_request.slot = work.file;
                load_request.buffer = x1_SaveData;
                load_request.size = SAVE_DATA_SIZE;
                state = MCTEST_STATE_LOAD_READING;
                x1_xglMcRequest(port, MC_REQ_LOAD, &load_request, &work.result);
            }
            if (PAD1.pressed & PAD_CROSS) {
                state = MCTEST_STATE_MENU_INIT;
            }
            break;

        case MCTEST_STATE_LOAD_READING:
            x1_xglFontDebugPrintf(0, 32, MC_TEXT_LOAD_READING, work.file);
            if (port_status[port] != MC_PORT_BUSY) {
                state = MCTEST_STATE_MENU_INIT;
            }
            break;

        /* Save flow: query free space, pick a file, check it, then create or overwrite it and write. */
        case MCTEST_STATE_SAVE_QUERY_FREE:
            x1_xglMcRequest(port, MC_REQ_FREE_SPACE, 0, &work.result);
            state = MCTEST_STATE_SAVE_CHECKING_FREE;
            work.check = 0;
            break;

        case MCTEST_STATE_SAVE_CHECKING_FREE:
            x1_xglFontDebugPrintf(0, 32, MC_TEXT_SAVE_CHECKING_FREE);
            if (port_status[port] != MC_PORT_BUSY) {
                work.file = 0;
                state = MCTEST_STATE_SAVE_SELECT_FILE;
            }
            break;

        case MCTEST_STATE_SAVE_SELECT_FILE:
            x1_xglFontDebugPrintf(0, 32, MC_TEXT_SAVE_FREE, work.result);
            save_file_step = (PAD1.repeated & PAD_LEFT) ? -1 : 0;
            if (PAD1.repeated & PAD_RIGHT) {
                save_file_step = 1;
            }
            if (save_file_step != 0) {
                work.file = (work.file + save_file_step + MC_SAVE_FILE_COUNT) % MC_SAVE_FILE_COUNT;
            }
            x1_xglFontDebugPrintf(16, 48, MC_TEXT_FILE_NUMBER, work.file);
            if (PAD1.pressed & PAD_CIRCLE) {
                check_request.slot = work.file;
                x1_xglMcRequest(port, MC_REQ_EXIST, &check_request, &work.check);
                state = MCTEST_STATE_SAVE_CHECKING_FILE;
            }
            if (PAD1.pressed & PAD_CROSS) {
                state = MCTEST_STATE_MENU_INIT;
            }
            break;

        case MCTEST_STATE_SAVE_CREATE_CONFIRM:
            x1_xglFontDebugPrintf(0, 32, MC_TEXT_SAVE_FREE, work.result);
            x1_xglFontDebugPrintf(16, 48, MC_TEXT_CREATE_CONFIRM);
            if (PAD1.pressed & PAD_CIRCLE) {
                create_request.slot = work.file;
                create_request.buffer = carddata;
                x1_xglMcRequest(port, MC_REQ_CREATE, &create_request, &work.result);
                state = MCTEST_STATE_SAVE_CREATING;
            }
            if (PAD1.pressed & PAD_CROSS) {
                state = MCTEST_STATE_MENU_INIT;
            }
            break;

        case MCTEST_STATE_SAVE_CREATING:
            x1_xglFontDebugPrintf(0, 32, MC_TEXT_SAVE_CREATING);
            bar = progress;
            for (done = 0; done < work.result && done < MC_CREATE_PROGRESS_STEPS; done++) {
                *bar++ = '*';
            }
            for (; done < MC_CREATE_PROGRESS_STEPS; done++) {
                *bar++ = '.';
            }
            *bar = '\0';
            x1_xglFontDebugPrintf(16, 48, progress);
            if (port_status[port] != MC_PORT_BUSY) {
                state = MCTEST_STATE_SAVE_START;
            }
            break;

        case MCTEST_STATE_SAVE_CHECKING_FILE:
            x1_xglFontDebugPrintf(0, 32, MC_TEXT_SAVE_CHECKING_FILE, work.file);
            if (port_status[port] != MC_PORT_BUSY) {
                state = MCTEST_STATE_SAVE_CREATE_CONFIRM;
            }
            break;

        case MCTEST_STATE_SAVE_OVERWRITE_CONFIRM:
            x1_xglFontDebugPrintf(0, 32, MC_TEXT_SAVE_FILE, work.file);
            x1_xglFontDebugPrintf(16, 48, MC_TEXT_OVERWRITE_CONFIRM);
            if (PAD1.pressed & PAD_CIRCLE) {
                state = MCTEST_STATE_SAVE_START;
            }
            if (PAD1.pressed & PAD_CROSS) {
                state = MCTEST_STATE_MENU_INIT;
            }
            break;

        case MCTEST_STATE_SAVE_START:
            save_request.slot = work.file;
            save_request.buffer = x1_SaveData;
            save_request.size = SAVE_DATA_SIZE;
            state = MCTEST_STATE_SAVE_WRITING;
            x1_xglMcRequest(port, MC_REQ_SAVE, &save_request, &work.result);
            break;

        case MCTEST_STATE_SAVE_WRITING:
            x1_xglFontDebugPrintf(0, 32, MC_TEXT_SAVE_WRITING, work.file);
            if (port_status[port] != MC_PORT_BUSY) {
                state = MCTEST_STATE_MENU_INIT;
            }
            break;

        /* Format and unformat flows: confirm, run the card request, then report the result. */
        case MCTEST_STATE_FORMAT_INIT:
            state = MCTEST_STATE_FORMAT_CONFIRM;
            /* fall through */
        case MCTEST_STATE_FORMAT_CONFIRM:
            x1_xglFontDebugPrintf(0, 32, MC_TEXT_FORMAT_CONFIRM);
            if (PAD1.pressed & PAD_CIRCLE) {
                x1_xglMcRequest(port, MC_REQ_FORMAT, 0, &work.result);
                state = MCTEST_STATE_FORMATTING;
            }
            if (PAD1.pressed & PAD_CROSS) {
                state = MCTEST_STATE_MENU_INIT;
            }
            break;

        case MCTEST_STATE_FORMATTING:
            x1_xglFontDebugPrintf(0, 32, MC_TEXT_FORMATTING);
            if (port_status[port] != MC_PORT_BUSY) {
                state = MCTEST_STATE_FORMAT_DONE;
            }
            break;

        case MCTEST_STATE_FORMAT_DONE:
            x1_xglFontDebugPrintf(0, 32, MC_TEXT_FORMAT_DONE);
            if (PAD1.pressed & PAD_CIRCLE) {
                state = MCTEST_STATE_MENU_INIT;
            }
            break;

        case MCTEST_STATE_UNFORMAT_INIT:
            state = MCTEST_STATE_UNFORMAT_CONFIRM;
            /* fall through */
        case MCTEST_STATE_UNFORMAT_CONFIRM:
            x1_xglFontDebugPrintf(0, 32, MC_TEXT_UNFORMAT_CONFIRM);
            if (PAD1.pressed & PAD_CIRCLE) {
                x1_xglMcRequest(port, MC_REQ_UNFORMAT, 0, &work.result);
                state = MCTEST_STATE_UNFORMATTING;
            }
            if (PAD1.pressed & PAD_CROSS) {
                state = MCTEST_STATE_MENU_INIT;
            }
            break;

        case MCTEST_STATE_UNFORMATTING:
            x1_xglFontDebugPrintf(0, 32, MC_TEXT_UNFORMATTING);
            if (port_status[port] != MC_PORT_BUSY) {
                state = MCTEST_STATE_UNFORMAT_DONE;
            }
            break;

        case MCTEST_STATE_UNFORMAT_DONE:
            x1_xglFontDebugPrintf(0, 32, MC_TEXT_UNFORMAT_DONE);
            if (PAD1.pressed & PAD_CIRCLE) {
                state = MCTEST_STATE_MENU_INIT;
            }
            break;

        case MCTEST_STATE_HDD_MENU_INIT:
            work.result = 0;
            state = MCTEST_STATE_HDD_MENU;
            /* fall through */
        case MCTEST_STATE_HDD_MENU:
            x1_xglFontDebugPrintf(0, 32, "%s", mt_GetPortName(port));
            x1_xglFontDebugPrintf(16, 48, MC_TEXT_LOAD);
            x1_xglFontDebugPrintf(16, 64, MC_TEXT_SAVE);
            hdd_menu_step = (PAD1.pressed & PAD_UP) ? -1 : 0;
            if (PAD1.pressed & PAD_DOWN) {
                hdd_menu_step = 1;
            }
            if (hdd_menu_step != 0) {
                work.result = (work.result + hdd_menu_step + MC_HDD_MENU_ITEM_COUNT) % MC_HDD_MENU_ITEM_COUNT;
            }
            x1_xglFontDebugPrintf(8, work.result * 16 + 48, menu_cursor);
            if (PAD1.pressed & PAD_CIRCLE) {
                state = tbl_49[work.result];
            }
            if (PAD1.pressed & PAD_CROSS) {
                state = MCTEST_STATE_INIT;
            }
            break;

        /* HDD flow: the same load and save steps as the card, through the xglHddMc* calls. */
        case MCTEST_STATE_HDD_LOAD_LIST:
            hdd_list_request.card = -1;
            hdd_list_request.found = found;
            if (x1_xglHddMcExist(&hdd_list_request) < 0) {
                state = MCTEST_STATE_HDD_LOAD_NO_FILE;
            } else {
                state = MCTEST_STATE_HDD_LOAD_SELECT;
            }
            break;

        case MCTEST_STATE_HDD_LOAD_NO_FILE:
            x1_xglFontDebugPrintf(0, 32, MC_TEXT_HDD_LOAD_NO_FILE, work.file);
            if (PAD1.pressed & PAD_CIRCLE) {
                state = MCTEST_STATE_HDD_MENU_INIT;
            }
            break;

        case MCTEST_STATE_HDD_LOAD_SELECT:
            x1_xglFontDebugPrintf(0, 32, MC_TEXT_HDD_LOAD);
            dir = 0;
            if (PAD1.repeated & PAD_LEFT) {
                dir = -1;
            }
            if (PAD1.repeated & PAD_RIGHT) {
                dir = 1;
            }
            if (dir != 0) {
                work.file = (work.file + dir + MC_SAVE_FILE_COUNT) % MC_SAVE_FILE_COUNT;
            }
            x1_xglFontDebugPrintf(16, 48, MC_TEXT_FILE_OF_99, work.file);
            if (found[work.file] == 0) {
                x1_xglFontDebugPrintf(16, 64, MC_TEXT_FILE_ABSENT);
            } else {
                x1_xglFontDebugPrintf(16, 64, MC_TEXT_FILE_PRESENT);
            }
            if (PAD1.pressed & PAD_CIRCLE) {
                if (found[work.file] != 0) {
                    hdd_load_request.card = work.file;
                    hdd_load_request.data = x1_SaveData;
                    hdd_load_request.size = SAVE_DATA_SIZE;
                    printf("xglHddMcLoad():%d\n", x1_xglHddMcLoad(&hdd_load_request));
                    state = MCTEST_STATE_HDD_MENU_INIT;
                }
            }
            if (PAD1.pressed & PAD_CROSS) {
                state = MCTEST_STATE_HDD_MENU_INIT;
            }
            break;

        case MCTEST_STATE_HDD_SAVE_INIT:
            work.result = 0;
            state = MCTEST_STATE_HDD_SAVE_SELECT_FILE;
            /* fall through */
        case MCTEST_STATE_HDD_SAVE_SELECT_FILE:
            x1_xglFontDebugPrintf(0, 32, MC_TEXT_HDD_SAVE_FREE, work.result);
            hdd_file_step = (PAD1.pressed & PAD_LEFT) ? -1 : 0;
            if (PAD1.pressed & PAD_RIGHT) {
                hdd_file_step = 1;
            }
            if (hdd_file_step != 0) {
                work.file = (work.file + hdd_file_step + MC_SAVE_FILE_COUNT) % MC_SAVE_FILE_COUNT;
            }
            x1_xglFontDebugPrintf(16, 48, MC_TEXT_FILE_NUMBER, work.file);
            if (PAD1.pressed & PAD_CIRCLE) {
                int exist;

                hdd_check_request.card = work.file;
                state = MCTEST_STATE_HDD_SAVE_CREATE_CONFIRM;
                exist = x1_xglHddMcExist(&hdd_check_request);
                printf("xglHddMcExist():%d\n", exist);
                if (exist < 0) {
                    state = MCTEST_STATE_HDD_MENU_INIT;
                }
            }
            if (PAD1.pressed & PAD_CROSS) {
                state = MCTEST_STATE_HDD_MENU_INIT;
            }
            break;

        case MCTEST_STATE_HDD_SAVE_CREATE_CONFIRM:
            x1_xglFontDebugPrintf(0, 32, MC_TEXT_HDD_SAVE_FREE, work.result);
            x1_xglFontDebugPrintf(16, 48, MC_TEXT_CREATE_CONFIRM);
            if (PAD1.pressed & PAD_CIRCLE) {
                hdd_create_request.status = work.file;
                hdd_create_request.transfer.info = carddata;
                hdd_create_request.dataSize = SAVE_DATA_SIZE;
                printf("xglHddMcCreate():%d\n", x1_xglHddMcCreate(&hdd_create_request));
                state = MCTEST_STATE_HDD_SAVE_WRITE;
            }
            if (PAD1.pressed & PAD_CROSS) {
                state = MCTEST_STATE_HDD_MENU_INIT;
            }
            break;

        case MCTEST_STATE_HDD_SAVE_OVERWRITE_CONFIRM:
            x1_xglFontDebugPrintf(0, 32, MC_TEXT_HDD_SAVE_FREE, work.result);
            x1_xglFontDebugPrintf(16, 48, MC_TEXT_OVERWRITE_CONFIRM);
            if (PAD1.pressed & PAD_CIRCLE) {
                state = MCTEST_STATE_HDD_SAVE_WRITE;
            }
            if (PAD1.pressed & PAD_CROSS) {
                state = MCTEST_STATE_HDD_MENU_INIT;
            }
            break;

        case MCTEST_STATE_HDD_SAVE_WRITE:
            hdd_save_request.card = work.file;
            hdd_save_request.data = x1_SaveData;
            hdd_save_request.size = SAVE_DATA_SIZE;
            printf("xglHddMcSave():%d\n", x1_xglHddMcSave(&hdd_save_request));
            state = MCTEST_STATE_HDD_MENU_INIT;
            break;
        }

        /* Triangle fills the save flags with random bytes. */
        if (PAD1.pressed & PAD_TRIANGLE) {
            flags = save_flags();
            for (i = 0; i < SAVE_FLAGS_COUNT; i++) {
                *flags++ = x1_xglSRand();
            }
        }
        shown_flags = save_flags();
        x1_xglFontDebugPrintf(16, 128, "%2x %2x %2x %2x %2x %2x %2x %2x", shown_flags[0], shown_flags[1], shown_flags[2],
                              shown_flags[3], shown_flags[4], shown_flags[5], shown_flags[6], shown_flags[7]);
        x1_xglSleep();
    }
}
/* Defined here, not with the data above: in the original object it follows data that the functions above emit into the
 * same section. */
const char x1_xtxListPathFormat[16] = "host0:%s.lst";

const char x1_xtxReadFormat[16] = "%d[%s]%d\n";

const char x1_xtxFilePathFormat[16] = "host0:%s.xtx";

const char x1_xtxTbwFormat[16] = "tbw:%d:%08x\n";

const char x1_xtxEntryFormat[40] = "[%s],%d,(%d,%d)-(%d,%d),(%d,%d)\n";

static unsigned char tbl_49[4] = {MCTEST_STATE_HDD_LOAD_LIST, MCTEST_STATE_HDD_SAVE_INIT, 0, 0};

static char h_50[7] = "host0:";

const char x1_movieLabel[8] = "MOVIE";

const char x1_memcardLabel[8] = "MEMCARD";

const char x1_hddLabel[8] = "HDD";

const char x1_umlDispLabel[8] = "UMLDISP";

const char x1_fontLabel[8] = "FONT";

static char selectText[8] = "SELECT";

/* Returns the start of the line after the next newline, or 0 at the end of the text. */
static __attribute__((unused)) char *xtxdec_nextline(char *text) {
    while (*text != '\n') {
        if ((unsigned char)*text == 0)
            return 0;
        ++text;
    }
    ++text;
    return (unsigned char)*text ? text : 0;
}

/* Parses the decimal number at text into *value (when value is not null), then returns the position after the next
 * comma. */
static __attribute__((unused)) char *xtxdec_getdec(char *text, int *value) {
    int number = 0;

    while (*text == ' ' || *text == '\t') {
        ++text;
    }
    while (*text >= '0' && *text <= '9') {
        number = number * 10 + *text - '0';
        ++text;
    }
    if (value != 0) {
        *value = number;
    }
    while (*text != ',') {
        ++text;
    }
    return text + 1;
}

/* Stores value as four little-endian bytes. */
static __attribute__((unused)) void xtxdec_put4byte(LittleEndianWord *destination, int value) {
    (*destination)[0] = value;
    (*destination)[1] = value >> 8;
    (*destination)[2] = value >> 16;
    (*destination)[3] = value >> 24;
}

/*
 * Decoded the XTX image named by filename for the developers: read the list file
 * host0:<name>.lst and the set host0:<name>.xtx from the developer's PC, uploaded the set's
 * rectangles to the console's texture memory, read each entry of the list back from there
 * (its palette and its rows) and wrote it as a BMP file to the PC. Returned -1 when the list
 * or the set could not be read or was malformed.
 *
 * Neither the PC's file system nor a readback of the console's texture memory has a
 * counterpart in the port: the converter decodes texture sets offline (zconv texturepng).
 * The port gives the answer of a console without the PC connection: the open of the list
 * fails, its report is printed as the original printed it, and the decode returns -1.
 */
static int xtxdec_sub(char *filename) {
    char path[256];

    sprintf(path, x1_xtxListPathFormat, filename);
    zlog_write(zlog_channel("x1"), ZLOG_WARN,
               "XtxDecode: %s is a file of the developer's PC and the decoding read the console's texture memory "
               "back: neither has a counterpart in the port",
               path);
    printf(x1_xtxReadFormat, HDD_ERROR_NO_DEVICE, path, HDD_ERROR_NO_DEVICE);
    return -1;
}

/* Draws the XTX status line; returns 1 when the exit combo is held. */
static int xtxdec_sleep(void) {
    if ((PAD1.button_state & PAD_EXIT_COMBO) == PAD_EXIT_COMBO) {
        return 1;
    }
    x1_xglFontDebugPrintf(0, 0, xtxDecodeText);
    x1_xglSleep();
    return 0;
}

/* Shows message at row y until circle is pressed or the exit combo is held. */
static void xtxdec_error(int y, const char *message) {
    while (xtxdec_sleep() == 0) {
        x1_xglFontDebugPrintf(0, y, message);
        if (PAD1.pressed & PAD_CIRCLE) {
            break;
        }
    }
}

/* Decodes the files named on the command line one after another, then shows the finished message. */
static void XtxDecode(void) {
    int i;
    int index;
    int y;
    int status;

    if (x1_main_param_argc < 2) {
        xtxdec_error(16, specifyFileNameText);
        return;
    }

    i = 1;
    y = 16;
    for (;;) {
        if (xtxdec_sleep()) {
            break;
        }
        if (i >= x1_main_param_argc) {
            y = 16;
            break;
        }
        y = 16;
        for (index = 1; index <= i; index++) {
            x1_xglFontDebugPrintf(0, y, x1_main_param_argv[index]);
            y += 8;
        }
        status = xtxdec_sub(x1_main_param_argv[i]);
        if (status < 0) {
            break;
        }
        i++;
    }
    xtxdec_error(y, xtxFinishedText);
}

/* Calls a list of tya functions with zero arguments. */
static __attribute__((unused)) void Dummy(void) {
    x1_tyaCaptureStart(0, 0);
    x1_tyaCaptureEnd();
    x1_tyaElevatorTask(0, 0);
    x1_tyaMenuBgEntry(0, 0);
    x1_tyaDisplaySetting(0);
    x1_tyaDrawGauge(0);
}

/* Test menu entry point: shows the menu and runs the chosen test until the menu returns -1. */
void x1_YajimaTest(void) {
    int selection;
    XglClock clock;

    PAD1.horizontal_dead_zone = YAJIMA_PAD_DEAD_ZONE;
    PAD1.vertical_dead_zone = YAJIMA_PAD_DEAD_ZONE;
    x1_xglRenderClearFrame();
    x1_xglRenderClearColor(CLEAR_COLOR_MENU);

    for (;;) {
        x1_xglMenuInitial();
        m_54.result_out = &selection;
        selection = 0;
        x1_xglMenuOpen(-1, &m_54);
        while (selection == 0) {
            x1_xglFontDebugPrintf(0, 0, selectText);
            x1_xglMenuDraw();
            x1_xglClockRead(&clock);
            x1_xglFontDebugPrintf(0x80, 0x10, clockDateTimeFormat, clock.year, clock.month, clock.day, clock.hour,
                               clock.minute, clock.second);
            x1_xglFRand();
            x1_xglSleep();
        }
        if (selection == -1) {
            break;
        }
        func_51[selection - 1]();
        x1_xglSleep();
    }
    x1_xglRenderClearDepth();
}

/* Defined here, not with the data above: in the original object it follows data that the functions above emit into the
 * same section. */
/* JP: ＸＴＸデコード
 * EN: XTX decode */
static const char xtxDecodeText[16] = "\x0B\xA3\xD8\xA3\xD4\xA3\xD8\xA5\xC7\xA5\xB3\xA1\xBC\xA5\xC9";

/* JP: 起動時オプションでファイル名を指定してください
 * EN: Please specify a filename in the startup options. */
static const char specifyFileNameText[48] =
    "\x0B\xB5\xAF\xC6\xB0\xBB\xFE\xA5\xAA\xA5\xD7\xA5\xB7\xA5\xE7\xA5\xF3\xA4\xC7\xA5\xD5\xA5\xA1\xA5\xA4\xA5\xEB\xCC"
    "\xBE\xA4\xF2\xBB\xD8\xC4\xEA\xA4\xB7\xA4\xC6\xA4\xAF\xA4\xC0\xA4\xB5\xA4\xA4";

/* JP: 終了しました
 * EN: Finished */
static const char xtxFinishedText[16] = "\xBD\xAA\xCE\xBB\xA4\xB7\xA4\xDE\xA4\xB7\xA4\xBF";

const char x1_xtxDecodeLabel[16] = "XTX DECODE";

static const char clockDateTimeFormat[24] = "%4d.%2d.%2d\n%2d.%2d.%2d";
