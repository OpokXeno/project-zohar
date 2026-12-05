/* The travel and collision panels of Episode II's debug overlay (the tester's places, as Episode I has them):
 *
 *   x2.travel     the list of the places of the data (the ones with a place script), an entry key, Travel and
 *                 Travel back (x2.travel and x2.travel_back at the field gate, x2_debug_actions.h)
 *   x2.collision  the floor under the player as the game's own probe reads it (height, kind, group, triangle), the
 *                 sizes of the collision block's groups, and the switches of the world layers of the map. The
 *                 original's own drawers of the collision (the ring, the boxes, the lines) draw nothing in the
 *                 shipped code, so the layers of the overlay draw the block itself.
 * Panels read; the actions change. */
#include "x2_debug_places.h"

#include "x2_boot.h"
#include "x2_debug_actions.h"
#include "x2_debug_content.h"
#include "main/game_data.h"
#include "main/undulate.h"
#include "main/xenoActor.h"
#include "main/ytachi_test.h"

#include "zohar/zdbg.h"
#include "zohar/zdbg_content.h"
#include "zohar/zdbg_world.h"
#include "zohar/zstr.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

extern int x2_uwamonoCurrentIndex;

static const char *text(const char *key) {
    return zstr_get(key);
}

static void request(const char *format, ...) ZOHAR_PRINTF(1, 2);
static void request(const char *format, ...) {
    char line[128];
    va_list args;

    va_start(args, format);
    vsnprintf(line, sizeof(line), format, args);
    va_end(args);
    zdbg_action_request(line);
}

/* The state of the field's gate, as the first line of the panels that change the game. */
static void gate_line(void) {
    const char *wait = x2_debug_gate_wait_reason();

    if (wait)
        zdbg_text_colored(0xff40c0ffu, "%s", text(wait));
    else
        zdbg_text_colored(0xff60e060u, "%s", text("x2.debug.gate.ready"));
    zdbg_tooltip(text("x2.debug.gate.help"));
}

/* ---- Travel ---- */

static int sTravelPlace = 1010, sTravelEntry = -1;

static void draw_travel(void *user) {
    static ZdbgChoice places[512];
    char line[128], place[16], entry[16];
    const char *args[2] = {place, entry};
    int count, origin, origin_entry;
    (void)user;

    gate_line();
    zdbg_text_wrapped("%s", text("x2.debug.travel.intro"));
    count = x2_debug_place_choices(places, (int)(sizeof(places) / sizeof(places[0])));
    zdbg_combo(text("x2.debug.travel.place"), places, count, &sTravelPlace);
    zdbg_tooltip(text("x2.debug.travel.place.help"));
    zdbg_input_int(text("x2.debug.travel.entry"), &sTravelEntry);
    zdbg_tooltip(text("x2.debug.travel.entry.help"));
    if (sTravelEntry < -2)
        sTravelEntry = -2;
    snprintf(line, sizeof(line), "x2.travel map=%d entry=%d", sTravelPlace, sTravelEntry);
    if (zdbg_button(text("x2.debug.travel.go")))
        request("%s", line);
    zdbg_tooltip(line);
    zdbg_separator();
    if (x2_debug_travel_origin(&origin, &origin_entry)) {
        char label[96];

        snprintf(place, sizeof(place), "%04d", origin);
        snprintf(entry, sizeof(entry), "%d", origin_entry);
        x2_debug_format(label, sizeof(label), 0, "x2.debug.travel.back", args, 2);
        if (zdbg_button(label))
            zdbg_action_request("x2.travel_back");
        zdbg_tooltip(text("x2.debug.action.travel_back.help"));
    } else {
        zdbg_text_colored(0xff909090u, "%s", text("x2.debug.travel.back_none"));
    }

    /* A map alone, loaded into the place that runs (x2.map): the maps no place loads are seen only so. */
    {
        static ZdbgChoice maps[362];
        static int sMapNumber = 1, sMapEntry = -1;
        int i, name = -1;

        zdbg_separator();
        zdbg_text_wrapped("%s", text("x2.debug.travel.map_intro"));
        count = x2_debug_map_choices(maps, (int)(sizeof(maps) / sizeof(maps[0])));
        if (count > 0 && sMapNumber == 1)
            sMapNumber = maps[0].value;
        zdbg_combo(text("x2.debug.travel.map"), maps, count, &sMapNumber);
        zdbg_tooltip(text("x2.debug.travel.map.help"));
        zdbg_input_int(text("x2.debug.travel.map_entry"), &sMapEntry);
        zdbg_tooltip(text("x2.debug.travel.map_entry.help"));
        if (sMapEntry < -1)
            sMapEntry = -1;
        for (i = 0; i < count; i++) {
            if (maps[i].value == sMapNumber)
                name = i;
        }
        if (name >= 0) {
            snprintf(line, sizeof(line), "x2.map map=%s entry=%d", maps[name].name, sMapEntry);
            if (zdbg_button(text("x2.debug.travel.map_go")))
                request("%s", line);
            zdbg_tooltip(line);
        }
    }
}

