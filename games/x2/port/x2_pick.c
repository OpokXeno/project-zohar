/* The game's descriptions for the pick tool (x2_pick.h): what the owner of a draw is, from the
 * address of the model file in the key of a scene item. Only reads the game's records; the
 * address is dereferenced only when a record of the game holds it. */
#include "x2_pick.h"

#include "x2_debug_world.h"
#include "main/game_data.h"
#include "main/game_map_object.h"
#include "main/pxy_packet_state.h"
#include "main/xenoActor.h"
#include "main/ytachi_test.h"

#include "zohar/zdbg_pick.h"
#include "zohar/zr_views.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* main/xenoActor.c */
extern XenoActor **x2_XenoActorActiveTable;
extern int x2_XenoActorPoolCount;

/* The bits of a key that hold the model's address: 16 to 59 (the part number is below, the pass tag above). */
#define KEY_MODEL_BITS 0x0FFFFFFFFFFF0000ull

static int key_matches(uint64_t key, const void *model) {
    return model != 0 && ((key ^ ((uint64_t)(uintptr_t)model << 16)) & KEY_MODEL_BITS) == 0;
}

/* The draw pass of the tag in the top four bits, once the model's bits are known (pxy_packet_state.c). */
static const char *pass_name(uint64_t key, const void *model) {
    switch ((key ^ ((uint64_t)(uintptr_t)model << 16)) >> 60) {
    case 0: return "the model";
    case 3: return "the flat shadow";
    case 4: return "the shadow receiver";
    case 5: return "the shadow caster";
    default: return "a pass";
    }
}

static void add_line(char *out, size_t size, const char *line) {
    size_t used = strlen(out);

    if (line[0] == 0 || used + 2 >= size)
        return;
    snprintf(out + used, size - used, "%s%s", used ? "\n" : "", line);
}

static void model_name(const PxyHeader *pack, char *out, size_t size) {
    snprintf(out, size, "%.32s", pack->name);
}

static void describe_item(void *user, const ZrSceneItemRecord *item, char *out, size_t size) {
    char line[512], name[40];
    int i, part = (int)(item->key & 0xffff);
    (void)user;

    out[0] = 0;
    if ((item->key & KEY_MODEL_BITS) == 0) {
        add_line(out, size, "No owner: the draw has no model file.");
        return;
    }
    /* An actor of the pool. */
    for (i = 0; x2_XenoActorActiveTable != 0 && i < x2_XenoActorPoolCount; i++) {
        const XenoActor *a = x2_XenoActorActiveTable[i];

        if (a != 0 && key_matches(item->key, a->rsrc[XAct_Rsrc_MDL])) {
            const void *model = a->rsrc[XAct_Rsrc_MDL];

            x2_debug_world_actor_text(i, line, sizeof(line));
            add_line(out, size, line);
            snprintf(line, sizeof(line), "part %d of its model, %s", part, pass_name(item->key, model));
            add_line(out, size, line);
            return;
        }
    }
    /* The map's own model blocks. */
    if (key_matches(item->key, x2_mainObject) || key_matches(item->key, x2_mapObjectTable)) {
        const void *model =
            key_matches(item->key, x2_mainObject) ? (const void *)x2_mainObject : (const void *)x2_mapObjectTable;

        model_name((const PxyHeader *)model, name, sizeof(name));
        snprintf(line, sizeof(line), "The map %d: model %s, part %d, %s", x2_gameWork.mapId, name, part,
                 pass_name(item->key, model));
        add_line(out, size, line);
        return;
    }
    /* The models of the map objects (doors, treasure boxes, save points, items). */
    for (i = 0; i < MAP_RESOURCE_COUNT; i++) {
        if (key_matches(item->key, x2_mapObjectResources[i])) {
            const void *model = x2_mapObjectResources[i];

            model_name((const PxyHeader *)model, name, sizeof(name));
            snprintf(line, sizeof(line), "A map object model: resource %d (record type %d), model %s, part %d, %s", i,
                     i - 2, name, part, pass_name(item->key, model));
            add_line(out, size, line);
            return;
        }
    }
    add_line(out, size, "No owner: no actor, map or map object holds this model file.");
}

static void describe_tag(void *user, uint32_t tag, char *out, size_t size) {
    (void)user;
    (void)tag;
    if (size > 0)
        out[0] = 0;
}

void x2_pick_register(void) {
    ZdbgPickGame game;

    memset(&game, 0, sizeof(game));
    game.describe_item = describe_item;
    game.describe_tag = describe_tag;
    zdbg_pick_set_game(&game);
}
