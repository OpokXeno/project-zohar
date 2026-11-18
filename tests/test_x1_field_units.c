/* The field units of the group "field" against the converted pack.
 *
 * 1. The one time chart on the disc, c01s42.tch in the script volume data\mtnpack\SCE01042.arc
 *    (documentation/formats/skeletons-and-motion.md, scripting/scenes-and-timecharts.md):
 *    TCH_getInfoID finds each record by its name, TCH_getInfo gives the record with its
 *    curves, the curves lie in the chart, the chart's bytes are not overwritten with
 *    addresses, and the records are stepped with PLAY_checkTCH over the chart's frames.
 * 2. Game() entered in the field scene cf0209 (a corridor with an item box and a door) with
 *    the real script host, the real resource system and the real map, as test_x1_map_objects
 *    does. The door: with the player near it the door opens over its opening frames, stays
 *    open while the player is near, and closes behind the player once the player is gone
 *    (main/init_map_door.c, documentation/game/map-and-units.md). The item-get window of
 *    the events (CreateEvtItemGetTask): it gives the item, opens its window and closes it
 *    on Circle.
 * 3. A jump to the drill map (event 0xA0, documentation/game/minigames/driller-game.md): the
 *    drill unit is set up by InitDrill from the work area its script wrote, a run starts
 *    when the script's hit byte is 1, a set-up places containers with their items, Square
 *    moves the drill along Z, its releases stop it, and the parts follow it.
 *
 * Exit code 77 means that the pack is not there and the test was skipped. */
#include "main/act_1.h"
#include "main/data.h"
#include "main/exm_2.h"
#include "main/fcv2.h"
#include "main/find_native_method.h"
#include "main/game.h"
#include "main/game_loop_state.h"
#include "main/init_drill.h"
#include "main/init_uwamono_sys.h"
#include "main/init_vm.h"
#include "main/jni.h"
#include "main/jthread.h"
#include "main/play.h"
#include "main/res_get_path.h"
#include "main/runtime.h"
#include "main/script.h"
#include "main/xgl_cd.h"
#include "main/xgl_flags.h"
#include "main/xgl_pad.h"
#include "main/xgl_thread.h"
#include "main/xgl_timer0.h"
#include "nml_model_set.h"
#include "main/control_entry.h"
#include "init_vm.h"
#include "jni.h"
#include "res_get_path.h"
#include "tch.h"
#include "x1_files.h"
#include "x1_script_mem.h"
#include "zohar/zdbg.h"
#include "zohar/zfs.h"
#include "zohar/zlog.h"
#include "zohar/zmem.h"
#include "zohar/zrt.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "x1_test_data.h"

#undef printf

#define PACK_PATH X1_TEST_MAIN_PACK
#define SCENE_EVENT 209 /* data\scene\cf0209.txt: a corridor with an item box and a door */
#define DRILL_EVENT 0xA0 /* data\scene\cf0160.txt: the Driller Game */
#define FRAME_LIMIT 2000
#define SETTLE_FRAMES 20 /* frames after the scene's first frame before the checks */
#define DOOR_SERIAL 0x0d
#define ITEM_COLLECTED_FLAG_BASE 0x79EC7

/* The door's phase (MapUnitRecord.actionSub, init_map_door.c). */
enum { DOOR_CLOSED = 0, DOOR_OPENING = 1, DOOR_OPEN = 2, DOOR_CLOSING = 3 };
/* The drill's phase (MapUnitRecord.actionSub, init_drill.c). */
enum { DRILL_POWER_OFF = 0, DRILL_STANDBY = 1, DRILL_Z_MOVE = 2, DRILL_Z_STOP = 3, DRILL_X_MOVE = 4 };
#define DRILL_CONTAINER_FIRST 0x7014
#define DRILL_CONTAINER_COUNT 20
#define DRILL_GAME_RUNNING 0x10000
#define DRILL_HOME_X (-2.9f)
#define DRILL_HOME_Y 4.5f
#define DRILL_HOME_Z (-12.5f)
#define ITEM_WINDOW_FLAG 0x20000 /* GameLoopState.flags while an item window is open */
#define DRILL_PASSPORT 15 /* event item 15 */

