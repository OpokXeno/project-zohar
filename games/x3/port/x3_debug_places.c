/* The places of the data and the travel panel (x3_debug_places.h). */
#include "x3_debug_places.h"

#include "x3_debug_actions.h"
#include "x3_debug_tools.h"
#include "x3_files.h"
#include "main/rg_dispmodel.h"
#include "main/stageState.h"
#include "main/undulate.h"
#include "main/xc_decode.h"
#include "main/xenoActor.h"

#include "zohar/zdbg.h"
#include "zohar/zdbg_content.h"
#include "zohar/zdbg_world.h"
#include "zohar/zfs.h"
#include "zohar/zstr.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define PLACE_LAST 9999
#define PLACE_CHOICES_MAX 1024
/* The longest list file the label reads: the map and event lines come first. */
#define PLACE_TEXT_READ 2048
/* The map key table of the field models: key MAP_KEY_TABLE + number, numbers from 1 (xc_decode.c). */
#define MAP_KEY_TABLE 0x01000000
#define MAP_CHOICES_MAX 512

static const char kKindLetters[] = "TDBERMG";

static void place_path(char *path, size_t size, int place) {
    snprintf(path, size, "cf\\%04d.t", place);
}

int x3_debug_place_exists(int place) {
    char path[32];
    ZfsFile *file;

    if (place < 0 || place > PLACE_LAST)
        return 0;
    if (x3_files_system() == 0)
        return 1;
    place_path(path, sizeof(path), place);
    file = zfs_open(x3_files_system(), path);
    if (file == 0)
        return 0;
    zfs_close(file);
    return 1;
}

/* The second word of a line that starts with word, copied into out ("" when the line is not there). The words are
 * split by spaces and tabs, as the scene list's own sscanf splits them. */
static int line_word(const char *text, const char *word, int index, char *out, size_t size) {
    const size_t length = strlen(word);
    const char *line = text;

    out[0] = 0;
    while (*line) {
        const char *end = line + strcspn(line, "\r\n");

        if (*line == '$')
            break;
        if ((size_t)(end - line) > length && strncmp(line, word, length) == 0 &&
            (line[length] == ' ' || line[length] == '\t')) {
            const char *at = line + length;
            int n;

            for (n = 0; n < index && at < end; n++) {
                size_t used = 0;

                at += strspn(at, " \t");
                while (at < end && *at != ' ' && *at != '\t') {
                    if (n == index - 1 && used + 1 < size)
                        out[used++] = *at;
                    at++;
                }
                if (n == index - 1)
                    out[used] = 0;
            }
            return out[0] != 0;
        }
        line = end + strspn(end, "\r\n");
    }
    return 0;
}

/* The label of a place from its list file: the kind letter, then the map model, or the event, or the first enemy of
 * a battle place. */
static void read_label(int place, char *label, size_t size) {
    char path[32], text[PLACE_TEXT_READ + 1], mode[8], name[40];
    ZfsFile *file;
    int64_t length;
    char kind = '?';

    label[0] = 0;
    place_path(path, sizeof(path), place);
    file = zfs_open(x3_files_system(), path);
    if (file == 0)
        return;
    length = zfs_size(file);
    if (length > PLACE_TEXT_READ)
        length = PLACE_TEXT_READ;
    if (length < 0 || zfs_read(file, 0, text, length) != Z_OK)
        length = 0;
    zfs_close(file);
    text[length] = 0;
    if (line_word(text, "map", 1, mode, sizeof(mode))) {
        if (mode[0] >= '0' && mode[0] <= '6')
            kind = kKindLetters[mode[0] - '0'];
        else if (strchr(kKindLetters, mode[0]) != 0)
            kind = mode[0];
    }
    if (!line_word(text, "map", 2, name, sizeof(name)) || strcmp(name, "NULL") == 0) {
        if (!line_word(text, "event", 1, name, sizeof(name)) &&
            (!line_word(text, "ene", 1, name, sizeof(name)) || strcmp(name, "NULL") == 0))
            name[0] = 0;
    }
    snprintf(label, size, "%c %s", kind, name);
}

