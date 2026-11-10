/* Render services: frames, the 2D interface, runtime images, captures and presentation.
 *
 * A frame is built on a game thread and handed to the context, which executes it on the
 * render thread (or at once, in a context without a thread). States are given in the
 * original's terms and mapped to GPU states inside. Coordinates are those of the original
 * drawing space. */
#ifndef ZOHAR_ZR_H
#define ZOHAR_ZR_H

#include "zohar/zbase.h"
#include "zohar/zp.h"
#include "zohar/zr_gpu.h"

ZOHAR_EXTERN_C_BEGIN

typedef struct ZrContext ZrContext;
typedef struct ZrFrame ZrFrame;
typedef struct ZrImage ZrImage;

#define ZR_GAME_WIDTH 512
#define ZR_GAME_HEIGHT 448
#define ZR_CAPTURE_SLOTS 4

/* Blend equations of the original, by name. Cs is the source color, Cd the destination,
 * As the source alpha with 128 as 1.0 and FIX a constant on the same scale. */
enum {
    ZR_BLEND_NONE = 0,         /* Cs */
    ZR_BLEND_NORMAL,           /* (Cs - Cd) * As + Cd */
    ZR_BLEND_ADD,              /* Cs * As + Cd */
    ZR_BLEND_SUBTRACT,         /* Cd - Cs * As */
    ZR_BLEND_FIXED,            /* (Cs - Cd) * FIX + Cd */
    ZR_BLEND_FIXED_ADD,        /* Cs * FIX + Cd */
    ZR_BLEND_FIXED_SUBTRACT,   /* Cd - Cs * FIX */
    ZR_BLEND_DARKEN,           /* Cd * As */
    ZR_BLEND_DARKEN_FIXED,     /* Cd * FIX */
    ZR_BLEND_DARKEN_FIXED_ADD, /* Cd * FIX + Cs */
    ZR_BLEND_DIFFERENCE,       /* (Cs - Cd) * As */
    ZR_BLEND_KEEP,             /* Cd: color stays, alpha and depth are still written */
    ZR_BLEND_ZERO,             /* 0 */
    ZR_BLEND_DEST_ALPHA,       /* (Cd - Cs) * Ad + Cs */
    ZR_BLEND_COUNT
};
/* What happens to a pixel that fails the alpha test. */
enum { ZR_AFAIL_KEEP = 0, ZR_AFAIL_COLOR_ONLY = 1, ZR_AFAIL_DEPTH_ONLY = 2, ZR_AFAIL_RGB_ONLY = 3 };
/* The mask is the top alpha bit of the original frame buffer. */
enum {
    ZR_MASK_KEEP = 0,      /* leave the mask as it is */
    ZR_MASK_SET = 1,       /* set it on drawn pixels */
    ZR_MASK_CLEAR = 2,     /* clear it on drawn pixels */
    ZR_MASK_FROM_ALPHA = 3 /* set where source alpha is 128 or more, clear elsewhere (two draws) */
};
enum { ZR_MASKTEST_NONE = 0, ZR_MASKTEST_WHERE_SET = 1, ZR_MASKTEST_WHERE_CLEAR = 2 };
enum { ZR_WRITE_R = 1, ZR_WRITE_G = 2, ZR_WRITE_B = 4, ZR_WRITE_A = 8, ZR_WRITE_RGB = 7, ZR_WRITE_ALL = 15 };
enum { ZR_TEXTURE_NONE = 0, ZR_TEXTURE_IMAGE = 1, ZR_TEXTURE_CAPTURE = 2 };

typedef struct ZrTextureRef {
    uint8_t kind;   /* ZR_TEXTURE_ */
    uint8_t slot;   /* capture slot */
    ZrImage *image; /* runtime image */
} ZrTextureRef;

typedef struct ZrState {
    uint8_t blend;       /* ZR_BLEND_ */
    uint8_t fixed_alpha; /* FIX */
    uint8_t depth_test;  /* ZR_DEPTH_ALWAYS, ZR_DEPTH_GEQUAL, ZR_DEPTH_GREATER, ZR_DEPTH_NEVER */
    uint8_t depth_write;
    uint8_t alpha_test; /* ZR_ATEST_ */
    uint8_t alpha_ref;
    uint8_t alpha_fail;       /* ZR_AFAIL_ */
    uint8_t mask_write;       /* ZR_MASK_ */
    uint8_t mask_test;        /* ZR_MASKTEST_ */
    uint8_t color_mask;       /* ZR_WRITE_ bits. Red, green and blue are written together */
    uint8_t texture_function; /* ZR_TFX_ */
    uint8_t texture_alpha;    /* the texture's alpha takes part */
    uint8_t filter_linear, clamp_u, clamp_v;
    uint8_t fog;
    uint8_t fog_color[3];
    uint8_t scissor_enable;
    int16_t scissor[4]; /* x, y, width, height in pixels */
    ZrTextureRef texture;
} ZrState;

