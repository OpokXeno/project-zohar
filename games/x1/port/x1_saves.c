/* Holds the save store that the game's memory card module (main/xgl_mc.c) reads and writes. */
#include "x1_saves.h"

#include "zohar/zlog.h"
#include "zohar/zp.h"

#include <stdio.h>
#include <string.h>

#define X1_SAVE_SLOTS 99

/* The program the module's code follows. Its saves keep the folder x1/saves. */
#define X1_OWN_PROGRAM "SLUS-20469"

static ZsvStore *sGiven;
static ZsvStore *sOwn;
static int sOpenTried;
static char sProgram[17] = X1_OWN_PROGRAM;

void x1_saves_set_store(ZsvStore *store) {
    sGiven = store;
}

void x1_saves_set_program(const char *program) {
    snprintf(sProgram, sizeof(sProgram), "%s", program && program[0] ? program : X1_OWN_PROGRAM);
}

const char *x1_saves_program(void) {
    return sProgram;
}

int x1_saves_folder(char *folder, size_t size) {
    size_t length;

    if (zp_path(ZP_PATH_USER_DATA, folder, size) != Z_OK)
        return Z_ERROR_NOT_FOUND;
    /* zp_path ends the folder with a separator. The saves of another program are kept apart, in a
     * folder of their own. */
    length = strlen(folder);
    if (strcmp(sProgram, X1_OWN_PROGRAM) == 0) {
        if (snprintf(folder + length, size - length, "x1/saves") >= (int)(size - length))
            return Z_ERROR_RANGE;
    } else if (snprintf(folder + length, size - length, "x1/saves-%s", sProgram) >= (int)(size - length)) {
        return Z_ERROR_RANGE;
    }
    return Z_OK;
}

ZsvStore *x1_saves_store(void) {
    char folder[1024];
    int result;

    if (sGiven)
        return sGiven;
    if (sOpenTried)
        return sOwn;
    /* One attempt per run: a folder that cannot be used does not start working between two frames. */
    sOpenTried = 1;
    result = x1_saves_folder(folder, sizeof(folder));
    if (result != Z_OK) {
        zlog_write(zlog_channel("x1"), ZLOG_ERROR,
                   result == Z_ERROR_RANGE ? "saves: the user data folder name is too long"
                                           : "saves: the user data folder is not available");
        return 0;
    }
    sOwn = zsv_store_open(folder, "x1", sProgram, X1_SAVE_SLOTS);
    if (!sOwn)
        zlog_write(zlog_channel("x1"), ZLOG_ERROR, "saves: cannot open the store in %s", folder);
    return sOwn;
}
