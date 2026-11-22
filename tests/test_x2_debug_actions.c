/* The tester actions that Episode II shares with Episode I's debug overlay (x2_debug_actions.h and
 * x2_debug_tester.h), without a window and without the game's data. The game's code is linked in as it is in the
 * program, and the field is stood in for: the program says a play session runs, and the records the gate reads
 * are set as a field that the player controls.
 *
 * Checked:
 *   - every action of the two files is declared, a request with fitting values is taken and one with a value out
 *     of range or a word that is not a choice is refused
 *   - the actions that touch plain records run at the gate or between two frames and are read back: the flag area
 *     (kept and put back), the way back of a travel, the map colour, the fog, the clear colour, the light sets, the
 *     winds, the hold of the look (written again by the gate) and its restore, the text of the look, the world layers
 *   - an action that needs the field's gate waits while the field does not take requests
 *   - every interface sentence the two files name has its English and its Spanish text
 * The actions that read the game's party and item records (hit points, experience, learning, equipment, the
 * movie and the voice) need the game's data: the hidden runs check those (docs/x2/debug-tools.md). */
#include "x2_boot.h"
#include "x2_debug_actions.h"
#include "x2_debug_data.h"
#include "x2_debug_places.h"
#include "x2_debug_tester.h"
#include "x2_files.h"
#include "x2_debug_world.h"
#include "main/game_data.h"
#include "main/xgl_flags.h"
#include "main/xgl_render.h"

#include "zohar/zdbg.h"
#include "zohar/zdbg_content.h"
#include "zohar/zdbg_world.h"
#include "zohar/zfs.h"
#include "zohar/zstr.h"

#include <stdio.h>
#include <sys/stat.h>
#include <stdlib.h>
#include <string.h>

#undef printf

#ifndef SOURCE_DIR
#define SOURCE_DIR "."
#endif

/* The program says a play session runs: the tests link with the first definition winning. */
int x2_boot_in_game(void) {
    return 1;
}

extern int x2_uwamonoCurrentIndex;

static int failures;
static int checks;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        checks++;                                                                                                      \
        if (!(condition)) {                                                                                            \
            failures++;                                                                                                \
            printf("FAIL line %d: %s\n", __LINE__, #condition);                                                        \
        }                                                                                                              \
    } while (0)

static char *read_file(const char *path) {
    FILE *file = fopen(path, "rb");
    char *data;
    long size;

    if (!file)
        return 0;
    fseek(file, 0, SEEK_END);
    size = ftell(file);
    fseek(file, 0, SEEK_SET);
    data = malloc((size_t)size + 1);
    if (data && fread(data, 1, (size_t)size, file) != (size_t)size) {
        free(data);
        data = 0;
    }
    if (data)
        data[size] = 0;
    fclose(file);
    return data;
}

/* The field as it is while the player is in control. */
static void field_in_control(void) {
    x2_gameWork.encounterReaction = -1;
    x2_gameWork.nextMap = -1;
    x2_gameWork.control = 0;
    x2_uwamonoCurrentIndex = 0;
}

static int submit(const char *line) {
    char error[256] = "";

    return zdbg_action_submit(line, ZDBG_FROM_COMMAND_LINE, error, sizeof(error));
}

/* Queues a request, runs the safe point and gives the newest record. Returns the record's status. */
static int run_at(ZdbgSafePoint point, const char *line, char *result, size_t size) {
    ZdbgActionRecord record;
    int count;

    if (submit(line) != Z_OK) {
        printf("request '%s' refused\n", line);
        failures++;
        return Z_ERROR_INVALID_ARGUMENT;
    }
    if (point == ZDBG_AT_GAME_GATE)
        x2_debug_gate();
    else
        zdbg_actions_run_pending(point);
    count = zdbg_action_record_count();
    if (count == 0 || !zdbg_action_record(count - 1, &record)) {
        result[0] = 0;
        return Z_ERROR_NOT_FOUND;
    }
    snprintf(result, size, "%s", record.result);
    return record.status;
}

static void gate_reset(void) {
    zdbg_actions_cancel_pending();
    field_in_control();
}

