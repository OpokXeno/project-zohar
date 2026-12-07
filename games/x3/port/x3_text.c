/* The game text of Episode III: the game's description for the shared reader
 * (engine/zgs_text.h). */
#define X3_TEXT_KEYS
#include "x3_text.h"

static ZgsTextState state;
static const ZgsTextGame game = {
    "x3.text", x3_text_units, (int)(sizeof(x3_text_units) / sizeof(x3_text_units[0])), x3_text_keys, X3_TEXT_COUNT,
    &state,
};

const char *x3_text(X3TextId id) {
    return zgs_text(&game, (int)id);
}

void x3_text_register_cells(const X3TextCellList *list) {
    zgs_text_register_cells(&game, list);
}

int x3_text_mount(ZfsSystem *fs, const char *language) {
    return zgs_text_mount(&game, fs, language ? language : X3_TEXT_LANGUAGE);
}

void x3_text_fill_range(const void *start, const void *stop) {
    zgs_text_fill_range(&game, start, stop);
}

int x3_text_fault_count(void) {
    return zgs_text_fault_count(&game);
}
