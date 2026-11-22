/* The game's layers for the debug overlay's world drawing (zohar/zdbg_world.h), made from the
 * game's own records:
 *   x2.actors   the actors of the pool: their collision circle, facing and slot
 *   x2.objects  the map object records without an actor (models, movers, flags, effects)
 *   x2.entries  the entry points of the map with their entry keys
 *   x2.camera   the game camera's position and look-at point, which the free camera does not move
 * They only read the records. The titles and helps are zstr keys x2.world.NAME.title and .help. */
#include "x2_debug_world.h"

#include "x2_boot.h"
#include "main/game_data.h"
#include "main/gr_screen.h"
#include "main/xenoActor.h"
#include "main/xgl_camera.h"
#include "main/xgl_studio.h"
#include "main/ytachi_test.h"
#include "ov01/unit_cmd.h"

#include "x2_debug_content.h"
#include "zohar/zdbg.h"
#include "zohar/zdbg_content.h"
#include "zohar/zdbg_world.h"
#include "zohar/zlog.h"
#include "zohar/zstr.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

/* main/xenoActor.c, main/game_data.c */
extern XenoActor **x2_XenoActorActiveTable;
extern int x2_XenoActorPoolCount;
extern int x2_uwamonoCurrentIndex;

/* The records of uwamonoRecords. */
#define RECORD_COUNT 256
/* Bit of XenoActor.drawFlags that hides the actor. */
#define ACTOR_DRAW_HIDDEN 0x4
/* The studio's cameras. */
#define STUDIO_CAMERAS 8

#define RGBA(r, g, b, a) ((uint32_t)(r) | (uint32_t)(g) << 8 | (uint32_t)(b) << 16 | (uint32_t)(a) << 24)

/* ---- Labels ---- */

/* Labels of the layers within this distance of the player (the game's units, one is a metre), 0 for every label. */
static int sLabelRange = 30;

void x2_debug_world_label(const float at[3], uint32_t rgba, const char *format, ...) {
    char text[160];
    va_list args;
    float player[3];

    if (sLabelRange > 0 && x2_debug_world_reference_point(player)) {
        float dx = at[0] - player[0], dy = at[1] - player[1], dz = at[2] - player[2];

        if (dx * dx + dy * dy + dz * dz > (float)sLabelRange * (float)sLabelRange)
            return;
    }
    va_start(args, format);
    vsnprintf(text, sizeof(text), format, args);
    va_end(args);
    zdbg_world_text(at, rgba, "%s", text);
}

/* ---- The view ---- */

/* The camera of the picture: the first active studio camera. Its view matrix takes the world to
 * clip space, and its screen scale and offset take the result to the drawing area of 4096 units
 * with the picture centred on 2048. While the free camera draws, this camera holds its pose
 * (x2_freecam.h), so the shapes match the picture. */
static bool view_source(void *user, ZdbgWorldView *out) {
    const XglCamera *camera = 0;
    int id;
    float origin_x, origin_y;

    (void)user;
    if (!x2_boot_in_game())
        return false;
    for (id = 0; id < STUDIO_CAMERAS; id++) {
        const XglCamera *candidate = x2_xglStudioGetCamera2(id);

        if (candidate != 0 && candidate->active == 1) {
            camera = candidate;
            break;
        }
    }
    if (camera == 0)
        return false;
    origin_x = 2048.0f - (float)(x2_sRender.reso.frame_width / 2);
    origin_y = 2048.0f - (float)(x2_sRender.reso.frame_height / 2);
    memcpy(out->m, camera->volume[0].viewMatrix, sizeof(out->m));
    out->scale[0] = camera->screen.screenScale.x;
    out->scale[1] = camera->screen.screenScale.y;
    out->offset[0] = camera->screen.screenOffset.x - origin_x;
    out->offset[1] = camera->screen.screenOffset.y - origin_y;
    out->width = (float)x2_sRender.reso.frame_width;
    out->height = (float)x2_sRender.reso.frame_height;
    return true;
}

static const char *need_game(void *user) {
    (void)user;
    return x2_boot_in_game() ? 0 : "x2.world.need_game";
}

