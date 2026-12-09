/* Debug views of the game picture, and debug drawing that is tested against the picture's depth.
 *
 * A view draws the last executed frame again, from the draws the frame recorded, into targets of
 * its own and shows that picture in the window instead of the game target: wireframe, depth,
 * textures alone or none, overdraw, the blend and test state of each draw, only the first N draws,
 * and switches that leave kinds of drawing out. The game target, the capture slots the game draws
 * from and the game's depth are never written by a view, so the game's frames, zr_target_read and
 * the picture hash of a run are the same with a view on. Only the window, zr_context_read_window
 * and the source ZR_SOURCE_VIEW show the view.
 *
 * At another internal resolution (zr_context_set_resolution) the views' targets take the game
 * target's size and its drawing space, so a view has the pixels of the picture it shows. Picks
 * still take pixels of the 512 x 448 picture: the target pixel that samples that point is read.
 *
 * A frame is kept for the views only while a view is on (or debug geometry is set): then each
 * executed frame copies its draws, and a view is drawn once per frame and again when the settings
 * change while no frame comes (a paused game: zr_context_present_last draws it again). With every
 * view off the frame services keep nothing and the cost is a test of one flag per frame and per
 * scene item.
 *
 * What the drawing again cannot show: the game's depth and mask buffer cannot be copied, so the
 * views start from the frame's starting picture with the depth and mask cleared (a frame that
 * clears them itself, as the game's frames do, is unaffected). Draws into an auxiliary target are
 * counted but not drawn again, and draws that sample an auxiliary target read it as the frame left
 * it.
 *
 * Calls are for the thread that builds frames unless stated. */
#ifndef ZOHAR_ZR_VIEWS_H
#define ZOHAR_ZR_VIEWS_H

#include "zohar/zr.h"
#include "zohar/zr_scene.h"

ZOHAR_EXTERN_C_BEGIN

/* The view modes. */
enum {
    ZR_VIEW_NORMAL = 0,         /* the picture as drawn (with the switches and the draw limit below) */
    ZR_VIEW_WIREFRAME = 1,      /* the edges of every triangle on black */
    ZR_VIEW_WIREFRAME_OVER = 2, /* the same over the picture */
    ZR_VIEW_DEPTH = 3,          /* the depth buffer as a grey ramp, near is light */
    ZR_VIEW_NO_TEXTURES = 4,    /* vertex color and lighting alone */
    ZR_VIEW_TEXTURES_ONLY = 5,  /* the textures without the vertex color */
    ZR_VIEW_OVERDRAW = 6,       /* how many draws wrote each pixel, as a heat ramp */
    ZR_VIEW_STATES = 7,         /* each draw tinted by its blend and tests (ZR_VIEW_CLASS_) */
    /* The layout of the interface across the picture: each 2D draw tinted by its anchor
     * (zr_view_anchor_color) over the scene as drawn, with the sides of the original picture in
     * white and the sides of the interface width in yellow. */
    ZR_VIEW_LAYOUT = 8,
    /* The level of detail each pixel's texture was sampled at, where the draw samples smaller levels
     * (ZR_GPU_VIEW_LEVELS): blue at level 0 through cyan, green, yellow and red to magenta at 5 and
     * white at 6; grey elsewhere. */
    ZR_VIEW_TEXTURE_LEVELS = 9,
    ZR_VIEW_MODES = 10
};

/* What a draw of a frame is. */
enum {
    ZR_DRAW_KIND_2D = 0,     /* the 2D interface: sprites, text, fades, lines */
    ZR_DRAW_KIND_SCENE = 1,  /* a scene item's strips (zr_scene.h) */
    ZR_DRAW_KIND_EFFECT = 2, /* a 2D draw that samples a capture slot or the auxiliary target */
    ZR_DRAW_KINDS = 3
};

/* Kinds of drawing a view leaves out: bits of ZrViewSettings.hide. */
enum {
    ZR_VIEW_HIDE_2D = 1u << 0,
    ZR_VIEW_HIDE_SCENE = 1u << 1,
    ZR_VIEW_HIDE_EFFECTS = 1u << 2,
    ZR_VIEW_HIDE_FOG = 1u << 3, /* draws keep their geometry but lose their fog */
    ZR_VIEW_HIDE_INTERFACE = 1u << 4, /* the draws of the interface layer (ZR_LAYER_INTERFACE) */
    /* Scene draws of one vertex program family: bit ZR_VIEW_HIDE_FAMILY_SHIFT + family. */
    ZR_VIEW_HIDE_FAMILY_SHIFT = 8
};

