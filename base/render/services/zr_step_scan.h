/* A developer's check of the picture between two logic frames, inside the render services (not a
 * public interface).
 *
 * With the environment variable ZOHAR_STEP_SCAN=1 the scene service gives every item it draws and
 * every camera of a view to this check. At a picture rate above the logic rate, what moves must
 * move on every picture. The check looks for what moves on one picture of each logic frame and
 * stands still on the others, for several logic frames in a row: a part
 * matrix, joint matrices, a shape weight, a texture scroll, a colour or a camera that the picture
 * shows at the logic rate. The report is written when the program ends, one line per model and
 * kind of value (per block of a model too with ZOHAR_STEP_SCAN=2), with the number of logic frames found and the largest move of one of them. */
#ifndef ZOHAR_RENDER_ZR_STEP_SCAN_H
#define ZOHAR_RENDER_ZR_STEP_SCAN_H

#include <cstdint>

namespace zr_step_scan {

bool on();
/* A view begins in the frame of this number (zr_context_submitted). */
void frame(uint64_t frame);
void camera(uint32_t id, const float view[16], const float position[4], float tan_half_fov);
void item(uint64_t key, uint16_t pass, uint32_t camera_id, const char *model, const char *block, const float *part,
          const float *bones, uint32_t bone_count, float shape_weight, const float uv_scroll[2], float transparency,
          const float multiply_color[4]);

} // namespace zr_step_scan

#endif
