#include "x1_frame.h"
#include "common.h"
#include "shared.h"
#include "main/control_entry.h"
#include "main/game_bg_draw_type.h"
#include "main/game_loop_state.h"
#include "main/xgl_2.h"
#include "main/xgl_light.h"
#include "main/step_loop.h"
#include "main/xgl_render.h"
#include "main/xgl_thread.h"
#include "x1_field_screens.h"
#include "x1_picture.h"

/*
 * The backgrounds of the stages that have no map to draw behind the scene: none (type 0),
 * streaks flying out of the centre (type 1) and four rings of bands with a scrolling star
 * texture (type 2). The entries install the draw as the field loop's clear callback.
 */

#define GAME_BG_PARTICLE_MAX 256
#define GAME_BG_CLEAR_COLOR 0x80000000
/* Scrolling star texture: 64 rows of 32 texels. */
#define GAME_BG_STAR_TEXTURE_WIDTH 32
#define GAME_BG_STAR_TEXTURE_HEIGHT 64
#define GAME_BG_STAR_TEXTURE_PIXELS (GAME_BG_STAR_TEXTURE_WIDTH * GAME_BG_STAR_TEXTURE_HEIGHT)
#define GAME_BG_STAR_COLOR_MASK 0xBFBFBF
#define GAME_BG_STAR_COLOR_BASE 0x80404040
#define GAME_BG_COLOR_NEUTRAL 128

/* The clear sprite: black with alpha 0 over the whole drawing space at a depth beyond the
 * buffer, which the buffer took as its largest value. */
#define GAME_BG_CLEAR_X0 0x6FF8
#define GAME_BG_CLEAR_Y0 0x71F7
#define GAME_BG_CLEAR_X1 0x8FF8
#define GAME_BG_CLEAR_Y1 0x8DF7
#define GAME_BG_CLEAR_DEPTH 0x40000000u

typedef struct GameBgDrawType1Particle {
    u16 x;
    u16 y;
    s16 velocity_x;
    s16 velocity_y;
} GameBgDrawType1Particle;

typedef struct GameBgDrawType1Parameters {
    u8 initialized;
    u8 unmodeled_01[2];
    u8 particle_count;
    s16 spawn_x;
    s16 spawn_y;
    u16 entry_clear[2];
    GameBgDrawType1Particle particles[GAME_BG_PARTICLE_MAX];
} GameBgDrawType1Parameters;

typedef struct GameBgBand {
    float angular_velocity;
    float texture_velocity;
    float angle;
    float texture_phase;
    /* Interleaved x, y coordinates for the circular point ring. */
    float coordinates[128];
} GameBgBand;

typedef struct GameBgDepth {
    float z;
    unsigned int unmodeled_04;
} GameBgDepth;

/* The star texture: 32 by 64 texels, red in the low byte, alpha on the original scale. */
typedef struct GameBgBandTexture {
    unsigned int pixels[GAME_BG_STAR_TEXTURE_PIXELS];
} GameBgBandTexture;

typedef struct GameBgBandParameters {
    unsigned char initialized;
    unsigned char unmodeled_01[2];
    unsigned char point_count;
    float radius;
    float angular_step;
    float scale;
    GameBgBand bands[4];
    GameBgDepth depths[7];
    unsigned char unmodeled_888[72];
    GameBgBandTexture *texture_packet;
} GameBgBandParameters;

/* A point of the screen as the perspective transform gives it: x and y in the drawing space
 * with 4 fraction bits, the depth, and q, the inverse of w. */
typedef struct GameBgProjectedPoint {
    int x;
    int y;
    int z;
    float q;
} GameBgProjectedPoint;

/* The perspective transform of main/xgl_2.c. */
extern void x1_xglRotTransPersN(Vector4 *destination, Matrix4 matrix, const Vector4 *points, int count, int cameraId);

GameBgDrawType1Parameters x1_GameBgDrawType1Param = {0};

/* Whether a particle was placed anew by the last step, which then shows no slide to its place. */
static unsigned char sParticleRespawned[GAME_BG_PARTICLE_MAX];