static const XenoActor *player_actor(void) {
    if (!x2_boot_in_game() || x2_uwamonoCurrentIndex < 0 || x2_uwamonoCurrentIndex >= RECORD_COUNT)
        return 0;
    return x2_uwamonoRecords[x2_uwamonoCurrentIndex].body.actor;
}

int x2_debug_world_reference_point(float out[3]) {
    const XenoActor *player = player_actor();

    if (player == 0)
        return 0;
    out[0] = player->position.x;
    out[1] = player->position.y;
    out[2] = player->position.z;
    return 1;
}

static int record_of_actor(const XenoActor *actor) {
    int i;

    for (i = 0; i < RECORD_COUNT; i++) {
        if (x2_uwamonoRecords[i].kind != MAP_KIND_FREE && x2_uwamonoRecords[i].body.actor == actor)
            return i;
    }
    return -1;
}

static void set3(float *out, float x, float y, float z) {
    out[0] = x;
    out[1] = y;
    out[2] = z;
}

/* ---- Actors ---- */

static void emit_actors(void *user) {
    const XenoActor *player = player_actor();
    int i;
    (void)user;

    if (x2_XenoActorActiveTable == 0)
        return;
    for (i = 0; i < x2_XenoActorPoolCount; i++) {
        const XenoActor *a = x2_XenoActorActiveTable[i];
        float at[3], tip[3], label[3], radius, s, c;
        uint32_t colour;
        int record;

        if (a == 0 || a->parent != 0)
            continue;
        record = record_of_actor(a);
        if (a == player)
            colour = RGBA(255, 255, 255, 255);
        else if (a->drawFlags & ACTOR_DRAW_HIDDEN)
            colour = RGBA(140, 140, 140, 255);
        else if (record >= 0)
            colour = RGBA(51, 153, 255, 255);
        else
            colour = RGBA(255, 153, 51, 255);
        radius = a->radius > 0.01f && a->radius < 20.0f ? a->radius : 0.35f;
        s = sinf(a->rotation.y);
        c = cosf(a->rotation.y);
        zdbg_world_pick_tag((uint64_t)i + 1);
        set3(at, a->position.x, a->position.y, a->position.z);
        set3(tip, at[0] + s * radius * 1.8f, at[1], at[2] + c * radius * 1.8f);
        zdbg_world_circle(at, radius, 1, colour);
        zdbg_world_line(at, tip, colour);
        set3(label, at[0], at[1] + (a->height > 0.0f && a->height < 20.0f ? a->height : 1.0f), at[2]);
        if (record >= 0)
            x2_debug_world_label(label, colour, "%d r%d", i, record);
        else
            x2_debug_world_label(label, colour, "%d", i);
    }
}

void x2_debug_world_actor_text(int slot, char *out, size_t size) {
    const XenoActor *a;
    char model[40] = "";
    const PxyHeader *pack;
    int record;

    out[0] = 0;
    if (x2_XenoActorActiveTable == 0 || slot < 0 || slot >= x2_XenoActorPoolCount)
        return;
    a = x2_XenoActorActiveTable[slot];
    if (a == 0)
        return;
    pack = (const PxyHeader *)a->rsrc[XAct_Rsrc_MDL];
    if (pack != 0 && pack->magic[0] == 'p' && pack->magic[1] == 'x' && pack->magic[2] == 'y')
        snprintf(model, sizeof(model), "%.32s", pack->name);
    record = record_of_actor(a);
    if (record >= 0) {
        const UwamonoRecord *r = &x2_uwamonoRecords[record];

        snprintf(out, size, "Actor slot %d, map object record %d (id %d, kind %d, type %d)%s\nat %.2f %.2f %.2f, model %s",
                 slot, record, (int)r->id, (int)r->kind, r->type, record == x2_uwamonoCurrentIndex ? ", the player" : "",
                 (double)a->position.x, (double)a->position.y, (double)a->position.z, model);
    } else {
        snprintf(out, size, "Actor slot %d, no map object record\nat %.2f %.2f %.2f, model %s", slot,
                 (double)a->position.x, (double)a->position.y, (double)a->position.z, model);
    }
}

/* ---- Map objects ---- */

