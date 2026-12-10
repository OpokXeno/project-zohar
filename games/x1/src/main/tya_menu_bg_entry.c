#include "common.h"
#include "main/step_loop.h"
#include "main/xgl_2.h"
#include "main/nml_model_set.h"
#include "main/xgl_camera.h"
#include "main/xgl_studio.h"
#include "main/xgl_task.h"
#include "window_tex_load.h"
#include "nml_model_set.h"
#include "x1_frame.h"
#include "x1_nml.h"

#include <string.h>

#include "zohar/zr.h"

#define MENUBG_VERTICAL_OFFSET_SCALE (0.4f)

#define MENUBG_HORIZONTAL_SCALE_DECAY (0.7f)
#define MENUBG_MIN_HORIZONTAL_SCALE (0.001f)
#define MENU_BG_VERTICAL_OFFSET_FACTOR MENUBG_VERTICAL_OFFSET_SCALE
#define MENU_BG_HORIZONTAL_DECAY MENUBG_HORIZONTAL_SCALE_DECAY
#define MENU_BG_MIN_HORIZONTAL_LIMIT MENUBG_MIN_HORIZONTAL_SCALE

/* The menu background is a strip of 16 tasks (one per row), each drawing a
 * wall of 4 shaded quads between 8 projected points; the shared work block
 * holds one random shade per entry of a 512-entry colour table. */
#define MENU_BG_TASK_COUNT 16
#define MENU_BG_QUAD_COUNT 4
#define MENU_BG_POINT_COUNT 8
#define MENU_BG_COLOR_COUNT 512

/*
 * The texture of the walls. The original sent the colour table to the graphics memory as a
 * picture 64 colours wide and 8 high, with a row length of 512 pixels (BITBLTBUF width 8,
 * TRXREG 64 by 8), and the walls read the same place as a texture of 64 by 8 texels of 32
 * bits (TEX0 row length 8, TW 6, TH 3): texel (x, y) is colours[y * 64 + x]. The texture
 * repeats in both directions and is filtered when enlarged or reduced.
 */
#define MENU_BG_TEXTURE_WIDTH 64
#define MENU_BG_TEXTURE_HEIGHT 8

/* Texture positions of the walls, in sixteenths of a texel: a wall spans 63 texels across
 * its width and 2 texels along its length, from its row's random start. */
#define MENU_BG_TEXEL_UNIT 16.0f
#define MENU_BG_TEXTURE_SPAN_S 1008
#define MENU_BG_TEXTURE_SPAN_T 32
#define MENU_BG_MIRROR_T_OFFSET 16

/* A projected point outside the 16-bit drawing area or behind the camera drops the wall. */
#define MENU_BG_SCREEN_CLIP_MASK 0xffff0000u
/* Projected points are in the original's drawing space, where the picture starts at
 * (2048 - 256, 2048 - 224), with 4 fraction bits. */
#define MENU_BG_ORIGIN_X ((2048 - ZR_GAME_WIDTH / 2) * 16)
#define MENU_BG_ORIGIN_Y ((2048 - ZR_GAME_HEIGHT / 2) * 16)
#define MENU_BG_DEPTH_MASK 0xffffffu

/* MenuBgTask.state */
enum {
    MENU_BG_STATE_INIT = 0,   /* pick the random offsets and start delay */
    MENU_BG_STATE_DELAY = 1,  /* wait remaining_frames */
    MENU_BG_STATE_SHRINK = 2, /* decay horizontal_scale until it vanishes */
    MENU_BG_STATE_DONE = 3
};

/* Rows drawn beyond the first and the last in a picture wider than the original. */
#define MENU_BG_WIDE_ROWS 3

#define MENU_BG_START_DELAY_MASK 7 /* random start delay, 0..7 frames */

/* The colour intensities of the work block, in MenuBgTaskParameters.initialization_values. */
#define MENU_BG_RED 0
#define MENU_BG_GREEN 1
#define MENU_BG_BLUE 2

/* One row task. The scheduler gives each task a slot of 0x80 bytes. */
typedef struct MenuBgTask {
    XglTaskPrefix scheduler;
    u8 state;
    u8 index;
    u8 remaining_frames;
    u16 position_x;
    u16 position_y;
    MenuBgTaskParameters *work;
    float horizontal_offset;
    float vertical_offset;
    float depth_offset;
    float horizontal_scale;
    float mirrored_depth_offset;
} MenuBgTask;

_Static_assert(sizeof(MenuBgTask) <= 0x80, "a row task fits its scheduler slot");

