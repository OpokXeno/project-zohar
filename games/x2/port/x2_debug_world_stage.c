/* Two more layers of Episode II's world drawing (x2_debug_world.h):
 *   x2.battle_positions  the places the battle's units stand on (the effect position table the units' position
 *                        indices name), which of them are taken, a line from each unit to its place, and the cameras
 *                        of the battle: the one in use and the two ends of a camera move
 *   x2.light_packs       the studio's light packs (point, spot, box, directional and marker lights) with their
 *                        values as the packs' curves wrote them this frame
 * They only read the game's records. */
#include "x2_debug_world.h"

#include "x2_boot.h"
#include "main/game_data.h"
#include "main/xenoActor.h"
#include "main/xgl_light.h"
#include "ov01/effect_pos.h"
#include "ov01/unit_cmd.h"
#include "ov01/unit_tbl.h"

#include "zohar/zdbg_world.h"
#include "zohar/zstr.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define RGBA(r, g, b, a) ((uint32_t)(r) | (uint32_t)(g) << 8 | (uint32_t)(b) << 16 | (uint32_t)(a) << 24)
/* The slots of the unit table (0 to 2 the party, 3 to 7 the enemies, the ninth is a spare). */
#define UNIT_SLOTS 9
/* The light pack table has this many slots. */
#define LIGHT_PACK_SLOTS 16
/* Bit 0 of the position's flag word marks a place no unit may be sent to (effectPosIsFree). */
#define POSITION_BLOCKED 1

static void set3(float *out, float x, float y, float z) {
    out[0] = x;
    out[1] = y;
    out[2] = z;
}

static const char *need_battle(void *user) {
    int i;
    (void)user;

    if (!x2_boot_in_game())
        return "x2.world.need_game";
    for (i = 0; i < UNIT_SLOTS; i++) {
        if (x2_debug_world_unit(i) != 0)
            return 0;
    }
    return "x2.world.need_battle";
}

/* The unit in a slot of the combined unit table. The game's own getter lets the index of the table's count through, which
 * reads past the table, so the slots are counted here. */
const BattleUnit *x2_debug_world_unit(int slot) {
    BattleUnit **records;
    const int count = x2_unitTblGet(UNIT_SIDE_ALL, &records);

    return slot >= 0 && slot < count && slot < UNIT_SLOTS ? records[slot] : 0;
}

static const char *need_game(void *user) {
    (void)user;
    return x2_boot_in_game() ? 0 : "x2.world.need_game";
}

/* ---- Battle positions and cameras ---- */

#define TAG_POSITION (1ull << 32)
#define TAG_CAMERA (2ull << 32)

static void cross(const float at[3], float half, uint32_t colour) {
    float a[3], b[3];

    set3(a, at[0] - half, at[1], at[2]);
    set3(b, at[0] + half, at[1], at[2]);
    zdbg_world_line(a, b, colour);
    set3(a, at[0], at[1], at[2] - half);
    set3(b, at[0], at[1], at[2] + half);
    zdbg_world_line(a, b, colour);
}

/* The position index of the unit in a slot, or -1. */
static int unit_position(int slot) {
    const BattleUnit *u = x2_debug_world_unit(slot);

    return u != 0 && u->stats != 0 ? u->stats->posIndex : -1;
}

static void camera_pose(const char *label_key, const Vector4 *eye, const Vector4 *look, uint32_t colour, int tag) {
    float e[3], t[3];

    set3(e, eye->x, eye->y, eye->z);
    set3(t, look->x, look->y, look->z);
    zdbg_world_pick_tag(TAG_CAMERA | (uint64_t)tag);
    zdbg_world_sphere(e, 0.3f, colour);
    zdbg_world_sphere(t, 0.2f, colour);
    zdbg_world_line(e, t, (colour & 0x00ffffffu) | (120u << 24));
    x2_debug_world_label(e, colour, "%s", zstr_get(label_key));
}