static void test_requests(void) {
    static const char *const good[] = {
        "x2.hp id=1 hp=10 ep=5",       "x2.experience id=2 amount=100",       "x2.learn id=3 kind=skill value=4",
        "x2.learn id=3 kind=tree value=17", "x2.set_ability id=1 slot=2 entry=-1", "x2.equip_accessory id=12 slot=3 item=0",
        "x2.movie name=s010100",       "x2.sound_voice name=cfevent/a volume=-1", "x2.flags_copy keep=0",
        "x2.travel_back",              "x2.display actors=1 objects=0 entries=0 camera=0",
        "x2.light set=15 kind=fourth r=255 g=0 b=0 dx=1 dy=2 dz=3",
        "x2.map_color r=2550 g=0 b=0", "x2.clear_color r=1 g=2 b=3",          "x2.fog near=1 far=2 min=0 max=100 r=1 g=2 b=3",
        "x2.wind kind=point index=3 on=0 speed=-5 dx=0 dy=0 dz=0 global=0", "x2.light_hold on=0",
        "x2.light_restore",            "x2.light_text form=script"};
    static const char *const bad[] = {
        "x2.hp id=16",                      "x2.hp id=0",                       "x2.experience id=1 amount=0",
        "x2.learn id=11 kind=skill value=1", "x2.learn id=1 kind=skill value=105",
        "x2.set_ability id=1 slot=5 entry=0", "x2.set_ability id=1 slot=1 entry=119", "x2.equip_accessory id=10 slot=1 item=1",
        "x2.equip_accessory id=11 slot=4 item=1", "x2.equip_accessory id=11 slot=1 item=255", "x2.sound_voice name=a volume=128",
        "x2.light set=16",                  "x2.light dx=101",
        "x2.map_color r=2551",              "x2.clear_color b=256",             "x2.wind index=4"};
    size_t i;

    for (i = 0; i < sizeof(good) / sizeof(good[0]); i++) {
        CHECK(submit(good[i]) == Z_OK);
        zdbg_actions_cancel_pending();
    }
    for (i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        if (submit(bad[i]) == Z_OK)
            printf("accepted: %s\n", bad[i]);
        CHECK(submit(bad[i]) != Z_OK);
        zdbg_actions_cancel_pending();
    }
}

/* A word that is not one of the choices is refused when the action runs (the choices may depend on the game). */
static void test_bad_choices(void) {
    static const char *const bad[] = {"x2.light kind=ambient2", "x2.wind kind=circular", "x2.light_text form=other",
                                      "x2.learn id=1 kind=nothing value=1"};
    char result[256];
    size_t i;

    gate_reset();
    for (i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        const int gate = strncmp(bad[i], "x2.learn", 8) == 0;

        CHECK(run_at(gate ? ZDBG_AT_GAME_GATE : ZDBG_AT_ANY_FRAME, bad[i], result, sizeof(result)) != Z_OK);
        CHECK(strstr(result, "choices") != 0);
        gate_reset();
    }
}

static void test_gate_waits(void) {
    char result[256];

    gate_reset();
    x2_gameWork.nextMap = 7002;
    CHECK(x2_debug_gate_wait_reason() != 0);
    /* Without @ready a request that cannot run now is refused with the reason, with it the request waits. */
    CHECK(run_at(ZDBG_AT_GAME_GATE, "x2.event_flag index=0 value=0", result, sizeof(result)) != Z_OK);
    CHECK(strstr(result, "leaving") != 0);
    CHECK(submit("@ready x2.event_flag index=0 value=0") == Z_OK);
    x2_debug_gate();
    CHECK(zdbg_actions_pending_count() == 1); /* it waits while the field leaves for another place */
    x2_gameWork.nextMap = -1;
    x2_debug_gate();
    CHECK(zdbg_actions_pending_count() == 0);
    gate_reset();
}

