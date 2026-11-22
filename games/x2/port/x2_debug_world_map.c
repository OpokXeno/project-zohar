/* The map layers of Episode II's debug overlay (zohar/zdbg_world.h), made from the game's own records: the
 * collision block of the map (undulate.c: its groups of triangles are read through UnduDataGetHeader, the call the
 * game's own probes make), the camera records, the map object records, the enemy states, the ladder table, the
 * party's and the enemies' joints and the battle's units. Layers only read.
 *
 *   x2.walk_mesh        the floor triangles (group 0x100, one entry per ground id): walkable floor, walls, elevator
 *                       floors, slopes, the enemies' territories, the exits (the places' jump points); the edges
 *                       that have no neighbour (the floor ends there) are red; the ground the player stands on is bright
 *   x2.exits            the floor triangles that jump to another place (kind 0x100 to 0x11f)
 *   x2.territories      the floor triangles of each enemy territory (the kinds of eneTerritoryID) with its number
 *   x2.keep_off         the keep-off groups (0xb00, the elevators' and the movers' blocked floor) with their keep ids
 *   x2.camera_zones     the camera track group (0x600): each triangle's kind picks a camera record; the zones with
 *                       the record's number, and the fixed cameras of the records with their eye and look-at points
 *   x2.camera_surfaces  the camera's own ground (group 0x200) that its look-at and eye probes read
 *   x2.footsteps        the floor groups of the footstep sounds (0x700) with their ids
 *   x2.light_areas      the light blend areas (0xa00) with their kinds
 *   x2.triggers         the locator records (map object records of kind 7 with a search shape): the segment, circle or
 *                       square the player touches, with the shape and the partner record
 *   x2.enemies          the area each enemy keeps to, its notice fan, its route points and the point it moves to
 *   x2.ladders          the ladder table: foot, height, rungs and the way the ladder faces
 *   x2.lights           the light directions and colours of the player's actor
 *   x2.skeletons        the joints of each actor and the bones between them
 *   x2.joint_numbers    the joint numbers beside the joints
 *   x2.battle_units     the battle's units, the party's and the enemies', with their hit points
 * The titles and helps are zstr keys x2.world.NAME.title and .help. */
#include "x2_debug_world.h"

#include "x2_boot.h"
#include "main/game_camera.h"
#include "main/game_data.h"
#include "main/get_ladder.h"
#include "main/TiMRPackage.h"
#include "main/undulate.h"
#include "main/xenoActor.h"
#include "main/ytachi_test.h"
#include "ov01/unit_cmd.h"
#include "ov01/unit_tbl.h"

#include "zohar/zdbg_world.h"
#include "zohar/zstr.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

extern XenoActor **x2_XenoActorActiveTable;
extern int x2_XenoActorPoolCount;
extern int x2_uwamonoCurrentIndex;
extern u64 x2_eneTerritoryID[];
extern uintptr_t x2_elvKeepOffFlags[];

#define RECORD_COUNT 256
#define TERRITORY_COUNT 20
#define CAMERA_TYPE_RECORD 1
#define RGBA(r, g, b, a) ((uint32_t)(r) | (uint32_t)(g) << 8 | (uint32_t)(b) << 16 | (uint32_t)(a) << 24)

/* The groups of the collision block by their type word. */
enum {
    GROUP_FLOOR = 0x100,
    GROUP_CAMERA_SURFACE = 0x200,
    GROUP_CAMERA_ZONE = 0x600,
    GROUP_FOOTSTEP = 0x700,
    GROUP_LIGHT_AREA = 0xA00,
    GROUP_KEEP_OFF = 0xB00
};
#define GROUP_KEYS 32

/* What a floor triangle is, by the kind the game's probes read (the group's kind table gives kindCode). */
enum { CLASS_FLOOR, CLASS_WALL, CLASS_ELEVATOR, CLASS_SLOPE, CLASS_EXIT, CLASS_TERRITORY, CLASS_NO_PROBE };

