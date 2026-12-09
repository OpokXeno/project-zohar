/* The panel "Render views" (base.render_views) and its actions, over the debug views of the
 * renderer (zohar/zr_views.h):
 *   render.view name=normal|wireframe|wireframe_over|depth|no_textures|textures_only|overdraw|states
 *   render.option name=ID on=0|1   (hide_2d, hide_scene, hide_effects, hide_fog, hide_interface, hide_family_N for
 *                                   the scene families 1 to 7, depth_linear)
 *   render.step n=N                (0: every draw; N: only the first N draws, the last one marked)
 *   render.depth_range percent=P   (the far end of the depth ramp, 1 to 100 % of the projection's)
 *   render.heat max=N              (the overdraw count shown white)
 * The views only look at the picture: the panel and the actions are for everyone, not behind the
 * tester tools. Works for every game. Calls are for the main thread. */
#ifndef ZOHAR_ZDBG_RENDER_VIEWS_H
#define ZOHAR_ZDBG_RENDER_VIEWS_H

#include "zohar/zbase.h"
#include "zohar/zr.h"

ZOHAR_EXTERN_C_BEGIN

/* Registers the panel and the actions for the views of this context (null: they say that there is
 * no renderer). */
void zdbg_render_views_register(ZrContext *render);

ZOHAR_EXTERN_C_END

#endif
