/* Scene renderer: models and texture sets from their twins, and draw items.
 *
 * The game's model library keeps its own logic and hands down draw items, one per block of
 * an entered model and pass. The renderer runs the vertex stage of the block's vertex
 * program family on the CPU, on the vertex arrays of the model twin: transform, clip flags,
 * perspective divide, the snap to sixteenths of a pixel, texture coordinates, fog and the
 * color of the lighting variant. It drops the triangles the original dropped and hands the
 * rest to the frame as screen-space triangles, through the path of the 2D interface.
 *
 * Matrices are 16 floats, rows first, with the translation in the last row: a point is a
 * row vector and is multiplied from the left (p' = p * M), as in the game's data.
 *
 * Threads. Models and texture sets are opened, bound, drawn and closed by the thread that
 * builds frames. Each function below states what else is allowed. */
#ifndef ZOHAR_ZR_SCENE_H
#define ZOHAR_ZR_SCENE_H

#include "zohar/zfs.h"
#include "zohar/zr.h"

ZOHAR_EXTERN_C_BEGIN

typedef struct ZrModel ZrModel;
typedef struct ZrTextureSet ZrTextureSet;

/* The vertex program families, by the model library's own numbers. */
enum {
    ZR_FAMILY_ENV = 1,     /* skinned blocks */
    ZR_FAMILY_PLAIN = 2,   /* ordinary blocks */
    ZR_FAMILY_PROREAL = 3, /* projected texture pass */
    ZR_FAMILY_ADD_ENV = 4, /* point lights, skinned blocks */
    ZR_FAMILY_ADD = 5,     /* point lights */
    ZR_FAMILY_TEX_ENV = 6, /* silhouette */
    ZR_FAMILY_DROP = 7,    /* drop shadow */
    ZR_FAMILY_COUNT = 8
};
/* The lighting variant of a block's program. */
enum {
    ZR_VARIANT_VERTEX_COLOR = 0, /* the color is the vertex color */
    ZR_VARIANT_LIGHT = 1,        /* three directional lights and ambient */
    ZR_VARIANT_SPECULAR = 2,
    ZR_VARIANT_SPECULAR_TWO_STRIPS = 3,
    ZR_VARIANT_REFLECTION = 4
};
/* Which sides of a block a pass draws. */
enum { ZR_SIDES_BOTH = 0, ZR_SIDES_FRONT = 1, ZR_SIDES_BACK = 2 };
/* Draw item flags. */
enum {
    ZR_ITEM_MATERIAL_COLOR = 1 << 0, /* material_color replaces the color of the twin's materials */
    ZR_ITEM_STATE_TEXTURE = 1 << 1,  /* the texture, filter, wrap and function of the state are used as given,
                                        with texture coordinates over the whole image */
    ZR_ITEM_NO_FOG_VALUE = 1 << 2    /* vertices carry no fog (255) whatever the fog parameters say */
};
/* The arrays a block has, as the twin states them. */
enum {
    ZR_ARRAY_NORMALS = 0x1,
    ZR_ARRAY_FLOAT_COLORS = 0x2,
    ZR_ARRAY_BYTE_COLORS = 0x4,
    ZR_ARRAY_BYTE_COLORS_SIGNED = 0x8,
    ZR_ARRAY_NORMAL_INDICES = 0x10,
    ZR_ARRAY_FACE_NORMALS = 0x20,
    ZR_ARRAY_SKIN = 0x40,
    ZR_ARRAY_MORPH = 0x80
};

#define ZR_IMAGE_NONE 0xFFFFFFFFu

/* ---- Assets ---- */

typedef struct ZrModelInfo {
    uint8_t key[16]; /* content key */
    char name[33];
    uint32_t block_count, run_count, material_count, vertex_count, part_count, joint_count;
    uint32_t flags;         /* 1: the original carries an embedded texture set */
    uint32_t binding_count; /* texture sets the converter resolved the materials against */
    float box_max[4], box_min[4], sphere[4];
} ZrModelInfo;

typedef struct ZrModelBlockInfo {
    char name[33], material_name[33];
    uint32_t first_run, run_count, vertex_count;
    uint32_t arrays;                              /* ZR_ARRAY_ bits */
    uint32_t family, point_light_family, variant; /* ZR_FAMILY_, ZR_VARIANT_ */
    uint32_t sides;                               /* 0 default, 1 front, 2 back, 3 back then front */
    uint32_t joint_mode;                          /* 0 none, 1, 2 or 4 joints per vertex */
    uint32_t flags, material_flags;               /* the original block's */
    int32_t part_id;
    uint32_t matrix_index_count;
    uint16_t matrix_indices[32]; /* 1-based indices into the model's matrices */
    float box_max[4], box_min[4], sphere[4];
    float uv_scroll[4], multiply_color[4]; /* as the file has them: the game changes its copy */
    uint32_t first_material;               /* the material of the block's first run */
} ZrModelBlockInfo;

