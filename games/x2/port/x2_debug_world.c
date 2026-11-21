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

#include "zohar/zdbg_world.h"
#include "zohar/zstr.h"

#include <math.h>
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
            zdbg_world_text(label, colour, "%d r%d", i, record);
        else
            zdbg_world_text(label, colour, "%d", i);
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
        set3(label, at[0], at[1] + 0.4f, at[2]);
        zdbg_world_text(label, colour, "r%d id%d t%d", i, (int)r->id, r->type);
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
        zdbg_world_text(label, colour, "key %d", (int)e->key);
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
    zdbg_world_text(eye, RGBA(255, 255, 255, 255), "camera");
    zdbg_world_text(target, RGBA(255, 255, 255, 255), "look-at");
}

static void add_layer(const char *id, const char *key, void (*emit)(void *),
                      void (*describe)(void *, uint64_t, char *, size_t)) {
    ZdbgWorldLayerDesc d;
    char title[64], help[64];

    memset(&d, 0, sizeof(d));
    snprintf(title, sizeof(title), "x2.world.%s.title", key);
    snprintf(help, sizeof(help), "x2.world.%s.help", key);
    d.id = id;
    d.title_key = title;
    d.help_key = help;
    d.emit = emit;
    d.unavailable = need_game;
    d.describe = describe;
    zdbg_add_world_layer(&d);
}

void x2_debug_world_register(void) {
    zdbg_world_set_view_source(view_source, 0);
    add_layer("x2.actors", "actors", emit_actors, describe_actor);
    add_layer("x2.objects", "objects", emit_objects, describe_object);
    add_layer("x2.entries", "entries", emit_entries, describe_entry);
    add_layer("x2.camera", "camera", emit_camera, 0);
}
