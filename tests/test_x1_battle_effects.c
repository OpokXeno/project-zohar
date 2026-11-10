/* The effect objects of the battle (ov01/m_ef_create_*.c) on a graphics device.
 *
 * Each of the twelve creators is run through MEfCreate with a request like the one the
 * effect scripts' MISSILE command fills: a caster and a target actor two metres apart, the
 * points of their raised origin, an offset, the target position, a model and its texture
 * set and the image pairs, taken from the effect files that the effect library loads for a
 * battle with Shion. The objects run with the real effect pool and image mapper over a dark
 * background until they end. They run where the battle runs them: the effect library's
 * draw step of each frame (main/sv_get_image_item.c) updates and draws them. Each frame is
 * read back from the game target:
 *   - the pool counts the objects of the effect while it lives and is empty after it
 *   - pixels are drawn on most frames while objects live and none after the end
 *   - the effect reports its hit (sefHitEffect)
 * Some frames of each effect are written to PICTURE_FOLDER for a look.
 *
 * Exit code 77: the packs or a graphics device are missing. */
#include "shared.h"
#include "main/act_1.h"
#include "main/m_ef_obj.h"
#include "main/nml_model_set.h"
#include "main/sc_get.h"
#include "main/sef.h"
#include "main/srs.h"
#include "main/sv_get_image_item.h"
#include "main/xgl_camera.h"
#include "main/xgl_cd.h"
#include "main/xgl_studio.h"
#include "main/xgl_thread.h"
#include "ov01/m_ef.h"
#include "ov01/m_ef_create.h"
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
#define PICTURE_FOLDER "/tmp/claude-1000/battle-effects-check"
#define BACKGROUND 0x00202020u
#define BACKGROUND_LEVEL 0x20
#define MAX_FRAMES 200

/* Functions of the linked files that no shared header declares. */
void x1_xglRenderDispOn(void);
void x1_xglRenderClearFrame(void);
void x1_xglRenderClearColor(unsigned int color);
void x1_overlay_init(void);
void x1_overlay_load(int overlay);
void x1_sefInitEffect(void);
void x1_sefInitEffectBattle(void);
void x1_sefSetupPlayer(int character_id, int setup_value_1, int setup_value_2, int setup_value_3);
int x1_sefCheckLoad(void);
void x1_nmlModelInit(void);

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

/* ---- Stand-ins for files the linked libraries name and this test never reaches ---- */
#define STAND_IN __attribute__((weak))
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

/* The effect pool counted through its entry points (linked with --wrap). */
void *__real_x1_MEfObjCreate(void);
int __real_x1_MEfObjDestroy(void *object);
static int live_objects;
void *__wrap_x1_MEfObjCreate(void) {
    void *object = __real_x1_MEfObjCreate();
    if (object)
        live_objects++;
    return object;
}
int __wrap_x1_MEfObjDestroy(void *object) {
    int result = __real_x1_MEfObjDestroy(object);
    if (result)
        live_objects--;
    return result;
}

/* Models drawn by the objects, counted through the model library's entry (linked with --wrap). */
void __real_x1_nmlModelEntry(NmlModel *model);
static int models_entered;
void __wrap_x1_nmlModelEntry(NmlModel *model) {
    models_entered++;
    __real_x1_nmlModelEntry(model);
}

/* The hits the effects report, counted through sefHitEffect (linked with --wrap): the effect
 * library takes the flag it sets within the frame. */
void __real_x1_sefHitEffect(void);
static int hits;
void __wrap_x1_sefHitEffect(void) {
    hits++;
    __real_x1_sefHitEffect();
}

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
    int lit; /* brighter than the background */
    int brightest;
    int x0, y0, x1, y1; /* the box of the lit pixels */
} PictureCount;

