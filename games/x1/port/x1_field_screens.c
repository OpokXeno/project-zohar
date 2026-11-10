/* Helpers for the screens of the field loop. See x1_field_screens.h. */
#include "x1_field_screens.h"

#include <string.h>

#include "x1_frame.h"

#define SCREEN_DEPTH_MAX 0xFFFFFFu

ZrFrame *x1_screen_frame(void) {
    const ZGameRunArgs *session = x1_frame_session();

    if (session == 0 || session->render == 0)
        return 0;
    return x1_frame_current();
}

uint32_t x1_screen_depth(uint32_t z) {
    return z > SCREEN_DEPTH_MAX ? SCREEN_DEPTH_MAX : z;
}

uint32_t x1_screen_rgba(unsigned int red, unsigned int green, unsigned int blue, unsigned int alpha) {
    return (red & 0xFFu) | (green & 0xFFu) << 8 | (blue & 0xFFu) << 16 | (alpha & 0xFFu) << 24;
}

void x1_screen_vertex_local(Zr2dVertex *vertex, int x, int y, uint32_t z, uint32_t rgba, float s, float t) {
    memset(vertex, 0, sizeof(*vertex));
    vertex->x = x;
    vertex->y = y;
    vertex->z = x1_screen_depth(z);
    vertex->rgba = rgba;
    vertex->s = s;
    vertex->t = t;
    vertex->q = 1.0f;
    vertex->fog = 255;
}

void x1_screen_vertex(Zr2dVertex *vertex, int x, int y, uint32_t z, uint32_t rgba, float s, float t) {
    x1_screen_vertex_local(vertex, x - X1_SCREEN_ORIGIN_X, y - X1_SCREEN_ORIGIN_Y, z, rgba, s, t);
}
