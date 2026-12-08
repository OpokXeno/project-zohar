/*
 * OV02 original TU 23: 0x00a8abb0..0x00a8ac10 (3 functions)
 */
#include "common.h"
#include "main/sceneStateLayout.h"
#include "ov02/scene_layout_text.h"

/* Clears the scene layout message line (captionHide). Called by the battle sequence (tu045, tu000) and scene_load. */
void x3_sceneLayoutTextClear(void) {
    x3_captionHide();
}

/* Shows a string-table text as the scene layout message line (captionShow with both draw flags 0). Used by the msgOn
 * native and scene_load. It sets no event flag. */
void x3_sceneLayoutTextShow(char *text) {
    if (text != 0) {
        x3_captionShow(text, 0, 0);
    }
}

/* Same body as sceneLayoutTextClear: clears the scene layout text at once; called from tu000 and scene_load. */
void x3_sceneLayoutTextClearNow(void) {
    x3_captionHide();
}
