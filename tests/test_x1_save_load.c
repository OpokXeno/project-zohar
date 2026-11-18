/* The save and load screen (main/file.c) on the converted pack, the render services and the
 * port's save store in a temporary folder.
 *
 * The screen runs as in the game: x1_MenuFileMain in the control thread, one frame per
 * x1_xglSleep, with the pad read replaced by a script that answers the screen's states. What is
 * checked:
 *   - a load with no save: the device check ends at "Xenosaga save data does not exist." and
 *     the cancel confirmation closes the screen with nothing loaded (MenuFileMain returns 0)
 *   - a save of a new game (TitleGameInit, a party, money, items, flags, a map): the screen
 *     takes the thumbnail of the picture on screen, lists the empty slots of MEMORY CARD
 *     slot 1, saves to the first one after the confirmation and shows it in the list
 *   - the slot file: every field that docs/x1/save-block.md lists for the save screen
 *     (version, checksum by the documented formula, save count, map, scenario rank, date,
 *     play time, party state, character 3's level byte, money, thumbnail) against the state saved,
 *     and the JPEG thumbnail decodes to a picture of the screen that was shown
 *   - the state is changed (a new game again, other money, flags and party), the save is
 *     loaded through the screen, and the whole block is compared with the slot file, then the
 *     values read back by the party and inventory modules
 *   - the empty port 2 is refused with the buzzer and the screen stays on the device list
 *   - FileCheckSumGet and FileCheckSumCheck against the formula on a block of random bytes
 * Pictures of the screens are written to PICTURE_FOLDER. Exit code 77 means that the packs or a
 * graphics device are not there. */
#include "shared.h"
#include "main/data.h"
#include "main/end_print.h"
#include "main/file.h"
#include "main/game_loop_state.h"
#include "main/party.h"
#include "main/save_block.h"
#include "main/xgl_cd.h"
#include "main/xgl_flags.h"
#include "main/xgl_font.h"
#include "main/xgl_jpeg.h"
#include "main/xgl_mc.h"
#include "main/xgl_pad.h"
#include "main/xgl_render.h"
#include "main/xgl_thread.h"
#include "file.h"
#include "x1_files.h"
#include "x1_font.h"
#include "x1_frame.h"
#include "x1_picture.h"
#include "x1_saves.h"
#include "x1_text.h"
#include "zohar/zfs.h"
#include "zohar/zlog.h"
#include "zohar/zmem.h"
#include "zohar/zr.h"
#include "zohar/zrt.h"
#include "zohar/zsv.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC
#include "stb_image_write.h"

#include <stdlib.h>
#include <sys/stat.h>
#include "x1_test_data.h"

#undef printf

int rmdir(const char *path);
char *mkdtemp(char *path_template);

#define MAIN_PACK X1_TEST_MAIN_PACK
#ifndef RENDER_PACK
#define RENDER_PACK X1_TEST_RENDER_PACK
#endif
#define PICTURE_FOLDER X1_TEST_OUTPUT("saveload-check")
#define W ZR_GAME_WIDTH
#define H ZR_GAME_HEIGHT

/* The screen's states (main/file.c, enum FileMenuState). */
#define ST_SELECT_DEVICE 0x24
#define ST_SLOT_LIST 0x28
#define ST_CONFIRM_SLOT 0x2a
#define ST_SAVE_DONE 0x2e
#define ST_LOAD_DONE 0x52
#define ST_CANCEL_CONFIRM 0xa0
#define ST_NO_SAVE_DATA 0xb8
#define ST_DONE 0xff

/* The map of the save: 16 is the Woglinde lab, the first entry of the save point names. */
#define SAVE_MAP 16
#define SAVE_MONEY 123456

void x1_xglRenderDispOn(void);
void x1_xglRenderClearFrame(void);
void x1_xglRenderClearColor(unsigned int color);
void x1_TitleGameInit(void);
void x1_GamePopSaveDataUser(void);
void x1_xglRenderClearDepth(void);
void x1_xglRenderClearOff(void);
void x1_FileCheckSumGet(FileChecksumData *source, long long *checksum);
int x1_FileCheckSumCheck(FileChecksumData *data);
int x1_xglFlagsSet(int bitOffset, int bitCount, int value);
int x1_xglFlagsGet(int bitOffset, int bitCount);
extern XglPadRecord x1_PadData[2];
extern unsigned long long x1_moneyBox;