/* One quad of a wall: its colour scale and the indices of its four points in strip order. */
typedef struct MenuBgQuad {
    u8 red_multiplier;
    u8 green_multiplier;
    u8 blue_multiplier;
    u8 alpha;
    u8 vertex[4];
} MenuBgQuad;

/* A point after xglRotTransPersN: x and y as integers with four fraction bits, the depth
 * as an integer and 1 / w. */
typedef union MenuBgProjectedPoint {
    Vector4 vector;
    struct {
        int x;
        int y;
        int z;
        float q;
    } screen;
} MenuBgProjectedPoint;

/* What the flush draws for one wall: four quads of four corners each. */
typedef struct MenuBgWallDraw {
    Zr2dVertex quads[MENU_BG_QUAD_COUNT][4];
} MenuBgWallDraw;

extern void x1_xglRotTransPersN(Vector4 *destination, Matrix4 matrix, const Vector4 *vertices, int count,
                                int cameraId);

static int task_menubg(XglTaskPrefix *task);
static void task_menubg_sub(XglTaskPrefix *task, float scale);

/* The texture of the walls and the colours it was last filled with. */
static ZrContext *menu_bg_context;
static ZrImage *menu_bg_image;
static u32 menu_bg_image_colors[MENU_BG_TEXTURE_WIDTH * MENU_BG_TEXTURE_HEIGHT];
static int menu_bg_image_filled;

/*
 * The flush's form of the colour table upload that the first row sent every frame: the
 * texture of the walls is filled from the work block's colours when they changed.
 */
static void menu_bg_texture_upload(void *user) {
    const MenuBgTaskParameters *work = user;
    const u32 *colors = work->colors;
    ZrFrame *frame = x1_frame_current();
    ZrContext *context = frame != 0 ? zr_frame_context(frame) : 0;

    if (context == 0) {
        return;
    }
    x1_frame_set_cinema(0);
    if (context != menu_bg_context) {
        menu_bg_image = 0;
        menu_bg_context = context;
        menu_bg_image_filled = 0;
    }
    if (menu_bg_image == 0) {
        menu_bg_image = zr_image_create(context, MENU_BG_TEXTURE_WIDTH, MENU_BG_TEXTURE_HEIGHT);
        if (menu_bg_image == 0) {
            return;
        }
        menu_bg_image_filled = 0;
    }
    if (menu_bg_image_filled && memcmp(colors, menu_bg_image_colors, sizeof(menu_bg_image_colors)) == 0) {
        return;
    }
    /* A colour word holds red in its low byte and alpha on the original scale in its top
     * byte, the order the image takes. */
    zr_image_update(menu_bg_image, colors);
    memcpy(menu_bg_image_colors, colors, sizeof(menu_bg_image_colors));
    menu_bg_image_filled = 1;
}

/*
 * One wall as the original drew it after the settings of each row: the texture modulated
 * by the quad's colour with the texture's alpha (TEX0 TCC 1, TFX 0), filtered (TEX1 0x60)
 * and repeated in both directions (CLAMP 0), no blending (PRIM ABE 0), the depth test
 * "greater" without the alpha test (TEST 0x70000) and flat colour. The depth is written:
 * the depth buffer setting in force is the one endBackTexDraw restored just before the
 * walls (ZBUF 0x31000000, no write mask), so the nearest face of the overlapping walls
 * stays whatever the order of drawing.
 */
static void menu_bg_wall_draw(void *user) {
    const MenuBgWallDraw *draw = user;
    ZrFrame *frame = x1_frame_current();
    ZrState state;
    int i;

    if (frame == 0 || menu_bg_image == 0 || menu_bg_context != zr_frame_context(frame)) {
        return;
    }
    zr_state_default(&state);
    state.depth_test = ZR_DEPTH_GREATER;
    state.depth_write = 1;
    state.texture_function = ZR_TFX_MODULATE;
    state.texture_alpha = 1;
    state.filter_linear = 1;
    state.clamp_u = 0;
    state.clamp_v = 0;
    state.texture.kind = ZR_TEXTURE_IMAGE;
    state.texture.image = menu_bg_image;
    /* The walls are projected by a camera as wide as the picture and lie in the picture's own
     * coordinates: no interface anchor applies. */
    x1_frame_anchor_apply(ZR_ANCHOR_PICTURE);
    zr_2d_set_state(frame, &state);
    for (i = 0; i < MENU_BG_QUAD_COUNT; i++) {
        zr_2d_strip(frame, draw->quads[i], 4);
    }
    x1_frame_anchor_apply(x1_frame_anchor());
}

/* A projected point as a corner of a wall quad, with its texture position in sixteenths of
 * a texel. */