/* The kind of an extra object by its type: the traps, the treasure boxes, the save points and the items. */
static const char *extra_object_key(int type) {
    if (type < 0)
        return "x2.world.type.none";
    if (type <= 3)
        return "x2.world.type.trap";
    if (type <= 6)
        return "x2.world.type.box";
    if (type <= 9)
        return "x2.world.type.save";
    if (type <= 11)
        return "x2.world.type.dummy";
    return "x2.world.type.item";
}

static void emit_objects(void *user) {
    int i;
    (void)user;

    for (i = 0; i < RECORD_COUNT; i++) {
        const UwamonoRecord *r = &x2_uwamonoRecords[i];
        float at[3], label[3];
        uint32_t colour;

        if (r->kind == MAP_KIND_FREE || r->body.actor != 0)
            continue;
        colour = r->kind == MAP_KIND_MODEL ? RGBA(120, 220, 120, 255)
                 : r->kind == MAP_KIND_MOVER ? RGBA(255, 220, 80, 255)
                 : r->kind == MAP_KIND_FLAG ? RGBA(220, 120, 220, 255)
                                            : RGBA(200, 200, 200, 255);
        zdbg_world_pick_tag((uint64_t)i + 1);
        set3(at, r->positionCoords[0], r->positionCoords[1], r->positionCoords[2]);
        zdbg_world_sphere(at, 0.2f, colour);
        /* A door, a lid or a lift moves between two positions. */
        if (r->kind != MAP_KIND_FLAG && fabsf(r->closedPosition.vector.x - r->openPosition.vector.x) + fabsf(r->closedPosition.vector.y - r->openPosition.vector.y) +
                                                fabsf(r->closedPosition.vector.z - r->openPosition.vector.z) > 0.01f &&
            fabsf(r->closedPosition.vector.x) < 100000.0f && fabsf(r->openPosition.vector.x) < 100000.0f) {
            float closed[3], open[3];

            set3(closed, r->closedPosition.vector.x, r->closedPosition.vector.y, r->closedPosition.vector.z);
            set3(open, r->openPosition.vector.x, r->openPosition.vector.y, r->openPosition.vector.z);
            zdbg_world_line(closed, open, RGBA(255, 220, 80, 120));
            zdbg_world_sphere(open, 0.12f, RGBA(255, 220, 80, 160));
        }
        set3(label, at[0], at[1] + 0.4f, at[2]);
        x2_debug_world_label(label, colour, "r%d id%d t%d %s", i, (int)r->id, r->type, zstr_get(extra_object_key(r->type)));
    }
}

static void describe_object(void *user, uint64_t tag, char *out, size_t size) {
    int i = (int)tag - 1;
    (void)user;

    out[0] = 0;
    if (i >= 0 && i < RECORD_COUNT && x2_uwamonoRecords[i].kind != MAP_KIND_FREE) {
        const UwamonoRecord *r = &x2_uwamonoRecords[i];

        snprintf(out, size, "Map object record %d: id %d, kind %d, type %d, key %d, event timer %d", i, (int)r->id,
                 (int)r->kind, r->type, r->key, (int)r->eventTimer);
    }
}

static void describe_actor(void *user, uint64_t tag, char *out, size_t size) {
    (void)user;
    x2_debug_world_actor_text((int)tag - 1, out, size);
}

/* ---- Entry points ---- */

static void emit_entries(void *user) {
    int i, count;
    (void)user;

    if (x2_uwamonoEntries == 0 || x2_uwamonoEntryCountPtr == 0)
        return;
    count = x2_uwamonoEntryCountPtr->recordCount;
    for (i = 0; i < count; i++) {
        const UwamonoEntry *e = &x2_uwamonoEntries[i];
        float at[3], tip[3], label[3];
        uint32_t colour = e->key == (unsigned short)x2_gameWork.entryKey ? RGBA(255, 255, 255, 255)
                                                                         : RGBA(255, 230, 80, 255);

        zdbg_world_pick_tag((uint64_t)e->key + 1);
        set3(at, e->x, e->y, e->z);
        set3(tip, e->x, e->y + 1.0f, e->z);
        zdbg_world_circle(at, 0.3f, 1, colour);
        zdbg_world_line(at, tip, colour);
        set3(label, e->x, e->y + 1.1f, e->z);
        x2_debug_world_label(label, colour, "key %d", (int)e->key);
    }
}

