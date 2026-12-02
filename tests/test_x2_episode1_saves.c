/* The check for a finished Episode I at the start of a new game of Episode II, on the game's own
 * memory card module (main/xgl_mc_request.c) and the stores of engine/zgs_saves.h:
 *   - the card module reads the saves of Episode I's store, which the game's card holds as the
 *     original's card held Episode I's folders, and reports each one to the save screen's callback
 *   - the save whose clear byte says the game was finished is reported as such, with the six
 *     bytes of its records the game takes over
 *   - Episode I's store is not written
 * No game data is used. */
#include "engine/zgs_saves.h"
#include "main/xgl_mc_request.h"
#include "x2_saves.h"
#include "ztest.h"
#include "zohar/zsv.h"

#include <stdio.h>
#include <string.h>

/* An Episode I save block (0x163B0 bytes): the byte the check reads at 0x10250 is 10 for a finished
 * game, and the six bytes it passes on are at 0x10418 to 0x10D18. */
#define X1_SAVE_BYTES 0x163B0
#define X1_CLEAR_BYTE 0x10250
#define MC_REQ_CHECK_OLD 8
#define MC_CALLBACK_NO_DATA (-2)

static const unsigned int kX1InfoOffsets[6] = {0x10418, 0x10598, 0x10718, 0x10A18, 0x10B98, 0x10D18};
static unsigned char x1_block[X1_SAVE_BYTES];
/* The check's work buffer: the slot table, then the save from 0x2000 on. */
static _Alignas(64) unsigned char check_work[0x2000 + X1_SAVE_BYTES];
static char work[512];

static int old_calls, old_finished, old_end;
static unsigned char old_info[8];

static int old_data_callback(int code, unsigned char *data) {
    if (code == 0) {
        old_calls++;
        if (data[0] == 1) {
            old_finished++;
            memcpy(old_info, data, sizeof(old_info));
        }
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

static void write_x1_save(ZsvStore *store, int slot, int finished, unsigned char info) {
    memset(x1_block, 0, sizeof(x1_block));
    x1_block[X1_CLEAR_BYTE] = finished ? 10 : 3;
    for (int i = 0; i < 6; i++)
        x1_block[kX1InfoOffsets[i]] = (unsigned char)(info + i);
    ZTEST_CHECK_EQ(zsv_slot_write(store, slot, x1_block, X1_SAVE_BYTES), Z_OK);
}

static void run_old_check(void) {
    McRequestParam request = {0};
    int result = 0;

    old_calls = old_finished = old_end = 0;
    memset(old_info, 0, sizeof(old_info));
    request.data = check_work;
    request.callback = (int (*)())old_data_callback;
    x2_xglMcCardInit();
    x2_xglMcRequest(0, MC_REQ_CHECK_OLD, &request, &result);
    for (int step = 0; step < 1000 && old_end == 0; step++)
        x2_xglMcMain();
}

int main(int argc, char **argv) {
    snprintf(work, sizeof(work), "%s/test_x2_episode1_saves_work", argc > 1 ? argv[1] : ".");
    ZsvStore *own = open_store("x2", &zgs_save_home_x2);
    ZsvStore *x1 = open_store("x1", &zgs_save_home_x1);
    x2_saves_set_stores(own, x1);

    /* No Episode I save: the search ends without data. */
    run_old_check();
    ZTEST_CHECK_EQ(old_end, MC_CALLBACK_NO_DATA);
    ZTEST_CHECK_EQ(old_calls, 0);

    /* One save in the middle of the game and one of the finished game. */
    write_x1_save(x1, 3, 0, 0x20);
    write_x1_save(x1, 41, 1, 0x40);
    run_old_check();
    ZTEST_CHECK_EQ(old_end, MC_CALLBACK_NO_DATA);
    ZTEST_CHECK_EQ(old_calls, 2);
    ZTEST_CHECK_EQ(old_finished, 1);
    ZTEST_CHECK_EQ(old_info[1], 0x40);
    ZTEST_CHECK_EQ(old_info[2], 0x41);
    ZTEST_CHECK_EQ(old_info[3], 0x42);
    ZTEST_CHECK_EQ(old_info[4], 0);
    ZTEST_CHECK_EQ(old_info[5], 0x43);
    ZTEST_CHECK_EQ(old_info[6], 0x44);
    ZTEST_CHECK_EQ(old_info[7], 0x45);

    /* Episode I's saves stay as they were. */
    ZTEST_CHECK_EQ(zsv_slot_read(x1, 41, x1_block, X1_SAVE_BYTES), Z_OK);
    ZTEST_CHECK_EQ(x1_block[X1_CLEAR_BYTE], 10);
    ZTEST_CHECK_EQ(x1_block[kX1InfoOffsets[0]], 0x40);

    /* The folders of the user's data: the program the code follows in <game>/saves, another one apart. */
    char folder[1024];
    size_t length;
    if (zgs_saves_folder(&zgs_save_home_x1, 0, folder, sizeof(folder)) == Z_OK) {
        length = strlen(folder);
        ZTEST_CHECK(length >= 8 && strcmp(folder + length - 8, "x1/saves") == 0);
        ZTEST_CHECK_EQ(zgs_saves_folder(&zgs_save_home_x2, "SLPS-25368", folder, sizeof(folder)), Z_OK);
        length = strlen(folder);
        ZTEST_CHECK(length >= 19 && strcmp(folder + length - 19, "x2/saves-SLPS-25368") == 0);
        /* Room for the user's data folder but not for the game's folder in it. */
        ZTEST_CHECK_EQ(zgs_saves_folder(&zgs_save_home_x2, 0, folder, length - 19 + 4), Z_ERROR_RANGE);
    }

    x2_saves_set_stores(0, 0);
    zsv_store_close(x1);
    zsv_store_close(own);
    ZTEST_END();
}
