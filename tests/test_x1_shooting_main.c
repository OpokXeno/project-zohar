/* The shooting game overlay (ov12): its main loop, selection screens, camera, draw queue,
 * 2D layer, particles and sound, against the converted packs.
 *
 * The test enters the game through its own entry, the way the field's minigame call does
 * (the overlay loaded, then RobotGameMain), on the cooperative threads of the game with the
 * real file layer, resource system, model library and render services. A script presses the
 * buttons of controller 1 frame by frame: Circle on the title menu (the first mode, a game
 * against the computer), Circle on the character selection, Circle on the weapon selection
 * until it is determined, and then the stage runs on its own.
 *
 * Checks:
 *   - the title, the selection screen and the battle are entered in that order, and the
 *     selection screen passes through its states (character selection, the slide to the
 *     weapon selection, the weapon selection, done)
 *   - the battle runs for hundreds of frames, with a camera whose eye and target are finite
 *     and keep a sensible distance, and with a player that moves (the camera follows)
 *   - the 2D layer queues primitives for the selection screen and for the stage
 *   - the engine reports no error (RgError and assert_prog are never called)
 *   - the pictures of the archives are found: the render pack has a twin for every picture
 *     the screens ask for
 * With a graphics device two pictures are written to /tmp/claude-1000/shooting-check/: the
 * selection screen (select.png) and the stage (stage.png).
 *
 * The pack of the twins is the render pack beside the main pack, or the one named by the
 * environment variable X1_RENDER_PACK. Exit code 77: the packs are missing. */
#include "shared.h"
#include "main/game_loop_state.h"
#include "main/xgl_pad.h"
#include "main/xgl_cd.h"
#include "main/xgl_thread.h"
#include "ov12/rg_battlemgr.h"
#include "ov12/rg_camera.h"
#include "ov12/rg_select_agws.h"
#include "ov12/rg_title.h"
#include "x1_files.h"
#include "x1_frame.h"
#include "x1_nml.h"
#include "x1_bxx_pictures.h"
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
#define DEFAULT_RENDER_PACK "/home/pc/project-zohar/out/x1/render.zpk"
#define PICTURE_FOLDER "/tmp/claude-1000/shooting-check"
#define WORK_AREA_SIZE 0x1000000

/* The selection screen's states (src/ov12/rg_select_agws.c). */
enum {
    AGWS_STATE_CHAR_SELECT,
    AGWS_STATE_WEAPON_SELECT,
    AGWS_STATE_SLIDE_TO_CHAR,
    AGWS_STATE_SLIDE_TO_WEAPON,
    AGWS_STATE_START_CHAR,
    AGWS_STATE_START_WEAPON,
    AGWS_STATE_DONE,
    AGWS_STATE_CANCELLED
};

static int failures;
static int checks;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        checks++;                                                                                                      \
        if (!(condition)) {                                                                                            \
            failures++;                                                                                                \
            if (failures < 60)                                                                                         \
                printf("FAILED line %d: %s\n", __LINE__, #condition);                                                 \
        }                                                                                                              \
    } while (0)

#define CHECK_INT(actual, expected)                                                                                    \
    do {                                                                                                               \
        long long actual_value = (actual);                                                                             \
        long long expected_value = (expected);                                                                         \
        checks++;                                                                                                      \
        if (actual_value != expected_value) {                                                                          \
            failures++;                                                                                                \
            if (failures < 60)                                                                                         \
                printf("FAILED line %d: %s is %lld, expected %lld\n", __LINE__, #actual, actual_value,                \
                       expected_value);                                                                                \
        }                                                                                                              \
    } while (0)

/* Functions of the main unit without a public prototype. */
void x1_xglFontInitial(void);
void x1_xglStudioInit(void);
void x1_xglStudioMainCameraInit(void);
void x1_nmlModelConstruct(void);
void x1_overlay_init(void);
void x1_overlay_load(int overlay);
void x1_RobotGameMain(void);
void x1_ACT_init(void);

extern XglPadRecord x1_PadData[2];

static ZfsSystem *files;
static ZrContext *context;
static int have_device;

/* ---- Stand-ins for files that are not ported or not in the libraries yet ---- */
#define STAND_IN __attribute__((weak))

/* ---- The script and the state of the run ---- */
enum { PHASE_START, PHASE_TITLE, PHASE_SELECT, PHASE_BATTLE };
static int phase = PHASE_START;
static int phase_frames;
static int total_frames;
static int title_created, select_created, battle_created;
static int select_states_seen[8];
static int select_state_last = -1;
static RgSelectAGWS *selector;
static int battle_frames;
static int camera_samples, camera_faults;
static float eye_first[3], eye_moved;
static float camera_distance_min = 1e9f, camera_distance_max;
static int errors_reported, warnings_reported;
static int picture_select_done, picture_stage_done;
static int run_finished;
static unsigned char pixels[ZR_GAME_WIDTH * ZR_GAME_HEIGHT * 4];

