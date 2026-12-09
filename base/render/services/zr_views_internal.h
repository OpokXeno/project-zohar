/* The debug views of the picture (zohar/zr_views.h): what the frame services and the scene service
 * give them. Private to base/render/services. */
#ifndef ZOHAR_ZR_VIEWS_INTERNAL_H
#define ZOHAR_ZR_VIEWS_INTERNAL_H

#include "zohar/zr_gpu.h"
#include "zohar/zr_scene.h"
#include "zohar/zr_views.h"

#include <cstdint>
#include <vector>

namespace zr_views {

/* What a frame is kept for. */
enum Level {
    kNone = 0,  /* nothing: the normal case */
    kViews = 1, /* the scene views of each frame, for the depth of the debug geometry */
    kFrame = 2  /* every draw of each frame, for a view */
};

enum class Op : uint8_t { Clear, Draw, Capture, AuxBegin, AuxEnd, Glow };

/* One command of a kept frame, as the frame's execution gave it to the device. */
struct Record {
    Op op = Op::Draw;
    /* Clear */
    bool clear_color = false, clear_depth = false;
    uint32_t rgba = 0;
    /* Draw */
    ZrGpuPipelineDesc desc = {};
    ZrGpuDrawParams params = {};
    ZrGpuTexture *texture = nullptr; /* as the frame drew with it */
    uint8_t texture_kind = 0;        /* ZR_TEXTURE_ */
    int8_t capture_slot = -1;        /* the slot of a capture texture, or the slot of a Capture */
    int sampler = 0;
    uint32_t first = 0, count = 0;
    bool indexed = false; /* first and count address the kept indices */
    bool card = false;    /* first and count address the card's indices, base_vertex added */
    int32_t base_vertex = 0;
    uint8_t kind = ZR_DRAW_KIND_2D;
    int8_t family = -1;
    int32_t item = -1; /* the scene item's record in the kept items, or -1 */
    uint32_t tag = 0;  /* the caller's tag of the draw (zr_frame_set_tag) */
    uint8_t layer = 0; /* ZR_LAYER_ of the draw */
    /* Made while the game target held a page of an effect (zr_target_page_begin): the views and
     * the pick pass leave it out, as what lies in the auxiliary target. */
    bool page = false;
    uint8_t anchor = 255; /* ZR_ANCHOR_ of a 2D draw of the game target, 255 for none */
    /* Glow (zr_frame_glow with video.glow): texture is the page of the glowing parts as the frame
     * made it, glow_base the frame's base color output (null for none), with the options the frame
     * drew it with. */
    ZrGpuTexture *glow_base = nullptr;
    float glow_light = 0, glow_bloom = 0;
    bool glow_dither = false;
    float glow_rect[4] = {0.0f, 0.0f, 1.0f, 1.0f};
};

/* A frame as the views keep it. */
struct Kept {
    std::vector<Record> records;
    std::vector<ZrGpuVertex> vertices;
    std::vector<uint32_t> indices; /* into vertices */
    std::vector<ZrSceneItemRecord> items;
    std::vector<ZrViewParams> views;
    ZrGpuBuffer *card_vertices = nullptr, *card_indices = nullptr;
    /* The frame's picture: its width in drawing units, how far it runs beyond the original's on
     * each side, and how far the edge anchors go. */
    int space_width = ZR_GAME_WIDTH, extend = 0, edge = 0;
    bool start_black = false; /* the frame started from black (the first frame) */
    uint64_t frame = 0;
};

struct State;
State *create(ZrGpuDevice *gpu);
void destroy(State *s);
/* The size of the game target (the internal resolution). The views' own targets take it, with
 * the game's drawing space, and a kept frame of another size is let go. On the thread that
 * executes frames. */
void set_size(State *s, int width, int height, int space);
/* What frames are kept for now. Any thread. */
Level level(const State *s);

/* ---- A frame's execution, on the thread that executes frames ---- */

/* Starts keeping a frame (level kFrame): returns the record to fill. */
Kept *begin_keep(State *s);
/* Copies the frame's starting picture before its draws (the target as the frame starts). */
void keep_start_picture(State *s, ZrGpuTexture *target);
/* Makes the filled record the kept frame. */
void end_keep(State *s, uint64_t frame);
/* At level kViews: the scene views of the frame executed now. */
void keep_views(State *s, const std::vector<ZrViewParams> &views, uint64_t frame);
/* After every executed frame: counts down the frames kept for zr_views_keep_frames. */
void frame_executed(State *s);
/* A frame executed without keeping: what was kept may name textures that go away. */
void drop(State *s);

/* The picture to show for a game picture: the view when one is on and a frame is kept (drawn now
 * when the settings or the frame changed since it was drawn last), with the debug geometry over
 * it, tested against game_depth. With the device idle or on the executing thread. */
ZrGpuTexture *picture(State *s, ZrGpuTexture *game_picture, ZrGpuTexture *game_depth);
/* The view alone, without the debug geometry: game_picture when no view is on. */
ZrGpuTexture *view_picture(State *s, ZrGpuTexture *game_picture);

} // namespace zr_views

/* The frame services' and the scene service's side, defined in zr_frame.cpp. */
zr_views::State *zr_frame_views(ZrContext *c);
/* The scene item whose draws the scene service emits next, by its record in the frame's records
 * (-1 beyond the record limit), with its family. */
void zr_frame_scene_item(ZrFrame *f, int32_t record, int family);
/* A scene view begun in the frame, kept while the views want it. */
void zr_frame_note_view(ZrFrame *f, const ZrViewParams *view);
/* The drawing space size of the frame's current target, and whether an auxiliary target is open. */
void zr_frame_space_size(const ZrFrame *f, int *space_width, int *space_height, bool *aux_open);
/* Defined in zr_scene.cpp: the item records of a frame, in draw order. */
void zr_scene_frame_records(ZrFrame *f, std::vector<ZrSceneItemRecord> &out);
/* Defined in zr_scene.cpp: counts a 2D draw that writes the game target's depth after a scene
 * draw (ZrSceneStats.depth_writes_after_scene). */
void zr_scene_note_depth_write_after_scene(ZrFrame *f);

#endif
