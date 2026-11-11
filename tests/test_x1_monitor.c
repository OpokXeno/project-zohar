/* The monitor unit (map unit 0x6025, main/unit6003.c) against the converted pack: the
 * small movie that a scene preloads, played by a monitor created on a real map, with the
 * pictures compared with those of a decoder that reads the file straight from the pack.
 *
 * The expected behavior is the original's (src/main/unit6003.c and the picture stream
 * player of src/main/xgl_1.c, documentation/game/map-and-units.md, "Monitor screens"):
 *   - the first update loads the movie, decodes movie_advance_count + 1 pictures and
 *     clears the count. With the signal set the same update decodes the next picture
 *   - one picture every frame_delay updates (|playback_direction|), only while the signal
 *     is set, and frame_index follows the player's frame counter
 *   - the player loops: after the last picture the counter is 0 and the next picture is
 *     the first again. A negative direction keeps playing, a positive one stops on the
 *     last picture
 *   - the signal starts a fade in of 15 frames with the draw function installed, its end
 *     a fade out of 15 frames, and the update after it removes the draw
 *   - sheet frames step to frame_count and wrap to 0 for a negative direction or stay on
 *     the last one
 * Scene ev1020 (data\scene\ev1020.txt) preloads mvs0042 with "loadmovie 0042" and loads
 * the map MC_VOK01; its monitors show that movie with direction -1 and alpha 96.
 *
 * Exit code 77 means that the pack, the decoding library or a graphics device is missing. */
#include "main/exm_2.h"
#include "main/game_loop_state.h"
#include "main/map_1.h"
#include "main/map_2.h"
#include "main/map_create_unit_peer.h"
#include "main/xgl_1.h"
#include "main/xgl_cd.h"
#include "main/xgl_thread.h"
#include "map_2.h"
#include "res_get_path.h"
#include "x1_files.h"
#include "x1_frame.h"
#include "x1_movie.h"
#include "x1_resource.h"
#include "zohar/zfs.h"
#include "zohar/zlog.h"
#include "zohar/zmem.h"
#include "zohar/zr.h"
#include "zohar/zrt.h"
#include "zohar/zv.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "x1_test_data.h"

#undef printf

#define DEFAULT_PACK X1_TEST_MAIN_PACK
#define AREA 0x01000000
#define MOVIE_PATH "data\\movie\\small\\mvs0042.ipu"
#define MOVIE_NUMBER 42
#define MOVIE_RESOURCE (20000 + MOVIE_NUMBER)
#define MOVIE_WIDTH 128
#define MOVIE_HEIGHT 112
#define MOVIE_PICTURES 150
#define MAP_VOK01 16
#define MONITOR_SERIAL 0x6025
#define FADE_FRAMES 15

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
        long long actual_value = (actual);                                                                             \
        long long expected_value = (expected);                                                                         \
        checks++;                                                                                                      \
        if (actual_value != expected_value) {                                                                          \
            failures++;                                                                                                \
            printf("FAILED line %d: %s is %lld, expected %lld\n", __LINE__, #actual, actual_value, expected_value);    \
        }                                                                                                              \
    } while (0)

void x1_overlay_init(void);
void x1_overlay_load(int overlay);
void x1_unit6003_update(MapUnitRecord *unit);

static ZfsSystem *files;
static ZrContext *context;
static unsigned char picture_copy[MOVIE_WIDTH * MOVIE_HEIGHT * 4];

/* ---- The reference: the file decoded straight from the pack ---- */
typedef struct Reference {
    ZvMovie *movie;
    int next; /* the number of the picture the next call decodes */
} Reference;

static void reference_open(Reference *reference) {
    ZvOpenParams params = {ZV_KIND_AUTO, 0};
    ZfsFile *file = zfs_open(files, MOVIE_PATH);

    if (reference->movie)
        zv_close(reference->movie);
    reference->movie = file ? zv_open(file, &params) : 0;
    reference->next = 0;
    CHECK(reference->movie != 0);
}

/* The rgba of picture number of the movie, which the reference decodes from the start when
 * it is already past it. */