static void set3(float *out, float x, float y, float z) {
    out[0] = x;
    out[1] = y;
    out[2] = z;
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

/* ---- The triangles of a group ---- */

static int kind_of(const MapFixupEntry *entry, const MapRecord *record) {
    return entry->kindTable != 0 ? entry->kindTable[record->kind].kindCode : (int)record->kind;
}

static int territory_of(int kind) {
    int n;

    for (n = 1; n < TERRITORY_COUNT; n++) {
        if (x2_eneTerritoryID[n] != 0 && (unsigned int)kind == (unsigned int)x2_eneTerritoryID[n])
            return n;
    }
    return 0;
}

static int class_of(int kind) {
    if (kind == 4)
        return CLASS_NO_PROBE;
    if (territory_of(kind) != 0)
        return CLASS_TERRITORY;
    if (((unsigned int)kind & ~0x1Fu) == 0x100u)
        return CLASS_EXIT;
    if (((unsigned int)kind & ~0xFFu) == 0x200u)
        return CLASS_ELEVATOR;
    if (((unsigned int)kind & 0xFFFF0000u) == 0x10000u)
        return CLASS_SLOPE;
    if (((unsigned int)kind & 0xFFFFFF0Fu) == 3u)
        return CLASS_WALL;
    return CLASS_FLOOR;
}

static uint32_t class_colour(int class, int alpha) {
    switch (class) {
    case CLASS_WALL: return RGBA(255, 90, 70, alpha);
    case CLASS_ELEVATOR: return RGBA(255, 170, 60, alpha);
    case CLASS_SLOPE: return RGBA(230, 220, 90, alpha);
    case CLASS_EXIT: return RGBA(255, 80, 220, alpha);
    case CLASS_TERRITORY: return RGBA(90, 200, 255, alpha);
    case CLASS_NO_PROBE: return RGBA(120, 120, 120, alpha);
    default: return RGBA(120, 220, 150, alpha);
    }
}

static uint32_t palette(int n, int alpha) {
    static const unsigned char colours[12][3] = {{230, 90, 70},   {80, 170, 240},  {120, 210, 90},  {240, 190, 60},
                                                 {190, 110, 230}, {60, 210, 200},  {240, 130, 190}, {160, 160, 70},
                                                 {90, 120, 230},  {230, 140, 60},  {150, 230, 160}, {200, 80, 120}};
    const unsigned char *c = colours[(unsigned int)n % 12];

    return RGBA(c[0], c[1], c[2], alpha);
}

/* The pick tag of a triangle: the group type, the key of its entry and the triangle, each from 1. */
static uint64_t triangle_tag(int type, int key, int index) {
    return (uint64_t)(unsigned int)type << 40 | (uint64_t)(unsigned int)(key + 1) << 24 | (uint64_t)(unsigned int)(index + 1);
}

typedef struct TriangleView {
    const MapFixupEntry *entry;
    int type, key, index;
    const MapRecord *record;
    float corner[3][3];
    int kind;
    int edges[3]; /* 1 when the edge is the triangle's to draw and it has no neighbour */
    int draw[3];  /* 1 when this triangle draws the edge */
} TriangleView;

typedef void (*TriangleFn)(void *user, const TriangleView *t);

/* Calls fn for every triangle of the entries of a group type, one entry per key (an entry that several keys name
 * is visited once). The collision block is the one the loaded map installed. */
static void each_triangle(int type, TriangleFn fn, void *user) {
    const MapFixupEntry *seen[GROUP_KEYS];
    int seen_count = 0, key, i, k, edge;

    for (key = 0; key < GROUP_KEYS; key++) {
        const MapFixupEntry *entry = x2_UnduDataGetHeader(type, key);
        int again = 0;

        if (entry == 0 || entry->records == 0 || entry->vertices == 0)
            continue;
        for (i = 0; i < seen_count; i++)
            again |= seen[i] == entry;
        if (again)
            continue;
        seen[seen_count++] = entry;
        for (i = 0; i < entry->recordCount; i++) {
            TriangleView t;
            const MapRecord *r = &entry->records[i];

            t.entry = entry;
            t.type = type;
            t.key = key;
            t.index = i;
            t.record = r;
            t.kind = kind_of(entry, r);
            for (k = 0; k < 3; k++) {
                const Vector4 *v = &entry->vertices[r->vertexIndex[k]];

                set3(t.corner[k], v->x, v->y, v->z);
            }
            for (edge = 0; edge < 3; edge++) {
                t.edges[edge] = r->neighbour[edge] < 0;
                t.draw[edge] = r->neighbour[edge] < 0 || r->neighbour[edge] > i;
            }
            fn(user, &t);
        }
    }
}

static void centre_of(const TriangleView *t, float out[3]) {
    set3(out, (t->corner[0][0] + t->corner[1][0] + t->corner[2][0]) / 3.0f,
         (t->corner[0][1] + t->corner[1][1] + t->corner[2][1]) / 3.0f,
         (t->corner[0][2] + t->corner[1][2] + t->corner[2][2]) / 3.0f);
}

static float area_of(const TriangleView *t) {
    float ux = t->corner[1][0] - t->corner[0][0], uz = t->corner[1][2] - t->corner[0][2];
    float vx = t->corner[2][0] - t->corner[0][0], vz = t->corner[2][2] - t->corner[0][2];

    return fabsf(ux * vz - uz * vx) * 0.5f;
}

static void edges_of(const TriangleView *t, uint32_t line, uint32_t open) {
    int edge;

    for (edge = 0; edge < 3; edge++) {
        if (t->draw[edge])
            zdbg_world_line(t->corner[edge], t->corner[(edge + 1) % 3], t->edges[edge] ? open : line);
    }
}

/* ---- The floor: walk mesh, exits and territories ---- */

typedef struct FloorWork {
    int only; /* -1 every class, else the class drawn */
    const MapFixupEntry *player;
    float best[TERRITORY_COUNT + 1][3];
    float best_area[TERRITORY_COUNT + 1];
    float exit_at[32][3];
    float exit_area[32];
} FloorWork;

static FloorWork sFloor;

static const MapFixupEntry *player_floor(void) {
    const XenoActor *player = player_actor();

    return player != 0 ? player->collision.block : 0;
}

static void floor_triangle(void *user, const TriangleView *t) {
    FloorWork *w = user;
    int class = class_of(t->kind);
    int bright = t->entry == w->player;

    if (w->only >= 0 && class != w->only)
        return;
    zdbg_world_pick_tag(triangle_tag(t->type, t->key, t->index));
    zdbg_world_triangle(t->corner[0], t->corner[1], t->corner[2], 0, class_colour(class, bright ? 70 : 30));
    edges_of(t, class_colour(class == CLASS_FLOOR ? CLASS_NO_PROBE : class, bright ? 120 : 50),
             RGBA(255, 60, 50, bright ? 255 : 130));
    if (class == CLASS_TERRITORY) {
        int n = territory_of(t->kind);
        float a = area_of(t);

        if (a > w->best_area[n]) {
            w->best_area[n] = a;
            centre_of(t, w->best[n]);
        }
    } else if (class == CLASS_EXIT) {
        int n = t->kind & 0x1F;
        float a = area_of(t);

        if (a > w->exit_area[n]) {
            w->exit_area[n] = a;
            centre_of(t, w->exit_at[n]);
        }
    }
}

static void floor_pass(int only) {
    int n;

    memset(&sFloor, 0, sizeof(sFloor));
    sFloor.only = only;
    sFloor.player = player_floor();
    each_triangle(GROUP_FLOOR, floor_triangle, &sFloor);
    if (only == CLASS_TERRITORY || only < 0) {
        for (n = 1; n < TERRITORY_COUNT; n++) {
            if (sFloor.best_area[n] > 0.0f)
                x2_debug_world_label(sFloor.best[n], class_colour(CLASS_TERRITORY, 255), "%s %d", zstr_get("x2.world.territory"), n);
        }
    }
    if (only == CLASS_EXIT || only < 0) {
        for (n = 0; n < 32; n++) {
            if (sFloor.exit_area[n] > 0.0f)
                x2_debug_world_label(sFloor.exit_at[n], class_colour(CLASS_EXIT, 255), "%s %d", zstr_get("x2.world.exit"), n);
        }
    }
}

static void emit_walk(void *user) {
    (void)user;
    floor_pass(-1);
}

static void emit_exits(void *user) {
    (void)user;
    floor_pass(CLASS_EXIT);
}

static void emit_territories(void *user) {
    (void)user;
    floor_pass(CLASS_TERRITORY);
}

static const char *class_key(int class) {
    static const char *const keys[] = {"x2.world.class.floor",     "x2.world.class.wall",      "x2.world.class.elevator",
                                       "x2.world.class.slope",     "x2.world.class.exit",      "x2.world.class.territory",
                                       "x2.world.class.no_probe"};

    return keys[class];
}

/* What a picked triangle is. */
static void describe_triangle(void *user, uint64_t tag, char *out, size_t size) {
    int type = (int)(tag >> 40), key = (int)((tag >> 24) & 0xFFFF) - 1, index = (int)(tag & 0xFFFFFF) - 1;
    const MapFixupEntry *entry;
    int kind;
    (void)user;

    out[0] = 0;
    entry = x2_UnduDataGetHeader(type, key);
    if (entry == 0 || index < 0 || index >= entry->recordCount)
        return;
    kind = kind_of(entry, &entry->records[index]);
    snprintf(out, size, zstr_get("x2.world.pick.triangle"), type, key, index, kind, zstr_get(class_key(class_of(kind))));
}

/* ---- Keep-off, footsteps, light areas, camera surfaces: groups drawn by their keys ---- */

typedef struct KeyedWork {
    uint32_t (*colour)(int key, int alpha);
    const char *label_key;
    int fill;
    int labelled[GROUP_KEYS];
    int pending;
} KeyedWork;

static uint32_t keyed_colour(int key, int alpha) {
    return palette(key, alpha);
}

static void keyed_triangle(void *user, const TriangleView *t) {
    KeyedWork *w = user;
    uint32_t colour = w->colour(t->key, 90);

    zdbg_world_pick_tag(triangle_tag(t->type, t->key, t->index));
    if (w->fill)
        zdbg_world_triangle(t->corner[0], t->corner[1], t->corner[2], 0, w->colour(t->key, 40));
    edges_of(t, colour, colour);
    if (t->key >= 0 && t->key < GROUP_KEYS && !w->labelled[t->key]) {
        float at[3];

        w->labelled[t->key] = 1;
        centre_of(t, at);
        x2_debug_world_label(at, w->colour(t->key, 255), "%s %d (%d)", zstr_get(w->label_key), t->key, t->kind);
    }
}

static void emit_keyed(int type, const char *label_key, int fill) {
    KeyedWork w;

    memset(&w, 0, sizeof(w));
    w.colour = keyed_colour;
    w.label_key = label_key;
    w.fill = fill;
    each_triangle(type, keyed_triangle, &w);
}

static void emit_keep_off(void *user) {
    (void)user;
    emit_keyed(GROUP_KEEP_OFF, "x2.world.keep_off_label", 1);
}

static void emit_footsteps(void *user) {
    (void)user;
    emit_keyed(GROUP_FOOTSTEP, "x2.world.footstep", 1);
}

static void emit_light_areas(void *user) {
    (void)user;
    emit_keyed(GROUP_LIGHT_AREA, "x2.world.light_area", 1);
}

static void emit_camera_surfaces(void *user) {
    (void)user;
    emit_keyed(GROUP_CAMERA_SURFACE, "x2.world.camera_surface", 0);
}

/* ---- The ground of the actors ---- */

typedef struct GroundWork {
    const MapFixupEntry *block[64];
    int owner[64];
    int count;
    int labelled[64];
} GroundWork;

static void ground_triangle(void *user, const TriangleView *t) {
    GroundWork *w = user;
    int i;

    for (i = 0; i < w->count; i++) {
        if (w->block[i] != t->entry)
            continue;
        zdbg_world_pick_tag(triangle_tag(t->type, t->key, t->index));
        zdbg_world_triangle(t->corner[0], t->corner[1], t->corner[2], 0, palette(w->owner[i], 35));
        edges_of(t, palette(w->owner[i], 160), RGBA(255, 60, 50, 200));
        if (!w->labelled[i]) {
            float at[3];

            w->labelled[i] = 1;
            centre_of(t, at);
            x2_debug_world_label(at, palette(w->owner[i], 255), "%s %d (%s %d)", zstr_get("x2.world.ground"), t->key,
                                 zstr_get("x2.world.slot"), w->owner[i]);
        }
        return;
    }
}

/* The floor group each actor other than the player stands on (the block its ground probe reads). */
static void emit_actor_ground(void *user) {
    GroundWork w;
    const XenoActor *player = player_actor();
    int i, k;
    (void)user;

    memset(&w, 0, sizeof(w));
    if (x2_XenoActorActiveTable == 0)
        return;
    for (i = 0; i < x2_XenoActorPoolCount && w.count < 64; i++) {
        const XenoActor *a = x2_XenoActorActiveTable[i];
        int again = 0;

        if (a == 0 || a == player || a->parent != 0 || a->collision.block == 0)
            continue;
        for (k = 0; k < w.count; k++)
            again |= w.block[k] == a->collision.block;
        if (again)
            continue;
        w.block[w.count] = a->collision.block;
        w.owner[w.count++] = i;
    }
    if (w.count > 0)
        each_triangle(GROUP_FLOOR, ground_triangle, &w);
}

/* ---- Camera zones ---- */

typedef struct ZoneWork {
    float best[CAMERA_RECORD_COUNT + 1][3];
    float best_area[CAMERA_RECORD_COUNT + 1];
} ZoneWork;

static ZoneWork sZones;

/* The camera record a triangle of the track group picks: the probe's kind plus one (0 keeps the camera). */
static int zone_of(int kind) {
    int zone = (kind & 0xFF) + 1;

    return zone > CAMERA_RECORD_COUNT ? 0 : zone;
}

static void zone_triangle(void *user, const TriangleView *t) {
    ZoneWork *w = user;
    int zone = zone_of(t->kind);
    int now = zone == (int)x2_gameWork.camera.recordIndex;
    float a = area_of(t);

    zdbg_world_pick_tag(triangle_tag(t->type, t->key, t->index));
    zdbg_world_triangle(t->corner[0], t->corner[1], t->corner[2], 0, palette(zone, now ? 80 : 35));
    edges_of(t, palette(zone, now ? 200 : 90), palette(zone, now ? 200 : 90));
    if (a > w->best_area[zone]) {
        w->best_area[zone] = a;
        centre_of(t, w->best[zone]);
    }
}


/* The camera records' fixed cameras: a record whose camera type is the fixed one gives its own eye and look-at. */
typedef struct CameraSlotBlockView {
    struct CameraRecord record[CAMERA_RECORD_COUNT];
} CameraSlotBlockView;
extern CameraSlotBlockView x2_cameraCfSlots;

static void emit_camera_zones(void *user) {
    int zone;
    (void)user;

    memset(&sZones, 0, sizeof(sZones));
    each_triangle(GROUP_CAMERA_ZONE, zone_triangle, &sZones);
    for (zone = 0; zone <= CAMERA_RECORD_COUNT; zone++) {
        const struct CameraRecord *record;
        uint32_t colour = palette(zone, 255);

        if (zone > 0) {
            record = &x2_cameraCfSlots.record[zone];
            if (record->cameraType == CAMERA_TYPE_RECORD && (record->range.cameraPosition.x != 0.0f ||
                                                              record->range.cameraPosition.y != 0.0f ||
                                                              record->range.cameraPosition.z != 0.0f)) {
                float eye[3], target[3];

                set3(eye, record->range.cameraPosition.x, record->range.cameraPosition.y, record->range.cameraPosition.z);
                set3(target, record->range.lookAt.x, record->range.lookAt.y, record->range.lookAt.z);
                zdbg_world_sphere(eye, 0.25f, colour);
                zdbg_world_line(eye, target, palette(zone, 110));
                x2_debug_world_label(eye, colour, "%s %d %s", zstr_get("x2.world.camera"), zone, zstr_get("x2.world.eye"));
            }
        }
        if (sZones.best_area[zone] > 0.0f) {
            if (zone == (int)x2_gameWork.camera.recordIndex)
                x2_debug_world_label(sZones.best[zone], RGBA(255, 255, 255, 255), "%s %d (%s)", zstr_get("x2.world.camera"),
                                zone, zstr_get("x2.world.now"));
            else if (zone == 0)
                x2_debug_world_label(sZones.best[zone], RGBA(200, 200, 200, 255), "%s", zstr_get("x2.world.zone_keep"));
            else
                x2_debug_world_label(sZones.best[zone], colour, "%s %d", zstr_get("x2.world.camera"), zone);
        }
    }
}

/* ---- Triggers: the locator records ---- */

static float distance3(const float a[3], const float b[3]) {
    float dx = a[0] - b[0], dy = a[1] - b[1], dz = a[2] - b[2];

    return sqrtf(dx * dx + dy * dy + dz * dz);
}

static uint32_t shape_colour(int shape, int alpha) {
    switch (shape) {
    case 3:
    case 7:
    case 9:
    case 11: return RGBA(90, 255, 120, alpha); /* touch */
    case 2:
    case 4:
    case 5:
    case 8: return RGBA(90, 220, 255, alpha); /* facing or the button */
    case 1: return RGBA(255, 190, 90, alpha);  /* crossing a segment */
    default: return RGBA(240, 220, 40, alpha);
    }
}

static void emit_triggers(void *user) {
    int i;
    (void)user;

    for (i = 0; i < RECORD_COUNT; i++) {
        const UwamonoRecord *r = &x2_uwamonoRecords[i];
        const UwamonoRecord *other;
        float at[3], to[3], half, low[3], high[3], label[3];
        uint32_t colour;
        int shape = r->searchShape;

        if (r->kind != MAP_KIND_MOVER || shape == 0 || shape == 10)
            continue;
        if (r->partnerLink < 0 || r->partnerLink >= RECORD_COUNT)
            continue;
        other = &x2_uwamonoRecords[r->partnerLink];
        colour = shape_colour(shape, 255);
        zdbg_world_pick_tag((uint64_t)i + 1);
        set3(at, r->positionCoords[0], r->positionCoords[1], r->positionCoords[2]);
        set3(to, other->positionCoords[0], other->positionCoords[1], other->positionCoords[2]);
        half = r->extent.y * 0.5f;
        if (half <= 0.0f || half > 50.0f)
            half = 1.0f;
        if (shape == 1 || shape == 2) {
            float top_a[3], top_b[3];

            set3(top_a, at[0], at[1] + half, at[2]);
            set3(top_b, to[0], to[1] + half, to[2]);
            zdbg_world_line(at, to, colour);
            zdbg_world_line(top_a, top_b, shape_colour(shape, 110));
            zdbg_world_line(at, top_a, shape_colour(shape, 110));
            zdbg_world_line(to, top_b, shape_colour(shape, 110));
        } else {
            float d = distance3(at, to);

            if (d <= 0.0f || d > 100.0f)
                d = 1.0f;
            if (shape == 7 || shape == 8 || shape == 9 || shape == 11) {
                set3(low, at[0] - d, at[1] - half, at[2] - d);
                set3(high, at[0] + d, at[1] + half, at[2] + d);
                zdbg_world_box(low, high, colour);
            } else {
                float up[3];

                zdbg_world_circle(at, d, 1, colour);
                set3(up, at[0], at[1] + half, at[2]);
                zdbg_world_circle(up, d, 1, shape_colour(shape, 110));
                zdbg_world_line(at, up, shape_colour(shape, 110));
            }
        }
        set3(label, at[0], at[1] + half + 0.2f, at[2]);
        x2_debug_world_label(label, colour, "r%d %s %d -> r%d", i, zstr_get("x2.world.shape"), shape, (int)r->partnerLink);
    }
}

static void describe_trigger(void *user, uint64_t tag, char *out, size_t size) {
    int i = (int)tag - 1;
    (void)user;

    out[0] = 0;
    if (i >= 0 && i < RECORD_COUNT && x2_uwamonoRecords[i].kind != MAP_KIND_FREE) {
        const UwamonoRecord *r = &x2_uwamonoRecords[i];

        snprintf(out, size, zstr_get("x2.world.pick.trigger"), i, (int)r->id, (int)r->searchShape, (int)r->partnerLink,
                 (int)r->searchMode);
    }
}

/* ---- Enemies: areas, notice fans and routes ---- */

static void emit_enemies(void *user) {
    int i, n;
    (void)user;

    for (i = 0; i < RECORD_COUNT; i++) {
        const UwamonoRecord *r = &x2_uwamonoRecords[i];
        const UwamonoState *s = r->body.motions;
        const XenoActor *a = r->body.actor;
        float centre[3], at[3], tip[3], label[3];
        uint32_t colour = palette(i, 255);

        if (r->kind == MAP_KIND_FREE || s == 0 || a == 0 || s->owner != i)
            continue;
        zdbg_world_pick_tag((uint64_t)i + 1);
        set3(at, a->position.x, a->position.y, a->position.z);
        if (s->areaSize > 0.0f && s->areaSize < 500.0f) {
            set3(centre, s->area.x, s->area.y, s->area.z);
            zdbg_world_circle(centre, s->areaSize, 1, colour);
        }
        if (s->fanLength > 0.0f && s->fanLength < 500.0f && s->fanWidth > 0.0f) {
            float length = s->fanLength, a0 = a->rotation.y - s->fanWidth * 0.5f, a1 = a->rotation.y + s->fanWidth * 0.5f;

            set3(tip, at[0] + sinf(a0) * length, at[1], at[2] + cosf(a0) * length);
            zdbg_world_line(at, tip, palette(i, 160));
            set3(tip, at[0] + sinf(a1) * length, at[1], at[2] + cosf(a1) * length);
            zdbg_world_line(at, tip, palette(i, 160));
        }
        if (s->noticeRange > 0.0f && s->noticeRange < 500.0f)
            zdbg_world_circle(at, s->noticeRange, 1, palette(i, 70));
        n = s->routeNodeCount;
        if (n > 0 && n <= 64) {
            int k, link;

            for (k = 0; k < n; k++) {
                float node[3];

                set3(node, s->homeNodes[k].coords[0], s->homeNodes[k].coords[1], s->homeNodes[k].coords[2]);
                zdbg_world_sphere(node, 0.12f, colour);
                for (link = 0; link < s->routeLinkCounts[k] && link < 4; link++) {
                    int to_node = s->routeLinks[k][link];

                    if (to_node >= 0 && to_node < n) {
                        float next[3];

                        set3(next, s->homeNodes[to_node].coords[0], s->homeNodes[to_node].coords[1],
                             s->homeNodes[to_node].coords[2]);
                        zdbg_world_line(node, next, palette(i, 180));
                    }
                }
            }
        }
        n = s->pointCount;
        if (n > 0 && n <= 256) {
            int k;

            for (k = 0; k + 1 < n; k++) {
                float from[3], next[3];

                set3(from, s->points[k].coords[0], s->points[k].coords[1], s->points[k].coords[2]);
                set3(next, s->points[k + 1].coords[0], s->points[k + 1].coords[1], s->points[k + 1].coords[2]);
                zdbg_world_line(from, next, palette(i, 140));
            }
        }
        set3(tip, s->target.x, s->target.y, s->target.z);
        if (tip[0] != 0.0f || tip[1] != 0.0f || tip[2] != 0.0f)
            zdbg_world_line(at, tip, palette(i, 220));
        set3(label, at[0], at[1] + (a->height > 0.0f && a->height < 20.0f ? a->height : 1.0f) + 0.3f, at[2]);
        x2_debug_world_label(label, colour, "r%d %s %d", i, zstr_get("x2.world.mode"), (int)s->action);
    }
}

static void describe_enemy(void *user, uint64_t tag, char *out, size_t size) {
    int i = (int)tag - 1;
    (void)user;

    out[0] = 0;
    if (i >= 0 && i < RECORD_COUNT && x2_uwamonoRecords[i].body.motions != 0) {
        const UwamonoState *s = x2_uwamonoRecords[i].body.motions;

        snprintf(out, size, zstr_get("x2.world.pick.enemy"), i, (int)s->action, (int)s->mode, (double)s->areaSize,
                 (double)s->noticeRange, (int)s->routeNodeCount);
    }
}

/* ---- Ladders ---- */

static void emit_ladders(void *user) {
    int i;
    (void)user;

    for (i = 0; i < LADDER_SLOT_COUNT; i++) {
        const LadderSlot *l = &x2_ladderSlots[i];
        float foot[3], top[3], label[3];
        float s, c;
        int k;

        if (l->id == -1)
            continue;
        s = sinf(l->angle);
        c = cosf(l->angle);
        zdbg_world_pick_tag((uint64_t)i + 1);
        set3(foot, l->position.x, l->position.y, l->position.z);
        set3(top, foot[0], foot[1] + l->height, foot[2]);
        zdbg_world_line(foot, top, RGBA(255, 210, 90, 255));
        for (k = 0; k < l->rungCount && k < LADDER_MAX_RUNGS; k++) {
            float a[3], b[3];
            uint32_t colour = (l->rungExits[k] & (RUNG_EXIT_LEFT | RUNG_EXIT_RIGHT)) ? RGBA(90, 255, 120, 255)
                                                                                     : RGBA(255, 210, 90, 160);

            set3(a, foot[0] - c * 0.3f, foot[1] + l->rungs[k], foot[2] + s * 0.3f);
            set3(b, foot[0] + c * 0.3f, foot[1] + l->rungs[k], foot[2] - s * 0.3f);
            zdbg_world_line(a, b, colour);
        }
        set3(label, top[0] + s * 0.4f, top[1] + 0.2f, top[2] + c * 0.4f);
        zdbg_world_line(top, label, RGBA(255, 210, 90, 160));
        x2_debug_world_label(label, RGBA(255, 210, 90, 255), "%s %d", zstr_get("x2.world.ladder"), (int)l->id);
    }
}

static void describe_ladder(void *user, uint64_t tag, char *out, size_t size) {
    int i = (int)tag - 1;
    (void)user;

    out[0] = 0;
    if (i >= 0 && i < LADDER_SLOT_COUNT && x2_ladderSlots[i].id != -1) {
        const LadderSlot *l = &x2_ladderSlots[i];

        snprintf(out, size, zstr_get("x2.world.pick.ladder"), i, (int)l->id, l->key, (double)l->height, (int)l->rungCount);
    }
}

/* ---- Lights of the player's actor ---- */

static void emit_lights(void *user) {
    const XenoActor *a = player_actor();
    float chest[3];
    int i;
    (void)user;

    if (a == 0)
        return;
    set3(chest, a->position.x, a->position.y + (a->height > 0.0f && a->height < 20.0f ? a->height * 0.6f : 1.0f),
         a->position.z);
    for (i = 0; i < 3; i++) {
        const float *d = a->light.directions[i];
        const float *c = a->light.colors[i];
        float len = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        float from[3];
        int r = (int)(fminf(fmaxf(c[0], 0.0f), 1.0f) * 255.0f), g = (int)(fminf(fmaxf(c[1], 0.0f), 1.0f) * 255.0f),
            b = (int)(fminf(fmaxf(c[2], 0.0f), 1.0f) * 255.0f);

        if (len < 0.001f || (r | g | b) == 0)
            continue;
        /* The light shines along the direction: its source is behind the chest. */
        set3(from, chest[0] - d[0] / len * 2.0f, chest[1] - d[1] / len * 2.0f, chest[2] - d[2] / len * 2.0f);
        zdbg_world_line(from, chest, RGBA(r < 60 ? 60 : r, g < 60 ? 60 : g, b < 60 ? 60 : b, 255));
        zdbg_world_sphere(from, 0.15f, RGBA(r < 60 ? 60 : r, g < 60 ? 60 : g, b < 60 ? 60 : b, 255));
        x2_debug_world_label(from, RGBA(255, 255, 255, 255), "%s %d (%.2f %.2f %.2f)", zstr_get("x2.world.light"), i + 1,
                        (double)c[0], (double)c[1], (double)c[2]);
    }
    x2_debug_world_label(chest, RGBA(200, 200, 200, 255), "%s (%.2f %.2f %.2f)", zstr_get("x2.world.ambient"),
                    (double)a->light.ambient[0], (double)a->light.ambient[1], (double)a->light.ambient[2]);
}

/* ---- Joints ----
 *
 * The hierarchy's nodes are numbered as the motion solver and the joint drawer number the global matrices
 * (pMotionGlobalMat): the two locators, the main joints (the first jointCount nodes, the locators among them), the two
 * further joint tables, the face (skip) nodes, the dynamics nodes (hair and cloth, of variable size) and the static
 * nodes (attach points). Each table's record names its parent node. */

#define NODE_MAX 512
enum { NODE_LOCATOR, NODE_JOINT, NODE_SKIP, NODE_DYNAMICS, NODE_STATIC };

/* Writes the parent node and the kind of every node of the hierarchy and returns the node count (0 for a hierarchy
 * that does not fit). */
static int node_table(const TiHrcData *hrc, int *parents, unsigned char *kinds) {
    const TiHrcJoint *joint2 = (const TiHrcJoint *)((const char *)hrc + hrc->joint2Offset);
    const TiHrcJoint *joint3 = (const TiHrcJoint *)((const char *)hrc + hrc->joint3Offset);
    const TiHrcSkip *skips = (const TiHrcSkip *)((const char *)hrc + hrc->skipOffset);
    const TiHrcDynamics *dynamics = (const TiHrcDynamics *)((const char *)hrc + hrc->dynamicsOffset);
    const TiHrcStatic *statics = (const TiHrcStatic *)((const char *)hrc + hrc->staticOffset);
    int n = 0, i;
    const int total = hrc->jointCount + hrc->joint2Count + hrc->joint3Count + hrc->skipCount + hrc->dynamicsCount +
                      hrc->staticCount;

    if (hrc->jointCount < 2 || total > NODE_MAX || total > (int)hrc->transformCount)
        return 0;
    for (i = 0; i < 2; i++, n++) {
        parents[n] = hrc->locators[i].parent;
        kinds[n] = NODE_LOCATOR;
    }
    for (i = 0; i < hrc->jointCount - 2; i++, n++) {
        parents[n] = hrc->joints[i].parent;
        kinds[n] = NODE_JOINT;
    }
    for (i = 0; i < hrc->joint2Count; i++, n++) {
        parents[n] = joint2[i].parent;
        kinds[n] = NODE_JOINT;
    }
    for (i = 0; i < hrc->joint3Count; i++, n++) {
        parents[n] = joint3[i].parent;
        kinds[n] = NODE_JOINT;
    }
    for (i = 0; i < hrc->skipCount; i++, n++) {
        parents[n] = skips[i].parent;
        kinds[n] = NODE_SKIP;
    }
    for (i = 0; i < hrc->dynamicsCount; i++, n++) {
        parents[n] = dynamics->parent;
        kinds[n] = NODE_DYNAMICS;
        dynamics = (const TiHrcDynamics *)((const char *)(dynamics + 1) +
                                           ((dynamics->sphereCount + dynamics->matrixCount + dynamics->capsuleCount) << 4));
    }
    for (i = 0; i < hrc->staticCount; i++, n++) {
        parents[n] = statics[i].transform.parent;
        kinds[n] = NODE_STATIC;
    }
    return n;
}

/* The world point of node t: the global matrix's translation through the actor's own matrix. */
static int joint_point(const XenoActor *a, int t, float out[3]) {
    const XenoMatrix *global = a->pMotionGlobalMat;
    const float *m = a->localMatrix.m[0];
    const float *g;
    float x, y, z;

    if (global == 0)
        return 0;
    g = global[t].m[3];
    x = g[0];
    y = g[1];
    z = g[2];
    out[0] = x * m[0] + y * m[4] + z * m[8] + m[12];
    out[1] = x * m[1] + y * m[5] + z * m[9] + m[13];
    out[2] = x * m[2] + y * m[6] + z * m[10] + m[14];
    return isfinite(out[0]) && isfinite(out[1]) && isfinite(out[2]);
}

static void emit_joints(int numbers) {
    int i;

    if (x2_XenoActorActiveTable == 0)
        return;
    for (i = 0; i < x2_XenoActorPoolCount; i++) {
        const XenoActor *a = x2_XenoActorActiveTable[i];
        int parents[NODE_MAX], count, t;
        unsigned char kinds[NODE_MAX];
        uint32_t colour = palette(i, 255);

        if (a == 0 || a->parent != 0 || (a->drawFlags & 0x4) || a->pMotionGlobalMat == 0 || a->pack.hrcData == 0)
            continue;
        count = node_table(a->pack.hrcData, parents, kinds);
        zdbg_world_pick_tag((uint64_t)i + 1);
        for (t = 0; t < count; t++) {
            float p[3], q[3];
            /* The hair and cloth nodes are lighter, the attach points of the weapons and accessories yellow. */
            uint32_t node_colour = kinds[t] == NODE_DYNAMICS ? RGBA(255, 255, 255, 255)
                                   : kinds[t] == NODE_STATIC ? RGBA(255, 220, 120, 255)
                                                             : colour;

            if (!joint_point(a, t, p))
                continue;
            if (numbers) {
                x2_debug_world_label(p, node_colour, "%d", t);
                continue;
            }
            zdbg_world_sphere(p, 0.03f, node_colour);
            if (parents[t] >= 0 && parents[t] < count && parents[t] != t && joint_point(a, parents[t], q))
                zdbg_world_line(q, p, kinds[t] == NODE_JOINT || kinds[t] == NODE_LOCATOR ? palette(i, 200) : node_colour);
        }
    }
}

static void emit_skeletons(void *user) {
    (void)user;
    emit_joints(0);
}

static void emit_joint_numbers(void *user) {
    (void)user;
    emit_joints(1);
}

static void describe_actor_tag(void *user, uint64_t tag, char *out, size_t size) {
    (void)user;
    x2_debug_world_actor_text((int)tag - 1, out, size);
}

/* ---- Battle units ---- */

static const char *need_battle(void *user) {
    int i;
    (void)user;

    if (!x2_boot_in_game())
        return "x2.world.need_game";
    for (i = 0; i < 8; i++) {
        if (x2_debug_world_unit(i) != 0)
            return 0;
    }
    return "x2.world.need_battle";
}

static void emit_battle_units(void *user) {
    int i;
    (void)user;

    for (i = 0; i < 8; i++) {
        const BattleUnit *u = x2_debug_world_unit(i);
        const XenoActor *a;
        float at[3], label[3];
        uint32_t colour = i < 3 ? RGBA(90, 220, 255, 255) : RGBA(255, 120, 90, 255);

        if (u == 0 || (a = u->unit) == 0)
            continue;
        zdbg_world_pick_tag((uint64_t)i + 1);
        set3(at, a->position.x, a->position.y, a->position.z);
        zdbg_world_circle(at, a->radius > 0.01f && a->radius < 20.0f ? a->radius : 0.5f, 1, colour);
        set3(label, at[0], at[1] + (a->height > 0.0f && a->height < 20.0f ? a->height : 1.5f), at[2]);
        if (u->stats != 0)
            x2_debug_world_label(label, colour, "%s %d %s, %d/%d", zstr_get("x2.world.slot"), i,
                            zstr_get(i < 3 ? "x2.world.party" : "x2.world.enemy"), u->stats->hp, u->stats->maxHp);
        else
            x2_debug_world_label(label, colour, "%s %d", zstr_get("x2.world.slot"), i);
    }
}

static void describe_battle_unit(void *user, uint64_t tag, char *out, size_t size) {
    int i = (int)tag - 1;
    const BattleUnit *u;
    (void)user;

    out[0] = 0;
    if (i < 0 || i >= 8 || (u = x2_debug_world_unit(i)) == 0)
        return;
    snprintf(out, size, zstr_get("x2.world.pick.battle_unit"), i, zstr_get(i < 3 ? "x2.world.party" : "x2.world.enemy"),
             u->stats != 0 ? u->stats->hp : 0, u->stats != 0 ? u->stats->maxHp : 0);
}

/* ---- Registration ---- */

void x2_debug_world_map_register(void) {
    x2_debug_world_add_layer("x2.walk_mesh", "walk_mesh", emit_walk, describe_triangle, need_game);
    x2_debug_world_add_layer("x2.actor_ground", "actor_ground", emit_actor_ground, describe_triangle, need_game);
    x2_debug_world_add_layer("x2.exits", "exits", emit_exits, describe_triangle, need_game);
    x2_debug_world_add_layer("x2.territories", "territories", emit_territories, describe_triangle, need_game);
    x2_debug_world_add_layer("x2.keep_off", "keep_off", emit_keep_off, describe_triangle, need_game);
    x2_debug_world_add_layer("x2.camera_zones", "camera_zones", emit_camera_zones, describe_triangle, need_game);
    x2_debug_world_add_layer("x2.camera_surfaces", "camera_surfaces", emit_camera_surfaces, describe_triangle, need_game);
    x2_debug_world_add_layer("x2.footsteps", "footsteps", emit_footsteps, describe_triangle, need_game);
    x2_debug_world_add_layer("x2.light_areas", "light_areas", emit_light_areas, describe_triangle, need_game);
    x2_debug_world_add_layer("x2.triggers", "triggers", emit_triggers, describe_trigger, need_game);
    x2_debug_world_add_layer("x2.enemies", "enemies", emit_enemies, describe_enemy, need_game);
    x2_debug_world_add_layer("x2.ladders", "ladders", emit_ladders, describe_ladder, need_game);
    x2_debug_world_add_layer("x2.lights", "lights", emit_lights, 0, need_game);
    x2_debug_world_add_layer("x2.skeletons", "skeletons", emit_skeletons, describe_actor_tag, need_game);
    x2_debug_world_add_layer("x2.joint_numbers", "joint_numbers", emit_joint_numbers, describe_actor_tag, need_game);
    x2_debug_world_add_layer("x2.battle_units", "battle_units", emit_battle_units, describe_battle_unit, need_battle);
    x2_debug_world_stage_register();
}
