/* The textured quad of the shard field (x3_shard.h). */
#include "common.h"
#include "x3_shard.h"
#include "x3_draw.h"
#include "x3_frame.h"
#include "x3_gs_page.h"
#include "main/xgl_render.h"
#include "zohar/zr.h"

/* The shard quad is a fan of four vertices, alpha blended as source times source alpha plus destination, with the
 * work page as texture (modulated, linear) and depth neither tested nor written. */
void x3_shardQuadDraw(const X3ShardCorner corners[4], uint32_t colourA, uint32_t colourB, float t0, float t1) {
    static const float cornerU[4] = {0.0f, 0.4f, 0.4f, 0.0f};
    ZrFrame *frame;
    ZrState state;
    Zr2dVertex vertices[4];
    float cornerV[4];
    int slot;
    int i;

    if (x3_frame_session() == 0) {
        return;
    }
    frame = x3_frame_current();
    if (frame == 0) {
        return;
    }
    slot = x3_gsPageTexture(x3_gsPageOfBase(x3_gRenderStateBlock.work_buffer_base));
    if (slot < 0) {
        return;
    }
    cornerV[0] = t0;
    cornerV[1] = t0;
    cornerV[2] = t1;
    cornerV[3] = t1;
    x3_gsPageDone();
    x3_gsPageState(&state, slot, 1, 1);
    x3_draw_blend(&state, 0, 2, 0, 1, 0);
    for (i = 0; i < 4; i++) {
        /* the texture place in sixteenths of a texel of the 512 by 512 texture */
        x3_gsPageVertex(&vertices[i], X3_DRAW_X(corners[i].x), X3_DRAW_Y(corners[i].y), (uint32_t)corners[i].z,
                        i < 2 ? colourA : colourB, (int)(cornerU[i] * 512.0f * 16.0f),
                        (int)(cornerV[i] * 512.0f * 16.0f));
        vertices[i].q = corners[i].w;
    }
    zr_2d_set_state(frame, &state);
    zr_2d_fan(frame, vertices, 4);
}
