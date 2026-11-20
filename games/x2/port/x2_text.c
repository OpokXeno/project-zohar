/* The game text of Episode II: the game's description for the shared reader
 * (engine/zgs_text.h). */
#define X2_TEXT_KEYS
#include "x2_text.h"

static ZgsTextState state;
static const ZgsTextGame game = {
    "x2.text", x2_text_units, (int)(sizeof(x2_text_units) / sizeof(x2_text_units[0])), x2_text_keys, X2_TEXT_COUNT,
    &state,
};

const char *x2_text(X2TextId id) {
    return zgs_text(&game, (int)id);
}

void x2_text_register_cells(const X2TextCellList *list) {
    zgs_text_register_cells(&game, list);
}

int x2_text_mount(ZfsSystem *fs, const char *language) {
    return zgs_text_mount(&game, fs, language ? language : X2_TEXT_LANGUAGE);
}

void x2_text_fill_range(const void *start, const void *stop) {
    zgs_text_fill_range(&game, start, stop);
}

int x2_text_fault_count(void) {
    return zgs_text_fault_count(&game);
}