static ZdbgChoice sPlaceChoices[PLACE_CHOICES_MAX];
static char sPlaceNames[PLACE_CHOICES_MAX][8];
static char sPlaceLabels[PLACE_CHOICES_MAX][48];
static int sPlaceCount, sPlaceDiscs = -1;

static void places_read(void) {
    const int discs = x3_files_discs();
    int place;

    if (sPlaceDiscs == discs)
        return;
    sPlaceDiscs = discs;
    sPlaceCount = 0;
    for (place = 0; place <= PLACE_LAST && sPlaceCount < PLACE_CHOICES_MAX; place++) {
        if (!x3_debug_place_exists(place))
            continue;
        snprintf(sPlaceNames[sPlaceCount], sizeof(sPlaceNames[0]), "%04d", place);
        read_label(place, sPlaceLabels[sPlaceCount], sizeof(sPlaceLabels[0]));
        sPlaceChoices[sPlaceCount].value = place;
        sPlaceChoices[sPlaceCount].name = sPlaceNames[sPlaceCount];
        sPlaceChoices[sPlaceCount].label = sPlaceLabels[sPlaceCount];
        sPlaceCount++;
    }
}

int x3_debug_place_choices(ZdbgChoice *out, int max) {
    int i;

    if (x3_files_system() == 0)
        return 0;
    places_read();
    for (i = 0; i < sPlaceCount && i < max; i++)
        out[i] = sPlaceChoices[i];
    return sPlaceCount;
}

const char *x3_debug_place_label(int place) {
    int i;

    if (x3_files_system() == 0)
        return "";
    places_read();
    for (i = 0; i < sPlaceCount; i++) {
        if (sPlaceChoices[i].value == place)
            return sPlaceLabels[i];
    }
    return "";
}

/* ---- Maps ---- */

static ZdbgChoice sMapChoices[MAP_CHOICES_MAX];
static int sMapCount, sMapDiscs = -1;

int x3_debug_map_choices(ZdbgChoice *out, int max) {
    const int discs = x3_files_discs();
    int i;

    if (x3_files_system() == 0)
        return 0;
    if (sMapDiscs != discs) {
        const int table_entries = x3_xcKeyTableEntryCount(MAP_KEY_TABLE);

        sMapDiscs = discs;
        sMapCount = 0;
        /* Stop at the table's entry count so index 284 (one past the table, defect B3) is never queried; a map whose
         * file is not on the discs cannot load. */
        for (i = 1; i < table_entries && sMapCount < MAP_CHOICES_MAX; i++) {
            const char *name = x3_xcKeyRecordName(MAP_KEY_TABLE + i);
            char path[96];
            ZfsFile *file;

            if (name == 0)
                break;
            if (x3_xcKeyBuildFilePath(path, MAP_KEY_TABLE + i) == 0)
                continue;
            file = zfs_open(x3_files_system(), path);
            if (file == 0)
                continue;
            zfs_close(file);
            sMapChoices[sMapCount].value = MAP_KEY_TABLE + i;
            sMapChoices[sMapCount].name = name;
            sMapChoices[sMapCount].label = 0;
            sMapCount++;
        }
    }
    for (i = 0; i < sMapCount && i < max; i++)
        out[i] = sMapChoices[i];
    return sMapCount;
}

/* ---- The travel panel ---- */

static const char *text(const char *key) {
    return zstr_get(key);
}

static void request(const char *format, ...) {
    char line[128];
    va_list args;

    va_start(args, format);
    vsnprintf(line, sizeof(line), format, args);
    va_end(args);
    zdbg_action_request(line);
}

static int sTravelPlace = 1010, sTravelEntry = -1;