static void test_flags_and_travel(void) {
    char result[256];

    gate_reset();
    x2_xglFlagsSet(100, 4, 5);
    CHECK(run_at(ZDBG_AT_GAME_GATE, "x2.flags_copy keep=0", result, sizeof(result)) == Z_ERROR_NOT_FOUND);
    CHECK(strstr(result, "No copy") != 0);
    gate_reset();
    CHECK(run_at(ZDBG_AT_GAME_GATE, "x2.flags_copy keep=1", result, sizeof(result)) == Z_OK);
    CHECK(strstr(result, "kept") != 0);
    x2_xglFlagsSet(100, 4, 9);
    CHECK(x2_xglFlagsGet(100, 4) == 9);
    gate_reset();
    CHECK(run_at(ZDBG_AT_GAME_GATE, "x2.flags_copy keep=0", result, sizeof(result)) == Z_OK);
    CHECK(x2_xglFlagsGet(100, 4) == 5);

    /* The way back of a travel: the place the travel leaves and the entry key it was entered by. */
    gate_reset();
    CHECK(run_at(ZDBG_AT_GAME_GATE, "x2.travel_back", result, sizeof(result)) == Z_ERROR_NOT_FOUND);
    gate_reset();
    x2_gameWork.mapId = 7005;
    x2_gameWork.entryKey = 4;
    CHECK(run_at(ZDBG_AT_GAME_GATE, "x2.travel map=7006 entry=2", result, sizeof(result)) == Z_OK);
    CHECK(x2_gameWork.nextMap == 7006 && x2_gameWork.entryKey == 2);
    gate_reset();
    x2_gameWork.mapId = 7006;
    CHECK(run_at(ZDBG_AT_GAME_GATE, "x2.travel_back", result, sizeof(result)) == Z_OK);
    CHECK(x2_gameWork.nextMap == 7005 && x2_gameWork.entryKey == 4);
    CHECK(strstr(result, "7005") != 0);
    gate_reset();
}

/* The places of the data: a travel to a number that has no place script is refused, and the list holds the ones that
 * have one. The data is a folder with the script files of two places. */
static void test_places(void) {
    char folder[] = "/tmp/zohar_x2_places_XXXXXX";
    char path[96], result[256];
    ZdbgChoice choices[16];
    ZfsSystem *fs;
    FILE *file;
    int count, i;

    CHECK(mkdtemp(folder) != 0);
    snprintf(path, sizeof(path), "%s/cf", folder);
    CHECK(mkdir(path, 0700) == 0);
    for (i = 0; i < 2; i++) {
        snprintf(path, sizeof(path), "%s/cf/sc%04d.sb", folder, i ? 1020 : 1010);
        file = fopen(path, "wb");
        CHECK(file != 0);
        if (file) {
            fputs("SB  ", file);
            fclose(file);
        }
    }
    fs = zfs_create(0);
    CHECK(fs != 0 && zfs_mount_folder(fs, folder, 0, ZFS_FOLDER_SLASHES) == Z_OK);
    x2_files_set_system(fs);
    CHECK(x2_boot_place_exists(1010) && x2_boot_place_exists(1020));
    CHECK(!x2_boot_place_exists(7004) && !x2_boot_place_exists(-1) && !x2_boot_place_exists(10000));
    count = x2_debug_place_choices(choices, 16);
    CHECK(count == 2 && choices[0].value == 1010 && choices[1].value == 1020);
    gate_reset();
    x2_gameWork.nextMap = -1;
    CHECK(run_at(ZDBG_AT_GAME_GATE, "x2.travel map=7004 entry=-1", result, sizeof(result)) == Z_ERROR_NOT_FOUND);
    CHECK(strstr(result, "7004 does not exist") != 0);
    CHECK(x2_gameWork.nextMap == -1);
    gate_reset();
    CHECK(run_at(ZDBG_AT_GAME_GATE, "x2.travel map=1020 entry=-1", result, sizeof(result)) == Z_OK);
    CHECK(x2_gameWork.nextMap == 1020);
    gate_reset();
    x2_gameWork.nextMap = -1;
    x2_files_set_system(0);
    zfs_destroy(fs);
    snprintf(path, sizeof(path), "rm -r %s", folder);
    CHECK(system(path) == 0);
}

static unsigned clear_color(void) {
    return (unsigned)x2_ClearEnv.value.color_r | (unsigned)x2_ClearEnv.value.color_g << 8 |
           (unsigned)x2_ClearEnv.value.color_b << 16;
}

