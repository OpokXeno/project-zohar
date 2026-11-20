#include "common.h"
#include "shared.h"
#include "main/xgl_thread.h"
#include "main/xgl_render.h"
#include "main/xgl_studio.h"
#include "main/xgl_cd.h"

void x2_xglSleep(void) {
    x2_xglRenderFrame();
    x2_xglCdControlThread();
    x2_xglStudioUpdate();
}