static int failures;
static int checks;
#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        checks++;                                                                                                      \
        if (!(condition)) {                                                                                            \
            failures++;                                                                                                \
            fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #condition);                              \
        }                                                                                                              \
    } while (0)
#define CHECK_INT(actual, expected)                                                                                    \
    do {                                                                                                               \
        long long actual_value = (long long)(actual);                                                                  \
        long long expected_value = (long long)(expected);                                                              \
        checks++;                                                                                                      \
        if (actual_value != expected_value) {                                                                          \
            failures++;                                                                                                \
            fprintf(stderr, "%s:%d: %s is %lld, expected %lld\n", __FILE__, __LINE__, #actual, actual_value,           \
                    expected_value);                                                                                   \
        }                                                                                                              \
    } while (0)

static ZrContext *context;
static unsigned char background[W * H * 4];
static unsigned char pixels[W * H * 4];
static ZrImage *background_image;
static int frames;
static char store_folder[256];
static ZsvStore *store;

/* ---- Stand-ins for the parts of the game that are not wanted here ---- */

/* The field's player block is not loaded and the map change fade does not start: there is no
 * field, which would end the fade when its map is in. */
void x1_GameCfPlayerLoadResource(int use_cache) {
    (void)use_cache;
}
void x1_MapChangeFadeSet(void) {}

/* ---- The pictures ---- */

static void read_frame(void) {
    CHECK(zr_target_read(context, 0, 0, W, H, pixels) == 0);
}

static void write_picture(const char *name) {
    static unsigned char rgb[W * H * 3];
    char path[256];
    int i;

    for (i = 0; i < W * H; i++)
        memcpy(&rgb[i * 3], &pixels[i * 4], 3);
    x1_test_make_output(PICTURE_FOLDER);
    snprintf(path, sizeof(path), PICTURE_FOLDER "/%s", name);
    if (stbi_write_png(path, W, H, 3, rgb, W * 3))
        printf("picture: %s\n", path);
}

/* A known picture: eight colored bars with a white grid. */
static void make_background(void) {
    static const unsigned char bars[8][3] = {{200, 40, 40},  {40, 200, 40},  {40, 40, 200}, {200, 200, 40},
                                             {40, 200, 200}, {200, 40, 200}, {120, 120, 120}, {230, 150, 60}};
    int x, y;

    for (y = 0; y < H; y++) {
        for (x = 0; x < W; x++) {
            unsigned char *p = &background[(y * W + x) * 4];
            int grid = (x % 64) == 32 || (y % 64) == 32;

            p[0] = grid ? 255 : bars[x / 64][0];
            p[1] = grid ? 255 : bars[x / 64][1];
            p[2] = grid ? 255 : bars[x / 64][2];
            p[3] = 0x80;
        }
    }
}

static void draw_background(void) {
    if (background_image == 0) {
        background_image = x1_picture_image(background, W, H);
        zr_image_update(background_image, background);
    }
    x1_picture_draw(background_image, 0, 0, W, H, 0, 0);
}

/* ---- The pad script ----
 *
 * The pad read of the render step is replaced: each frame it clears the pad and, when the
 * screen is up, presses what the script of the current run answers to the screen's state and
 * the number of frames the state has lasted. Pictures are taken at the frames the script
 * names. */

typedef struct PadAnswer {
    unsigned short pressed;    /* buttons pressed this frame */
    unsigned short held;       /* buttons and directions held (the slot list reads these) */
    unsigned short repeated;   /* held directions that repeat (the yes/no lists read these) */
    const char *picture;       /* a picture of the frame before is written under this name */
} PadAnswer;

typedef PadAnswer (*PadScript)(int state, int visit, int wait);

static PadScript script;
static int script_state = -1;
static int script_wait;
static int script_visits[256];
static int buzzer_frames;