/* The tint of ZR_VIEW_STATES. */
enum {
    ZR_VIEW_CLASS_OPAQUE = 0,         /* no blend, depth written: grey */
    ZR_VIEW_CLASS_NO_DEPTH_WRITE = 1, /* no blend, depth not written: yellow */
    ZR_VIEW_CLASS_ALPHA_TEST = 2,     /* no blend, an alpha test discards pixels: green */
    ZR_VIEW_CLASS_BLEND = 3,          /* mixed with the picture by alpha or a fixed share: blue */
    ZR_VIEW_CLASS_ADD = 4,            /* added to the picture: red */
    ZR_VIEW_CLASS_SUBTRACT = 5,       /* subtracted from the picture: purple */
    ZR_VIEW_CLASS_OTHER = 6,          /* another blend (darken, difference, keep): magenta */
    ZR_VIEW_CLASSES = 7
};
/* The tint of a class, red in the low byte. */
uint32_t zr_view_class_color(int view_class);
/* The tint of an anchor (ZR_ANCHOR_) in ZR_VIEW_LAYOUT, red in the low byte: CENTRE green, LEFT
 * blue, RIGHT red, SPAN yellow, FILL and COVER purple, PICTURE grey. */
uint32_t zr_view_anchor_color(int anchor);

/* How the depth view maps depth to grey. The ramp runs from the nearest depth drawn in the picture
 * (white) to the farthest (black), both taken from the picture itself (the 1st and 99th
 * percentiles of its drawn pixels), since the game's projections put their far plane almost at
 * infinity. In the depth view the 2D interface and the effects do not write the depth, so that
 * the ramp is the 3D scene's. */
enum {
    ZR_VIEW_DEPTH_RAW = 0,   /* the stored depth as it is, which crowds far things into the dark end */
    ZR_VIEW_DEPTH_LINEAR = 1 /* the distance along the view, evenly (from the scene view's projection) */
};

typedef struct ZrViewSettings {
    int mode;      /* ZR_VIEW_ */
    uint32_t hide; /* ZR_VIEW_HIDE_ bits */
    /* 0: every draw. N > 0: only the first N draws of the frame, the last of them marked in
     * magenta over the picture. */
    int step;
    int depth_mapping;  /* ZR_VIEW_DEPTH_ */
    /* Where the depth ramp reaches black, as a share of the distance from the nearest to the
     * farthest depth of the picture, 0.001 to 1. */
    float depth_range;
    int heat_max;       /* ZR_VIEW_OVERDRAW: the count shown white, 2 to 255 */
} ZrViewSettings;

/* The normal picture: every view off. */
void zr_views_default(ZrViewSettings *out);
/* True when the settings show something other than the normal picture. */
bool zr_views_settings_on(const ZrViewSettings *settings);
/* Sets the views from the next executed frame on, and for the picture on screen the next time it
 * is shown again (zr_context_present_last). Any thread. */
void zr_views_set(ZrContext *c, const ZrViewSettings *settings);
void zr_views_get(ZrContext *c, ZrViewSettings *out);
/* Keeps the next executed frames (at most frames of them) even with every view off, so that a
 * view turned on while the game is paused has the paused picture to show, and a panel can list
 * its draws. A panel calls it while it is open. Any thread. */
void zr_views_keep_frames(ZrContext *c, int frames);

/* What the views know about the frame they show. Any thread. */
typedef struct ZrViewStatus {
    bool on;                 /* a view is set */
    bool frame_kept;         /* a frame is kept: the views have something to show */
    bool polygon_lines;      /* the device draws triangles as their edges */
    int draws;               /* draws of the kept frame */
    int draws_by_kind[ZR_DRAW_KINDS];
    int card_draws;          /* of them, scene draws whose vertices the graphics card computed */
    /* The wireframe of those draws needs polygon_lines: without it they are left out. */
    bool card_lines_missing;
    /* The depth mapping of the kept frame: from its first scene view with a perspective projection,
     * or none (a frame without a 3D view: the stored depth only). */
    bool depth_from_view;
    bool depth_linear; /* the projection gives the distance (a perspective projection) */
    /* The nearest and farthest depth of the picture as the depth view drew it last: distances when
     * depth_linear, else stored depths. 0 and 0 before it was drawn. */
    float depth_near, depth_far;
    /* The layout of the kept frame's interface. picture_width is the picture's width in drawing
     * units. layout_revealed counts the draws anchored to the middle that show something in the
     * picture outside the original's sides: what the original picture's edge hid (a window that
     * waits beside the screen) or cut (a bar that ran off the screen). A screen laid out for the
     * picture has none. */
    int picture_width;
    int layout_revealed;
    uint64_t frame;          /* the context's count of executed frames when the kept frame was drawn */
    bool unavailable;        /* the device could not draw the last view: the normal picture is shown */
} ZrViewStatus;
void zr_views_status(ZrContext *c, ZrViewStatus *out);