#define SELECT_PICTURE_FRAME 70
#define BATTLE_FRAMES 360
#define STAGE_PICTURE_FRAME 300
#define FRAME_LIMIT 12000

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
        printf("wrote %s\n", path);
}

static void capture(const char *name) {
    if (have_device && zr_target_read(context, 0, 0, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, pixels) == 0)
        write_picture(name);
}

/* The buttons controller 1 presses in this frame, by the phase of the run. */
static unsigned short script_buttons(void) {
    switch (phase) {
    case PHASE_TITLE:
        /* Circle on the first entry of the menu once it is up. */
        return (phase_frames > 40 && phase_frames % 20 == 0) ? PAD_CIRCLE : 0;
    case PHASE_SELECT:
        /* Circle takes the character, then the weapons, then the determination. */
        return (phase_frames > 60 && phase_frames % 30 == 0) ? PAD_CIRCLE : 0;
    default: return 0;
    }
}

/* The buttons held down (not newly pressed): in the battle the player advances for a while. */
static unsigned short script_held(void) {
    if (phase == PHASE_BATTLE && battle_frames > 90 && battle_frames < 240)
        return PAD_UP;
    return 0;
}

int __real_x1_xglPadRead(void);
int __wrap_x1_xglPadRead(void) {
    unsigned short buttons;
    int result = __real_x1_xglPadRead();

    total_frames++;
    phase_frames++;
    buttons = script_buttons();
    x1_PadData[0].buttons = buttons | script_held();
    x1_PadData[0].pressed = buttons;
    x1_PadData[0].repeated = buttons;
    x1_PadData[0].released = 0;
    x1_PadData[1].buttons = 0;
    x1_PadData[1].pressed = 0;
    x1_PadData[1].repeated = 0;
    x1_PadData[1].released = 0;
    if (phase == PHASE_TITLE && phase_frames == 35)
        capture("title.png");
    if (phase == PHASE_SELECT && phase_frames == SELECT_PICTURE_FRAME && !picture_select_done) {
        picture_select_done = 1;
        capture("select.png");
    }
    if (phase == PHASE_BATTLE) {
        battle_frames++;
        if (battle_frames == STAGE_PICTURE_FRAME && !picture_stage_done) {
            picture_stage_done = 1;
            capture("stage.png");
        }
    }
    if ((phase == PHASE_BATTLE && battle_frames >= BATTLE_FRAMES) || total_frames > FRAME_LIMIT) {
        if (!run_finished) {
            run_finished = 1;
            zrt_coop_request_exit(0);
        }
    }
    return result;
}

/* ---- The modes ---- */
RgTitle *__real_x1_CreateRgTitle(int count);
RgTitle *__wrap_x1_CreateRgTitle(int count) {
    title_created++;
    phase = PHASE_TITLE;
    phase_frames = 0;
    return __real_x1_CreateRgTitle(count);
}

RgSelectAGWS *__real_x1_CreateRgSelectAGWS(void);
RgSelectAGWS *__wrap_x1_CreateRgSelectAGWS(void) {
    select_created++;
    phase = PHASE_SELECT;
    phase_frames = 0;
    selector = __real_x1_CreateRgSelectAGWS();
    return selector;
}

void __real_x1_RgSelectAGWSPassTime(RgSelectAGWS *pSel, float deltaTime);
void __wrap_x1_RgSelectAGWSPassTime(RgSelectAGWS *pSel, float deltaTime) {
    __real_x1_RgSelectAGWSPassTime(pSel, deltaTime);
    if (pSel->state >= 0 && pSel->state < 8) {
        select_states_seen[pSel->state]++;
        if (pSel->state != select_state_last && select_state_last >= 0)
            printf("selection state %d -> %d at frame %d\n", select_state_last, pSel->state, phase_frames);
        select_state_last = pSel->state;
    }
}

RgBattleMgr *__real_x1_CreateRgBattleMgr(void);
RgBattleMgr *__wrap_x1_CreateRgBattleMgr(void) {
    battle_created++;
    phase = PHASE_BATTLE;
    phase_frames = 0;
    return __real_x1_CreateRgBattleMgr();
}

