/* The game's layers of the debug drawing in the world (zohar/zdbg_world.h): the field's walk
 * mesh with its floor attributes, the camera zones, the event trigger areas, the entrances and
 * exits, and the actors.
 *
 * Everything drawn here is read from the game's own records while the game's threads are
 * parked: the map's collision and layout file (.id) through Undulate.c, the actor array, the
 * field loop's state and the studio cameras. The destinations of exits come from the scene's
 * script, read from the pack (the volume named by the scene text), never from the running
 * script machine. Nothing here writes to the game.
 *
 * What the data holds, as the game reads it:
 * - The walk floors are the meshes of the direct list (0x000). The player walks on the one of
 *   its data_header, header 0 when it has none. A move stops at an open edge and at an edge
 *   whose neighbour has a wall attribute (bits 0 to 2).
 * - The camera zones are the triangles of record 2 (list 0x302), first header only, which
 *   GameCamera probes under the player: an attribute with bits 27 to 29 equal to 4 selects the
 *   camera definition (bits 20 to 26) + 1, and any other value keeps the camera in use.
 * - Event triggers are of two kinds. Locator pairs of group 7 (Check_Locater): the first
 *   locator's w selects the shape (a line, a circle, a square), and the pair number is the
 *   event id given to the script's KickEvent. Floor scripts: walk floor triangles whose
 *   attribute has a number n in bits 8 to 12 and no kind in bits 13 to 15 run the script's
 *   entered(n - 1) while the player stands on them (checkAttr in game.c).
 * - Entrances are the locators of group 1 (MapChangeResource puts the player on locator n for
 *   entrance n). Exits are the triggers whose script handler calls Runtime.jumpCF or
 *   jumpEvent. */
#include "x1_debug_content.h"
#include "x1_files.h"
#include "x1_overlay.h"

#include "main/Undulate.h"
#include "main/act_1.h"
#include "main/game.h"
#include "main/game_camera.h"
#include "main/game_loop_state.h"
#include "main/xgl_studio.h"

#include "zohar/zbc.h"
#include "zohar/zdbg.h"
#include "zohar/zdbg_content.h"
#include "zohar/zdbg_world.h"
#include "zohar/zfs.h"
#include "zohar/zr.h"
#include "zohar/zstr.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#undef printf

#define OVERLAY_FIELD 1

extern Actor x1_actor[ACTOR_COUNT];
extern signed char x1_collflg;
extern signed char x1_dispflg;
extern signed char x1_lineflg;
char x1_Get_LocaterType_Angle(float angle);

/* UnduDataGetHeader lists (Undulate.c). */
#define LIST_WALK 0x000
#define LIST_ENTRANCES 0x201
#define LIST_EVENTS 0x207
#define LIST_CAMERA_ZONES 0x302

/* Check_Locater reads pairs below this identifier. */
#define EVENT_LOCATOR_LIMIT 100
#define EVENT_PAIRS (EVENT_LOCATOR_LIMIT / 2)
/* Floor script numbers: bits 8 to 12. */
#define FLOOR_SCRIPTS 32

/* The camera zone test of GameCamera (game_camera.c). */
#define CAMERA_ZONE_MASK 0x38000000u
#define CAMERA_ZONE_SELECT 0x20000000u
#define CAMERA_ZONE_SHIFT 20
#define CAMERA_ZONE_INDEX_MASK 0x7f
#define CAMERA_ZONES 128
/* A zone that keeps the camera in use, for the arrays below. */
#define CAMERA_ZONE_KEEP CAMERA_ZONES

/* The class of the actor id word, as GameDispTag colours its tags. */
#define ID_CLASS_MASK 0xf000

/* Up in the game's world: the floors' normals point to +y. */
#define UP 1.0f

#define RGBA(r, g, b, a) ((uint32_t)(r) | (uint32_t)(g) << 8 | (uint32_t)(b) << 16 | (uint32_t)(a) << 24)

static const char *text(const char *key) {
    return zstr_get(key);
}

/* ---- When there is a world to draw ---- */

static int in_field(void) {
    return x1_overlay_current() == OVERLAY_FIELD && x1_GameLoopState.kind != GAME_MODE_BATTLE &&
           x1_UnduDataGetHeader(LIST_WALK, UNDU_HEADER_DIRECT) != 0;
}

static const char *need_field(void *user) {
    (void)user;
    return in_field() ? 0 : "x1.world.need_field";
}

/* The camera of the picture: the first active studio camera, the one GameDispTag projects its
 * tags with. Its view matrix takes the world to clip space, and its screen scale and offset take
 * the result to the drawing area of 4096 units with the picture centred on 2048. */
static bool view_source(void *user, ZdbgWorldView *out) {
    const StudioCamera *camera = 0;
    int id;

    (void)user;
    if (!in_field())
        return false;
    for (id = 0; id < STUDIO_CAMERA_COUNT; id++) {
        const StudioCamera *candidate = x1_xglStudioGetCamera2(id);
        if (candidate != 0 && candidate->active == 1) {
            camera = candidate;
            break;
        }
    }
    if (camera == 0)
        return false;
    memcpy(out->m, &camera->viewMatrix[0][0], sizeof(out->m));
    out->scale[0] = camera->screenScale.x;
    out->scale[1] = camera->screenScale.y;
    out->offset[0] = camera->screenOffset.x - (2048.0f - ZR_GAME_WIDTH / 2);
    out->offset[1] = camera->screenOffset.y - (2048.0f - ZR_GAME_HEIGHT / 2);
    out->width = ZR_GAME_WIDTH;
    out->height = ZR_GAME_HEIGHT;
    return true;
}

/* The walk floor of the player. */
static const LayoutHeader *player_floor(void) {
    const Actor *player = x1_GameLoopState.controlled_actor;
    if (player != 0 && player->data_header != 0)
        return player->data_header;
    return x1_UnduDataGetHeader(LIST_WALK, UNDU_HEADER_DIRECT);
}

static void set3(float *out, float x, float y, float z) {
    out[0] = x;
    out[1] = y;
    out[2] = z;
}

static void centre_of(const UnduDebugTriangle *t, float out[3]) {
    int i;
    for (i = 0; i < 3; i++)
        out[i] = (t->corner[0][i] + t->corner[1][i] + t->corner[2][i]) / 3.0f;
}

