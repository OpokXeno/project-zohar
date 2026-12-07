#include "common.h"
#include "shared.h"
#include "main/act_1.h"
#include "main/act_3.h"
#include "main/xgl_2.h"
#include "main/xgl_studio.h"
#include "main/xgl_light.h"
#include "main/Undulate.h"
#include "nml_model_set.h"
#include "main/res_get_path.h"
#include "main/xgl_sound.h"
#include "main/save_block.h"
#include "main/game_loop_state.h"
#include "main/enemy_1.h"
#include "quadword.h"
#include "engine/zgs_vec.h"
#include "x1_frame.h"
#include "x1_nml.h"
#include "zohar/zr.h"

/*
 * The actors' shadows (kinds 1 to 4) and their footstep sounds.
 *
 * The shadow pass of the field (GameDrawShadow) calls ACT_DrawShadowBegin, then
 * ACT_DrawShadow for every actor that casts a shadow, then ACT_DrawShadowEnd. The
 * original projected the shadow's points on the main processor and queued small
 * drawing command blocks for the model library's flush (nmlModelDirectSend, modes 1
 * and 2), which sent them right after the opaque models of the main view. Here the
 * points are projected the same way and copied with the state of their draw into the
 * library's frame memory, and a draw function is queued in their place
 * (nmlModelDirectDraw). The flush calls it at the same place, and it draws with the
 * 2D interface of the render services.
 *
 * The projected points are in the original's drawing coordinates: x and y with four
 * fraction bits in the area of 4096 units centred on 2048, and 24 bits of depth with
 * larger values nearer. The 2D interface takes the same depth and x and y relative to
 * the picture's top left corner.
 *
 * Kinds 3 and 4 are shadow volumes drawn on the picture's alpha byte. The render services
 * keep its top bit as the mask and the rest in the picture's alpha. The original's
 * registers, field by field:
 *
 * ACT_DrawShadowBegin: depth writes off for the whole pass (ZBUF ZMSK 1), then a sprite
 * over the picture with the alpha test "never" failing to the frame only, the depth test
 * "greater" at depth 0xF00000 and every bit but the alpha byte masked (FBMSK 0x00FFFFFF):
 * it writes the alpha byte 0x80 where the scene is not nearer. ACT_DrawShadowEnd turns
 * depth writes on again.
 *
 * Per volume segment, all without blending and with the depth test "greater":
 * 1. Back quads, alpha test "never" failing to the frame only, every bit masked but the
 *    alpha's top bit (FBMSK 0x7FFFFFFF), alpha 0: clears the top bit where the back of the
 *    volume is in front of the scene.
 * 2. A texture flush, then the front quads textured with the picture itself (TEX0: the
 *    frame buffer, 512 by 512, the texture's alpha used, modulate, vertex color black with
 *    the shadow strength A as alpha), blended (Cs - Cd) * A / 128 + Cd with Cs black, so
 *    every channel becomes Cd * (128 - A) / 128, and nothing masked. The alpha test is
 *    "equal" to A: the picture's alpha byte At under the pixel passes when
 *    (At * A) >> 7 == A, which is At from 128 to 128 + 127 / A. Failing pixels keep
 *    everything. A darkened pixel gets the alpha byte A.
 * 3. The back quads again with alpha 0x80: sets the top bit where the back is in front.
 *
 * So the front faces darken where the scene lies inside the volume and the byte is still
 * the 0x80 the begin wrote. A darkened pixel holds A, or A + 0x80 once a later segment's
 * back quads set the top bit again, and both fail the test of any later segment whose
 * strength times A is 128 or more: within one shadow pass a pixel is darkened once. The
 * port tests the top bit with the mask and the rest with the picture's alpha, which a
 * capture taken where the original flushed the texture gives to the front quads.
 * Differences: a byte above 128 does not fit the picture's alpha, so after a darkening
 * of strength above 128 the port can darken the pixel again where the original could not,
 * and the original darkens a pixel again when both strengths multiply to less than 128
 * (strengths below 12), the port does not.
 */

/* The picture's top left corner in the drawing coordinates, with four fraction bits. */
#define SHADOW_ORIGIN_X ((2048 - ZR_GAME_WIDTH / 2) * 16)
#define SHADOW_ORIGIN_Y ((2048 - ZR_GAME_HEIGHT / 2) * 16)
/* The depth of the sprite that sets the mask: everything but the nearest depths. */
#define SHADOW_MASK_SPRITE_DEPTH 0x00F00000u
/* Where the front quads take the picture's texel: the original's texture origin in the
 * drawing coordinates, half a pixel left of and 9/16 of a pixel above the picture's
 * corner, so that each pixel reads its own texel. */
#define SHADOW_TEXTURE_ORIGIN_X 0x6ff8
#define SHADOW_TEXTURE_ORIGIN_Y 0x71f7
/* The capture that stands for the picture the front quads read. The work slot is taken
 * and used at once wherever it serves, as here. */
#define SHADOW_CAPTURE_SLOT X1_FRAME_CAPTURE_SCREEN_WORK

/* Footstep gaits (the FOOT_STEP_* sound ids are in shared.h). */
#define FOOT_MOTION_WALK 1
#define FOOT_MOTION_RUN 3
#define FOOT_MOTION_FLAG_NO_STEP 2
#define FOOT_ACTOR_KIND_COUNT 6
#define FOOT_PREVIOUS_FRAME_NONE 99
/* The ground query of the controlled actor's step: a floor at or below the actor
 * (UNDU_QUERY_FLOOR_BELOW) in the same level (UNDU_QUERY_SAME_LEVEL). */
#define FOOT_QUERY_FLAGS 0x810

#define SHADOW_GROUND_LIFT 0.02f /* shadow plane sits just above the ground */
#define SHADOW_DROP_CONTACT_DEPTH 0.5f
#define SHADOW_CONTACT_END 255 /* matrix_index sentinel ending a contact list */
#define SHADOW_VERTEX_COUNT 16
#define SHADOW_CIRCLE_QUAD_COUNT 14  /* quads in dropCircleIndexTable */
#define SCREEN_CLIP_MASK 0xffff0000u /* coordinates outside the 16-bit drawing area */
#define SHADOW_SEGMENT_MAX 8         /* segments of one contact run: 128 vertices */

