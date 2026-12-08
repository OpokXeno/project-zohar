/* The world layers of Episode III's debug overlay, see x3_debug_world.h. Only reads the game's records. */
#include "x3_debug_world.h"

#include "x3_battle_tools.h"
#include "x3_boot.h"
#include "x3_freecam.h"
#include "main/battle_shared.h"
#include "main/battle_stats.h"
#include "main/fieldAiSlots.h"
#include "main/mapUnitKinds.h"
#include "main/nml_model_set.h"
#include "main/rg_dispmodel.h"
#include "main/stageState.h"
#include "main/TiMRPackage.h"
#include "main/TiXacAnimCurve.h"
#include "main/undulate.h"
#include "main/xenoActor.h"
#include "main/xgl_2.h"
#include "main/xgl_render.h"
#include "ov02/formation_records.h"
#include "ov02/unit_tbl.h"

#include "zohar/zdbg.h"
#include "zohar/zdbg_content.h"
#include "zohar/zdbg_world.h"
#include "zohar/zlog.h"
#include "zohar/zstr.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

extern RgDispModel x3_gMapUnitTable[RG_DISPMODEL_SLOT_COUNT];
extern XenoActor **x3_XenoActorActiveTable;
extern int x3_XenoActorPoolCount;
XenoActor *x3_XenoActorPoolGet(int pooledActorIndex);

#define RGBA(r, g, b, a) ((uint32_t)(r) | (uint32_t)(g) << 8 | (uint32_t)(b) << 16 | (uint32_t)(a) << 24)

/* Studio cameras 0 and 1 exist (xgl_studio.c). */
#define STUDIO_CAMERAS 2
/* RgDispModel.modelFlags: bit 0 a live unit. */
#define UNIT_LIVE 0x1
/* The group types of the collision block (undulate.h, maps-and-collision.md). */
#define GROUP_FLOOR 0x0100
#define GROUP_CAMERA_GUIDE 0x0200
#define GROUP_CAMERA_AREA 0x0400
#define GROUP_CAMERA_MESH 0x0600
#define GROUP_SOUND_AREA 0x0700
#define GROUP_FLOOR_LIGHT 0x0A00
#define GROUP_KEEP_OFF 0x0B00
/* The tags of the shapes for the pick tool: the layer above bit 40, the entry plus one above bit 24, the record or
 * slot plus one below. */
#define TAG(layer, entry, index) ((uint64_t)(layer) << 40 | (uint64_t)((entry) + 1) << 24 | (uint64_t)((index) + 1))
#define TAG_LAYER(tag) ((int)((tag) >> 40))
#define TAG_ENTRY(tag) ((int)(((tag) >> 24) & 0xFFFF) - 1)
#define TAG_INDEX(tag) ((int)((tag) & 0xFFFFFF) - 1)
enum {
    LAYER_UNITS = 1,
    LAYER_MESH,
    LAYER_EXITS,
    LAYER_MARKERS,
    LAYER_TRIGGERS,
    LAYER_ENEMIES,
    LAYER_BATTLE,
    LAYER_ACTOR,
    LAYER_BATTLE_POS
};

static int sLabelRange = 30;

static void set3(float *out, float x, float y, float z) {
    out[0] = x;
    out[1] = y;
    out[2] = z;
}

static const XenoActor *player_actor(void) {
    const RgDispModel *player = x3_RgDispModelFindByKey(0);

    return player != 0 ? player->actor : 0;
}

static int reference_point(float out[3]) {
    const XenoActor *player = player_actor();
    int id;

    if (player != 0) {
        set3(out, player->position.x, player->position.y, player->position.z);
        return 1;
    }
    for (id = 0; id < STUDIO_CAMERAS; id++) {
        const XglCamera *camera = x3_xglStudioGetCamera2(id);

        if (camera != 0 && camera->active == 1) {
            set3(out, camera->travel.position.x, camera->travel.position.y, camera->travel.position.z);
            return 1;
        }
    }
    return 0;
}

static void world_label(const float at[3], uint32_t colour, const char *format, ...) ZOHAR_PRINTF(3, 4);
static void world_label(const float at[3], uint32_t colour, const char *format, ...) {
    char buffer[128];
    va_list args;

    if (sLabelRange > 0) {
        float ref[3];

        if (reference_point(ref)) {
            const float dx = at[0] - ref[0], dy = at[1] - ref[1], dz = at[2] - ref[2];
            const float limit = (float)sLabelRange;

            if (dx * dx + dy * dy + dz * dz > limit * limit)
                return;
        }
    }
    va_start(args, format);
    vsnprintf(buffer, sizeof(buffer), format, args);
    va_end(args);
    zdbg_world_text(at, colour, "%s", buffer);
}

static uint32_t palette(int index, int alpha) {
    static const unsigned char rgb[8][3] = {
        {100, 220, 255}, {255, 190, 80},  {120, 255, 140}, {255, 120, 180},
        {190, 150, 255}, {255, 240, 100}, {100, 255, 220}, {255, 140, 100},
    };
    const unsigned char *c = rgb[(unsigned)index & 7u];

    return RGBA(c[0], c[1], c[2], alpha);
}

/* The behaviour record of a field slot (section 7, BehaviourRecord of slotBehaviours.c): the home point, its facing and
 * the radius the slot keeps to. */
typedef struct BehaviourView {
    unsigned char unk_00[0x10];
    float home[4];         /* +0x10 */
    float homeFacing;      /* +0x20 */
    float territoryRadius; /* +0x24 */
} BehaviourView;

/* ---- The view ---- */

/* The camera of the picture: the first active studio camera. Its view matrix takes the world to clip space, and its
 * screen scale and offset take the result to the drawing area of 4096 units with the picture centred on 2048. While
 * the free camera draws, this camera holds its pose (x3_freecam.h), so the shapes match the picture. */
static bool view_source(void *user, ZdbgWorldView *out) {
    const XglCamera *camera = 0;
    int id;
    float origin_x, origin_y;

    (void)user;
    if (!x3_boot_in_game())
        return false;
    for (id = 0; id < STUDIO_CAMERAS; id++) {
        const XglCamera *candidate = x3_xglStudioGetCamera2(id);

        if (candidate != 0 && candidate->active == 1) {
            camera = candidate;
            break;
        }
    }
    if (camera == 0)
        return false;
    origin_x = 2048.0f - (float)(x3_gRenderStateBlock.frame_width / 2);
    origin_y = 2048.0f - (float)(x3_gRenderStateBlock.frame_height / 2);
    memcpy(out->m, camera->volume[0].viewMatrix, sizeof(out->m));
    out->scale[0] = camera->screen.screenScale.x;
    out->scale[1] = camera->screen.screenScale.y;
    out->offset[0] = camera->screen.screenOffset.x - origin_x;
    out->offset[1] = camera->screen.screenOffset.y - origin_y;
    out->width = (float)x3_gRenderStateBlock.frame_width;
    out->height = (float)x3_gRenderStateBlock.frame_height;
    return true;
}

