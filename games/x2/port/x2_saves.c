/* Holds the save stores that the game's memory card module reads and writes (x2_saves.h). */
#include "x2_saves.h"

#include "zohar/zlog.h"
#include "zohar/zp.h"

#include <stdio.h>
#include <string.h>

#define X2_SAVE_SLOTS 100
#define X1_SAVE_SLOTS 99

typedef struct SaveStore {
    ZsvStore *given;
    ZsvStore *own;
    int tried;
} SaveStore;

/* The program the module's code follows. Its saves keep the folder x2/saves. */
#define X2_OWN_PROGRAM "SLUS-20892"

static SaveStore sOwn, sEpisode1;
static char sProgram[17] = X2_OWN_PROGRAM;

void x2_saves_set_program(const char *program) {
    snprintf(sProgram, sizeof(sProgram), "%s", program && program[0] ? program : X2_OWN_PROGRAM);
}

void x2_saves_set_stores(ZsvStore *own, ZsvStore *episode1) {
    sOwn.given = own;
    sEpisode1.given = episode1;
}

static ZsvStore *store_open(SaveStore *store, const char *sub_folder, const char *game_id, const char *data_set,
                            int slots) {
    char folder[1024];
    size_t length, sub_length = strlen(sub_folder) + 1;

    if (store->given)
        return store->given;
    if (store->tried)
        return store->own;
    /* One attempt per run: a folder that cannot be used does not start working between two frames. */
    store->tried = 1;
    if (zp_path(ZP_PATH_USER_DATA, folder, sizeof(folder)) != Z_OK) {
        zlog_write(zlog_channel("x2"), ZLOG_ERROR, "saves: the user data folder is not available");
        return 0;
    }
    /* zp_path ends the folder with a separator. */
    length = strlen(folder);
    if (length + sub_length > sizeof(folder)) {
        zlog_write(zlog_channel("x2"), ZLOG_ERROR, "saves: the user data folder name is too long");
        return 0;
    }
    memcpy(folder + length, sub_folder, sub_length);
    store->own = zsv_store_open(folder, game_id, data_set, slots);
    if (!store->own)
        zlog_write(zlog_channel("x2"), ZLOG_ERROR, "saves: cannot open the store in %s", folder);
    return store->own;
}

ZsvStore *x2_saves_store(void) {
    char sub_folder[64];

    /* The saves of another program are kept apart, in a folder of their own. */
    if (strcmp(sProgram, X2_OWN_PROGRAM) == 0)
        return store_open(&sOwn, "x2/saves", "x2", sProgram, X2_SAVE_SLOTS);
    snprintf(sub_folder, sizeof(sub_folder), "x2/saves-%s", sProgram);
    return store_open(&sOwn, sub_folder, "x2", sProgram, X2_SAVE_SLOTS);
}

ZsvStore *x2_saves_store_open(const char *program) {
    SaveStore fresh = {0};
    char sub_folder[64];
    const char *label = program && program[0] ? program : X2_OWN_PROGRAM;

    if (strcmp(label, X2_OWN_PROGRAM) == 0)
        snprintf(sub_folder, sizeof(sub_folder), "x2/saves");
    else
        snprintf(sub_folder, sizeof(sub_folder), "x2/saves-%s", label);
    return store_open(&fresh, sub_folder, "x2", label, X2_SAVE_SLOTS);
}

ZsvStore *x2_saves_episode1_store(void) {
    /* The same folder and identity as Episode I's own store. The North American program looks for
     * the saves of Episode I's North American program; another program reads none of them. */
    if (!sEpisode1.given && strcmp(sProgram, X2_OWN_PROGRAM) != 0)
        return 0;
    return store_open(&sEpisode1, "x1/saves", "x1", "SLUS-20469", X1_SAVE_SLOTS);
}

ZsvStore *x2_saves_no_store(void) {
    return 0;
}