static int floor_script_of(unsigned long long attribute) {
    if ((attribute & 0xe000) != 0)
        return 0;
    return (int)((attribute & 0x1f00) >> 8);
}

/* ---- Exit destinations, from the scene's script ----
 *
 * The scene script's Stage class handles the floor scripts in entered(I)V, by its argument, and
 * the event locators in KickEvent(II)V, by its second argument. A handler picks the case with a
 * tableswitch, a lookupswitch or compares of the argument with constants, and a case that leaves
 * the place calls Runtime.jumpCF(scene, entrance) or Runtime.jumpEvent(event) with constants.
 * The code of a case is taken from its first instruction to the next case's first instruction,
 * and calls of the class's own methods in it are followed one level deep. Where a jump depends
 * on story flags, every destination found is listed. */

typedef struct Destination {
    unsigned char event; /* jumpEvent */
    int scene;
    int entrance;
} Destination;

#define DESTINATIONS 4

typedef struct CaseExits {
    int count;
    Destination to[DESTINATIONS];
} CaseExits;

typedef struct SceneExits {
    int scene;   /* current_event_id the table was read for, -1 for none */
    int found;   /* the script was read */
    char script[24];
    CaseExits entered[FLOOR_SCRIPTS];
    CaseExits kick[EVENT_PAIRS];
} SceneExits;

static SceneExits sExits = {-1};

enum {
    TAG_UTF8 = 1,
    TAG_INTEGER = 3,
    TAG_FLOAT = 4,
    TAG_LONG = 5,
    TAG_DOUBLE = 6,
    TAG_CLASS = 7,
    TAG_STRING = 8,
    TAG_FIELD = 9,
    TAG_METHOD = 10,
    TAG_INTERFACE_METHOD = 11,
    TAG_NAME_AND_TYPE = 12
};

enum {
    OP_ICONST_M1 = 0x02,
    OP_ICONST_5 = 0x08,
    OP_BIPUSH = 0x10,
    OP_SIPUSH = 0x11,
    OP_LDC = 0x12,
    OP_LDC_W = 0x13,
    OP_ILOAD = 0x15,
    OP_ILOAD_0 = 0x1A,
    OP_ILOAD_3 = 0x1D,
    OP_IFEQ = 0x99,
    OP_IFNE = 0x9A,
    OP_IF_ICMPEQ = 0x9F,
    OP_IF_ICMPNE = 0xA0,
    OP_TABLESWITCH = 0xAA,
    OP_LOOKUPSWITCH = 0xAB,
    OP_INVOKEVIRTUAL = 0xB6,
    OP_INVOKESPECIAL = 0xB7,
    OP_INVOKESTATIC = 0xB8
};

typedef struct Constant {
    unsigned char tag;
    unsigned int a, b;
    const unsigned char *text;
    unsigned int length;
} Constant;

typedef struct Method {
    unsigned int name, descriptor;
    const unsigned char *code;
    unsigned int length;
} Method;

#define METHODS 128

typedef struct ClassFile {
    Constant *constants;
    unsigned int constant_count;
    unsigned int this_class, super_class;
    Method methods[METHODS];
    int method_count;
} ClassFile;

static unsigned int be16(const unsigned char *p) {
    return (unsigned int)(p[0] << 8 | p[1]);
}

static unsigned int be32(const unsigned char *p) {
    return (unsigned int)p[0] << 24 | (unsigned int)p[1] << 16 | (unsigned int)p[2] << 8 | p[3];
}

static unsigned int le16(const unsigned char *p) {
    return (unsigned int)(p[0] | p[1] << 8);
}

static unsigned int le32(const unsigned char *p) {
    return (unsigned int)p[0] | (unsigned int)p[1] << 8 | (unsigned int)p[2] << 16 | (unsigned int)p[3] << 24;
}

static int utf8_is(const ClassFile *c, unsigned int index, const char *s) {
    size_t n = strlen(s);
    const Constant *k;
    if (index == 0 || index >= c->constant_count)
        return 0;
    k = &c->constants[index];
    return k->tag == TAG_UTF8 && k->length == n && memcmp(k->text, s, n) == 0;
}

/* Whether constant index is a Class named s. */
static int class_is(const ClassFile *c, unsigned int index, const char *s) {
    return index > 0 && index < c->constant_count && c->constants[index].tag == TAG_CLASS &&
           utf8_is(c, c->constants[index].a, s);
}

static int same_utf8(const ClassFile *c, unsigned int a, unsigned int b) {
    const Constant *x, *y;
    if (a == 0 || b == 0 || a >= c->constant_count || b >= c->constant_count)
        return 0;
    x = &c->constants[a];
    y = &c->constants[b];
    return x->tag == TAG_UTF8 && y->tag == TAG_UTF8 && x->length == y->length &&
           memcmp(x->text, y->text, x->length) == 0;
}