static const char *need_game(void *user) {
    (void)user;
    return x3_boot_in_game() ? 0 : "x3.world.need_game";
}

static const char *need_place(void *user) {
    (void)user;
    if (!x3_boot_in_game())
        return "x3.world.need_game";
    return x3_stateBlockGet()->collisionData ? 0 : "x3.world.need_place";
}

static const char *need_battle(void *user) {
    (void)user;
    return x3_battle_tools_in_battle() ? 0 : "x3.world.need_battle";
}

static void add_layer(const char *id, const char *key, void (*emit)(void *),
                      void (*describe)(void *, uint64_t, char *, size_t), const char *(*unavailable)(void *),
                      void *user) {
    ZdbgWorldLayerDesc d;
    char title[64], help[64];

    memset(&d, 0, sizeof(d));
    snprintf(title, sizeof(title), "x3.world.%s.title", key);
    snprintf(help, sizeof(help), "x3.world.%s.help", key);
    d.id = id;
    d.title_key = title;
    d.help_key = help;
    d.emit = emit;
    d.user = user;
    d.unavailable = unavailable;
    d.describe = describe;
    zdbg_add_world_layer(&d);
}

static void add_plain_layer(const char *id, const char *title, const char *help, void (*emit)(void *),
                            void (*describe)(void *, uint64_t, char *, size_t), const char *(*unavailable)(void *),
                            void *user) {
    ZdbgWorldLayerDesc d;

    memset(&d, 0, sizeof(d));
    d.id = id;
    d.title_key = title;
    d.help_key = help;
    d.emit = emit;
    d.user = user;
    d.unavailable = unavailable;
    d.describe = describe;
    zdbg_add_world_layer(&d);
}

/* ---- The map units ---- */

const char *x3_debug_world_kind_name(uint32_t kind) {
    static const struct {
        uint32_t bit;
        const char *name;
    } names[] = {
        {0x1, "player"},        {0x2, "person"},     {0x4, "cast"},           {0x10, "breakable part"},
        {0x40, "breakable"},    {0x80, "invisible"}, {0x100, "door"},         {0x200, "box"},
        {0x400, "pickup"},      {0x1000, "locator"}, {0x2000, "map part"},    {0x4000, "script effect"},
        {0x8000, "save point"}, {0x10000, "trap"},   {0x20000, "child part"},
    };
    size_t i;

    for (i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
        if (kind & names[i].bit)
            return names[i].name;
    }
    return "unit";
}

static uint32_t kind_colour(uint32_t kind) {
    if (kind & 0x1)
        return RGBA(90, 255, 120, 255);
    if (kind & 0x4)
        return RGBA(255, 90, 90, 255);
    if (kind & 0x2)
        return RGBA(120, 200, 255, 255);
    if (kind & (0x100 | 0x200 | 0x400 | 0x8000))
        return RGBA(255, 210, 90, 255);
    if (kind & 0x1000)
        return RGBA(255, 120, 255, 255);
    return RGBA(200, 200, 200, 200);
}

static int unit_live(const RgDispModel *unit) {
    return (unit->modelFlags & UNIT_LIVE) && unit->actor != 0;
}

void x3_debug_world_unit_text(const RgDispModel *unit, char *out, size_t size) {
    const XenoActor *actor;
    const PxyModelHeader *model;

    if (size == 0)
        return;
    out[0] = 0;
    if (!unit || !unit_live(unit))
        return;
    actor = unit->actor;
    model = actor->rsrc[XAct_Rsrc_MDL];
    snprintf(out, size,
             "Map unit %d: key %d, %s (kinds 0x%x), ground keep id %d\nat %.2f %.2f %.2f, facing %.2f\nmodel %.32s",
             (int)(unit - x3_gMapUnitTable), unit->lookupKey, x3_debug_world_kind_name(unit->spawnKind),
             unit->spawnKind, unit->id, (double)actor->position.x, (double)actor->position.y, (double)actor->position.z,
             (double)actor->rotation.y, model ? model->name : "(none)");
}

static void emit_units(void *user) {
    int i;

    (void)user;
    for (i = 0; i < RG_DISPMODEL_SLOT_COUNT; i++) {
        const RgDispModel *unit = &x3_gMapUnitTable[i];
        const XenoActor *actor;
        float at[3], tip[3], top[3];
        float radius;
        uint32_t colour;

        if (!unit_live(unit))
            continue;
        actor = unit->actor;
        colour = kind_colour(unit->spawnKind);
        radius = actor->radius > 0.0f ? actor->radius : 0.3f;
        set3(at, actor->position.x, actor->position.y, actor->position.z);
        set3(tip, at[0] + sinf(actor->rotation.y) * radius * 2.0f, at[1],
             at[2] + cosf(actor->rotation.y) * radius * 2.0f);
        set3(top, at[0], at[1] + actor->height, at[2]);
        zdbg_world_pick_tag(TAG(LAYER_UNITS, 0, i));
        zdbg_world_circle(at, radius, 1, colour);
        zdbg_world_line(at, tip, colour);
        if (actor->height != 0.0f)
            zdbg_world_line(at, top, colour);
        world_label(at, colour, "%d %s", unit->lookupKey, x3_debug_world_kind_name(unit->spawnKind));
    }
    zdbg_world_pick_tag(0);
}

static void describe_unit(void *user, uint64_t tag, char *out, size_t size) {
    const int slot = TAG_INDEX(tag);

    (void)user;
    if (slot >= 0 && slot < RG_DISPMODEL_SLOT_COUNT)
        x3_debug_world_unit_text(&x3_gMapUnitTable[slot], out, size);
}

/* ---- The camera ---- */