static PadAnswer answer_none(void) {
    PadAnswer answer = {0, 0, 0, 0};
    return answer;
}

void x1_xglPadFrameRead(void) {}
void x1_xglPadRead(void) {
    XglPadRecord *pad = &x1_PadData[0];
    PadAnswer answer;
    int state;

    pad->pressed = 0;
    pad->repeated = 0;
    pad->directions = 0;
    pad->direction_pressed = 0;
    pad->direction_repeated = 0;
    frames++;
    if (script == 0 || x1_FileWork == 0)
        return;
    state = x1_FileWork->state;
    if (state != script_state) {
        script_state = state;
        script_wait = 0;
        script_visits[state & 255]++;
    }
    script_wait++;
    answer = script(state, script_visits[state & 255], script_wait);
    if (answer.picture) {
        read_frame();
        write_picture(answer.picture);
    }
    pad->pressed = answer.pressed;
    pad->repeated = answer.pressed;
    pad->directions = answer.held;
    pad->direction_pressed = answer.repeated;
    pad->direction_repeated = answer.repeated;
}

/* Runs the screen with a script and returns what MenuFileMain returned. */
static int run_screen(int mode, PadScript run_script) {
    int result;

    memset(script_visits, 0, sizeof(script_visits));
    script_state = -1;
    script = run_script;
    result = x1_MenuFileMain(mode);
    script = 0;
    return result;
}

static PadAnswer press(unsigned short buttons) {
    PadAnswer answer = answer_none();
    answer.pressed = buttons;
    return answer;
}

static PadAnswer hold(unsigned short buttons) {
    PadAnswer answer = answer_none();
    answer.held = buttons;
    return answer;
}

static PadAnswer repeat(unsigned short directions) {
    PadAnswer answer = answer_none();
    answer.repeated = directions;
    answer.held = directions;
    return answer;
}

static PadAnswer picture(const char *name) {
    PadAnswer answer = answer_none();
    answer.picture = name;
    return answer;
}

/* No save on the card: slot 1, the message, then Yes to "Cancel load." */
static PadAnswer script_no_save(int state, int visit, int wait) {
    switch (state) {
    case ST_SELECT_DEVICE:
        if (wait == 30)
            return picture("01-load-device-list.png");
        if (wait == 40)
            return press(PAD_CIRCLE);
        break;
    case ST_NO_SAVE_DATA:
        if (wait == 40)
            return picture("02-load-no-save.png");
        if (wait == 45)
            return press(PAD_CIRCLE);
        break;
    case ST_CANCEL_CONFIRM:
        if (wait == 20)
            return repeat(PAD_UP);
        if (wait == 30)
            return picture("03-load-cancel.png");
        if (wait == 35)
            return press(PAD_CIRCLE);
        break;
    }
    (void)visit;
    return answer_none();
}

/* The save: port 2 first (refused), then slot 1, the first slot, Yes, the list again, out. */
static PadAnswer script_save(int state, int visit, int wait) {
    switch (state) {
    case ST_SELECT_DEVICE:
        if (visit == 1) {
            if (wait == 30)
                return repeat(PAD_DOWN);
            if (wait == 40)
                return press(PAD_CIRCLE);
            if (wait == 45) {
                CHECK_INT(x1_FileWork->device_selection, 1);
                CHECK_INT(x1_FileWork->command, ST_SELECT_DEVICE);
                return picture("04-save-port2-refused.png");
            }
            if (wait == 50)
                return repeat(PAD_UP);
            if (wait == 60)
                return press(PAD_CIRCLE);
        } else if (wait == 30) {
            return press(PAD_CROSS);
        }
        break;
    case ST_SLOT_LIST:
        if (visit == 1) {
            if (wait == 50)
                return picture("05-save-slot-list.png");
            if (wait == 55)
                return hold(PAD_CIRCLE);
        } else {
            if (wait == 50)
                return picture("08-save-slot-list-after.png");
            if (wait == 55)
                return hold(PAD_CROSS);
        }
        break;
    case ST_CONFIRM_SLOT:
        if (wait == 20)
            return repeat(PAD_UP);
        if (wait == 30)
            return picture("06-save-confirm.png");
        if (wait == 35)
            return press(PAD_CIRCLE);
        break;
    case ST_SAVE_DONE:
        if (wait == 30)
            return picture("07-save-complete.png");
        if (wait == 35)
            return press(PAD_CIRCLE);
        break;
    }
    return answer_none();
}

