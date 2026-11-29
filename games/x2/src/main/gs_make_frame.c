#include "common.h"
#include "shared.h"
#include "main/gs_make_frame.h"

#include "main/xgl_2.h"
#include "main/gr_screen.h"

/* The picture buffers of the render state (as nml_model_set.c reads them). */
#define sRenderDisplayBase x2_sRender.display_buffer_base
#define sRenderFrameBase x2_sRender.vram.work_buffer_base
/* The draw page has no member of x2_sRender named for it yet: x2_pending.c holds it. */
extern u16 x2_sRenderFlipBase;
#define sRenderFlipBase x2_sRenderFlipBase

/* GS FRAME register value of a 512-pixel-wide (FBW 8) frame page: buffer 0 the display page (sRenderDisplayBase), 1 the
   draw page (sRenderFlipBase), 2 the work page (sRenderFrameBase); flag is not read. */
u64 x2_gsMakeFrame(int buffer, int flag) {
    switch (buffer) {
    case 0: return sRenderDisplayBase | 0x80000;
    case 1: return sRenderFlipBase | 0x80000;
    case 2: return sRenderFrameBase | 0x80000;
    default: return 0;
    }
}

/* Normalizes v in place (through a copy of it). */
void x2_xglVectorNormalInPlace(Vector4 *v) {
    Vector4 source = *v;

    x2_xglVectorNormal(v, &source);
}

/* GS ALPHA register value for a blend mode: 1 additive (Cs*As + Cd), 2 subtractive
 * (-Cs*As + Cd), 3 (Cs - Cd)*As with no destination term, anything else normal
 * alpha blending ((Cs - Cd)*As + Cd). */
int x2_gsMakeAlpha(int blend) {
    if (blend == 1) {
        return 0x48;
    }
    if (blend >= 2) {
        if (blend == 2) {
            return 0x42;
        }
        if (blend == 3) {
            return 0x84;
        }
    }
    return 0x44;
}
