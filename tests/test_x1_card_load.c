/* A memory card image of the original game, imported and loaded through the port's load screen.
 *
 * The card image is the one named by the environment variable X1_CARD_IMAGE, for example an
 * emulator's card on which the original game saved. The test imports every save of the game in
 * it into a temporary save store (x1_save_card_import), then runs the Continue load as the title
 * screen does: TitleGameInit, MenuFileMain(1) in the control thread with a pad script that picks
 * MEMORY CARD slot 1, the save the cursor starts on (the latest), Yes and the completion, then
 * GamePopSaveDataUser. What is checked: the import, the load (MenuFileMain returns 1), the block
 * in SaveData equal to the card's, and what the game reads back from it (the event to resume,
 * the map, the money). The values are printed so that a run can be compared with the original
 * game. Pictures of the screens go to PICTURE_FOLDER.
 *
 * Exit code 77 means that X1_CARD_IMAGE is not set, or the packs or a graphics device are not
 * there. */
#include "shared.h"
#include "main/end_print.h"
#include "main/file.h"
#include "main/game_loop_state.h"
#include "main/party.h"
#include "main/save_block.h"
#include "main/xgl_cd.h"
#include "main/xgl_font.h"
#include "main/xgl_mc.h"
#include "main/xgl_pad.h"
#include "main/xgl_render.h"
#include "main/xgl_thread.h"
#include "file.h"
#include "x1_files.h"
#include "x1_font.h"
#include "x1_frame.h"
#include "x1_save_card.h"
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
#define PICTURE_FOLDER X1_TEST_OUTPUT("card-load-check")
#define W ZR_GAME_WIDTH
#define H ZR_GAME_HEIGHT

/* The screen's states (main/file.c, enum FileMenuState). */
#define ST_SELECT_DEVICE 0x24
#define ST_SLOT_LIST 0x28
#define ST_CONFIRM_SLOT 0x2a
#define ST_LOAD_DONE 0x52

void x1_xglRenderDispOn(void);
void x1_xglRenderClearColor(unsigned int color);
void x1_xglRenderClearDepth(void);
void x1_TitleGameInit(void);
void x1_GamePopSaveDataUser(void);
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

static ZrContext *context;
static unsigned char pixels[W * H * 4];
static int frames;
static char store_folder[256];
static ZsvStore *store;
static int loaded_slot = -1;
static unsigned char card_block[MC_SAVE_DATA_SIZE];

/* The field's player block is not loaded: there is no field. */
void x1_GameCfPlayerLoadResource(int use_cache) {
    (void)use_cache;
}
void x1_MapChangeFadeSet(void) {}

static void write_picture(const char *name) {
    static unsigned char rgb[W * H * 3];
    char path[256];
    int i;

    if (zr_target_read(context, 0, 0, W, H, pixels) != 0)
        return;
    for (i = 0; i < W * H; i++)
        memcpy(&rgb[i * 3], &pixels[i * 4], 3);
    x1_test_make_output(PICTURE_FOLDER);
    snprintf(path, sizeof(path), PICTURE_FOLDER "/%s", name);
    if (stbi_write_png(path, W, H, 3, rgb, W * 3))
        printf("picture: %s\n", path);
}

/* The load: slot 1, the save under the cursor, Yes (the default), Load complete. */
static int script_state = -1;
static int script_wait;
static int scripting;

void x1_xglPadFrameRead(void) {}
void x1_xglPadRead(void) {
    XglPadRecord *pad = &x1_PadData[0];
    int state;

    pad->pressed = 0;
    pad->repeated = 0;
    pad->directions = 0;
    pad->direction_pressed = 0;
    pad->direction_repeated = 0;
    frames++;
    if (!scripting || x1_FileWork == 0)
        return;
    state = x1_FileWork->state;
    if (state != script_state) {
        script_state = state;
        script_wait = 0;
    }
    script_wait++;
    switch (state) {
    case ST_SELECT_DEVICE:
        if (script_wait == 30)
            pad->pressed = pad->repeated = PAD_CIRCLE;
        break;
    case ST_SLOT_LIST:
        if (script_wait == 50) {
            write_picture("01-card-load-slot-list.png");
            loaded_slot = x1_FileWork->selected_slot;
        }
        if (script_wait == 55)
            pad->directions = PAD_CIRCLE;
        break;
    case ST_CONFIRM_SLOT:
        if (script_wait == 30)
            write_picture("02-card-load-confirm.png");
        if (script_wait == 35)
            pad->pressed = pad->repeated = PAD_CIRCLE;
        break;
    case ST_LOAD_DONE:
        if (script_wait == 30)
            write_picture("03-card-load-complete.png");
        if (script_wait == 35)
            pad->pressed = pad->repeated = PAD_CIRCLE;
        break;
    }
}