/* Actor flags the shadow pass reads. */
#define ACTOR_FLAG_CULLED 0x1000
#define ACTOR_FLAG_OWN_LIGHT 0x8000
#define ACTOR_FLAG_NO_FOOTSTEP 0x100

/* A point after xglRotTransPersN: x and y as integers with four fraction bits, the
 * depth as an integer and 1 / w. */
typedef union {
    Vector4 vector;
    struct {
        int x;
        int y;
        int z;
        float q;
    } screen;
} ActScreenPoint;

/* A joint matrix of the actor's skeleton (Actor.jointMatrices), 0x40 bytes each. */
typedef struct {
    Matrix4 elements;
} ActShadowMatrix;

/* One contact record of a drop shadow definition: a joint and two widths, or, ending a
 * run, an offset along one axis of the last joint. */
typedef union {
    struct {
        signed char end_width;
        signed char midpoint_width;
    } segment;
    struct {
        signed char offset;
        signed char axis;
    } terminal;
} DropShadowContactPayload;

typedef struct {
    u8 matrix_index;
    DropShadowContactPayload payload;
} DropShadowContactRecord;

/* One definition of x1_DropShadowDefineTable (main/debug.c): the runs of an actor whose
 * id matches (id & kind_mask) == kind_value. */
typedef struct {
    u16 kind_mask;
    u16 kind_value;
    DropShadowContactRecord *contacts;
} DropShadowContactDefinition;

typedef struct {
    u8 quad_indices[14][4];
} DrawDropCircleIndexTable;

/* The work of one drop shadow (the original kept it in the scratchpad). */
typedef struct {
    union {
        float values[4];
        Vector4 vector;
    } temporary;
    Vector4 outer_offset;
    Vector4 inner_offset;
    Vector4 axial_offset;
    Vector4 perpendicular;
    ActShadowMatrix model;
    ActShadowMatrix flatten;
    ActShadowMatrix translated_end;
    ActShadowMatrix first_world;
    ActShadowMatrix second_world;
    Vector4 vertices[SHADOW_SEGMENT_MAX * SHADOW_VERTEX_COUNT];
    ActScreenPoint projected[SHADOW_SEGMENT_MAX * SHADOW_VERTEX_COUNT];
    u8 valid[SHADOW_SEGMENT_MAX * SHADOW_VERTEX_COUNT];
    u8 status[SHADOW_CIRCLE_QUAD_COUNT];
    const ActScreenPoint *quads[SHADOW_CIRCLE_QUAD_COUNT][4];
    int camera_index;
    u8 alpha;
} ActDropShadowWorkspace;

/* What the flush draws for one shadow volume segment: its quads, which side of the
 * volume each one is (1 back, 2 front), and the shadow strength. */
typedef struct {
    int alpha;
    u8 status[SHADOW_CIRCLE_QUAD_COUNT];
    Zr2dVertex quads[SHADOW_CIRCLE_QUAD_COUNT][4];
} ActDropShadowDraw;

/* What the flush draws for a circle shadow: two fans of eight points. */
typedef struct {
    Zr2dVertex points[16];
} ActCircleShadowDraw;

/* What the flush draws for one contact of a Zelda shadow: one fan of six points. */
typedef struct {
    Zr2dVertex points[6];
} ActZeldaShadowDraw;

extern EnemyWorkEntry x1_enepc[ENEMY_COUNT];
extern float x1_footstepFrameTime;
extern const float x1_contactCoordScale;
extern DropShadowContactDefinition x1_DropShadowDefineTable[10];
extern const DrawDropCircleIndexTable x1_dropCircleIndexTable;
extern const float x1_dropCircleCornerScale;
extern const float x1_dropCircleHeightOffset;
extern float x1_zeldaShadowMinRadius;

extern void x1_xglMatrixMul(Matrix4 destination, Matrix4 left, Matrix4 right);
extern void x1_xglRotTransPersN(Vector4 *destination, Matrix4 matrix, const Vector4 *vertices, int count,
                                int camera_index);
extern StudioLight *x1_xglStudioGetLight2(void);
extern void x1_xglMatrixRotY(Matrix4 destination, const Matrix4 source, float angle);
extern void x1_xglMatrixTrans(Matrix4 destination, const Matrix4 source, const float translation[4]);
extern void x1_UnduParamInit(UnduParam *query);
extern float x1_UnduCheck(float *sample, void *output, UnduParam *query);

static const DrawDropCircleIndexTable dropShadowIndexTable = {{
    0x04, 0x00, 0x01, 0x06, 0x01, 0x06, 0x07, 0x02, 0x07, 0x02, 0x03, 0x05, 0x0c, 0x09, 0x08, 0x0f, 0x08, 0x0f, 0x0e,
    0x0b, 0x0e, 0x0b, 0x0a, 0x0d, 0x00, 0x04, 0x08, 0x0c, 0x04, 0x01, 0x0c, 0x09, 0x01, 0x07, 0x09, 0x0f, 0x07, 0x03,
    0x0f, 0x0b, 0x03, 0x05, 0x0b, 0x0d, 0x05, 0x02, 0x0d, 0x0a, 0x02, 0x06, 0x0a, 0x0e, 0x06, 0x00, 0x0e, 0x08,
}};

const DrawDropCircleIndexTable x1_dropCircleIndexTable = {.quad_indices = {{4, 0, 1, 6},
                                                                        {1, 6, 7, 2},
                                                                        {7, 2, 3, 5},
                                                                        {12, 9, 8, 15},
                                                                        {8, 15, 14, 11},
                                                                        {14, 11, 10, 13},
                                                                        {0, 4, 8, 12},
                                                                        {4, 1, 12, 9},
                                                                        {1, 7, 9, 15},
                                                                        {7, 3, 15, 11},
                                                                        {3, 5, 11, 13},
                                                                        {5, 2, 13, 10},
                                                                        {2, 6, 10, 14},
                                                                        {6, 0, 14, 8}}};

/* Per-character foot tables, referenced by foot_tbl: the walk's two contact frames,
 * then the run's. */
static u8 foot_sion[] = {2, 16, 1, 12};

static u8 foot_kosmos[] = {2, 16, 1, 12};

