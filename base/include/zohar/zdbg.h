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
void zdbg_overlay_destroy(ZdbgOverlay *o);
/* Adds a panel. The draw function builds the panel's contents with the interface library. */
void zdbg_register_panel(ZdbgOverlay *o, const char *name, void (*draw)(void *user), void *user);
/* Makes the overlay show one panel that fills the window, without the menu bar and the
 * built-in panels. The launcher's interface uses this. */
void zdbg_overlay_set_single_panel(ZdbgOverlay *o, const char *title, void (*draw)(void *user), void *user);
void zdbg_overlay_set_visible(ZdbgOverlay *o, bool visible);
bool zdbg_overlay_visible(const ZdbgOverlay *o);
/* Hands an event to the overlay. Returns true when the overlay used it and the game must not. */
bool zdbg_overlay_event(ZdbgOverlay *o, const ZpEvent *event);
/* Builds this frame's overlay. The list stays valid until the next call. Null when hidden. */
const ZrGpuUiList *zdbg_overlay_build(ZdbgOverlay *o);

/* Frame statistics, shown by the built-in panel. */
void zdbg_frame_stats_add(ZdbgOverlay *o, uint64_t present_interval_ns, uint64_t frame_work_ns);

ZOHAR_EXTERN_C_END

#endif