/* Reads a class file's constants and the code of its methods. Returns 0 when it is damaged. */
static int read_class(const unsigned char *data, size_t size, ClassFile *c) {
    size_t at = 10;
    unsigned int i, count, pass;

    memset(c, 0, sizeof(*c));
    if (size < 10 || be32(data) != 0xCAFEBABEu)
        return 0;
    c->constant_count = be16(data + 8);
    c->constants = calloc(c->constant_count ? c->constant_count : 1, sizeof(Constant));
    if (c->constants == 0)
        return 0;
#define NEED(n)                                                                                                        \
    do {                                                                                                               \
        if ((n) > size - at)                                                                                           \
            return 0;                                                                                                  \
    } while (0)
    for (i = 1; i < c->constant_count; i++) {
        Constant *k = &c->constants[i];
        NEED(1);
        k->tag = data[at++];
        switch (k->tag) {
        case TAG_UTF8: {
            unsigned int length;
            NEED(2);
            length = be16(data + at);
            at += 2;
            NEED(length);
            k->text = data + at;
            k->length = length > 0 && data[at + length - 1] == 0 ? length - 1 : length;
            at += length;
            break;
        }
        case TAG_INTEGER:
        case TAG_FLOAT:
            NEED(4);
            k->a = be32(data + at);
            at += 4;
            break;
        case TAG_LONG:
        case TAG_DOUBLE:
            NEED(8);
            at += 8;
            i++;
            break;
        case TAG_CLASS:
        case TAG_STRING:
            NEED(2);
            k->a = be16(data + at);
            at += 2;
            break;
        case TAG_FIELD:
        case TAG_METHOD:
        case TAG_INTERFACE_METHOD:
        case TAG_NAME_AND_TYPE:
            NEED(4);
            k->a = be16(data + at);
            k->b = be16(data + at + 2);
            at += 4;
            break;
        default: return 0;
        }
    }
    NEED(8);
    c->this_class = be16(data + at + 2);
    c->super_class = be16(data + at + 4);
    count = be16(data + at + 6);
    at += 8;
    NEED((size_t)count * 2);
    at += (size_t)count * 2;
    for (pass = 0; pass < 2; pass++) {
        unsigned int members, m;
        NEED(2);
        members = be16(data + at);
        at += 2;
        for (m = 0; m < members; m++) {
            unsigned int name, descriptor, attributes, a;
            NEED(8);
            name = be16(data + at + 2);
            descriptor = be16(data + at + 4);
            attributes = be16(data + at + 6);
            at += 8;
            for (a = 0; a < attributes; a++) {
                unsigned int attribute_name, length;
                NEED(6);
                attribute_name = be16(data + at);
                length = be32(data + at + 2);
                at += 6;
                NEED(length);
                if (pass == 1 && utf8_is(c, attribute_name, "Code") && length >= 8 && c->method_count < METHODS) {
                    unsigned int code_length = be32(data + at + 4);
                    if (code_length <= length - 8) {
                        Method *method = &c->methods[c->method_count++];
                        method->name = name;
                        method->descriptor = descriptor;
                        method->code = data + at + 8;
                        method->length = code_length;
                    }
                }
                at += length;
            }
        }
    }
#undef NEED
    return 1;
}

static const Method *find_method(const ClassFile *c, const char *name, const char *descriptor) {
    int i;
    for (i = 0; i < c->method_count; i++) {
        if (utf8_is(c, c->methods[i].name, name) && utf8_is(c, c->methods[i].descriptor, descriptor))
            return &c->methods[i];
    }
    return 0;
}

/* The method of this class that a method reference names, or null for another class's. */
static const Method *own_method(const ClassFile *c, unsigned int reference) {
    const Constant *ref, *pair;
    int i;
    if (reference == 0 || reference >= c->constant_count)
        return 0;
    ref = &c->constants[reference];
    if (ref->tag != TAG_METHOD || ref->a != c->this_class || ref->b >= c->constant_count)
        return 0;
    pair = &c->constants[ref->b];
    if (pair->tag != TAG_NAME_AND_TYPE)
        return 0;
    for (i = 0; i < c->method_count; i++) {
        if (same_utf8(c, c->methods[i].name, pair->a) && same_utf8(c, c->methods[i].descriptor, pair->b))
            return &c->methods[i];
    }
    return 0;
}

/* 1 for Runtime.jumpCF(II)V, 2 for Runtime.jumpEvent(I)V, 0 for another method. */
static int jump_native(const ClassFile *c, unsigned int reference) {
    const Constant *ref, *pair;
    if (reference == 0 || reference >= c->constant_count)
        return 0;
    ref = &c->constants[reference];
    if (ref->tag != TAG_METHOD || !class_is(c, ref->a, "xeno/util/Runtime") || ref->b >= c->constant_count)
        return 0;
    pair = &c->constants[ref->b];
    if (pair->tag != TAG_NAME_AND_TYPE)
        return 0;
    if (utf8_is(c, pair->a, "jumpCF") && utf8_is(c, pair->b, "(II)V"))
        return 1;
    if (utf8_is(c, pair->a, "jumpEvent") && utf8_is(c, pair->b, "(I)V"))
        return 2;
    return 0;
}

/* The constant an instruction pushes: 1 and the value, or 0 for anything else. */
static int constant_of(const ClassFile *c, const ZbcInstruction *in, int *value) {
    if (!in->known)
        return 0;
    if (in->opcode >= OP_ICONST_M1 && in->opcode <= OP_ICONST_5) {
        *value = (int)in->opcode - 3;
        return 1;
    }
    if (in->opcode == OP_BIPUSH || in->opcode == OP_SIPUSH) {
        *value = in->value;
        return 1;
    }
    if ((in->opcode == OP_LDC || in->opcode == OP_LDC_W) && (unsigned int)in->value < c->constant_count &&
        c->constants[in->value].tag == TAG_INTEGER) {
        *value = (int)c->constants[in->value].a;
        return 1;
    }
    return 0;
}

/* The local an iload reads, or -1. */
static int load_of(const ZbcInstruction *in) {
    if (in->opcode == OP_ILOAD)
        return in->value;
    if (in->opcode >= OP_ILOAD_0 && in->opcode <= OP_ILOAD_3)
        return in->opcode - OP_ILOAD_0;
    return -1;
}

static void add_destination(CaseExits *exits, int event, int scene, int entrance) {
    int i;
    for (i = 0; i < exits->count; i++) {
        if (exits->to[i].event == event && exits->to[i].scene == scene && exits->to[i].entrance == entrance)
            return;
    }
    if (exits->count < DESTINATIONS) {
        exits->to[exits->count].event = (unsigned char)event;
        exits->to[exits->count].scene = scene;
        exits->to[exits->count].entrance = entrance;
        exits->count++;
    }
}

/* Collects the jumps with constant arguments of code[from, to), following the class's own
 * methods depth levels deep. */
