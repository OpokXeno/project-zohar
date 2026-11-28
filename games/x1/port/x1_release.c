#include "x1_release.h"

#include <string.h>

static int japanese;

void x1_release_set(const char *program) {
    japanese = program != 0 && strcmp(program, X1_PROGRAM_JAPAN) == 0;
}

int x1_release_is_japanese(void) {
    return japanese;
}