static void test_look(void) {
    char result[256];
    unsigned held = 0;
    const float map_before = x2_gameWork.mapColor.x;
    const unsigned clear_before = clear_color();
    const float fog_near = x2_gameWork.fogDist.x;

    gate_reset();
    CHECK(x2_debug_light_state(&held) == 0 && held == 0);
    CHECK(run_at(ZDBG_AT_ANY_FRAME, "x2.light_restore", result, sizeof(result)) == Z_OK);
    CHECK(strstr(result, "Nothing was changed") != 0);

    CHECK(run_at(ZDBG_AT_ANY_FRAME, "x2.map_color r=510 g=255 b=0", result, sizeof(result)) == Z_OK);
    CHECK(x2_gameWork.mapColor.x == 2.0f && x2_gameWork.mapColor.y == 1.0f && x2_gameWork.mapColor.z == 0.0f);
    CHECK(run_at(ZDBG_AT_ANY_FRAME, "x2.fog near=100 far=3000 min=5 max=90 r=10 g=20 b=30", result, sizeof(result)) == Z_OK);
    CHECK(x2_gameWork.fogDist.x == 1.0f && x2_gameWork.fogDist.y == 30.0f && x2_gameWork.fogColor.z == 30.0f);
    CHECK(run_at(ZDBG_AT_ANY_FRAME, "x2.fog near=0 far=0 min=0 max=0 r=0 g=0 b=0", result, sizeof(result)) == Z_OK);
    CHECK(strstr(result, "off") != 0);
    CHECK(run_at(ZDBG_AT_ANY_FRAME, "x2.clear_color r=10 g=20 b=30", result, sizeof(result)) == Z_OK);
    CHECK(clear_color() == (10u | 20u << 8 | 30u << 16));
    CHECK(run_at(ZDBG_AT_ANY_FRAME, "x2.light set=3 kind=light2 r=128 g=64 b=0 dx=0 dy=-100 dz=0", result, sizeof(result)) ==
          Z_OK);
    CHECK(x2_gameWork.lights.color[3][1][0] == 0.5f && x2_gameWork.lights.color[3][1][1] == 0.25f);
    CHECK(x2_gameWork.lights.direction[3][1][1] == -1.0f && x2_gameWork.lights.direction[3][1][3] == 1.0f);
    CHECK(run_at(ZDBG_AT_ANY_FRAME, "x2.light set=3 kind=fourth r=0 g=0 b=0 dx=0 dy=0 dz=0", result, sizeof(result)) == Z_OK);
    CHECK(x2_gameWork.lights.type4Direction[3][3] == 0.0f && x2_gameWork.lights.type4Value[3] == 0.2f);
    CHECK(run_at(ZDBG_AT_ANY_FRAME, "x2.wind kind=directional index=1 on=1 speed=250 dx=100 dy=0 dz=0 global=1", result,
                 sizeof(result)) == Z_OK);
    CHECK(strstr(result, "directional wind 1 is on") != 0);
    CHECK(x2_debug_light_state(&held) != 0);

    /* The text of the look names what was changed, and the hold writes it again. */
    CHECK(run_at(ZDBG_AT_ANY_FRAME, "x2.light_text form=actions", result, sizeof(result)) == Z_OK);
    CHECK(run_at(ZDBG_AT_ANY_FRAME, "x2.light_hold on=1", result, sizeof(result)) == Z_OK);
    CHECK(strstr(result, "held") != 0);
    CHECK(x2_debug_light_state(&held) != 0 && held != 0);
    x2_gameWork.mapColor.x = 1.0f;
    x2_gameWork.fogDist.x = 7.0f;
    x2_debug_gate();
    CHECK(x2_gameWork.mapColor.x == 2.0f && x2_gameWork.fogDist.x == 0.0f);
    CHECK(run_at(ZDBG_AT_ANY_FRAME, "x2.light_hold on=0", result, sizeof(result)) == Z_OK);
    x2_gameWork.mapColor.x = 1.0f;
    x2_debug_gate();
    CHECK(x2_gameWork.mapColor.x == 1.0f);

    /* Restore: the values before the first change. */
    CHECK(run_at(ZDBG_AT_ANY_FRAME, "x2.light_restore", result, sizeof(result)) == Z_OK);
    CHECK(strstr(result, "back as it was") != 0);
    CHECK(x2_gameWork.mapColor.x == map_before && x2_gameWork.fogDist.x == fog_near);
    CHECK(clear_color() == clear_before);
    CHECK(x2_debug_light_state(&held) == 0 && held == 0);
    gate_reset();
}

