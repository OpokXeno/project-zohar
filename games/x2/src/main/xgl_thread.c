#include "common.h"
#include "shared.h"
#include "main/xgl_thread.h"
#include "main/xgl_render.h"
#include "main/xgl_studio.h"
#include "main/xgl_cd.h"
#include "zohar/zrt.h"

/*
 * The frame boundary. A loop of the game ends each pass with it: finish this frame and wait
 * for the next. The game has no threads of its own. The three jobs that were threads in the
 * engine's earlier form are three calls: the render step, which also reads the pads, one
 * tick of the file service and the update of the cameras.
 *
 * In the port the whole game runs on one cooperative thread. Before the render step the
 * program gets its turn (window events, the input of the frame, the debug panels), so the
 * pads that the render step reads are those of this moment.
 */
void x2_xglSleep(void) {
    zrt_coop_yield();
    x2_xglRenderFrame();
    x2_xglCdControlThread();
    x2_xglStudioUpdate();
}
