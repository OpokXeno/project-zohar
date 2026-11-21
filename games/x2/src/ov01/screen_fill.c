#include "common.h"
#include "shared.h"
#include "ov01/ov01_task.h"
#include "ov01/screen_flash.h"
#include "ov01/screen_fill.h"
#include "ov01/gr_gp_init.h"
#include "x2_draw.h"

/* The running grey screen fill, 0 when none. */
ScreenTask *x2_screenFillTask;

/* The ten menu panel row words that menuPanelRowsReset (menu.c) clears. */
int x2_menuPanelRows[MENU_PANEL_ROW_COUNT];

/* Starts a grey screen fill that lasts until screenFillEnd. */
void x2_screenFillStart(void) {
    ScreenTask *task = x2_ov01TaskClaim();

    if (task != 0) {
        task->update = 0;
        task->draw = x2_screenFillGray;
        x2_screenFillTask = task;
    }
}

/* Ends the grey screen fill started by screenFillStart. */
void x2_screenFillEnd(void) {
    if (x2_screenFillTask != 0) {
        x2_ov01TaskRelease(x2_screenFillTask);
        x2_screenFillTask = 0;
    }
}

/* Alpha of the fill colour: 0x80, 1.0 on the original's scale. */
#define GR_FILL_ALPHA 0x80
/* Depth of the fill, near the front. */
#define GR_FILL_DEPTH 0x00FFFFFD

/* Draws a fill of the given RGB colour over the whole screen at alpha GR_FILL_ALPHA (grey in screenFillGray). The
 * original drew one sprite without blending from corner to corner of the 512 x 448 picture; here it covers the whole
 * width of a wider picture too. */
void x2_grPacketScreenFill(int r, int g, int b) {
    GrPacket packet;
    ZrState state;

    x2_grGpInit(&packet);
    state = packet.state;
    state.anchor = ZR_ANCHOR_FILL;
    x2_draw_fill(&state, 0, 0, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, GR_FILL_DEPTH,
                 (uint32_t)(r & 0xFF) | (uint32_t)(g & 0xFF) << 8 | (uint32_t)(b & 0xFF) << 16 |
                     (uint32_t)GR_FILL_ALPHA << 24);
    x2_grPacketSend(&packet);
}