typedef struct ZrModelMaterialInfo {
    uint32_t flags;
    uint32_t textured;        /* the material names a texture window */
    uint32_t alpha_test_hint; /* 1 when the texture's alpha takes part */
    float color[4], specular[4];
    float specular_exponent, alpha_scale;
} ZrModelMaterialInfo;

/* Opens the model twin with this content key from the mounted packs. Null with a log line
 * when there is none or it is not a model twin of the version this code reads. The twin's
 * data stays referenced until zr_model_close. */
ZrModel *zr_model_open(ZrContext *c, ZfsSystem *fs, const uint8_t key[16]);
/* Opens the twin of a game path through its "twin:<path>" entry. */
ZrModel *zr_model_open_path(ZrContext *c, ZfsSystem *fs, const char *game_path);
/* Reads a twin from memory. The bytes are copied. For tools and tests. */
ZrModel *zr_model_open_memory(ZrContext *c, const void *twin, size_t size);
/* Frees the model. No frame under construction may still be given items that name it.
 * Frames already submitted do not refer to it. */
void zr_model_close(ZrModel *model);

/* Read-only queries. Safe from any thread while the model is open. */
void zr_model_info(const ZrModel *model, ZrModelInfo *out);
int zr_model_block(const ZrModel *model, uint32_t block, ZrModelBlockInfo *out);
int zr_model_material(const ZrModel *model, uint32_t material, ZrModelMaterialInfo *out);
/* Matrix by 0-based index into the file's table: the arrays A and B (part count each), then
 * C and D (joint count each). Null when out of range. */
const float *zr_model_matrix(const ZrModel *model, uint32_t index);
/* The content key of the texture set of binding i, and how the converter paired it
 * (0 none, 1 same name, 2 body, 3 embedded, 4 prefix). */
int zr_model_binding(const ZrModel *model, uint32_t binding, uint8_t key_out[16], uint32_t *pairing_out);

/* Opens a texture set twin by content key, by game path ("twin:<path>", and
 * "twin:<model path>#set" for the set embedded in a model) or from memory. */
ZrTextureSet *zr_texture_set_open(ZrContext *c, ZfsSystem *fs, const uint8_t key[16]);
ZrTextureSet *zr_texture_set_open_path(ZrContext *c, ZfsSystem *fs, const char *game_path);
ZrTextureSet *zr_texture_set_open_memory(ZrContext *c, const void *twin, size_t size);
/* Frees the set and its images. The images are destroyed with the next submitted frame,
 * so frames that already drew them stay valid. No later item may name the set. */
void zr_texture_set_close(ZrTextureSet *set);
void zr_texture_set_key(const ZrTextureSet *set, uint8_t key_out[16]);
uint32_t zr_texture_set_image_count(const ZrTextureSet *set);
/* The image with this index, created and filled on first use. Null when out of range.
 * For the thread that builds frames. */
ZrImage *zr_texture_set_image(ZrTextureSet *set, uint32_t index);

/* Resolves the materials of a model for a texture set: through the twin's binding with the
 * set's content key, or, when the twin has none for it, by the window values of the
 * materials in the set's image list. The second case is reported once per pair in the log,
 * with the keys and the number of windows found.
 * Returns the number of material windows without an image (they draw untextured), or a
 * negative error. zr_scene_draw binds on first use, so calling this is only needed to
 * learn the result. */
int zr_model_bind(ZrModel *model, ZrTextureSet *set);

/* ---- Scene ---- */

typedef struct ZrViewParams {
    float clip_matrix[16]; /* world to clip space: the camera's view matrix with its projection */
    float view_matrix[16]; /* world to camera, for later variants */
    /* After the divide by w: x, y and z times the scale plus the offset give the original's
     * drawing coordinates (the area of 4096 units with the screen centred on 2048) and the
     * depth, 0 to 16777215 with larger values nearer. */
    float screen_scale[4], screen_offset[4];
    /* The drawing coordinate of the target's top left pixel: (1792, 1824) for the game's
     * 512 x 448 picture. */
    float draw_origin[2];
    float fog_color[4];  /* red, green, blue as 0 to 255 */
    float fog_params[4]; /* fog value = clamp(z + w * Q, x, y): 255 is no fog, 0 all fog */
    int16_t scissor[4];  /* x, y, width, height in pixels. A width of 0 leaves the items' own */
} ZrViewParams;