static void collect_jumps(const ClassFile *c, const Method *method, unsigned int from, unsigned int to, int depth,
                          CaseExits *exits) {
    int known[3] = {0, 0, 0}, values[3] = {0, 0, 0};
    unsigned int pc = 0;

    while (pc < method->length && pc < to) {
        ZbcInstruction in;
        int value = 0, kind;

        zbc_decode(method->code, method->length, pc, &in);
        if (in.length == 0)
            break;
        if (pc >= from) {
            if (in.opcode == OP_INVOKESTATIC && (kind = jump_native(c, (unsigned int)in.value)) != 0) {
                if (kind == 1 && known[1] && known[2])
                    add_destination(exits, 0, values[1], values[2]);
                else if (kind == 2 && known[2])
                    add_destination(exits, 1, values[2], -1);
            } else if ((in.opcode == OP_INVOKEVIRTUAL || in.opcode == OP_INVOKESPECIAL ||
                        in.opcode == OP_INVOKESTATIC) &&
                       depth > 0) {
                const Method *callee = own_method(c, (unsigned int)in.value);
                if (callee != 0 && callee != method)
                    collect_jumps(c, callee, 0, callee->length, depth - 1, exits);
            }
        }
        known[0] = known[1];
        values[0] = values[1];
        known[1] = known[2];
        values[1] = values[2];
        known[2] = constant_of(c, &in, &value);
        values[2] = value;
        pc += in.length;
    }
}

#define STARTS 256

typedef struct Dispatch {
    int value;
    unsigned int from, to; /* to 0: up to the next start */
} Dispatch;

static void add_start(unsigned int *starts, int *count, unsigned int pc) {
    if (*count < STARTS)
        starts[(*count)++] = pc;
}

/* Splits a handler by the value of one of its int arguments (local) and fills cases[0 ..
 * case_count) with the jumps of each case. Without a dispatch on the argument every case gets
 * the jumps of the whole method. */
static void split_handler(const ClassFile *c, const Method *method, int local, CaseExits *cases, int case_count) {
    Dispatch found[STARTS];
    unsigned int starts[STARTS];
    int found_count = 0, start_count = 0, i;
    ZbcInstruction window[3];
    int filled = 0;
    unsigned int pc = 0;

    memset(window, 0, sizeof(window));
    while (pc < method->length) {
        ZbcInstruction in;
        zbc_decode(method->code, method->length, pc, &in);
        if (in.length == 0)
            break;
        if ((in.opcode == OP_TABLESWITCH || in.opcode == OP_LOOKUPSWITCH) && filled >= 1 &&
            load_of(&window[2]) == local) {
            unsigned int base = (pc + 4) & ~3u;
            if (base + 12 <= method->length) {
                add_start(starts, &start_count, pc + be32(method->code + base));
                if (in.opcode == OP_TABLESWITCH) {
                    int low = (int)be32(method->code + base + 4), high = (int)be32(method->code + base + 8);
                    int k;
                    for (k = low; k <= high && base + 12 + (unsigned int)(k - low) * 4 + 4 <= method->length; k++) {
                        unsigned int target = pc + be32(method->code + base + 12 + (unsigned int)(k - low) * 4);
                        add_start(starts, &start_count, target);
                        if (found_count < STARTS)
                            found[found_count++] = (Dispatch){k, target, 0};
                    }
                } else {
                    unsigned int pairs = be32(method->code + base + 4), k;
                    for (k = 0; k < pairs && base + 8 + k * 8 + 8 <= method->length; k++) {
                        int match = (int)be32(method->code + base + 8 + k * 8);
                        unsigned int target = pc + be32(method->code + base + 12 + k * 8);
                        add_start(starts, &start_count, target);
                        if (found_count < STARTS)
                            found[found_count++] = (Dispatch){match, target, 0};
                    }
                }
            }
        } else if ((in.opcode == OP_IF_ICMPEQ || in.opcode == OP_IF_ICMPNE) && filled >= 2) {
            int value = 0, ok = 0;
            if (load_of(&window[1]) == local && constant_of(c, &window[2], &value))
                ok = 1;
            else if (load_of(&window[2]) == local && constant_of(c, &window[1], &value))
                ok = 1;
            if (ok && found_count < STARTS) {
                if (in.opcode == OP_IF_ICMPNE)
                    found[found_count++] = (Dispatch){value, pc + in.length, (unsigned int)in.value};
                else
                    found[found_count++] = (Dispatch){value, (unsigned int)in.value, 0};
                add_start(starts, &start_count, (unsigned int)in.value);
            }
        } else if ((in.opcode == OP_IFEQ || in.opcode == OP_IFNE) && filled >= 1 && load_of(&window[2]) == local &&
                   found_count < STARTS) {
            /* A test of the argument against 0. */
            if (in.opcode == OP_IFNE)
                found[found_count++] = (Dispatch){0, pc + in.length, (unsigned int)in.value};
            else
                found[found_count++] = (Dispatch){0, (unsigned int)in.value, 0};
            add_start(starts, &start_count, (unsigned int)in.value);
        }
        window[0] = window[1];
        window[1] = window[2];
        window[2] = in;
        if (filled < 3)
            filled++;
        pc += in.length;
    }
    if (found_count == 0) {
        CaseExits all;
        memset(&all, 0, sizeof(all));
        collect_jumps(c, method, 0, method->length, 1, &all);
        for (i = 0; i < case_count; i++)
            cases[i] = all;
        return;
    }
    for (i = 0; i < found_count; i++) {
        unsigned int to = found[i].to;
        int k;
        if (found[i].value < 0 || found[i].value >= case_count)
            continue;
        if (to == 0 || to <= found[i].from) {
            to = method->length;
            for (k = 0; k < start_count; k++) {
                if (starts[k] > found[i].from && starts[k] < to)
                    to = starts[k];
            }
        }
        collect_jumps(c, method, found[i].from, to, 1, &cases[found[i].value]);
    }
}

static unsigned char *read_file(const char *path, size_t *size) {
    ZfsSystem *fs = x1_files_system();
    ZfsFile *file = fs ? zfs_open(fs, path) : 0;
    unsigned char *data = 0;
    int64_t length;

    if (!file)
        return 0;
    length = zfs_size(file);
    if (length > 0 && length < (64 << 20))
        data = malloc((size_t)length + 1);
    if (data && zfs_read(file, 0, data, length) != Z_OK) {
        free(data);
        data = 0;
    }
    if (data) {
        data[length] = 0;
        *size = (size_t)length;
    }
    zfs_close(file);
    return data;
}

