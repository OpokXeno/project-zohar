/* The game's descriptions for the pick tool (zohar/zdbg_pick.h): what the owner of a model entry
 * (x1_pick.h) and the tag of a 2D draw are, in the game's own terms. Only reads the game's
 * records. */
#include "x1_pick.h"
#include "x1_debug_content.h"
#include "x1_nml.h"

#include "main/act_1.h"
#include "main/exm_2.h"
#include "main/game_loop_state.h"
#include "main/map_1.h"

#include "zohar/zdbg_pick.h"
#include "zohar/zr_views.h"
#include "zohar/zstr.h"

#include <stdio.h>
#include <string.h>

extern Actor x1_actor[ACTOR_COUNT];
extern MapUnitRecord x1_MapUnit[MAP_UNIT_COUNT];


static void say(char *out, size_t size, const char *key, const char *a, const char *b) {
    const char *args[2] = {a, b};
    zstr_format(out, size, key, args, b ? 2 : a ? 1 : 0);
}

static void add_line(char *out, size_t size, const char *line) {
    size_t used = strlen(out);
    if (line[0] == 0 || used + 2 >= size)
        return;
    snprintf(out + used, size - used, "%s%s", used ? "\n" : "", line);
}

static void describe_item(void *user, const ZrSceneItemRecord *item, char *out, size_t size) {
    int kind = (int)(item->owner >> 56), number = (int)(item->owner & 0xffffffffu);
    char line[512], a[64], b[96];
    (void)user;
    out[0] = 0;
    switch (kind) {
    case X1_PICK_ACTOR: x1_debug_world_actor_text(number, out, size); break;
    case X1_PICK_MAP: {
        const char *name = x1_GameLoopState.map_number >= 0 ? x1_MapGetName(x1_GameLoopState.map_number) : 0;
        snprintf(a, sizeof(a), "%s (%d)", name ? name : "?", x1_GameLoopState.map_number);
        say(line, sizeof(line), "x1.pick.map", a, item->block_name);
        add_line(out, size, line);
        break;
    }
    case X1_PICK_MAP_UNIT: {
        const MapUnitRecord *u = number >= 0 && number < MAP_UNIT_COUNT ? &x1_MapUnit[number] : 0;
        if (u == 0)
            break;
        snprintf(a, sizeof(a), "%d (%d)", number, u->serial);
        snprintf(b, sizeof(b), "%.2f %.2f %.2f", u->globalPosition.x, u->globalPosition.y, u->globalPosition.z);
        say(line, sizeof(line), "x1.pick.map_unit", a, b);
        add_line(out, size, line);
        break;
    }
    case X1_PICK_BATTLE_MAP:
        say(line, sizeof(line), "x1.pick.battle_map", item->block_name, 0);
        add_line(out, size, line);
        break;
    case X1_PICK_EFFECT: {
        static const char *const kKeys[4] = {"x1.pick.effect.0", "x1.pick.effect.1", "x1.pick.effect.2",
                                             "x1.pick.effect.3"};
        say(line, sizeof(line), "x1.pick.effect", zstr_get(kKeys[number >= 0 && number < 4 ? number : 0]), 0);
        add_line(out, size, line);
        break;
    }
    case X1_PICK_MENU: {
        static const char *const kKeys[5] = {"x1.pick.menu.0", "x1.pick.menu.1", "x1.pick.menu.2", "x1.pick.menu.3",
                                             "x1.pick.menu.4"};
        say(line, sizeof(line), "x1.pick.menu", zstr_get(kKeys[number >= 0 && number < 5 ? number : 0]), 0);
        add_line(out, size, line);
        break;
    }
    default: add_line(out, size, zstr_get("x1.pick.no_owner")); break;
    }
    if (item->has_texture_set) {
        const char *path = x1_nml_twin_set_path(item->texture_set_key);
        if (path) {
            say(line, sizeof(line), "x1.pick.texture_file", path, 0);
            add_line(out, size, line);
        }
    }
}

static void describe_tag(void *user, uint32_t tag, char *out, size_t size) {
    static const char *const kKeys[7] = {"",
                                         "x1.pick.tag.effects",
                                         "x1.pick.tag.models",
                                         "x1.pick.tag.text",
                                         "x1.pick.tag.fade",
                                         "x1.pick.tag.final",
                                         "x1.pick.tag.direct"};
    (void)user;
    out[0] = 0;
    if (tag > 0 && tag < 7)
        snprintf(out, size, "%s", zstr_get(kKeys[tag]));
}

void x1_debug_pick_register(void) {
    ZdbgPickGame game;
    memset(&game, 0, sizeof(game));
    x1_pick_set_arrays(x1_actor, sizeof(Actor), ACTOR_COUNT, x1_MapUnit, sizeof(MapUnitRecord), MAP_UNIT_COUNT);
    game.describe_item = describe_item;
    game.describe_tag = describe_tag;
    zdbg_pick_set_game(&game);
}
