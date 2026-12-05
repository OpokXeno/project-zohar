/* The game's layers of the world drawing (x1_debug_world.c) on maps of the user's pack, without
 * a window and without running the field: a map's collision and layout file is installed as the
 * field installs it (UnduInit), the field loop's state names the scene, and each layer is run
 * through the projection without a view, counting the shapes it gives.
 *
 * Checked, on MC_VOK26 (field place cf0260) and MC_VOK23 (cf0230):
 *   - every layer gives a plausible number of shapes: the walk mesh many edges, the camera zones
 *     their triangles, the triggers and the entrances at least one each, the characters one
 *     per character in use
 *   - the exits read from the scene scripts: cf0260's event 0 leads to ev1031, cf0230's floor
 *     areas 0 and 1 lead to cf0241 or cf0240 (the story decides which), cf0411's (MC_VOK12B)
 *     areas 0 and 2 to cf0381 and cf0380 (their jumps carry the flag that keeps the music,
 *     which is not part of the scene number)
 *   - every layer is unavailable outside a field place
 * Exit code 77 when the user's pack is absent. */
#include "main/Undulate.h"
#include "main/act_1.h"
#include "main/game.h"
#include "main/game_loop_state.h"
#include "main/xgl_studio.h"
#include "x1_debug_content.h"
#include "x1_files.h"
#include "x1_overlay.h"

#include "zohar/zdbg_content.h"
#include "zohar/zdbg_world.h"
#include "zohar/zfs.h"
#include "zohar/zlog.h"
#include "zohar/zmem.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "x1_test_data.h"

#undef printf

extern Actor x1_actor[ACTOR_COUNT];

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

static unsigned char *load(ZfsSystem *files, const char *path) {
    ZfsFile *file = zfs_open(files, path);
    unsigned char *data = 0;
    int64_t size;
    if (!file)
        return 0;
    size = zfs_size(file);
    if (size > 0)
        data = malloc((size_t)size);
    if (data && zfs_read(file, 0, data, size) != Z_OK) {
        free(data);
        data = 0;
    }
    zfs_close(file);
    return data;
}

static int pack_exists(const char *path) {
    struct stat info;
    return stat(path, &info) == 0;
}

static ZdbgWorldStats measure(const char *layer) {
    ZdbgWorldStats stats;
    memset(&stats, 0, sizeof(stats));
    CHECK(zdbg_world_layer_measure(layer, &stats) == Z_OK);
    return stats;
}

/* Installs the map and the scene, measures every layer and prints the figures. */
static void field(ZfsSystem *files, const char *map, int scene, ZdbgWorldStats out[5]) {
    static const char *const layers[5] = {"x1.walk_mesh", "x1.camera_zones", "x1.triggers", "x1.entrances",
                                          "x1.actors"};
    char path[64];
    unsigned char *data;
    int i;

    snprintf(path, sizeof(path), "data\\map\\%s.id", map);
    data = load(files, path);
    CHECK(data != 0);
    if (!data)
        return;
    x1_UnduInit((union UnduColiBlob *)data);
    x1_GameLoopState.current_event_id = scene;
    x1_GameLoopState.kind = GAME_MODE_CF_MAIN;
    x1_GameLoopState.entrance = 0;
    for (i = 0; i < 5; i++) {
        out[i] = measure(layers[i]);
        printf("%s cf%04d %-16s %d shapes\n", map, scene, layers[i], out[i].submitted);
        /* No view is given here, so nothing counts as drawn. */
        CHECK(out[i].drawn == 0);
    }
}

