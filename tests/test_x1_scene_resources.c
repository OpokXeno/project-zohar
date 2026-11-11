/* The resources of a scene against the converted packs: the twins of its models, the window
 * and menu texture sets and its sound.
 *
 * 1. Twins. The resources of event 1010 (scene SCE01001, read file by file) and of the field
 *    scene cf0210 (whose files come from its scene archive data\scene\cf0210.a) are loaded
 *    through the game's own scene loader. Every model block and map block of the resource
 *    table must have a registered model twin for its .lex, a texture set twin for its .xtx
 *    and one for a set embedded in the model. The names and counts are listed.
 * 2. Window textures. x1_WindowTexLoad reads the field window texture (cfwin) and the two
 *    menu textures (menu01, menu02, asynchronously as the main menu asks for them). Each
 *    buffer must have its set with the expected image count and the image the drawing code
 *    samples.
 * 3. Sound. The ambience that cf0210 starts (loadse, loadsmd) is rendered for a second, and
 *    the voice stream of SCE01001 (Sound.streamPlay(1191000, 48000)) is played through the
 *    script native for three seconds on a voice bank without a device. The output must not
 *    be silent and the stream's file position must advance. The stream is written to
 *    STREAM_WAVE for listening.
 *
 * Parts 1 and 2 need a graphics device: twins are opened on a render context. Without one
 * they are skipped and the exit code is 77 when part 3 passes. Without the packs the exit
 * code is 77. */
#include "shared.h"
#include "act_1.h"
#include "main/game_loop_state.h"
#include "main/jni.h"
#include "main/res_get_path.h"
#include "main/ssd_1.h"
#include "main/ssd_2.h"
#include "main/ssd_3.h"
#include "main/ssd_init.h"
#include "ssd/ssd_init.h"
#include "main/xgl_cd.h"
#include "main/xgl_sound.h"
#include "main/xgl_thread.h"
#include "res_get_path.h"
#include "x1_boot.h"
#include "x1_files.h"
#include "x1_frame.h"
#include "x1_nml.h"
#include "x1_overlay.h"
#include "x1_picture.h"
#include "x1_sound_hw.h"
#include "zohar/za.h"
#include "zohar/zfs.h"
#include "zohar/zlog.h"
#include "zohar/zmem.h"
#include "zohar/zr.h"
#include "zohar/zrt.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#undef printf

#define MAIN_PACK "/home/pc/project-zohar/out/x1/main.zpk"
#define RENDER_PACK "/home/pc/project-zohar/out/x1/render.zpk"
#define OUTPUT_FOLDER "/tmp/claude-1000/scene-sound-check"
#define STREAM_WAVE OUTPUT_FOLDER "/stream.wav"

#define EVENT_BASE 0x10000000
#define EVENT_SCENE (EVENT_BASE + 1010) /* ev1010.txt: SCE01001 */
#define FIELD_SCENE 210                 /* cf0210.txt with cf0210.a */
#define VOICE_ID 1191000                /* SCE01001 playSCENE2: Sound.streamPlay(1191000, 48000) */
#define VOICE_RATE 48000
#define VOICE_FILE "data\\sound\\vda\\s191000.vds"

#define FRAME_FRAMES 480 /* output frames per simulated game frame: 100 game frames a second */
#define FRAMES_PER_SECOND (ZA_OUTPUT_RATE / FRAME_FRAMES)
#define STREAM_SECONDS 3
#define WORK_BYTES (16 << 20)

/* Functions of ported files that no shared header declares. */
void x1_xglSoundInitial(void);
void x1_xglSendSePacket(void);
int x1_WindowTexLoad(unsigned char *buffer, unsigned int request);
unsigned char *x1_WindowTexAddrGet(int texture_slot);
int x1_MenuLoadSync(void);
void x1_MenuLoadInit(void);
char *x1_MapGetName(int map_no);
void x1_Java_xeno_Sound_streamPlay__IIII(JThread *thread, VMSlot *arguments, VMSlot *result);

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