/* Studio camera 0's position and the direction it looks in, for the free camera. */
static void emit_camera(void *user) {
    const XglCamera *camera = x3_xglStudioGetCamera2(0);
    CameraTravel saved;
    const CameraTravel *travel;
    float at[3], ahead[3];
    const uint32_t colour = RGBA(255, 255, 255, 255);

    (void)user;
    if (!camera)
        return;
    travel = x3_freecam_game_camera(&saved) ? &saved : &camera->travel;
    set3(at, travel->position.x, travel->position.y, travel->position.z);
    /* The rotation is about x and y in radians; the camera looks down local -Z (-row 2 of travel->transform). */
    set3(ahead, at[0] - sinf(travel->rotation.y) * cosf(travel->rotation.x) * 2.0f,
         at[1] + sinf(travel->rotation.x) * 2.0f, at[2] - cosf(travel->rotation.y) * cosf(travel->rotation.x) * 2.0f);
    zdbg_world_sphere(at, 0.2f, colour);
    zdbg_world_line(at, ahead, colour);
    world_label(at, colour, "fov %.2f", (double)travel->fov);
}

/* ---- The collision block ---- */

/* The groups of the block: types whose high byte is high (0x04 for 0x04xx), or the whole type when exact. */
typedef void (*EntryVisit)(const unsigned char *block, const MapFixupGroup *group, int entry_number,
                           const unsigned char *entry, void *user);

static void each_entry(unsigned type, int exact, EntryVisit visit, void *user) {
    const unsigned char *block = x3_stateBlockGet()->collisionData;
    const MapFixupBlock *header = (const MapFixupBlock *)block;
    int g, e;

    if (!block)
        return;
    for (g = 0; g < header->groupCount; g++) {
        const MapFixupGroup *group = (const MapFixupGroup *)(block + header->groupOffsets[g]);

        if (exact ? group->groupType != type : (group->groupType & 0xFF00) != type)
            continue;
        for (e = 0; e < group->entryCount; e++)
            visit(block, group, e, block + group->entryOffsets[e], user);
    }
}

/* The kind code of a record of a mesh entry, falling back to record->kind when there is no kind table (undulate.c). */
static int record_kind(const unsigned char *block, const MapFixupEntryData *entry, const MapRecord *record) {
    if (entry->kindTableOffset == 0)
        return record->kind;
    return ((const MapRecordKind *)(block + entry->kindTableOffset))[record->kind].kindCode;
}

/* The walk classes of a floor kind code (undulate.c, gameLoop.c): walls, no floor, exits, elevators, the special
 * grounds (high halfword 0x10000) and plain floor. */
static uint32_t floor_colour(int code, int alpha) {
    const unsigned int ucode = (unsigned int)code;

    if (code < 0)
        return RGBA(160, 160, 160, alpha);
    if ((ucode & 0xFFFF0000u) == 0x10000u)
        return RGBA(230, 220, 90, alpha);
    if ((ucode & ~0xFFu) == 0x100u)
        return RGBA(255, 80, 220, alpha);
    if ((ucode & ~0xFFu) == 0x200u)
        return RGBA(255, 170, 60, alpha);
    if (code == 4)
        return RGBA(80, 80, 255, alpha);
    if ((ucode & 0xFFFFFF0Fu) == 3u)
        return RGBA(255, 90, 70, alpha);
    return RGBA(90, 220, 120, alpha);
}

typedef struct MeshDraw {
    int layer;
    int by_kind; /* the colour of a record from its kind code (the walk mesh) */
    int exits;   /* only the records whose kind is an exit */
    uint32_t colour;
} MeshDraw;

static void draw_records(const Vector4 *vertices, const MapRecord *records, int count, const unsigned char *block,
                         const MapFixupEntryData *mesh, int entry_number, const MeshDraw *draw) {
    int r;

    for (r = 0; r < count; r++) {
        const MapRecord *record = &records[r];
        const Vector4 *v0 = &vertices[record->vertexIndex[0]];
        const Vector4 *v1 = &vertices[record->vertexIndex[1]];
        const Vector4 *v2 = &vertices[record->vertexIndex[2]];
        const int code = mesh ? record_kind(block, mesh, record) : -1;
        float a[3], b[3], c[3];
        uint32_t line = draw->colour, fill = 0;

        if (draw->exits && (code < 0 || ((unsigned int)code & ~0xFFu) != 0x100u))
            continue;
        if (draw->by_kind || draw->exits) {
            line = floor_colour(code, 220);
            fill = floor_colour(code, 50);
        }
        set3(a, v0->x, v0->y, v0->z);
        set3(b, v1->x, v1->y, v1->z);
        set3(c, v2->x, v2->y, v2->z);
        zdbg_world_pick_tag(TAG(draw->layer, entry_number, r));
        zdbg_world_triangle(a, b, c, line, fill);
        if (draw->exits) {
            float mid[3];

            set3(mid, (a[0] + b[0] + c[0]) / 3.0f, (a[1] + b[1] + c[1]) / 3.0f, (a[2] + b[2] + c[2]) / 3.0f);
            world_label(mid, line, "%d", (code & 0xFF) + 1);
        }
    }
    zdbg_world_pick_tag(0);
}

static void visit_mesh(const unsigned char *block, const MapFixupGroup *group, int entry_number,
                       const unsigned char *entry, void *user) {
    const MapFixupEntryData *mesh = (const MapFixupEntryData *)entry;

    (void)group;
    if (mesh->verticesOffset == 0)
        return;
    draw_records((const Vector4 *)(block + mesh->verticesOffset), mesh->records, mesh->recordCount, block, mesh,
                 entry_number, user);
}

static void visit_keep_off(const unsigned char *block, const MapFixupGroup *group, int entry_number,
                           const unsigned char *entry, void *user) {
    const MapSweepEntryData *sweep = (const MapSweepEntryData *)entry;
    float low[3], high[3];

    (void)group;
    set3(low, sweep->xMin, sweep->yMin, sweep->zMin);
    set3(high, sweep->xMax, sweep->yMax, sweep->zMax);
    zdbg_world_box(low, high, RGBA(255, 140, 0, 160));
    if (sweep->verticesOffset != 0)
        draw_records((const Vector4 *)(block + sweep->verticesOffset), sweep->records, sweep->recordCount, block, 0,
                     entry_number, user);
}

