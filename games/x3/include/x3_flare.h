/* The occlusion test of the lens flares (sdvFlare.c).
 *
 * The original drew one sprite that filled a buffer with the scene's depth found at the pixel of the light, and then
 * drew every sprite of the flare at the depth of the light with the depth test "greater or equal" against that
 * buffer: the whole flare shows where the light is not behind the scene and nothing of it shows where it is. The
 * function here makes a state of the flare's draws do that test.
 *
 * The render services have no draw that tests against the depth found at one pixel yet (a depth reference sampled
 * from the game target for the draws that follow). Until they do, the state is left without a depth test and the
 * flare shows also when its light is behind the scene. */
#ifndef X3_FLARE_H
#define X3_FLARE_H

#include <stdint.h>

#include "zohar/zr.h"

/* Makes the draws of state pass where the light at pixel (x, y) of the picture (anchor ZR_ANCHOR_PICTURE, 0 at the
 * wide picture's left edge) with the given depth (24 bits, larger is nearer) is not behind the scene drawn so far in
 * the frame. */
void x3_flare_light_test(ZrState *state, int x, int y, uint32_t depth);

#endif
