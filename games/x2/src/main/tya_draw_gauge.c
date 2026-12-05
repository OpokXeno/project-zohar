#include "common.h"
#include "main/xenoActor.h"
#include "main/xgl_timer0.h"
#include "debug_break.h"
#include "shared.h"
#include "main/game_data.h"
#include "main/ytachi_test.h"
#include "main/tya_draw_gauge.h"
#include "main/nml_model_set.h"

extern unsigned char x2_cameraCfSlots[];
extern unsigned char x2_cameraSlotTable[];
extern unsigned short x2_uwamonoAttachIdTable[];
extern unsigned int x2_uwamonoKeyRangeTable[];
extern float x2_uwamonoSlopeFactorTable[];
extern unsigned int x2_uwamonoSlopeDirectionTable[];
extern unsigned char x2_uwamonoProbeTemplate[];

/* The gauge's corners in sixteenths of a pixel: the original's drawing origin (1792, 1824) less 8 and 9
 * sixteenths, the bias of its 2D draws. */
#define TYA_GAUGE_COORDINATE_SCALE 0x10
#define TYA_GAUGE_X_ORIGIN 0x6FF8
#define TYA_GAUGE_Y_ORIGIN 0x71F7

/*
 * Draws a horizontal gauge filled to current / maximum of its width: two sprites without texture,
 * the filled part and the rest, each in its colour, at the depth vertex_attribute with the depth
 * test "greater". The original queued them as one packet for the group the model library plays
 * after its cameras (key 4), whose test register it set and whose depth write it left as the
 * library had it: the port writes no depth.
 */
void x2_tyaDrawGauge(TyaGaugeArgs *gauge) {
    X2DrawVertex corners[4];
    ZrState state;
    int left_x;
    int top_y;
    int right_x;
    int bottom_y;
    int fill_width;
    int fill_x;
    int i;

    left_x = (gauge->x * TYA_GAUGE_COORDINATE_SCALE) + TYA_GAUGE_X_ORIGIN;
    top_y = (gauge->y * TYA_GAUGE_COORDINATE_SCALE) + TYA_GAUGE_Y_ORIGIN;
    right_x = left_x + (gauge->width * TYA_GAUGE_COORDINATE_SCALE);
    bottom_y = top_y + (gauge->height * TYA_GAUGE_COORDINATE_SCALE);
    fill_width = (gauge->current * gauge->width) / gauge->maximum;
    if (fill_width < 0) {
        fill_width = 0;
    }
    if (gauge->width < fill_width) {
        fill_width = gauge->width;
    }
    fill_x = left_x + (fill_width * TYA_GAUGE_COORDINATE_SCALE);

    memset(corners, 0, sizeof(corners));
    corners[0].x = X2_DRAW_X(left_x);
    corners[1].x = X2_DRAW_X(fill_x);
    corners[2].x = X2_DRAW_X(fill_x);
    corners[3].x = X2_DRAW_X(right_x);
    for (i = 0; i < 4; i++) {
        const unsigned char *color = i < 2 ? gauge->filled_color : gauge->unfilled_color;

        corners[i].y = X2_DRAW_Y((i & 1) ? bottom_y : top_y);
        corners[i].z = gauge->vertex_attribute & 0xFFFFFFu;
        corners[i].rgba = (u32)color[0] | (u32)color[1] << 8 | (u32)color[2] << 16 | (u32)color[3] << 24;
    }
    x2_draw_state(&state);
    x2_draw_test(&state, 0, 0, 0, 0, 0, 0, 1, 3);
    x2_draw_depth_write(&state, 0);
    x2_nmlModelDirectPrimitives(4, &state, X2_DRAW_SPRITES, corners, 4, 0, 0);
}