extern MapUnitRecord x1_MapUnit[MAP_UNIT_COUNT];
extern Actor x1_actor[ACTOR_COUNT];
extern XglPadRecord x1_PadData[2];
void x1_MAP_updateUnitDoor(MapUnitRecord *unit);
int x1_CreateEvtItemGetTask(int item, int count);
int x1_PLAY_checkTCH(TCHParams *result, PlayTCHCurveSet *curve_set, int stop_after_first, float frame);
PlayTCHCurveSet *x1_TCH_getInfo(void *timeChart, int index);

/* ---- Checks ---- */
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

#define CHECK_NEAR(actual, expected, tolerance)                                                                        \
    do {                                                                                                               \
        double actual_value = (actual);                                                                                \
        double expected_value = (expected);                                                                            \
        checks++;                                                                                                      \
        if (!(fabs(actual_value - expected_value) <= (tolerance))) {                                                   \
            failures++;                                                                                                \
            printf("FAILED line %d: %s is %g, expected %g\n", __LINE__, #actual, actual_value, expected_value);        \
        }                                                                                                              \
    } while (0)

/* ---- Stand-ins ---- */

/* The movie player: a movie ends at once. */
void x1_GameMpeg2Play(char *name, int mode) {
    (void)name;
    (void)mode;
}

/* The capture of the shown picture that the map change fade takes needs a picture. */
void x1_xglRenderDrawFlipPk(void *packet) {
    (void)packet;
}

/* The pad: the buttons the test holds and presses, read at the start of each frame. */
static unsigned short pad_held;
static unsigned short pad_pressed; /* pressed through the next whole frame */
static int pad_press_frames;

static void frame_hook(int hook_stage);

void x1_xglPadFrameRead(void) {}
void x1_xglPadRead(void) {
    XglPadRecord *pad = &x1_PadData[0];

    /* A scene change ends the capture tool (tyaCaptureEnd), which puts back the frame hook
     * it found: none. The test's hook is installed again on every frame. */
    x1_GameLoopState.frame_hook = frame_hook;

    pad->buttons = pad_held | pad_pressed;
    pad->pressed = pad_pressed;
    pad->repeated = pad_pressed;
    pad->released = 0;
}

static void press(unsigned short buttons) {
    pad_pressed = buttons;
    pad_press_frames = 0;
}

/* ---- 1. The time chart ---- */

/* Member `name` of a script resource volume ("FL00": one group, then 16-byte entries of name
 * offset, name length, data offset and data size). Null when it is not there. */
static const unsigned char *volume_member(const unsigned char *volume, size_t size, const char *name, u32 *length) {
    u32 count;
    u32 i;

    if (size < 0x14 || memcmp(volume, "FL00", 4) != 0)
        return 0;
    count = (u32)volume[0x12] | (u32)volume[0x13] << 8;
    for (i = 0; i < count && 0x14 + (i + 1) * 16 <= size; i++) {
        u32 entry[4];

        memcpy(entry, volume + 0x14 + i * 16, sizeof(entry));
        if (entry[0] + entry[1] <= size && entry[2] + entry[3] <= size && entry[1] == strlen(name) &&
            memcmp(volume + entry[0], name, entry[1]) == 0) {
            *length = entry[3];
            return volume + entry[2];
        }
    }
    return 0;
}

/* Writes a little-endian halfword or word into a chart under construction. */
static void put16(unsigned char *at, unsigned int value) {
    at[0] = (unsigned char)value;
    at[1] = (unsigned char)(value >> 8);
}

static void put32(unsigned char *at, u32 value) {
    memcpy(at, &value, sizeof(value));
}

/* A spline key of an FCV2 curve: type 3, the frame, the value. */
static void put_key(unsigned char *at, int frame, float value) {
    put16(at, 3);
    put16(at + 2, (unsigned int)frame);
    memcpy(at + 4, &value, sizeof(value));
}

/* The frames of 0..300 at which a record reports a key, as a bit set of frame / 15. */
static unsigned int key_frames(PlayTCHCurveSet *set) {
    unsigned int found = 0;

    for (int frame = 0; frame <= 300; frame++) {
        TCHParams params;

        memset(&params, 0, sizeof(params));
        if (x1_PLAY_checkTCH(&params, set, 0, (float)frame / 30.0f)) {
            if (frame % 15 == 0)
                found |= 1u << (frame / 15);
            else
                found |= 0x80000000u;
        }
    }
    return found;
}

/*
 * The time chart on the disc, c01s42.tch, has no records. The chart that the records are
 * checked with is built in the documented layout: two records, "voice" with one spline
 * curve keyed at frames 30, 60 and 90, and "camera" with a spline curve keyed at frame 15
 * and a constant curve.
 */
static void test_time_chart(void) {
    const char *path = "data\\mtnpack\\SCE01042.arc";
    int file_size = x1_xglCdGetFileSize(path);
    unsigned char *packed;
    const unsigned char *member;
    unsigned char *copy;
    unsigned char before[0x88];
    TimeChart *chart;
    PlayTCHCurveSet *set;
    u32 length = 0;

    /* The chart of the disc. */
    printf("time chart: %s has %d bytes\n", path, file_size);
    CHECK(file_size > 16);
    if (file_size <= 16)
        return;
    packed = calloc(1, ((size_t)file_size + 0x7ff) & ~(size_t)0x7ff);
    x1_xglCdReadFile(path, packed, 0, 0);
    CHECK(memcmp(packed, "FL00", 4) == 0);
    member = volume_member(packed, (size_t)file_size, "c01s42.tch", &length);
    CHECK(member != 0 && length >= 0x20);
    if (member != 0 && length >= 0x20) {
        /* In the game the chart is part of the script's volume in the game memory. */
        copy = x1_script_image_alloc(length, "test time chart");
        CHECK(copy != 0);
        if (copy != 0) {
            memcpy(copy, member, length);
            chart = (TimeChart *)copy;
            printf("time chart: c01s42.tch, %u bytes, %d records\n", length, chart->recordCount);
            CHECK(memcmp(copy, "TCH", 3) == 0);
            CHECK_INT(chart->recordCount, 0);
            CHECK_INT(x1_TCH_getInfoID(chart, "voice", -1), -1);
            CHECK(x1_TCH_getInfo(chart, 0) == 0);
            CHECK_INT(chart->relocated, 1);
        }
    }
    free(packed);

    /* A chart with records. */
    copy = x1_script_image_alloc(sizeof(before), "test time chart");
    CHECK(copy != 0);
    if (copy == 0)
        return;
    memset(copy, 0, sizeof(before));
    memcpy(copy, "TCH", 3);
    put16(copy + 0x04, 2);
    /* Record 0 at 0x20: one curve. */
    put16(copy + 0x20, 1);
    put32(copy + 0x24, 0x40);
    put32(copy + 0x28, 0x50);
    /* Record 1 at 0x2c: two curves. */
    put16(copy + 0x2c, 2);
    put32(copy + 0x30, 0x48);
    put32(copy + 0x34, 0x70);
    put32(copy + 0x38, 0x80);
    memcpy(copy + 0x40, "voice", 6);
    memcpy(copy + 0x48, "camera", 7);
    /* Curve A: three spline keys. */
    put16(copy + 0x50, 3);
    put16(copy + 0x52, 3);
    put_key(copy + 0x54, 30, 1.0f);
    put_key(copy + 0x5c, 60, 2.0f);
    put_key(copy + 0x64, 90, 3.0f);
    /* Curve B: one spline key. */
    put16(copy + 0x70, 1);
    put16(copy + 0x72, 3);
    put_key(copy + 0x74, 15, 5.0f);
    /* Curve C: a constant. */
    put16(copy + 0x80, 0);
    put16(copy + 0x82, 1);
    {
        float constant = 7.0f;
        memcpy(copy + 0x84, &constant, sizeof(constant));
    }
    memcpy(before, copy, sizeof(before));
    chart = (TimeChart *)copy;

    CHECK_INT(x1_TCH_getInfoID(chart, "voice", -1), 0);
    CHECK_INT(x1_TCH_getInfoID(chart, "camera", -1), 1);
    CHECK_INT(x1_TCH_getInfoID(chart, "cam", 3), 1);
    CHECK_INT(x1_TCH_getInfoID(chart, "light", -1), -1);
    CHECK(x1_TCH_getInfo(chart, 2) == 0);
    CHECK(x1_TCH_getInfo(chart, -1) == 0);

    set = x1_TCH_getInfo(chart, 0);
    CHECK(set != 0);
    if (set != 0) {
        unsigned int keys;

        CHECK_INT(set->count, 1);
        CHECK((unsigned char *)set->curves[0] == copy + 0x50);
        keys = key_frames(set);
        printf("time chart: record \"voice\" reports keys %#x\n", keys);
        CHECK_INT(keys, (1u << 2) | (1u << 4) | (1u << 6));
    }
    set = x1_TCH_getInfo(chart, 1);
    CHECK(set != 0);
    if (set != 0) {
        TCHParams params;
        unsigned int keys;

        CHECK_INT(set->count, 2);
        CHECK((unsigned char *)set->curves[0] == copy + 0x70);
        CHECK((unsigned char *)set->curves[1] == copy + 0x80);
        keys = key_frames(set);
        printf("time chart: record \"camera\" reports keys %#x\n", keys);
        CHECK_INT(keys, 1u << 1);
        /* At its key the record gives the curve and its value, the first curve is taken
         * when asked for it. */
        memset(&params, 0, sizeof(params));
        CHECK_INT(x1_PLAY_checkTCH(&params, set, 0, 0.5f), 1);
        CHECK_INT(params.curveIndex, 0);
        CHECK_NEAR(params.value, 5.0, 1e-6);
        memset(&params, 0, sizeof(params));
        CHECK_INT(x1_PLAY_checkTCH(&params, set, 0, 3.0f), 0);
        CHECK_INT(params.curveIndex, 1);
        CHECK_NEAR(params.value, 7.0, 1e-6);
        CHECK_INT(x1_PLAY_checkTCH(&params, set, 1, 3.0f), 1);
    }

    /* The chart keeps its offsets: only the read mark changes. */
    CHECK_INT(chart->relocated, 1);
    before[3] = 1;
    CHECK(memcmp(copy, before, sizeof(before)) == 0);
    CHECK(x1_TCH_getInfo(chart, 0) == x1_TCH_getInfo(chart, 0));
    /* A chart read again at the same place is read again. */
    chart->relocated = 0;
    CHECK(x1_TCH_getInfo(chart, 1) != 0);
    CHECK_INT(chart->relocated, 1);
}

/* ---- Calling a native of the library ---- */
static JThread *caller;
static VMSlot slots[8];

/* ---- 2. and 3., run from the frame hook ---- */
static int frames;
static int scene_frames;
static int drill_frames;
static int stage;
static int stage_frame;
static int done;
static MapUnitRecord *door;
static int door_phases_seen;
static float door_rest_x;
static float door_rest_z;
static float door_open_offset;
static int item_task_frame = -1;
static int item_before;
static int item_window_seen;
static MapUnitRecord *drill;

static int find_unit(int serial) {
    for (int i = 0; i < MAP_UNIT_COUNT; i++) {
        if (x1_MapUnit[i].serial == serial && (x1_MapUnit[i].flags & MAP_UNIT_ACTIVE))
            return i;
    }
    return -1;
}

static float door_rest_y;

/* How far the door's part has moved from its closed place. */
static float door_model_offset(void) {
    float x = door->basis[3][0] - door_rest_x;
    float y = door->basis[3][1] - door_rest_y;
    float z = door->basis[3][2] - door_rest_z;

    return sqrtf(x * x + y * y + z * z);
}

/* Puts the player at a distance from the door along the door's own Z axis, facing it. */
static void player_at_door(float distance) {
    Actor *player = x1_GameLoopState.controlled_actor;

    player->position.x = door->doorPosition.x + distance * door->basis[2][0];
    player->position.y = door->doorPosition.y;
    player->position.z = door->doorPosition.z + distance * door->basis[2][2];
    player->rotation.y =
        atan2f(door->doorPosition.x - player->position.x, door->doorPosition.z - player->position.z);
}

static int containers(void) {
    int count = 0;

    for (int i = 0; i < MAP_UNIT_COUNT; i++) {
        if ((u16)(x1_MapUnit[i].serial - DRILL_CONTAINER_FIRST) < DRILL_CONTAINER_COUNT &&
            x1_MapUnit[i].update != 0)
            count++;
    }
    return count;
}

/* The field scene: the door, then the item window. */
static void field_frame(void) {
    int door_index;
    const UwamonoWork *work;

    switch (stage) {
    case 0:
        if (scene_frames < SETTLE_FRAMES)
            return;
        door_index = find_unit(DOOR_SERIAL);
        CHECK(door_index >= 0);
        if (door_index < 0) {
            stage = 3;
            return;
        }
        door = &x1_MapUnit[door_index];
        work = &door->uwamono;
        printf("door: unit %d type %d door type %d motion %d frames %d trigger %.2f travel %.2f phase %d at %.2f %.2f "
               "%.2f\n",
               door_index, work->type, work->doorType, work->doorMotion, work->doorOpenFrames, work->triggerDistance,
               work->travelDistance, door->actionSub, door->doorPosition.x, door->doorPosition.y,
               door->doorPosition.z);
        CHECK(door->update == x1_MAP_updateUnitDoor);
        CHECK_INT(work->type, UWAMONO_TYPE_DOOR);
        CHECK(work->doorOpenFrames > 0);
        door_rest_x = door->basis[3][0];
        door_rest_y = door->basis[3][1];
        door_rest_z = door->basis[3][2];
        /* Far from the door: it stays closed. */
        player_at_door(work->triggerDistance + 3.0f);
        stage = 1;
        stage_frame = frames;
        return;
    case 1:
        player_at_door(door->uwamono.triggerDistance + 3.0f);
        if (frames - stage_frame < 10)
            return;
        CHECK_INT(door->actionSub, DOOR_CLOSED);
        CHECK_NEAR(door_model_offset(), 0.0, 1e-4);
        stage = 2;
        stage_frame = frames;
        door_phases_seen = 0;
        return;
    case 2:
        /* Near the door: it opens over its opening frames and stays open. A switch door
         * (type 4) opens when the player faces it and presses Circle. */
        player_at_door(door->uwamono.triggerDistance * 0.5f);
        if (frames == stage_frame + 1 && door->uwamono.doorType == 4)
            press(PAD_CIRCLE);
        door_phases_seen |= 1 << door->actionSub;
        if (frames - stage_frame == door->uwamono.doorOpenFrames + 30) {
            printf("door near: phase %d, phases seen %#x, model moved %.3f\n", door->actionSub, door_phases_seen,
                   door_model_offset());
            CHECK_INT(door->actionSub, DOOR_OPEN);
            CHECK(door_phases_seen & (1 << DOOR_OPENING));
            door_open_offset = door_model_offset();
            if (door->uwamono.doorMotion != 0)
                CHECK(door_open_offset > 0.1f);
            stage = 4;
            stage_frame = frames;
            door_phases_seen = 0;
        }
        return;
    case 4:
        /* The player has gone through: the door closes behind. */
        player_at_door(-(door->uwamono.triggerDistance + 3.0f));
        door_phases_seen |= 1 << door->actionSub;
        if (frames - stage_frame == door->uwamono.doorOpenFrames + 60) {
            printf("door behind: phase %d, phases seen %#x, model moved %.3f\n", door->actionSub, door_phases_seen,
                   door_model_offset());
            CHECK_INT(door->actionSub, DOOR_CLOSED);
            CHECK(door_phases_seen & (1 << DOOR_CLOSING));
            CHECK_NEAR(door_model_offset(), 0.0, 1e-3);
            stage = 3;
            stage_frame = frames;
        }
        return;
    case 3:
        /* The item-get window of the events. */
        item_before = x1_dataBoxChk(ITEM_CATEGORY_EVENT, DRILL_PASSPORT);
        CHECK_INT(x1_CreateEvtItemGetTask(ITEM_CATEGORY_EVENT, DRILL_PASSPORT), 1);
        CHECK_INT(x1_dataBoxChk(ITEM_CATEGORY_EVENT, DRILL_PASSPORT), item_before + 1);
        CHECK(x1_GameLoopState.flags & ITEM_WINDOW_FLAG);
        item_task_frame = frames;
        stage = 5;
        return;
    case 5:
        if (x1_GameLoopState.flags & ITEM_WINDOW_FLAG)
            item_window_seen++;
        if (frames - item_task_frame == 40) {
            /* The window waits for the player. */
            CHECK(x1_GameLoopState.flags & ITEM_WINDOW_FLAG);
            press(PAD_CIRCLE);
        }
        if (frames - item_task_frame == 80) {
            printf("item window: open for %d frames, flags %#x\n", item_window_seen, x1_GameLoopState.flags);
            CHECK(!(x1_GameLoopState.flags & ITEM_WINDOW_FLAG));
            CHECK(item_window_seen >= 40);
            /* To the drill map, as the main menu does after the Drill Passport. */
            if (caller == 0)
                caller = x1_JNI_createThread(JTHREAD_KIND_DEFAULT, 4, 64);
            slots[0].i = DRILL_EVENT;
            slots[1].i = 1;
            x1_Java_xeno_util_Runtime_jumpCF__II(caller, slots, slots);
            stage = 10;
        }
        return;
    default: return;
    }
}

/* The drill map. */
static void drill_frame(void) {
    DrillWork *work;
    int i;

    switch (stage) {
    case 10:
        if (drill_frames < SETTLE_FRAMES)
            return;
        for (i = 0; i < MAP_UNIT_COUNT; i++) {
            if (x1_MapUnit[i].update == x1_MAP_updateUnitDrill)
                drill = &x1_MapUnit[i];
        }
        CHECK(drill != 0);
        if (drill == 0) {
            done = 1;
            return;
        }
        work = &drill->drill;
        printf("drill: unit %d serial %d parts %d %d %d %d phase %d at %.2f %.2f %.2f, %d containers, speeds x %.3f z "
               "%.3f fall %.3f, limit %d, flags %#x\n",
               drill->slot, drill->serial, work->partIndexA, work->partIndexB, work->partIndexC, work->partIndexD,
               drill->actionSub, drill->position.x, drill->position.y, drill->position.z, containers(), work->xSpeed,
               work->zSpeed, work->fallSpeed, work->returnLimit, work->flags);
        CHECK_INT(work->type, UWAMONO_TYPE_DRILL);
        CHECK_INT(drill->actionSub, DRILL_POWER_OFF);
        CHECK_NEAR(drill->position.x, DRILL_HOME_X, 1e-6);
        CHECK_NEAR(drill->position.y, DRILL_HOME_Y, 1e-6);
        CHECK_NEAR(drill->position.z, DRILL_HOME_Z, 1e-6);
        CHECK(drill->effectCf[0] != 0 && drill->drill_z_effect != 0);
        CHECK_NEAR(drill->basis[3][2], DRILL_HOME_Z, 1e-6);
        /* A set-up of the containers, as the script asks for one. */
        work->containerCount = 8;
        work->resetRequest = 1;
        stage = 11;
        stage_frame = frames;
        return;
    case 11:
        work = &drill->drill;
        if (frames - stage_frame < 2)
            return;
        printf("drill: %d containers after a set-up of %d\n", containers(), work->containerCount);
        CHECK_INT(work->resetRequest, 0);
        CHECK(containers() > 0 && containers() <= 8);
        for (i = 0; i < MAP_UNIT_COUNT; i++) {
            const MapUnitRecord *unit = &x1_MapUnit[i];

            if ((u16)(unit->serial - DRILL_CONTAINER_FIRST) < DRILL_CONTAINER_COUNT && unit->update != 0) {
                /* In the area the drill reaches, with the size of its kind. */
                CHECK(unit->position.x >= -1.5f && unit->position.x <= 3.5f);
                CHECK(unit->position.z >= -23.3f && unit->position.z <= -12.3f);
                CHECK_NEAR(unit->dimensions.x, x1_container[unit->serial - DRILL_CONTAINER_FIRST].dimensions.x, 1e-6);
                if (unit->uwamono.linkUnit >= 0 && unit->uwamono.linkUnit < MAP_UNIT_COUNT) {
                    const MapUnitRecord *item = &x1_MapUnit[unit->uwamono.linkUnit];

                    printf("  container %#x at %.2f %.2f %.2f holds item %d\n", (unsigned)(u16)unit->serial,
                           unit->position.x, unit->position.y, unit->position.z, item->uwamono.itemNo);
                    CHECK_INT(item->uwamono.type, UWAMONO_TYPE_ITEM_SYMBOL);
                    CHECK(item->uwamono.itemNo >= 501 && item->uwamono.itemNo <= 545);
                }
            }
        }
        /* The script starts a run. */
        work->hit = 1;
        work->flags |= 1; /* the timer is shown */
        work->frameLimit = 30 * 60;
        stage = 12;
        stage_frame = frames;
        return;
    case 12:
        work = &drill->drill;
        if (frames - stage_frame < 2)
            return;
        CHECK_INT(drill->actionSub, DRILL_STANDBY);
        CHECK(x1_GameLoopState.flags & DRILL_GAME_RUNNING);
        CHECK_INT(work->returnCount, 1);
        /* Square starts the Z move, holding it moves the drill. */
        press(PAD_SQUARE);
        pad_held = PAD_SQUARE;
        stage = 13;
        stage_frame = frames;
        return;
    case 13:
        work = &drill->drill;
        if (frames - stage_frame < 12)
            return;
        printf("drill: phase %d at z %.3f after Square held, frame count %d\n", drill->actionSub, drill->position.z,
               work->frameCount);
        CHECK_INT(drill->actionSub, DRILL_Z_MOVE);
        CHECK(drill->position.z < DRILL_HOME_Z - 5.0f * work->zSpeed);
        CHECK_NEAR(drill->basis[3][2], drill->position.z, 1e-6);
        CHECK(work->frameCount > 10);
        pad_held = 0;
        stage = 14;
        stage_frame = frames;
        return;
    case 14:
        if (frames - stage_frame < 3)
            return;
        CHECK_INT(drill->actionSub, DRILL_Z_STOP);
        done = 1;
        return;
    default: return;
    }
}

static void end_of_frame(void) {
    frames++;
    if (pad_pressed != 0 && ++pad_press_frames > 1)
        pad_pressed = 0;
    if (frames % 100 == 0)
        printf("frame %d: event %#x, map %p, stage %d\n", frames, x1_GameLoopState.current_event_id,
               (void *)x1_GameLoopState.map, stage);
    if (x1_GameLoopState.current_event_id == SCENE_EVENT && x1_GameLoopState.map != 0) {
        scene_frames++;
        field_frame();
    } else if (x1_GameLoopState.current_event_id == DRILL_EVENT && x1_GameLoopState.map != 0) {
        drill_frames++;
        drill_frame();
    }
    if (done || frames >= FRAME_LIMIT)
        x1_GameLoopState.flags |= GAME_FLAG_QUIT;
}

static void frame_hook(int hook_stage) {
    if (hook_stage == GAME_HOOK_FRAME_END)
        end_of_frame();
}

/* GameRadarInit runs after Game() has cleared the frame hook: the test installs its own. */
void x1_GameRadarInit(void) {
    x1_GameLoopState.frame_hook = frame_hook;
}

/* ---- The test ---- */
static int reports[3];

static bool on_assert(void *user, int kind, const char *file, int line, const char *text) {
    (void)user;
    (void)file;
    (void)line;
    if (kind >= 0 && kind < 3)
        reports[kind]++;
    printf("report %d: %s\n", kind, text);
    return true;
}

void x1_overlay_load(int overlay);
void x1_InitializeSystem(void);

void x1_ControlEntry(void *argument) {
    (void)argument;
    test_time_chart();

    memset(&x1_GameLoopState, 0, sizeof(x1_GameLoopState));
    x1_GameLoopState.current_event_id = SCENE_EVENT;
    x1_GameLoopState.kindDetail = 0;
    x1_overlay_load(1);
    x1_Game();

    printf("frames run: %d, %d in the field scene, %d on the drill map, stage %d\n", frames, scene_frames,
           drill_frames, stage);
    CHECK(done);
    printf("reports: %d invariant, %d limit, %d original bug\n", reports[0], reports[1], reports[2]);
    CHECK_INT(reports[0], 0);
    zrt_coop_request_exit(0);
}

/* The render and studio threads have nothing to do without a picture. The render thread
 * reads the pad once a frame, as the game's does. */
void x1_xglRenderEntry(void *argument) {
    (void)argument;
    for (;;) {
        x1_xglPadRead();
        x1_xglSleep();
    }
}

void x1_xglStudioEntry(void *argument) {
    (void)argument;
    for (;;)
        x1_xglSleep();
}

static ZpkPack *pack;
static ZfsSystem *files;

int main(void) {
    FILE *probe_file = fopen(PACK_PATH, "rb");
    setvbuf(stdout, 0, _IONBF, 0);
    if (!probe_file) {
        printf("skipped: %s does not exist\n", PACK_PATH);
        return 77;
    }
    fclose(probe_file);
    zrt_float_mode_enter();
    if (zmem_reserve(ZMEM_DEFAULT_RANGE) != 0) {
        printf("cannot reserve the game range\n");
        return 1;
    }
    zdbg_set_assert_handler(on_assert, 0);
    files = zfs_create(2);
    if (!files || zfs_mount_pack(files, PACK_PATH, 0, &pack) != 0) {
        printf("cannot mount %s\n", PACK_PATH);
        return 1;
    }
    x1_files_set_system(files);
    /* The work area and the subsystems, as the boot of the game sets them up. */
    x1_InitializeSystem();
    x1_xglThreadInitial();
    x1_xglThreadRotate();
    x1_script_mem_close();
    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