/* A camera area (0x04xx): the planes table holds the upper and the lower corner of its box. */
static void visit_camera_area(const unsigned char *block, const MapFixupGroup *group, int entry_number,
                              const unsigned char *entry, void *user) {
    const MapFixupEntryData *area = (const MapFixupEntryData *)entry;
    const Vector4 *corners;
    float low[3], high[3], mid[3];
    const uint32_t colour = RGBA(120, 200, 255, 200);

    (void)user;
    (void)entry_number;
    if (area->planesOffset == 0)
        return;
    corners = (const Vector4 *)(block + area->planesOffset);
    set3(high, corners[0].x, corners[0].y, corners[0].z);
    set3(low, corners[1].x, corners[1].y, corners[1].z);
    set3(mid, (low[0] + high[0]) / 2.0f, (low[1] + high[1]) / 2.0f, (low[2] + high[2]) / 2.0f);
    zdbg_world_box(low, high, colour);
    world_label(mid, colour, "%04x.%d", group->groupType, area->keepId);
}

static void emit_mesh(void *user) {
    const MeshDraw *draw = user;
    static const unsigned types[] = {GROUP_FLOOR, GROUP_CAMERA_MESH, GROUP_SOUND_AREA, GROUP_FLOOR_LIGHT,
                                     GROUP_CAMERA_GUIDE};
    unsigned type = GROUP_FLOOR;

    if (draw->layer >= 100 && draw->layer - 100 < (int)(sizeof(types) / sizeof(types[0])))
        type = types[draw->layer - 100];
    each_entry(type, 1, visit_mesh, user);
}

static void emit_keep_off(void *user) {
    each_entry(GROUP_KEEP_OFF, 0, visit_keep_off, user);
}

static void emit_camera_areas(void *user) {
    each_entry(GROUP_CAMERA_AREA, 0, visit_camera_area, user);
}

/* The record of a tag in the mesh of the given group type. */
static void describe_record(unsigned type, uint64_t tag, char *out, size_t size) {
    const unsigned char *block = x3_stateBlockGet()->collisionData;
    const MapFixupBlock *header = (const MapFixupBlock *)block;
    int g;

    out[0] = 0;
    if (!block)
        return;
    for (g = 0; g < header->groupCount; g++) {
        const MapFixupGroup *group = (const MapFixupGroup *)(block + header->groupOffsets[g]);
        const MapFixupEntryData *mesh;
        const int entry = TAG_ENTRY(tag), record = TAG_INDEX(tag);

        if (group->groupType != type || entry < 0 || entry >= group->entryCount)
            continue;
        mesh = (const MapFixupEntryData *)(block + group->entryOffsets[entry]);
        if (record < 0 || record >= mesh->recordCount)
            return;
        snprintf(out, size, "Group 0x%04x entry %d (keep id %d), record %d: kind code 0x%x", type, entry, mesh->keepId,
                 record, record_kind(block, mesh, &mesh->records[record]));
        return;
    }
}

static void describe_mesh(void *user, uint64_t tag, char *out, size_t size) {
    const MeshDraw *draw = user;
    static const unsigned types[] = {GROUP_FLOOR, GROUP_CAMERA_MESH, GROUP_SOUND_AREA, GROUP_FLOOR_LIGHT,
                                     GROUP_CAMERA_GUIDE};

    describe_record(draw->layer >= 100 ? types[draw->layer - 100] : GROUP_FLOOR, tag, out, size);
}

/* ---- Jump points and markers ---- */

static void emit_jump_points(void *user) {
    const GameStateBlock *state = x3_stateBlockGet();
    int i;
    const uint32_t colour = RGBA(255, 80, 220, 255);

    (void)user;
    for (i = 0; i < JUMP_POINT_COUNT; i++) {
        const JumpPoint *point = &state->jumpPoints[i];
        float at[3];

        if (point->id == -1)
            continue;
        set3(at, point->x, point->y, point->z);
        zdbg_world_pick_tag(TAG(LAYER_EXITS, 0, i));
        zdbg_world_sphere(at, 0.3f, colour);
        world_label(at, colour, "%d > %d.%d", point->id, point->destinationPlace, point->destinationEntry);
    }
    zdbg_world_pick_tag(0);
}

static void describe_jump_point(void *user, uint64_t tag, char *out, size_t size) {
    const int i = TAG_INDEX(tag);
    const JumpPoint *point;

    (void)user;
    out[0] = 0;
    if (i < 0 || i >= JUMP_POINT_COUNT)
        return;
    point = &x3_stateBlockGet()->jumpPoints[i];
    snprintf(out, size, "Jump point %d (id %d) to place %d entry %d, at %.2f %.2f %.2f", i, point->id,
             point->destinationPlace, point->destinationEntry, (double)point->x, (double)point->y, (double)point->z);
}

static void emit_markers(void *user) {
    const GameStateBlock *state = x3_stateBlockGet();
    int i, count;
    const uint32_t colour = RGBA(255, 255, 120, 255);

    (void)user;
    if (!state->markerTable || !state->markerEntries)
        return;
    count = state->markerTable->recordCount;
    for (i = 0; i < count; i++) {
        const VecEntry *marker = &state->markerEntries[i];
        float at[3], top[3];

        set3(at, marker->x, marker->y, marker->z);
        set3(top, marker->x, marker->y + 0.5f, marker->z);
        zdbg_world_pick_tag(TAG(LAYER_MARKERS, 0, i));
        zdbg_world_line(at, top, colour);
        zdbg_world_circle(at, 0.2f, 1, colour);
        world_label(top, colour, "%d", marker->id);
    }
    zdbg_world_pick_tag(0);
}

static void describe_marker(void *user, uint64_t tag, char *out, size_t size) {
    const GameStateBlock *state = x3_stateBlockGet();
    const int i = TAG_INDEX(tag);

    (void)user;
    out[0] = 0;
    if (!state->markerTable || !state->markerEntries || i < 0 || i >= state->markerTable->recordCount)
        return;
    snprintf(out, size, "Marker %d: id %d, value %d, at %.2f %.2f %.2f", i, state->markerEntries[i].id,
             state->markerEntries[i].value, (double)state->markerEntries[i].x, (double)state->markerEntries[i].y,
             (double)state->markerEntries[i].z);
}

/* ---- Locator triggers ---- */

