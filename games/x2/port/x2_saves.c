/* Holds the save stores that the game's memory card module reads and writes (x2_saves.h). */
#include "x2_saves.h"

#include "engine/zgs_saves.h"

#include <stdio.h>
#include <string.h>

static ZgsSaveStore sOwn, sEarlier;
/* The program the module's code follows keeps the folder x2/saves (engine/zgs_saves.h). */
static char sProgram[17];

static const char *own_program(void) {
    return sProgram[0] ? sProgram : zgs_save_home_x2.own_program;
}

void x2_saves_set_program(const char *program) {
    snprintf(sProgram, sizeof(sProgram), "%s", program && program[0] ? program : zgs_save_home_x2.own_program);
}

void x2_saves_set_stores(ZsvStore *own, ZsvStore *episode1) {
    sOwn.given = own;
    sEarlier.given = episode1;
}

ZsvStore *x2_saves_store(void) {
    return zgs_saves_store(&sOwn, &zgs_save_home_x2, own_program());
}

ZsvStore *x2_saves_store_open(const char *program) {
    return zgs_saves_open(&zgs_save_home_x2, program);
}

ZsvStore *x2_saves_episode1_store(void) {
    /* The North American program looks for the saves of Episode I's North American program, in
     * Episode I's own store; another program reads none of them. */
    if (!sEarlier.given && strcmp(own_program(), zgs_save_home_x2.own_program) != 0)
        return 0;
    return zgs_saves_store(&sEarlier, &zgs_save_home_x1, zgs_save_home_x1.own_program);
}

ZsvStore *x2_saves_no_store(void) {
    return 0;
}