GameBgBandParameters x1_GameBgDrawType2Param = {0};

/* Light presets of the field, set by the scripts and read by GameIdLightSet. */
StudioLight x1_GameIdLight[16] = {0};

/* The star texture's pixels. The original took them from behind WorkEnd, with the header of
 * their transfer in front. */
static GameBgBandTexture sStarTexture;

/*
 * The clear: a sprite over the whole picture in black with alpha 0, untextured and not
 * blended, with an alpha test that never passes and then writes color and alpha only, and
 * the depth test "greater" at the largest depth. Everything not at the nearest depth goes.
 */
static void clear(void) {
    ZrFrame *frame = x1_screen_frame();
    ZrState state;
    Zr2dVertex corners[2];
    uint32_t black = x1_screen_rgba(0, 0, 0, 0);

    if (frame == 0) {
        return;
    }
    zr_state_default(&state);
    state.alpha_test = ZR_ATEST_NEVER;
    state.alpha_fail = ZR_AFAIL_COLOR_ONLY;
    state.depth_test = ZR_DEPTH_GREATER;
    state.depth_write = 0;
    zr_2d_set_state(frame, &state);
    x1_screen_vertex(&corners[0], GAME_BG_CLEAR_X0, GAME_BG_CLEAR_Y0, GAME_BG_CLEAR_DEPTH, black, 0.0f, 0.0f);
    x1_screen_vertex(&corners[1], GAME_BG_CLEAR_X1, GAME_BG_CLEAR_Y1, GAME_BG_CLEAR_DEPTH, black, 0.0f, 0.0f);
    zr_2d_sprite(frame, corners);
}

/* Background draw type 0 draws nothing; Game calls it directly. */
void x1_GameBgDrawType0(void) {}

/* Empty background sync hook, installed as the map draw callback by both entries. */
static void nullfunc(void) {}

/*
 * Draws the type 1 particle background: moves each particle once per logic frame, respawns
 * those that leave the visible area, and draws each as a line from its position to the next one, black with alpha
 * 0 at the start and white with alpha 0x80 at the end. Positions are those of the drawing
 * space. A frame between two logic frames draws each particle at the part of its step that
 * the picture has reached, and a respawned particle appears at its new place at once. Lines are blended by the vertex alpha with the depth test "greater or equal" at
 * depth 0, and the alpha test never passes and then writes color and alpha only.
 *
 * The original asked the hardware to smooth the edges of the lines, which the render
 * services do not offer: the lines are drawn without it.
 */
static void GameBgDrawType1Pass(void) {
    ZrFrame *frame;
    ZrState state;
    Zr2dVertex line[2];
    int i;
    int j;
    int k;
    GameBgDrawType1Parameters *param = &x1_GameBgDrawType1Param;
    const float reached = x1_StepPhase;

    switch (param->initialized) {
    case 0:
        for (i = 0; i < GAME_BG_PARTICLE_MAX; i++) {
            param->particles[i].x = 0;
            param->particles[i].y = 0;
        }
        param->initialized = 1;
        /* fallthrough */
    case 1:
        /* Advance each particle and respawn it once it leaves the window, on the frame that
         * starts a logic frame. */
        for (j = 0; x1_StepDrawTick && j < param->particle_count; j++) {
            sParticleRespawned[j] = 0;
            param->particles[j].x += param->particles[j].velocity_x;
            param->particles[j].y += param->particles[j].velocity_y;
            if ((u16)(param->particles[j].x + 0xC000) > 0x8000 || param->particles[j].y < 0x4000 ||
                param->particles[j].y > 0xC000) {
                sParticleRespawned[j] = 1;
                do {
                    param->particles[j].x = param->spawn_x;
                    param->particles[j].y = param->spawn_y;
                    param->particles[j].velocity_x = (x1_xglSRand() & 0xFF) - 128;
                    param->particles[j].velocity_y = (x1_xglSRand() & 0xFF) - 128;
                } while (param->particles[j].velocity_x == 0 && param->particles[j].velocity_y == 0);
            }
        }
        clear();
        frame = x1_screen_frame();
        if (frame == 0) {
            break;
        }
        zr_state_default(&state);
        state.blend = ZR_BLEND_NORMAL;
        state.alpha_test = ZR_ATEST_NEVER;
        state.alpha_fail = ZR_AFAIL_COLOR_ONLY;
        state.depth_test = ZR_DEPTH_GEQUAL;
        state.depth_write = 0;
        zr_2d_set_state(frame, &state);
        for (k = 0; k < param->particle_count; k++) {
            u16 shown_x = param->particles[k].x;
            u16 shown_y = param->particles[k].y;

            if (!sParticleRespawned[k]) {
                shown_x = (u16)(shown_x + x1_StepBetween(0, param->particles[k].velocity_x, reached) -
                                param->particles[k].velocity_x);
                shown_y = (u16)(shown_y + x1_StepBetween(0, param->particles[k].velocity_y, reached) -
                                param->particles[k].velocity_y);
            }
            x1_screen_vertex(&line[0], shown_x, shown_y, 0, x1_screen_rgba(0, 0, 0, 0), 0.0f, 0.0f);
            x1_screen_vertex(&line[1], (u16)(shown_x + param->particles[k].velocity_x),
                             (u16)(shown_y + param->particles[k].velocity_y), 0,
                             x1_screen_rgba(255, 255, 255, 128), 0.0f, 0.0f);
            zr_2d_lines(frame, line, 2);
        }
        break;
    }
}