/* One draw of the kept frame, in the order of the frame. */
typedef struct ZrViewDrawInfo {
    int kind;          /* ZR_DRAW_KIND_ */
    int family;        /* ZR_FAMILY_ of a scene draw, else -1 */
    int view_class;    /* ZR_VIEW_CLASS_ */
    int topology;      /* ZR_TOPOLOGY_ */
    uint32_t count;    /* vertices (or indices) drawn */
    bool card;         /* the vertices come from the graphics card's vertex stage */
    bool indexed;
    /* The texture: ZR_TEXTURE_ kind, size, capture slot; 0 x 0 without one. */
    int texture_kind, texture_slot, texture_width, texture_height;
    uint8_t blend_a, blend_b, blend_c, blend_d, blend_enable; /* ZR_SEL_ selectors */
    uint8_t depth_test, depth_write, mask_test, mask_write, color_mask;
    uint8_t alpha_test, alpha_ref, alpha_test_invert, tfx, fog, scissor;
    int scissor_rect[4];
    /* A scene draw's item: has_item, then its record (key, model and block names, image of its
     * first run). */
    bool has_item;
    ZrSceneItemRecord item;
    uint32_t tag; /* the caller's tag of a 2D draw (zr_frame_set_tag), 0 for none */
    int layer;    /* the layer the draw belongs to (ZR_LAYER_) */
    int anchor;   /* ZR_ANCHOR_ of a 2D draw of the game target, -1 for none */
    /* The layout mark of the draw (ZrViewStatus.layout_revealed). */
    bool layout_revealed;
} ZrViewDrawInfo;

/* Z_OK, or Z_ERROR_RANGE for an index outside the kept frame. Any thread. */
int zr_views_draw_info(ZrContext *c, int index, ZrViewDrawInfo *out);

/* ---- Debug geometry tested against the picture's depth ----
 *
 * Lines and triangles in the pixels of the game picture with the depth of a world projection,
 * drawn over the picture that the window shows, after the frame and before the overlay. With
 * depth_test they are hidden where the game's depth buffer is nearer: the depth comes from the
 * shown frame's scene view whose clip matrix equals view_matrix, through that
 * view's depth scale and offset, and without such a view they are drawn on top. They never reach
 * the game target or its captures. */
typedef struct ZrDebugVertex {
    float x, y; /* pixel of the game picture, 0 at the top left pixel's centre */
    float z;    /* z / w after the world projection, -1 to 1 */
    uint32_t rgba; /* red in the low byte, alpha 255 opaque */
} ZrDebugVertex;
typedef struct ZrDebugGeometry {
    const ZrDebugVertex *lines; /* pairs */
    int line_vertices;
    const ZrDebugVertex *triangles;
    int triangle_vertices;
    float view_matrix[16]; /* the world projection the vertices went through */
    bool depth_test;
} ZrDebugGeometry;
/* Copies the geometry for the next presents, or clears it with null. Waits for submitted
 * frames first when it changes something. */
void zr_context_set_debug_geometry(ZrContext *c, const ZrDebugGeometry *geometry);
/* Whether the last present with debug geometry found the scene view of its projection. */
bool zr_context_debug_geometry_depth(ZrContext *c);

/* ---- Picking: which draw put a pixel of the kept frame there ----
 *
 * The pick pass draws the kept frame again into targets of its own, each draw writing its own
 * number instead of its color, with the frame's depth and alpha tests, so that a pixel tells the
 * draw that wrote it last. A blended draw counts only where it changes the picture (its alpha or
 * its color above 2 of 255), so that a fade at alpha 0 or the clear corners of a sprite do not
 * take the pixels under them. A second pass draws the 3D scene alone for its depth: the world
 * point under a pixel comes from that depth through the frame's scene view. Both passes run once
 * per kept frame, on the first pick, and are read back whole: later picks of the same frame read
 * memory. An effect that draws a copy of the picture over it (a screen filter) is told apart, so
 * that it does not hide what is under it. The game target, its depth and the views' pictures are
 * not touched. */

/* Tags the draws the frame receives from now on with a number of the caller's (0 for none), for
 * the pick tool to name 2D draws (ZrViewDrawInfo.tag). Kept only while the views keep the frame:
 * it costs nothing otherwise. */
void zr_frame_set_tag(ZrFrame *f, uint32_t tag);