/* The load: slot 1, the saved slot, Yes (the default), Load complete, out. */
static PadAnswer script_load(int state, int visit, int wait) {
    switch (state) {
    case ST_SELECT_DEVICE:
        if (wait == 30)
            return press(PAD_CIRCLE);
        break;
    case ST_SLOT_LIST:
        if (wait == 50)
            return picture("09-load-slot-list.png");
        if (wait == 55)
            return hold(PAD_CIRCLE);
        break;
    case ST_CONFIRM_SLOT:
        if (wait == 30)
            return picture("10-load-confirm.png");
        if (wait == 35)
            return press(PAD_CIRCLE);
        break;
    case ST_LOAD_DONE:
        if (wait == 30)
            return picture("11-load-complete.png");
        if (wait == 35)
            return press(PAD_CIRCLE);
        break;
    }
    (void)visit;
    return answer_none();
}

/* ---- The block ---- */

static unsigned long long block_u64(const unsigned char *block, int offset) {
    unsigned long long value;
    memcpy(&value, block + offset, 8);
    return value;
}

static int block_s32(const unsigned char *block, int offset) {
    int value;
    memcpy(&value, block + offset, 4);
    return value;
}

static short block_s16(const unsigned char *block, int offset) {
    short value;
    memcpy(&value, block + offset, 2);
    return value;
}

/* The checksum as docs/x1/save-block.md gives it. */
static long long checksum_formula(const unsigned char *block) {
    long long sum = 0;
    int i;

    for (i = 0; i < MC_SAVE_DATA_SIZE; i++) {
        int value = (i >= X1_SAVE_CHECKSUM && i < X1_SAVE_CHECKSUM + 8) ? 0 : block[i];
        sum += (long long)value * i + 0x7CA;
    }
    return sum;
}

static void check_checksum(void) {
    static unsigned char block[MC_SAVE_DATA_SIZE];
    unsigned int seed = 99;
    long long sum = 0;
    int i;

    for (i = 0; i < MC_SAVE_DATA_SIZE; i++) {
        seed = seed * 1103515245u + 12345u;
        block[i] = (unsigned char)(seed >> 16);
    }
    x1_FileCheckSumGet((FileChecksumData *)block, &sum);
    CHECK(sum == checksum_formula(block));
    memcpy(block + X1_SAVE_CHECKSUM, &sum, 8);
    CHECK(x1_FileCheckSumCheck((FileChecksumData *)block));
    block[0x12345] ^= 1;
    CHECK(!x1_FileCheckSumCheck((FileChecksumData *)block));
    /* The output may be the record's own checksum field, as in the original's VersionUpDate. */
    block[0x12345] ^= 1;
    memset(block + X1_SAVE_CHECKSUM, 0xEE, 8);
    x1_FileCheckSumGet((FileChecksumData *)block, (long long *)(block + X1_SAVE_CHECKSUM));
    CHECK(x1_FileCheckSumCheck((FileChecksumData *)block));
}