static void test_display(void) {
    char result[256];

    zdbg_content_clear();
    x2_debug_world_register();
    x2_debug_actions_register();
    CHECK(run_at(ZDBG_AT_ANY_FRAME, "x2.display actors=1 objects=1 entries=0 camera=0", result, sizeof(result)) == Z_OK);
    CHECK(zdbg_world_layer_on("x2.actors") && zdbg_world_layer_on("x2.objects"));
    CHECK(!zdbg_world_layer_on("x2.entries") && !zdbg_world_layer_on("x2.camera"));
    CHECK(strstr(result, "2 world layers") != 0);
    CHECK(run_at(ZDBG_AT_ANY_FRAME, "x2.display actors=0 objects=0 entries=0 camera=0", result, sizeof(result)) == Z_OK);
    CHECK(!zdbg_world_layer_on("x2.actors"));
}

/* The layers of the map, the camera, the triggers, the enemies, the ladders, the lights, the joints and the battle's units
 * are declared and switch on and off. */
static const char *const kLayerIds[] = {"x2.actors",      "x2.objects",     "x2.entries",       "x2.camera",
                                        "x2.walk_mesh",   "x2.exits",       "x2.territories",   "x2.keep_off",
                                        "x2.camera_zones", "x2.camera_surfaces", "x2.footsteps", "x2.light_areas",
                                        "x2.triggers",    "x2.enemies",     "x2.ladders",       "x2.lights",
                                        "x2.skeletons",   "x2.joint_numbers", "x2.battle_units", "x2.actor_ground",
                                        "x2.battle_positions", "x2.light_packs"};

static void test_world_layers(void) {
    size_t i;

    zdbg_content_clear();
    x2_debug_world_register();
    for (i = 0; i < sizeof(kLayerIds) / sizeof(kLayerIds[0]); i++) {
        CHECK(zdbg_world_layer_set(kLayerIds[i], true) == Z_OK);
        CHECK(zdbg_world_layer_on(kLayerIds[i]));
        CHECK(zdbg_world_layer_set(kLayerIds[i], false) == Z_OK);
    }
}

/* Every layer has its title and its help in both languages. */
static void check_world_texts(const char *english, const char *spanish) {
    static const char *const extra[] = {"x2.world.battle_camera", "x2.world.camera_from", "x2.world.camera_to",
                                        "x2.world.pick.battle_camera", "x2.world.pick.battle_position",
                                        "x2.world.pick.light_pack", "x2.world.blocked", "x2.world.open",
                                        "x2.world.actor_pixel.none", "x2.world.actor_pixel.hidden",
                                        "x2.world.actor_pixel.done"};
    char pattern[128];
    size_t i;

    for (i = 0; i < sizeof(extra) / sizeof(extra[0]); i++) {
        snprintf(pattern, sizeof(pattern), "\n\"%s\" = ", extra[i]);
        CHECK(strstr(english, pattern) != 0 && strstr(spanish, pattern) != 0);
    }

    for (i = 0; i < sizeof(kLayerIds) / sizeof(kLayerIds[0]); i++) {
        snprintf(pattern, sizeof(pattern), "\n\"x2.world.%s.title\" = ", kLayerIds[i] + 3);
        CHECK(strstr(english, pattern) != 0 && strstr(spanish, pattern) != 0);
        snprintf(pattern, sizeof(pattern), "\n\"x2.world.%s.help\" = ", kLayerIds[i] + 3);
        CHECK(strstr(english, pattern) != 0 && strstr(spanish, pattern) != 0);
    }
}

/* Every "x2.debug." key that a source file names has its English text and its Spanish line. */
static void check_keys(const char *path, const char *english, const char *spanish) {
    char *source = read_file(path);
    const char *p = source;

    CHECK(source != 0);
    while (source && (p = strstr(p, "\"x2.debug.")) != 0) {
        char key[128], pattern[160];
        size_t n = 0;

        p++;
        while (*p && *p != '"' && n + 1 < sizeof(key))
            key[n++] = *p++;
        key[n] = 0;
        if (n == 0 || key[n - 1] == '.' || strchr(key, '%'))
            continue;
        snprintf(pattern, sizeof(pattern), "\n\"%s\" = ", key);
        if (!strstr(english, pattern)) {
            printf("no English text for %s\n", key);
            failures++;
        }
        if (!strstr(spanish, pattern)) {
            printf("no Spanish text for %s\n", key);
            failures++;
        }
        checks += 2;
    }
    free(source);
}