static void menu_bg_vertex(Zr2dVertex *vertex, const MenuBgProjectedPoint *point, u32 rgba, int s, int t) {
    vertex->x = point->screen.x - MENU_BG_ORIGIN_X + x1_frame_picture_extend() * 16;
    vertex->y = point->screen.y - MENU_BG_ORIGIN_Y;
    vertex->z = (u32)point->screen.z & MENU_BG_DEPTH_MASK;
    vertex->rgba = rgba;
    vertex->s = (float)s / (MENU_BG_TEXEL_UNIT * MENU_BG_TEXTURE_WIDTH);
    vertex->t = (float)t / (MENU_BG_TEXEL_UNIT * MENU_BG_TEXTURE_HEIGHT);
    vertex->q = 1.0f;
    vertex->fog = 255;
}

/* The eight points of a wall: a prism 7 long. */
static const Vector4 menu_bg_model[MENU_BG_POINT_COUNT] = {
    {0.0f, 0.4f, -0.8f, 1.0f}, {7.0f, 0.4f, -0.8f, 1.0f}, {0.0f, 0.4f, 0.0f, 1.0f},   {7.0f, 0.4f, 0.0f, 1.0f},
    {0.0f, -0.4f, 0.0f, 1.0f}, {7.0f, -0.4f, 0.0f, 1.0f}, {0.0f, -0.4f, -0.8f, 1.0f}, {7.0f, -0.4f, -0.8f, 1.0f},
};

/*
 * Projects the eight points of one wall, its outer end moved by outer along the wall. Points
 * with x 0 in the model take their x from horizontal_scale. Returns 0 when a projected point
 * is outside the drawing space or behind the camera.
 */
static int menu_bg_wall_project(const MenuBgTask *task, Matrix4 matrix, float scale, float outer,
                                MenuBgProjectedPoint *screen_points) {
    Vector4 points[MENU_BG_POINT_COUNT];
    int i;

    for (i = 0; i < MENU_BG_POINT_COUNT; i++) {
        if (menu_bg_model[i].x == 0.0f) {
            points[i].x = task->horizontal_offset + task->horizontal_scale * scale;
        } else {
            points[i].x = (task->horizontal_offset + menu_bg_model[i].x) * scale + outer;
        }
        points[i].y = menu_bg_model[i].y;
        points[i].z = menu_bg_model[i].z;
        points[i].w = 1.0f;
    }
    x1_xglRotTransPersN(&screen_points[0].vector, matrix, points, MENU_BG_POINT_COUNT, task->work->camera_id);
    for (i = 0; i < MENU_BG_POINT_COUNT; i++) {
        if (((u32)screen_points[i].screen.x & MENU_BG_SCREEN_CLIP_MASK) != 0 ||
            ((u32)screen_points[i].screen.y & MENU_BG_SCREEN_CLIP_MASK) != 0 || screen_points[i].screen.z < 0) {
            return 0;
        }
    }
    return 1;
}

/*
 * Draws one wall of the menu background at the given scale. Nothing is drawn when
 * a projected point is outside the screen range or has negative depth.
 */