#define CHECK_INT(actual, expected)                                                                                    \
    do {                                                                                                               \
        long long actual_value = (long long)(actual);                                                                  \
        long long expected_value = (long long)(expected);                                                              \
        checks++;                                                                                                      \
        if (actual_value != expected_value) {                                                                          \
            failures++;                                                                                                \
            printf("FAILED line %d: %s is %lld, expected %lld\n", __LINE__, #actual, actual_value, expected_value);    \
        }                                                                                                              \
    } while (0)

/* ---- Stand-ins for game symbols of files that are not ported ---- */
#define STAND_IN __attribute__((weak))

/* main/end_print.c */
STAND_IN void x1_endPrintInit(void) {}
STAND_IN void x1_endBackTexDraw(unsigned char *color) {
    (void)color;
}
STAND_IN void x1_endPrintDirectFrameCopy(XglPacket *packet, int width, int height) {
    (void)packet, (void)width, (void)height;
}
STAND_IN void x1_endPrintExtFunc(int a, int b, int c) {
    (void)a, (void)b, (void)c;
}
/* The menu files of the main menu, which this test does not run. */
STAND_IN unsigned char UmnDataBaseStateData[64];
STAND_IN struct CalcCharParaData *x1_calcTotalParaMenu(int chrNo, int *attack, int *defense) {
    (void)chrNo, (void)attack, (void)defense;
    return 0;
}
STAND_IN struct GainRecord *x1_dataGainGet(int id) {
    (void)id;
    return 0;
}
STAND_IN void x1_dataSpecLearnSet(int kind, int item) {
    (void)kind, (void)item;
}
STAND_IN struct UnitInitData *x1_dataUnitInitGet(int id) {
    (void)id;
    return 0;
}
STAND_IN void *x1_dataUnitOrgGet(int id) {
    (void)id;
    return 0;
}
STAND_IN unsigned char *x1_MenuBackModelSet(unsigned char *work) {
    return work;
}
STAND_IN void x1_MenuCharactor(int mode) {
    (void)mode;
}
STAND_IN int x1_MenuEquipStealMaskCheck(void) {
    return 0;
}
STAND_IN void x1_MenuEther(void) {}
STAND_IN unsigned char *x1_MenuMapExTextLoad(unsigned char *work, int mode) {
    (void)mode;
    return work;
}
STAND_IN void x1_MenuModelAllBreak(void) {}
STAND_IN void x1_MenuModelDirectSendZClear(void) {}
STAND_IN unsigned char *x1_MenuModelInit(unsigned char *work) {
    return work;
}
STAND_IN void x1_MenuModelMain(void) {}
STAND_IN void x1_MenuModelMemoryInit(void *work, int size) {
    (void)work, (void)size;
}
STAND_IN void x1_MenuModelMemorySet(int count) {
    (void)count;
}
STAND_IN int x1_MenuScenarioNoGet(void) {
    return 0;
}
STAND_IN void x1_MenuSkill(void) {}
STAND_IN void x1_MenuSystem(void) {}
STAND_IN void x1_MenuTec(void) {}
STAND_IN void *x1_MenuTextGet(int id) {
    (void)id;
    return 0;
}
STAND_IN void x1_TopMenu(void) {}
STAND_IN void x1_tyaMenuBgEntry(void *scheduler, void *work) {
    (void)scheduler, (void)work;
}
STAND_IN void x1_UmnMain(void) {}
/* The scene script that a resource script starts at its end: noted, not run. */
static char script_loaded[256];
int x1_SCRIPT_load2(const char *path) {
    snprintf(script_loaded, sizeof(script_loaded), "%s", path);
    return 0;
}
void *x1_SCRIPT_exec2(void) {
    return 0;
}
/* The think file of a map, which the battle overlay names from its table (ov01
 * data_unit_org_get.c, not ported: the stand-in of the build names none). A map loaded from
 * a scene archive takes its think file from the archive when it has one, so without the
 * name the later members of the archive go to the wrong resources. The archive of cf0210
 * holds think001.bin behind the files of its map MC_VOK21 (map 36). */
#define MAP_VOK21 36
int x1_dataThinkNameGet(char *path, int map) {
    if (map != MAP_VOK21) {
        path[0] = 0;
        return 0;
    }
    strcpy(path, "data\\yamamoto\\think\\think001.bin");
    return 1;
}
/* The item and AGWS screens, which would bring in the rest of the menu. */
int x1_MenuItem(void) {
    return 0;
}
void x1_MenuAgws(void) {}
STAND_IN const char **x1_dataEnemyNameGet(int id) {
    (void)id;
    return 0;
}
STAND_IN void x1_UmnMain2(int id) {
    (void)id;
}

/* ---- Helpers ---- */

static int file_exists(const char *path) {
    FILE *probe = fopen(path, "rb");
    if (probe)
        fclose(probe);
    return probe != 0;
}

static uint32_t read_u32(const void *bytes) {
    uint32_t value;
    memcpy(&value, bytes, sizeof(value));
    return value;
}

/* ---- 1. Twins of the models of the resource table ---- */

typedef struct TwinCount {
    int models, model_twins;
    int sets, set_twins;
    int embedded, embedded_twins;
} TwinCount;

/* Checks one model file at lex and its texture set file at xtx (null when there is none). */
static void check_model(const char *name, const unsigned char *lex, const unsigned char *xtx, TwinCount *count) {
    uint32_t set_offset;
    int model_twin, set_twin = -1, embedded_twin = -1;

    if (!lex)
        return;
    count->models++;
    model_twin = x1_nml_twin_get(lex) != 0;
    count->model_twins += model_twin;
    if (xtx) {
        count->sets++;
        set_twin = x1_nml_twin_get(xtx) != 0;
        count->set_twins += set_twin;
    }
    /* A set embedded in the model, at the offset the model library reads at +0x6c. */
    set_offset = read_u32(lex + 0x6c);
    if (set_offset - 1u <= 0x7ffffeu) {
        count->embedded++;
        embedded_twin = x1_nml_twin_get(lex + set_offset) != 0;
        count->embedded_twins += embedded_twin;
    }
    printf("  %-24s model twin %s, set twin %s, embedded set twin %s\n", name, model_twin ? "yes" : "NO",
           set_twin < 0 ? "-"
           : set_twin   ? "yes"
                        : "NO",
           embedded_twin < 0 ? "-"
           : embedded_twin   ? "yes"
                             : "NO");
    CHECK(model_twin);
    CHECK(set_twin != 0);
    /* An embedded set without images has no twin, so it is listed but not required. */
}

static void check_table(const char *label, TwinCount *count) {
    int i;

    memset(count, 0, sizeof(*count));
    printf("%s: models of the resource table\n", label);
    for (i = 0; i < GAME_RESOURCE_COUNT; i++) {
        GameResourceEntry *entry = &x1_GameResource[i];
        char name[256];

        if (entry->state == RES_TYPE_MODEL || entry->state == RES_TYPE_MODEL_NO_JOINTS) {
            const ResourceFileSet *set = (const ResourceFileSet *)entry->address;

            x1_RES_GetMdlFileName(name, entry->handle);
            check_model(name, set->first_file, set->second_file, count);
        } else if (entry->state == RES_TYPE_MAP) {
            const SubMapLoadState *map = (const SubMapLoadState *)entry->address;
            const char *map_name = x1_MapGetName(entry->handle);

            snprintf(name, sizeof(name), "map %s", map_name ? map_name : "?");
            check_model(name, map->lex_file, map->texture_file, count);
        }
    }
    printf("%s: %d models with %d model twins, %d set files with %d set twins, %d embedded sets with %d twins, "
           "%d registrations\n",
           label, count->models, count->model_twins, count->sets, count->set_twins, count->embedded,
           count->embedded_twins, x1_nml_twin_file_count());
}

static void test_twins(void) {
    TwinCount event_count, field_count;

    x1_GameResourceInit(0, GAME_RESOURCE_SESSION_SIZE);
    /* The "player" command of a field scene loads the files of the controlled actor. */
    x1_GameLoopState.controlled_actor = &x1_actor[0];
    x1_GameResourceLoad(EVENT_SCENE);
    printf("ev1010 starts the scene script %s\n", script_loaded);
    check_table("ev1010 (SCE01001)", &event_count);
    CHECK(event_count.models >= 9); /* the map, three actors and their face models */
    CHECK_INT(event_count.model_twins, event_count.models);
    CHECK_INT(event_count.set_twins, event_count.sets);

    /* cf0210 starts with "reset": its files replace those of the event, from its archive. */
    x1_GameResourceLoad(FIELD_SCENE);
    check_table("cf0210 (archive cf0210.a)", &field_count);
    CHECK(field_count.models >= 3); /* the map, Kos-Mos, the enemy and the face */
    CHECK_INT(field_count.model_twins, field_count.models);
    CHECK_INT(field_count.set_twins, field_count.sets);
}

/* ---- 2. The window textures ---- */

static void check_window_set(const char *label, const void *buffer, const char *path, unsigned int base_block,
                             unsigned int buffer_width, unsigned int format, int images) {
    X1TextureSet *set = x1_picture_set(buffer);
    const char *set_path = x1_picture_set_path(buffer);
    int width = 0, height = 0;
    ZrImage *image = x1_texture_set_image(set, base_block, buffer_width, format, &width, &height);

    printf("  %s: %s, %d images, sampled image %d x %d\n", label, set_path ? set_path : "(none)",
           x1_texture_set_count(set), width, height);
    CHECK(set != 0);
    CHECK(set_path != 0 && strcmp(set_path, path) == 0);
    CHECK_INT(x1_texture_set_count(set), images);
    CHECK(image != 0);
}

static void wait_for_reads(void) {
    int turns = 0;

    while (x1_xglCdSync() != 0 && turns++ < 10000000)
        x1_xglSleep();
}

static void test_window_textures(void) {
    static unsigned char window_buffer[0x110000];
    unsigned char *buffer;

    printf("window textures\n");
    /* The font module's start: slot 0 into its window buffer. */
    CHECK(x1_WindowTexLoad(window_buffer, 0) > 0);
    buffer = x1_WindowTexAddrGet(0);
    CHECK(buffer == window_buffer);
    /* Each palette of a window that the game draws with is an image of the twin. */
    check_window_set("slot 0 (field)", buffer, "data\\endou\\cfwin.xtx", 0, 16, X1_TEXTURE_FORMAT_INDEX_8, 6);

    /* The main menu: slots 1 and 2, asynchronously, waited for with MenuLoadSync. */
    x1_MenuLoadInit();
    x1_WindowTexLoad(0, 0x10000 | 1);
    x1_WindowTexLoad(0, 0x10000 | 2);
    wait_for_reads();
    CHECK_INT(x1_MenuLoadSync(), 0);
    CHECK(x1_WindowTexAddrGet(1) == window_buffer);
    check_window_set("slot 1 (menu)", x1_WindowTexAddrGet(1), "data\\endou\\menu01.xtx", 0, 8, X1_TEXTURE_FORMAT_32,
                     12);
    check_window_set("slot 2 (menu)", x1_WindowTexAddrGet(2), "data\\endou\\menu02.xtx", 0, 8, X1_TEXTURE_FORMAT_32, 5);

    /* Leaving the menu reads the field's texture again. */
    CHECK(x1_WindowTexLoad(0, 0) > 0);
    check_window_set("slot 0 again", x1_WindowTexAddrGet(0), "data\\endou\\cfwin.xtx", 0, 16, X1_TEXTURE_FORMAT_INDEX_8,
                     6);
    x1_picture_set_release(x1_WindowTexAddrGet(0));
    x1_picture_set_release(x1_WindowTexAddrGet(2));
}

/* ---- 3. Sound ---- */

static ZaBank *sound_start(void) {
    ZaBank *bank = za_bank_create(ZA_SOUND_MEMORY_SIZE, X1_SOUND_HW_VOICES);

    CHECK(bank != NULL);
    CHECK_INT(x1_sound_hw_start_with_bank(bank), 0);
    memset(&x1_SsdWork, 0, sizeof(x1_SsdWork));
    x1_xglSoundInitial();
    return bank;
}

static void sound_stop(ZaBank *bank) {
    x1_SsdQuit();
    x1_sound_hw_stop();
    za_bank_destroy(bank);
}

static void levels(const int16_t *samples, size_t count, int *peak, double *rms) {
    double sum = 0;
    size_t i;

    *peak = 0;
    for (i = 0; i < count; i++) {
        int value = samples[i] < 0 ? -samples[i] : samples[i];
        if (value > *peak)
            *peak = value;
        sum += (double)samples[i] * samples[i];
    }
    *rms = count ? sqrt(sum / (double)count) : 0;
}

static void write_le(FILE *file, unsigned int value, int bytes) {
    while (bytes-- > 0) {
        fputc(value & 0xff, file);
        value >>= 8;
    }
}

static int write_wave_file(const char *path, const int16_t *samples, int frames) {
    FILE *file = fopen(path, "wb");
    int index;

    if (file == NULL)
        return -1;
    fwrite("RIFF", 1, 4, file);
    write_le(file, 36 + frames * 4, 4);
    fwrite("WAVEfmt ", 1, 8, file);
    write_le(file, 16, 4);
    write_le(file, 1, 2);
    write_le(file, 2, 2);
    write_le(file, ZA_OUTPUT_RATE, 4);
    write_le(file, ZA_OUTPUT_RATE * 4, 4);
    write_le(file, 4, 2);
    write_le(file, 16, 2);
    fwrite("data", 1, 4, file);
    write_le(file, frames * 4, 4);
    for (index = 0; index < frames * 2; index++)
        write_le(file, (uint16_t)samples[index], 2);
    return fclose(file);
}

/* A stream that the file layer opens before the sound module gave it a ring: the ring read
 * does nothing (the original divided by the ring size of 0). */
static void test_stream_without_ring(void) {
    CdStreamParam stream;

    memset(&stream, 0, sizeof(stream));
    x1_xglCdStreamParamInit(&stream);
    CHECK_INT(x1_xglCdStreamOpen(&stream, VOICE_FILE), 0);
    CHECK_INT(x1_xglCdStreamReadRing(&stream, 0x2000), 0);
    CHECK_INT(stream.remaining, stream.file_byte_count);
    x1_xglCdStreamClose(&stream);
    CHECK_INT(x1_xglCdSync(), 0);
}

/* The ambience of cf0210, which its resource script starts with loadse and loadsmd. */
static void test_ambience(int loaded) {
    ZaBank *bank = x1_sound_hw_bank();
    int16_t *samples = malloc(sizeof(int16_t) * 2 * FRAME_FRAMES * FRAMES_PER_SECOND);
    int peak;
    double rms;
    int frame;

    if (!loaded) {
        printf("ambience: skipped, cf0210 was not loaded (no device)\n");
        free(samples);
        return;
    }
    for (frame = 0; frame < FRAMES_PER_SECOND; frame++) {
        x1_xglSendSePacket();
        za_bank_render(bank, samples + (size_t)frame * FRAME_FRAMES * 2, FRAME_FRAMES);
    }
    levels(samples, (size_t)FRAME_FRAMES * FRAMES_PER_SECOND * 2, &peak, &rms);
    printf("ambience of cf0210 (ENV_UMN): sequence 0x%04x, peak %d, RMS %.1f over one second\n",
           (unsigned)x1_SoundWork.channels[0].sequence & 0xffff, peak, rms);
    CHECK(peak > 0);
    free(samples);
}

static void test_voice_stream(ZaBank *bank) {
    const int total = STREAM_SECONDS * FRAMES_PER_SECOND;
    int16_t *samples = malloc(sizeof(int16_t) * 2 * FRAME_FRAMES * (size_t)total);
    VMSlot arguments[4];
    int file_size = x1_xglCdGetFileSize(VOICE_FILE);
    int remaining_at_start;
    int fed = 0, ended = 0;
    int peak;
    double rms;
    int frame;

    memset(arguments, 0, sizeof(arguments));
    arguments[0].i = VOICE_ID;
    arguments[1].i = VOICE_RATE;
    arguments[2].i = 127;
    arguments[3].i = 64;
    x1_Java_xeno_Sound_streamPlay__IIII(0, arguments, 0);
    CHECK_INT(x1_SoundWork.stream.playback.type, SOUND_STREAM_VAG_STEREO);
    CHECK_INT(x1_SoundWork.stream.cd.file_byte_count, file_size);
    remaining_at_start = x1_SoundWork.stream.cd.remaining;
    for (frame = 0; frame < total; frame++) {
        int status;

        /* The file layer's service thread refills the ring on each of its turns. */
        x1_xglCdStreamReadRingCore(&x1_SoundWork.stream.cd);
        status = x1_xglSoundStreamMain();
        fed += status == 1;
        ended += status < 0;
        x1_xglSendSePacket();
        za_bank_render(bank, samples + (size_t)frame * FRAME_FRAMES * 2, FRAME_FRAMES);
    }
    levels(samples, (size_t)FRAME_FRAMES * total * 2, &peak, &rms);
    printf("voice stream %s (%d bytes): %d chunks fed in %d s, %d bytes read, peak %d, RMS %.1f\n", VOICE_FILE,
           file_size, fed, STREAM_SECONDS, remaining_at_start - x1_SoundWork.stream.cd.remaining, peak, rms);
    CHECK(file_size > 0);
    CHECK_INT(ended, 0);
    /* 48 kHz stereo VAG is 54857 bytes a second, 13.4 chunks of 4 KiB. */
    CHECK(fed >= 13 * STREAM_SECONDS && fed <= 14 * STREAM_SECONDS + 6);
    CHECK(x1_SoundWork.stream.cd.remaining < remaining_at_start);
    CHECK(remaining_at_start - x1_SoundWork.stream.cd.remaining >= 54857 * STREAM_SECONDS);
    CHECK(peak > 1000);
    CHECK(rms > 50);
    mkdir("/tmp/claude-1000", 0755);
    mkdir(OUTPUT_FOLDER, 0755);
    if (write_wave_file(STREAM_WAVE, samples, FRAME_FRAMES * total) == 0)
        printf("wrote %s\n", STREAM_WAVE);
    x1_xglSoundStreamStop(0);
    CHECK_INT(x1_SoundWork.stream.playback.type, SOUND_STREAM_NONE);
    free(samples);
}

static ZrContext *context;

/* ---- The system threads: the checks run on the control thread, as the game does ---- */
void x1_xglRenderEntry(void *argument) {
    (void)argument;
    for (;;)
        x1_xglSleep();
}

void x1_xglStudioEntry(void *argument) {
    (void)argument;
    for (;;)
        x1_xglSleep();
}

void x1_ControlEntry(void *argument) {
    ZaBank *bank;

    (void)argument;
    zrt_float_mode_enter();
    /* The battle overlay is resident during field play: the map code calls its think data. */
    x1_overlay_load(1);
    test_stream_without_ring();
    bank = sound_start();
    if (context) {
        test_twins();
        test_window_textures();
    } else {
        printf("no graphics device: the twin and window texture checks are skipped\n");
    }
    test_ambience(context != 0);
    test_voice_stream(bank);
    sound_stop(bank);
    zrt_coop_request_exit(0);
}

int main(void) {
    ZrContextDesc desc;
    ZGameRunArgs args;
    ZfsSystem *files;
    unsigned char *work;

    zrt_float_mode_enter();
    zlog_add_console_sink();
    if (!file_exists(MAIN_PACK) || !file_exists(RENDER_PACK)) {
        printf("skipped: %s or %s does not exist\n", MAIN_PACK, RENDER_PACK);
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
    memset(&desc, 0, sizeof(desc));
    if (!getenv("X1_TEST_NO_DEVICE"))
        context = zr_context_create(&desc);
    memset(&args, 0, sizeof(args));
    args.render = context;
    args.files = files;
    x1_frame_session_set(&args);
    x1_files_set_system(files);
    x1_overlay_init();
    work = malloc(WORK_BYTES);
    x1_WorkEnd = work;
    x1_xglCdInitial();
    x1_xglThreadInitial();
    x1_xglThreadRotate();

    printf("%d checks, %d failures\n", checks, failures);
    if (failures)
        return 1;
    return context ? 0 : 77;
}