static void draw_travel(void *user) {
    static ZdbgChoice places[PLACE_CHOICES_MAX];
    static ZdbgChoice maps[MAP_CHOICES_MAX];
    static int sMapKey = 0, sMapEntry = -1;
    char line[128], place[16], entry[16];
    const char *args[2] = {place, entry};
    int count, origin, origin_entry, i, chosen = -1;
    (void)user;

    x3_debug_gate_line();
    zdbg_text_wrapped("%s", text("x3.debug.travel.intro"));
    count = x3_debug_place_choices(places, PLACE_CHOICES_MAX);
    zdbg_combo(text("x3.debug.travel.place"), places, count, &sTravelPlace);
    zdbg_tooltip(text("x3.debug.travel.place.help"));
    zdbg_input_int(text("x3.debug.travel.entry"), &sTravelEntry);
    zdbg_tooltip(text("x3.debug.travel.entry.help"));
    if (sTravelEntry < -1)
        sTravelEntry = -1;
    snprintf(line, sizeof(line), "x3.travel place=%d entry=%d", sTravelPlace, sTravelEntry);
    if (zdbg_button(text("x3.debug.travel.go")))
        request("%s", line);
    zdbg_tooltip(line);
    zdbg_separator();
    if (x3_debug_travel_origin(&origin, &origin_entry)) {
        char label[96];

        snprintf(place, sizeof(place), "%04d", origin);
        snprintf(entry, sizeof(entry), "%d", origin_entry);
        x3_debug_format(label, sizeof(label), 0, "x3.debug.travel.back", args, 2);
        if (zdbg_button(label))
            zdbg_action_request("x3.travel_back");
        zdbg_tooltip(text("x3.debug.action.travel_back.help"));
    } else {
        zdbg_text_state(ZDBG_STATE_INACTIVE, "%s", text("x3.debug.travel.back_none"));
    }

    /* A map alone, loaded into the place that runs (x3.map): maps that no place loads are seen only so. */
    zdbg_separator();
    zdbg_text_wrapped("%s", text("x3.debug.travel.map_intro"));
    count = x3_debug_map_choices(maps, MAP_CHOICES_MAX);
    if (count > 0 && sMapKey == 0)
        sMapKey = maps[0].value;
    zdbg_combo(text("x3.debug.travel.map"), maps, count, &sMapKey);
    zdbg_tooltip(text("x3.debug.travel.map.help"));
    zdbg_input_int(text("x3.debug.travel.map_entry"), &sMapEntry);
    zdbg_tooltip(text("x3.debug.travel.map_entry.help"));
    if (sMapEntry < -1)
        sMapEntry = -1;
    for (i = 0; i < count; i++) {
        if (maps[i].value == sMapKey)
            chosen = i;
    }
    if (chosen >= 0) {
        snprintf(line, sizeof(line), "x3.map map=%s entry=%d", maps[chosen].name, sMapEntry);
        if (zdbg_button(text("x3.debug.travel.map_go")))
            request("%s", line);
        zdbg_tooltip(line);
    }

    /* HaKox minigame (place 5010): exiting returns to the place the player left. */
    zdbg_separator();
    zdbg_text_wrapped("%s", text("x3.debug.travel.minigame_intro"));
    if (zdbg_button(text("x3.debug.travel.minigame_go")))
        zdbg_action_request("x3.minigame");
    zdbg_tooltip("x3.minigame");
}

/* ---- Collision ---- */

static void collision_row(const char *label, const char *value) {
    zdbg_table_next_row();
    zdbg_table_next_column();
    zdbg_text("%s", label);
    zdbg_table_next_column();
    zdbg_text("%s", value);
}

