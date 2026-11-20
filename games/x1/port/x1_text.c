/* The game text of Episode I: the game's description for the shared reader
 * (engine/zgs_text.h). */
#define X1_TEXT_KEYS
#include "x1_text.h"

static ZgsTextState state;
static const ZgsTextGame game = {
    "x1.text", x1_text_units, (int)(sizeof(x1_text_units) / sizeof(x1_text_units[0])), x1_text_keys, X1_TEXT_COUNT,
    &state,
};

const char *x1_text(X1TextId id) {
    return zgs_text(&game, (int)id);
}

void x1_text_register_cells(const X1TextCellList *list) {
    zgs_text_register_cells(&game, list);
}

int x1_text_mount(ZfsSystem *fs, const char *language) {
    return zgs_text_mount(&game, fs, language ? language : X1_TEXT_LANGUAGE);
}

void x1_text_fill_range(const void *start, const void *stop) {
    zgs_text_fill_range(&game, start, stop);
}

int x1_text_fault_count(void) {
    return zgs_text_fault_count(&game);
}