static u8 foot_chaos[] = {2, 16, 1, 12};

static u8 foot_momo[] = {2, 15, 1, 12};

static u8 foot_ziggy[] = {2, 16, 1, 12};

static u8 foot_jr[] = {2, 16, 1, 12};

static u8 *foot_tbl[6] = {foot_sion, foot_kosmos, foot_chaos, foot_momo, foot_ziggy, foot_jr};

/* The circle shadow's two fans: bit 0 gives the point no alpha (the rim), bit 1 marks
 * the two points that start a fan. */
static u8 rgbaw_0[16] = {2, 3, 1, 1, 1, 1, 1, 0, 2, 3, 1, 1, 1, 1, 1, 0};

/* ---- Drawing in the flush ---- */

/* A projected point as a vertex of the 2D interface. */
static void shadow_vertex(Zr2dVertex *vertex, const ActScreenPoint *point, u32 rgba) {
    vertex->x = point->screen.x - SHADOW_ORIGIN_X;
    vertex->y = point->screen.y - SHADOW_ORIGIN_Y;
    vertex->z = (u32)point->screen.z & 0xffffffu;
    vertex->rgba = rgba;
    vertex->s = 0.0f;
    vertex->t = 0.0f;
    vertex->q = 1.0f;
    vertex->fog = 255;
}

/* The state of the flat shadows (kinds 1 and 2): normal blending of black by the
 * points' alpha, the depth test "greater or equal" without depth writes, and only the
 * color written (the original's alpha test "never" with color-only failure). */
static void shadow_flat_state(ZrState *state) {
    zr_state_default(state);
    state->blend = ZR_BLEND_NORMAL;
    state->depth_test = ZR_DEPTH_GEQUAL;
    state->depth_write = 0;
    state->color_mask = ZR_WRITE_RGB;
    state->mask_write = ZR_MASK_KEEP;
}

/* ACT_DrawShadowBegin's draw: a sprite over the picture that writes only alpha, 128,
 * and so sets the mask, where the depth test "greater" against a depth near the
 * camera passes. */
static void shadow_begin_draw(void *user) {
    ZrFrame *frame = x1_frame_current();
    Zr2dVertex corners[2];
    ZrState state;

    (void)user;
    if (frame == 0) {
        return;
    }
    zr_state_default(&state);
    state.depth_test = ZR_DEPTH_GREATER;
    state.depth_write = 0;
    state.color_mask = ZR_WRITE_A;
    state.mask_write = ZR_MASK_SET;
    memset(corners, 0, sizeof(corners));
    /* The whole picture, which may be wider than the original's and has it in its middle. */
    corners[0].x = -(x1_frame_picture_extend() * 16);
    corners[1].x = (ZR_GAME_WIDTH + x1_frame_picture_extend()) * 16;
    corners[1].y = ZR_GAME_HEIGHT * 16;
    corners[0].z = corners[1].z = SHADOW_MASK_SPRITE_DEPTH;
    corners[0].rgba = corners[1].rgba = 0x80000000u;
    corners[0].q = corners[1].q = 1.0f;
    corners[0].fog = corners[1].fog = 255;
    zr_2d_set_state(frame, &state);
    zr_2d_sprite(frame, corners);
}

static void shadow_circle_draw(void *user) {
    const ActCircleShadowDraw *draw = user;
    ZrFrame *frame = x1_frame_current();
    ZrState state;

    if (frame == 0) {
        return;
    }
    shadow_flat_state(&state);
    zr_2d_set_state(frame, &state);
    zr_2d_fan(frame, &draw->points[0], 8);
    zr_2d_fan(frame, &draw->points[8], 8);
}

static void shadow_zelda_draw(void *user) {
    const ActZeldaShadowDraw *draw = user;
    ZrFrame *frame = x1_frame_current();
    ZrState state;

    if (frame == 0) {
        return;
    }
    shadow_flat_state(&state);
    zr_2d_set_state(frame, &state);
    zr_2d_fan(frame, draw->points, 6);
}

/* Draws the quads of one side of a volume segment as triangles: each quad is a strip
 * of its four points. */
static void shadow_volume_side(ZrFrame *frame, const ActDropShadowDraw *draw, int status, u32 rgba) {
    Zr2dVertex triangles[SHADOW_CIRCLE_QUAD_COUNT * 6];
    int count = 0;
    int quad;
    int corner;

    for (quad = 0; quad < SHADOW_CIRCLE_QUAD_COUNT; quad++) {
        static const u8 strip[6] = {0, 1, 2, 1, 2, 3};

        if (draw->status[quad] != status) {
            continue;
        }
        for (corner = 0; corner < 6; corner++) {
            triangles[count] = draw->quads[quad][strip[corner]];
            triangles[count].rgba = rgba;
            count++;
        }
    }
    zr_2d_triangles(frame, triangles, count);
}

/* Captures the part of the picture that the quads of one side of a volume segment cover. */
static void shadow_volume_capture(ZrFrame *frame, const ActDropShadowDraw *draw, int status) {
    float left = 1.0e6f, top = 1.0e6f, right = -1.0e6f, bottom = -1.0e6f;
    int quad;
    int corner;

    for (quad = 0; quad < SHADOW_CIRCLE_QUAD_COUNT; quad++) {
        if (draw->status[quad] != status) {
            continue;
        }
        for (corner = 0; corner < 4; corner++) {
            const float x = (float)draw->quads[quad][corner].x / 16.0f;
            const float y = (float)draw->quads[quad][corner].y / 16.0f;

            left = x < left ? x : left;
            right = x > right ? x : right;
            top = y < top ? y : top;
            bottom = y > bottom ? y : bottom;
        }
    }
    if (right >= left) {
        /* The texture stands half a pixel of the original's beside the quads. */
        zr_target_capture_area(frame, SHADOW_CAPTURE_SLOT, left - 1.0f, top - 1.0f, right + 1.0f, bottom + 1.0f);
    }
}

/* One volume segment (the passes described at the top of the file): the back faces clear
 * the mask where they are in front of the scene, the front faces darken by the shadow
 * strength where they are in front of the scene, the mask is set and the pixel's alpha is
 * still the begin's 128, and the back faces set the mask again. */
