/* Debug drawing in the game's world: lines, wire shapes and short labels given in the game's
 * world coordinates, projected through the game's camera and drawn over the game picture by the
 * debug overlay.
 *
 * A game declares named layers (zdbg_add_world_layer). While a layer is on, the overlay calls its
 * emit function once per built overlay frame, and the function submits primitives with the
 * zdbg_world_* calls below, reading the game's own records. Layers only read: they never change
 * the game. They are drawn into the window over the presented picture, never into the game
 * picture, so captures of the game picture and its hash do not see them (only --capture-window
 * does). While every layer is off nothing is called and nothing is drawn.
 *
 * The primitives are drawn in one of two ways. On top (the default): by the debug overlay, over
 * everything. Hidden by walls (zdbg_world_set_hidden_by_walls): lines and fills become debug
 * geometry of the renderer (zdbg_world_geometry, zr_context_set_debug_geometry), drawn after the
 * frame with a test against the frame's depth buffer, so that the scene in front of a shape hides
 * it. Labels stay on top in both ways.
 *
 * The overlay built in the program's turn is shown with the next frame the game draws, and that
 * frame draws with the camera the turn saw: the shapes match the picture also while the camera
 * moves (measured: the world projection of a turn equals the camera of the frame shown with it).
 *
 * The camera comes from the game through a view function (zdbg_world_set_view_source), asked
 * once per overlay frame while a layer is on.
 *
 * Lines and filled shapes are clipped against the near and far planes of the view (see
 * ZdbgWorldView) before the divide, so that a shape that passes behind the camera is cut where it
 * leaves the view rather than drawn mirrored.
 *
 * Calls are for the main thread. */
#ifndef ZOHAR_ZDBG_WORLD_H
#define ZOHAR_ZDBG_WORLD_H

#include "zohar/zbase.h"
#include "zohar/zr_views.h"

ZOHAR_EXTERN_C_BEGIN

/* The camera of the picture, as the game drew it.
 *
 * A world point (x, y, z) goes to clip space as
 *     clip[i] = m[i] * x + m[4 + i] * y + m[8 + i] * z + m[12 + i]   for i = 0..3
 * (16 floats, four groups of four: the matrix applied to a column vector, stored by columns, or
 * equally a row vector times a matrix stored by rows). A point is in the view's depth range while
 * -w <= z <= w and w > 0, and both planes and w = 0 are clipped against. After the divide by w, a
 * pixel of the game picture (0, 0 at its top left) is
 *     px = x / w * scale[0] + offset[0],   py = y / w * scale[1] + offset[1].
 * x and y are not clipped: the drawing is cut at the edges of the picture instead. */
typedef struct ZdbgWorldView {
    float m[16];
    float scale[2], offset[2];
    float width, height; /* the game picture's size in pixels */
} ZdbgWorldView;

/* Fills *out with the view of the picture shown now and returns true, or returns false when the
 * game shows no world now (a menu, a movie): nothing is drawn then. */
typedef bool (*ZdbgWorldViewSource)(void *user, ZdbgWorldView *out);
void zdbg_world_set_view_source(ZdbgWorldViewSource source, void *user);

/* ---- Layers ---- */

typedef struct ZdbgWorldLayerDesc {
    const char *id;        /* "x1.walk_mesh": the action world.layer and the panel use it */
    const char *title_key; /* zstr key: the layer's name in the panel */
    const char *help_key;  /* null, or a zstr key of one or two sentences: what the colours mean */
    /* Submits the layer's primitives with the calls below. Main thread, game threads parked. */
    void (*emit)(void *user);
    void *user;
    /* Null, or one sentence (zstr key) of why the layer has nothing to show now ("only in a
     * field place"), and emit is not called then. */
    const char *(*unavailable)(void *user);
    /* Null, or what the shapes a layer tagged with zdbg_world_pick_tag are, for the pick tool
     * (zdbg_pick.h): a line or two of plain text for tag. Main thread, game threads parked. */
    void (*describe)(void *user, uint64_t tag, char *out, size_t size);
} ZdbgWorldLayerDesc;

/* Adds a layer, off. A layer whose id is registered already is replaced in its place and keeps
 * its switch, and a switch set before the layer is added (from the command line) is kept for it. */
void zdbg_add_world_layer(const ZdbgWorldLayerDesc *desc);
/* Switches a layer, or every layer for the id "all". Returns Z_ERROR_NOT_FOUND for an unknown
 * id (the switch is still kept for a layer added later). */
int zdbg_world_layer_set(const char *id, bool on);
bool zdbg_world_layer_on(const char *id);
/* Whether any registered layer is on: the overlay draws only then. */
bool zdbg_world_any_on(void);
/* Whether labels (zdbg_world_text) are drawn. On by default. */
void zdbg_world_set_labels(bool on);
bool zdbg_world_labels(void);
/* Whether lines and fills are hidden by the scene in front of them (true) or drawn on top (false,
 * the default). The action world.depth sets it. */