static void emit_triggers(void *user) {
    int i;

    (void)user;
    for (i = 0; i < RG_DISPMODEL_SLOT_COUNT; i++) {
        const RgDispModel *unit = &x3_gMapUnitTable[i];
        const LocatorRecord *locator;
        float a[3], b[3], a_top[3], b_top[3], facing[3];
        uint32_t colour;

        if (!(unit->modelFlags & UNIT_LIVE) || !(unit->spawnKind & 0x1000))
            continue;
        locator = &unit->block.locator;
        colour = locator->cleared ? RGBA(150, 150, 150, 200) : RGBA(255, 120, 255, 255);
        set3(a, locator->pointA.x, locator->pointA.y - locator->halfHeight, locator->pointA.z);
        set3(b, locator->pointB.x, locator->pointA.y - locator->halfHeight, locator->pointB.z);
        set3(a_top, locator->pointA.x, locator->pointA.y + locator->halfHeight, locator->pointA.z);
        set3(b_top, locator->pointB.x, locator->pointA.y + locator->halfHeight, locator->pointB.z);
        set3(facing, (a[0] + b[0]) / 2.0f + locator->sinValue, locator->pointA.y,
             (a[2] + b[2]) / 2.0f + locator->cosValue);
        zdbg_world_pick_tag(TAG(LAYER_TRIGGERS, 0, i));
        zdbg_world_line(a, b, colour);
        zdbg_world_line(a_top, b_top, colour);
        zdbg_world_line(a, a_top, colour);
        zdbg_world_line(b, b_top, colour);
        set3(a_top, (a[0] + b[0]) / 2.0f, locator->pointA.y, (a[2] + b[2]) / 2.0f);
        zdbg_world_line(a_top, facing, colour);
        world_label(a_top, colour, "%d k%d", unit->lookupKey, locator->triggerKind);
    }
    zdbg_world_pick_tag(0);
}

static void describe_trigger(void *user, uint64_t tag, char *out, size_t size) {
    const int i = TAG_INDEX(tag);
    const LocatorRecord *locator;

    (void)user;
    out[0] = 0;
    if (i < 0 || i >= RG_DISPMODEL_SLOT_COUNT)
        return;
    locator = &x3_gMapUnitTable[i].block.locator;
    snprintf(out, size, "Locator unit %d, key %d: trigger kind %d, buttons 0x%x, fan angle %.2f, %s", i,
             x3_gMapUnitTable[i].lookupKey, locator->triggerKind, locator->buttonMask, (double)locator->angle,
             locator->cleared ? "cleared" : "armed");
}

/* ---- Field enemies ---- */

static void emit_enemies(void *user) {
    unsigned n;

    (void)user;
    for (n = 0; n < x3_gFieldAiWork[0].slotCount; n++) {
        const SlotBinding *binding = x3_slotBindingFetch((s32)n);
        const BehaviourView *behaviour;
        const XenoActor *actor;
        float home[3], ahead[3], at[3];
        const uint32_t colour = RGBA(255, 90, 90, 220);

        if (!binding || !(binding->bindingBits & SLOT_BIND_BEHAVIOUR) || !binding->runtime)
            continue;
        behaviour = (const BehaviourView *)x3_slotSectionGet((s32)n, 0, 7);
        actor = x3_slotBindingActor(binding);
        if (!behaviour)
            continue;
        set3(home, behaviour->home[0], behaviour->home[1], behaviour->home[2]);
        set3(ahead, home[0] + sinf(behaviour->homeFacing), home[1], home[2] + cosf(behaviour->homeFacing));
        zdbg_world_pick_tag(TAG(LAYER_ENEMIES, 0, (int)n));
        if (behaviour->territoryRadius > 0.0f)
            zdbg_world_circle(home, behaviour->territoryRadius, 1, colour);
        zdbg_world_line(home, ahead, colour);
        world_label(home, colour, "%u", n);
        if (actor) {
            set3(at, actor->position.x, actor->position.y, actor->position.z);
            zdbg_world_line(home, at, RGBA(255, 160, 160, 120));
        }
    }
    zdbg_world_pick_tag(0);
}

static void describe_enemy(void *user, uint64_t tag, char *out, size_t size) {
    const int n = TAG_INDEX(tag);
    const BehaviourView *behaviour;

    (void)user;
    out[0] = 0;
    if (n < 0 || (unsigned)n >= x3_gFieldAiWork[0].slotCount)
        return;
    behaviour = (const BehaviourView *)x3_slotSectionGet(n, 0, 7);
    if (!behaviour)
        return;
    snprintf(out, size, "Field slot %d: home %.2f %.2f %.2f facing %.2f, territory radius %.2f", n,
             (double)behaviour->home[0], (double)behaviour->home[1], (double)behaviour->home[2],
             (double)behaviour->homeFacing, (double)behaviour->territoryRadius);
}

/* ---- The battle's units ---- */

static void emit_battle_units(void *user) {
    int slot;

    (void)user;
    for (slot = 0; slot < 8; slot++) {
        const BattleUnit *unit = x3_battle_tools_unit_at(slot);
        const XenoActor *actor;
        float at[3];
        uint32_t colour;

        if (!unit || !unit->motionActor)
            continue;
        actor = unit->motionActor;
        colour = (unit->targetingFlags & BATTLE_UNIT_UNTARGETABLE) ? RGBA(150, 150, 150, 200)
                 : slot < 3                                        ? RGBA(90, 255, 120, 255)
                                                                   : RGBA(255, 90, 90, 255);
        set3(at, actor->position.x, actor->position.y, actor->position.z);
        zdbg_world_pick_tag(TAG(LAYER_BATTLE, 0, slot));
        zdbg_world_circle(at, actor->radius > 0.0f ? actor->radius : 0.5f, 1, colour);
        world_label(at, colour, "%d: %d/%d", unit->stats->lookupKey, unit->stats->hp, unit->stats->maxHp);
    }
    zdbg_world_pick_tag(0);
}

static void describe_battle_unit(void *user, uint64_t tag, char *out, size_t size) {
    const BattleUnit *unit = x3_battle_tools_unit_at(TAG_INDEX(tag));

    (void)user;
    out[0] = 0;
    if (!unit)
        return;
    snprintf(out, size, "Battle slot %d: key %d, hit points %d of %d, ether points %d of %d, flags 0x%x",
             TAG_INDEX(tag), unit->stats->lookupKey, unit->stats->hp, unit->stats->maxHp, unit->stats->ep,
             unit->stats->maxEp, (unsigned)unit->targetingFlags);
}

/* ---- Actor ground ---- */

typedef struct GroundWork {
    unsigned short keep_id[64];
    int owner[64];
    int count;
} GroundWork;