static void shadow_volume_draw(void *user) {
    const ActDropShadowDraw *draw = user;
    ZrFrame *frame = x1_frame_current();
    ZrState state;

    if (frame == 0) {
        return;
    }
    zr_state_default(&state);
    state.depth_test = ZR_DEPTH_GREATER;
    state.depth_write = 0;
    state.color_mask = 0;
    state.mask_write = ZR_MASK_CLEAR;
    zr_2d_set_state(frame, &state);
    shadow_volume_side(frame, draw, 1, 0);

    /* The texture flush: the front quads read the picture as it is now. The original's
     * alpha test sees the whole byte. Here the mask test takes its top bit and the alpha
     * test the rest, which the capture holds: 128 where nothing darkened the pixel. */
    shadow_volume_capture(frame, draw, 2);
    zr_state_default(&state);
    state.blend = ZR_BLEND_FIXED;
    state.fixed_alpha = (u8)draw->alpha;
    state.depth_test = ZR_DEPTH_GREATER;
    state.depth_write = 0;
    state.alpha_test = ZR_ATEST_EQUAL;
    state.alpha_ref = (u8)draw->alpha;
    state.alpha_fail = ZR_AFAIL_KEEP;
    state.color_mask = ZR_WRITE_ALL;
    state.mask_test = ZR_MASKTEST_WHERE_SET;
    state.mask_write = draw->alpha >= 128 ? ZR_MASK_SET : ZR_MASK_CLEAR;
    state.texture.kind = ZR_TEXTURE_CAPTURE;
    state.texture.slot = SHADOW_CAPTURE_SLOT;
    state.texture_function = ZR_TFX_MODULATE;
    state.texture_alpha = 1;
    state.clamp_u = 1;
    state.clamp_v = 1;
    zr_2d_set_state(frame, &state);
    shadow_volume_side(frame, draw, 2, (u32)draw->alpha << 24);

    zr_state_default(&state);
    state.depth_test = ZR_DEPTH_GREATER;
    state.depth_write = 0;
    state.color_mask = 0;
    state.mask_write = ZR_MASK_SET;
    zr_2d_set_state(frame, &state);
    shadow_volume_side(frame, draw, 1, 0x80000000u);
}

/* Index of the first active camera of the studio, 8 when there is none. */
static int shadow_camera(void) {
    int camera_index;

    for (camera_index = 0; camera_index < 8; camera_index++) {
        if (x1_xglStudioGetCamera2(camera_index)->active == 1) {
            break;
        }
    }
    return camera_index;
}

/* True when a projected point is outside the 16-bit drawing area or behind the camera. */
static int shadow_clipped(const ActScreenPoint *point) {
    return ((u32)point->screen.x & SCREEN_CLIP_MASK) || ((u32)point->screen.y & SCREEN_CLIP_MASK) ||
           point->screen.z < 0;
}

/* The actor's joint matrices, the first being the root. */
static ActShadowMatrix *shadow_matrices(Actor *x1_actor) {
    return x1_actor->jointMatrices;
}

/*
 * Plays a footstep sound when a walking or running actor reaches one of the two
 * contact frames of its gait.
 */
static void Footstep(Actor *x1_actor) {
    UnduParam collision;
    float position[3];
    short previous = x1_actor->last_step_distance;
    unsigned int kind_index = (u16)x1_actor->inUseId - 1;
    int sound;
    u16 motion;
    u16 leader;
    u8 *contacts;
    int frame;
    unsigned int material;
    int bank;
    int before_first;
    int before_second;
    u8 contact_frame;

    /* The enemy work entry's byte at +0x37a2 switches footsteps on for an actor other
     * than the controlled one (enemy_1.h names it freeze_state). */
    if (kind_index < FOOT_ACTOR_KIND_COUNT &&
        (x1_actor == x1_GameLoopState.controlled_actor || x1_enepc[x1_actor->number].freeze_state)) {
        motion = x1_actor->animation.slot.currentDataId;
        x1_actor->last_step_distance = FOOT_PREVIOUS_FRAME_NONE;
        if ((motion == FOOT_MOTION_WALK || motion == FOOT_MOTION_RUN) &&
            !(x1_actor->animation.slot.flags & FOOT_MOTION_FLAG_NO_STEP)) {
            sound = 0;
            memcpy(&leader, &x1_SaveData[X1_SAVE_LEADER_BATTLE_ID], sizeof(leader));
            contacts = foot_tbl[leader - 1];
            if (motion == FOOT_MOTION_RUN)
                contacts += 2;
            frame = x1_F2I(zgs_console_div(x1_actor->animation.slot.frame, x1_footstepFrameTime));
            contact_frame = contacts[0];
            before_first = previous < contact_frame;
            if ((before_first != 0 && frame >= contact_frame) || (frame < previous && before_first != 0)) {
                sound = FOOT_STEP_WALK_A;
                if (x1_actor->animation.slot.currentDataId == FOOT_MOTION_RUN)
                    sound = FOOT_STEP_RUN_A;
            }
            contact_frame = contacts[1];
            before_second = previous < contact_frame;
            if ((before_second != 0 && frame >= contact_frame) || (frame < previous && before_second != 0)) {
                sound = FOOT_STEP_WALK_B;
                if (x1_actor->animation.slot.currentDataId == FOOT_MOTION_RUN)
                    sound = FOOT_STEP_RUN_B;
            }
            x1_actor->last_step_distance = frame;
            if (sound != 0) {
                /* Controlled actor: the sound is offset by the ground material. Others use their enemy bank. */
                if (x1_actor == x1_GameLoopState.controlled_actor) {
                    x1_UnduParamInit(&collision);
                    collision.header = x1_UnduDataGetHeader(0x303, 0x8000);
                    collision.attrMask = FOOT_QUERY_FLAGS;
                    position[0] = x1_actor->position.x;
                    position[1] = x1_actor->position.y;
                    position[2] = x1_actor->position.z;
                    x1_UnduCheck(position, 0, &collision);
                    material = (u32)(collision.attribute & 0xff00) - 0x2300;
                    if (material < 0x301)
                        sound += material >> 6;
                } else {
                    bank = x1_RES_GetEnemySeBank(x1_actor->inUseId);
                    if (bank != -1)
                        sound = bank + (sound & 0xffff);
                    else
                        sound = 0;
                }
                if (sound != 0)
                    x1_xglSoundEffectNormalID(sound, 0);
            }
        }
    }
}