void zdbg_world_set_hidden_by_walls(bool on);
bool zdbg_world_hidden_by_walls(void);
/* The lines and fills of the overlay frame built last, for zr_context_set_debug_geometry, while
 * they are hidden by walls and something was drawn. Null otherwise. Valid until the next build. */
const ZrDebugGeometry *zdbg_world_geometry(void);

/* What a layer submitted and what of it reached the picture. */
typedef struct ZdbgWorldStats {
    int submitted;   /* primitives given to the calls below */
    int drawn;       /* those with a part inside the view's depth range */
    int labels;      /* labels drawn */
} ZdbgWorldStats;

int zdbg_world_layer_count(void);
/* Layer number index, in registration order: its id (valid while it stays registered), its
 * switch and its figures of the last frame it was drawn. */
bool zdbg_world_layer_info(int index, const char **id, bool *on, ZdbgWorldStats *last);

/* Runs one layer's emit now through the projection without drawing, also when it is off, and
 * returns what it submitted. Without a view (none set, or the source returns false) every
 * primitive counts as submitted and none as drawn. For tests and checks. */
int zdbg_world_layer_measure(const char *id, ZdbgWorldStats *out);

/* ---- Primitives, valid inside a layer's emit ----
 *
 * Points are world coordinates, 3 floats. rgba: red in the low byte, then green, blue and alpha. */

void zdbg_world_line(const float a[3], const float b[3], uint32_t rgba);
/* A polygon's outline, closed or not, and a convex polygon filled (fill_rgba 0 for none, and the
 * outline is drawn with rgba unless it is 0). At most 16 points. */
void zdbg_world_polygon(const float *points, int count, bool closed, uint32_t rgba);
void zdbg_world_convex(const float *points, int count, uint32_t rgba, uint32_t fill_rgba);
void zdbg_world_triangle(const float a[3], const float b[3], const float c[3], uint32_t rgba, uint32_t fill_rgba);
/* The twelve edges of a box with these opposite corners, along the world's axes. */
void zdbg_world_box(const float low[3], const float high[3], uint32_t rgba);
/* A circle around center in the plane through it whose normal is axis 0, 1 or 2 (1 for the
 * plane of x and z), as 24 segments. */
void zdbg_world_circle(const float center[3], float radius, int axis, uint32_t rgba);
/* Three circles around the centre, one in each plane of two axes. */
void zdbg_world_sphere(const float center[3], float radius, uint32_t rgba);
/* A short label at a world point, centred on it, while labels are on and the point is in view. */
void zdbg_world_text(const float at[3], uint32_t rgba, const char *format, ...) ZOHAR_PRINTF(3, 4);

/* ---- Picking the shapes (the pick tool, zdbg_pick.h) ----
 *
 * The shapes a layer submits after zdbg_world_pick_tag(tag) carry that tag until the next call
 * (each layer starts with tag 0). zdbg_world_pick runs the emit of every layer that is on through
 * the projection without drawing, and keeps the shapes under a pixel of the game picture: a line
 * within radius pixels of the pixel, the inside of a filled shape, and the inside of a circle
 * around the vertical axis (a ring on the ground). Hits come nearest first by their distance
 * along the view at the pixel, and between two at about the same distance (within 2 %) the one
 * that covers the smaller part of the picture first, so that a ring on a floor comes before the
 * floor. Each layer and tag is listed once. Nothing is drawn and the layers' figures are kept. */
void zdbg_world_pick_tag(uint64_t tag);

typedef struct ZdbgWorldHit {
    const char *layer; /* the layer's id, valid while it stays registered */
    uint64_t tag;      /* its tag, 0 for none */
    float distance;    /* along the view (clip w) at the pixel */
    float area;        /* the shape's area in the picture, in pixels, 0 for a line */
    char text[256];    /* the layer's describe for the tag, else its title */
} ZdbgWorldHit;
/* Up to max hits at pixel (x, y) of the game picture, nearest first. Returns how many were found
 * (also beyond max), 0 without a view. */
int zdbg_world_pick(float x, float y, float radius, ZdbgWorldHit *out, int max);

/* ---- The projection, for tests ---- */

/* The pixel of the game picture of a world point under the current view. False when there is
 * no view or the point is outside the depth range. */
bool zdbg_world_project(const float point[3], float out[2]);
/* The visible part of a segment under the current view, as two pixels of the game picture
 * (x0, y0, x1, y1). False when no part is inside the depth range. */
bool zdbg_world_clip_line(const float a[3], const float b[3], float out[4]);

/* ---- For the program ---- */

/* Something the game adds at the end of the panel base.world (a link to its own drawing
 * switches), or null for nothing. Drawn with the calls of zdbg.h. */
void zdbg_world_set_panel_extra(void (*draw)(void *user), void *user);

/* Registers the panel base.world and the actions world.layer and world.labels. The overlay
 * does it when it is created. */
void zdbg_world_register(void);
/* Removes every layer, switch and view source: for tests. */
void zdbg_world_clear(void);

ZOHAR_EXTERN_C_END

#endif
