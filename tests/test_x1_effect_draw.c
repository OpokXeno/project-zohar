/* The drawing of effects on a graphics device: the engine (sef.c), the image mapper
 * (sv_get_image_item.c), the timelines and trails (sdv.c) and the screen masks
 * (fx_screen_mask.c) run as the game runs them, with the game's render thread, whose step
 * reaches the effect draw from the model library's flush (nml_model_set.c).
 *
 * Field effects of the first scenes and a battle effect of Shion's pack are played over a
 * dark background for their length. Each frame is read back from the game target:
 *   - pixels are drawn while the effect has live particles, and none after it has ended
 *   - an effect whose particles are all additive never darkens a pixel
 * Some frames are written to PICTURE_FOLDER for a look.
 *
 * The depth: a rectangle that writes the depth of a point between the camera and the effect
 * hides the particles behind it, one with the depth of a point behind the effect does not.
 *
 * The screen masks: the field loop's fade to black and back (nmlModelSetFadeOut and
 * FX_ScreenMask, as the scene change does) and the delayed fades of FX_call (Effect.call)
 * over a grey picture, measured on the read-back picture each frame.
 *
 * Exit code 77: the packs or a graphics device are missing. */
#include "shared.h"
#include "main/game_loop_state.h"
#include "main/act_1.h"
#include "main/fx_screen_mask.h"
#include "main/nml_model_set.h"
#include "main/sc_get.h"
#include "main/sef.h"
#include "main/srs.h"
#include "main/xgl_camera.h"
#include "main/xgl_cd.h"
#include "main/xgl_studio.h"
#include "main/xgl_task.h"
#include "main/xgl_thread.h"
#include "sdv.h"
#include "x1_effect.h"
#include "x1_files.h"
#include "x1_frame.h"
#include "zohar/zfs.h"
#include "zohar/zlog.h"
#include "zohar/zmem.h"
#include "zohar/zr.h"
#include "zohar/zrt.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC
#include "stb_image_write.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#undef printf

#define MAIN_PACK "/home/pc/project-zohar/out/x1/main.zpk"
#define RENDER_PACK "/home/pc/project-zohar/out/x1/render.zpk"
#define PICTURE_FOLDER "/tmp/claude-1000/effect-draw-check"
#define BACKGROUND 0x00282828u /* red, green and blue 0x28: dark, with room for the subtractive effects */
#define BACKGROUND_LEVEL 0x28
#define GREY 0x00808080u
#define MAX_FRAMES 240

/* Functions of the linked files that no shared header declares. */
void x1_xglRenderDispOn(void);
void x1_xglRenderClearFrame(void);
void x1_xglRenderClearColor(unsigned int color);
void x1_overlay_init(void);
void x1_overlay_load(int overlay);
void x1_sefInitEffect(void);
void x1_sefInitEffectBattle(void);
void x1_sefCreateEffect(SefEffectRequest *request);
void x1_sefSetupPlayer(int character_id, int setup_value_1, int setup_value_2, int setup_value_3);
void x1_sefDeleteEffectCf(SchedulerState *scheduler);
int x1_sefCheckLoad(void);
int x1_sefIsFinishEffect(int effect_no);
void *x1_sefGetLineAdr(int line_index);
void x1_scDestroyScriptAll(void);
void x1_nmlModelInit(void);
void x1_nmlModelSetFadeOut(int duration, int mode);
int x1_MMathRotTransPersClip(Vector4 *destination, const StudioCamera *camera, const Matrix4 *matrix,
                             const Vector4 *point);

static int failures;
static int checks;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        checks++;                                                                                                      \
        if (!(condition)) {                                                                                            \
            failures++;                                                                                                \
            printf("FAILED line %d: %s\n", __LINE__, #condition);                                                      \
        }                                                                                                              \
    } while (0)

/* ---- Stand-ins for the battle overlay's camera and map color, which are not ported ---- */
#define STAND_IN __attribute__((weak))

static int camera_sets;
static int camera_moves;

STAND_IN void x1_MCamSet(unsigned int kind, SdvCameraPoint *params) {
    (void)kind;
    (void)params;
    camera_sets++;
}
STAND_IN void x1_MCamMove(unsigned int kind, SdvCameraMove *request) {
    (void)kind;
    (void)request;
    camera_moves++;
}
STAND_IN Vector4 *x1_MCamGetCurrentCoord(Vector4 *coord, int kind) {
    (void)kind;
    return coord;
}
STAND_IN void x1_MCamStopMove(unsigned int kind) {
    (void)kind;
}
STAND_IN int x1_MCamIsMoving(unsigned int kind) {
    (void)kind;
    return 0;
}
STAND_IN void x1_MCamShake(unsigned int value0, unsigned int value1, unsigned int value2, unsigned int value3,
                           unsigned int value4) {
    (void)value0;
    (void)value1;
    (void)value2;
    (void)value3;
    (void)value4;
}
static Vector4 map_multiplier = {1.0f, 1.0f, 1.0f, 1.0f};
/* The multiplier is held as the four floats of its union. */
STAND_IN union MapMultiplier *x1_mapMulGet(void) {
    return (union MapMultiplier *)&map_multiplier;
}
STAND_IN void x1_mapMulSet(const union MapMultiplier *value) {
    map_multiplier = *(const Vector4 *)value;
}