/* The thumbnail decodes to 128 by 112 pixels that show the bars of the screen. */
static void check_thumbnail(const unsigned char *jpeg) {
    static unsigned char decoded[128 * 112 * 4];
    static unsigned char copy[X1_SAVE_THUMBNAIL_SIZE + 64];
    JpegDecodeControl request;
    int bar;
    int matching = 0;

    CHECK(jpeg[0] == 0xFF && jpeg[1] == 0xD8);
    memcpy(copy, jpeg, X1_SAVE_THUMBNAIL_SIZE);
    memset(&request, 0, sizeof(request));
    request.source = copy;
    request.destination = decoded;
    x1_xglJpegDecode(&request);
    CHECK_INT(request.imageLimits.width, 128);
    CHECK_INT(request.imageLimits.height, 112);
    {
        static unsigned char rgb[128 * 112 * 3];
        int i;

        for (i = 0; i < 128 * 112; i++)
            memcpy(&rgb[i * 3], &decoded[i * 4], 3);
        x1_test_make_output(PICTURE_FOLDER);
        if (stbi_write_png(PICTURE_FOLDER "/12-saved-thumbnail.png", 128, 112, 3, rgb, 128 * 3))
            printf("picture: %s\n", PICTURE_FOLDER "/12-saved-thumbnail.png");
    }
    /* The screen is reduced by four: bar n covers columns 16 n to 16 n + 15. Its middle row,
     * away from the grid, has the bar's color within the coder's loss. */
    for (bar = 0; bar < 8; bar++) {
        const unsigned char *p = &decoded[(44 * 128 + bar * 16 + 4) * 4];
        const unsigned char *b = &background[(176 * W + bar * 64 + 16) * 4];

        if (abs(p[0] - b[0]) < 40 && abs(p[1] - b[1]) < 40 && abs(p[2] - b[2]) < 40)
            matching++;
        else
            printf("thumbnail bar %d: %d %d %d, screen %d %d %d\n", bar, p[0], p[1], p[2], b[0], b[1], b[2]);
    }
    CHECK_INT(matching, 8);
}

/* A game in progress: a new game with a party, money, items and flags on map SAVE_MAP. */
static void make_game(void) {
    x1_TitleGameInit();
    x1_PartyDataInit2();
    x1_PartyFriendOn(5);
    x1_PartyLeaderSet(2);
    x1_dataItmBoxInc(3);
    x1_dataItmBoxInc(3);
    x1_dataAccBoxInc(12);
    x1_moneyBox = SAVE_MONEY;
    x1_xglFlagsSet(0x1234, 1, 1);
    x1_xglFlagsSet(0x4000, 8, 0x5A);
    x1_GameLoopState.map_number = SAVE_MAP;
    x1_GameLoopState.current_event_id = 0x10000010;
}

static void check_saved_block(const unsigned char *block, const unsigned char *before) {
    XglClock date;
    XglClock elapsed;
    long long stored;

    /* The header. */
    CHECK_INT(block_u64(block, X1_SAVE_VERSION), 3);
    stored = (long long)block_u64(block, X1_SAVE_CHECKSUM);
    CHECK(stored == checksum_formula(block));
    CHECK_INT(block_s32(block, X1_SAVE_COUNT), block_s32(before, X1_SAVE_COUNT) + 1);
    CHECK_INT(block_s32(block, X1_SAVE_UNIT_MAP_COUNT), block_s32(before, X1_SAVE_UNIT_MAP_COUNT));
    memcpy(&date, block + X1_SAVE_DATE, 8);
    CHECK(date.year >= 2000 && date.month >= 1 && date.month <= 12 && date.day >= 1);
    memcpy(&elapsed, block + X1_SAVE_PLAY_TIME, 8);
    CHECK(elapsed.hour < 24 && elapsed.minute < 60 && elapsed.second < 60);
    /* The game user block: the event, the map and the rank. */
    CHECK_INT(block_s32(block, X1_SAVE_EVENT_ID), 0x10000010);
    CHECK_INT(block_s16(block, X1_SAVE_MAP_NO), SAVE_MAP);
    CHECK_INT(block[X1_SAVE_SCENARIO_RANK], 1);
    /* The party state, unchanged by the save. */
    CHECK(memcmp(block + X1_SAVE_PARTY_STATE, before + X1_SAVE_PARTY_STATE, X1_SAVE_PARTY_STATE_SIZE) == 0);
    CHECK_INT(block_s16(block, X1_SAVE_LEADER_BATTLE_ID), 2);
    /* The flags. */
    CHECK(memcmp(block + X1_SAVE_FLAGS, before + X1_SAVE_FLAGS, X1_SAVE_FLAGS_SIZE) == 0);
    /* The level byte the slot shows, the boxes and the money that the push copied in. */
    CHECK_INT(block[X1_SAVE_UNIT_RECORDS + 2 * X1_SAVE_UNIT_RECORD_SIZE + 0x14],
              before[X1_SAVE_UNIT_RECORDS + 2 * X1_SAVE_UNIT_RECORD_SIZE + 0x14]);
    CHECK_INT(block_s16(block, X1_SAVE_BOXES + (3 - 1) * 2), 2);
    CHECK_INT(block_s16(block, X1_SAVE_BOXES + 3 * X1_SAVE_BOX_ENTRIES * 2 + (12 - 1) * 2), 1);
    CHECK_INT(block_u64(block, X1_SAVE_MONEY), SAVE_MONEY);
    check_thumbnail(block + X1_SAVE_THUMBNAIL);
}

