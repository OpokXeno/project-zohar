/* The quad of the monitor unit (map unit 0x6025, main/unit6003.c) over the picture of its
 * movie, without game data or a graphics device.
 *
 * The original uploaded the movie's current picture to the top left of a 256 by 256 texture
 * and gave the quad the texture positions of the picture's size, which the movie's header
 * states: the quad showed the whole picture. The port binds the movie's runtime image (x1_movie_image).
 * That image has the picture's size for the game's own movie and its own size for a mod's
 * form of the movie (docs/x1/movies.md, "Replacement movies"), which may be larger or of
 * another shape. Expected:
 *   - over an image of the header's size, the corners sample the image from (0, 0) to (1, 1)
 *   - over the image of a form of any size, the same corners sample the same whole image, so
 *     that the form lies where the picture lay
 *   - both for a picture placed on the screen (a still shown over the scene) and for a monitor
 *     in the map, whose corners carry a perspective
 *
 * unit6003.c is compiled as a part of this file, which gives the checks its static draw
 * function. The image, the queue of the model library and the projection are stand-ins: the
 * image is only a size, and the quad queued for the flush is kept for the checks. */
#include "unit6003.c"

#include <math.h>
#include <stdio.h>
#include <string.h>

#undef printf

static int checks;
static int failures;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        checks++;                                                                                                      \
        if (!(condition)) {                                                                                            \
            failures++;                                                                                                \
            printf("FAILED line %d: %s\n", __LINE__, #condition);                                                      \
        }                                                                                                              \
    } while (0)

/* ---- Stand-ins: the test's own definitions, which replace the real ones (the test is linked
 * first with multiple definitions allowed) ---- */
#define STAND_IN

/* The movie's image, as x1_movie.c makes it: of the size of the pictures it holds. */
static struct {
    int width;
    int height;
} image;

STAND_IN ZrImage *x1_movie_image(const void *work) {
    return work != 0 && image.width > 0 ? (ZrImage *)&image : 0;
}
/* Its size as the renderer reports it. */
STAND_IN void zr_image_size(const ZrImage *drawn, int *width, int *height) {
    const int ours = drawn == (const ZrImage *)&image;

    *width = ours ? image.width : 0;
    *height = ours ? image.height : 0;
}

/* The model library: the quad's memory, and the quad kept where the flush would draw it. */
static Unit6003Quad quad_memory;
static const Unit6003Quad *queued;

STAND_IN void *x1_nml_frame_alloc(size_t size) {
    if (size > sizeof(quad_memory))
        return 0;
    memset(&quad_memory, 0, sizeof(quad_memory));
    return &quad_memory;
}
STAND_IN void x1_nmlModelDirectDraw(int mode, void (*draw)(void *user), void *user) {
    (void)mode;
    (void)draw;
    queued = user;
}
STAND_IN void x1_nmlModelDirectSendXtx(int modelId, void *data) {
    (void)modelId;
    (void)data;
}
/* A picture of the original's width. */
STAND_IN int x1_frame_picture_extend(void) {
    return 0;
}

/* The camera and the projection of a monitor in the map: camera 0, the identity, and a point
 * that lies further away the deeper it is, which makes q fall from the top to the bottom. */
static StudioCamera camera;

STAND_IN StudioCamera *x1_xglStudioGetCamera2(int camera_index) {
    camera.active = camera_index == 0;
    return &camera;
}
STAND_IN void x1_xglMatrixStackSave(float matrix[4][4]) {
    int row;

    for (row = 0; row < 4; row++) {
        matrix[row][0] = row == 0 ? 1.0f : 0.0f;
        matrix[row][1] = row == 1 ? 1.0f : 0.0f;
        matrix[row][2] = row == 2 ? 1.0f : 0.0f;
        matrix[row][3] = row == 3 ? 1.0f : 0.0f;
    }
}
STAND_IN float x1_xglRotTransPers(Vector4 *out, Matrix4 matrix, Vector4 *point, int camera_id) {
    const float q = 1.0f / (2.0f + point->z);
    ZgsVecScreenPoint screen;

    (void)matrix;
    (void)camera_id;
    screen.x = X1_SCREEN_ORIGIN_X + (int)((256.0f + point->x * 200.0f * q) * 16.0f);
    screen.y = X1_SCREEN_ORIGIN_Y + (int)((224.0f - point->y * 200.0f * q) * 16.0f);
    screen.z = 0x1000;
    screen.w = q;
    memcpy(out, &screen, sizeof(screen));
    return q;
}

/* ---- The checks ---- */

