/* The vertex stage on the graphics card, inside the render services (not a public interface).
 *
 * The scene service (zr_scene.cpp) decides per model block whether its vertices are computed by
 * the card, uploads the block's arrays into the model arena once, and gives each frame the
 * parameters of its views, items and runs. The frame (zr_frame.cpp) carries them to the thread
 * that executes it, which writes them, records the vertex pass and the triangle pass before the
 * frame's first render pass, and draws the runs from the passes' output.
 *
 * Layout of the parameters (words, read by vstage_vertices.wgsl and vstage_triangles.wgsl):
 * a header of 16 words (where the views, items, runs and groups start, the number of groups, the
 * number of vertices, where the fog table starts, the number of runs, where the item and run
 * extensions and the joint matrices start, the number of second-strip vertices), the fog table
 * (256 floats, fog / 255 of convert for each fog byte), then the tables.
 *
 * The output vertices: the main vertex of every card vertex in run order, then the vertices of
 * the second strips (the highlight strip of the two-strip programs and the reflection strip),
 * each run's at its place among the second vertices. A second strip is drawn with the indices of
 * its run and a base vertex that leads to its own vertices. */
#ifndef ZOHAR_RENDER_ZR_VSTAGE_H
#define ZOHAR_RENDER_ZR_VSTAGE_H

#include "zohar/zr.h"
#include "zohar/zr_gpu.h"
#include "zohar/zr_scene.h"

#include <atomic>
#include <cstdint>
#include <mutex>
#include <vector>