/* Data and functions of files that the linked files name and this test never reaches. */
STAND_IN unsigned char x1_EvtItemTbl[0x10000] __attribute__((aligned(16)));
STAND_IN unsigned char x1_ItemBoxTbl[0x10000] __attribute__((aligned(16)));
STAND_IN unsigned char x1_PauseMenuFieldObjectLabel[0x10000] __attribute__((aligned(16)));
STAND_IN unsigned char x1_collflg[0x10000] __attribute__((aligned(16)));
STAND_IN unsigned char x1_dispflg[0x10000] __attribute__((aligned(16)));
STAND_IN unsigned char x1_lineflg[0x10000] __attribute__((aligned(16)));
STAND_IN unsigned char x1_printflg[0x10000] __attribute__((aligned(16)));
#define NOT_REACHED(name)                                                                                              \
    STAND_IN void name(void) {                                                                                         \
        printf("FAILED: the stand-in of %s was called\n", #name);                                                      \
        failures++;                                                                                                    \
    }
NOT_REACHED(x1_BootDisplay)
NOT_REACHED(x1_drawBox2)
NOT_REACHED(x1_drawRect2)
NOT_REACHED(x1_HexToStr)
NOT_REACHED(x1_initCursor)
NOT_REACHED(x1_initLight2)
NOT_REACHED(x1_initLight3)
NOT_REACHED(x1_Logo)
NOT_REACHED(x1_LogoFirst)
NOT_REACHED(x1_Title)
NOT_REACHED(x1_updateLight)
NOT_REACHED(x1_updateWind)

/* ---- The device and the pictures ---- */
static ZrContext *context;
static unsigned char pixels[ZR_GAME_WIDTH * ZR_GAME_HEIGHT * 4];

static void read_frame(void) {
    CHECK(zr_target_read(context, 0, 0, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, pixels) == 0);
}

static void write_picture(const char *name) {
    static unsigned char rgb[ZR_GAME_WIDTH * ZR_GAME_HEIGHT * 3];
    char path[256];
    int i;

    for (i = 0; i < ZR_GAME_WIDTH * ZR_GAME_HEIGHT; i++) {
        rgb[i * 3 + 0] = pixels[i * 4 + 0];
        rgb[i * 3 + 1] = pixels[i * 4 + 1];
        rgb[i * 3 + 2] = pixels[i * 4 + 2];
    }
    mkdir("/tmp/claude-1000", 0755);
    mkdir(PICTURE_FOLDER, 0755);
    snprintf(path, sizeof(path), "%s/%s", PICTURE_FOLDER, name);
    if (stbi_write_png(path, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, 3, rgb, ZR_GAME_WIDTH * 3))
        printf("  wrote %s\n", path);
}

typedef struct PictureCount {
    int lit;      /* brighter than the background */
    int darkened; /* darker than the background */
    int brightest;
    int x0, y0, x1, y1; /* the box of the lit pixels */
} PictureCount;

static PictureCount count_picture(int x0, int y0, int x1, int y1) {
    PictureCount c;
    int x;
    int y;

    memset(&c, 0, sizeof(c));
    c.x0 = ZR_GAME_WIDTH;
    c.y0 = ZR_GAME_HEIGHT;
    for (y = y0; y < y1; y++) {
        for (x = x0; x < x1; x++) {
            const unsigned char *p = &pixels[(y * ZR_GAME_WIDTH + x) * 4];
            int high = p[0] > p[1] ? p[0] : p[1];
            int low = p[0] < p[1] ? p[0] : p[1];

            high = high > p[2] ? high : p[2];
            low = low < p[2] ? low : p[2];
            if (high > BACKGROUND_LEVEL + 2) {
                c.lit++;
                if (x < c.x0)
                    c.x0 = x;
                if (y < c.y0)
                    c.y0 = y;
                if (x >= c.x1)
                    c.x1 = x + 1;
                if (y >= c.y1)
                    c.y1 = y + 1;
            }
            if (low < BACKGROUND_LEVEL - 2)
                c.darkened++;
            if (high > c.brightest)
                c.brightest = high;
        }
    }
    return c;
}

/* ---- The camera ---- */
static StudioCamera *camera;

static void project(const float point[3], float clip[4]) {
    int column;

    for (column = 0; column < 4; column++)
        clip[column] = point[0] * camera->viewMatrix[0][column] + point[1] * camera->viewMatrix[1][column] +
                       point[2] * camera->viewMatrix[2][column] + camera->viewMatrix[3][column];
}

/* Puts the camera at eye and turns it to the target. */
static void camera_aim(const float eye[3], const float target[3]) {
    float best = 1e30f;
    float best_yaw = 0.0f;
    float best_pitch = 0.0f;
    int step;
    int tilt;

    camera->position.vector.x = eye[0];
    camera->position.vector.y = eye[1];
    camera->position.vector.z = eye[2];
    camera->position.vector.w = 1.0f;
    for (step = 0; step < 360; step++) {
        for (tilt = -20; tilt <= 20; tilt++) {
            float clip[4];
            float off;

            camera->rotation.vector.x = (float)tilt * 0.02f;
            camera->rotation.vector.y = (float)step * 3.14159265f / 180.0f;
            camera->rotation.vector.z = 0.0f;
            x1_xglCameraMove(camera);
            project(target, clip);
            if (clip[3] <= 0.0f)
                continue;
            off = fabsf(clip[0] / clip[3]) + fabsf(clip[1] / clip[3]);
            if (off < best) {
                best = off;
                best_yaw = camera->rotation.vector.y;
                best_pitch = camera->rotation.vector.x;
            }
        }
    }
    camera->rotation.vector.x = best_pitch;
    camera->rotation.vector.y = best_yaw;
    x1_xglCameraMove(camera);
}

/* The depth the drawing code gives a point: z of the projection, larger is nearer. */
static unsigned int point_depth(const float point[3]) {
    Vector4 in = {point[0], point[1], point[2], 1.0f};
    Vector4 out;
    int words[4];

    x1_MMathRotTransPersClip(&out, camera, &camera->viewMatrix, &in);
    memcpy(words, &out, sizeof(words));
    return (unsigned int)words[2];
}

/* ---- The particles ---- */
typedef struct Particles {
    int live;
    int blends; /* bit per blend value of the live particles */
    float low[3], high[3];
} Particles;

static void add_particle(Particles *p, const SefParticle *particle) {
    const float *v = &particle->position.x;
    int k;

    p->live++;
    p->blends |= 1 << (particle->blend & 7);
    for (k = 0; k < 3; k++) {
        if (v[k] < p->low[k])
            p->low[k] = v[k];
        if (v[k] > p->high[k])
            p->high[k] = v[k];
    }
}

/* The live particles of the lines of the live schedulers. */
static Particles live_particles(void) {
    SchedulerState *schedulers = x1_sefGetScheduler();
    Particles p;
    int s, e, l, h, k;

    memset(&p, 0, sizeof(p));
    for (k = 0; k < 3; k++) {
        p.low[k] = 1e30f;
        p.high[k] = -1e30f;
    }
    for (s = 0; s < SEF_SCHEDULER_COUNT; s++) {
        if (schedulers[s].inUse == 0)
            continue;
        for (e = 0; e < SEF_EFFECT_COUNT; e++) {
            const EffectData *effect = &schedulers[s].effects[e];

            if (effect->owner == SEF_SLOT_EMPTY)
                continue;
            for (l = 0; l < SEF_EFFECT_LINE_COUNT; l++) {
                const SefLineData *line;

                if (effect->lineHandles[l] < 0)
                    continue;
                line = x1_sefGetLineAdr(effect->lineHandles[l]);
                for (h = 0; h < SEF_LINE_PARTICLE_COUNT; h++)
                    if (line->particles[h] >= 0)
                        add_particle(&p, x1_sevGetPtAllocator2(line->particles[h]));
            }
        }
    }
    return p;
}

/* ---- A run of an effect ---- */
typedef struct Run {
    const char *name;
    int frames;
    int frames_alive;    /* frames with live particles */
    int frames_lit;      /* of those, frames with drawn pixels (brighter or darker than the background) */
    int frames_dark_lit; /* frames without live particles but with drawn pixels */
    int peak_particles;
    int peak_lit;
    int darkened_additive;      /* pixels darkened on frames when every live particle was additive */
    int brightened_subtractive; /* pixels brightened on frames when every live particle was subtractive */
    int all_blends;
    int timelines; /* 1 sound, 2 camera, 4 special, 8 trail: the timelines its schedulers have */
} Run;

static int scheduler_timelines(void) {
    SchedulerState *schedulers = x1_sefGetScheduler();
    int found = 0;
    int s;

    for (s = 0; s < SEF_SCHEDULER_COUNT; s++) {
        const void *camera_script;

        if (schedulers[s].inUse == 0)
            continue;
        memcpy(&camera_script, schedulers[s].cameraChoice.bytes, sizeof(camera_script));
        if (schedulers[s].sound.events)
            found |= 1;
        if (camera_script)
            found |= 2;
        if (schedulers[s].special.events)
            found |= 4;
        if (schedulers[s].alter.events)
            found |= 8;
    }
    return found;
}

static void frame_step(Run *run, const int *capture_frames, int capture_count) {
    Particles p;
    PictureCount c;
    int i;

    x1_sefExecEffect();
    x1_xglSleep();
    read_frame();
    run->frames++;
    run->timelines |= scheduler_timelines();
    p = live_particles();
    c = count_picture(0, 0, ZR_GAME_WIDTH, ZR_GAME_HEIGHT);
    /* The test's actors have no model: particles that start at their joints are put at the
     * fallback place 20 units above them (sefGetNullPosition), outside the picture. A frame
     * whose particles are all there is counted as one without particles in view. */
    if (p.live > 0 && p.low[1] > 19.0f) {
        if (c.lit + c.darkened > 0)
            run->frames_dark_lit++;
    } else if (p.live > 0) {
        run->frames_alive++;
        if (c.lit + c.darkened > 0)
            run->frames_lit++;
        if (p.blends == 1 << 1)
            run->darkened_additive += c.darkened;
        if (p.blends == 1 << 2)
            run->brightened_subtractive += c.lit;
    } else if (c.lit + c.darkened > 0) {
        run->frames_dark_lit++;
    }
    run->all_blends |= p.blends;
    if (p.live > run->peak_particles)
        run->peak_particles = p.live;
    if (c.lit + c.darkened > run->peak_lit)
        run->peak_lit = c.lit + c.darkened;
    for (i = 0; i < capture_count; i++) {
        if (capture_frames[i] == run->frames) {
            char name[96];

            snprintf(name, sizeof(name), "%s_%03d.png", run->name, run->frames);
            printf("  frame %d: %d particles, %d lit pixels in (%d, %d)-(%d, %d), brightest %d, %d darkened",
                   run->frames, p.live, c.lit, c.x0, c.y0, c.x1, c.y1, c.brightest, c.darkened);
            if (p.live)
                printf(", particles in (%.1f %.1f %.1f)-(%.1f %.1f %.1f)", p.low[0], p.low[1], p.low[2], p.high[0],
                       p.high[1], p.high[2]);
            printf("\n");
            write_picture(name);
        }
    }
}

static void run_report(const Run *run) {
    printf("%s: %d frames, %d with particles (%d of them drawn), %d drawn without particles, peak %d particles "
           "and %d drawn pixels, blends 0x%x, %d pixels darkened by additive particles, %d brightened by subtractive "
           "ones, timelines 0x%x\n",
           run->name, run->frames, run->frames_alive, run->frames_lit, run->frames_dark_lit, run->peak_particles,
           run->peak_lit, run->all_blends, run->darkened_additive, run->brightened_subtractive, run->timelines);
    CHECK(run->frames_alive > 0);
    /* Particles can be outside the picture or still transparent on a few frames. */
    CHECK(run->frames_lit * 10 >= run->frames_alive * 7);
    CHECK(run->peak_lit > 50);
    CHECK(run->frames_dark_lit == 0);
    CHECK(run->darkened_additive == 0);
    CHECK(run->brightened_subtractive == 0);
}

static const int field_captures[] = {5, 15, 30, 60, 100};

/* Plays a field effect at the origin until it ends, or deletes it after MAX_FRAMES. */
static void run_field_effect(const char *name) {
    Run run;
    int n = x1_srsEffectNameToID((char *)name);
    Vector4 position = {0.0f, 0.0f, 0.0f, 1.0f};
    SchedulerState *scheduler;
    PictureCount c;
    int k;

    memset(&run, 0, sizeof(run));
    run.name = name;
    CHECK(n > 0);
    if (n <= 0)
        return;
    x1_sefLoadEffectCf(0, n);
    while (x1_sefCheckLoad())
        x1_xglSleep();
    scheduler = x1_sefCreateEffectCf(n, &position, 0);
    CHECK(scheduler != 0);
    if (!scheduler)
        return;
    while (run.frames < MAX_FRAMES && scheduler->inUse != 0)
        frame_step(&run, field_captures, (int)(sizeof(field_captures) / sizeof(field_captures[0])));
    if (scheduler->inUse != 0) {
        printf("%s: still running after %d frames, deleted\n", name, run.frames);
        x1_sefDeleteEffectCf(scheduler);
    }
    /* After the end nothing is drawn. */
    for (k = 0; k < 3; k++) {
        x1_sefExecEffect();
        x1_xglSleep();
    }
    read_frame();
    c = count_picture(0, 0, ZR_GAME_WIDTH, ZR_GAME_HEIGHT);
    printf("%s after the end: %d particles, %d lit pixels\n", name, live_particles().live, c.lit);
    CHECK(live_particles().live == 0);
    CHECK(c.lit == 0 && c.darkened == 0);
    run_report(&run);
}

/* ---- The depth of the particles ---- */
static void draw_occluder(unsigned int depth) {
    ZrFrame *frame = x1_frame_current();
    ZrState state;
    Zr2dVertex corners[2];

    zr_state_default(&state);
    state.depth_test = ZR_DEPTH_ALWAYS;
    state.depth_write = 1;
    zr_2d_set_state(frame, &state);
    memset(corners, 0, sizeof(corners));
    corners[0].x = 0;
    corners[0].y = 0;
    corners[1].x = (ZR_GAME_WIDTH / 2) << 4;
    corners[1].y = ZR_GAME_HEIGHT << 4;
    corners[0].z = corners[1].z = depth;
    corners[0].rgba = corners[1].rgba = 0x80000000u | BACKGROUND; /* the background color */
    corners[0].q = corners[1].q = 1.0f;
    corners[0].fog = corners[1].fog = 255;
    zr_2d_sprite(frame, corners);
}

/* An effect that keeps many particles in the middle: the left half is covered with depth
 * nearer than the effect on one frame and farther on the next. */
static void check_depth(const char *name, const float eye[3], const float target[3]) {
    int n = x1_srsEffectNameToID((char *)name);
    Vector4 position = {0.0f, 0.0f, 0.0f, 1.0f};
    SchedulerState *scheduler;
    float near_point[3];
    float far_point[3];
    unsigned int near_depth;
    unsigned int far_depth;
    PictureCount free_left, free_right, near_left, near_right, far_left;
    int k;

    for (k = 0; k < 3; k++) {
        near_point[k] = eye[k] + (target[k] - eye[k]) * 0.3f;
        far_point[k] = eye[k] + (target[k] - eye[k]) * 3.0f;
    }
    near_depth = point_depth(near_point);
    far_depth = point_depth(far_point);
    printf("depth: near point %u, effect %u, far point %u\n", near_depth, point_depth(target), far_depth);
    CHECK(near_depth > point_depth(target) && point_depth(target) > far_depth);

    x1_sefLoadEffectCf(0, n);
    while (x1_sefCheckLoad())
        x1_xglSleep();
    scheduler = x1_sefCreateEffectCf(n, &position, 0);
    CHECK(scheduler != 0);
    if (!scheduler)
        return;
    for (k = 0; k < 30 && scheduler->inUse; k++) {
        x1_sefExecEffect();
        x1_xglSleep();
    }
    read_frame();
    free_left = count_picture(0, 0, ZR_GAME_WIDTH / 2, ZR_GAME_HEIGHT);
    free_right = count_picture(ZR_GAME_WIDTH / 2, 0, ZR_GAME_WIDTH, ZR_GAME_HEIGHT);
    write_picture("depth_free.png");

    /* Nearer: the left half hides the particles. The effect is held on this frame. */
    draw_occluder(near_depth);
    x1_xglSleep();
    read_frame();
    near_left = count_picture(0, 0, ZR_GAME_WIDTH / 2, ZR_GAME_HEIGHT);
    near_right = count_picture(ZR_GAME_WIDTH / 2, 0, ZR_GAME_WIDTH, ZR_GAME_HEIGHT);
    write_picture("depth_near.png");

    /* Farther: the particles are drawn over it. */
    draw_occluder(far_depth);
    x1_xglSleep();
    read_frame();
    far_left = count_picture(0, 0, ZR_GAME_WIDTH / 2, ZR_GAME_HEIGHT);
    write_picture("depth_far.png");

    printf("depth: drawn pixels left/right without cover %d/%d, behind a near cover %d/%d, over a far cover %d\n",
           (free_left.lit + free_left.darkened), (free_right.lit + free_right.darkened),
           (near_left.lit + near_left.darkened), (near_right.lit + near_right.darkened),
           (far_left.lit + far_left.darkened));
    CHECK((free_left.lit + free_left.darkened) > 50 && (free_right.lit + free_right.darkened) > 50);
    CHECK((near_left.lit + near_left.darkened) == 0);
    CHECK((near_right.lit + near_right.darkened) * 10 >= (free_right.lit + free_right.darkened) * 9 &&
          (near_right.lit + near_right.darkened) * 9 <= (free_right.lit + free_right.darkened) * 10);
    CHECK((far_left.lit + far_left.darkened) * 10 >= (free_left.lit + free_left.darkened) * 9 &&
          (far_left.lit + far_left.darkened) * 9 <= (free_left.lit + free_left.darkened) * 10);
    x1_sefDeleteEffectCf(scheduler);
    for (k = 0; k < 3; k++) {
        x1_sefExecEffect();
        x1_xglSleep();
    }
}

/* ---- A battle effect ---- */
static Actor caster;
static Actor target;

static int chunk_effect_number(const char *chunk_name) {
    char name[48];
    char *dot;

    snprintf(name, sizeof(name), "%s", chunk_name);
    dot = strrchr(name, '.');
    if (dot)
        *dot = 0;
    return x1_srsEffectNameToID(name);
}

static const int battle_captures[] = {5, 15, 25, 40, 60, 90};

static void run_battle(void) {
    const X1EffectChunk *c;
    void *shion;
    int played = 0;

    x1_sefInitEffectBattle();
    int character = getenv("EFFECT_CHARACTER") ? atoi(getenv("EFFECT_CHARACTER")) : 3; /* Shion */

    x1_sefSetupPlayer(character, 0, 0, 0);
    while (x1_sefCheckLoad())
        x1_xglSleep();
    shion = x1__srsMemRes.weaponData[0][0];
    CHECK(shion != 0);
    if (!shion)
        return;
    caster.position.x = -1.5f;
    caster.position.w = 1.0f;
    caster.scale.x = caster.scale.y = caster.scale.z = caster.scale.w = 1.0f;
    caster.rotation.y = 1.5707964f;
    caster.inUseId = 1;
    target.position.x = 1.5f;
    target.position.w = 1.0f;
    target.rotation.y = -1.5707964f;
    target.scale.x = target.scale.y = target.scale.z = target.scale.w = 1.0f;
    target.inUseId = 2;

    for (c = x1_effect_chunk_first(shion, 0); c != 0 && played < (getenv("EFFECT_ALL") ? 1000 : 2);
         c = x1_effect_chunk_next(shion, 0, c)) {
        SefEffectRequest request;
        Run run;
        PictureCount count;
        char name[64];
        int n;
        int k;

        if (c->kind != X1_EFFECT_CHUNK_SCRIPT && c->kind != X1_EFFECT_CHUNK_EMBEDDED)
            continue;
        n = chunk_effect_number(c->name);
        if (n <= 0)
            continue;
        memset(&request, 0, sizeof(request));
        request.source = &caster;
        request.target = &target;
        request.size = 1;
        request.size_copy = 1;
        request.character_id = (short)character;
        request.character_id_copy = 34;
        request.effect_no = (short)n;
        memset(&run, 0, sizeof(run));
        snprintf(name, sizeof(name), "battle_%d", n);
        run.name = name;
        x1_sefCreateEffect(&request);
        for (;;) {
            int alive = 0;
            for (k = 0; k < SCRIPT_COUNT; k++)
                if (x1__scriptWork[k].dataTable != 0)
                    alive++;
            if (run.frames > 0 && !alive && x1_sefIsFinishEffect(n))
                break;
            if (run.frames >= MAX_FRAMES)
                break;
            frame_step(&run, battle_captures, (int)(sizeof(battle_captures) / sizeof(battle_captures[0])));
        }
        if (run.frames >= MAX_FRAMES) {
            x1_sefKillEffect(n);
            x1_scDestroyScriptAll();
        }
        for (k = 0; k < 3; k++) {
            x1_sefExecEffect();
            x1_xglSleep();
        }
        read_frame();
        count = count_picture(0, 0, ZR_GAME_WIDTH, ZR_GAME_HEIGHT);
        printf("%s (%s) after the end: %d particles, %d lit pixels\n", name, c->name, live_particles().live, count.lit);
        if (run.peak_particles == 0) {
            printf("%s makes no particles, the next script is tried\n", name);
            continue;
        }
        if (run.frames_lit == 0) {
            /* The test's actors have no model: the points of their joints fall back to a
             * place high above them (sefGetNullPosition), outside the picture. */
            printf("%s: its particles stay outside the picture, the next script is tried\n", name);
            continue;
        }
        CHECK(live_particles().live == 0);
        CHECK(count.lit == 0 && count.darkened == 0);
        run_report(&run);
        played++;
    }
    CHECK(played > 0);
    printf("battle camera: %d points set, %d moves\n", camera_sets, camera_moves);
    x1_sefDestroyEffect();
}

/* ---- Trails ---- */

/* A trail between an actor that turns on a circle and one at its centre, as a weapon's
 * swing draws it: untextured and additive, then with a picture of the field pack. */
static void run_trail(const char *name, const SvTypeListEntry *image, const SvTypeListEntry *palette) {
    SdvAlterParameters parameters;
    Actor *hand = &caster;
    Actor *centre = &target;
    PictureCount c;
    int id;
    int frame;
    int peak = 0;
    int drawn_frames = 0;

    memset(&parameters, 0, sizeof(parameters));
    memset(hand, 0, sizeof(*hand));
    memset(centre, 0, sizeof(*centre));
    centre->position.y = 1.2f;
    centre->position.w = 1.0f;
    parameters.request.source = hand;
    parameters.request.target = centre;
    parameters.selector[0] = 256; /* the source actor's position */
    parameters.selector[1] = 512; /* the target actor's position */
    parameters.life = 40;
    parameters.max_samples = 24;
    parameters.shrink = 2;
    parameters.blend = 1; /* additive */
    parameters.rgba[0] = 120;
    parameters.rgba[1] = 80;
    parameters.rgba[2] = 30;
    parameters.rgba[3] = 128;
    parameters.length = 1.0f;
    parameters.category = SRS_RES_BATTLE_IMAGE;
    if (image) {
        parameters.images[0].image = image;
        parameters.images[0].palette = palette;
        parameters.image_count = 1;
        parameters.image_frames = 4;
        parameters.mode = 2;
    }
    id = x1_sdvCreateAlter(&parameters);
    CHECK(id >= 0);
    for (frame = 1; frame <= 70; frame++) {
        float angle = (float)frame * 0.12f;

        hand->position.x = centre->position.x + 1.6f * sinf(angle);
        hand->position.y = centre->position.y + 1.6f * cosf(angle);
        hand->position.w = 1.0f;
        x1_sefExecEffect(); /* steps the trails */
        x1_xglSleep();
        read_frame();
        c = count_picture(0, 0, ZR_GAME_WIDTH, ZR_GAME_HEIGHT);
        if (c.lit > peak)
            peak = c.lit;
        if (c.lit > 0)
            drawn_frames++;
        CHECK(c.darkened == 0);
        if (frame == 10 || frame == 30 || frame == 45) {
            char picture[64];

            printf("  %s frame %d: %d lit pixels in (%d, %d)-(%d, %d), brightest %d\n", name, frame, c.lit, c.x0, c.y0,
                   c.x1, c.y1, c.brightest);
            snprintf(picture, sizeof(picture), "%s_%03d.png", name, frame);
            write_picture(picture);
        }
    }
    printf("%s: %d of 70 frames drawn, peak %d lit pixels, %d at the end\n", name, drawn_frames, peak, c.lit);
    /* The trail grows for its life, shrinks by two samples a frame and is gone after it. */
    CHECK(drawn_frames >= 40 && drawn_frames <= 56);
    CHECK(peak > 2000);
    CHECK(c.lit == 0);
}

static void check_trails(void) {
    const SvTypeListEntry *image = 0;
    const SvTypeListEntry *palette = 0;
    int id;
    int other;

    x1_sdvInitAlters();
    run_trail("trail_plain", 0, 0);
    /* A picture of the common field pack: its first image that has a palette. */
    for (id = 0; id < 256 && !palette; id++) {
        const SvTypeListEntry *item = x1_svGetImageListItem(SRS_RES_CF_IMAGE, 0x800 | (unsigned int)id);

        if (!item || item->resourceKind != 4)
            continue;
        for (other = 0; other < 256; other++) {
            const SvTypeListEntry *clut = x1_svGetImageListItem(SRS_RES_CF_IMAGE, 0x800 | (unsigned int)other);

            if (clut && clut->resourceKind == 3 && x1_svGetImage(item, clut)) {
                image = item;
                palette = clut;
                printf("trail picture: %s through %s\n", item->name, clut->name);
                break;
            }
        }
    }
    CHECK(palette != 0);
    if (palette)
        run_trail("trail_textured", image, palette);
}

/* ---- The screen masks ---- */
static unsigned char task_pool[sizeof(XglTaskScheduler) + 16 * 0x80] __attribute__((aligned(16)));

static int middle_level(void) {
    const unsigned char *p = &pixels[((ZR_GAME_HEIGHT / 2) * ZR_GAME_WIDTH + ZR_GAME_WIDTH / 2) * 4];
    return (p[0] + p[1] + p[2]) / 3;
}

static int tasks_active(void) {
    int n = 0;
    XglTaskPrefix *task;

    for (task = x1_GameLoopState.scheduler->active_head; task != 0; task = task->next)
        n++;
    return n;
}

/* One frame of the field loop's tasks and the render step. Returns the grey level in the middle. */
static int mask_frame(void) {
    x1_xglTaskExecute(x1_GameLoopState.scheduler);
    x1_xglSleep();
    read_frame();
    return middle_level();
}

static void check_screen_masks(void) {
    int levels[80];
    int k;
    int monotonic;
    int arguments[4];

    x1_xglTaskInitial(task_pool, 16, 0);
    x1_GameLoopState.scheduler = (XglTaskScheduler *)task_pool;
    x1_xglRenderClearColor(0x80000000u | GREY);
    for (k = 0; k < 3; k++)
        levels[0] = mask_frame();
    printf("screen mask: grey level %d before the fade\n", levels[0]);
    CHECK(abs(levels[0] - 0x80) <= 2);

    /* The scene change: a fade to black over 30 frames with a screen mask of the same length. */
    memset(x1_GameLoopState.fade_out.color, 0, sizeof(x1_GameLoopState.fade_out.color));
    x1_nmlModelSetFadeOut(30, 0);
    x1_FX_ScreenMask(0, 0, 30, 2);
    CHECK(tasks_active() == 1);
    monotonic = 1;
    for (k = 0; k < 34; k++) {
        levels[k] = mask_frame();
        if (k > 0 && levels[k] > levels[k - 1] + 1 && k < 31)
            monotonic = 0;
        if (k == 15) {
            write_picture("mask_fade_out_15.png");
        }
    }
    printf("screen mask out: levels");
    for (k = 0; k < 34; k++)
        printf(" %d", levels[k]);
    printf(", %d tasks left\n", tasks_active());
    CHECK(monotonic);
    CHECK(levels[2] > 0x60);
    CHECK(levels[15] < levels[2] && levels[15] > levels[29]);
    CHECK(levels[29] <= 6);
    CHECK(tasks_active() == 0);

    /* Back: the fade in from black. */
    x1_nmlModelSetFadeIn(30, 0);
    x1_FX_ScreenMask(0, 0, 30, 3);
    for (k = 0; k < 34; k++)
        levels[k] = mask_frame();
    printf("screen mask in: levels");
    for (k = 0; k < 34; k++)
        printf(" %d", levels[k]);
    printf(", %d tasks left\n", tasks_active());
    CHECK(levels[1] <= 10);
    CHECK(levels[15] > levels[1] && levels[15] < levels[30]);
    CHECK(abs(levels[33] - 0x80) <= 2);
    CHECK(tasks_active() == 0);

    /* Effect.call: a fade to black of 20 frames after a wait of 10, then back. */
    arguments[0] = 0x000000; /* black */
    arguments[1] = 20;
    arguments[2] = 0; /* out */
    arguments[3] = 0;
    x1_FX_call(10, 0, arguments, 4);
    CHECK(tasks_active() == 1);
    for (k = 0; k < 40; k++) {
        levels[k] = mask_frame();
        if (k == 9 || k == 12)
            printf("  FX_call frame %d: %d tasks\n", k, tasks_active());
    }
    printf("FX_call out: levels");
    for (k = 0; k < 40; k++)
        printf(" %d", levels[k]);
    printf(", %d tasks left\n", tasks_active());
    CHECK(abs(levels[5] - 0x80) <= 2);
    CHECK(levels[20] < 0x70 && levels[20] > 8);
    CHECK(levels[32] <= 6);
    CHECK(tasks_active() == 0);
    arguments[2] = 1; /* in */
    x1_FX_call(0, 0, arguments, 4);
    for (k = 0; k < 30; k++)
        levels[k] = mask_frame();
    printf("FX_call in: levels");
    for (k = 0; k < 30; k++)
        printf(" %d", levels[k]);
    printf(", %d tasks left\n", tasks_active());
    CHECK(levels[1] <= 12);
    CHECK(abs(levels[28] - 0x80) <= 2);
    CHECK(tasks_active() == 0);
    x1_xglRenderClearColor(0x80000000u | BACKGROUND);
}

/* ---- The test ---- */
static int run_ok;

void x1_ControlEntry(void *argument) {
    float eye[3] = {0.0f, 2.5f, 9.0f};
    float aim[3] = {0.0f, 1.5f, 0.0f};
    static const char *const field_names[] = {"eve003", "eve116", "eve119", "eve172"};
    int i;

    (void)argument;
    zrt_float_mode_enter();
    x1_xglSleep(); /* the render and studio threads initialise on their first turn */
    x1_xglRenderDispOn();
    x1_xglRenderClearFrame();
    x1_xglRenderClearColor(0x80000000u | BACKGROUND);
    x1_nmlModelInit();

    camera = x1_xglStudioSelectGetActiveCamera(0);
    CHECK(camera != 0);
    if (!camera) {
        zrt_coop_request_exit(0);
        return;
    }
    if (getenv("EFFECT_EYE"))
        sscanf(getenv("EFFECT_EYE"), "%f,%f,%f", &eye[0], &eye[1], &eye[2]);
    if (getenv("EFFECT_AIM"))
        sscanf(getenv("EFFECT_AIM"), "%f,%f,%f", &aim[0], &aim[1], &aim[2]);
    camera_aim(eye, aim);
    printf("camera at (%.1f, %.1f, %.1f) aimed at (%.1f, %.1f, %.1f)\n", eye[0], eye[1], eye[2], aim[0], aim[1],
           aim[2]);

    x1_sefInitEffect();
    while (x1_sefCheckLoad())
        x1_xglSleep();
    x1_sefInitEffectCf();
    for (i = 0; i < 2; i++)
        x1_xglSleep();
    read_frame();
    {
        PictureCount c = count_picture(0, 0, ZR_GAME_WIDTH, ZR_GAME_HEIGHT);
        printf("empty frame: %d lit, %d darkened\n", c.lit, c.darkened);
        CHECK(c.lit == 0 && c.darkened == 0);
    }

    for (i = 0; i < (int)(sizeof(field_names) / sizeof(field_names[0])); i++)
        run_field_effect(field_names[i]);
    check_depth(getenv("EFFECT_DEPTH") ? getenv("EFFECT_DEPTH") : "eve119", eye, aim);

    check_trails();
    check_screen_masks();

    run_battle();
    CHECK(zr_gpu_error_count(zr_context_gpu(context)) == 0);
    run_ok = 1;
    zrt_coop_request_exit(0);
}

static int file_exists(const char *path) {
    FILE *probe = fopen(path, "rb");

    if (probe)
        fclose(probe);
    return probe != 0;
}

int main(void) {
    ZrContextDesc desc;
    ZGameRunArgs args;
    ZfsSystem *files;

    zrt_float_mode_enter();
    zlog_add_console_sink();
    if (!file_exists(MAIN_PACK) || !file_exists(RENDER_PACK)) {
        printf("skipped: %s or %s does not exist\n", MAIN_PACK, RENDER_PACK);
        return 77;
    }
    memset(&desc, 0, sizeof(desc));
    context = zr_context_create(&desc);
    if (!context) {
        printf("no graphics device, skipped\n");
        return 77;
    }
    if (zmem_reserve(ZMEM_DEFAULT_RANGE) != 0) {
        printf("cannot reserve the game memory\n");
        return 1;
    }
    files = zfs_create(2);
    if (!files || zfs_mount_pack(files, MAIN_PACK, 0, 0) != 0 || zfs_mount_pack(files, RENDER_PACK, 0, 0) != 0) {
        printf("cannot mount the packs\n");
        return 1;
    }
    memset(&args, 0, sizeof(args));
    args.render = context;
    args.files = files;
    x1_frame_session_set(&args);
    x1_files_set_system(files);
    zrt_clock_set_mode(ZRT_CLOCK_STEP);

    x1_overlay_init();
    x1_overlay_load(1);
    x1_xglCdInitial();
    x1_xglThreadInitial();
    x1_xglThreadRotate();

    printf("%d checks, %d failures\n", checks, failures);
    if (!run_ok)
        return 1;
    return failures ? 1 : 0;
}