/* The inputs of the lighting, as the model library computes them per block. */
typedef struct ZrLightParams {
    float direction[3][4]; /* the three light directions in the part's own space */
    float color[3][4];     /* their colors, 1.0 full */
    float ambient[4];
    float camera[4]; /* the camera position in the part's space (highlights, face test) */
    int point_count; /* point lights: positions in the part's space */
    float point_position[3][4], point_color[3][4];
} ZrLightParams;

/* A projected texture or drop shadow. Not used yet. */
typedef struct ZrProjectionParams {
    int kind;
    float matrix[16];
    float uv_window[4];
} ZrProjectionParams;

typedef struct ZrFogParams {
    float color[4]; /* red, green, blue as 0 to 255. Lane w: the one fog value of a skinned model */
    float params[4];
} ZrFogParams;

/* One block of an entered model in one pass. */
typedef struct ZrDrawItem {
    uint64_t identity;         /* model entry and block index, stable across frames */
    ZrModel *model;            /* the twin of the entered model */
    ZrTextureSet *texture_set; /* the set bound at entry, or null: untextured */
    uint16_t block;
    uint16_t family, variant; /* ZR_FAMILY_, ZR_VARIANT_ */
    uint16_t pass;            /* the model library's pass number, for the inspector */
    uint16_t sides;           /* ZR_SIDES_ */
    uint16_t flags;           /* ZR_ITEM_ */
    /* Blend, tests, mask and fog switch of the pass. Unless ZR_ITEM_STATE_TEXTURE is set,
     * the texture, filter, wrap, texture function and texture alpha come from the material
     * of each run. With the fog switch on, the fog color comes from fog or from the view. */
    ZrState state;
    const float *part_matrix;   /* the block's space to the world, 4 x 4. Null for identity */
    const float *bone_matrices; /* 4 x 4 each, in the order of the block's matrix index list */
    int bone_count;
    const ZrLightParams *lights; /* null: no directional light and an ambient of 1.0 */
    const ZrFogParams *fog;      /* null: the view's */
    float material_color[4];     /* used with ZR_ITEM_MATERIAL_COLOR */
    float multiply_color[4];
    float uv_scroll[2];
    float shape_weight;
    float transparency; /* multiplies the material's alpha scale */
    const ZrProjectionParams *projection;
} ZrDrawItem;

/* Fills an item for a block with what the twin states: family, variant, multiply color and
 * UV scroll of the file, a transparency of 1, the default state and no matrices or lights. */
void zr_draw_item_default(ZrDrawItem *item, ZrModel *model, ZrTextureSet *set, uint32_t block);

/* Counters of the scene work done for a frame so far. */
typedef struct ZrSceneStats {
    uint32_t views;
    uint32_t items;              /* items given to zr_scene_draw */
    uint32_t items_skipped;      /* items of a family that is not drawn, or with a bad block */
    uint32_t runs;               /* strips processed */
    uint32_t vertices_in;        /* vertices through the vertex stage */
    uint32_t triangles_in;       /* triangles the strips hold */
    uint32_t triangles_out;      /* triangles handed to the rasteriser */
    uint32_t triangles_rejected; /* triangles dropped by the clip rule */
    uint32_t draws;              /* state changes handed to the frame */
    uint32_t untextured_runs;    /* runs of a textured material whose window has no image */
    uint64_t cpu_microseconds;   /* time spent inside zr_scene_draw */
    uint32_t items_by_family[ZR_FAMILY_COUNT];
} ZrSceneStats;

/* Starts a view. The parameters are copied. One view is open at a time per frame. */
void zr_scene_begin_view(ZrFrame *f, const ZrViewParams *view);
/* Draws items in the order given. The vertex stage runs inside the call, on the calling
 * thread, so everything the items point to only has to stay valid until it returns. */
void zr_scene_draw(ZrFrame *f, const ZrDrawItem *items, int count);
void zr_scene_end_view(ZrFrame *f);
/* The counters of the frame, for the render inspector. Call before the frame is submitted. */
void zr_scene_stats(ZrFrame *f, ZrSceneStats *out);

ZOHAR_EXTERN_C_END

#endif