static void check_action_texts(const char *english, const char *spanish) {
    static const char *const names[] = {"hp",       "experience", "learn",        "set_ability", "equip_accessory", "movie",
                                        "sound_voice", "flags_copy", "travel_back", "display",     "light",           "map_color",
                                        "clear_color", "fog",       "wind",         "light_hold",  "light_restore",   "light_text"};
    char pattern[160];
    size_t i;

    for (i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
        snprintf(pattern, sizeof(pattern), "\n\"x2.debug.action.%s\" = ", names[i]);
        CHECK(strstr(english, pattern) != 0 && strstr(spanish, pattern) != 0);
        snprintf(pattern, sizeof(pattern), "\n\"x2.debug.action.%s.help\" = ", names[i]);
        CHECK(strstr(english, pattern) != 0 && strstr(spanish, pattern) != 0);
    }
}

/* The names come from the game's tables: without them loaded every name call gives an empty text and none reads
 * past a table. */
static void test_names(void) {
    char name[64] = "x";
    int category;

    CHECK(!x2_debug_data_ready());
    CHECK(x2_debug_member_name(1, name, sizeof(name))[0] == 0);
    for (category = 0; category <= 5; category++) {
        strcpy(name, "x");
        CHECK(x2_debug_item_name(category, 1, name, sizeof(name))[0] == 0);
        CHECK((x2_debug_item_last(category) > 0) == (category >= 1 && category <= 4));
    }
    CHECK(x2_debug_skill_name(1, name, sizeof(name))[0] == 0);
    CHECK(x2_debug_ether_name(1, name, sizeof(name))[0] == 0);
    CHECK(x2_debug_pair_name(1, name, sizeof(name))[0] == 0);
    CHECK(x2_debug_tree_name(0, name, sizeof(name))[0] == 0);
    CHECK(x2_debug_entry_name(0, name, sizeof(name))[0] == 0);
    CHECK(x2_debug_member_name(1, name, 0) == name);
}

/* The actor pixel action reads the pool: with no actors it says so and refuses a slot out of range. */
static void test_actor_pixel(void) {
    char result[256];

    gate_reset();
    CHECK(submit("x2.actor_pixel slot=256") != Z_OK);
    zdbg_actions_cancel_pending();
    CHECK(run_at(ZDBG_AT_ANY_FRAME, "x2.actor_pixel slot=-1", result, sizeof(result)) != Z_OK);
    CHECK(result[0] != 0);
}

static void check_panel_texts(const char *english, const char *spanish) {
    static const char *const names[] = {"abilities", "look", "media"};
    char pattern[160];
    size_t i;

    for (i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
        snprintf(pattern, sizeof(pattern), "\n\"x2.debug.panel.%s\" = ", names[i]);
        CHECK(strstr(english, pattern) != 0 && strstr(spanish, pattern) != 0);
        snprintf(pattern, sizeof(pattern), "\n\"x2.debug.panel.%s.help\" = ", names[i]);
        CHECK(strstr(english, pattern) != 0 && strstr(spanish, pattern) != 0);
    }
}

int main(void) {
    char *english = read_file(SOURCE_DIR "/app/lang/en.toml");
    char *spanish = read_file(SOURCE_DIR "/app/lang/es.toml");

    CHECK(english != 0 && spanish != 0);
    if (!english || !spanish)
        return 1;
    zstr_add_text(english, strlen(english), 0, 0);
    zdbg_set_game_changes_allowed(true);
    zdbg_content_clear();
    x2_debug_actions_register();
    x2_debug_tester_register();
    field_in_control();
    test_requests();
    test_bad_choices();
    test_gate_waits();
    test_flags_and_travel();
    test_look();
    test_display();
    test_places();
    test_world_layers();
    test_names();
    test_actor_pixel();
    check_action_texts(english, spanish);
    check_panel_texts(english, spanish);
    check_keys(SOURCE_DIR "/games/x2/port/x2_debug_actions.c", english, spanish);
    check_keys(SOURCE_DIR "/games/x2/port/x2_debug_tester.c", english, spanish);
    check_keys(SOURCE_DIR "/games/x2/port/x2_debug_places.c", english, spanish);
    check_keys(SOURCE_DIR "/games/x2/port/x2_debug_tester2.c", english, spanish);
    check_keys(SOURCE_DIR "/games/x2/port/x2_debug_content.c", english, spanish);
    check_keys(SOURCE_DIR "/games/x2/port/x2_detectors.c", english, spanish);
    check_keys(SOURCE_DIR "/games/x2/port/x2_debug_panels.c", english, spanish);
    check_world_texts(english, spanish);
    free(english);
    free(spanish);
    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