void x1_ControlEntry(void *argument) {
    static unsigned char before[MC_SAVE_DATA_SIZE];
    static unsigned char saved[MC_SAVE_DATA_SIZE];
    ZsvSlotInfo info;
    int result;
    int i;

    (void)argument;
    zrt_float_mode_enter();
    x1_xglSleep();
    x1_xglFontInitial();
    CHECK(x1_font_twin_ready());
    x1_xglRenderDispOn();
    x1_xglRenderClearDepth();
    x1_xglRenderClearColor(0x80000000u);
    x1_xglSleep();
    x1_endPrintInit();
    x1_xglMcInitial();
    make_background();

    check_checksum();

    /* A load with no save: the screen ends without loading. */
    make_game();
    draw_background();
    x1_xglSleep();
    result = run_screen(1, script_no_save);
    CHECK_INT(result, 0);
    CHECK(script_visits[ST_NO_SAVE_DATA] == 1);
    CHECK(script_visits[ST_DONE] == 1);
    for (i = 0; i < MC_SAVE_SLOT_COUNT; i++)
        CHECK(zsv_slot_info(store, i, &info) == Z_OK && info.state == ZSV_SLOT_ABSENT);

    /* The save. */
    make_game();
    /* The picture on screen when the screen opens, drawn by the game without the clear of the
     * render step, as the intermission picture is. */
    x1_xglRenderClearOff();
    for (i = 0; i < 3; i++) {
        draw_background();
        x1_xglSleep();
    }
    x1_GamePushSaveDataUser();
    memcpy(before, x1_SaveData, sizeof(before));
    draw_background();
    result = run_screen(0, script_save);
    CHECK_INT(result, 1);
    CHECK_INT(script_visits[ST_SAVE_DONE], 1);
    CHECK_INT(script_visits[ST_SLOT_LIST], 2);
    CHECK(zsv_slot_info(store, 0, &info) == Z_OK && info.state == ZSV_SLOT_VALID && info.size == MC_SAVE_DATA_SIZE);
    for (i = 1; i < MC_SAVE_SLOT_COUNT; i++)
        CHECK(zsv_slot_info(store, i, &info) == Z_OK && info.state == ZSV_SLOT_ABSENT);
    CHECK(zsv_slot_read(store, 0, saved, sizeof(saved)) == Z_OK);
    CHECK(memcmp(saved, x1_SaveData, sizeof(saved)) == 0);
    check_saved_block(saved, before);
    printf("saved: %d checks so far, %d frames\n", checks, frames);

    /* Another state: a new game, other money, other flags, another party leader. */
    x1_TitleGameInit();
    x1_PartyLeaderSet(1);
    x1_moneyBox = 5;
    x1_xglFlagsSet(0x1234, 1, 0);
    memset(x1_SaveData + X1_SAVE_THUMBNAIL, 0x33, X1_SAVE_THUMBNAIL_SIZE);
    CHECK(memcmp(saved, x1_SaveData, sizeof(saved)) != 0);

    /* The load. */
    result = run_screen(1, script_load);
    CHECK_INT(result, 1);
    CHECK_INT(script_visits[ST_LOAD_DONE], 1);
    CHECK(memcmp(saved, x1_SaveData, sizeof(saved)) == 0);
    for (i = 0; i < MC_SAVE_DATA_SIZE; i++) {
        if (saved[i] != x1_SaveData[i]) {
            printf("the loaded block differs first at 0x%05X\n", i);
            break;
        }
    }
    /* What the game reads from the block after the load (GamePopSaveDataUser for the rest). */
    x1_GamePopSaveDataUser();
    CHECK_INT(x1_moneyBox, SAVE_MONEY);
    CHECK_INT(x1_dataItmBoxChk(3), 2);
    CHECK_INT(x1_dataAccBoxChk(12), 1);
    CHECK_INT(x1_PartyDataGet()->leader_battle_id, 2);
    CHECK_INT(x1_PartyFriendCheck(5), 1);
    CHECK_INT(x1_xglFlagsGet(0x1234, 1), 1);
    CHECK_INT(x1_xglFlagsGet(0x4000, 8), 0x5A);
    CHECK_INT(x1_GameLoopState.current_event_id, 0x10000010);
    CHECK(zr_gpu_error_count(zr_context_gpu(context)) == 0);

    zrt_coop_request_exit(0);
}