static void visit_actor_ground(const unsigned char *block, const MapFixupGroup *group, int entry_number,
                               const unsigned char *entry, void *user) {
    const GroundWork *w = (const GroundWork *)user;
    const MapFixupEntryData *mesh = (const MapFixupEntryData *)entry;
    int k;

    (void)group;
    if (mesh->verticesOffset == 0)
        return;
    for (k = 0; k < w->count; k++) {
        if (w->keep_id[k] == mesh->keepId) {
            const Vector4 *vertices = (const Vector4 *)(block + mesh->verticesOffset);
            uint32_t line = palette(w->owner[k], 220);
            uint32_t fill = palette(w->owner[k], 55);
            int r;

            for (r = 0; r < mesh->recordCount; r++) {
                const MapRecord *record = &mesh->records[r];
                float a[3], b[3], c[3];

                set3(a, vertices[record->vertexIndex[0]].x, vertices[record->vertexIndex[0]].y,
                     vertices[record->vertexIndex[0]].z);
                set3(b, vertices[record->vertexIndex[1]].x, vertices[record->vertexIndex[1]].y,
                     vertices[record->vertexIndex[1]].z);
                set3(c, vertices[record->vertexIndex[2]].x, vertices[record->vertexIndex[2]].y,
                     vertices[record->vertexIndex[2]].z);
                zdbg_world_pick_tag(TAG(LAYER_MESH, entry_number, r));
                zdbg_world_triangle(a, b, c, line, fill);
            }
            zdbg_world_pick_tag(0);
            return;
        }
    }
}

static void emit_actor_ground(void *user) {
    GroundWork w;
    const XenoActor *player = player_actor();
    int i, k;
    (void)user;

    memset(&w, 0, sizeof(w));
    if (x3_XenoActorActiveTable == 0)
        return;
    for (i = 0; i < x3_XenoActorPoolCount && w.count < 64; i++) {
        const XenoActor *a = x3_XenoActorActiveTable[i];
        int again = 0;

        if (a == 0 || a == player || a->parent != 0 || a->collision[0].block == 0)
            continue;
        for (k = 0; k < w.count; k++)
            again |= w.keep_id[k] == a->collision[0].block->keepId;
        if (again)
            continue;
        w.keep_id[w.count] = a->collision[0].block->keepId;
        w.owner[w.count++] = i;
    }
    if (w.count > 0)
        each_entry(GROUP_FLOOR, 1, visit_actor_ground, &w);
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
        int r = (int)(fminf(fmaxf(c[0], 0.0f), 1.0f) * 255.0f);
        int g = (int)(fminf(fmaxf(c[1], 0.0f), 1.0f) * 255.0f);
        int b = (int)(fminf(fmaxf(c[2], 0.0f), 1.0f) * 255.0f);
        uint32_t colour;

        if (len < 0.001f || (r | g | b) == 0)
            continue;
        colour = RGBA(r < 60 ? 60 : r, g < 60 ? 60 : g, b < 60 ? 60 : b, 255);
        set3(from, chest[0] - d[0] / len * 2.0f, chest[1] - d[1] / len * 2.0f, chest[2] - d[2] / len * 2.0f);
        zdbg_world_line(from, chest, colour);
        zdbg_world_sphere(from, 0.15f, colour);
        world_label(from, RGBA(255, 255, 255, 255), "light %d (%.2f %.2f %.2f)", i + 1, (double)c[0], (double)c[1],
                    (double)c[2]);
    }
    world_label(chest, RGBA(200, 200, 200, 255), "ambient (%.2f %.2f %.2f)", (double)a->light.ambient[0],
                (double)a->light.ambient[1], (double)a->light.ambient[2]);
}

/* ---- Skeletons and joint numbers ---- */

#define NODE_MAX 512
enum { NODE_LOCATOR, NODE_JOINT, NODE_SKIP, NODE_DYNAMICS, NODE_STATIC };

static int node_table(const TiHrcData *hrc, int *parents, unsigned char *kinds) {
    const TiHrcJoint *joints = (const TiHrcJoint *)&hrc->locators[1];
    const TiHrcJoint *joint2 = (const TiHrcJoint *)((const char *)hrc + hrc->joint2Offset);
    const TiHrcJoint *joint3 = (const TiHrcJoint *)((const char *)hrc + hrc->joint3Offset);
    const TiHrcSkip *skips = (const TiHrcSkip *)((const char *)hrc + hrc->skipOffset);
    const TiHrcDynamics *dynamics = (const TiHrcDynamics *)((const char *)hrc + hrc->dynamicsOffset);
    const TiHrcLocator *statics = (const TiHrcLocator *)((const char *)hrc + hrc->staticOffset);
    int n = 0, i;
    const int total = hrc->jointCount + hrc->joint2Count + hrc->joint3Count + hrc->skipCount + hrc->dynamicsCount +
                      hrc->staticCount;

    if (hrc->jointCount < 1 || total > NODE_MAX || total > (int)hrc->transformCount)
        return 0;
    parents[n] = hrc->locators[0].parent;
    kinds[n++] = NODE_LOCATOR;
    for (i = 0; i < hrc->jointCount - 1; i++, n++) {
        parents[n] = joints[i].parent;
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
                                           ((dynamics->sphereCount + dynamics->matrixCount + dynamics->capsuleCount)
                                            << 4));
    }
    for (i = 0; i < hrc->staticCount; i++, n++) {
        parents[n] = statics[i].parent;
        kinds[n] = NODE_STATIC;
    }
    return n;
}

static int joint_point(const XenoActor *a, int t, float out[3]) {
    const XenoMatrix *global = a->jointMatrices;
    const float *m = a->localMatrix[0];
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

    if (x3_XenoActorActiveTable == 0)
        return;
    for (i = 0; i < x3_XenoActorPoolCount; i++) {
        const XenoActor *a = x3_XenoActorActiveTable[i];
        int parents[NODE_MAX], count, t;
        unsigned char kinds[NODE_MAX];
        uint32_t colour = palette(i, 255);

        if (a == 0 || a->parent != 0 || (a->drawFlags & ACTOR_STATE_HIDDEN) || a->jointMatrices == 0 ||
            a->motionPack.hrcData == 0)
            continue;
        count = node_table(a->motionPack.hrcData, parents, kinds);
        zdbg_world_pick_tag(TAG(LAYER_ACTOR, 0, i));
        for (t = 0; t < count; t++) {
            float p[3], q[3];
            uint32_t node_colour = kinds[t] == NODE_DYNAMICS ? RGBA(255, 255, 255, 255)
                                   : kinds[t] == NODE_STATIC ? RGBA(255, 220, 120, 255)
                                                             : colour;

            if (!joint_point(a, t, p))
                continue;
            if (numbers) {
                world_label(p, node_colour, "%d", t);
                continue;
            }
            zdbg_world_sphere(p, 0.03f, node_colour);
            if (parents[t] >= 0 && parents[t] < count && parents[t] != t && joint_point(a, parents[t], q))
                zdbg_world_line(q, p,
                                kinds[t] == NODE_JOINT || kinds[t] == NODE_LOCATOR ? palette(i, 200) : node_colour);
        }
    }
    zdbg_world_pick_tag(0);
}

