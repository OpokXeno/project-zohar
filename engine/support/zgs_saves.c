/* Where each game of the series keeps its saves (engine/zgs_saves.h). */
#include "engine/zgs_saves.h"

#include "zohar/zlog.h"
#include "zohar/zp.h"

#include <stdio.h>
#include <string.h>

const ZgsSaveHome zgs_save_home_x1 = {"x1", "SLUS-20469", 99};
const ZgsSaveHome zgs_save_home_x2 = {"x2", "SLUS-20892", 100};
const ZgsSaveHome zgs_save_home_x3 = {"x3", "SLUS-21389", 100};

static const char *program_of(const ZgsSaveHome *home, const char *program) {
    return program && program[0] ? program : home->own_program;
}

int zgs_saves_folder(const ZgsSaveHome *home, const char *program, char *folder, size_t size) {
    size_t length;
    int written;

    if (zp_path(ZP_PATH_USER_DATA, folder, size) != Z_OK)
        return Z_ERROR_NOT_FOUND;
    /* zp_path ends the folder with a separator. */
    length = strlen(folder);
    program = program_of(home, program);
    if (strcmp(program, home->own_program) == 0)
        written = snprintf(folder + length, size - length, "%s/saves", home->game);
    else
        written = snprintf(folder + length, size - length, "%s/saves-%s", home->game, program);
    return written < 0 || (size_t)written >= size - length ? Z_ERROR_RANGE : Z_OK;
}

ZsvStore *zgs_saves_open(const ZgsSaveHome *home, const char *program) {
    char folder[1024];
    ZsvStore *store;
    int result = zgs_saves_folder(home, program, folder, sizeof(folder));

    if (result != Z_OK) {
        zlog_write(zlog_channel(home->game), ZLOG_ERROR,
                   result == Z_ERROR_RANGE ? "saves: the user data folder name is too long"
                                           : "saves: the user data folder is not available");
        return 0;
    }
    store = zsv_store_open(folder, home->game, program_of(home, program), home->slots);
    if (!store)
        zlog_write(zlog_channel(home->game), ZLOG_ERROR, "saves: cannot open the store in %s", folder);
    return store;
}

ZsvStore *zgs_saves_store(ZgsSaveStore *store, const ZgsSaveHome *home, const char *program) {
    if (store->given)
        return store->given;
    if (!store->tried) {
        store->tried = 1;
        store->opened = zgs_saves_open(home, program);
    }
    return store->opened;
}