/*
 * Draws the circular shadow under an actor. Builds the ground-plane matrix, projects
 * the 16 circle points and queues one draw, unless a point falls outside the drawing
 * area or behind the camera. The circle is two fans around its middle, black with the
 * shadow strength there and no alpha at the rim.
 */
static void DrawCircleShadow(Actor *x1_actor) {
    Matrix4 model;
    Matrix4 transform;
    Vector4 vertices[16];
    ActScreenPoint projected[16];
    ActCircleShadowDraw *draw;
    float zero_coordinate = 0.0f;
    float radius;
    float corner;
    int camera_index;
    int i;

    x1_xglMatrixUnit(model);
    model[3][0] = x1_actor->position.x;
    model[3][2] = x1_actor->position.z;
    if (x1_actor->translate_y == GROUND_HEIGHT_NONE) {
        model[3][1] = x1_actor->position.y + SHADOW_GROUND_LIFT;
    } else {
        model[3][1] = x1_actor->translate_y + SHADOW_GROUND_LIFT;
    }
    x1_xglMatrixRotY(transform, model, x1_actor->rotation.y);
    camera_index = shadow_camera();
    radius = x1_actor->body_radius;
    corner = radius * 0.7f;
    /* The two half circles: points 0 and 8 are the middle, the others run along the
     * rim from (0, R) through (R, 0) to (0, -R) and back through (-R, 0). */
    vertices[0].x = vertices[1].x = vertices[5].x = vertices[14].x = vertices[15].x = zero_coordinate;
    vertices[6].x = vertices[7].x = vertices[8].x = vertices[9].x = vertices[13].x = -zero_coordinate;
    vertices[2].x = vertices[4].x = radius - (radius - corner);
    vertices[10].x = vertices[12].x = -vertices[2].x;
    vertices[3].x = radius;
    vertices[11].x = -radius;
    for (i = 0; i < 16; i++) {
        vertices[i].y = zero_coordinate;
        vertices[i].w = 1.0f;
    }
    vertices[0].z = vertices[3].z = vertices[7].z = vertices[8].z = vertices[11].z = vertices[15].z = zero_coordinate;
    vertices[2].z = vertices[12].z = corner;
    vertices[4].z = vertices[10].z = -corner;
    vertices[1].z = vertices[13].z = vertices[14].z = radius;
    vertices[5].z = vertices[6].z = vertices[9].z = -radius;
    x1_xglRotTransPersN(&projected[0].vector, transform, vertices, 16, camera_index);
    /* Skip the shadow when any projected point is outside the drawing area or behind the camera. */
    for (i = 0; i < 16; i++) {
        if (shadow_clipped(&projected[i])) {
            return;
        }
    }
    draw = x1_nml_frame_alloc(sizeof(*draw));
    if (draw == 0) {
        return;
    }
    for (i = 0; i < 16; i++) {
        u32 alpha = (rgbaw_0[i] & 1) ? 0 : x1_actor->shadowSize;

        shadow_vertex(&draw->points[i], &projected[i], alpha << 24);
    }
    x1_nmlModelDirectDraw(1, shadow_circle_draw, draw);
}

/*
 * Projects the five points of one Zelda shadow contact and queues them as one fan.
 * The shadow is skipped when a point is outside the drawing area or behind the camera.
 */
static void DrawZeldaShadowSub(const Matrix4 root, ActShadowMatrix *matrix, float height, float angle, float radius,
                               int camera_index) {
    Matrix4 transform;
    Vector4 translation;
    Vector4 vertices[5];
    ActScreenPoint projected[5];
    ActZeldaShadowDraw *draw;
    float alpha;
    u32 middle;
    int i;

    x1_xglMatrixMul(transform, (float (*)[4])root, matrix->elements);
    translation.x = transform[3][0];
    translation.y = transform[3][1];
    translation.z = transform[3][2];
    translation.w = 1.0f;
    x1_xglMatrixStackUnit();
    x1_xglMatrixStackTrans(&translation.x);
    x1_xglMatrixStackRotY(angle);

    translation.x = 0.0f;
    translation.y = 0.0f;
    translation.z = 0.0f;
    x1_xglMatrixStackMulVector(&vertices[0], &translation);
    translation.x = -0.1f;
    x1_xglMatrixStackMulVector(&vertices[1], &translation);
    translation.x = 0.1f;
    x1_xglMatrixStackMulVector(&vertices[3], &translation);
    translation.x = 0.0f;
    translation.z = -0.15f;
    x1_xglMatrixStackMulVector(&vertices[2], &translation);
    translation.z = radius;
    x1_xglMatrixStackMulVector(&vertices[4], &translation);

    x1_xglRotTransPersN(&projected[0].vector, 0, vertices, 5, camera_index);
    for (i = 0; i < 5; i++) {
        if (shadow_clipped(&projected[i])) {
            return;
        }
    }

    /* Alpha falls off with the matrix height above the shadow height, clamped to 0..1. */
    alpha = (0.05f - ((matrix->elements[3][1] - height) - 0.13f)) * 20.0f;
    if (alpha < 0.0f) {
        alpha = 0.0f;
    }
    if (alpha > 1.0f) {
        alpha = 1.0f;
    }
    middle = (u32)x1_F2I(alpha * 96.0f) << 24;

    draw = x1_nml_frame_alloc(sizeof(*draw));
    if (draw == 0) {
        return;
    }
    /* A fan from the middle around the four outer points, back to the first of them. */
    shadow_vertex(&draw->points[0], &projected[0], middle);
    shadow_vertex(&draw->points[1], &projected[1], 0);
    shadow_vertex(&draw->points[2], &projected[2], 0);
    shadow_vertex(&draw->points[3], &projected[3], 0);
    shadow_vertex(&draw->points[4], &projected[4], 0);
    shadow_vertex(&draw->points[5], &projected[1], 0);
    x1_nmlModelDirectDraw(1, shadow_zelda_draw, draw);
}

/* Draws the round shadows of a Zelda-style actor at two contacts, turned against the
 * light direction. */