/* The pass covers the screen and has no shape of its own: it is drawn over the whole width of a
 * picture wider than the original's. */
void x1_GameBgDrawType1(void) {
    x1_frame_anchor_apply(ZR_ANCHOR_FILL);
    GameBgDrawType1Pass();
    x1_frame_anchor_apply(x1_frame_anchor());
}

/* Resets the type 1 particle state and installs its draw and sync hooks. */
void x1_GameBgDrawType1Entry(void) {
    x1_GameBgDrawType1Param.particle_count = -16;
    x1_GameBgDrawType1Param.entry_clear[1] = 0;
    x1_GameBgDrawType1Param.spawn_x = -32768;
    x1_GameBgDrawType1Param.entry_clear[0] = 0;
    x1_GameLoopState.clear_callback = x1_GameBgDrawType1;
    x1_GameLoopState.map_draw_callback = nullfunc;
    x1_GameBgDrawType1Param.spawn_y = -32768;
    x1_GameBgDrawType1Param.initialized = 0;
    memset(sParticleRespawned, 0, sizeof(sParticleRespawned));
}

/* Hands the star texture to its image, as the original sent it to texture memory each frame. */
static ZrImage *star_texture_upload(const GameBgBandTexture *texture) {
    static unsigned char rgba[GAME_BG_STAR_TEXTURE_PIXELS * 4];
    ZrImage *image;
    int i;

    image = x1_picture_image(&x1_GameBgDrawType2Param, GAME_BG_STAR_TEXTURE_WIDTH, GAME_BG_STAR_TEXTURE_HEIGHT);
    if (image == 0) {
        return 0;
    }
    for (i = 0; i < GAME_BG_STAR_TEXTURE_PIXELS; i++) {
        rgba[i * 4 + 0] = texture->pixels[i] & 0xFF;
        rgba[i * 4 + 1] = (texture->pixels[i] >> 8) & 0xFF;
        rgba[i * 4 + 2] = (texture->pixels[i] >> 16) & 0xFF;
        rgba[i * 4 + 3] = (texture->pixels[i] >> 24) & 0xFF;
    }
    zr_image_update(image, rgba);
    return image;
}

/* The transform's result for one point. The routine leaves x and y as integers with 4
 * fraction bits, z as an integer and w as q in the four lanes. */
static void projected_point(GameBgProjectedPoint *point, const Vector4 *lanes) {
    memcpy(&point->x, &lanes->x, sizeof(int));
    memcpy(&point->y, &lanes->y, sizeof(int));
    memcpy(&point->z, &lanes->z, sizeof(int));
    point->q = lanes->w;
}