void x1_ControlEntry(void *argument) {
    int result;
    short map;
    int event;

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

    /* Continue: the title screen starts from a new game, then opens the load screen. */
    x1_TitleGameInit();
    scripting = 1;
    result = x1_MenuFileMain(1);
    scripting = 0;
    printf("MenuFileMain(1) returned %d, the cursor was on slot %d\n", result, loaded_slot);
    CHECK(result == 1);
    if (loaded_slot >= 0 && zsv_slot_read(store, loaded_slot, card_block, sizeof(card_block)) == Z_OK)
        CHECK(memcmp(card_block, x1_SaveData, sizeof(card_block)) == 0);
    else
        CHECK(0);
    x1_GamePopSaveDataUser();
    memcpy(&map, x1_SaveData + X1_SAVE_MAP_NO, 2);
    memcpy(&event, x1_SaveData + X1_SAVE_EVENT_ID, 4);
    printf("loaded: event 0x%08X (GameLoopState 0x%08X), map %d, scenario rank %d, money %llu, leader %d, saves "
           "made %d\n",
           (unsigned int)event, (unsigned int)x1_GameLoopState.current_event_id, map,
           x1_SaveData[X1_SAVE_SCENARIO_RANK], x1_moneyBox, x1_PartyDataGet()->leader_battle_id,
           (int)(x1_SaveData[X1_SAVE_COUNT] | (x1_SaveData[X1_SAVE_COUNT + 1] << 8)));
    CHECK((int)x1_GameLoopState.current_event_id == event);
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
    static X1SaveImportReport report;
    ZrContextDesc desc;
    ZGameRunArgs args;
    ZfsSystem *files;
    const char *card = getenv("X1_CARD_IMAGE");
    int i;

    zrt_float_mode_enter();
    zlog_add_console_sink();
    if (!card || !card[0]) {
        printf("skipped: X1_CARD_IMAGE names no card image\n");
        return 77;
    }
    if (!file_exists(MAIN_PACK) || !file_exists(RENDER_PACK)) {
        printf("skipped: %s or %s does not exist\n", MAIN_PACK, RENDER_PACK);
        return 77;
    }
    snprintf(store_folder, sizeof(store_folder), "%s/test_x1_card_load_XXXXXX",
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
    if (x1_save_card_import(store, card, 1, &report) != Z_OK) {
        printf("cannot read %s: %s\n", card, report.message);
        zsv_store_close(store);
        remove_store();
        return 1;
    }
    for (i = 0; i < report.entry_count; i++)
        printf("card folder %s, slot %d: %s\n", report.entries[i].folder, report.entries[i].slot,
               report.entries[i].result == Z_OK ? "imported" : "not imported");
    printf("%d save(s) imported, %d folder(s) of other games, %u page(s) repaired\n", report.imported,
           report.folders_other, report.pages_corrected);
    CHECK(report.imported > 0);
    if (failures) {
        printf("%d checks, %d failures\n", checks, failures);
        zsv_store_close(store);
        remove_store();
        return 1;
    }

    memset(&desc, 0, sizeof(desc));
    context = zr_context_create(&desc);
    if (!context) {
        printf("no graphics device, skipped\n");
        zsv_store_close(store);
        remove_store();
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
    x1_saves_set_store(store);
    memset(&args, 0, sizeof(args));
    args.render = context;
    args.files = files;
    x1_frame_session_set(&args);
    x1_files_set_system(files);
    zrt_clock_set_mode(ZRT_CLOCK_STEP);

    if (report.imported > 0) {
        x1_xglCdInitial();
        x1_xglThreadInitial();
        x1_xglThreadRotate();
    }

    x1_saves_set_store(0);
    zsv_store_close(store);
    remove_store();
    printf("%d frames, %d checks, %d failures\n", frames, checks, failures);
    return failures ? 1 : 0;
}
