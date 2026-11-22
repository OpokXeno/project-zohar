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
 * output (null: the light falls on the picture's own color), and the strengths. */
struct GlowInputs {
    ZrGpuTexture *target = nullptr, *page = nullptr, *base = nullptr;
    int space_width = ZR_GAME_WIDTH;
    float light = 0, bloom = 0;
    bool dither = false;
};

struct State;

State *create();
void destroy(ZrGpuDevice *gpu, State *state);
/* Records the passes of the occlusion into the device's work, outside any pass. False when they
 * could not run (a program the device cannot build, or a view without a depth that is known). */
bool occlusion(ZrGpuDevice *gpu, State *state, const OcclusionInputs &in);
/* Records the passes of the glow: the bloom of the page and its light on the surfaces, added to
 * the target. False when they could not run. */
bool glow(ZrGpuDevice *gpu, State *state, const GlowInputs &in);
/* Frees what the passes keep (their textures and history) once their option is off. */
void release_occlusion(ZrGpuDevice *gpu, State *state);
void release_glow(ZrGpuDevice *gpu, State *state);

/* The source of a program of picture.wgsl by its name: the part every program shares and the
 * program's own section. Empty for a name the file does not have. */
std::string program_source(const char *name);

/* The gain of the original glow's pyramid of blurs (gifStateDrawBlurFrame of Episode II) on the mean
 * of its page, the levels' alphas and copies given, without the clamps of the 8-bit pages: what
 * the bloom keeps at a strength of 1. */
float original_glow_gain(int divisor);
/* The weights of the bloom's levels, from the finest, that sum to gain; levels at most 8. */
void bloom_weights(float gain, int levels, float *out);

} // namespace zr_picture

#endif