/* The volume name of a scene text's "script" line, or 0. */
static int scene_script(const char *s, char *name, size_t size) {
    const char *line = s;
    while (line && *line) {
        if (strncmp(line, "script", 6) == 0 && (line[6] == ' ' || line[6] == '\t')) {
            const char *p = line + 6;
            size_t n = 0;
            while (*p == ' ' || *p == '\t')
                p++;
            while (*p && *p != ' ' && *p != '\t' && *p != '\r' && *p != '\n' && *p != ';' && n + 1 < size)
                name[n++] = *p++;
            name[n] = 0;
            return n > 0;
        }
        line = strchr(line, '\n');
        if (line)
            line++;
    }
    return 0;
}

/* Reads the exits of the current scene's script when the scene changed. */
static const SceneExits *scene_exits(void) {
    int scene = x1_GameLoopState.current_event_id;
    char path[96];
    size_t size = 0, at;
    unsigned char *data;
    unsigned int groups, g;

    if (sExits.scene == scene)
        return &sExits;
    memset(&sExits, 0, sizeof(sExits));
    sExits.scene = scene;
    snprintf(path, sizeof(path), "data\\scene\\%s%04d.txt", (scene & 0x10000000) ? "ev" : "cf",
             (scene & 0x0FFFFFFF) % 10000);
    data = read_file(path, &size);
    if (data == 0)
        return &sExits;
    if (!scene_script((const char *)data, sExits.script, sizeof(sExits.script))) {
        free(data);
        return &sExits;
    }
    free(data);
    snprintf(path, sizeof(path), "data\\scene\\%s.evt", sExits.script);
    data = read_file(path, &size);
    if (data == 0)
        return &sExits;
    if (size >= 12 && memcmp(data, "FL00", 4) == 0) {
        groups = le16(data + 6);
        at = 12;
        for (g = 0; g < groups && at + 8 <= size; g++) {
            unsigned int entries = le16(data + at + 6), e;
            at += 8;
            for (e = 0; e < entries && at + 16 <= size; e++) {
                unsigned int offset = le32(data + at + 8), length = le32(data + at + 12);
                ClassFile c;
                at += 16;
                if (offset > size || length > size - offset)
                    continue;
                if (read_class(data + offset, length, &c) && class_is(&c, c.super_class, "xeno/Stage")) {
                    const Method *entered = find_method(&c, "entered", "(I)V");
                    const Method *kick = find_method(&c, "KickEvent", "(II)V");
                    sExits.found = 1;
                    if (entered)
                        split_handler(&c, entered, 1, sExits.entered, FLOOR_SCRIPTS);
                    if (kick)
                        split_handler(&c, kick, 2, sExits.kick, EVENT_PAIRS);
                }
                free(c.constants);
            }
        }
    }
    free(data);
    return &sExits;
}

/* "cf0241:5 / ev1900" */
static void exits_text(const CaseExits *exits, char *out, size_t size) {
    size_t used = 0;
    int i;
    out[0] = 0;
    for (i = 0; i < exits->count && used < size; i++) {
        const Destination *d = &exits->to[i];
        int n;
        if (d->event)
            n = snprintf(out + used, size - used, "%sev%04d", i ? " / " : "", d->scene % 10000);
        else
            n = snprintf(out + used, size - used, "%scf%04d:%d", i ? " / " : "", d->scene % 10000, d->entrance);
        if (n < 0)
            break;
        used += (size_t)n;
    }
}

/* ---- Walk mesh ---- */

/* The fill of a floor attribute class, 0 for a plain floor. */
static uint32_t walk_fill(unsigned long long attribute, int alpha) {
    unsigned int low = (unsigned int)attribute;
    if (low & 7)
        return RGBA(230, 40, 40, alpha); /* wall */
    if (floor_script_of(attribute))
        return RGBA(240, 220, 40, alpha); /* floor script */
    if ((low & 0x00300000) != 0 && (low & CAMERA_ZONE_SELECT) == 0)
        return RGBA(200, 60, 220, alpha); /* ladder or its arrival point */
    if ((low & 0x0f000000) != 0 && (low & CAMERA_ZONE_SELECT) == 0)
        return RGBA(40, 110, 240, alpha); /* conveyor */
    if (low & 0x10)
        return RGBA(40, 220, 230, alpha); /* walk only */
    if ((low & 0xe000) == 0x4000)
        return RGBA(40, 200, 140, alpha); /* height from the height table */
    if ((low & 0x8000) && (low & 0x0f00))
        return RGBA(170, 120, 60, alpha); /* footstep effect */
    return 0;
}

static void walk_triangle(void *user, const UnduDebugTriangle *t) {
    int bright = *(const int *)user;
    uint32_t fill = walk_fill(t->attribute, bright ? 70 : 30);
    int edge;

    if (fill)
        zdbg_world_triangle(t->corner[0], t->corner[1], t->corner[2], 0, fill);
    for (edge = 0; edge < 3; edge++) {
        int blocked;
        if (!(t->owned & (1 << edge)))
            continue;
        blocked = (t->open & (1 << edge)) || (t->neighbor_attribute[edge] & 7) || (t->attribute & 7);
        zdbg_world_line(t->corner[edge], t->corner[(edge + 1) % 3],
                        blocked ? RGBA(255, 60, 50, bright ? 255 : 120)
                                : RGBA(220, 230, 240, bright ? 110 : 45));
    }
}

static void emit_walk(void *user) {
    const LayoutHeader *current = player_floor();
    const LayoutHeader *mesh;
    int i;
    (void)user;
    for (i = 0; (mesh = x1_UnduDataGetHeader(LIST_WALK, UNDU_HEADER_DIRECT + i)) != 0; i++) {
        int bright = mesh == current;
        x1_UnduDebugMesh(mesh, walk_triangle, &bright);
    }
}

/* ---- Camera zones ---- */

static int zone_of(unsigned long long attribute) {
    unsigned int low = (unsigned int)attribute;
    if ((low & CAMERA_ZONE_MASK) == CAMERA_ZONE_SELECT)
        return (int)((low >> CAMERA_ZONE_SHIFT) & CAMERA_ZONE_INDEX_MASK) + 1;
    return CAMERA_ZONE_KEEP;
}

typedef struct ZoneWork {
    int pass;
    double sum[CAMERA_ZONES + 1][3];
    double area[CAMERA_ZONES + 1];
    float best[CAMERA_ZONES + 1][3];
    float best_distance[CAMERA_ZONES + 1];
} ZoneWork;