static void task_menubg_sub(XglTaskPrefix *task_prefix, float scale) {
    const Vector4 *model = menu_bg_model;
    static const MenuBgQuad index[MENU_BG_QUAD_COUNT] = {
        {0xb0, 0xb0, 0xb0, 0x80, {1, 3, 0, 2}},
        {0x80, 0x80, 0x80, 0x80, {3, 5, 2, 4}},
        {0x50, 0x50, 0x50, 0x80, {5, 7, 4, 6}},
        {0x40, 0x40, 0x40, 0x80, {0, 2, 6, 4}},
    };
    MenuBgTask *task = (MenuBgTask *)task_prefix;
    MenuBgTaskParameters *work = task->work;
    Matrix4 saved_matrix;
    Vector4 translation;
    MenuBgProjectedPoint screen_points[MENU_BG_POINT_COUNT];
    MenuBgWallDraw *draw;
    float outer;
    int i;
    int texture_x;
    int texture_right;
    int texture_y;
    int texture_bottom;

    /* The wall's place: its row height, and a depth that differs for the mirrored wall. */
    translation.x = 0.0f;
    translation.y = task->vertical_offset;
    if (scale < 0.0f) {
        translation.z = task->depth_offset + task->mirrored_depth_offset;
    } else {
        translation.z = task->depth_offset + 0.0f;
    }
    translation.w = 1.0f;

    x1_xglMatrixStackUnit();
    x1_xglMatrixStackRotX(work->rotation_x);
    x1_xglMatrixStackRotZ(work->rotation_z);
    x1_xglMatrixStackTrans(&translation.x);
    x1_xglMatrixStackSave(saved_matrix);

    outer = 0.0f;
    if (x1_frame_picture_extend() != 0) {
        /* The two walls of a row meet at the row's offset and run outwards as far as the original
         * picture's sides need. In a wider picture the outer end runs further in proportion. */
        outer = (task->horizontal_offset + model[1].x) * scale *
                ((float)x1_frame_picture_width() / (float)ZR_GAME_WIDTH - 1.0f);
    }
    if (!menu_bg_wall_project(task, saved_matrix, scale, 0.0f, screen_points)) {
        return;
    }
    if (outer != 0.0f && !menu_bg_wall_project(task, saved_matrix, scale, outer, screen_points)) {
        /* The longer wall comes too near the camera for its end to have a place in the drawing
         * space. It runs as far as an end still has one, which lies far outside the picture. */
        float reach = 0.0f, beyond = outer;

        for (i = 0; i < 12; i++) {
            const float middle = (reach + beyond) * 0.5f;

            if (menu_bg_wall_project(task, saved_matrix, scale, middle, screen_points)) {
                reach = middle;
            } else {
                beyond = middle;
            }
        }
        menu_bg_wall_project(task, saved_matrix, scale, reach, screen_points);
    }

    texture_x = task->position_x;
    texture_y = task->position_y;
    if (scale < 0.0f) {
        texture_y = (u16)(texture_y + MENU_BG_MIRROR_T_OFFSET);
    }
    texture_right = texture_x + MENU_BG_TEXTURE_SPAN_S;
    texture_bottom = texture_y + MENU_BG_TEXTURE_SPAN_T;

    draw = x1_nml_frame_alloc(sizeof(*draw));
    if (draw == 0) {
        return;
    }
    /* Each quad: a colour from the row's intensities scaled by the quad, then its four
     * projected corners with the corners of the texture span. */
    for (i = 0; i < MENU_BG_QUAD_COUNT; i++) {
        const MenuBgQuad *quad = &index[i];
        u32 red = (work->initialization_values[MENU_BG_RED] * quad->red_multiplier) >> 7;
        u32 green = (work->initialization_values[MENU_BG_GREEN] * quad->green_multiplier) >> 7;
        u32 blue = (work->initialization_values[MENU_BG_BLUE] * quad->blue_multiplier) >> 7;
        u32 rgba = (red & 0xffu) | (green & 0xffu) << 8 | (blue & 0xffu) << 16 | (u32)quad->alpha << 24;

        menu_bg_vertex(&draw->quads[i][0], &screen_points[quad->vertex[0]], rgba, texture_x, texture_y);
        menu_bg_vertex(&draw->quads[i][1], &screen_points[quad->vertex[1]], rgba, texture_right, texture_y);
        menu_bg_vertex(&draw->quads[i][2], &screen_points[quad->vertex[2]], rgba, texture_x, texture_bottom);
        menu_bg_vertex(&draw->quads[i][3], &screen_points[quad->vertex[3]], rgba, texture_right, texture_bottom);
    }
    x1_nmlModelDirectDraw(1, menu_bg_wall_draw, draw);
}

/*
 * Per-frame update of one menu background row. Its two walls are drawn each
 * frame, and the task is removed once tasks_finished is non-zero. Returns the
 * work block while the task continues.
 */
/* The width of each row before its last step: the picture shows the step from it to the width
 * after (main/step_loop.h). */
static float menuBgScaleFrom[MENU_BG_TASK_COUNT];

