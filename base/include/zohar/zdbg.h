/* Debug overlay: a registry of panels drawn over the presented picture.
 *
 * All calls are for the main thread, except zdbg_frame_stats_add which may come from the render thread. */
#ifndef ZOHAR_ZDBG_H
#define ZOHAR_ZDBG_H

#include "zohar/zbase.h"
#include "zohar/zp.h"
#include "zohar/zr_gpu.h"

ZOHAR_EXTERN_C_BEGIN

typedef struct ZdbgOverlay ZdbgOverlay;

ZdbgOverlay *zdbg_overlay_create(ZpWindow *window, ZrGpuDevice *gpu);
/* Adds the overlay's own interface strings (zstr.h), so that they can be listed without an
 * overlay. zdbg_overlay_create does it too. */
void zdbg_register_strings(void);
void zdbg_overlay_destroy(ZdbgOverlay *o);
/* Adds a panel. The draw function builds the panel's contents with the interface library. */
void zdbg_register_panel(ZdbgOverlay *o, const char *name, void (*draw)(void *user), void *user);
/* Makes the overlay show one panel that fills the window, without the menu bar and the
 * built-in panels. The launcher's interface uses this. */
void zdbg_overlay_set_single_panel(ZdbgOverlay *o, const char *title, void (*draw)(void *user), void *user);
/* Opens the panels whose name contains one of the words of a comma separated list (case does
 * not matter), arranged side by side so that a picture of the window shows all of them.
 * Every other panel is closed. Panels added later are matched as well. Returns the number of panels opened. */
int zdbg_overlay_open_panels(ZdbgOverlay *o, const char *words);
/* Shows or hides the debug panels and their menu bar. */
void zdbg_overlay_set_visible(ZdbgOverlay *o, bool visible);
bool zdbg_overlay_visible(const ZdbgOverlay *o);
/* A page drawn in one window at the centre, opened and closed apart from the debug panels: the
 * in-game settings page. title is a key of the interface strings (zstr.h) or a plain title.
 * The menu bar of the debug panels gets an entry that opens it. */
void zdbg_overlay_set_page(ZdbgOverlay *o, const char *title, void (*draw)(void *user), void *user);
void zdbg_overlay_set_page_open(ZdbgOverlay *o, bool open);
bool zdbg_overlay_page_open(const ZdbgOverlay *o);
/* Whether the overlay is drawn and takes input: the debug panels are shown or the page is open. */
bool zdbg_overlay_active(const ZdbgOverlay *o);
/* Whether the overlay takes the keyboard and the gamepad from the game: while the settings page
 * or a single panel is open, or a text field of a debug panel is being typed into. The debug
 * panels alone leave them with the game and are worked with the mouse. */
bool zdbg_overlay_takes_input(const ZdbgOverlay *o);
/* The overlay's font: a TrueType or OpenType file at a size in pixels (0 for the built-in
 * size), or null or "" for the built-in font, which has the Latin letters of ISO 8859-1 only. A
 * language in another script needs a font file that has its letters. It takes effect at the next
 * build. Returns Z_ERROR_NOT_FOUND, and keeps the font in use, for a file that cannot be read. */
int zdbg_overlay_set_font(ZdbgOverlay *o, const char *path, float size);
/* Hands an event to the overlay. Returns true when the overlay used it and the game must not. */
bool zdbg_overlay_event(ZdbgOverlay *o, const ZpEvent *event);
/* Builds this frame's overlay. The list stays valid until the next call. Null when hidden. */
const ZrGpuUiList *zdbg_overlay_build(ZdbgOverlay *o);

/* Frame statistics, shown by the built-in panel. */
void zdbg_frame_stats_add(ZdbgOverlay *o, uint64_t present_interval_ns, uint64_t frame_work_ns);

/* ---- Drawing in a panel from C ----
 *
 * Thin wrappers of the interface library for the draw functions of panels that are written in
 * C. They are valid only inside a panel's draw function. A label may end in "##id" to tell
 * equal labels apart, and the part after the marks is not shown. */

void zdbg_text(const char *format, ...) ZOHAR_PRINTF(1, 2);
/* color: red in the low byte, then green, blue and alpha. */
void zdbg_text_colored(uint32_t rgba, const char *format, ...) ZOHAR_PRINTF(2, 3);
void zdbg_separator(void);
void zdbg_same_line(void);
bool zdbg_button(const char *label);
bool zdbg_checkbox(const char *label, bool *value);
/* Returns true when the user changed the value. */
bool zdbg_input_int(const char *label, int *value);
bool zdbg_input_text(const char *label, char *text, size_t size);
bool zdbg_selectable(const char *label, bool selected);
/* A bar filled to fraction (0 to 1) with the text on it. width 0 fills the panel's width. */
void zdbg_progress_bar(float fraction, float width, const char *text);
void zdbg_plot_lines(const char *label, const float *values, int count, int offset, float min, float max, float height);
void zdbg_push_id(int id);
void zdbg_pop_id(void);
/* A header that folds its contents. Returns true while open. */
bool zdbg_collapsing_header(const char *label, bool open_at_first);
/* Tables: begin, then one zdbg_table_column per column and zdbg_table_headers, then rows made of
 * zdbg_table_next_row and one zdbg_table_next_column per cell. zdbg_end_table only when begin
 * returned true. scroll_height > 0 makes the table scroll in a box of that height. */
bool zdbg_begin_table(const char *id, int columns, float scroll_height);
void zdbg_table_column(const char *name);
void zdbg_table_headers(void);
void zdbg_table_next_row(void);
void zdbg_table_next_column(void);
void zdbg_end_table(void);
/* A scrolling box. Returns true while it is drawn, and zdbg_end_child follows either way. */
bool zdbg_begin_child(const char *id, float width, float height);
void zdbg_end_child(void);
/* Scrolls the current box or panel to its end when it was at the end (a log that follows). */
void zdbg_scroll_to_end_if_at_end(void);

ZOHAR_EXTERN_C_END

#endif
