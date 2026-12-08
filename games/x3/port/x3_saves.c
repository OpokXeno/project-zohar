/* Holds the save stores that the game's memory card module reads and writes (x3_saves.h). */
#include "x3_saves.h"

#include "x3_release.h"
#include "engine/zgs_saves.h"

#include <stdio.h>
#include <string.h>

static ZgsSaveStore sOwn, sEarlier;
/* The program the module's code follows keeps the folder x3/saves (engine/zgs_saves.h). */
static char sProgram[17];

static const char *own_program(void) {
    return sProgram[0] ? sProgram : zgs_save_home_x3.own_program;
}

void x3_saves_set_program(const char *program) {
    snprintf(sProgram, sizeof(sProgram), "%s", program && program[0] ? program : zgs_save_home_x3.own_program);
}

void x3_saves_set_stores(ZsvStore *own, ZsvStore *episode2) {
    sOwn.given = own;
    sEarlier.given = episode2;
}

ZsvStore *x3_saves_store(void) {
    return zgs_saves_store(&sOwn, &zgs_save_home_x3, own_program());
}

ZsvStore *x3_saves_store_open(const char *program) {
    return zgs_saves_open(&zgs_save_home_x3, program);
}

ZsvStore *x3_saves_episode2_store(void) {
    /* Each release looks for the saves of Episode II of the same region, in Episode II's store,
     * which holds the finished game the bonus asks for. Another program reads none of them. */
    if (!sEarlier.given) {
        if (strcmp(own_program(), X3_PROGRAM_JAPAN) == 0)
            return zgs_saves_store(&sEarlier, &zgs_save_home_x2, "SLPS-25368");
        if (strcmp(own_program(), zgs_save_home_x3.own_program) != 0)
            return 0;
    }
    return zgs_saves_store(&sEarlier, &zgs_save_home_x2, zgs_save_home_x2.own_program);
}

ZsvStore *x3_saves_no_store(void) {
    return 0;
}
