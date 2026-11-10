/* Holds the save store that the game's memory card module (main/xgl_mc.c) reads and writes. */
#include "x1_saves.h"

#include "zohar/zlog.h"
#include "zohar/zp.h"

#include <stdio.h>
#include <string.h>

#define X1_SAVE_SLOTS 99

static ZsvStore *sGiven;
static ZsvStore *sOwn;
static int sOpenTried;

void x1_saves_set_store(ZsvStore *store) {
    sGiven = store;
}

ZsvStore *x1_saves_store(void) {
    char folder[1024];
    size_t length;

    if (sGiven)
        return sGiven;
    if (sOpenTried)
        return sOwn;
    /* One attempt per run: a folder that cannot be used does not start working between two frames. */
    sOpenTried = 1;
    if (zp_path(ZP_PATH_USER_DATA, folder, sizeof(folder)) != Z_OK) {
        zlog_write(zlog_channel("x1"), ZLOG_ERROR, "saves: the user data folder is not available");
        return 0;
    }
    /* zp_path ends the folder with a separator. */
    length = strlen(folder);
    if (length + sizeof("x1/saves") > sizeof(folder)) {
        zlog_write(zlog_channel("x1"), ZLOG_ERROR, "saves: the user data folder name is too long");
        return 0;
    }
    memcpy(folder + length, "x1/saves", sizeof("x1/saves"));
    sOwn = zsv_store_open(folder, "x1", "SLUS-20469", X1_SAVE_SLOTS);
    if (!sOwn)
        zlog_write(zlog_channel("x1"), ZLOG_ERROR, "saves: cannot open the store in %s", folder);
    return sOwn;
}
