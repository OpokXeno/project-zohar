/* The player's menus: documents in RmlUi's markup and style sheets (RML and RCSS, licenses/rmlui),
 * drawn over the picture.
 *
 * A Zui holds one RmlUi context the size of the window. zui_build updates and draws it into a list
 * of operations (ZrGpuStyledList, zr_gpu.h) that zr_context_set_interface hands to the render
 * services. Nothing here calls the graphics library: base/render/gpu draws the list.
 *
 * C++ callers reach the documents through RmlUi's own interface: zui_rml_context gives the
 * Rml::Context. Everything is for one thread. Textures are made and freed in zui_build and the
 * loading calls, so these run, like zr_context_set_overlay, while the render thread is idle. */
#ifndef ZOHAR_ZUI_H
#define ZOHAR_ZUI_H

#include "zohar/zbase.h"
#include "zohar/zp.h"
#include "zohar/zr_gpu.h"

ZOHAR_EXTERN_C_BEGIN

typedef struct Zui Zui;

/* A context of width x height window pixels. Starts RmlUi with the first one. */
Zui *zui_create(ZrGpuDevice *gpu, int width, int height);
/* Frees the context's documents and textures. Stops RmlUi with the last one. */
void zui_destroy(Zui *ui);
/* Loads a font file for every context under the family name and weight given (100 to 900), which
 * documents name in font-family and font-weight. A fallback face gives the characters that the
 * chosen face lacks. */
int zui_load_font(const char *path, const char *family, int weight, bool fallback);
void zui_resize(Zui *ui, int width, int height);
/* Passes the pointer, the wheel and typed text on to the documents. Keys and gamepads are the
 * caller's: a menu turns them into its own actions. Returns 1 when the pointer is over an element
 * of a document. */
int zui_event(Zui *ui, const ZpEvent *event);
/* Updates the documents (animations, transitions, layout) and draws them into a list that is valid
 * until the next call. Textures that RmlUi freed in the build before the last are destroyed here. */
const ZrGpuStyledList *zui_build(Zui *ui);
/* Frees every picture and letter that the documents have drawn, at once. The next build makes those that it
 * needs again. For a window whose size has changed: RmlUi keeps the letters of every text size, and the
 * graphics library gives a block of memory back only when nothing is left in it. The list of the last build
 * is not valid after this. */
void zui_trim(Zui *ui);
/* The Rml::Context, for C++ code. */
void *zui_rml_context(Zui *ui);
/* Gives back every texture and letter (zui_trim) and draws with gpu from now on, which can be null
 * while nothing is drawn: the device can then be destroyed and another made later. */
void zui_set_gpu(Zui *ui, ZrGpuDevice *gpu);
/* The graphics device takes textures compressed in BC7 blocks (zr_gpu_has_bc7). */
bool zui_takes_bc7(void);
/* Makes the next texture RmlUi generates, which must be of width x height, from these BC7 blocks
 * instead of the RGBA it is given: for a large picture that a callback texture makes. The blocks are
 * read at that moment; width and height are multiples of 4. */
void zui_next_texture_bc7(const void *blocks, int width, int height);

ZOHAR_EXTERN_C_END

#endif