static const unsigned char *reference_picture(Reference *reference, int number) {
    ZvPicture picture;

    if (number < reference->next)
        reference_open(reference);
    while (reference->movie && reference->next <= number) {
        if (zv_next_picture(reference->movie, &picture) != 1)
            return 0;
        reference->next++;
        if (reference->next - 1 == number) {
            CHECK_INT(picture.width, MOVIE_WIDTH);
            CHECK_INT(picture.height, MOVIE_HEIGHT);
            CHECK_INT(picture.index, number);
            return picture.rgba;
        }
    }
    return 0;
}

/* ---- The monitor ---- */

/* The arguments a scene script gives a monitor (Unit.setArgs), as ev1020's monitors have them. */
static MapUnitRecord *monitor_create(unsigned int resource, int direction, unsigned int advance) {
    MapUnitRecord *unit = x1_MAP_createUnit(-1, MONITOR_SERIAL);

    CHECK(unit != 0);
    if (!unit)
        return 0;
    CHECK(unit->typeUpdate == x1_unit6003_update);
    CHECK_INT(unit->actionSub, 0);
    memset(&unit->unit6003, 0, sizeof(unit->unit6003));
    unit->unit6003.resource_id = resource;
    unit->unit6003.alpha = 96;
    unit->unit6003.playback_direction = direction;
    unit->unit6003.movie_advance_count = advance;
    unit->unit6003.width.world = 0.9f;
    unit->unit6003.height.world = 0.5f;
    unit->signal = 0;
    return unit;
}

static XglMovieWork *monitor_movie(MapUnitRecord *unit) {
    /* The work record of the player is the first member of the monitor's movie. */
    return (XglMovieWork *)unit->unit6003.movie_work.movie;
}

/* Lets the player copy every picture it decodes for the monitor into picture_copy. */
static void monitor_watch(MapUnitRecord *unit) {
    XglMovieWork *work = monitor_movie(unit);

    CHECK_INT(work->transMode, MOVIE_TRANS_MEMORY);
    work->imageAddress[0] = picture_copy;
    work->imageAddress[1] = picture_copy;
}

static void monitor_free(MapUnitRecord *unit) {
    unit->serial = -1;
}

/* The picture the monitor shows is picture `number` of the file. */
static void check_picture(Reference *reference, int number, int line) {
    const unsigned char *expected = reference_picture(reference, number);

    checks++;
    if (!expected || memcmp(expected, picture_copy, sizeof(picture_copy)) != 0) {
        failures++;
        printf("FAILED line %d: the monitor's picture is not picture %d of the file\n", line, number);
    }
}

