/* Optional cinematic HDR post-processing passes (zr.h): volumetric light shafts, physical HDR
 * depth-of-field bokeh, anamorphic lens flare, and per-object motion blur. All passes operate on
 * the RGBA16F game target before tone mapping and before ZR_LAYER_INTERFACE UI/subtitles, and
 * allocate nothing while all four options are off. Internal to the render services. */
#ifndef ZOHAR_ZR_CINEMA_H
#define ZOHAR_ZR_CINEMA_H

#include "zohar/zr.h"
#include "zohar/zr_gpu.h"
#include "zohar/zr_scene.h"
#include "zr_shadow.h"

#include <cstdint>
#include <string>

namespace zr_cinema {

struct Inputs {
    ZrGpuTexture *target = nullptr; /* RGBA16F game target */
    ZrGpuTexture *depth = nullptr;  /* DEPTH24_STENCIL8 */
    ZrGpuTexture *motion = nullptr; /* ZR_GPU_OUTPUT_MOTION (RG16F), optional */
    ZrGpuTexture *base = nullptr;   /* ZR_GPU_OUTPUT_BASE_COLOR (RGBA8), optional */
    ZrViewParams view = {};
    bool view_valid = false;
    int width = 0, height = 0, space_width = ZR_GAME_WIDTH;
    const zr_shadow::Frame *shadow = nullptr;
    bool shadow_active = false; /* true when shadow map and lighting group are active in this encode */
    int volumetric_light = ZR_VOLUMETRIC_OFF;
    int dof = ZR_DOF_OFF;
    bool lens_flare = false;
    int motion_blur = ZR_MOTION_BLUR_OFF;
    bool dither = false;
    bool hdr = false;
    int picture_rate = 30;
    uint64_t frame = 0;
};

struct State;

State *create();
void destroy(ZrGpuDevice *gpu, State *state);
/* Frees all allocated textures and resets temporal histories once all four options are off. */
void release(ZrGpuDevice *gpu, State *state);
/* Runs all enabled cinematic effects on in.target (RGBA16F), outside any render pass. */
bool apply(ZrGpuDevice *gpu, State *state, const Inputs &in);
/* True while state holds any allocated GPU textures (for tests verifying clean release). */
bool has_textures(const State *state);
/* The source of a program of cinema.wgsl by its name: the shared header and the named section.
 * Empty for a name the file does not have. */
std::string program_source(const char *name);

} // namespace zr_cinema

#endif