/* A state with the original's reset values: opaque, no tests, everything written. */
void zr_state_default(ZrState *state);

/* x and y have 4 fraction bits. z uses 24 bits, larger is nearer. rgba has red in the low
 * byte and alpha on the original scale. s and t are normalised texture coordinates already
 * divided by q, as the device layer takes them. fog is 0 to 255, 255 for none. */
typedef struct Zr2dVertex {
    int32_t x, y;
    uint32_t z;
    uint32_t rgba;
    float s, t, q;
    uint8_t fog;
} Zr2dVertex;

typedef struct ZrContextDesc {
    const ZpNativeHandle *window; /* null for a context that only renders to its targets */
    int window_width, window_height;
    int backend;   /* ZR_GPU_BACKEND_ */
    bool threaded; /* execute frames on a render thread */
} ZrContextDesc;

/* Presentation. */
enum {
    ZR_SCALE_FIT = 0,          /* the largest 4:3 picture that fits */
    ZR_SCALE_INTEGER = 1,      /* whole vertical factor, width from 4:3 */
    ZR_SCALE_SQUARE_PIXELS = 2 /* one whole factor in both directions (8:7) */
};
typedef struct ZrPresentOptions {
    int scale_mode;
    bool linear_filter;
    bool vsync;
} ZrPresentOptions;

ZrContext *zr_context_create(const ZrContextDesc *desc);
void zr_context_destroy(ZrContext *c);
ZrGpuDevice *zr_context_gpu(ZrContext *c);
void zr_context_resize(ZrContext *c, int window_width, int window_height);
void zr_context_set_present(ZrContext *c, const ZrPresentOptions *options);
/* The rectangle of the window that the picture takes with the current options. */
void zr_context_picture_rect(ZrContext *c, int *x, int *y, int *width, int *height);
/* The overlay drawn over the next presented frames, or null for none. The list is copied.
 * Only for a context without a render thread: the overlay's textures belong to the caller. */
void zr_context_set_overlay(ZrContext *c, const ZrGpuUiList *list);
/* Frames executed so far. */
uint64_t zr_context_frames(ZrContext *c);

/* Frame. Built on a game thread. */
ZrFrame *zr_frame_begin(ZrContext *c);
/* Takes the frame. It is drawn into the game target and shown. In a threaded context this
 * returns when the render thread has taken the frame, not when it is drawn. */
void zr_frame_submit(ZrFrame *frame);
/* The context a frame belongs to. */
ZrContext *zr_frame_context(ZrFrame *f);
/* One slot for the service that draws scenes into the frame (zr_scene.h). The frame calls
 * destroy on the data when it is freed, which can happen on the render thread. Like the
 * rest of a frame under construction, the slot is for the thread that builds the frame. */
void *zr_frame_scene_slot(ZrFrame *f);
void zr_frame_set_scene_slot(ZrFrame *f, void *data, void (*destroy)(void *));
/* Blocks until every submitted frame has been executed. */
void zr_context_finish(ZrContext *c);
/* Keeps showing the last frame: frames submitted while held are executed but not shown. */
void zr_frame_hold(ZrContext *c, int enabled);
/* rgba: red in the low byte. The alpha byte goes to the target's alpha, its top bit to the mask. */
void zr_clear(ZrFrame *f, int color, int depth, uint32_t rgba);

void zr_2d_set_state(ZrFrame *f, const ZrState *state);
/* A rectangle between two corners. It takes color, depth and fog from the second corner. */
void zr_2d_sprite(ZrFrame *f, const Zr2dVertex corners[2]);
void zr_2d_triangles(ZrFrame *f, const Zr2dVertex *vertices, int count);
void zr_2d_strip(ZrFrame *f, const Zr2dVertex *vertices, int count);
void zr_2d_fan(ZrFrame *f, const Zr2dVertex *vertices, int count);
void zr_2d_lines(ZrFrame *f, const Zr2dVertex *vertices, int count); /* pairs */

/* Copies the game target as it is at this point of the frame into a capture slot. */
void zr_target_capture(ZrFrame *f, int slot);
/* Reads pixels of the last executed frame's game target. Waits for submitted frames first. */
int zr_target_read(ZrContext *c, int x, int y, int width, int height, void *rgba_out);

/* Runtime images: decoded pictures, movie frames, generated textures. RGBA, alpha on the
 * original scale. May be called from a game thread: the work is done with the next frame. */
ZrImage *zr_image_create(ZrContext *c, int width, int height);
void zr_image_update(ZrImage *image, const void *rgba_pixels); /* the pixels are copied */
void zr_image_destroy(ZrImage *image);
void zr_image_size(const ZrImage *image, int *width, int *height);

ZOHAR_EXTERN_C_END

#endif