typedef struct ZrViewPick {
    /* The draw of the kept frame that put the pixel there (index as zr_views_draw_info), -1 for
     * none. An effect drawn over it (ZR_DRAW_KIND_EFFECT: a copy of the picture, as screen
     * filters draw) does not count: it is over, -1 when there is none. */
    int draw;
    int over;
    bool has_depth;    /* a draw of the 3D scene lies under the pixel */
    uint32_t depth;    /* its stored depth, 0 to 16777215, larger nearer */
    bool has_point;    /* the world point is known (the frame has a scene view with a projection) */
    float point[3];    /* the world point of that depth under the pixel's centre */
    float distance;    /* its distance along the view (clip w) */
    uint64_t frame;    /* ZrViewStatus.frame of the kept frame picked in */
} ZrViewPick;
/* Picks pixel (x, y) of the game picture (0, 0 at the top left) in the kept frame. The thread that
 * builds frames, which waits for the frames submitted so far. Z_OK, Z_ERROR_RANGE outside the
 * picture, Z_ERROR_UNSUPPORTED without a kept frame (keep frames with zr_views_keep_frames first)
 * or when the device cannot draw the pass. */
int zr_views_pick(ZrContext *c, int x, int y, ZrViewPick *out);

/* Marks one draw over the picture the window shows: a magenta tint over the pixels the draw
 * covers and that nothing nearer hides (tested against the game's depth for a scene draw). The
 * game target and its captures never see it. draw is a draw of the kept frame now; -1 clears.
 * While frames go on, the mark follows the same item (its owner, model, block and pass) into
 * each new kept frame, and a 2D draw keeps its number and tag. Any thread. */
void zr_views_set_highlight(ZrContext *c, int draw);
/* The draw marked in the kept frame now, or -1 (none set, or the item is not in this frame). */
int zr_views_highlighted(ZrContext *c);

/* ---- For tests ---- */

/* The world point of pixel (x, y) at a stored depth under a scene view, and its distance (clip
 * w). False when the view's matrix cannot be inverted or the point lies behind the view. */
bool zr_views_unproject(const ZrViewParams *view, float x, float y, uint32_t depth, float out[3], float *distance);
/* The draw view of the pick pass for a draw's blend state (ZR_GPU_VIEW_ID..), or -1 for a draw
 * that changes the picture's color by almost nothing (a fixed share below 2 of 128). */
int zr_views_pick_view(uint8_t blend_enable, uint8_t a, uint8_t b, uint8_t c, uint8_t d, uint8_t fix);

/* The lines of the edges of triangles: three corners in, (a, b), (b, c), (c, a) out. count is a
 * multiple of 3 (the rest is ignored). Writes 2 * count indices and returns that number. */
int zr_views_line_indices(const uint32_t *triangles, int count, uint32_t *out);

/* The depth mapping of a scene view (ZrViewParams: the clip matrix and the depth scale and offset).
 * linear is true when the projection is a perspective one: the distance is then
 * w = k / (D - c), D the stored depth. raw_near and raw_far: the stored depths of the
 * projection's near and far planes. False for a view without a depth scale. */
typedef struct ZrViewDepthMapping {
    bool linear;
    float k, c;
    float raw_near, raw_far;
} ZrViewDepthMapping;
bool zr_views_depth_mapping(const float clip_matrix[16], float depth_scale, float depth_offset,
                            ZrViewDepthMapping *out);
/* The distance of a stored depth under a linear mapping. */
float zr_views_depth_distance(const ZrViewDepthMapping *mapping, float depth);
/* The nearest and the farthest stored depth of a picture of depths packed as red, green and blue
 * bytes (high byte first, RGBA pixels): the 99th and the 1st percentile of the pixels with a depth
 * above 0. False when no pixel has one. */
bool zr_views_depth_extent(const uint8_t *packed_rgba, int pixels, uint32_t *nearest, uint32_t *farthest);
/* The ends of the ramp for a picture whose drawn depths run from nearest to farthest: the values
 * shown white and black, distances under ZR_VIEW_DEPTH_LINEAR with a linear mapping, else stored
 * depths. range as ZrViewSettings.depth_range. */
void zr_views_depth_ramp(const ZrViewDepthMapping *mapping, int depth_mapping, float range, uint32_t nearest,
                         uint32_t farthest, float *white, float *black);
/* The grey of a stored depth under those ends (the work of the depth view's pass), 0 black to 1
 * white, or -1 for a pixel never drawn (depth 0). */
float zr_views_depth_grey(const ZrViewDepthMapping *mapping, int depth_mapping, float white, float black,
                          uint32_t depth);

ZOHAR_EXTERN_C_END

#endif