static ZoneWork sZones;

static uint32_t zone_colour(int zone, int alpha) {
    static const unsigned char palette[12][3] = {{230, 90, 70},  {80, 170, 240}, {120, 210, 90}, {240, 190, 60},
                                                 {190, 110, 230}, {60, 210, 200}, {240, 130, 190}, {160, 160, 70},
                                                 {90, 120, 230}, {230, 140, 60}, {150, 230, 160}, {200, 80, 120}};
    const unsigned char *p;
    if (zone == CAMERA_ZONE_KEEP)
        return RGBA(150, 150, 150, alpha);
    p = palette[zone % 12];
    return RGBA(p[0], p[1], p[2], alpha);
}

static void zone_triangle(void *user, const UnduDebugTriangle *t) {
    ZoneWork *w = user;
    int zone = zone_of(t->attribute);
    float centre[3];
    int edge;

    centre_of(t, centre);
    if (w->pass == 0) {
        float ux = t->corner[1][0] - t->corner[0][0], uz = t->corner[1][2] - t->corner[0][2];
        float vx = t->corner[2][0] - t->corner[0][0], vz = t->corner[2][2] - t->corner[0][2];
        double area = fabs((double)ux * vz - (double)uz * vx) * 0.5 + 1e-6;
        w->sum[zone][0] += centre[0] * area;
        w->sum[zone][1] += centre[1] * area;
        w->sum[zone][2] += centre[2] * area;
        w->area[zone] += area;
        return;
    }
    if (w->pass == 1) {
        double m[3];
        float d;
        int i;
        for (i = 0; i < 3; i++)
            m[i] = w->sum[zone][i] / w->area[zone];
        d = (float)((centre[0] - m[0]) * (centre[0] - m[0]) + (centre[2] - m[2]) * (centre[2] - m[2]));
        if (w->best_distance[zone] < 0 || d < w->best_distance[zone]) {
            w->best_distance[zone] = d;
            memcpy(w->best[zone], centre, sizeof(centre));
        }
        return;
    }
    zdbg_world_triangle(t->corner[0], t->corner[1], t->corner[2], 0,
                        zone_colour(zone, zone == x1_GameLoopState.camera_index ? 110 : 55));
    for (edge = 0; edge < 3; edge++) {
        if (!(t->owned & (1 << edge)))
            continue;
        if ((t->open & (1 << edge)) || zone_of(t->neighbor_attribute[edge]) != zone)
            zdbg_world_line(t->corner[edge], t->corner[(edge + 1) % 3], RGBA(255, 255, 255, 200));
    }
}

static void emit_camera_zones(void *user) {
    const LayoutHeader *mesh = x1_UnduDataGetHeader(LIST_CAMERA_ZONES, UNDU_HEADER_DIRECT);
    ZoneWork *w = &sZones;
    int zone;
    (void)user;
    if (mesh == 0)
        return;
    memset(w, 0, sizeof(*w));
    for (zone = 0; zone <= CAMERA_ZONES; zone++)
        w->best_distance[zone] = -1;
    for (w->pass = 0; w->pass < 3; w->pass++)
        x1_UnduDebugMesh(mesh, zone_triangle, w);
    for (zone = 0; zone <= CAMERA_ZONES; zone++) {
        if (w->area[zone] <= 0)
            continue;
        if (zone == CAMERA_ZONE_KEEP)
            zdbg_world_text(w->best[zone], RGBA(200, 200, 200, 255), "%s", text("x1.world.zone_keep"));
        else if (zone == x1_GameLoopState.camera_index)
            zdbg_world_text(w->best[zone], RGBA(255, 255, 255, 255), "%s %d (%s)", text("x1.world.camera"), zone,
                            text("x1.world.now"));
        else
            zdbg_world_text(w->best[zone], zone_colour(zone, 255), "%s %d", text("x1.world.camera"), zone);
    }
}

/* ---- Triggers and exits ---- */

typedef struct ScriptAreas {
    int pass;
    int exits_only;
    const SceneExits *exits;
    double sum[FLOOR_SCRIPTS][3];
    double count[FLOOR_SCRIPTS];
    float best[FLOOR_SCRIPTS][3];
    float best_distance[FLOOR_SCRIPTS];
} ScriptAreas;

static ScriptAreas sAreas;

static int area_shown(const ScriptAreas *w, int n) {
    if (n <= 0)
        return 0;
    return !w->exits_only || (w->exits->found && w->exits->entered[n - 1].count > 0);
}

static void area_triangle(void *user, const UnduDebugTriangle *t) {
    ScriptAreas *w = user;
    int n = floor_script_of(t->attribute);
    float centre[3];
    int edge;
    uint32_t colour = w->exits_only ? RGBA(255, 150, 40, 255) : RGBA(240, 220, 40, 255);

    if (!area_shown(w, n))
        return;
    centre_of(t, centre);
    if (w->pass == 0) {
        int i;
        for (i = 0; i < 3; i++)
            w->sum[n][i] += centre[i];
        w->count[n] += 1;
        return;
    }
    if (w->pass == 1) {
        float d = (float)((centre[0] - w->sum[n][0] / w->count[n]) * (centre[0] - w->sum[n][0] / w->count[n]) +
                          (centre[2] - w->sum[n][2] / w->count[n]) * (centre[2] - w->sum[n][2] / w->count[n]));
        if (w->best_distance[n] < 0 || d < w->best_distance[n]) {
            w->best_distance[n] = d;
            memcpy(w->best[n], centre, sizeof(centre));
        }
        return;
    }
    zdbg_world_triangle(t->corner[0], t->corner[1], t->corner[2], 0, (colour & 0x00ffffffu) | 0x50000000u);
    for (edge = 0; edge < 3; edge++) {
        if ((t->open & (1 << edge)) || floor_script_of(t->neighbor_attribute[edge]) != n)
            zdbg_world_line(t->corner[edge], t->corner[(edge + 1) % 3], colour);
    }
}