static void DrawZeldaShadow(Actor *x1_actor) {
    ActShadowMatrix *matrices = shadow_matrices(x1_actor);
    Matrix4 root;
    float height;
    float radius;
    float angle;
    const float *direction;
    int camera_index;

    if (x1_actor->translate_y == GROUND_HEIGHT_NONE) {
        height = x1_actor->position.y + SHADOW_GROUND_LIFT;
    } else {
        height = x1_actor->translate_y + SHADOW_GROUND_LIFT;
    }
    camera_index = shadow_camera();
    QuadwordCopyMatrix(root, matrices[0].elements);
    direction = &x1_actor->shadow_offset.x;
    radius = zgs_console_sqrt(1.0f - direction[1] * direction[1]) * 0.5f;
    if (radius < x1_zeldaShadowMinRadius) {
        radius = x1_zeldaShadowMinRadius;
    }
    angle = atan2f(-direction[0], -direction[2]);
    DrawZeldaShadowSub(root, &matrices[30], height, angle, radius, camera_index);
    DrawZeldaShadowSub(root, &matrices[20], height, angle, radius, camera_index);
}

/*
 * Records the four points of each shadow quad and stores its winding status (1 or 2)
 * in the workspace. Returns the sum of the statuses, or 0 when any point is invalid.
 */
static int DrawDropShadowSubChk(ActDropShadowWorkspace *shadow, const u8 *quad_indices, int source_index,
                                int quad_count) {
    int processed;
    int status_sum = 0;

    for (processed = 0; processed < quad_count; processed++, quad_indices += 4) {
        const ActScreenPoint *vertices = &shadow->projected[source_index];
        const u8 *valid = &shadow->valid[source_index];
        int x0;
        int x1;
        int x2;
        int y0;
        int y1;
        int y2;
        int orientation;

        if (valid[quad_indices[0]] == 0 || valid[quad_indices[1]] == 0 || valid[quad_indices[2]] == 0 ||
            valid[quad_indices[3]] == 0) {
            return 0;
        }
        shadow->quads[processed][0] = &vertices[quad_indices[0]];
        shadow->quads[processed][1] = &vertices[quad_indices[1]];
        shadow->quads[processed][2] = &vertices[quad_indices[2]];
        shadow->quads[processed][3] = &vertices[quad_indices[3]];
        x0 = vertices[quad_indices[0]].screen.x;
        y0 = vertices[quad_indices[0]].screen.y;
        x1 = vertices[quad_indices[1]].screen.x;
        y1 = vertices[quad_indices[1]].screen.y;
        x2 = vertices[quad_indices[2]].screen.x;
        y2 = vertices[quad_indices[2]].screen.y;

        orientation = x2 * y0 + x0 * y1 + x1 * y2 - x2 * y1 - x0 * y2 - x1 * y0;
        shadow->status[processed] = (float)orientation >= 0.0f ? 1 : 2;
        status_sum += shadow->status[processed];
    }
    return status_sum;
}

/* Queues the draw of one checked volume segment: its back quads (status 1) and front
 * quads (status 2) with the shadow strength. */
static void DrawDropShadowQueue(const ActDropShadowWorkspace *shadow) {
    ActDropShadowDraw *draw = x1_nml_frame_alloc(sizeof(*draw));
    int quad;
    int corner;

    if (draw == 0) {
        return;
    }
    draw->alpha = shadow->alpha;
    for (quad = 0; quad < SHADOW_CIRCLE_QUAD_COUNT; quad++) {
        draw->status[quad] = shadow->status[quad];
        for (corner = 0; corner < 4; corner++) {
            const ActScreenPoint *point = shadow->quads[quad][corner];
            Zr2dVertex *vertex = &draw->quads[quad][corner];

            shadow_vertex(vertex, point, 0);
            /* The front quads' texture position: the point's own place in the picture,
             * measured from the original's texture origin in sixteenths of a texel. */
            vertex->s = x1_I2F(point->screen.x - SHADOW_TEXTURE_ORIGIN_X + x1_frame_picture_extend() * 16) /
                        (float)(x1_frame_picture_width() * 16);
            vertex->t = x1_I2F(point->screen.y - SHADOW_TEXTURE_ORIGIN_Y) / (float)(ZR_GAME_HEIGHT * 16);
        }
    }
    x1_nmlModelDirectDraw(1, shadow_volume_draw, draw);
}

/* Projects the work's vertices and marks the ones outside the drawing area or behind
 * the camera as invalid. Returns nonzero when one is valid. */
static int DrawDropShadowProject(ActDropShadowWorkspace *work, int vertex_count) {
    int visible = 0;
    int i;

    x1_xglRotTransPersN(&work->projected[0].vector, 0, work->vertices, vertex_count, work->camera_index);
    for (i = 0; i < vertex_count; i++) {
        /* The original took the stored 1 / w as the valid word of a point. */
        work->valid[i] = work->projected[i].screen.q != 0.0f;
        if (shadow_clipped(&work->projected[i])) {
            work->valid[i] = 0;
        } else {
            visible = 1;
        }
    }
    return visible;
}

/*
 * Builds the drop shadow volume for a run of contact records, projects its vertices,
 * and queues the visible segments. Returns the contact record after the run.
 */
