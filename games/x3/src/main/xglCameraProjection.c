#include "common.h"
#include "main/xgl_2.h"

typedef int s32;

typedef float f32;

void x3__CurMatrixSet(Matrix4 *matrix);
void x3__CurSetViewScaleTrans(Vector4 *scale, Vector4 *translation);
XglCamera *x3_xglStudioSelectGetActiveCamera(int studio_index);

/* Makes the active studio camera current: its view matrix becomes the current matrix and its screen
 * scale and offset become the view scale/translation. */
void x3_xglStudioSetActiveCameraMatrices(void) {
    XglCamera *camera;

    camera = x3_xglStudioSelectGetActiveCamera(0);
    x3__CurMatrixSet(&camera->volume[0].viewMatrix);
    x3__CurSetViewScaleTrans(&camera->screen.screenScale, &camera->screen.screenOffset);
}

s32 x3__CurRotTransPersClipScreen(ScreenVector4 *screenOut, const Vector4 *point);

/* Projects vertex to screen units: when the point is clipped both outputs become 0 and the result is 0;
 * otherwise outX and outY hold the GS position scaled by 1/16 with the (-1792, -1824) screen offset and the result
 * is 1. */
s32 x3_xglProjectPointToScreen(f32 *outX, f32 *outY, const Vector4 *vertex) {
    ScreenVector4 screenPosition;
    f32 screenX;
    f32 screenY;
    f32 offscreenCoord;

    if (x3__CurRotTransPersClipScreen(&screenPosition, vertex) != 0) {
        offscreenCoord = 0.0f;
        *outY = 0.0f;
        /* kept: the always-true block decides the store order of the clipped path */
        if (1) {
            *outX = offscreenCoord;
        }
        return 0;
    }
    screenX = screenPosition.x * 0.0625f + (-1792.0f);
    screenY = screenPosition.y * 0.0625f + (-1824.0f);
    *outX = screenX;
    *outY = screenY;
    return 1;
}

/* Projects a vertex with the same clip test as xglProjectPointToScreen but keeps the
 * raw GS screen units (no 1/16 scale or centre offset); both outputs are 0 when clipped.
 * Caller: balloonShapeGrow in tu295.c stores the result as a scratch window point. */
s32 x3_xglProjectPointToGsScreen(f32 *outX, f32 *outY, const Vector4 *vertex) {
    ScreenVector4 screenPosition;

    if (x3__CurRotTransPersClipScreen(&screenPosition, vertex) != 0) {
        f32 offscreenCoord = 0.0f;
        *outY = 0.0f;
        *outX = offscreenCoord;
        return 0;
    }
    *outX = screenPosition.x;
    *outY = screenPosition.y;
    return 1;
}