static void emit_battle_positions(void *user) {
    const int count = x2_effectPosGetCount();
    int i, slot;
    (void)user;

    for (i = 0; i < count; i++) {
        const int *row = x2_effectPosGet(i);
        float at[3], label[3];
        uint32_t colour = RGBA(200, 230, 255, 220);
        int taken = -1;

        if (row == 0)
            continue;
        for (slot = 0; slot < UNIT_SLOTS; slot++) {
            if (unit_position(slot) == i) {
                taken = slot;
                break;
            }
        }
        if (row[3] & POSITION_BLOCKED)
            colour = RGBA(150, 150, 150, 200);
        else if (taken >= 0)
            colour = taken < 3 ? RGBA(90, 220, 255, 255) : RGBA(255, 120, 90, 255);
        set3(at, (float)row[0] / 100.0f, 0.0f, (float)row[2] / 100.0f);
        zdbg_world_pick_tag(TAG_POSITION | (uint64_t)i);
        cross(at, 0.8f, colour);
        zdbg_world_circle(at, 1.2f, 1, colour);
        set3(label, at[0], at[1] + 0.2f, at[2]);
        if (taken >= 0)
            x2_debug_world_label(label, colour, "%d (%s %d)", i, zstr_get("x2.world.slot"), taken);
        else
            x2_debug_world_label(label, colour, "%d", i);
    }
    /* A line from each unit to the place its position index names. */
    for (slot = 0; slot < UNIT_SLOTS; slot++) {
        const BattleUnit *u = x2_debug_world_unit(slot);
        const int *row = unit_position(slot) >= 0 ? x2_effectPosGet(unit_position(slot)) : 0;
        float from[3], to[3];

        if (u == 0 || u->unit == 0 || row == 0)
            continue;
        set3(from, u->unit->position.x, u->unit->position.y, u->unit->position.z);
        set3(to, (float)row[0] / 100.0f, 0.0f, (float)row[2] / 100.0f);
        zdbg_world_pick_tag(TAG_POSITION | (uint64_t)unit_position(slot));
        zdbg_world_line(from, to, slot < 3 ? RGBA(90, 220, 255, 120) : RGBA(255, 120, 90, 120));
    }
    {
        const GameWorkCamera *c = &x2_gameWork.camera;

        camera_pose("x2.world.battle_camera", &c->range.cameraPosition, &c->range.lookAt, RGBA(255, 255, 255, 255), 0);
        camera_pose("x2.world.camera_from", &c->from.position, &c->from.lookAt, RGBA(255, 220, 120, 255), 1);
        camera_pose("x2.world.camera_to", &c->to.position, &c->to.lookAt, RGBA(160, 255, 160, 255), 2);
    }
}

static void describe_battle_position(void *user, uint64_t tag, char *out, size_t size) {
    const int index = (int)(tag & 0xffff);
    const int *row;
    (void)user;

    out[0] = 0;
    if ((tag & (3ull << 32)) == TAG_CAMERA) {
        snprintf(out, size, "%s", zstr_get("x2.world.pick.battle_camera"));
        return;
    }
    row = x2_effectPosGet(index);
    if (row == 0)
        return;
    snprintf(out, size, zstr_get("x2.world.pick.battle_position"), index, (double)row[0] / 100.0, (double)row[2] / 100.0,
             row[3] & POSITION_BLOCKED ? zstr_get("x2.world.blocked") : zstr_get("x2.world.open"));
}

/* ---- Studio light packs ---- */

/* The key's rotation turns a vector about x, then y, then z, as the game's matrix stack builds it for a light. */
static void turn(const float angles[3], const float v[3], float out[3]) {
    float x = v[0], y = v[1], z = v[2], t;

    t = y * cosf(angles[0]) - z * sinf(angles[0]);
    z = y * sinf(angles[0]) + z * cosf(angles[0]);
    y = t;
    t = x * cosf(angles[1]) + z * sinf(angles[1]);
    z = -x * sinf(angles[1]) + z * cosf(angles[1]);
    x = t;
    t = x * cosf(angles[2]) - y * sinf(angles[2]);
    y = x * sinf(angles[2]) + y * cosf(angles[2]);
    x = t;
    set3(out, x, y, z);
}

static uint32_t light_colour(const XglLightPackView *v) {
    float scale = v->intensity > 0.0f ? v->intensity : 1.0f;
    int c[3], i;

    for (i = 0; i < 3; i++) {
        float value = v->color[i] * scale * 255.0f;

        c[i] = value < 60.0f ? 60 : value > 255.0f ? 255 : (int)value;
    }
    return RGBA(c[0], c[1], c[2], 255);
}