static void draw_collision(void *user) {
    static const struct {
        const char *id;
        const char *label;
    } kLayers[] = {
        {"x3.walk_mesh", "x3.world.walk_mesh.title"},
        {"x3.actor_ground", "Actor ground"},
        {"x3.exits", "x3.world.exits.title"},
        {"x3.keep_off", "x3.world.keep_off.title"},
        {"x3.triggers", "x3.world.triggers.title"},
        {"x3.camera_areas", "x3.world.camera_areas.title"},
        {"x3.sound_areas", "x3.world.sound_areas.title"},
        {"x3.light_areas", "x3.world.light_areas.title"},
    };
    const RgDispModel *unit = x3_debug_in_game() ? x3_RgDispModelFindByKey(0) : 0;
    const XenoActor *player = unit != 0 ? unit->actor : 0;
    char value[160];
    size_t i;
    (void)user;

    zdbg_text_wrapped("Ground and walk collision state under the player, plus quick switches for the map collision "
                      "world layers.");
    if (player == 0) {
        zdbg_text_state(ZDBG_STATE_INACTIVE, "%s", text("x3.debug.where.outside"));
    } else if (zdbg_begin_table("probe", 2, 0)) {
        MapCollisionObject probe;
        MapRecordSet record_set;
        Vector4 at;
        float height = MAP_HEIGHT_NONE;
        const MapRecordGroup *block = player->collision[0].block;

        if (x3_stateBlockGet()->collisionData != 0) {
            memset(&record_set, 0, sizeof(record_set));
            x3_mapCollisionObjectInit(&probe);
            probe.recordSet = &record_set;
            probe.record = 0;
            probe.bits = 0;
            if (block != 0)
                probe.block = (MapRecordGroup *)block;
            at.x = player->position.x;
            at.y = player->position.y;
            at.z = player->position.z;
            at.w = 1.0f;
            height = x3_UnduCheck(&at, 0, &probe);
            if (block == 0)
                block = probe.block != 0 ? probe.block : x3_mapRecordGroupFind(0x100, -1);
        } else {
            memset(&probe, 0, sizeof(probe));
        }
        snprintf(value, sizeof(value), "%.2f %.2f %.2f", (double)player->position.x, (double)player->position.y,
                 (double)player->position.z);
        collision_row("Player position", value);
        if (height == MAP_HEIGHT_NONE)
            snprintf(value, sizeof(value), "No ground");
        else
            snprintf(value, sizeof(value), "%.2f", (double)height);
        collision_row("Probed ground height", value);
        snprintf(value, sizeof(value), "0x%x", (unsigned int)probe.kind);
        collision_row("Probed triangle kind", value);
        if (block != 0 && probe.record != 0 && probe.record >= block->records &&
            probe.record < block->records + block->recordCount)
            snprintf(value, sizeof(value), "keep %d (triangle %d of %d)", (int)block->keepId,
                     (int)(probe.record - block->records), (int)block->recordCount);
        else if (block != 0)
            snprintf(value, sizeof(value), "keep %d (%d triangles)", (int)block->keepId, (int)block->recordCount);
        else
            snprintf(value, sizeof(value), "-");
        collision_row("Floor group", value);
        snprintf(value, sizeof(value), "0x%x (bits 0x%x, miss %u)", (unsigned int)player->collision[0].kind,
                 (unsigned int)player->collision[0].bits, (unsigned int)player->collision[0].missCount);
        collision_row("Actor walk state", value);
        if (player->collision[0].distance == MAP_HEIGHT_NONE)
            snprintf(value, sizeof(value), "No ground (moving floor %u)",
                     (unsigned int)player->collision[0].movingFloorKeepId);
        else
            snprintf(value, sizeof(value), "%.2f (moving floor %u)", (double)player->collision[0].distance,
                     (unsigned int)player->collision[0].movingFloorKeepId);
        collision_row("Actor ground height", value);
        zdbg_end_table();
    }
    zdbg_separator();
    zdbg_text("Map collision world layers");
    for (i = 0; i < sizeof(kLayers) / sizeof(kLayers[0]); i++) {
        bool on = zdbg_world_layer_on(kLayers[i].id);

        if (zdbg_checkbox(text(kLayers[i].label), &on))
            request("world.layer name=%s on=%d", kLayers[i].id, on ? 1 : 0);
    }
    if (zdbg_button("Open World drawing"))
        zdbg_action_request("base.panel panel=base.world open=1");
}

void x3_debug_places_register(void) {
    ZdbgPanelDesc desc;

    memset(&desc, 0, sizeof(desc));
    desc.id = "x3.travel";
    desc.title_key = "x3.debug.panel.travel";
    desc.group = ZDBG_GROUP_TEST;
    desc.audience = ZDBG_FOR_TESTER;
    desc.help_key = "x3.debug.panel.travel.help";
    desc.draw = draw_travel;
    desc.flags = ZDBG_CHANGES_GAME;
    zdbg_add_panel(&desc);

    memset(&desc, 0, sizeof(desc));
    desc.id = "x3.collision";
    desc.title_key = "Collision";
    desc.group = ZDBG_GROUP_TEST;
    desc.audience = ZDBG_FOR_TESTER;
    desc.help_key = "Ground height, triangle kind and floor group under the player, with map collision layer toggles.";
    desc.draw = draw_collision;
    desc.flags = 0;
    zdbg_add_panel(&desc);
}
