/* The check for a finished Episode II at the start of a new game of Episode III, on the game's own
 * memory card module (main/xgl_mc_request.c) and the stores of engine/zgs_saves.h:
 *   - the card module reads the saves of Episode II's store, which the game's card holds as the
 *     original's card held Episode II's folders, and reports each one to the save screen's callback
 *   - the save whose clear byte at 0x50E6 is nonzero is reported as data[0] = 1
 *   - Episode II's store is not written
 * No game data is used. */
#include "engine/zgs_saves.h"
#include "main/xgl_mc_request.h"
#include "x3_saves.h"
#include "ztest.h"
#include "zohar/zsv.h"

#include <stdio.h>
#include <string.h>

/* An Episode II save block (0x5160 bytes): the byte the check reads at 0x50E6 is nonzero for a
 * finished game. The check-old scan reads up to MC_OLD_SAVE_BYTES (0x163B0) bytes into the buffer. */
#define X2_SAVE_BYTES 0x5160
#define X2_CLEAR_BYTE 0x50E6
#define MC_OLD_SAVE_BYTES 0x163B0
#define MC_REQ_CHECK_OLD 8
#define MC_OLD_SEARCH_EP2 3
#define MC_CALLBACK_NO_DATA (-2)

static unsigned char x2_block[X2_SAVE_BYTES];
/* The check's work buffer: the slot table, then the save from 0x2000 on. */
static _Alignas(64) unsigned char check_work[0x2000 + MC_OLD_SAVE_BYTES];
static char work[512];

static int old_calls, old_finished, old_end;

static int old_data_callback(int code, unsigned char *data) {
    if (code == MC_OLD_SEARCH_EP2) {
        old_calls++;
        if (data[0] == 1)
            old_finished++;
    } else if (code < 0) {
        old_end = code;
    }
    return 0;
}

static ZsvStore *open_store(const char *name, const ZgsSaveHome *home) {
    char folder[600];
    snprintf(folder, sizeof(folder), "%s/%s", work, name);
    ZsvStore *store = zsv_store_open(folder, home->game, home->own_program, home->slots);
    ZTEST_CHECK(store != NULL);
    for (int i = 0; store && i < home->slots; i++)
        zsv_slot_delete(store, i);
    return store;
}

static void write_x2_save(ZsvStore *store, int slot, int finished) {
    memset(x2_block, 0, sizeof(x2_block));
    x2_block[X2_CLEAR_BYTE] = finished ? 1 : 0;
    ZTEST_CHECK_EQ(zsv_slot_write(store, slot, x2_block, X2_SAVE_BYTES), Z_OK);
}

static void run_old_check(void) {
    McFileRequest request = {0};
    int result = 0;

    old_calls = old_finished = old_end = 0;
    request.bufferAddress = check_work;
    request.callback = (int (*)())old_data_callback;
    x3_xglMcReset();
    x3_xglMcCardInit();
    x3_xglMcRequest(0, MC_REQ_CHECK_OLD, &request, &result);
    for (int step = 0; step < 1000 && old_end == 0; step++)
        x3_xglMcMain();
}

int main(int argc, char **argv) {
    snprintf(work, sizeof(work), "%s/test_x3_episode2_saves_work", argc > 1 ? argv[1] : ".");
    ZsvStore *own = open_store("x3", &zgs_save_home_x3);
    ZsvStore *x2 = open_store("x2", &zgs_save_home_x2);
    x3_saves_set_stores(own, x2);

    /* No Episode II save: the search ends without data. */
    run_old_check();
    ZTEST_CHECK_EQ(old_end, MC_CALLBACK_NO_DATA);
    ZTEST_CHECK_EQ(old_calls, 0);
    ZTEST_CHECK_EQ(old_finished, 0);

    /* One save in the middle of Episode II and one of the finished game. */
    write_x2_save(x2, 3, 0);
    write_x2_save(x2, 14, 1);
    run_old_check();
    ZTEST_CHECK_EQ(old_end, MC_CALLBACK_NO_DATA);
    ZTEST_CHECK_EQ(old_calls, 2);
    ZTEST_CHECK_EQ(old_finished, 1);

    /* Episode II's saves stay as they were. */
    ZTEST_CHECK_EQ(zsv_slot_read(x2, 14, x2_block, X2_SAVE_BYTES), Z_OK);
    ZTEST_CHECK_EQ(x2_block[X2_CLEAR_BYTE], 1);
    ZTEST_CHECK_EQ(zsv_slot_read(x2, 3, x2_block, X2_SAVE_BYTES), Z_OK);
    ZTEST_CHECK_EQ(x2_block[X2_CLEAR_BYTE], 0);

    /* The folders of the user's data: the program the code follows in <game>/saves, another one apart. */
    char folder[1024];
    size_t length;
    if (zgs_saves_folder(&zgs_save_home_x2, 0, folder, sizeof(folder)) == Z_OK) {
        length = strlen(folder);
        ZTEST_CHECK(length >= 8 && strcmp(folder + length - 8, "x2/saves") == 0);
        ZTEST_CHECK_EQ(zgs_saves_folder(&zgs_save_home_x3, 0, folder, sizeof(folder)), Z_OK);
        length = strlen(folder);
        ZTEST_CHECK(length >= 8 && strcmp(folder + length - 8, "x3/saves") == 0);
        ZTEST_CHECK_EQ(zgs_saves_folder(&zgs_save_home_x3, "SLPS-25640", folder, sizeof(folder)), Z_OK);
        length = strlen(folder);
        ZTEST_CHECK(length >= 19 && strcmp(folder + length - 19, "x3/saves-SLPS-25640") == 0);
        /* Room for the user's data folder but not for the game's folder in it. */
        ZTEST_CHECK_EQ(zgs_saves_folder(&zgs_save_home_x3, 0, folder, length - 19 + 4), Z_ERROR_RANGE);
    }

    x3_saves_set_stores(0, 0);
    zsv_store_close(x2);
    zsv_store_close(own);
    ZTEST_END();
}