static void light_point(const float local[3], const XglLightPackView *v, float out[3]) {
    float turned[3];

    turn(v->rotation, local, turned);
    set3(out, v->position[0] + turned[0], v->position[1] + turned[1], v->position[2] + turned[2]);
}

static void box_light(const XglLightPackView *v, uint32_t colour) {
    float corner[8][3];
    int i;

    for (i = 0; i < 8; i++) {
        float local[3];

        set3(local, (i & 1 ? 1.0f : -1.0f) * v->extent[0], (i & 2 ? 1.0f : -1.0f) * v->extent[1],
             (i & 4 ? 1.0f : -1.0f) * v->extent[2]);
        light_point(local, v, corner[i]);
    }
    for (i = 0; i < 8; i++) {
        int bit;

        for (bit = 1; bit < 8; bit <<= 1) {
            if (!(i & bit))
                zdbg_world_line(corner[i], corner[i | bit], colour);
        }
    }
}

static void spot_light(const XglLightPackView *v, uint32_t colour) {
    float apex[3], ring[8][3], local[3];
    const float height = v->extent[2] * 0.44f + 0.867f;
    const float radius = tanf(v->coneAngle * 0.5f) * height;
    int i;

    light_point((float[3]){0.0f, 0.0f, 0.0f}, v, apex);
    for (i = 0; i < 8; i++) {
        const float angle = (float)i * 3.14159265f / 4.0f;

        set3(local, radius * cosf(angle), radius * sinf(angle), -height);
        light_point(local, v, ring[i]);
        zdbg_world_line(apex, ring[i], colour);
    }
    zdbg_world_polygon(&ring[0][0], 8, true, colour);
}

static void emit_light_packs(void *user) {
    int slot, index;
    (void)user;

    for (slot = 0; slot < LIGHT_PACK_SLOTS; slot++) {
        const int count = x2_xglLightPackDebugCount(slot);

        for (index = 0; index < count; index++) {
            XglLightPackView v;
            uint32_t colour;
            float at[3], tip[3];

            if (!x2_xglLightPackDebugGet(slot, index, &v))
                continue;
            colour = light_colour(&v);
            set3(at, v.position[0], v.position[1], v.position[2]);
            zdbg_world_pick_tag((uint64_t)slot << 16 | (uint64_t)index);
            switch (v.type) {
            case 3:
            case 20:
            case 35:
                zdbg_world_sphere(at, v.extent[0] > 0.01f ? v.extent[0] : 0.1f, colour);
                zdbg_world_sphere(at, v.extent[1] > 0.01f ? v.extent[1] : 0.2f, (colour & 0x00ffffffu) | (90u << 24));
                break;
            case 4:
            case 5:
            case 21:
            case 22:
                box_light(&v, colour);
                break;
            case 6:
            case 23:
            case 24:
                spot_light(&v, colour);
                break;
            case 8:
            case 10:
                light_point((float[3]){0.0f, 0.0f, -2.0f}, &v, tip);
                zdbg_world_line(at, tip, colour);
                zdbg_world_sphere(tip, 0.1f, colour);
                break;
            case 2:
                cross(at, 0.5f, colour);
                break;
            case 1:
                continue;
            default:
                zdbg_world_sphere(at, 0.25f, colour);
                break;
            }
            x2_debug_world_label(at, colour, "%s %d.%d (%d)", v.pack, slot, index, v.type);
        }
    }
}

static void describe_light_pack(void *user, uint64_t tag, char *out, size_t size) {
    const int slot = (int)(tag >> 16), index = (int)(tag & 0xffff);
    XglLightPackView v;
    (void)user;

    out[0] = 0;
    if (!x2_xglLightPackDebugGet(slot, index, &v))
        return;
    snprintf(out, size, zstr_get("x2.world.pick.light_pack"), v.pack, index, v.type, (double)v.color[0],
             (double)v.color[1], (double)v.color[2], (double)v.intensity);
}

void x2_debug_world_stage_register(void) {
    x2_debug_world_add_layer("x2.battle_positions", "battle_positions", emit_battle_positions, describe_battle_position,
                             need_battle);
    x2_debug_world_add_layer("x2.light_packs", "light_packs", emit_light_packs, describe_light_pack, need_game);
}