/* A monitor that shows a movie whose header states width by height. */
static void monitor_set(MapUnitRecord *unit, Unit6003Movie *movie, int width, int height, int on_screen) {
    memset(unit, 0, sizeof(*unit));
    memset(movie, 0, sizeof(*movie));
    movie->work.width = (short)width;
    movie->work.height = (short)height;
    unit->unit6003.frame_type = UNIT6003_FRAME_MOVIE;
    unit->unit6003.movie_work.movie = movie;
    /* What the first update takes from the opened movie. */
    unit->unit6003.texture_width = movie->work.width;
    unit->unit6003.texture_height = movie->work.height;
    unit->unit6003.alpha = 0x80;
    unit->unit6003.use_screen_coordinates = on_screen;
    if (on_screen) {
        /* The whole picture, as a still shown over the scene. */
        unit->unit6003.left.screen = 0;
        unit->unit6003.top.screen = 0;
        unit->unit6003.width.screen = ZR_GAME_WIDTH;
        unit->unit6003.height.screen = ZR_GAME_HEIGHT;
    } else {
        /* A screen in the map, as the monitors of ev1020 have it, deeper at the bottom. */
        unit->unit6003.width.world = 0.9f;
        unit->unit6003.height.world = 0.5f;
        unit->unit6003.top_depth = 0.0f;
        unit->unit6003.bottom_depth = 1.0f;
    }
}

/* Draws the monitor over an image of image_width by image_height and checks that its corners
 * sample the whole image. The quad is copied to drawn. */
static void check_whole(MapUnitRecord *unit, int image_width, int image_height, Unit6003Quad *drawn) {
    const int header_width = unit->unit6003.texture_width;
    const int header_height = unit->unit6003.texture_height;
    int corner;

    image.width = image_width;
    image.height = image_height;
    queued = 0;
    unit6003_draw(unit);
    checks++;
    if (queued == 0) {
        failures++;
        printf("FAILED: the %dx%d movie draws nothing over a %dx%d image\n", header_width, header_height, image_width,
               image_height);
        return;
    }
    *drawn = *queued;
    for (corner = 0; corner < 4; corner++) {
        const Zr2dVertex *vertex = &queued->vertices[corner];
        const float s = (corner & 1) != 0 ? 1.0f : 0.0f;
        const float t = (corner & 2) != 0 ? 1.0f : 0.0f;

        checks++;
        /* Asked as a match, so that a coordinate that is not a number fails too. */
        if (!(fabsf(vertex->s - s) <= 1e-5f && fabsf(vertex->t - t) <= 1e-5f)) {
            failures++;
            printf("FAILED: corner %d of the %dx%d movie samples (%g, %g) of a %dx%d image, expected (%g, %g)\n",
                   corner, header_width, header_height, (double)vertex->s, (double)vertex->t, image_width, image_height,
                   (double)s, (double)t);
        }
    }
}

/* The quad over a form has the corners of the quad over the movie's own picture. */
static int same_corners(const Unit6003Quad *a, const Unit6003Quad *b) {
    int corner;

    for (corner = 0; corner < 4; corner++) {
        const Zr2dVertex *p = &a->vertices[corner];
        const Zr2dVertex *r = &b->vertices[corner];

        if (p->x != r->x || p->y != r->y || p->z != r->z || p->q != r->q)
            return 0;
    }
    return 1;
}

/* A movie of header_width by header_height, then forms of each size in forms. */
static void check_forms(int header_width, int header_height, int on_screen, const int (*forms)[2], int count) {
    static MapUnitRecord unit;
    static Unit6003Movie movie;
    Unit6003Quad own;
    Unit6003Quad form;
    int i;

    memset(&own, 0, sizeof(own));
    memset(&form, 0, sizeof(form));
    monitor_set(&unit, &movie, header_width, header_height, on_screen);
    check_whole(&unit, header_width, header_height, &own);
    for (i = 0; i < count; i++) {
        check_whole(&unit, forms[i][0], forms[i][1], &form);
        CHECK(same_corners(&own, &form));
    }
    printf("  %dx%d movie %s: the quad over its picture and over %d forms\n", header_width, header_height,
           on_screen ? "on the screen" : "in the map", count);
}

int main(void) {
    /* Twice and four times the size, a wide picture and a smaller one of another shape. */
    static const int slides[][2] = {{512, 448}, {1024, 896}, {1920, 1080}, {200, 100}};
    static const int monitors[][2] = {{256, 224}, {512, 448}, {1440, 1080}};

    /* A movie of the size of the stills of ev2561 (mvs3015 to mvs3019), on the screen over the
     * whole picture. */
    check_forms(256, 224, 1, slides, (int)(sizeof(slides) / sizeof(slides[0])));
    /* A movie of the size of the one on the monitors of ev1020's map (mvs0042), in the map. */
    check_forms(128, 112, 0, monitors, (int)(sizeof(monitors) / sizeof(monitors[0])));

    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