int main(void) {
    ZfsSystem *files;
    ZdbgWorldStats stats[5];
    char text[128];
    int i;

    setvbuf(stdout, 0, _IOLBF, 0);
    zlog_add_console_sink();
    if (!pack_exists(X1_TEST_MAIN_PACK)) {
        printf("skipped: %s does not exist\n", X1_TEST_MAIN_PACK);
        return X1_TEST_SKIP;
    }
    if (zmem_reserve(ZMEM_DEFAULT_RANGE) != 0) {
        printf("cannot reserve the game memory\n");
        return 1;
    }
    files = zfs_create(1);
    if (!files || zfs_mount_pack(files, X1_TEST_MAIN_PACK, 0, 0) != 0) {
        printf("cannot mount the pack\n");
        return 1;
    }
    x1_files_set_system(files);
    x1_overlay_init();
    x1_overlay_load(1);
    /* The studio the field selects; its cameras are not active, so no view is given. */
    x1_xglStudioChange(0);
    zdbg_content_clear();
    zdbg_world_clear();
    x1_debug_world_register();
    CHECK(zdbg_world_layer_count() == 16);

    /* Two characters in use. */
    memset(&x1_actor[0], 0, sizeof(x1_actor[0]));
    memset(&x1_actor[1], 0, sizeof(x1_actor[1]));
    x1_actor[0].inUseId = 1;
    x1_actor[0].body_radius = 0.35f;
    x1_actor[1].inUseId = 0x4501;
    x1_actor[1].position.x = 2.0f;
    x1_actor[1].body_radius = 0.5f;
    x1_GameLoopState.controlled_actor = &x1_actor[0];

    /* Without a map no layer is available. */
    x1_UnduInit(0);
    CHECK(zdbg_world_layer_measure("x1.walk_mesh", &stats[0]) == Z_ERROR_UNSUPPORTED);

    field(files, "MC_VOK26", 260, stats);
    CHECK(stats[0].submitted >= 20);
    CHECK(stats[1].submitted >= 4);
    CHECK(stats[2].submitted >= 1);
    CHECK(stats[3].submitted >= 1);
    CHECK(stats[4].submitted == 6); /* per character a circle, a facing line and a label */
    CHECK(x1_debug_world_exit_text(1, 0, text, sizeof(text)) == 1);
    printf("cf0260 event 0 -> %s\n", text);
    CHECK(strcmp(text, "ev1031") == 0);
    CHECK(x1_debug_world_exit_text(1, 1, text, sizeof(text)) == 0);

    field(files, "MC_VOK23", 230, stats);
    for (i = 0; i < 4; i++)
        CHECK(stats[i].submitted >= 1);
    CHECK(stats[0].submitted >= 100);
    CHECK(x1_debug_world_exit_text(0, 0, text, sizeof(text)) == 1);
    printf("cf0230 area 0 -> %s\n", text);
    CHECK(strcmp(text, "cf0241:5 / cf0240:5") == 0);
    CHECK(x1_debug_world_exit_text(0, 1, text, sizeof(text)) == 1);
    printf("cf0230 area 1 -> %s\n", text);
    CHECK(strcmp(text, "cf0241:6 / cf0240:6") == 0);
    CHECK(x1_debug_world_exit_text(0, 2, text, sizeof(text)) == 0);

    field(files, "MC_VOK12B", 411, stats);
    CHECK(x1_debug_world_exit_text(0, 0, text, sizeof(text)) == 1);
    printf("cf0411 area 0 -> %s\n", text);
    CHECK(strcmp(text, "cf0381:2") == 0);
    CHECK(x1_debug_world_exit_text(0, 2, text, sizeof(text)) == 1);
    printf("cf0411 area 2 -> %s\n", text);
    CHECK(strcmp(text, "cf0380:3") == 0);
    field(files, "MC_VOK23", 230, stats);

    /* The other ground layers and the placement points of MC_VOK23: walls of the ground of other
     * characters, enemy territories, footstep materials, floor lights and effect points. */
    {
        static const char *const more[6] = {"x1.npc_ground", "x1.enemy_ground", "x1.footsteps",
                                            "x1.floor_lights", "x1.placements", "x1.lights"};
        for (i = 0; i < 6; i++) {
            ZdbgWorldStats s = measure(more[i]);
            printf("MC_VOK23 cf0230 %-16s %d shapes\n", more[i], s.submitted);
            CHECK(s.submitted >= 1);
        }
        CHECK(measure("x1.enemy_ground").submitted >= 50);
        CHECK(measure("x1.floor_lights").submitted >= 10);
        /* No script thread exists here: the player alone, free, gets a circle and a label. */
        CHECK(measure("x1.script_actors").submitted == 2);
        /* No actor has joint matrices here. */
        CHECK(measure("x1.skeletons").submitted == 0);
        CHECK(zdbg_world_layer_measure("x1.battle_units", &stats[0]) == Z_ERROR_UNSUPPORTED);
    }

    /* A battle: its stage (the position table of the battle overlay) and its layers. */
    x1_GameLoopState.kind = GAME_MODE_BATTLE;
    {
        ZdbgWorldStats s = measure("x1.battle_stage");
        printf("battle x1.battle_stage %d shapes\n", s.submitted);
        CHECK(s.submitted >= 100); /* two crosses and a label per position, on both sides */
        CHECK(zdbg_world_layer_measure("x1.walk_mesh", &stats[0]) == Z_ERROR_UNSUPPORTED);
        CHECK(zdbg_world_layer_measure("x1.battle_units", &stats[0]) == Z_OK);
    }
    x1_GameLoopState.kind = GAME_MODE_CF_MAIN;

    /* Outside the field (the title's overlay) every layer is unavailable. */
    x1_overlay_load(2);
    CHECK(zdbg_world_layer_measure("x1.camera_zones", &stats[1]) == Z_ERROR_UNSUPPORTED);

    x1_UnduInit(0);
    zdbg_world_clear();
    zdbg_content_clear();
    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