static void describe_entry(void *user, uint64_t tag, char *out, size_t size) {
    (void)user;
    snprintf(out, size, "Entry point with entry key %d (gameWork.entryKey takes it)", (int)tag - 1);
}

/* ---- The game camera ---- */

static void emit_camera(void *user) {
    const CameraRange *r = &x2_gameWork.camera.range;
    float eye[3], target[3];
    (void)user;

    set3(eye, r->cameraPosition.x, r->cameraPosition.y, r->cameraPosition.z);
    set3(target, r->lookAt.x, r->lookAt.y, r->lookAt.z);
    zdbg_world_sphere(eye, 0.3f, RGBA(255, 255, 255, 255));
    zdbg_world_sphere(target, 0.3f, RGBA(255, 255, 255, 255));
    zdbg_world_line(eye, target, RGBA(255, 255, 255, 120));
    x2_debug_world_label(eye, RGBA(255, 255, 255, 255), "camera");
    x2_debug_world_label(target, RGBA(255, 255, 255, 255), "look-at");
}

void x2_debug_world_add_layer(const char *id, const char *key, void (*emit)(void *),
                              void (*describe)(void *, uint64_t, char *, size_t), const char *(*unavailable)(void *)) {
    ZdbgWorldLayerDesc d;
    char title[64], help[64];

    memset(&d, 0, sizeof(d));
    snprintf(title, sizeof(title), "x2.world.%s.title", key);
    snprintf(help, sizeof(help), "x2.world.%s.help", key);
    d.id = id;
    d.title_key = title;
    d.help_key = help;
    d.emit = emit;
    d.unavailable = unavailable;
    d.describe = describe;
    zdbg_add_world_layer(&d);
}

static void add_layer(const char *id, const char *key, void (*emit)(void *),
                      void (*describe)(void *, uint64_t, char *, size_t)) {
    x2_debug_world_add_layer(id, key, emit, describe, need_game);
}

/* Writes what every layer gives now to the log, also for layers that are off: for checks from the command line. Reads only. */
static int run_measure(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    int channel = zlog_channel("x2"), i, count = zdbg_world_layer_count();
    (void)user;
    (void)values;
    (void)texts;

    for (i = 0; i < count; i++) {
        const char *id = 0;
        bool on = false;
        ZdbgWorldStats last, now;

        if (!zdbg_world_layer_info(i, &id, &on, &last) || id == 0 || strncmp(id, "x2.", 3) != 0)
            continue;
        memset(&now, 0, sizeof(now));
        if (zdbg_world_layer_measure(id, &now) == Z_OK)
            zlog_write(channel, ZLOG_INFO, "world layer %s: %d shapes, %d in view, %d labels", id, now.submitted, now.drawn,
                       now.labels);
        else
            zlog_write(channel, ZLOG_INFO, "world layer %s: unavailable now", id);
    }
    snprintf(result, size, "%d layers measured", count);
    return Z_OK;
}

/* Writes where an actor of the pool is in the game picture (the pixel of its feet and of its chest) to the log, for checks
 * of the pick tool from the command line. Slot -1 is the player in a field and the first party unit in a battle. Reads
 * only. */