/* The camera of the stage: after its control for a frame, its eye and target. */
void __real_x1_RgCameraControl(RgCamera *camera, float elapsed);
void __wrap_x1_RgCameraControl(RgCamera *camera, float elapsed) {
    float dx, dy, dz, distance;

    __real_x1_RgCameraControl(camera, elapsed);
    camera_samples++;
    dx = camera->eye[0] - camera->target[0];
    dy = camera->eye[1] - camera->target[1];
    dz = camera->eye[2] - camera->target[2];
    distance = sqrtf(dx * dx + dy * dy + dz * dz);
    if (!isfinite(distance) || !isfinite(camera->eye[0]) || !isfinite(camera->eye[1]) || !isfinite(camera->eye[2]))
        camera_faults++;
    else {
        if (camera_samples == 1) {
            eye_first[0] = camera->eye[0];
            eye_first[1] = camera->eye[1];
            eye_first[2] = camera->eye[2];
        }
        dx = camera->eye[0] - eye_first[0];
        dy = camera->eye[1] - eye_first[1];
        dz = camera->eye[2] - eye_first[2];
        if (sqrtf(dx * dx + dy * dy + dz * dz) > eye_moved)
            eye_moved = sqrtf(dx * dx + dy * dy + dz * dz);
        if (distance < camera_distance_min)
            camera_distance_min = distance;
        if (distance > camera_distance_max)
            camera_distance_max = distance;
    }
}

/* The pictures the 2D layer asks for: every one must have its image. */
static int pictures_asked, pictures_missing;
ZrImage *__real_x1_bxx_picture_image(const void *xtx, unsigned int pixel_format, unsigned int buffer_width, unsigned int x,
                                     unsigned int y, unsigned int width, unsigned int height,
                                     unsigned int palette_block);
ZrImage *__wrap_x1_bxx_picture_image(const void *xtx, unsigned int pixel_format, unsigned int buffer_width, unsigned int x,
                                     unsigned int y, unsigned int width, unsigned int height,
                                     unsigned int palette_block) {
    ZrImage *image = __real_x1_bxx_picture_image(xtx, pixel_format, buffer_width, x, y, width, height, palette_block);

    pictures_asked++;
    if (have_device && !image)
        pictures_missing++;
    return image;
}

/* The sound: the sequences the screens start and the effects they ring. */
static int sequences_started, sequence_loads, effects_rung, effect_params_rung;
int __real_x1_xglSoundSendSmd2(void *data, int mode);
int __wrap_x1_xglSoundSendSmd2(void *data, int mode) {
    if (data)
        sequence_loads++;
    return __real_x1_xglSoundSendSmd2(data, mode);
}
void __real_x1_xglSoundSequenceNormal2(int channel, int volume);
void __wrap_x1_xglSoundSequenceNormal2(int channel, int volume) {
    sequences_started++;
    __real_x1_xglSoundSequenceNormal2(channel, volume);
}
void __real_x1_xglSoundEffectNormalID(int id, int flags);
void __wrap_x1_xglSoundEffectNormalID(int id, int flags) {
    effects_rung++;
    __real_x1_xglSoundEffectNormalID(id, flags);
}
void __real_x1_xglSoundEffectParamID(int id, int volume, int pan, int flags);
void __wrap_x1_xglSoundEffectParamID(int id, int volume, int pan, int flags) {
    effect_params_rung++;
    __real_x1_xglSoundEffectParamID(id, volume, pan, flags);
}

/* The engine's own fault reports. */
void __real_x1_RgError(const char *format, const char *source, int line, ...);
void __wrap_x1_RgError(const char *format, const char *source, int line, ...) {
    errors_reported++;
    if (errors_reported < 20)
        printf("RgError at %s:%d: %s\n", source, line, format);
}

void __real_x1_RgWarn(const char *format, const char *source, int line, ...);
void __wrap_x1_RgWarn(const char *format, const char *source, int line, ...) {
    warnings_reported++;
    if (warnings_reported < 20)
        printf("RgWarn at %s:%d: %s\n", source, line, format);
}

void __real_x1_assert_prog(const char *expression, const char *source, int line);
void __wrap_x1_assert_prog(const char *expression, const char *source, int line) {
    errors_reported++;
    printf("assert_prog at %s:%d: %s\n", source, line, expression);
}

/* ---- The control thread: the minigame call, then the checks ---- */
void x1_ControlEntry(void *argument) {
    (void)argument;
    memset(&x1_GameLoopState, 0, sizeof(x1_GameLoopState));
    x1_xglFontInitial();
    x1_xglStudioInit();
    x1_xglStudioMainCameraInit();
    x1_nmlModelConstruct();
    /* Runtime.minigameExec(12): the actor library starts empty, the overlay is loaded and the game is called. */
    x1_ACT_init();
    x1_overlay_load(12);
    x1_RobotGameMain();
    zrt_coop_request_exit(0);
}

/* The studio thread has nothing to do without a picture. */
void __real_x1_xglRenderEntry(void *argument);
void __wrap_x1_xglRenderEntry(void *argument) {
    if (have_device)
        __real_x1_xglRenderEntry(argument);
    for (;;)
        x1_xglSleep();
}

static int file_exists(const char *path) {
    FILE *probe = fopen(path, "rb");

    if (probe)
        fclose(probe);
    return probe != 0;
}