/*
 * Draws the band background. The first logic frame's call builds the star texture; the frame
 * that starts a logic frame scrolls it one row and moves the band phases, and every frame
 * updates the point rings and draws the bands, the phases and the scroll at the part of the
 * logic frame that the picture has reached: for each band and each of
 * six depth segments a ring of quads, textured with the stars in perspective, added to the
 * picture as Cs * As + Cd with the depth test "greater" and no depth write.
 */
static void GameBgDrawType2Pass(void) {
    float point_component;
    GameBgBandParameters *param = &x1_GameBgDrawType2Param;
    GameBgBandTexture *texture;
    ZrFrame *frame;
    ZrImage *image;
    ZrState state;
    Vector4 points[4];
    Vector4 lanes[4];
    GameBgProjectedPoint projected[4];
    Zr2dVertex strip[4];
    unsigned int *row;
    unsigned int *source_pixel;
    unsigned int *destination_pixel;
    int band_index;
    int draw_band_index;
    int depth_index;
    int point_index;
    int animation_point_index;
    int texture_row;
    int texture_pixel_index;
    int clip_index;
    int j;
    int star;
    int initial_star;
    unsigned int color;
    unsigned int clear_color;
    float phase;
    float band_angle;
    float full_turn;
    float half_turn;
    float negative_full_turn;
    float angle;
    float s_start;
    float s_end;
    float t_front;
    float t_back;
    float point_x;
    float point_y;
    float front_z;
    int clipped;
    const float reached = x1_StepPhase;
    float shown_phase[4];
    float row_shift;

    if (param->initialized == 0 && !x1_StepDrawTick) {
        clear();
        return;
    }
    switch (param->initialized) {
    case 0:
        x1_xglRenderClearColor(GAME_BG_CLEAR_COLOR);
        param->texture_packet = &sStarTexture;
        row = param->texture_packet->pixels;
        for (texture_row = 0; texture_row < GAME_BG_STAR_TEXTURE_HEIGHT; texture_row++) {
            for (j = 31; j >= 0; j--) {
                row[j] = 0;
            }
            initial_star = x1_xglSRand();
            color = x1_xglLRand();
            initial_star &= 31;
            row[initial_star] = (color & GAME_BG_STAR_COLOR_MASK) + GAME_BG_STAR_COLOR_BASE;
            row += 32;
        }
        param->initialized = 1;
        /* fallthrough */
    case 1:
        /* Wrap each band's texture phase into [-1, 1] and recompute its point ring. */
        band_index = 0;
        do {
            band_angle = param->bands[band_index].angle;
            phase = param->bands[band_index].texture_phase;
            if (x1_StepDrawTick) {
                phase += param->bands[band_index].texture_velocity;
                while (phase > 1.0f) {
                    phase -= 1.0f;
                }
                while (phase < -1.0f) {
                    phase += 1.0f;
                }
                param->bands[band_index].texture_phase = phase;
            }
            /* The phase the picture shows: before this logic frame's step by the part of it
             * not yet reached. */
            if (reached < 1.0f) {
                phase -= param->bands[band_index].texture_velocity * (1.0f - reached);
                while (phase > 1.0f) {
                    phase -= 1.0f;
                }
                while (phase < -1.0f) {
                    phase += 1.0f;
                }
            }
            shown_phase[band_index] = phase;
            animation_point_index = 0;
            if (param->point_count != 0) {
                full_turn = 6.2831855f;
                half_turn = 3.1415927f;
                negative_full_turn = -6.2831855f;
                do {
                    angle = band_angle + zgs_console_div(x1_I2F(animation_point_index) * 2.0f * half_turn,
                                                         x1_I2F(param->point_count));
                    while (angle <= negative_full_turn) {
                        angle += full_turn;
                    }
                    while (full_turn <= angle) {
                        angle -= full_turn;
                    }
                    param->bands[band_index].coordinates[animation_point_index * 2] = x1_xglCos(angle) * param->radius;
                    param->bands[band_index].coordinates[animation_point_index * 2 + 1] = x1_xglSin(angle) * param->radius;
                    animation_point_index++;
                } while (animation_point_index < param->point_count);
            }
            band_index++;
        } while (band_index < 4);
        clear();
        texture = param->texture_packet;
        source_pixel = &texture->pixels[32];
        destination_pixel = texture->pixels;
        /* Scroll the star texture up one row, then clear its last row. The scroll is a whole
         * row per logic frame: before the picture reaches the end of it, the texture is
         * sampled that part of a row lower. */
        if (x1_StepDrawTick) {
            for (texture_pixel_index = GAME_BG_STAR_TEXTURE_PIXELS - GAME_BG_STAR_TEXTURE_WIDTH - 1;
                 texture_pixel_index >= 0; texture_pixel_index--) {
                *destination_pixel++ = *source_pixel++;
            }
            clear_color = GAME_BG_CLEAR_COLOR;
            for (texture_pixel_index = 31; texture_pixel_index >= 0; texture_pixel_index--) {
                destination_pixel[texture_pixel_index] = clear_color;
            }
            star = x1_xglSRand();
            color = x1_xglLRand();
            star &= 31;
            destination_pixel[star] = (color & GAME_BG_STAR_COLOR_MASK) + GAME_BG_STAR_COLOR_BASE;
        }
        row_shift = reached < 1.0f ? (1.0f - reached) / (float)GAME_BG_STAR_TEXTURE_HEIGHT : 0.0f;

        /* The texture: the stars sampled linearly and repeated, their alpha taking part. */
        frame = x1_screen_frame();
        image = frame != 0 ? star_texture_upload(texture) : 0;
        if (image == 0) {
            return;
        }
        zr_state_default(&state);
        state.blend = ZR_BLEND_ADD;
        state.alpha_test = ZR_ATEST_NEVER;
        state.alpha_fail = ZR_AFAIL_COLOR_ONLY;
        state.depth_test = ZR_DEPTH_GREATER;
        state.depth_write = 0;
        state.texture.kind = ZR_TEXTURE_IMAGE;
        state.texture.image = image;
        state.texture_function = ZR_TFX_MODULATE;
        state.texture_alpha = 1;
        state.filter_linear = 1;
        state.clamp_u = 0;
        state.clamp_v = 0;
        zr_2d_set_state(frame, &state);

        /* One quad strip per band and depth segment, one quad per ring point. */
        for (draw_band_index = 0; draw_band_index < 4; draw_band_index++) {
            for (depth_index = 0; depth_index < 6; depth_index++) {
                t_front = param->depths[depth_index].z * 0.00025f + 0.5f + shown_phase[draw_band_index];
                t_back = param->depths[depth_index + 1].z * 0.00025f + 0.5f + shown_phase[draw_band_index];
                if (row_shift != 0.0f) {
                    t_front += row_shift;
                    t_back += row_shift;
                }
                for (point_index = 0; point_index < param->point_count; point_index++) {
                    s_start = zgs_console_div(x1_I2F(point_index) * 7.0f, x1_I2F(param->point_count));
                    s_end = zgs_console_div(x1_I2F(point_index + 1) * 7.0f, x1_I2F(param->point_count));
                    if (point_index == 0) {
                        point_x = param->bands[draw_band_index].coordinates[(param->point_count - 1) * 2];
                        points[1].x = point_x;
                    } else {
                        point_x = param->bands[draw_band_index].coordinates[(point_index - 1) * 2];
                        points[1].x = point_x;
                    }
                    point_component = points[1].x;
                    points[0].x = point_component;
                    point_x = param->bands[draw_band_index].coordinates[point_index * 2];
                    points[3].x = point_x;
                    points[2].x = point_x;
                    if (point_index == 0) {
                        points[1].y = param->bands[draw_band_index].coordinates[(param->point_count - 1) * 2 + 1];
                    } else {
                        points[1].y = param->bands[draw_band_index].coordinates[(point_index - 1) * 2 + 1];
                    }
                    points[0].y = points[1].y;
                    point_y = param->bands[draw_band_index].coordinates[point_index * 2 + 1];
                    points[3].y = point_y;
                    points[2].y = point_y;
                    front_z = -param->depths[depth_index].z;
                    points[2].z = front_z;
                    points[0].z = front_z;
                    point_component = -param->depths[depth_index + 1].z;
                    points[3].z = point_component;
                    points[1].z = point_component;
                    points[0].w = points[1].w = points[2].w = points[3].w = 1.0f;
                    x1_xglRotTransPersN(lanes, 0, points, 4, 0);
                    for (clip_index = 0; clip_index < 4; clip_index++) {
                        projected_point(&projected[clip_index], &lanes[clip_index]);
                    }
                    clipped = 0;
                    /* Skip the quad if a projected point leaves the 16-bit screen range or has negative z. */
                    for (clip_index = 0; clip_index < 4; clip_index++) {
                        if (((u32)projected[clip_index].x & 0xFFFF0000) != 0 ||
                            ((u32)projected[clip_index].y & 0xFFFF0000) != 0 || projected[clip_index].z < 0) {
                            clipped = 1;
                            break;
                        }
                    }
                    if (clipped) {
                        continue;
                    }
                    /* Front start, back start, front end, back end: two triangles. The
                     * texture positions are those of the original before their product
                     * with q. */
                    {
                        const float s[4] = {s_start, s_start, s_end, s_end};
                        const float t[4] = {t_front, t_back, t_front, t_back};
                        int vertex;

                        for (vertex = 0; vertex < 4; vertex++) {
                            x1_screen_vertex(&strip[vertex], projected[vertex].x, projected[vertex].y,
                                             (u32)projected[vertex].z,
                                             x1_screen_rgba(GAME_BG_COLOR_NEUTRAL, GAME_BG_COLOR_NEUTRAL,
                                                            GAME_BG_COLOR_NEUTRAL, GAME_BG_COLOR_NEUTRAL),
                                             s[vertex], t[vertex]);
                            strip[vertex].q = projected[vertex].q;
                        }
                        zr_2d_strip(frame, strip, 4);
                    }
                }
            }
        }
        return;
    }
}