static DropShadowContactRecord *DrawDropShadowSub(Actor *x1_actor, ActDropShadowWorkspace *work,
                                                  DropShadowContactRecord *contacts) {
    ActShadowMatrix *matrices = shadow_matrices(x1_actor);
    float ground_height;
    float length;
    int segments;
    int i;
    Vector4 *points = work->vertices;
    float *first_position = work->first_world.elements[3];
    float *second_position = work->second_world.elements[3];

    if (x1_actor->translate_y == GROUND_HEIGHT_NONE) {
        ground_height = x1_actor->position.y - SHADOW_DROP_CONTACT_DEPTH;
    } else {
        ground_height = x1_actor->translate_y - SHADOW_DROP_CONTACT_DEPTH;
    }
    segments = 0;
    /* Each segment gives eight points around the bone between two joints (0 to 7) and
     * their copies flattened along the light onto a plane below the ground (8 to 15). */
    while (contacts[segments].matrix_index != SHADOW_CONTACT_END && segments < SHADOW_SEGMENT_MAX) {
        ActShadowMatrix *first = &matrices[contacts[segments].matrix_index];
        ActShadowMatrix *second;
        DropShadowContactRecord *contact = &contacts[segments];
        DropShadowContactRecord *next_contact = &contacts[segments + 1];

        if (next_contact->matrix_index != SHADOW_CONTACT_END) {
            second = &matrices[next_contact->matrix_index];
        } else {
            work->temporary.values[0] = 0.0f;
            work->temporary.values[1] = 0.0f;
            work->temporary.values[2] = 0.0f;
            work->temporary.values[next_contact->payload.terminal.axis] =
                x1_I2F(next_contact->payload.terminal.offset) * x1_contactCoordScale;
            work->temporary.values[3] = 1.0f;
            x1_xglMatrixTrans(work->translated_end.elements, first->elements, work->temporary.values);
            second = &work->translated_end;
        }
        x1_xglMatrixMul(work->first_world.elements, work->model.elements, first->elements);
        x1_xglMatrixMul(work->second_world.elements, work->model.elements, second->elements);

        /* Each vector operation changes XYZ and keeps the W of its first operand. */
        zgs_vec_store(work->temporary.values, zgs_vec_sub_xyz(zgs_vec_load(second_position), zgs_vec_load(first_position)));
        x1_xglVectorOuter(&work->perpendicular, &work->temporary.vector, &x1_actor->shadow_offset);
        x1_xglVectorLength(&length, &work->perpendicular);
        x1_xglVectorScaleXYZ(
            &work->outer_offset, &work->perpendicular,
            zgs_console_div(x1_I2F(contact->payload.segment.end_width) * x1_contactCoordScale, length));
        x1_xglVectorScaleXYZ(
            &work->inner_offset, &work->perpendicular,
            zgs_console_div(x1_I2F(contact->payload.segment.midpoint_width) * x1_contactCoordScale, length));
        x1_xglVectorLength(&length, &work->temporary.vector);
        x1_xglVectorScaleXYZ(
            &work->axial_offset, &work->temporary.vector,
            zgs_console_div(x1_I2F(contact->payload.segment.end_width) * x1_contactCoordScale, length));

        /* The flatten matrix takes the plane height from lane w of its input. */
        work->temporary.values[3] = ground_height;
        work->temporary.values[0] = first_position[0];
        work->temporary.values[1] = first_position[1];
        work->temporary.values[2] = first_position[2];
        zgs_vec_store(&points[0], zgs_vec_add_xyz(zgs_vec_load(work->temporary.values), zgs_vec_load(&work->outer_offset)));
        x1_xglVectorMulMat(&points[8], work->flatten.elements, &points[0]);
        points[0].w = 1.0f;
        points[8].w = 1.0f;
        zgs_vec_store(&points[1], zgs_vec_sub_xyz(zgs_vec_load(work->temporary.values), zgs_vec_load(&work->outer_offset)));
        x1_xglVectorMulMat(&points[9], work->flatten.elements, &points[1]);
        points[1].w = 1.0f;
        points[9].w = 1.0f;
        zgs_vec_store(&points[4], zgs_vec_sub_xyz(zgs_vec_load(work->temporary.values), zgs_vec_load(&work->axial_offset)));
        x1_xglVectorMulMat(&points[12], work->flatten.elements, &points[4]);
        points[4].w = 1.0f;
        points[12].w = 1.0f;

        work->temporary.values[0] = second_position[0];
        work->temporary.values[1] = second_position[1];
        work->temporary.values[2] = second_position[2];
        zgs_vec_store(&points[2], zgs_vec_add_xyz(zgs_vec_load(work->temporary.values), zgs_vec_load(&work->outer_offset)));
        x1_xglVectorMulMat(&points[10], work->flatten.elements, &points[2]);
        points[2].w = 1.0f;
        points[10].w = 1.0f;
        zgs_vec_store(&points[3], zgs_vec_sub_xyz(zgs_vec_load(work->temporary.values), zgs_vec_load(&work->outer_offset)));
        x1_xglVectorMulMat(&points[11], work->flatten.elements, &points[3]);
        points[3].w = 1.0f;
        points[11].w = 1.0f;
        zgs_vec_store(&points[5], zgs_vec_add_xyz(zgs_vec_load(work->temporary.values), zgs_vec_load(&work->axial_offset)));
        x1_xglVectorMulMat(&points[13], work->flatten.elements, &points[5]);
        points[5].w = 1.0f;
        points[13].w = 1.0f;

        work->temporary.values[0] = (first_position[0] + second_position[0]) * 0.5f;
        work->temporary.values[1] = (first_position[1] + second_position[1]) * 0.5f;
        work->temporary.values[2] = (first_position[2] + second_position[2]) * 0.5f;
        zgs_vec_store(&points[6], zgs_vec_add_xyz(zgs_vec_load(work->temporary.values), zgs_vec_load(&work->inner_offset)));
        x1_xglVectorMulMat(&points[14], work->flatten.elements, &points[6]);
        points[6].w = 1.0f;
        points[14].w = 1.0f;
        zgs_vec_store(&points[7], zgs_vec_sub_xyz(zgs_vec_load(work->temporary.values), zgs_vec_load(&work->inner_offset)));
        x1_xglVectorMulMat(&points[15], work->flatten.elements, &points[7]);
        points[7].w = 1.0f;
        points[15].w = 1.0f;
        points += SHADOW_VERTEX_COUNT;
        segments++;
    }
    if (!DrawDropShadowProject(work, segments * SHADOW_VERTEX_COUNT)) {
        return contacts + segments + 1;
    }
    work->alpha = x1_actor->shadowSize;
    /* Each segment draws its back quads, its front quads, then its back quads again. */
    for (i = 0; i < segments; i++) {
        if (DrawDropShadowSubChk(work, &dropShadowIndexTable.quad_indices[0][0], i * SHADOW_VERTEX_COUNT,
                                 SHADOW_CIRCLE_QUAD_COUNT)) {
            DrawDropShadowQueue(work);
        }
    }
    return contacts + segments + 1;
}

/*
 * Draws the drop shadow of an actor. Builds the flatten matrix from the light
 * direction, then draws the contact runs of the first matching definition.
 */
