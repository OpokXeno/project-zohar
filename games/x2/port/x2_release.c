#include "x2_release.h"

#include <string.h>

static int japanese;

void x2_release_set(const char *program) {
    japanese = program != 0 && strcmp(program, X2_PROGRAM_JAPAN) == 0;
}

int x2_release_is_japanese(void) {
    return japanese;
}
