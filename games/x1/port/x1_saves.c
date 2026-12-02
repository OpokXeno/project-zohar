/* Holds the save store that the game's memory card module (main/xgl_mc.c) reads and writes. */
#include "x1_saves.h"

#include "engine/zgs_saves.h"

#include <stdio.h>

static ZgsSaveStore sStore;
/* The program the module's code follows keeps the folder x1/saves (engine/zgs_saves.h). */
static char sProgram[17];

void x1_saves_set_store(ZsvStore *store) {
    sStore.given = store;
}

void x1_saves_set_program(const char *program) {
    snprintf(sProgram, sizeof(sProgram), "%s", program && program[0] ? program : zgs_save_home_x1.own_program);
}

const char *x1_saves_program(void) {
    return sProgram[0] ? sProgram : zgs_save_home_x1.own_program;
}

int x1_saves_folder(char *folder, size_t size) {
    return zgs_saves_folder(&zgs_save_home_x1, x1_saves_program(), folder, size);
}

ZsvStore *x1_saves_store(void) {
    return zgs_saves_store(&sStore, &zgs_save_home_x1, x1_saves_program());
}