static void emit_skeletons(void *user) {
    (void)user;
    emit_joints(0);
}

static void emit_joint_numbers(void *user) {
    (void)user;
    emit_joints(1);
}

static void describe_actor(void *user, uint64_t tag, char *out, size_t size) {
    const int slot = TAG_INDEX(tag);
    const XenoActor *a;
    const PxyModelHeader *model;

    (void)user;
    out[0] = 0;
    if (x3_XenoActorActiveTable == 0 || slot < 0 || slot >= x3_XenoActorPoolCount)
        return;
    a = x3_XenoActorActiveTable[slot];
    if (a == 0)
        return;
    model = (const PxyModelHeader *)a->rsrc[XAct_Rsrc_MDL];
    snprintf(out, size, "Actor pool slot %d at %.2f %.2f %.2f, facing %.2f, model %.32s", slot, (double)a->position.x,
             (double)a->position.y, (double)a->position.z, (double)a->rotation.y, model ? model->name : "(none)");
}

/* ---- Battle formation positions ---- */

static void draw_cross(const float at[3], float half, uint32_t colour) {
    float a[3], b[3];

    set3(a, at[0] - half, at[1], at[2]);
    set3(b, at[0] + half, at[1], at[2]);
    zdbg_world_line(a, b, colour);
    set3(a, at[0], at[1], at[2] - half);
    set3(b, at[0], at[1], at[2] + half);
    zdbg_world_line(a, b, colour);
}

static void emit_formation_side(const FormationRecord *records, int count, int side) {
    const uint32_t colour = side == 0 ? RGBA(90, 220, 255, 240) : RGBA(255, 130, 90, 240);
    int i, slot;

    if (records == 0)
        return;
    for (i = 0; i < count; i++) {
        const FormationRecord *r = &records[i];
        float at[3], tip[3], label[3];

        if (r->entryId == 0)
            continue;
        set3(at, (float)r->x / 100.0f, 0.0f, (float)r->z / 100.0f);
        set3(tip, at[0] + sinf(r->facing) * 0.9f, at[1], at[2] + cosf(r->facing) * 0.9f);
        set3(label, at[0], at[1] + 0.25f, at[2]);
        zdbg_world_pick_tag(TAG(LAYER_BATTLE_POS, side, i));
        draw_cross(at, 0.5f, colour);
        zdbg_world_circle(at, 0.8f, 1, colour);
        zdbg_world_line(at, tip, colour);
        world_label(label, colour, "%s %d (id %d)", side == 0 ? "P" : "E", i, r->entryId);
        for (slot = 0; slot < 8; slot++) {
            const BattleUnit *u = x3_battle_tools_unit_at(slot);

            if (u != 0 && u->motionActor != 0 && u->stats != 0 && u->stats->lookupKey == r->entryId) {
                float from[3];

                set3(from, u->motionActor->position.x, u->motionActor->position.y, u->motionActor->position.z);
                zdbg_world_line(from, at, (colour & 0x00ffffffu) | (120u << 24));
                break;
            }
        }
    }
    zdbg_world_pick_tag(0);
}

static void emit_battle_positions(void *user) {
    (void)user;
    emit_formation_side(x3_partyRecordTableGet(), PARTY_RECORD_COUNT, 0);
    emit_formation_side(x3_enemyRecordTableGet(), ENEMY_RECORD_COUNT, 1);
}

static void describe_battle_position(void *user, uint64_t tag, char *out, size_t size) {
    const int side = TAG_ENTRY(tag);
    const int index = TAG_INDEX(tag);
    const FormationRecord *records = side == 0 ? x3_partyRecordTableGet() : x3_enemyRecordTableGet();
    const int count = side == 0 ? PARTY_RECORD_COUNT : ENEMY_RECORD_COUNT;

    (void)user;
    out[0] = 0;
    if (records == 0 || index < 0 || index >= count)
        return;
    snprintf(out, size, "%s formation slot %d: unit id %d at %.2f, %.2f, facing %.2f",
             side == 0 ? "Party" : "Enemy", index, records[index].entryId, (double)records[index].x / 100.0,
             (double)records[index].z / 100.0, (double)records[index].facing);
}

/* ---- Actions ---- */

/* Writes what every layer gives now to the log, also for layers that are off: for checks from the command line. */
static int run_measure(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    const int channel = zlog_channel("x3.world");
    const int count = zdbg_world_layer_count();
    int i;

    (void)user;
    (void)values;
    (void)texts;
    for (i = 0; i < count; i++) {
        const char *id;
        bool on;
        ZdbgWorldStats last, now;

        if (!zdbg_world_layer_info(i, &id, &on, &last) || strncmp(id, "x3.", 3) != 0)
            continue;
        if (zdbg_world_layer_measure(id, &now) == Z_OK)
            zlog_write(channel, ZLOG_INFO, "world layer %s: %d shapes, %d in view, %d labels", id, now.submitted,
                       now.drawn, now.labels);
        else
            zlog_write(channel, ZLOG_INFO, "world layer %s: nothing to show now", id);
    }
    snprintf(result, size, "%s", zstr_english("x3.world.measure.done"));
    return Z_OK;
}

/* Writes where a map unit is in the game picture to the log: the pixel of its feet and of a point one body height up.
 */