/* A monitor with direction -1 on the map of ev1020: a picture per update, looping. */
static void test_loop(Reference *reference) {
    MapUnitRecord *unit = monitor_create(MOVIE_RESOURCE, -1, 0);
    XglMovieWork *work;
    ZrImage *image;
    int width = 0, height = 0;
    int update;
    int slot;

    if (!unit)
        return;
    /* The first update without the signal: the movie is loaded, its first picture decoded,
     * nothing is drawn yet. */
    unit->typeUpdate(unit);
    slot = (int)unit->unit6003.resource_id;
    CHECK(slot >= 0 && slot < GAME_RESOURCE_COUNT);
    CHECK_INT(x1_GameResource[slot].state, RES_TYPE_MOVIE);
    CHECK_INT(unit->unit6003.frame_type, 1);
    CHECK_INT(unit->actionSub, 1);
    CHECK(unit->draw == 0);
    CHECK((unit->flags & 4) != 0);
    CHECK_INT(unit->unit6003.texture_width, MOVIE_WIDTH);
    CHECK_INT(unit->unit6003.texture_height, MOVIE_HEIGHT);
    CHECK_INT(unit->unit6003.frame_count, MOVIE_PICTURES);
    CHECK_INT(unit->unit6003.frame_delay, 1);
    work = monitor_movie(unit);
    CHECK(work != 0);
    if (!work)
        return;
    CHECK_INT(work->loop, 1);
    CHECK_INT(work->currentFrame, 1);
    CHECK(work->source == (void *)x1_GameResource[slot].address);
    image = x1_movie_image(work);
    CHECK(image != 0);
    if (image)
        zr_image_size(image, &width, &height);
    CHECK_INT(width, MOVIE_WIDTH);
    CHECK_INT(height, MOVIE_HEIGHT);
    CHECK_INT(x1_movie_open_count(), 1);

    /* Without the signal nothing advances. */
    for (update = 0; update < 5; update++)
        unit->typeUpdate(unit);
    CHECK_INT(work->currentFrame, 1);
    CHECK_INT(unit->unit6003.frame_index, 0);

    /* The signal: the fade in starts with the draw installed, and a picture every update. */
    monitor_watch(unit);
    unit->signal = 1;
    for (update = 1; update <= MOVIE_PICTURES + 20; update++) {
        unit->typeUpdate(unit);
        if (update == 1) {
            CHECK_INT(unit->actionSub, 2);
            CHECK(unit->draw != 0);
        }
        if (update == FADE_FRAMES + 1)
            CHECK_INT(unit->actionSub, 3);
        /* Update n decodes picture n: picture 0 was decoded by the load. */
        CHECK_INT(unit->unit6003.frame_index, (update + 1) % MOVIE_PICTURES);
        if (update < 4 || update % 37 == 0 || update == MOVIE_PICTURES - 1 || update == MOVIE_PICTURES ||
            update == MOVIE_PICTURES + 1)
            check_picture(reference, update % MOVIE_PICTURES, __LINE__);
    }
    /* After the last picture the counter was 0 and the movie went on with the first. */
    CHECK_INT(work->currentFrame, (MOVIE_PICTURES + 20 + 1) % MOVIE_PICTURES);
    CHECK_INT(unit->unit6003.movie_advance_count, 0);
    printf("  looping monitor: %d updates, %d pictures of %d, back to the first after the last\n",
           MOVIE_PICTURES + 20, MOVIE_PICTURES + 21, MOVIE_PICTURES);

    /* The signal off: fade out, then no draw and nothing advances. */
    unit->signal = 0;
    unit->typeUpdate(unit);
    CHECK_INT(unit->actionSub, 4);
    CHECK(unit->draw != 0);
    for (update = 0; update < FADE_FRAMES; update++)
        unit->typeUpdate(unit);
    CHECK_INT(unit->actionSub, 4);
    CHECK(unit->draw != 0);
    unit->typeUpdate(unit);
    CHECK_INT(unit->actionSub, 1);
    CHECK(unit->draw == 0);
    update = work->currentFrame;
    unit->typeUpdate(unit);
    CHECK_INT(work->currentFrame, update);
    CHECK_INT(x1_movie_open_count(), 1);
    monitor_free(unit);
}

/* Direction 2: a picture every second update, and the movie stops on its last picture. The
 * preroll of three pictures happens at the load. */
static void test_once(Reference *reference) {
    MapUnitRecord *unit = monitor_create(MOVIE_RESOURCE, 2, 3);
    XglMovieWork *work;
    int update;
    int pictures = 4; /* decoded by the load */

    if (!unit)
        return;
    unit->typeUpdate(unit);
    work = monitor_movie(unit);
    CHECK(work != 0);
    if (!work)
        return;
    CHECK_INT(work->currentFrame, 4);
    CHECK_INT(unit->unit6003.movie_advance_count, 0);
    CHECK_INT(unit->unit6003.frame_delay, 2);
    CHECK_INT(x1_movie_open_count(), 2);
    monitor_watch(unit);
    unit->signal = 1;
    for (update = 1; update <= 2 * MOVIE_PICTURES; update++) {
        int before = work->currentFrame;

        unit->typeUpdate(unit);
        if (update % 2 == 1) {
            CHECK_INT(work->currentFrame, before);
        } else if (pictures < MOVIE_PICTURES) {
            pictures++;
            if (pictures == 5 || pictures == MOVIE_PICTURES)
                check_picture(reference, pictures - 1, __LINE__);
        }
    }
    /* The update that decoded the last picture got the end from the player: the count
     * stops the movie there, with the last picture shown. */
    CHECK_INT(pictures, MOVIE_PICTURES);
    CHECK_INT(unit->unit6003.movie_advance_count, 1);
    CHECK_INT(work->currentFrame, 0);
    CHECK_INT(unit->unit6003.frame_index, 0);
    check_picture(reference, MOVIE_PICTURES - 1, __LINE__);
    printf("  monitor with direction 2: %d pictures in %d updates, stopped on the last\n", pictures - 4,
           2 * MOVIE_PICTURES);
    monitor_free(unit);
}