static int run_actor_pixel(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    int slot = values[0];
    const XenoActor *a = 0;
    float feet[3], chest[3], p[2], q[2];
    (void)user;
    (void)texts;

    if (!x2_boot_in_game() || x2_XenoActorActiveTable == 0) {
        snprintf(result, size, "%s", zstr_english("x2.world.need_game"));
        return Z_ERROR_NOT_FOUND;
    }
    if (slot < 0) {
        const BattleUnit *unit = x2_debug_world_unit(0);

        a = unit != 0 ? unit->unit : player_actor();
        for (slot = 0; a != 0 && slot < x2_XenoActorPoolCount; slot++) {
            if (x2_XenoActorActiveTable[slot] == a)
                break;
        }
        if (a == 0 || slot >= x2_XenoActorPoolCount)
            slot = -1;
    }
    if (slot >= 0 && slot < x2_XenoActorPoolCount)
        a = x2_XenoActorActiveTable[slot];
    if (slot < 0 || slot >= x2_XenoActorPoolCount || a == 0) {
        snprintf(result, size, "%s", zstr_english("x2.world.actor_pixel.none"));
        return Z_ERROR_NOT_FOUND;
    }
    set3(feet, a->position.x, a->position.y, a->position.z);
    set3(chest, a->position.x, a->position.y + 0.9f, a->position.z);
    if (!zdbg_world_project(feet, p) || !zdbg_world_project(chest, q)) {
        snprintf(result, size, zstr_english("x2.world.actor_pixel.hidden"), slot);
        return Z_ERROR_RANGE;
    }
    zlog_write(zlog_channel("x2"), ZLOG_INFO,
               "actor %d at %.3f %.3f %.3f: feet at pixel %.0f %.0f, chest at pixel %.0f %.0f", slot, (double)feet[0],
               (double)feet[1], (double)feet[2], (double)p[0], (double)p[1], (double)q[0], (double)q[1]);
    snprintf(result, size, zstr_english("x2.world.actor_pixel.done"), slot, (double)q[0], (double)q[1]);
    return Z_OK;
}

static int run_label_range(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    const char *args[1];
    char metres[16];
    (void)user;
    (void)texts;

    sLabelRange = values[0];
    snprintf(metres, sizeof(metres), "%d", values[0]);
    args[0] = metres;
    x2_debug_format(result, size, 1, values[0] > 0 ? "x2.world.label_range.done" : "x2.world.label_range.all", args, 1);
    return Z_OK;
}

/* The end of the World drawing panel: the range of the labels and the way to the collision panel. */
static void panel_extra(void *user) {
    int range = sLabelRange;
    (void)user;

    if (zdbg_input_int(zstr_get("x2.world.label_range"), &range)) {
        if (range < 0)
            range = 0;
        if (range > 1000)
            range = 1000;
        sLabelRange = range;
    }
    zdbg_tooltip(zstr_get("x2.world.label_range.help"));
    zdbg_text_wrapped("%s", zstr_get("x2.world.original"));
    if (zdbg_button(zstr_get("x2.world.open_original")))
        zdbg_action_request("base.panel panel=x2.collision open=1");
}

void x2_debug_world_register(void) {
    static const ZdbgParam range[] = {{"metres", ZDBG_PARAM_INT, 0, 1000, 30, 0}};
    ZdbgActionDesc a;

    zdbg_world_set_view_source(view_source, 0);
    memset(&a, 0, sizeof(a));
    a.id = "x2.world_label_range";
    a.label_key = "x2.world.action.label_range";
    a.help_key = "x2.world.action.label_range.help";
    a.audience = ZDBG_FOR_TESTER;
    a.params = range;
    a.param_count = 1;
    a.safe_point = ZDBG_AT_ANY_FRAME;
    a.run = run_label_range;
    zdbg_add_action(&a);
    memset(&a, 0, sizeof(a));
    a.id = "x2.world_measure";
    a.label_key = "Write what each world layer gives to the log";
    a.audience = ZDBG_FOR_DEVELOPER;
    a.safe_point = ZDBG_AT_ANY_FRAME;
    a.run = run_measure;
    zdbg_add_action(&a);
    {
        static const ZdbgParam slot[] = {{"slot", ZDBG_PARAM_INT, -1, 255, -1, 0}};

        memset(&a, 0, sizeof(a));
        a.id = "x2.actor_pixel";
        a.label_key = "Write where an actor is in the game picture to the log";
        a.audience = ZDBG_FOR_DEVELOPER;
        a.params = slot;
        a.param_count = 1;
        a.safe_point = ZDBG_AT_ANY_FRAME;
        a.run = run_actor_pixel;
        zdbg_add_action(&a);
    }
    zdbg_world_set_panel_extra(panel_extra, 0);
    add_layer("x2.actors", "actors", emit_actors, describe_actor);
    add_layer("x2.objects", "objects", emit_objects, describe_object);
    add_layer("x2.entries", "entries", emit_entries, describe_entry);
    add_layer("x2.camera", "camera", emit_camera, 0);
    x2_debug_world_map_register();
}