/* ---- Collision ---- */

static const char *const kLayers[] = {"x2.walk_mesh", "x2.exits",     "x2.territories", "x2.keep_off",
                                      "x2.triggers",  "x2.ladders",   "x2.footsteps",   "x2.light_areas"};

static void row(const char *label_key, const char *value) {
    zdbg_table_next_row();
    zdbg_table_next_column();
    zdbg_text("%s", text(label_key));
    zdbg_table_next_column();
    zdbg_text("%s", value);
}

static void draw_collision(void *user) {
    const XenoActor *player = 0;
    char value[160];
    int i;
    (void)user;

    zdbg_text_wrapped("%s", text("x2.debug.collision.intro"));
    if (x2_debug_in_game() && x2_uwamonoCurrentIndex >= 0 && x2_uwamonoCurrentIndex < 256)
        player = x2_uwamonoRecords[x2_uwamonoCurrentIndex].body.actor;
    if (player == 0) {
        zdbg_text_state(ZDBG_STATE_INACTIVE, "%s", text("x2.debug.where.outside"));
    } else if (zdbg_begin_table("probe", 2, 0)) {
        MapCollisionObject probe;
        Vector4 at;
        float height;
        const MapFixupEntry *block = player->collision.block;

        /* The probe the game's own ground checks make: the height and the kind under the player. */
        x2_UnduParamInit(&probe);
        probe.record = 0;
        probe.flags = 0;
        if (block != 0)
            probe.block = (MapRecordGroup *)block;
        else
            block = probe.block; /* the default floor group the probe starts with */
        at = player->position;
        height = x2_UnduCheck(&at, 0, &probe);
        /* An actor that has no floor group of its own (the player before its first step): the group of the walk block that
         * holds the triangle the probe hit. */
        if (block == 0 && probe.record != 0) {
            int key;

            for (key = 0; key < 32 && block == 0; key++) {
                const MapFixupEntry *group = x2_UnduDataGetHeader(0x100, key);

                if (group != 0 && group->records != 0 && probe.record >= group->records &&
                    probe.record < group->records + group->recordCount)
                    block = group;
            }
        }
        snprintf(value, sizeof(value), "%.2f %.2f %.2f", (double)player->position.x, (double)player->position.y,
                 (double)player->position.z);
        row("x2.debug.collision.position", value);
        if (height == MAP_HEIGHT_NONE)
            snprintf(value, sizeof(value), "%s", text("x2.debug.collision.no_ground"));
        else
            snprintf(value, sizeof(value), "%.2f", (double)height);
        row("x2.debug.collision.height", value);
        snprintf(value, sizeof(value), "0x%x", (unsigned int)probe.kind);
        row("x2.debug.collision.kind", value);
        if (block != 0 && probe.record != 0 && probe.record >= block->records &&
            probe.record < block->records + block->recordCount)
            snprintf(value, sizeof(value), "%d (%s %d, %d)", (int)block->keepId, text("x2.debug.collision.triangle"),
                     (int)(probe.record - block->records), (int)block->recordCount);
        else if (block != 0)
            snprintf(value, sizeof(value), "%d (%d)", (int)block->keepId, (int)block->recordCount);
        else
            snprintf(value, sizeof(value), "-");
        row("x2.debug.collision.group", value);
        snprintf(value, sizeof(value), "0x%x", (unsigned int)player->collision.kind);
        row("x2.debug.collision.ground_status", value);
        zdbg_end_table();
    }
    zdbg_separator();
    zdbg_text("%s", text("x2.debug.collision.layers"));
    for (i = 0; i < (int)(sizeof(kLayers) / sizeof(kLayers[0])); i++) {
        char key[64];
        bool on = zdbg_world_layer_on(kLayers[i]);

        snprintf(key, sizeof(key), "x2.world.%s.title", kLayers[i] + 3);
        if (zdbg_checkbox(text(key), &on))
            request("world.layer name=%s on=%d", kLayers[i], on ? 1 : 0);
    }
    zdbg_text_wrapped("%s", text("x2.debug.collision.not_drawn"));
    if (zdbg_button(text("x2.debug.collision.open_world")))
        zdbg_action_request("base.panel panel=base.world open=1");
}

/* ---- Registration ---- */

static void add_panel(const char *id, const char *title, const char *help, void (*draw)(void *), unsigned flags) {
    ZdbgPanelDesc desc = {0};

    desc.id = id;
    desc.title_key = title;
    desc.group = ZDBG_GROUP_TEST;
    desc.audience = ZDBG_FOR_TESTER;
    desc.help_key = help;
    desc.draw = draw;
    desc.flags = flags;
    zdbg_add_panel(&desc);
}

void x2_debug_places_register(void) {
    add_panel("x2.travel", "x2.debug.panel.travel", "x2.debug.panel.travel.help", draw_travel, ZDBG_CHANGES_GAME);
    add_panel("x2.collision", "x2.debug.panel.collision", "x2.debug.panel.collision.help", draw_collision, 0);
}