static int task_menubg(XglTaskPrefix *task_prefix) {
    MenuBgTask *task = (MenuBgTask *)task_prefix;
    int frame_delay;
    float scale;

    if (!x1_StepDrawRun && task->index < MENU_BG_TASK_COUNT) {
        menuBgScaleFrom[task->index] = task->horizontal_scale;
    }
    /* INIT picks the random offsets and start delay, DELAY waits, SHRINK decays horizontal_scale to
     * zero. A draw run draws the rows as the last pass left them. */
    switch (x1_StepDrawRun ? MENU_BG_STATE_DONE : task->state) {
    case MENU_BG_STATE_INIT:
        task->horizontal_offset = 2.0f * (x1_xglFRand() - 1.5f);
        task->vertical_offset = x1_I2F((8 - task->index) * 2) * MENU_BG_VERTICAL_OFFSET_FACTOR;
        task->depth_offset = (x1_xglFRand() - 1.5f) * 0.5f;
        task->horizontal_scale = 2.0f * x1_xglFRand() + 7.0f;
        /* The row starts here: it has no width before this step. */
        if (task->index < MENU_BG_TASK_COUNT) {
            menuBgScaleFrom[task->index] = task->horizontal_scale;
        }
        task->mirrored_depth_offset = (x1_xglFRand() - 1.5f) * 0.5f;
        frame_delay = x1_xglSRand() & MENU_BG_START_DELAY_MASK;
        task->state = MENU_BG_STATE_DELAY;
        task->remaining_frames = frame_delay;
        /* fall through */
    case MENU_BG_STATE_DELAY:
        if (task->remaining_frames != 0) {
            task->remaining_frames--;
            break;
        }
        task->state = MENU_BG_STATE_SHRINK;
        /* fall through */
    case MENU_BG_STATE_SHRINK:
        task->horizontal_scale *= MENU_BG_HORIZONTAL_DECAY;
        if (task->horizontal_scale < MENU_BG_MIN_HORIZONTAL_LIMIT) {
            task->horizontal_scale = 0.0f;
            task->state = MENU_BG_STATE_DONE;
        }
        break;
    }

    /* The first row also sends the colour table and positions the camera. */
    if (task->index == 0) {
        StudioCamera *camera;

        x1_frame_set_cinema(0);
        x1_nmlModelDirectDraw(1, menu_bg_texture_upload, task->work);
        camera = x1_xglStudioGetCamera2(task->work->camera_id);
        (&camera->position.vector)->x = 0.0f;
        (&camera->position.vector)->y = 0.0f;
        (&camera->position.vector)->z = task->work->camera_position_z;
        (&camera->position.vector)->w = 1.0f;
        (&camera->rotation.vector)->w = 1.0f;
        (&camera->rotation.vector)->x = 0.0f;
        (&camera->rotation.vector)->y = 0.0f;
        (&camera->rotation.vector)->z = 0.0f;
        x1_xglCameraMove(camera);
    }

    /* The walls at the width that the picture has reached, the row's own width kept. */
    scale = task->horizontal_scale;
    if (x1_StepDrawReached < 1.0f && task->index < MENU_BG_TASK_COUNT) {
        task->horizontal_scale = x1_StepBetweenF(menuBgScaleFrom[task->index], scale, x1_StepDrawReached);
    }
    task_menubg_sub(task_prefix, 1.0f);
    task_menubg_sub(task_prefix, -1.0f);
    if (x1_frame_picture_extend() != 0 && (task->index == 0 || task->index == MENU_BG_TASK_COUNT - 1)) {
        /* The rows lie at an angle, and the sixteen cover the original picture's corners only. In a
         * wider picture the first and the last row are drawn again as the rows beyond them. */
        const float kept = task->vertical_offset;
        int row;

        for (row = 1; row <= MENU_BG_WIDE_ROWS; row++) {
            const int index = task->index == 0 ? -row : MENU_BG_TASK_COUNT - 1 + row;

            task->vertical_offset = x1_I2F((8 - index) * 2) * MENU_BG_VERTICAL_OFFSET_FACTOR;
            task_menubg_sub(task_prefix, 1.0f);
            task_menubg_sub(task_prefix, -1.0f);
        }
        task->vertical_offset = kept;
    }
    task->horizontal_scale = scale;
    if (task->work->tasks_finished == 0 || x1_StepDrawRun) {
        return 1;
    }
    return x1_xglTaskRemove(task_prefix);
}

/*
 * Starts the menu background: randomizes the colours in work and adds the 16 row tasks to
 * scheduler, each with its row index and a random vertical texture position.
 */
void x1_tyaMenuBgEntry(XglTaskScheduler *scheduler, MenuBgTaskParameters *work) {
    int color_index;
    int task_index;
    u32 *color_cursor = work->colors;

    work->tasks_finished = 0;
    for (color_index = MENU_BG_COLOR_COUNT - 1; color_index >= 0; color_index--) {
        u32 shade = x1_xglSRand() & 0x30;

        *color_cursor = shade * 0x010101 + 0x80808080;
        color_cursor++;
    }

    for (task_index = 0; task_index < MENU_BG_TASK_COUNT; task_index++) {
        XglTaskPrefix *entry = 0;
        MenuBgTask *task;
        u32 randomized_y;

        if (scheduler != 0) {
            entry = scheduler->active_tail;
        }
        task = (MenuBgTask *)x1_xglTaskEntryNext(scheduler, task_menubg, entry);
        if (task != 0) {
            task->index = task_index;
            task->state = 0;
            task->position_x = 0;
            randomized_y = x1_xglSRand() & 0x3f;
            task->work = work;
            task->position_y = randomized_y;
        }
    }
}