/* A sheet: the frame index steps to frame_count, then wraps or stays. */
static void test_sheet_steps(void) {
    MapUnitRecord *unit = monitor_create(0, -3, 0);
    int update;

    if (!unit)
        return;
    /* The stepping only reads the frame type, so a sheet in place of the resource will do. */
    unit->actionSub = 1;
    unit->unit6003.frame_type = 0;
    unit->unit6003.frame_delay = 3;
    unit->unit6003.frame_count = 2;
    unit->signal = 1;
    for (update = 1; update <= 12; update++) {
        unit->typeUpdate(unit);
        CHECK_INT(unit->unit6003.frame_index, (update / 3) % 3);
    }
    unit->unit6003.playback_direction = 3;
    unit->unit6003.frame_index = 0;
    unit->unit6003.frame_timer = 0;
    for (update = 1; update <= 12; update++)
        unit->typeUpdate(unit);
    CHECK_INT(unit->unit6003.frame_index, 2);
    monitor_free(unit);
}

void x1_ControlEntry(void *argument) {
    Reference reference = {0, 0};
    int slot;
    int i;
    (void)argument;
    x1_overlay_load(1);
    x1_GameResourceInit(0, AREA);
    memset(&x1_GameLoopState, 0, offsetof(GameLoopState, restoreKind));

    /* The unit records of the field start free. */
    x1_MAP_initUnit();
    x1_MAP_initUnitSequance();

    /* What ev1020's resource script does first: "loadmovie 0042", then the map. */
    x1_RES_loadFile(-1, RES_TYPE_MOVIE, MOVIE_NUMBER, 0);
    x1_MapChange2(MAP_VOK01);
    CHECK_INT(x1_MapGetNo(), MAP_VOK01);
    slot = -1;
    for (i = 0; i < GAME_RESOURCE_COUNT; i++)
        if (x1_GameResource[i].state == RES_TYPE_MOVIE)
            slot = i;
    CHECK(slot >= 0);
    printf("ev1020's movie in slot %d, map %d\n", slot, x1_MapGetNo());

    reference_open(&reference);
    test_loop(&reference);
    test_once(&reference);
    test_sheet_steps();

    /* The scene's end: the resource table is reset and the movies go with their memory. */
    for (i = 0; i < MAP_UNIT_COUNT; i++)
        x1_MapUnit[i].serial = -1;
    x1_GameResourceInit(0, AREA);
    CHECK_INT(x1_movie_open_count(), 0);
    x1_resource_mem_close();
    if (reference.movie)
        zv_close(reference.movie);
    zrt_coop_request_exit(0);
}

int main(void) {
    const char *pack = getenv("ZOHAR_TEST_PACK");
    ZrContextDesc desc;
    ZGameRunArgs args;
    FILE *probe;

    zrt_float_mode_enter();
    zlog_add_console_sink();
    if (!pack)
        pack = DEFAULT_PACK;
    probe = fopen(pack, "rb");
    if (!probe || !zv_available()) {
        printf("skipped: no game data at %s or no decoding library\n", pack);
        if (probe)
            fclose(probe);
        return 77;
    }
    fclose(probe);
    if (zmem_reserve(ZMEM_DEFAULT_RANGE) != 0) {
        printf("cannot reserve the game memory\n");
        return 1;
    }
    files = zfs_create(2);
    if (!files || zfs_mount_pack(files, pack, 0, 0) != 0) {
        printf("cannot mount %s\n", pack);
        return 1;
    }
    memset(&desc, 0, sizeof(desc));
    context = zr_context_create(&desc);
    if (!context) {
        printf("skipped: no graphics device\n");
        return 77;
    }
    x1_files_set_system(files);
    memset(&args, 0, sizeof(args));
    args.render = context;
    args.files = files;
    x1_frame_session_set(&args);
    zrt_clock_set_mode(ZRT_CLOCK_STEP);

    x1_overlay_init();
    x1_xglCdInitial();
    x1_xglThreadInitial();
    x1_xglThreadRotate();

    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