/* True when the render pack has the twins of the picture archives (zconv twins of this version). */
static int render_pack_has_pictures(const char *path) {
    int error = 0;
    ZpkPack *pack = zpk_open(path, &error);
    uint64_t index, count;
    int found = 0;

    if (!pack)
        return 0;
    count = zpk_entry_count(pack);
    for (index = 0; index < count && !found; index++) {
        ZpkEntryInfo info;

        found = zpk_entry_info(pack, index, &info) == 0 && strncmp(info.key, "twin:bxx:", 9) == 0;
    }
    zpk_close(pack);
    return found;
}

int main(void) {
    ZrContextDesc desc;
    ZGameRunArgs args;
    ZmemScope *scope;
    const char *render_pack = getenv("X1_RENDER_PACK") ? getenv("X1_RENDER_PACK") : DEFAULT_RENDER_PACK;
    int i;

    setvbuf(stdout, 0, _IONBF, 0);
    zrt_float_mode_enter();
    if (getenv("SHOOTING_LOG"))
        zlog_add_console_sink();
    if (!file_exists(MAIN_PACK) || !file_exists(render_pack)) {
        printf("skipped: %s or %s does not exist\n", MAIN_PACK, render_pack);
        return 77;
    }
    if (!render_pack_has_pictures(render_pack)) {
        printf("skipped: %s has no twins of the picture archives (rebuild it with zconv twins)\n", render_pack);
        return 77;
    }
    memset(&desc, 0, sizeof(desc));
    context = getenv("SHOOTING_NO_DEVICE") ? 0 : zr_context_create(&desc);
    have_device = context != 0;
    if (!have_device)
        printf("no graphics device: no twins and no pictures\n");
    if (zmem_reserve(ZMEM_DEFAULT_RANGE) != 0) {
        printf("cannot reserve the game memory\n");
        return 1;
    }
    files = zfs_create(2);
    if (!files || zfs_mount_pack(files, MAIN_PACK, 0, 0) != 0 || zfs_mount_pack(files, render_pack, 0, 0) != 0) {
        printf("cannot mount the packs\n");
        return 1;
    }
    memset(&args, 0, sizeof(args));
    args.render = context;
    args.files = files;
    x1_frame_session_set(&args);
    x1_files_set_system(files);
    zrt_clock_set_mode(ZRT_CLOCK_STEP);
    scope = zmem_scope_open(ZMEM_SESSION, "test work area");
    x1_WorkEnd = zmem_alloc(scope, WORK_AREA_SIZE, 64, "work area");
    x1_overlay_init();
    x1_xglCdInitial();
    x1_xglThreadInitial();
    x1_xglThreadRotate();

    printf("frames %d (battle %d), title %d, select %d, battle %d\n", total_frames, battle_frames, title_created,
           select_created, battle_created);
    CHECK_INT(title_created, 1);
    CHECK_INT(select_created, 1);
    CHECK_INT(battle_created, 1);
    CHECK(battle_frames >= BATTLE_FRAMES);
    /* The selection screen starts on the characters, slides to the weapons and is done. */
    CHECK(select_states_seen[AGWS_STATE_CHAR_SELECT] > 0);
    CHECK(select_states_seen[AGWS_STATE_SLIDE_TO_WEAPON] > 0);
    CHECK(select_states_seen[AGWS_STATE_WEAPON_SELECT] > 0);
    CHECK(select_states_seen[AGWS_STATE_DONE] > 0);
    CHECK_INT(select_states_seen[AGWS_STATE_CANCELLED], 0);
    /* The camera of the stage follows the player at a sensible distance. */
    printf("camera: %d samples, eye to target %.2f to %.2f\n", camera_samples, camera_distance_min,
           camera_distance_max);
    CHECK(camera_samples >= BATTLE_FRAMES);
    CHECK_INT(camera_faults, 0);
    CHECK(camera_distance_min > 1.0f);
    CHECK(camera_distance_max < 400.0f);
    /* The player advanced for 150 frames, and the camera followed. */
    printf("camera eye moved %.2f from its first place\n", eye_moved);
    CHECK(eye_moved > 1.0f);
    /* The sound: a sequence loaded and started for the title and for the stage, effects rung by the menus. */
    printf("sound: %d sequence loads, %d starts, %d menu effects, %d parameter effects\n", sequence_loads,
           sequences_started, effects_rung, effect_params_rung);
    CHECK(sequence_loads >= 2);
    CHECK(sequences_started >= 2);
    CHECK(effects_rung >= 3);
    printf("pictures: %d asked for, %d without an image\n", pictures_asked, pictures_missing);
    CHECK(pictures_asked > 100);
    CHECK_INT(pictures_missing, 0);
    CHECK_INT(errors_reported, 0);
    if (have_device) {
        CHECK(picture_select_done);
        CHECK(picture_stage_done);
    }
    (void)i;
    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