static void emit_areas(int exits_only) {
    ScriptAreas *w = &sAreas;
    const LayoutHeader *mesh = player_floor();
    char where[96];
    int n;

    memset(w, 0, sizeof(*w));
    w->exits_only = exits_only;
    w->exits = scene_exits();
    for (n = 0; n < FLOOR_SCRIPTS; n++)
        w->best_distance[n] = -1;
    for (w->pass = 0; w->pass < 3; w->pass++)
        x1_UnduDebugMesh(mesh, area_triangle, w);
    for (n = 1; n < FLOOR_SCRIPTS; n++) {
        if (w->count[n] <= 0)
            continue;
        exits_text(&w->exits->entered[n - 1], where, sizeof(where));
        if (where[0])
            zdbg_world_text(w->best[n], RGBA(255, 190, 90, 255), "%s %d -> %s", text("x1.world.area"), n - 1, where);
        else
            zdbg_world_text(w->best[n], RGBA(240, 220, 40, 255), "%s %d", text("x1.world.area"), n - 1);
    }
}

static const char *const kKindKeys[8] = {
    "x1.world.kind.none",          "x1.world.kind.line_button", "x1.world.kind.line_touch",
    "x1.world.kind.circle_button", "x1.world.kind.square_facing", "x1.world.kind.square_button",
    "x1.world.kind.square_touch",  "x1.world.kind.none"};

/* The locator pairs of group 7, read as Check_Locater reads them (by identifier). */
static void emit_event_pairs(int exits_only) {
    const SceneExits *exits = scene_exits();
    int pair;

    for (pair = 0; pair < EVENT_PAIRS; pair++) {
        const LayoutHeader *first = x1_UnduDataGetHeader(LIST_EVENTS, (unsigned int)(pair * 2));
        const LayoutHeader *second = x1_UnduDataGetHeader(LIST_EVENTS, (unsigned int)(pair * 2 + 1));
        float a[3], b[3], label[3], dx, dz, radius;
        int kind;
        uint32_t colour;
        char where[96];

        if (first == 0 || second == 0)
            break;
        exits_text(&exits->kick[pair], where, sizeof(where));
        if (exits_only && !where[0])
            continue;
        kind = x1_Get_LocaterType_Angle(first->locator.w);
        set3(a, first->locator.x, first->locator.y, first->locator.z);
        set3(b, second->locator.x, second->locator.y, second->locator.z);
        dx = b[0] - a[0];
        dz = b[2] - a[2];
        radius = sqrtf(dx * dx + dz * dz);
        memcpy(label, a, sizeof(label));
        switch (kind) {
        case 1:
        case 2: {
            /* A line the player crosses: drawn with posts, since the test ignores height. */
            float a_up[3], b_up[3];
            colour = kind == 1 ? RGBA(255, 150, 40, 255) : RGBA(255, 70, 70, 255);
            set3(a_up, a[0], a[1] + UP, a[2]);
            set3(b_up, b[0], b[1] + UP, b[2]);
            zdbg_world_line(a, b, colour);
            zdbg_world_line(a_up, b_up, colour);
            zdbg_world_line(a, a_up, colour);
            zdbg_world_line(b, b_up, colour);
            set3(label, (a[0] + b[0]) * 0.5f, (a[1] + b[1]) * 0.5f + UP * 0.5f, (a[2] + b[2]) * 0.5f);
            break;
        }
        case 3:
            colour = RGBA(90, 230, 90, 255);
            zdbg_world_circle(a, radius, 1, colour);
            break;
        case 4:
        case 5:
        case 6: {
            float square[12];
            colour = kind == 6 ? RGBA(230, 80, 230, 255) : RGBA(80, 160, 255, 255);
            set3(square + 0, a[0] - radius, a[1], a[2] - radius);
            set3(square + 3, a[0] + radius, a[1], a[2] - radius);
            set3(square + 6, a[0] + radius, a[1], a[2] + radius);
            set3(square + 9, a[0] - radius, a[1], a[2] + radius);
            zdbg_world_convex(square, 4, colour, (colour & 0x00ffffffu) | 0x30000000u);
            break;
        }
        default: {
            /* No handler: Check_Locater stops here but nothing fires. */
            float c[3], d[3];
            colour = RGBA(160, 160, 160, 255);
            set3(c, a[0] - 0.3f, a[1], a[2] - 0.3f);
            set3(d, a[0] + 0.3f, a[1], a[2] + 0.3f);
            zdbg_world_line(c, d, colour);
            set3(c, a[0] - 0.3f, a[1], a[2] + 0.3f);
            set3(d, a[0] + 0.3f, a[1], a[2] - 0.3f);
            zdbg_world_line(c, d, colour);
            break;
        }
        }
        if (kind < 0 || kind > 7)
            kind = 0;
        if (where[0])
            zdbg_world_text(label, RGBA(255, 190, 90, 255), "%s %d %s -> %s", text("x1.world.event"), pair,
                            text(kKindKeys[kind]), where);
        else
            zdbg_world_text(label, colour, "%s %d %s", text("x1.world.event"), pair, text(kKindKeys[kind]));
    }
}

static void emit_triggers(void *user) {
    (void)user;
    emit_areas(0);
    emit_event_pairs(0);
}

/* ---- Entrances and exits ---- */