static PictureCount count_picture(void) {
    PictureCount c;
    int x;
    int y;

    memset(&c, 0, sizeof(c));
    c.x0 = ZR_GAME_WIDTH;
    c.y0 = ZR_GAME_HEIGHT;
    for (y = 0; y < ZR_GAME_HEIGHT; y++) {
        for (x = 0; x < ZR_GAME_WIDTH; x++) {
            const unsigned char *p = &pixels[(y * ZR_GAME_WIDTH + x) * 4];
            int high = p[0] > p[1] ? p[0] : p[1];
            high = high > p[2] ? high : p[2];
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

/* ---- What the requests carry ---- */
static Actor caster;
static Actor target;
static const MissileImage *pair_image[3][2];
static const void *model_data;
static const void *model_texture;

static const SvTypeListEntry *list_item(int list, int id) {
    return x1_svGetImageListItem(list, (list == 0 ? 0x100 : 0x200) | id);
}

/* Finds image pairs with a picture and a model with a texture set in the mapper's lists. */
static void find_request_data(void) {
    int pairs = 0;
    int list;

    for (list = 0; list < 40 && (pairs < 3 || model_data == 0); list++) {
        const SvTypeListEntry *images[64];
        const SvTypeListEntry *cluts[64];
        const void *models[16];
        const void *textures[16];
        int image_count = 0;
        int clut_count = 0;
        int model_count = 0;
        int texture_count = 0;
        int id;
        int i;
        int k;

        for (id = 1; id < 256; id++) {
            const SvTypeListEntry *item = list_item(list, id);

            if (item == 0 || item->type != id)
                continue;
            if (item->resourceKind == 4 && image_count < 64)
                images[image_count++] = item;
            else if (item->resourceKind == 3 && clut_count < 64)
                cluts[clut_count++] = item;
            else if (item->resourceKind == 6 && item->data != 0) {
                const char *data = item->data;

                if (data[0] == 'X' && data[1] == 'T') {
                    if (texture_count < 16)
                        textures[texture_count++] = item->data;
                } else if (model_count < 16) {
                    models[model_count++] = item->data;
                }
            }
        }
        for (i = 0; i < image_count && pairs < 3; i++) {
            for (k = 0; k < clut_count; k++) {
                if (x1_svGetImage(images[i], cluts[k]) != 0) {
                    pair_image[pairs][0] = (const MissileImage *)images[i];
                    pair_image[pairs][1] = (const MissileImage *)cluts[k];
                    printf("image pair %d: list %d, image '%s' %dx%d with palette '%s'\n", pairs, list,
                           images[i]->name ? images[i]->name : "", images[i]->width, images[i]->height,
                           cluts[k]->name ? cluts[k]->name : "");
                    pairs++;
                    break;
                }
            }
        }
        if (model_data == 0 && model_count > 0 && texture_count > 0) {
            model_data = models[0];
            model_texture = textures[0];
            printf("model and texture set from list %d\n", list);
        }
    }
    CHECK(pairs > 0);
    CHECK(model_data != 0);
}

static void fill_request(MissileSpawn *request, int type) {
    int i;

    memset(request, 0, sizeof(*request));
    request->command_value = type;
    request->spawn_context0 = &caster;
    request->spawn_context2 = &caster;
    request->command_flag = MEF_POINT_ACTOR_RAISED;
    request->position[0] = 0.0f;
    request->position[1] = 0.0f;
    request->position[2] = 0.3f;
    request->position[3] = 1.0f;
    request->spawn_context1 = &target;
    request->command_type = MEF_POINT_ACTOR_RAISED;
    request->spawn_parameter = 45;
    request->target[0] = target.position.x;
    request->target[1] = 0.0f;
    request->target[2] = target.position.z;
    request->target[3] = 1.0f;
    request->primary_image_data = model_data;
    request->secondary_image_data = model_texture;
    for (i = 0; i < 3; i++) {
        request->pair_images[i][0] = pair_image[i % 3][0] ? pair_image[i % 3][0] : pair_image[0][0];
        request->pair_images[i][1] = pair_image[i % 3][1] ? pair_image[i % 3][1] : pair_image[0][1];
    }
}

/* ---- A run of one effect type ---- */
static const char *const type_names[14] = {"MSP00", "BP00",  "SMP01", "EAC00", "AMP02", "MSP02", "SOLB",
                                           "ECM01", "ECM02", "GAMERA", "EAD00", "SO14", "DORA",  "KOSBW02"};
static const short objects_of_type[14] = {1, 2, 1, 1, 1, 1, 1, 1, 4, 6, 1, 1, 6, 1};

static void run_type(int type) {
    MissileSpawn request;
    PictureCount c;
    char name[64];
    int frames = 0;
    int frames_alive = 0;
    int frames_lit = 0;
    int peak_lit = 0;
    int peak_objects = 0;
    int models_before = models_entered;
    int captured = 0;
    int k;

    fill_request(&request, type);
    hits = 0;
    CHECK(live_objects == 0);
    CHECK(x1_MEfCreate(&request) == 1);
    printf("%s: %d objects created\n", type_names[type], live_objects);
    /* EAC00 and SO14 end in their constructor, as in the original. */
    CHECK(live_objects == (type == 3 || type == 11 ? 0 : objects_of_type[type]));
    while (live_objects > 0 && frames < MAX_FRAMES) {
        int alive = live_objects;

        x1_sefExecEffect();
        x1_xglSleep();
        read_frame();
        frames++;
        c = count_picture();
        if (alive > peak_objects)
            peak_objects = alive;
        if (alive > 0) {
            frames_alive++;
            if (c.lit > 0)
                frames_lit++;
        }
        if (c.lit > peak_lit)
            peak_lit = c.lit;
        /* Pictures at a quarter, a half and three quarters of the usual length, and at the
         * frame with the most lit pixels so far once it is past the first frames. */
        if ((frames == 6 || frames == 14 || frames == 24 || frames == 40) && captured < 4) {
            snprintf(name, sizeof(name), "%s_%03d.png", type_names[type], frames);
            printf("  frame %d: %d objects, %d lit pixels in (%d, %d)-(%d, %d), brightest %d\n", frames, alive, c.lit,
                   c.x0, c.y0, c.x1, c.y1, c.brightest);
            write_picture(name);
            captured++;
        }
    }
    printf("%s: %d frames, %d with objects (%d of them drawn), peak %d lit pixels, %d model entries, hit %d\n",
           type_names[type], frames, frames_alive, frames_lit, peak_lit, models_entered - models_before, hits);
    CHECK(frames < MAX_FRAMES);
    CHECK(live_objects == 0);
    if (type == 3 || type == 11) {
        CHECK(frames == 0);
        return;
    }
    CHECK(hits == objects_of_type[type]);
    CHECK(frames_lit * 10 >= frames_alive * 5);
    CHECK(peak_lit > 50);
    /* After the end nothing is drawn. */
    for (k = 0; k < 2; k++) {
        x1_sefExecEffect();
        x1_xglSleep();
    }
    read_frame();
    c = count_picture();
    printf("%s after the end: %d lit pixels\n", type_names[type], c.lit);
    CHECK(c.lit == 0);
}

/* ---- The test ---- */
static int run_ok;

void x1_ControlEntry(void *argument) {
    float eye[3] = {0.0f, 3.0f, 8.0f};
    float aim[3] = {0.0f, 1.3f, 0.0f};
    int type;

    (void)argument;
    zrt_float_mode_enter();
    x1_xglSleep();
    x1_xglRenderDispOn();
    x1_xglRenderClearFrame();
    x1_xglRenderClearColor(0x80000000u | BACKGROUND);
    x1_nmlModelInit();

    camera = x1_xglStudioGetCamera2(0);
    camera->active = 1;
    if (getenv("EFFECT_EYE"))
        sscanf(getenv("EFFECT_EYE"), "%f,%f,%f", &eye[0], &eye[1], &eye[2]);
    camera_aim(eye, aim);

    x1_sefInitEffect();
    while (x1_sefCheckLoad())
        x1_xglSleep();
    x1_sefInitEffectBattle();
    x1_sefSetupPlayer(3, 0, 0, 0); /* Shion */
    while (x1_sefCheckLoad())
        x1_xglSleep();
    {
        SvImageParameter cloud;
        CHECK(x1_svGetPrmFromName("de_cld01", &cloud) != 0 && cloud.image != 0);
        printf("de_cld01: %s, %.2f by %.2f\n", cloud.image ? "a picture" : "no picture", cloud.width, cloud.height);
    }
    find_request_data();

    caster.position.x = -2.0f;
    caster.position.w = 1.0f;
    caster.rotation.y = 1.5707964f;
    caster.scale.x = caster.scale.y = caster.scale.z = caster.scale.w = 1.0f;
    caster.inUseId = 1;
    target.position.x = 2.0f;
    target.position.w = 1.0f;
    target.rotation.y = -1.5707964f;
    target.scale.x = target.scale.y = target.scale.z = target.scale.w = 1.0f;
    target.inUseId = 2;

    x1_MEfObjInit();
    x1_MEfObjEnabled(1);
    for (type = 0; type < 14; type++) {
        if (getenv("EFFECT_TYPE") && atoi(getenv("EFFECT_TYPE")) != type)
            continue;
        run_type(type);
    }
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
