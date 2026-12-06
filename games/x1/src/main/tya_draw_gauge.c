#include "common.h"
#include "shared.h"
#include "tya_draw_gauge.h"
#include "main/tya_draw_gauge.h"
#include "main/nml_model_set.h"
#include "x1_field_screens.h"
#include "x1_frame.h"
#include "x1_nml.h"

extern void x1_nmlModelDirectDraw(int mode, void (*draw)(void *user), void *user);

enum { TYA_GAUGE_COORDINATE_SCALE = 0x10, TYA_GAUGE_X_ORIGIN = 0x6FF8, TYA_GAUGE_Y_ORIGIN = 0x71F7 };

/* The two rectangles of one gauge in the drawing space of the field screens (4 fraction
 * bits, origin included), their depth and colors. */
typedef struct TyaGaugeRecord {
    int left_x;
    int top_y;
    int fill_x;
    int right_x;
    int bottom_y;
    u32 depth;
    u32 filled_rgba;
    u32 unfilled_rgba;
    int anchor; /* the interface anchor current when the gauge was queued (x1_frame_anchor) */
} TyaGaugeRecord;

/*
 * The gauge at its place of the model library's flush. The original's direct data set the
 * depth test "greater" without the alpha test (TEST 0x70000) and drew two sprites (PRIM 6:
 * flat, untextured, no blending), each with its color and two corners at the given depth.
 * The other registers (the depth buffer mask among them) were those of the flush at this
 * place, which x1_nmlModelDirectState gives. Across a wide picture the gauge keeps the
 * anchor of the screen that queued it.
 */
static void tya_gauge_draw(void *user) {
    const TyaGaugeRecord *gauge = user;
    ZrFrame *frame = x1_screen_frame();
    Zr2dVertex corners[2];
    ZrState state;
    uint32_t depth;

    if (frame == 0) {
        return;
    }
    x1_nmlModelDirectState(&state);
    state.blend = ZR_BLEND_NONE;
    state.alpha_test = ZR_ATEST_ALWAYS;
    state.depth_test = ZR_DEPTH_GREATER;
    state.texture.kind = ZR_TEXTURE_NONE;
    state.fog = 0;
    /* The flush's state places by the picture's own coordinates: the gauge takes the anchor
     * of its screen instead. The flush's scissor, the whole picture here, does not go with
     * that anchor and is left out. */
    state.anchor = ZR_ANCHOR_CENTRE;
    state.scissor_enable = 0;
    x1_frame_anchor_apply(gauge->anchor);
    zr_2d_set_state(frame, &state);
    depth = x1_screen_depth(gauge->depth);
    x1_screen_vertex(&corners[0], gauge->left_x, gauge->top_y, depth, gauge->filled_rgba, 0.0f, 0.0f);
    x1_screen_vertex(&corners[1], gauge->fill_x, gauge->bottom_y, depth, gauge->filled_rgba, 0.0f, 0.0f);
    zr_2d_sprite(frame, corners);
    x1_screen_vertex(&corners[0], gauge->fill_x, gauge->top_y, depth, gauge->unfilled_rgba, 0.0f, 0.0f);
    x1_screen_vertex(&corners[1], gauge->right_x, gauge->bottom_y, depth, gauge->unfilled_rgba, 0.0f, 0.0f);
    zr_2d_sprite(frame, corners);
    x1_frame_anchor_apply(x1_frame_anchor());
}

/*
 * Draws a horizontal gauge as two rectangles: a filled part whose width is current / maximum of the
 * gauge width (clamped to 0..width), and the unfilled rest. Coordinates are scaled by 0x10 and offset
 * by the gauge origin. The original sent the two sprites as direct data of mode 1
 * (nmlModelDirectSend), the gauge is queued for the same place of the flush.
 */
void x1_tyaDrawGauge(TyaGaugeArgs *gauge) {
    TyaGaugeRecord *record;
    int fill_width;

    record = x1_nml_frame_alloc(sizeof(*record));
    if (record == 0) {
        return;
    }
    record->left_x = (gauge->x * TYA_GAUGE_COORDINATE_SCALE) + TYA_GAUGE_X_ORIGIN;
    record->top_y = (gauge->y * TYA_GAUGE_COORDINATE_SCALE) + TYA_GAUGE_Y_ORIGIN;
    record->right_x = record->left_x + (gauge->width * TYA_GAUGE_COORDINATE_SCALE);
    record->bottom_y = record->top_y + (gauge->height * TYA_GAUGE_COORDINATE_SCALE);
    fill_width = (gauge->current * gauge->width) / gauge->maximum;
    if (fill_width < 0) {
        fill_width = 0;
    }
    if (gauge->width < fill_width) {
        fill_width = gauge->width;
    }
    record->fill_x = record->left_x + (fill_width * TYA_GAUGE_COORDINATE_SCALE);
    record->depth = gauge->vertex_attribute;
    record->anchor = x1_frame_anchor();
    record->filled_rgba = x1_screen_rgba(gauge->filled_color[0], gauge->filled_color[1], gauge->filled_color[2],
                                         gauge->filled_color[3]);
    record->unfilled_rgba = x1_screen_rgba(gauge->unfilled_color[0], gauge->unfilled_color[1],
                                           gauge->unfilled_color[2], gauge->unfilled_color[3]);
    x1_nmlModelDirectDraw(1, tya_gauge_draw, record);
}