static void DrawDropShadow(Actor *x1_actor) {
    static ActDropShadowWorkspace work;
    DropShadowContactDefinition *entry;
    DropShadowContactRecord *contacts;
    u16 actor_kind;
    float light_x = x1_actor->shadow_offset.x;
    float light_z = x1_actor->shadow_offset.z;

    work.camera_index = shadow_camera();
    QuadwordCopyMatrix(work.model.elements, shadow_matrices(x1_actor)[0].elements);
    /* A point (x, y, z) with the plane height h in lane w goes to
     * (x + lx (h - y), h, z + lz (h - y)): along the light onto the plane. */
    memset(&work.flatten, 0, sizeof(work.flatten));
    work.flatten.elements[0][0] = 1.0f;
    work.flatten.elements[1][0] = -light_x;
    work.flatten.elements[1][2] = -light_z;
    work.flatten.elements[2][2] = 1.0f;
    work.flatten.elements[3][0] = light_x;
    work.flatten.elements[3][1] = 1.0f;
    work.flatten.elements[3][2] = light_z;
    /* Use the first definition whose kind mask matches the actor kind. */
    actor_kind = (u16)x1_actor->inUseId;
    for (entry = x1_DropShadowDefineTable; entry->contacts; entry++) {
        if ((entry->kind_mask & actor_kind) == entry->kind_value) {
            contacts = entry->contacts;
            while (contacts->matrix_index != SHADOW_CONTACT_END) {
                /* Draws one run of contact records and returns the record after it. */
                contacts = DrawDropShadowSub(x1_actor, &work, contacts);
            }
            break;
        }
    }
}

/*
 * Draws a round drop shadow volume under an actor, built from 16 points in two rings
 * (8 above the ground, 8 below it).
 */
static void DrawDropCircle(Actor *x1_actor) {
    static ActDropShadowWorkspace work;
    float center[3];
    Vector4 *vertices = work.vertices;
    float radius;
    float corner;
    int i;

    work.camera_index = shadow_camera();
    center[0] = x1_actor->position.x;
    center[2] = x1_actor->position.z;
    if (x1_actor->translate_y == GROUND_HEIGHT_NONE) {
        center[1] = x1_actor->position.y + SHADOW_GROUND_LIFT;
    } else {
        center[1] = x1_actor->translate_y + SHADOW_GROUND_LIFT;
    }
    radius = x1_actor->body_radius;
    corner = radius * x1_dropCircleCornerScale;
    /* Points 0 to 7 form the ring above the ground; 8 to 15 copy their x and z below it. */
    vertices[4].x = vertices[5].x = center[0];
    vertices[0].x = vertices[2].x = center[0] + corner;
    vertices[1].x = vertices[3].x = center[0] - corner;
    vertices[6].x = center[0] + radius;
    vertices[7].x = center[0] - radius;
    vertices[6].z = vertices[7].z = center[2];
    vertices[0].z = vertices[1].z = center[2] + corner;
    vertices[2].z = vertices[3].z = center[2] - corner;
    vertices[4].z = center[2] + radius;
    vertices[5].z = center[2] - radius;
    for (i = 0; i < 8; i++) {
        vertices[i].y = center[1] + x1_dropCircleHeightOffset;
        vertices[i].w = 1.0f;
        vertices[i + 8].x = vertices[i].x;
        vertices[i + 8].z = vertices[i].z;
        vertices[i + 8].y = center[1] - SHADOW_DROP_CONTACT_DEPTH;
        vertices[i + 8].w = 1.0f;
    }
    if (DrawDropShadowProject(&work, 16)) {
        work.alpha = x1_actor->shadowSize;
        if (DrawDropShadowSubChk(&work, &x1_dropCircleIndexTable.quad_indices[0][0], 0, SHADOW_CIRCLE_QUAD_COUNT)) {
            DrawDropShadowQueue(&work);
        }
    }
}

/* Starts the shadow pass: queues the sprite that sets the mask over the picture. */
void x1_ACT_DrawShadowBegin(void) {
    x1_nmlModelDirectDraw(1, shadow_begin_draw, 0);
}

/* Ends the shadow pass. The original queued a block that switched depth writes back
 * on, which the states of the 2D interface do not leave behind. */
void x1_ACT_DrawShadowEnd(void) {}

/*
 * Draws the shadow selected by shadow_kind, then copies the light direction used for
 * it into the actor and plays its footstep sound when applicable.
 */
void x1_ACT_DrawShadow(Actor *x1_actor) {
    StudioLight *light;

    if (x1_actor->flags & ACTOR_FLAG_CULLED)
        return;
    if (x1_actor->jointMatrices == 0)
        return;

    /* With the render services' own shadows the actor casts its shadow from its model. */
    switch (x1_frame_dynamic_shadows() ? 0 : x1_actor->shadow_kind) {
    case 0:
    case 5:
    case 6:
    case 7:
    case 8:
    case 9:
    case 10: break;
    default:
    case 1: DrawCircleShadow(x1_actor); break;
    case 2: DrawZeldaShadow(x1_actor); break;
    case 3: DrawDropCircle(x1_actor); break;
    case 4: DrawDropShadow(x1_actor); break;
    }
    if (x1_actor->flags & ACTOR_FLAG_OWN_LIGHT) {
        light = &x1_actor->light;
    } else {
        light = x1_xglStudioGetLight2();
    }
    QuadwordCopy(&x1_actor->shadow_offset, &light->lights[0].direction);
    if ((x1_actor->inUseId & 0xf000) == 0 && (x1_actor->flags & ACTOR_FLAG_NO_FOOTSTEP) == 0) {
        Footstep(x1_actor);
    }
}

void x1_ACT_DrawShadowInit(void) {}

/* Defined here, not with the data above: moving it before the functions that use it changes the original code or data
 * order. */
/* Explicit scalar literals retained at the original compiler-mapped locations. */
float x1_footstepFrameTime = 0.033333335071802139f;

float x1_zeldaShadowMinRadius = 0.15000000596046448f;

const float x1_contactCoordScale = 0.0099999997764825821f;

const float x1_dropCircleCornerScale = 0.69999998807907104f;

const float x1_dropCircleHeightOffset = 0.20000000298023224f;
