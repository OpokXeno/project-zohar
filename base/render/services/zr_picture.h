/* The picture's improvements beyond the original (ZrPictureOptions of zr.h): the passes of the
 * ambient occlusion and of the light of the glowing parts, on the render side. Internal to the
 * render services: the frames call them while they execute. */
#ifndef ZOHAR_ZR_PICTURE_H
#define ZOHAR_ZR_PICTURE_H

#include "zohar/zr.h"
#include "zohar/zr_gpu.h"
#include "zohar/zr_scene.h"

#include <cstdint>
#include <string>

namespace zr_picture {

/* The height of a standing character in the world's units, the unit of the occlusion's reach. Both
 * games measure their worlds in metres: Episode I gives a character a body radius of 0.35
 * (ACTOR_BODY_RADIUS_DEFAULT of act_1.c) and Episode II fades a character's drop shadow out between
 * 0.13 and 0.18 of height of its lowest joint above the ground (act_3.c), the size of a foot. */
const float kCharacterHeight = 1.7f;

/* What the occlusion of a frame reads: the game target, its depth, the base color output, the
 * frame's main scene view, the target's size and drawing space, the strengths and the reach in the
 * world. */
struct OcclusionInputs {
    ZrGpuTexture *target = nullptr, *depth = nullptr, *base = nullptr;
    ZrViewParams view = {};
    int width = 0, height = 0, space_width = ZR_GAME_WIDTH;
    float strength_map = 0, strength_object = 0, radius = 0;
    bool dither = false;
    int picture_rate = 30;
};

/* What the glow of a frame reads: the game target, the page of the glowing parts, the base color
 * output (null: no light on the surfaces), and the strengths. */
struct GlowInputs {
    ZrGpuTexture *target = nullptr, *page = nullptr, *base = nullptr;
    float light = 0, bloom = 0;
    bool dither = false;
};

/* The copies of zr_fx_add_copies: the page drawn into, the picture copied, and the parameters of
 * the program glow_copies (picture.wgsl): the texture coordinates at the rectangles' edges, the
 * vertex color and the fixed alpha, the count, and each copy's edges in pixels of the target. */
struct CopiesInputs {
    ZrGpuTexture *target = nullptr, *source = nullptr;
    float params[4 * (3 + ZR_FX_COPIES_MAX)] = {};
};

struct State;

State *create();
void destroy(ZrGpuDevice *gpu, State *state);
/* Records the passes of the occlusion into the device's work, outside any pass. False when they
 * could not run (a program the device cannot build, or a view without a depth that is known). */
bool occlusion(ZrGpuDevice *gpu, State *state, const OcclusionInputs &in);
/* Records the passes of the glow: the bloom of the page added to the target, and its light on the
 * surfaces screened over it. False when they could not run. */
bool glow(ZrGpuDevice *gpu, State *state, const GlowInputs &in);
/* Records the pass of the copies: their sum in whole levels added to the target. False when it could
 * not run (the device cannot build the program). */
bool copies(ZrGpuDevice *gpu, State *state, const CopiesInputs &in);
/* Frees what the passes keep (their textures and history) once their option is off. */
void release_occlusion(ZrGpuDevice *gpu, State *state);
void release_glow(ZrGpuDevice *gpu, State *state);

/* The source of a program of picture.wgsl by its name: the part every program shares and the
 * program's own section. Empty for a name the file does not have. */
std::string program_source(const char *name);

/* The sizes of the glow's textures for a picture of width x height: the first level of the original
 * glow's pyramid (gifStateDrawBlurFrame of Episode II), whose texel is two of the original's
 * 512 x 448 pixels at any size of the picture, the smaller levels its blurs spread (half of it,
 * and 85 of 256 of it as the original's 85 x 74 of 256 x 224), and the four halvings of the light. */
struct GlowGrid {
    int first[2] = {}, half[2] = {}, sixth[2] = {}, light[4][2] = {};
};
GlowGrid glow_grid(int width, int height);
/* The dead zone of the original glow's 8-bit steps on a color of 0 to 1, as glow_spread and
 * glow_apply take it: nothing under a quarter of a level of 255, smooth up to one and a quarter,
 * three quarters of a level less above it. */
float glow_dead_zone(float c);

} // namespace zr_picture

#endif