static void emit_entrances(void *user) {
    const LayoutHeader *locator;
    int i;
    (void)user;
    for (i = 0; (locator = x1_UnduDataGetHeader(LIST_ENTRANCES, UNDU_HEADER_DIRECT + i)) != 0; i++) {
        float at[3], tip[3], left[3], right[3], label[3];
        float yaw = locator->locator.w, s = sinf(yaw), c = cosf(yaw);
        uint32_t colour = i == x1_GameLoopState.entrance ? RGBA(90, 255, 120, 255) : RGBA(80, 220, 255, 255);

        set3(at, locator->locator.x, locator->locator.y, locator->locator.z);
        set3(tip, at[0] + s * 0.8f, at[1], at[2] + c * 0.8f);
        set3(left, at[0] + s * 0.55f - c * 0.15f, at[1], at[2] + c * 0.55f + s * 0.15f);
        set3(right, at[0] + s * 0.55f + c * 0.15f, at[1], at[2] + c * 0.55f - s * 0.15f);
        zdbg_world_circle(at, 0.3f, 1, colour);
        zdbg_world_line(at, tip, colour);
        zdbg_world_line(tip, left, colour);
        zdbg_world_line(tip, right, colour);
        /* Entrances at the same point share one label, written by the first of them. */
        {
            char numbers[96];
            size_t used = 0;
            int j, first = 1, now = 0;
            const LayoutHeader *other;
            for (j = 0; j < i && first; j++) {
                other = x1_UnduDataGetHeader(LIST_ENTRANCES, UNDU_HEADER_DIRECT + j);
                if (other != 0 && fabsf(other->locator.x - at[0]) < 0.01f &&
                    fabsf(other->locator.y - at[1]) < 0.01f && fabsf(other->locator.z - at[2]) < 0.01f)
                    first = 0;
            }
            if (!first)
                continue;
            numbers[0] = 0;
            for (j = i; (other = x1_UnduDataGetHeader(LIST_ENTRANCES, UNDU_HEADER_DIRECT + j)) != 0; j++) {
                int n;
                if (fabsf(other->locator.x - at[0]) >= 0.01f || fabsf(other->locator.y - at[1]) >= 0.01f ||
                    fabsf(other->locator.z - at[2]) >= 0.01f)
                    continue;
                if (j == x1_GameLoopState.entrance)
                    now = 1;
                n = snprintf(numbers + used, sizeof(numbers) - used, "%s%d", used ? ", " : "", j);
                if (n < 0 || (size_t)n >= sizeof(numbers) - used)
                    break;
                used += (size_t)n;
            }
            set3(label, at[0], at[1] + UP * 0.4f, at[2]);
            if (now)
                zdbg_world_text(label, RGBA(90, 255, 120, 255), "%s %s (%s)", text("x1.world.entrance"), numbers,
                                text("x1.world.now"));
            else
                zdbg_world_text(label, colour, "%s %s", text("x1.world.entrance"), numbers);
        }
    }
    emit_areas(1);
    emit_event_pairs(1);
}

/* ---- Actors ---- */

static void emit_actors(void *user) {
    int i;
    (void)user;
    for (i = 0; i < ACTOR_COUNT; i++) {
        const Actor *a = &x1_actor[i];
        float at[3], tip[3], label[3];
        float radius, s, c;
        uint32_t colour;

        if (a->inUseId == 0)
            continue;
        /* GameDispTag's colours: the player's kind, characters, enemies, others. */
        if (a == x1_GameLoopState.controlled_actor)
            colour = RGBA(255, 255, 255, 255);
        else if (a->kind == 1)
            colour = RGBA(255, 153, 51, 255);
        else if ((a->inUseId & ID_CLASS_MASK) == 0)
            colour = RGBA(51, 153, 255, 255);
        else if ((a->inUseId & ID_CLASS_MASK) == 0x4000)
            colour = RGBA(51, 255, 51, 255);
        else if ((a->inUseId & ID_CLASS_MASK) == 0x2000)
            colour = RGBA(255, 51, 51, 255);
        else
            colour = RGBA(220, 220, 220, 255);
        radius = a->body_radius > 0.01f && a->body_radius < 20.0f ? a->body_radius : 0.35f;
        s = sinf(a->rotation.y);
        c = cosf(a->rotation.y);
        set3(at, a->position.x, a->position.y, a->position.z);
        set3(tip, at[0] + s * radius * 1.8f, at[1], at[2] + c * radius * 1.8f);
        zdbg_world_circle(at, radius, 1, colour);
        zdbg_world_line(at, tip, colour);
        set3(label, at[0], at[1] + UP * 0.2f, at[2]);
        zdbg_world_text(label, colour, "%d %04x", i, (unsigned int)(unsigned short)a->inUseId);
    }
}

/* ---- The panel's note on the original's own drawing ---- */

static void panel_extra(void *user) {
    char line[160];
    (void)user;
    zdbg_text_wrapped("%s", text("x1.world.original"));
    snprintf(line, sizeof(line), "%s: %s, %s: %s, %s: %s", text("x1.debug.display.collision"),
             text(x1_collflg ? "x1.world.on" : "x1.world.off"), text("x1.debug.display.objects"),
             text(x1_dispflg ? "x1.world.on" : "x1.world.off"), text("x1.debug.display.shots"),
             text(x1_lineflg ? "x1.world.on" : "x1.world.off"));
    zdbg_text_wrapped("%s", line);
    if (zdbg_game_changes_allowed()) {
        if (zdbg_button(text("x1.world.open_original")))
            zdbg_action_request("base.panel panel=x1.collision open=1");
    } else {
        zdbg_text_state(ZDBG_STATE_INACTIVE, "%s", text("x1.world.original_needs_tools"));
    }
}

int x1_debug_world_exit_text(int event, int number, char *out, size_t size) {
    const SceneExits *exits = scene_exits();
    if (size == 0)
        return 0;
    out[0] = 0;
    if (!exits->found || number < 0 || number >= (event ? EVENT_PAIRS : FLOOR_SCRIPTS))
        return 0;
    exits_text(event ? &exits->kick[number] : &exits->entered[number], out, size);
    return out[0] != 0;
}

/* ---- Registration ---- */

static void add_layer(const char *id, const char *key, void (*emit)(void *)) {
    ZdbgWorldLayerDesc d;
    char title[64], help[64];
    memset(&d, 0, sizeof(d));
    snprintf(title, sizeof(title), "x1.world.%s.title", key);
    snprintf(help, sizeof(help), "x1.world.%s.help", key);
    d.id = id;
    d.title_key = title;
    d.help_key = help;
    d.emit = emit;
    d.unavailable = need_field;
    zdbg_add_world_layer(&d);
}

void x1_debug_world_register(void) {
    zdbg_world_set_view_source(view_source, 0);
    add_layer("x1.walk_mesh", "walk_mesh", emit_walk);
    add_layer("x1.camera_zones", "camera_zones", emit_camera_zones);
    add_layer("x1.triggers", "triggers", emit_triggers);
    add_layer("x1.entrances", "entrances", emit_entrances);
    add_layer("x1.actors", "actors", emit_actors);
    zdbg_world_set_panel_extra(panel_extra, 0);
    zdbg_add_layout("tester", 0, "base.world");
}