namespace zr_vstage {

const uint32_t kViewWords = 8;
const uint32_t kItemWords = 64;
const uint32_t kRunWords = 20;
const uint32_t kItemExtraWords = 48;
const uint32_t kRunExtraWords = 16;
const uint32_t kHeaderWords = 16;
const uint32_t kFogWords = 256;
const uint32_t kGroupSize = 64; /* invocations of a workgroup of the vertex and triangle passes */
const uint32_t kNone = 0xFFFFFFFFu;

/* Words of the header. */
enum {
    kHeadViews = 0,
    kHeadItems = 1,
    kHeadRuns = 2,
    kHeadGroups = 3,
    kHeadGroupCount = 4,
    kHeadVertices = 5,
    kHeadFog = 6,
    kHeadRunCount = 7,
    kHeadItemExtras = 8,
    kHeadRunExtras = 9,
    kHeadBones = 10,
    kHeadSeconds = 11
};
/* Words of an item record. */
enum {
    kItemClip = 0,
    kItemView = 16,
    kItemFlags = 17, /* kFlag bits */
    kItemScroll = 18,
    kItemFog = 20,
    kItemMultiply = 24,
    kItemDirection = 28,
    kItemColor = 40,
    kItemAmbient = 52,
    kItemCamera = 56,
    kItemExtra = 60,    /* the item's extension, or kNone */
    kItemFogByte = 61   /* the fog byte of the families with one fog value per model */
};
/* Bits of an item's flags. The program is the ColorProgram of zr_scene.cpp, the blend 1 for
 * colors and 2 for positions and normals, the joint mode that of the block. */
enum {
    kFlagLit = 1u << 0,
    kFlagNoFog = 1u << 1,
    kFlagSidesShift = 2, /* 2 bits, ZR_SIDES_ */
    kFlagFogConstant = 1u << 4,
    kFlagPointLights = 1u << 5,
    kFlagAddSkinned = 1u << 6,
    kFlagNormalize = 1u << 7,
    kFlagProgramShift = 8, /* 2 bits */
    kFlagSkinned = 1u << 10,
    kFlagMirror = 1u << 11,
    kFlagBlendShift = 12, /* 2 bits */
    kFlagLanes3 = 1u << 14,
    kFlagJointShift = 16 /* 3 bits */
};
/* Words of an item's extension. */
enum {
    kExtBones = 0, /* where the item's joint matrices start in the joint table */
    kExtBoneCount = 1,
    kExtPointCount = 2,
    kExtShapeShift = 3, /* the whole part of the shape weight, as an integer */
    kExtShapeFraction = 4,
    kExtShapeRest = 5,
    kExtRotation = 6, /* 1 when the reflection is turned */
    kExtPointPosition = 8,
    kExtPointColor = 20,
    kExtReflectionWindow = 32,
    kExtReflectionRotation = 36
};
/* Words of a run record. */
enum {
    kRunItem = 0,
    kRunCount = 1,
    kRunFirst = 2,
    kRunPositions = 3,
    kRunTexT = 4,
    kRunNormals = 5,
    kRunColors = 6,
    kRunColorKind = 7,
    kRunFaceNormals = 8,
    kRunMaterial = 9,
    kRunMap = 13,
    kRunFaceMode = 17,
    kRunExtra = 18, /* the run's extension, or kNone */
    kRunSecond = 19 /* where the second strip's vertices start among the second vertices, or kNone */
};
/* Words of a run's extension. */
enum {
    kRunJointIndices = 0,
    kRunJointWeights = 1,
    kRunMorph = 2,          /* the run's shape targets in the arena */
    kRunMorphQuadwords = 3, /* how many of them the run reads */
    kRunSpecular = 4,
    kRunSquarings = 7,
    kRunReflectionMap = 8,
    kRunReflectionColor = 12,
    kRunSecondKind = 13 /* 1 the highlight strip, 2 the reflection strip */
};

enum Variant { kInteger = 0, kNative = 1, kVariants = 2 };

/* Words of model arrays to write into the arena at a word offset. */
struct Upload {
    uint64_t offset = 0;
    std::vector<uint32_t> words;
};

/* What one frame gives to the card. Built by the thread that builds the frame and owned by the
 * frame, read by the thread that executes it. */
struct Frame {
    int variant = kInteger;          /* the variant whose output is drawn, or the compared one */
    bool compare = false;            /* the processor's vertices are drawn, the card's are compared */
    bool compare_native = false;     /* the native variant is computed and compared as well */
    std::vector<Upload> uploads;     /* arrays of blocks that went to the card with this frame */
    uint64_t arena_words = 0;        /* the arena the uploads and the runs need */
    /* The tables. groups: for each workgroup of 64 vertices, the run that holds its first. */
    std::vector<uint32_t> views, items, runs, groups;
    /* The extensions of items and runs that need more than the base record, and the joint
     * matrices of the skinned items. */
    std::vector<uint32_t> item_extras, run_extras, bones;
    size_t last_bone_words = 0; /* the words of the last item's matrices at the end of bones */
    uint32_t vertices = 0, triangles = 0, seconds = 0;
    /* The comparison: the processor's device vertices, its flags (bit 0 outside the clip
     * volume, bit 1 dropped by the face test) and the family and variant of each run. */
    std::vector<ZrGpuVertex> expected, expected_second;
    std::vector<uint8_t> expected_flags;
    std::vector<uint8_t> run_family, run_variant;
    void clear() {
        uploads.clear();
        arena_words = 0;
        views.clear();
        items.clear();
        runs.clear();
        groups.clear();
        item_extras.clear();
        run_extras.clear();
        bones.clear();
        last_bone_words = 0;
        vertices = triangles = seconds = 0;
        expected.clear();
        expected_second.clear();
        expected_flags.clear();
        run_family.clear();
        run_variant.clear();
        compare = compare_native = false;
        variant = kInteger;
    }
};

struct Context;

/* Per render context. Created with the context, on its device. */
Context *context_create(ZrGpuDevice *gpu);
void context_destroy(Context *c);
ZrGpuDevice *context_gpu(Context *c);

/* The stage chosen (ZR_VERTEX_STAGE_) and the one in use after the fallback. */
std::atomic<int> &requested_mode(Context *c);
std::atomic<int> &active_mode(Context *c);
/* 0 not tried, 1 the self-test passed, -1 compute missing or the self-test failed. */
std::atomic<int> &card_state(Context *c);
/* 1 when the comparison computes the native variant as well. */
std::atomic<int> &compare_native(Context *c);
/* Builds the passes of a variant, once. For the thread that builds frames, with the render
 * thread idle. False when they cannot be built. */
bool build(Context *c, int variant);

/* The model arena, for the thread that builds frames. Sizes and offsets in words. submitted is
 * zr_context_submitted at the call: a range freed while a frame is built may still be read by
 * that frame, so it is given out again only once that frame has been submitted. */
bool arena_alloc(Context *c, uint64_t words, uint64_t *offset, uint64_t submitted);
void arena_free(Context *c, uint64_t offset, uint64_t words, uint64_t submitted);
uint64_t arena_live_words(Context *c);
uint64_t arena_size_words(Context *c);
/* Largest number of vertices one frame may give the card. */
uint64_t frame_vertex_limit(Context *c);

/* For the thread that executes frames. Before the frame's first render pass: the uploads, the
 * parameters and the passes. */
void execute_before(Context *c, Frame *f);
/* The buffers the frame's card draws read. */
void draw_buffers(Context *c, ZrGpuBuffer **vertices, ZrGpuBuffer **indices);
/* After the frame's work was submitted: the comparison of a compare frame (it waits for the card). */
void execute_after(Context *c, Frame *f);

/* Runs a frame's passes at once and reads the outputs back: device vertices (8 words each, the
 * main vertices and then the second vertices), flag words and indices. For the self-test, with
 * the render thread idle. */
bool run_now(Context *c, Frame *f, int variant, std::vector<uint32_t> &vertices, std::vector<uint32_t> &flags,
             std::vector<uint32_t> &indices);

/* The comparison counters since the start, and their reset. */
void compare_totals(ZrVertexStageCompare *out);
void compare_reset();

/* 2D draws that took the state a scene draw had set instead of setting their own. */
extern std::atomic<uint64_t> inherited_state_draws;

} // namespace zr_vstage

/* zr_frame.cpp: the card stage of a context and of a frame, and the frame's scene draws. */
zr_vstage::Context *zr_frame_vstage_context(ZrContext *c);
zr_vstage::Frame *zr_frame_vstage(ZrFrame *f);
/* The state of a scene draw: like zr_2d_set_state, and marks the state as the scene's. */
void zr_frame_scene_state(ZrFrame *f, const ZrState *state);
/* A scene draw on the processor: zr_2d_indexed with the scene's state. */
void zr_frame_scene_indexed(ZrFrame *f, const Zr2dVertex *vertices, int vertex_count, const uint32_t *indices,
                            int index_count);
/* A scene draw of count indices from first_index on of the card's output, with the scene's state.
 * For a second strip (second true), every index is moved by the frame's number of main card
 * vertices plus delta, which leads from a run's own vertices to those of its second strip. */
void zr_frame_card_draw(ZrFrame *f, uint32_t first_index, uint32_t count, bool second = false, int64_t delta = 0);
/* convert of zr_frame.cpp: the device vertex of a 2D vertex. */
void zr_frame_convert(const Zr2dVertex *v, ZrGpuVertex *out);

#endif