/* The pass covers the screen and has no shape of its own: it is drawn over the whole width of a
 * picture wider than the original's. */
void x1_GameBgDrawType2(void) {
    x1_frame_anchor_apply(ZR_ANCHOR_FILL);
    GameBgDrawType2Pass();
    x1_frame_anchor_apply(x1_frame_anchor());
}

/* Sets up the band background parameters and installs its draw hook; both arguments are unused. */
void x1_GameBgDrawType2Entry(int parameter, struct StageBackground *background) {
    GameBgBandParameters *param = &x1_GameBgDrawType2Param;
    float radius;
    const float texture_velocity = 0.01f;

    (void)parameter;
    (void)background;
    param->point_count = 16;
    param->angular_step = 0.3926991f;
    radius = 100.0f;
    param->radius = radius;
    param->bands[0].angular_velocity = 0.01f;
    param->scale = 1.0f;
    param->initialized = 0;
    param->bands[0].angle = x1_xglFRand();
    param->bands[1].angular_velocity = 0.017f;
    param->bands[1].angle = x1_xglFRand();
    param->bands[2].angular_velocity = -0.011f;
    param->bands[2].angle = x1_xglFRand();
    param->bands[3].angular_velocity = -0.018f;
    param->bands[3].angle = x1_xglFRand();
    param->bands[3].texture_velocity = texture_velocity;
    param->bands[1].texture_velocity = 0.001f;
    param->bands[0].texture_velocity = 0.0f;
    param->bands[2].texture_velocity = -0.01f;
    x1_GameLoopState.clear_callback = x1_GameBgDrawType2;
    param->depths[0].z = -2000.0f;
    param->depths[1].z = -500.0f;
    param->depths[2].z = -100.0f;
    param->depths[3].z = 0.0f;
    param->depths[4].z = radius;
    param->depths[5].z = 500.0f;
    param->depths[6].z = 2000.0f;
    x1_GameLoopState.map_draw_callback = nullfunc;
}
