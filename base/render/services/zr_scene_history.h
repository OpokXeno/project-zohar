/* What moved the vertices of the scene's items in the frame before, inside the render services
 * (not a public interface).
 *
 * The scene service notes, for every item it draws, what its vertex stage takes that moves a
 * vertex: the product of the part's matrix and the view's clip matrix, where the view puts clip
 * space on the drawing space, the joint matrices, the shape weight of a block whose shape targets
 * blend positions and the mirror. It notes the clip matrix and the screen of every view with a
 * camera too. The notes of one frame are kept until the next frame: an item of that frame finds
 * its own notes of the frame before by its name, and the vertex stage computes from them where
 * each vertex was (the motion output).
 *
 * An item is named by its key (ZrDrawItem.key), the id of its view's camera, its pass and the
 * number of items with the same three before it in the frame: the passes of one block, its
 * viewports and the two rows of one program each find their own notes. The joint matrices of a
 * frame are kept once however many items name them.
 *
 * An item whose camera does not follow on from the frame before (zr_scene_view_continues: a
 * cut, a camera the frame before did not have, a view without a camera) has no position of the
 * frame before. An item the frame before did not have, or whose joints changed in number, is
 * seen from where its camera was: this frame's own inputs with the clip matrix and screen of the
 * camera in the frame before. */
#ifndef ZOHAR_RENDER_ZR_SCENE_HISTORY_H
#define ZOHAR_RENDER_ZR_SCENE_HISTORY_H

#include "zohar/zr.h"
#include "zohar/zr_scene.h"

#include <cstdint>

namespace zr_history {

/* Where a view puts clip space after the divide on the drawing space: x and y times the scale
 * plus the offset, less the draw origin in sixteenths as the vertex stage takes it. */
struct Screen {
    float scale[2] = {0, 0}, offset[2] = {0, 0};
    int32_t origin[2] = {0, 0};
};

Screen screen_of(const ZrViewParams &view);

/* What moves the vertices of an item, as its vertex stage takes it. */
struct Inputs {
    const float *clip = nullptr; /* the part's matrix times the view's clip matrix */
    const float *part = nullptr; /* the part's matrix, null for the identity */
    Screen screen;
    const float *bones = nullptr; /* the joint matrices of a skinned item, else null */
    uint32_t bone_count = 0;
    float shape_weight = 0; /* of a block whose shape targets blend positions, else 0 */
    bool mirror = false;    /* the effective mirror of the skinned families */
};

enum Kind {
    kNone = 0, /* no position of the frame before is known: no motion */
    kStill,    /* the inputs are those of the frame before: the vertices did not move */
    kMoved     /* the vertices moved: previous holds the inputs of the frame before */
};

/* The inputs of the frame before of an item. The pointers stay valid until the next frame. */
struct Previous {
    int kind = kNone;
    bool camera_only = false; /* this frame's inputs seen from the camera of the frame before */
    float clip[16] = {};
    Screen screen;
    const float *bones = nullptr;
    uint32_t bone_count = 0;
    float shape_weight = 0;
    bool mirror = false;
};

/* A view begins in a frame of the context: frame is zr_context_submitted when the frame was
 * built. The notes of the frame before become the ones to look up when frame follows the frame of
 * the last notes, and are dropped when frames came between. A view with a camera notes its clip
 * matrix and screen. For the thread that builds frames. */
void begin_view(ZrContext *context, uint64_t frame, const ZrViewParams &view);

/* Notes an item of the open view and gives its inputs of the frame before. continues is
 * zr_scene_view_continues for the view. For the thread that builds frames. */
Previous note_item(const ZrViewParams &view, bool continues, uint64_t key, uint16_t pass, const Inputs &now);

/* The number of notes and joint matrices kept for this frame and the frame before, and the bytes
 * they hold, for the counters. */
void sizes(uint32_t *items, uint32_t *bones, uint64_t *bytes);

} // namespace zr_history

#endif
