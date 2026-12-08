/* Which release's program the Episode III module is running (x3_release.h). */
#include "x3_release.h"

#include <string.h>

static int isJapanese;

void x3_release_set(const char *program) {
    isJapanese = program && strcmp(program, X3_PROGRAM_JAPAN) == 0;
}

int x3_release_is_japanese(void) {
    return isJapanese;
}