static int file_exists(const char *path) {
    FILE *probe = fopen(path, "rb");
    if (probe)
        fclose(probe);
    return probe != 0;
}

static void remove_store(void) {
    char file[400];
    int i;

    for (i = 0; i < MC_SAVE_SLOT_COUNT; i++) {
        snprintf(file, sizeof(file), "%s/slot%03d.zsav", store_folder, i);
        remove(file);
        snprintf(file, sizeof(file), "%s/slot%03d.zsav.bak", store_folder, i);
        remove(file);
    }
    rmdir(store_folder);
}

int main(void) {
    ZrContextDesc desc;
    ZGameRunArgs args;
    ZfsSystem *files;

    zrt_float_mode_enter();
    zlog_add_console_sink();
    if (!file_exists(MAIN_PACK) || !file_exists(RENDER_PACK)) {
        printf("skipped: %s or %s does not exist\n", MAIN_PACK, RENDER_PACK);
        return 77;
    }
    memset(&desc, 0, sizeof(desc));
    context = zr_context_create(&desc);
    if (!context) {
        printf("no graphics device, skipped\n");
        return 77;
    }
    if (zmem_reserve(ZMEM_DEFAULT_RANGE) != 0) {
        printf("cannot reserve the game memory\n");
        return 1;
    }
    files = zfs_create(2);
    if (!files || zfs_mount_pack(files, MAIN_PACK, 0, 0) != 0 || zfs_mount_pack(files, RENDER_PACK, 0, 0) != 0) {
        printf("cannot mount the packs\n");
        return 1;
    }
#ifdef X1_PROJECT_PACK
    if (zfs_mount_pack(files, X1_PROJECT_PACK, -1, 0) != 0 || x1_text_mount(files, X1_TEXT_LANGUAGE) != 0) {
        printf("cannot read the game text of %s\n", X1_PROJECT_PACK);
        return 1;
    }
#endif
    /* The saves go to a temporary folder of their own. */
    snprintf(store_folder, sizeof(store_folder), "%s/test_x1_save_load_XXXXXX",
             getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp");
    if (!mkdtemp(store_folder)) {
        printf("cannot make a temporary folder\n");
        return 1;
    }
    store = zsv_store_open(store_folder, "x1", "SLUS-20469", MC_SAVE_SLOT_COUNT);
    if (!store) {
        printf("cannot open the save store in %s\n", store_folder);
        return 1;
    }
    x1_saves_set_store(store);
    memset(&args, 0, sizeof(args));
    args.render = context;
    args.files = files;
    x1_frame_session_set(&args);
    x1_files_set_system(files);
    zrt_clock_set_mode(ZRT_CLOCK_STEP);

    x1_xglCdInitial();
    x1_xglThreadInitial();
    x1_xglThreadRotate();

    x1_saves_set_store(0);
    zsv_store_close(store);
    remove_store();
    printf("%d frames, %d checks, %d failures\n", frames, checks, failures);
    return failures ? 1 : 0;
}