static int run_unit_pixel(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    const int slot = values[0];
    const RgDispModel *unit;
    float feet[3], top[3], p[2], q[2];

    (void)user;
    (void)texts;
    if (slot < 0 || slot >= RG_DISPMODEL_SLOT_COUNT || !unit_live(&x3_gMapUnitTable[slot])) {
        snprintf(result, size, "%s", zstr_english("x3.world.unit_pixel.none"));
        return Z_ERROR_NOT_FOUND;
    }
    unit = &x3_gMapUnitTable[slot];
    set3(feet, unit->actor->position.x, unit->actor->position.y, unit->actor->position.z);
    set3(top, feet[0], feet[1] + unit->actor->height, feet[2]);
    if (!zdbg_world_project(feet, p) || !zdbg_world_project(top, q)) {
        snprintf(result, size, "%s", zstr_english("x3.world.unit_pixel.hidden"));
        return Z_ERROR_RANGE;
    }
    zlog_write(zlog_channel("x3.world"), ZLOG_INFO,
               "map unit %d at %.3f %.3f %.3f: feet at pixel %.0f %.0f, top at pixel %.0f %.0f", slot, (double)feet[0],
               (double)feet[1], (double)feet[2], (double)p[0], (double)p[1], (double)q[0], (double)q[1]);
    snprintf(result, size, "%s", zstr_english("x3.world.unit_pixel.done"));
    return Z_OK;
}

static int run_label_range(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    (void)user;
    (void)texts;
    sLabelRange = values[0];
    if (values[0] > 0)
        snprintf(result, size, "World labels shown within %d metres.", values[0]);
    else
        snprintf(result, size, "All world labels shown without distance limit.");
    return Z_OK;
}

static void panel_extra(void *user) {
    int range = sLabelRange;
    (void)user;

    if (zdbg_input_int("Label range (metres, 0 all)", &range)) {
        if (range < 0)
            range = 0;
        if (range > 1000)
            range = 1000;
        sLabelRange = range;
    }
    zdbg_tooltip("Only draw 3D text labels within this distance from the player or camera. Zero shows all labels.");
    if (zdbg_button("Open Collision panel"))
        zdbg_action_request("base.panel panel=x3.collision open=1");
}

void x3_debug_world_register(void) {
    static const ZdbgParam range[] = {{"metres", ZDBG_PARAM_INT, 0, 1000, 30, 0}};
    static const ZdbgParam slot[] = {{"slot", ZDBG_PARAM_INT, 0, RG_DISPMODEL_SLOT_COUNT - 1, 0, 0}};
    static MeshDraw walk = {100, 1, 0, 0}, exits = {100, 0, 1, 0};
    static MeshDraw camera_mesh = {101, 0, 0, RGBA(120, 200, 255, 160)};
    static MeshDraw sound = {102, 0, 0, RGBA(200, 140, 255, 160)};
    static MeshDraw light = {103, 0, 0, RGBA(255, 230, 120, 160)};
    static MeshDraw guides = {104, 0, 0, RGBA(120, 255, 255, 160)};
    static MeshDraw keep_off = {LAYER_MESH, 0, 0, RGBA(255, 140, 0, 160)};
    ZdbgActionDesc a;

    zdbg_world_set_view_source(view_source, 0);
    memset(&a, 0, sizeof(a));
    a.id = "x3.world_label_range";
    a.label_key = "Set world label range";
    a.help_key = "Sets the maximum distance in metres for 3D world labels (0 shows all labels).";
    a.audience = ZDBG_FOR_TESTER;
    a.params = range;
    a.param_count = 1;
    a.safe_point = ZDBG_AT_ANY_FRAME;
    a.run = run_label_range;
    zdbg_add_action(&a);
    memset(&a, 0, sizeof(a));
    a.id = "x3.world_measure";
    a.label_key = "Write what each world layer gives to the log";
    a.audience = ZDBG_FOR_DEVELOPER;
    a.safe_point = ZDBG_AT_ANY_FRAME;
    a.run = run_measure;
    zdbg_add_action(&a);
    memset(&a, 0, sizeof(a));
    a.id = "x3.unit_pixel";
    a.label_key = "Write where a map unit is in the game picture to the log";
    a.audience = ZDBG_FOR_DEVELOPER;
    a.params = slot;
    a.param_count = 1;
    a.safe_point = ZDBG_AT_ANY_FRAME;
    a.run = run_unit_pixel;
    zdbg_add_action(&a);
    zdbg_world_set_panel_extra(panel_extra, 0);
    add_layer("x3.units", "units", emit_units, describe_unit, need_game, 0);
    add_layer("x3.camera", "camera", emit_camera, 0, need_game, 0);
    add_layer("x3.walk_mesh", "walk_mesh", emit_mesh, describe_mesh, need_place, &walk);
    add_plain_layer("x3.actor_ground", "Actor ground",
                    "Floor collision groups currently bound to live non-player actors.", emit_actor_ground,
                    describe_mesh, need_place, &walk);
    add_layer("x3.exits", "exits", emit_mesh, describe_mesh, need_place, &exits);
    add_layer("x3.jump_points", "jump_points", emit_jump_points, describe_jump_point, need_place, 0);
    add_layer("x3.markers", "markers", emit_markers, describe_marker, need_place, 0);
    add_layer("x3.keep_off", "keep_off", emit_keep_off, 0, need_place, &keep_off);
    add_layer("x3.camera_areas", "camera_areas", emit_camera_areas, 0, need_place, 0);
    add_layer("x3.camera_mesh", "camera_mesh", emit_mesh, describe_mesh, need_place, &camera_mesh);
    add_layer("x3.camera_guides", "camera_guides", emit_mesh, describe_mesh, need_place, &guides);
    add_layer("x3.sound_areas", "sound_areas", emit_mesh, describe_mesh, need_place, &sound);
    add_layer("x3.light_areas", "light_areas", emit_mesh, describe_mesh, need_place, &light);
    add_layer("x3.triggers", "triggers", emit_triggers, describe_trigger, need_game, 0);
    add_layer("x3.enemies", "enemies", emit_enemies, describe_enemy, need_game, 0);
    add_plain_layer("x3.lights", "Lights",
                    "Directional light vectors and ambient colour currently applied to the player actor.", emit_lights,
                    0, need_game, 0);
    add_plain_layer("x3.skeletons", "Skeletons",
                    "Joint hierarchies and bone links of every live visible root actor.", emit_skeletons,
                    describe_actor, need_game, 0);
    add_plain_layer("x3.joint_numbers", "Joint numbers",
                    "Numeric joint indices drawn at each bone transform of live visible root actors.",
                    emit_joint_numbers, describe_actor, need_game, 0);
    add_layer("x3.battle_units", "battle_units", emit_battle_units, describe_battle_unit, need_battle, 0);
    add_plain_layer("x3.battle_positions", "Battle positions",
                    "Party and enemy battle formation spots with facing arrows and links to active battle units.",
                    emit_battle_positions, describe_battle_position, need_battle, 0);
}
