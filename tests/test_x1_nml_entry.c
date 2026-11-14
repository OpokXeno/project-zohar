/* The entry side of the model library against real models of the converted pack: a map, a
 * character and the character's face are registered through nmlModelEntry and the setters
 * with a camera, and the group lists are compared with lists that this test computes with
 * its own reader of the model file.
 *
 * The expected lists come from the rules in documentation/libraries/nml.md:
 *   - a block is skipped when its clip byte is set, when it is hidden (flag 0x8) or when its
 *     part is in the list of hidden parts
 *   - it goes into the alpha group when its material is transparent (material flags 2 or 4),
 *     when the model is entered as transparent, or when its part has a transparency.
 *     Render level 0x800 keeps it out unless the model is entered as transparent. Blocks of
 *     the map's last entry parts go to a list of their own
 *   - it goes into the non-alpha group unless its material has bit 2, the model is entered
 *     as transparent, its material has both 4 and 0x40000, or its part has a transparency
 *   - non-alpha blocks fill the pool upward from slot 1, alpha blocks downward from its last slot.
 *     A block the view test leaves out stays in its place among them with the reason, and the
 *     groups count the blocks kept (gameBlockCount) as the original did. The left-out blocks of
 *     a model without a group of that kind form a group apart
 *   - the group flags follow the request bits of the render status
 *   - the family is ENV for a skinned block and PLAIN otherwise, with point lights ADD_ENV
 *     and ADD, except a map block without normal indices, which stays PLAIN
 *   - an alpha group's sort key is the squared distance from the camera to the model's
 *     centre plus the sort offset, a model with named parts uses the point (10000, 10000,
 *     10000), the sort is far to near and keeps the entry order of equal keys, and the last
 *     entry blocks follow as one group each with the key 0
 *   - a child entered behind its parent adds to the parent's groups, and a face's alpha
 *     blocks are drawn before the parent's
 * The view test is checked with a test of the block spheres against the camera's position
 * and field of view that only decides the blocks inside or outside by a wide margin.
 * Exit code 77 means that the pack is not there and the test was skipped. */
#include "main/face_point.h"
#include "main/nml_model_set.h"
#include "main/xgl_2.h"
#include "main/xgl_camera.h"
#include "main/xgl_render.h"
#include "main/xgl_studio.h"
#include "main/xgl_timer0.h"
#include "nml_model_set.h"
#include "x1_files.h"
#include "x1_nml.h"
#include "zohar/zfs.h"
#include "zohar/zmem.h"
#include "zohar/zr_scene.h"
#include "zohar/zrt.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "x1_test_data.h"

#undef printf

#define PACK_PATH X1_TEST_MAIN_PACK
#define MAP_PATH "data\\map\\MC_VOK03.lex"
#define BODY_PATH "data\\char\\pc\\kosmos.lex"
#define FACE_PATH "data\\char\\pc\\kosmos_face.lex"
#define ARX_MAGIC 0x00585241u
/* The pool's last slot: the original's 4096 slots and the room for the blocks the view test
 * leaves out among them. */
#define POOL_LAST 12287

void x1_xglRenderSetReso(int resolution);
void x1_xglCullingMapInit(void);
void x1_xglCullingMapSet(const void *cullingMap);
int x1_check_culling_map(const char *name);
void x1_nmlModelFlush(void);

/* ---- Checks ---- */
static int failures;
static int checks;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        checks++;                                                                                                      \
        if (!(condition)) {                                                                                            \
            failures++;                                                                                                \
            if (failures < 40)                                                                                         \
                printf("FAILED line %d: %s\n", __LINE__, #condition);                                                  \
        }                                                                                                              \
    } while (0)

#define CHECK_INT(actual, expected)                                                                                    \
    do {                                                                                                               \
        long long actual_value = (actual);                                                                             \
        long long expected_value = (expected);                                                                         \
        checks++;                                                                                                      \
        if (actual_value != expected_value) {                                                                          \
            failures++;                                                                                                \
            if (failures < 40)                                                                                         \
                printf("FAILED line %d: %s is %lld, expected %lld\n", __LINE__, #actual, actual_value,                 \
                       expected_value);                                                                                \
        }                                                                                                              \
    } while (0)

#define CHECK_NEAR(actual, expected, tolerance)                                                                        \
    do {                                                                                                               \
        double actual_value = (actual);                                                                                \
        double expected_value = (expected);                                                                            \
        checks++;                                                                                                      \
        if (!(fabs(actual_value - expected_value) <= (tolerance))) {                                                   \
            failures++;                                                                                                \
            if (failures < 40)                                                                                         \
                printf("FAILED line %d: %s is %.7g, expected %.7g\n", __LINE__, #actual, actual_value,                 \
                       expected_value);                                                                                \
        }                                                                                                              \
    } while (0)

/* ---- Stand-ins for game symbols of files that this test does not link ---- */
#define STAND_IN __attribute__((weak))

STAND_IN unsigned char x1_GameLoopState[0x2A030] __attribute__((aligned(16)));

static int effect_draws;
static int stealth_calls;

STAND_IN void x1_sefDrawEffect(void) {
    effect_draws++;
}
STAND_IN void x1_nmlFilterStealthMake(int partIndex, StudioCamera *camera, LayoutStore *layout, float widthScale) {
    (void)partIndex;
    (void)camera;
    (void)layout;
    (void)widthScale;
    stealth_calls++;
}
STAND_IN int x1_SCRIPT_getCfTime(void) {
    return 10;
}

/* ---- Reading the files ---- */
static ZfsSystem *files;
static ZmemScope *scope;

/* Reads a whole file into game memory and expands it when it is packed. */
static void *load_file(const char *path, int *size_out) {
    ZfsFile *file = zfs_open(files, path);
    int size;
    uint32_t *data;

    if (!file) {
        printf("%s is not in the pack\n", path);
        return 0;
    }
    size = (int)zfs_size(file);
    data = zmem_alloc(scope, (size_t)size + 64, 16, path);
    if (!data || zfs_read(file, 0, data, size) != 0) {
        printf("cannot read %s\n", path);
        zfs_close(file);
        return 0;
    }
    zfs_close(file);
    if (size >= 12 && data[0] == ARX_MAGIC) {
        int expanded_size = (int)data[1];
        uint32_t *expanded = zmem_alloc(scope, (size_t)expanded_size + 64, 16, path);

        if (!expanded || x1_xglArxExtract(expanded, data) != expanded_size) {
            printf("cannot expand %s\n", path);
            return 0;
        }
        data = expanded;
        size = expanded_size;
    }
    *size_out = size;
    return data;
}

/* ---- This test's own reader of a model file ---- */
static unsigned read_u16(const unsigned char *bytes, size_t offset) {
    return (unsigned)bytes[offset] | (unsigned)bytes[offset + 1] << 8;
}
static uint32_t read_u32(const unsigned char *bytes, size_t offset) {
    return read_u16(bytes, offset) | (uint32_t)read_u16(bytes, offset + 2) << 16;
}
static float read_f32(const unsigned char *bytes, size_t offset) {
    uint32_t bits = read_u32(bytes, offset);
    float value;

    memcpy(&value, &bits, 4);
    return value;
}

typedef struct FileModel {
    const unsigned char *bytes;
    int part_count, block_count, joint_count;
    uint32_t matrices;    /* offset of array A */
    uint32_t skin, joint; /* offsets of arrays C and D */
} FileModel;

static FileModel file_model(const void *data) {
    FileModel m;

    m.bytes = data;
    m.part_count = (int)read_u32(m.bytes, 0x40);
    m.block_count = (int)read_u32(m.bytes, 0x44);
    m.joint_count = (int)read_u32(m.bytes, 0x48);
    m.matrices = read_u32(m.bytes, 0x50);
    m.skin = read_u32(m.bytes, 0x58);
    m.joint = read_u32(m.bytes, 0x5c);
    return m;
}
static size_t block_offset(const FileModel *m, int block) {
    return read_u32(m->bytes, 0xb0 + (size_t)block * 4);
}
static uint32_t block_flags(const FileModel *m, int block) {
    return read_u32(m->bytes, block_offset(m, block) + 0x20);
}
static int block_part(const FileModel *m, int block) {
    return (int)read_u32(m->bytes, block_offset(m, block) + 0x2c);
}
static uint32_t block_material(const FileModel *m, int block) {
    return read_u32(m->bytes, block_offset(m, block) + 0xc0);
}

/* ---- The expected lists ---- */
#define RENDER_PLACE 0x1u
#define RENDER_FOG 0x2u
#define RENDER_STENCIL 0x4u
#define RENDER_ZWRITE 0x8u
#define RENDER_LIGHT 0x10u
#define RENDER_TOUMEI 0x20u
#define RENDER_PROREAL 0x800u
#define RENDER_POINT_LIGHT 0x1000u
#define RENDER_TEXMAP_TEXTURE 0x4000u
#define RENDER_MAP_ENTRY 0x10000u
#define RENDER_CULLED 0x20000u
#define RENDER_TEXMAP_DROP 0x40000u
#define RENDER_FACE 0x100000u
#define RENDER_TEXMAP_CIRCLE 0x200000u
#define RENDER_TEXMAP_DROP_CIRCLE 0x400000u
#define RENDER_BACK_CLEAR 0x800000u
#define RENDER_GLOBAL_POINT_LIGHT 0x2000000u

typedef struct Routing {
    uint32_t status; /* render status the entry is expected to have */
    uint32_t render_level;
    int hidden_parts[8], hidden_part_count;
    int clear_parts[8], clear_part_count; /* parts with a transparency */
    int last_parts[12], last_part_count;  /* the map's last entry parts */
    const unsigned char *clip;            /* one byte per block, nonzero: left out. Null: none */
} Routing;

typedef struct Lists {
    int opaque[4096], opaque_count;
    int alpha[4096], alpha_count;
    int last[4096], last_count;
    int both;
} Lists;

static int in_list(const int *list, int count, int value) {
    int index;

    for (index = 0; index < count; index++)
        if (list[index] == value)
            return 1;
    return 0;
}

static void expected_lists(const FileModel *m, const Routing *r, Lists *out) {
    int block;

    out->opaque_count = out->alpha_count = out->last_count = out->both = 0;
    for (block = 0; block < m->block_count; block++) {
        uint32_t material = block_material(m, block);
        int part = block_part(m, block);
        int toumei = (r->status & RENDER_TOUMEI) != 0;
        int clear_part = in_list(r->clear_parts, r->clear_part_count, part);
        int alpha;
        int opaque;

        if (r->clip && r->clip[block])
            continue;
        if (block_flags(m, block) & 0x8)
            continue;
        if (in_list(r->hidden_parts, r->hidden_part_count, part))
            continue;
        alpha = (material & 6) != 0 || toumei || clear_part;
        if ((r->render_level & 0x800) && !toumei)
            alpha = 0;
        opaque = !(material & 2) && !toumei && (material & 0x40004) != 0x40004 && !clear_part;
        if (alpha) {
            if (in_list(r->last_parts, r->last_part_count, part))
                out->last[out->last_count++] = block;
            else
                out->alpha[out->alpha_count++] = block;
        }
        if (opaque)
            out->opaque[out->opaque_count++] = block;
        if (alpha && opaque)
            out->both++;
    }
}

static uint32_t expected_group_flags(uint32_t status) {
    uint32_t flags = 0;

    if (status & RENDER_TEXMAP_TEXTURE)
        flags |= 0x1;
    if (status & RENDER_STENCIL)
        flags |= 0x2;
    if (status & RENDER_FOG)
        flags |= 0x4;
    if (status & RENDER_PROREAL)
        flags |= 0x8;
    if (status & RENDER_MAP_ENTRY)
        flags |= 0x10;
    if (status & RENDER_TOUMEI)
        flags |= 0x20;
    if (status & RENDER_CULLED)
        flags |= 0x40;
    if (status & RENDER_TEXMAP_DROP)
        flags |= 0x80;
    if (status & RENDER_TEXMAP_CIRCLE)
        flags |= 0x100;
    if (status & RENDER_TEXMAP_DROP_CIRCLE)
        flags |= 0x200;
    if (status & RENDER_ZWRITE)
        flags |= 0x400;
    if (status & RENDER_BACK_CLEAR)
        flags |= 0x800;
    return flags;
}

static int expected_family(const FileModel *m, int block, uint32_t status) {
    int skinned = (block_flags(m, block) & 1) != 0;
    uint32_t material = block_material(m, block);

    if (status & (RENDER_POINT_LIGHT | RENDER_GLOBAL_POINT_LIGHT)) {
        if (skinned)
            return 4;
        if ((material & 0x10) && !(material & 0x10000))
            return 2;
        return 5;
    }
    return skinned ? 1 : 2;
}

/* Compares the slots of a group with a list of block indices, passing over the slots of blocks
 * the view test left out. An alpha group runs downward from its first slot. Returns the slot
 * after the last one compared. */
static int check_group_slots(const FileModel *m, const void *model, int alpha, int first_slot, const int *blocks,
                             int count, int model_index, uint32_t status) {
    int index;
    int number = first_slot;

    for (index = 0; index < count; index++) {
        NmlEntrySlotInfo slot;

        for (;;) {
            if (x1_nmlModelSlotInfo(number, &slot) != 0) {
                CHECK(!"the slot is in use");
                return number;
            }
            number += alpha ? -1 : 1;
            if ((slot.cull & ZR_CULL_REASONS) == 0)
                break;
            CHECK_INT(slot.modelIndex, model_index);
        }
        CHECK_INT(slot.blockIndex, blocks[index]);
        CHECK(slot.block == (const NmlModelBlock *)((const char *)model + block_offset(m, blocks[index])));
        CHECK_INT(slot.modelIndex, model_index);
        CHECK(slot.layout == x1_nmlModelEntryLayout(model_index));
        CHECK_INT(slot.family, expected_family(m, blocks[index], status));
    }
    return number;
}

/* ---- The camera ---- */
static StudioCamera *camera;

static void camera_place(float x, float y, float z, float turn_y) {
    camera->position.vector.x = x;
    camera->position.vector.y = y;
    camera->position.vector.z = z;
    camera->position.vector.w = 1.0f;
    camera->rotation.vector.x = 0.0f;
    camera->rotation.vector.y = turn_y;
    camera->rotation.vector.z = 0.0f;
    x1_xglCameraMove(camera);
    /* The library compares the camera with the one of the last flush. */
    x1_nmlModelFlushClear();
}

static void identity(Matrix4 matrix) {
    memset(matrix, 0, sizeof(Matrix4));
    matrix[0][0] = matrix[1][1] = matrix[2][2] = matrix[3][3] = 1.0f;
}

/* A point as a row vector times a 4 x 4 matrix of the file or of the game. */
static void transform(double out[4], const double in[4], const float *matrix) {
    int column;

    for (column = 0; column < 4; column++)
        out[column] = in[0] * matrix[0 + column] + in[1] * matrix[4 + column] + in[2] * matrix[8 + column] +
                      in[3] * matrix[12 + column];
}

/* The sphere of a block in the world: its centre through the block's part matrix, for a
 * model placed at the origin. */
static void block_sphere(const FileModel *m, int block, double centre[4], double *radius) {
    size_t offset = block_offset(m, block);
    unsigned part_matrix = read_u16(m->bytes, offset + 0x30);
    float matrix[16];
    double local[4];
    int index;

    for (index = 0; index < 16; index++)
        matrix[index] = read_f32(m->bytes, m->matrices + (size_t)(part_matrix - 1) * 64 + (size_t)index * 4);
    for (index = 0; index < 3; index++)
        local[index] = read_f32(m->bytes, offset + 0x90 + (size_t)index * 4);
    local[3] = 1.0;
    *radius = read_f32(m->bytes, offset + 0x94 + 8);
    transform(centre, local, matrix);
}

/* 1 when the sphere lies inside the view by a wide margin, -1 when it lies outside by a
 * wide margin, 0 when this test does not decide. The camera is not turned in the cases
 * that use this, so it looks along -z from its position, and its view opens by
 * tan(fov / 2) upward and downward and by somewhat more to the sides (the picture is wider
 * than high: less than 1.5 times). */
static int sphere_in_view(const double centre[4], double radius) {
    double depth = camera->position.vector.z - centre[2];
    double side = fabs(centre[0] - camera->position.vector.x);
    double height = fabs(centre[1] - camera->position.vector.y);
    double open = tan(camera->fov * 0.5);

    if (depth < -(1.5 * radius + 1.0))
        return -1;
    if (depth > 0.0 && (side - 2.0 * radius > depth * open * 1.5 || height - 2.0 * radius > depth * open * 1.1))
        return -1;
    if (depth > 2.0 * radius + 2.0 && depth < 500.0 && side + 2.0 * radius < depth * open &&
        height + 2.0 * radius < depth * open)
        return 1;
    return 0;
}

/* The centre of a skinned model in its own space: the origin of its first skin joint, the
 * rest position of the joint's constant matrix taken back through that matrix's rotation
 * and forward through the skin matrix. */
static void skinned_centre(const FileModel *m, double centre[4]) {
    float skin[16];
    float rest[16];
    double joint[4];
    int k;

    for (k = 0; k < 16; k++) {
        skin[k] = read_f32(m->bytes, m->skin + (size_t)k * 4);
        rest[k] = read_f32(m->bytes, m->joint + (size_t)k * 4);
    }
    for (k = 0; k < 3; k++)
        joint[k] =
            -((double)rest[k * 4] * rest[12] + (double)rest[k * 4 + 1] * rest[13] + (double)rest[k * 4 + 2] * rest[14]);
    joint[3] = 1.0;
    transform(centre, joint, skin);
}

/* ---- Tests ---- */

static void test_setters(void *texture_set) {
    const LayoutStore *in = x1_nmlModelInputLayout();
    Matrix4 place;
    Matrix4 colors;
    Matrix4 normals;
    Vector4 vector = {0.25f, 0.5f, 0.75f, 1.0f};
    Vector4 position = {1.0f, 2.0f, 3.0f, 1.0f};
    char stack_set[32] = "XTX";
    int row;
    int column;
    int index;

    x1_nmlModelConstruct();
    /* The defaults of the store. */
    CHECK_INT(in->fields.render_status, 0);
    CHECK_INT(in->fields.alpha, 0x44);
    CHECK_NEAR(in->fields.transparency, 1.0, 0);
    CHECK_NEAR(in->fields.circleShadowScale, 1.0, 0);
    CHECK_NEAR(in->fields.alphaLimit, 1.0, 0);
    CHECK_INT(in->fields.window, 0);
    CHECK_INT(in->fields.renderLevel, 0);
    CHECK(in->fields.texture == 0);
    CHECK_INT(in->fields.pixelAlpha, 117);
    for (index = 0; index < 4; index++) {
        CHECK_NEAR(in->fields.viewportAlpha[index], 1.0, 0);
        CHECK_NEAR(in->fields.fogIntensity[index], 1.0, 0);
        CHECK_INT(in->fields.viewportFlags[index], 0);
    }
    for (row = 0; row < 4; row++)
        for (column = 0; column < 4; column++) {
            CHECK_NEAR(in->fields.place[row][column], row == column, 0);
            CHECK_NEAR(in->fields.inversePlace[row][column], row == column, 0);
        }
    CHECK_INT(x1_g_aSubWindow[0], 2);
    CHECK_INT(x1_g_aSubWindow[1] | x1_g_aSubWindow[2] | x1_g_aSubWindow[3], 0);

    /* Placement: the matrix, its inverse and the request bit. */
    identity(place);
    place[0][0] = 0.0f;
    place[0][2] = -2.0f;
    place[2][0] = 2.0f;
    place[2][2] = 0.0f;
    place[1][1] = 2.0f;
    place[3][0] = 5.0f;
    place[3][1] = -3.0f;
    place[3][2] = 7.0f;
    x1_nmlModelSetPlace(&place);
    CHECK(memcmp(in->fields.place, place, sizeof(place)) == 0);
    CHECK_INT(in->fields.render_status & RENDER_PLACE, RENDER_PLACE);
    for (row = 0; row < 4; row++)
        for (column = 0; column < 4; column++) {
            double sum = 0.0;
            int k;

            for (k = 0; k < 4; k++)
                sum += (double)place[row][k] * in->fields.inversePlace[k][column];
            /* The inverse takes the rotation with its scale and the translation. */
            if (row < 3 && column < 3)
                CHECK_NEAR(sum, row == column, 1e-5);
        }

    /* Lights. */
    for (row = 0; row < 4; row++)
        for (column = 0; column < 4; column++) {
            colors[row][column] = (float)(row * 4 + column) * 0.0625f;
            normals[row][column] = (float)(row * 4 + column) * -0.125f;
        }
    x1_nmlModelSetLight(&colors, &normals);
    CHECK(memcmp(in->fields.lightColorMatrix, colors, sizeof(colors)) == 0);
    CHECK(memcmp(in->fields.lightNormalMatrix, normals, sizeof(normals)) == 0);
    CHECK_INT(in->fields.render_status & RENDER_LIGHT, RENDER_LIGHT);
    x1_nmlModelSetPointLight(1, &position, &vector);
    CHECK(memcmp(&in->fields.pointPosition[1], &position, 16) == 0);
    CHECK_NEAR(in->fields.pointColor[1].x, 32.0, 0);
    CHECK_NEAR(in->fields.pointColor[1].y, 64.0, 0);
    CHECK_NEAR(in->fields.pointColor[1].z, 96.0, 0);
    CHECK_INT(in->fields.render_status & RENDER_POINT_LIGHT, RENDER_POINT_LIGHT);
    x1_nmlModelSetPointLight(3, &position, &vector); /* no fourth light */
    CHECK_NEAR(in->fields.pointColor[3].x, 0.0, 0);

    /* Material and transparency. */
    x1_nmlModelSetAlpha(0x48);
    CHECK_INT(in->fields.alpha, 0x48);
    x1_nmlModelSetTransparency(1.5f);
    CHECK_NEAR(in->fields.transparency, 1.0, 0);
    x1_nmlModelSetTransparency(-1.0f);
    CHECK_NEAR(in->fields.transparency, 0.0, 0);
    x1_nmlModelSetTransparency(0.25f);
    CHECK_NEAR(in->fields.transparency, 0.25, 0);
    CHECK_NEAR(in->fields.circleShadowScale, 0.25, 0);
    x1_nmlModelSetReflTransparency(3.0f);
    CHECK_NEAR(in->fields.reflTransparency, 1.0, 0);
    x1_nmlModelSetReflTransparency(0.5f);
    CHECK_NEAR(in->fields.reflTransparency, 0.5, 0);
    x1_nmlModelSetMulColor(&vector);
    CHECK(memcmp(&in->fields.multiplyColor, &vector, 16) == 0);
    x1_nmlModelSetTexfunc(3);
    CHECK_INT(in->fields.texfunc, 3);
    x1_nmlModelSetPixelAlpha(0);
    CHECK_INT(in->fields.pixelAlpha, 1);
    x1_nmlModelSetPixelAlpha(500);
    CHECK_INT(in->fields.pixelAlpha, 127);
    x1_nmlModelSetPixelAlpha(64);
    CHECK_INT(in->fields.pixelAlpha, 64);
    for (index = 0; index < 6; index++)
        x1_nmlModelSetPartsPixelAlpha(10 + index, 200 - index * 50);
    CHECK_INT(in->fields.partPixelAlphaCount, 4);
    CHECK_INT(in->fields.partPixelAlpha[0].partId, 10);
    CHECK_INT(in->fields.partPixelAlpha[0].alpha, 127);
    CHECK_INT(in->fields.partPixelAlpha[3].partId, 13);
    CHECK_INT(in->fields.partPixelAlpha[3].alpha, 50);

    /* Request bits. */
    x1_nmlModelSetStencil(0);
    x1_nmlModelSetZwrite(0);
    x1_nmlModelSetToumei(0);
    x1_nmlModelSetFaceModel(0);
    x1_nmlModelSetHumanModel(0);
    CHECK_INT(in->fields.render_status & (RENDER_STENCIL | RENDER_ZWRITE | RENDER_TOUMEI | RENDER_FACE | 0x40), 0);
    x1_nmlModelSetStencil(1);
    x1_nmlModelSetZwrite(1);
    x1_nmlModelSetToumei(1);
    x1_nmlModelSetFaceModel(1);
    x1_nmlModelSetHumanModel(1);
    x1_nmlModelSetFogCancel();
    x1_nmlModelSetRenderStatus(0x100);
    x1_nmlModelSetRenderStatus(0x400); /* not one of the two values it takes */
    CHECK_INT(in->fields.render_status & 0x7ffef6c,
              RENDER_STENCIL | RENDER_ZWRITE | RENDER_TOUMEI | RENDER_FACE | 0x40 | 0x2000 | 0x100);
    CHECK_INT(x1_nmlModelSetRenderLevel(0x200), 0x200);
    CHECK_INT(x1_nmlModelSetRenderLevel(0x4), 0x204);
    x1_nmlModelSetSpecularOff(1);
    CHECK_INT(in->fields.renderLevel, 0x206);

    /* Fog: the parameters of the documented formula. */
    x1_nmlModelSetFogCol(&vector);
    CHECK_NEAR(in->fields.fogColor.color[2], 0.75, 0);
    x1_nmlModelSetFogDist(50.0f, 250.0f, 0.0f, 1.0f);
    CHECK_INT(in->fields.render_status & RENDER_FOG, RENDER_FOG);
    CHECK_NEAR(in->fields.fogPara.x, 0.0, 0);
    CHECK_NEAR(in->fields.fogPara.y, 255.0, 0);
    CHECK_NEAR(in->fields.fogPara.w, 250.0 * 50.0 * 255.0 / 200.0, 1e-2);
    CHECK_NEAR(in->fields.fogPara.z, ((-255.0 * 300.0) / 200.0 + 255.0) * 0.5, 1e-3);

    /* Shadows, filters, windows. */
    x1_nmlModelSetTexMap(0x10001, 300, 0.5f);
    CHECK_INT(in->fields.texMapSize, 128);
    CHECK_INT(in->fields.render_status & RENDER_TEXMAP_DROP, RENDER_TEXMAP_DROP);
    x1_nmlModelSetTexMap(0x20001, -4, 0.5f);
    CHECK_INT(in->fields.texMapSize, 0);
    CHECK_INT(in->fields.render_status & RENDER_TEXMAP_CIRCLE, RENDER_TEXMAP_CIRCLE);
    x1_nmlModelSetTexMap(0x30000, 64, 0.5f);
    CHECK_INT(in->fields.render_status & RENDER_TEXMAP_DROP_CIRCLE, RENDER_TEXMAP_DROP_CIRCLE);
    x1_nmlModelSetTexMap(2, 64, 0.75f);
    CHECK_INT(in->fields.render_status & RENDER_TEXMAP_TEXTURE, RENDER_TEXMAP_TEXTURE);
    CHECK_INT(in->fields.texMapMode, 2);
    CHECK_NEAR(in->fields.texMapWeight, 0.75, 0);
    x1_nmlModelSetFilter(1, 300.0f, 2.5f);
    CHECK_INT(in->fields.packetFilterFlags, 1);
    CHECK_NEAR(in->fields.filterAlpha, 128.0, 0);
    CHECK_NEAR(in->fields.filterAmplitude, 2.5, 0);
    x1_nmlModelSetFilter(1, -3.0f, 2.5f);
    CHECK_NEAR(in->fields.filterAlpha, 0.0, 0);
    x1_nmlModelSetWindow(2);
    CHECK_INT(in->fields.window, 2);
    x1_nmlModelSetWindow(7);
    CHECK_INT(in->fields.window, 2);
    x1_nmlModelUseSubWindow(3, 1);
    CHECK_INT(x1_g_aSubWindow[3], 1);
    x1_nmlModelUseSubWindow(9, 1);
    x1_nmlModelUseSubWindow(3, 0);
    CHECK_INT(x1_g_aSubWindow[3], 0);
    x1_nmlModelSetShadowHeight(4.5f);
    CHECK_INT(in->fields.shadowHeightEnabled, 1);
    CHECK_NEAR(in->fields.shadowHeight, 4.5, 0);
    for (index = 0; index < 10; index++)
        x1_nmlModelSetMapShadowParts(20 + index);
    CHECK_INT(in->fields.mapShadowParts[0], 20);
    CHECK_INT(in->fields.mapShadowParts[7], 27);
    {
        Vector4 scale = {0.5f, 3.0f, 2.0f, 1.0f};

        x1_nmlModelSetScale(&scale);
        CHECK_NEAR(in->fields.alphaLimit, 3.0, 0);
        scale.y = 0.25f;
        scale.z = 0.5f;
        x1_nmlModelSetScale(&scale);
        CHECK_NEAR(in->fields.alphaLimit, 1.0, 0);
    }
    CHECK_INT(x1_nmlModelSetAxisSymmetry(5.0f) & 1, 1);
    CHECK_INT(in->fields.axisSymmetryFlag, 1);

    /* A texture set is taken when it is game data that starts with XTX. */
    x1_nmlModelSetTexture(stack_set);
    CHECK(in->fields.texture == 0);
    x1_nmlModelSetTexture((const char *)texture_set + 4);
    CHECK(in->fields.texture == 0);
    memcpy(texture_set, "XTY", 4);
    x1_nmlModelSetTexture(texture_set);
    CHECK(in->fields.texture == 0);
    memcpy(texture_set, "XTX", 4);
    x1_nmlModelSetTexture(texture_set);
    CHECK(in->fields.texture == texture_set);

    /* The reset keeps the top byte of the status: the global fog and point light bits. */
    x1_nmlModelSetGlobalPointLight(0, &position, &vector);
    x1_nmlModelSetGlobalFogDist(50.0f, 250.0f, 0.0f, 1.0f);
    CHECK_INT(in->fields.render_status >> 24, 3);
    x1_nmlModelClear();
    CHECK_INT(in->fields.render_status, 0x3000000);
    CHECK_INT(in->fields.alpha, 0x44);
    CHECK_NEAR(in->fields.transparency, 1.0, 0);
    CHECK_INT(in->fields.window, 0);
    CHECK_INT(in->fields.renderLevel, 0);
    CHECK_INT(in->fields.partPixelAlphaCount, 0);
    CHECK(in->fields.texture == 0);
    CHECK_NEAR(in->fields.pointColor[1].x, 0.0, 0);
    CHECK_NEAR(in->fields.place[3][0], 0.0, 0);
    x1_nmlModelSetGlobalPointLightReset();
    CHECK_INT(x1_nmlModelSetGlobalFogReset(), 0);
    CHECK_INT(in->fields.render_status, 0);
    printf("setters: defaults, values, clamps, request bits and the reset agree\n");
}

static void test_back_buffer(void) {
    x1_nmlModelConstruct();
    CHECK_INT(x1_nmlModelBackBufferWord(4), -1);
    CHECK_INT(x1_nmlModelIsBackBufferRequest(), 0);

    /* The timed form: frames, delay of at least 1, page, fade. */
    x1_nmlModelSetBackBuffer(10, 0, 7, 1);
    CHECK_INT(x1_nmlModelBackBufferWord(2), 10);
    CHECK_INT(x1_nmlModelBackBufferWord(3), 1);
    CHECK_INT(x1_nmlModelBackBufferWord(4), 7);
    CHECK_INT(x1_nmlModelBackBufferWord(5), 0);
    CHECK_INT(x1_nmlModelBackBufferWord(8), 1);
    CHECK_INT(x1_nmlModelBackBufferWord(0), 0);
    x1_nmlModelSetBackBuffer(4, 3, -1, 0);
    CHECK_INT(x1_nmlModelBackBufferWord(3), 3);
    CHECK_INT(x1_nmlModelIsBackBufferRequest(), 0);

    /* Three flushes count the delay down. The third captures and starts to show, and the
     * request flag is up from the first frame that shows the capture. */
    x1_nmlModelFlush();
    CHECK_INT(x1_nmlModelBackBufferWord(3), 2);
    CHECK_INT(x1_nmlModelIsBackBufferRequest(), 0);
    x1_nmlModelFlush();
    x1_nmlModelFlush();
    CHECK_INT(x1_nmlModelBackBufferWord(3), 0);
    CHECK_INT(x1_nmlModelBackBufferWord(1), 3);
    CHECK_INT(x1_nmlModelIsBackBufferRequest(), 1);
    x1_nmlModelSendPacketChangeSignal();
    CHECK_INT(x1_nmlModelIsBackBufferRequest(), 0);
    /* Without fade the scene is not drawn while the capture shows. */
    x1_nmlModelFlush();
    CHECK_INT(x1_nmlModelGetRenderCancel(), 1);
    CHECK_INT(x1_nmlModelIsBackBufferRequest(), 1);
    x1_nmlModelFlush();
    x1_nmlModelFlush();
    CHECK_INT(x1_nmlModelBackBufferWord(1), 0);
    x1_nmlModelSendPacketChangeSignal();
    x1_nmlModelFlush();
    CHECK_INT(x1_nmlModelIsBackBufferRequest(), 0);

    /* The held form, ended by the battle signal. */
    x1_nmlModelSetBackBufferToBattle(9);
    CHECK_INT(x1_nmlModelBackBufferWord(0), 1);
    CHECK_INT(x1_nmlModelBackBufferWord(4), 9);
    CHECK_INT(x1_nmlModelBackBufferWord(5), 1);
    CHECK_INT(x1_nmlModelBackBufferWord(6), 0x28);
    x1_nmlModelFlush();
    CHECK_INT(x1_nmlModelBackBufferWord(0), 0);
    CHECK_INT(x1_nmlModelBackBufferWord(6), 0x27);
    CHECK_INT(x1_nmlModelIsBackBufferRequest(), 1);
    x1_nmlModelSendSignalStartBattle();
    x1_nmlModelFlush();
    CHECK_INT(x1_nmlModelBackBufferWord(5), 0);
    CHECK_INT(x1_nmlModelBackBufferWord(4), -1);
    x1_nmlModelSetBackBufferToEventSkip(3);
    CHECK_INT(x1_nmlModelBackBufferWord(4), 3);
    CHECK_INT(x1_nmlModelBackBufferWord(5), 1);
    x1_nmlModelSetBackBufferClear();
    CHECK_INT(x1_nmlModelBackBufferWord(5), 0);
    CHECK_INT(x1_nmlModelBackBufferWord(0), 0);

    /* The end of a movie. */
    x1_sRender.draw_buffer_base = 0x8c;
    x1_nmlModelSetMpeg2CrossFadeTime(12);
    CHECK_INT(x1_nmlModelBackBufferWord(9), 12);
    x1_nmlModelSendSignalMovieFinish(4);
    CHECK_INT(x1_nmlModelBackBufferWord(2), 12);
    CHECK_INT(x1_nmlModelBackBufferWord(4), 0x8c);
    CHECK_INT(x1_nmlModelBackBufferWord(8), 1);
    x1_nmlModelSendSignalMovieFinish(2);
    CHECK_INT(x1_nmlModelBackBufferWord(2), 0x26);
    CHECK_INT(x1_nmlModelBackBufferWord(8), 0);
    x1_nmlModelSendSignalMovieFinish(1);
    CHECK_INT(x1_nmlModelBackBufferWord(5), 1);
    x1_nmlModelSendSignalMovieStart();
    CHECK_INT(x1_nmlModelBackBufferWord(5), 0);
    CHECK_INT(x1_nmlModelBackBufferWord(9), 12);
    x1_nmlModelInit();
    CHECK_INT(x1_nmlModelBackBufferWord(9), 30);
    x1_nmlModelSendPacketChangeSignal();

    /* Fades: a running control reports a level, a cancel ends it at its next step. */
    x1_nmlModelConstruct();
    CHECK_INT(x1_nmlModelGetFadeLevel(), 0);
    x1_nmlModelSetActiveFadeIn(20, 0x00ff8040, 0);
    CHECK_INT(x1_nmlModelGetFadeLevel(), 1);
    CHECK(x1_sRender.fade_callback != 0);
    x1_nmlModelSetActiveFadeInCancel(2);
    x1_sRender.fade_callback(0);
    CHECK_INT(x1_nmlModelGetFadeLevel(), 0);
    x1_nmlModelSendPacketChangeSignal();
    printf("back buffer: timed, held and movie requests and the request flag agree\n");
}

/* Enters a model and returns the index it got, or -1 when it was refused. */
static int enter(void *model) {
    int before = x1_nmlModelEntryCount();

    x1_nmlModelEntry(model);
    return x1_nmlModelEntryCount() > before ? before : -1;
}

static void test_character(void *body, void *face, void *texture_set) {
    FileModel m = file_model(body);
    FileModel f = file_model(face);
    static Lists lists;
    static Lists face_lists;
    Routing routing;
    NmlEntryGroupInfo group;
    const LayoutStore *layout;
    Vector4 light_position = {0.0f, 2.0f, 0.0f, 1.0f};
    Vector4 light_color = {1.0f, 1.0f, 1.0f, 1.0f};
    int index;
    int model_index;
    int skinned = 0;
    int part_a;
    int part_b;

    for (index = 0; index < m.block_count; index++)
        skinned += (int)(block_flags(&m, index) & 1);
    printf("%s: %d parts, %d blocks (%d skinned), %d skin joints\n", BODY_PATH, m.part_count, m.block_count, skinned,
           m.joint_count);

    /* In view with the defaults: every block by its material. */
    x1_nmlModelConstruct();
    camera_place(0.0f, 1.0f, 6.0f, 0.0f);
    memset(&routing, 0, sizeof(routing));
    expected_lists(&m, &routing, &lists);
    x1_nml_twin_set(body, &lists);
    x1_nml_twin_set(texture_set, &face_lists);
    x1_nmlModelSetTexture(texture_set);
    model_index = enter(body);
    CHECK_INT(model_index, 0);
    layout = x1_nmlModelEntryLayout(0);
    CHECK(layout != 0 && layout->fields.model == body);
    CHECK(layout->fields.modelTwin == (void *)&lists);
    CHECK(layout->fields.textureTwin == (void *)&face_lists);
    CHECK(layout->fields.texture == texture_set);
    CHECK_INT(layout->fields.render_status & RENDER_CULLED, 0);
    CHECK_INT(layout->fields.viewportFlags[0], 0);
    CHECK(layout->fields.weightedMatrices != 0 &&
          (const unsigned char *)layout->fields.weightedMatrices != m.bytes + m.matrices);
    CHECK(memcmp(layout->fields.weightedMatrices, m.bytes + m.matrices,
                 (size_t)(m.part_count + m.joint_count) * 2 * 64) == 0);
    CHECK_INT(x1_nmlModelGroupCount(0), lists.opaque_count > 0);
    CHECK_INT(x1_nmlModelGroupCount(1), lists.alpha_count > 0);
    if (x1_nmlModelGroupInfo(0, 0, &group) == 0) {
        CHECK_INT(group.firstSlot, 1);
        CHECK_INT(group.gameBlockCount, lists.opaque_count);
        CHECK_INT(group.flags, 0);
        CHECK(group.layout == layout);
        check_group_slots(&m, body, 0, group.firstSlot, lists.opaque, lists.opaque_count, 0, 0);
    }
    if (x1_nmlModelGroupInfo(1, 0, &group) == 0) {
        CHECK_INT(group.firstSlot, POOL_LAST);
        CHECK_INT(group.gameBlockCount, lists.alpha_count);
        check_group_slots(&m, body, 1, group.firstSlot, lists.alpha, lists.alpha_count, 0, 0);
    }
    printf("  in view: %d blocks in the non-alpha group, %d in the alpha group, %d in both\n", lists.opaque_count,
           lists.alpha_count, lists.both);
    /* The store is back at its defaults. */
    CHECK(x1_nmlModelInputLayout()->fields.texture == 0);

    /* Global fog: the entry takes the global parameters and computes the fog value of the
     * model's centre for its window: z + w / (depth of the centre in clip space), kept
     * between x and y. With near 2, far 10 and the full range: x = 0, y = 255,
     * w = far * near * 255 / (far - near) and z = (255 - 255 * (far + near) / (far - near)) / 2. */
    x1_nmlModelFlushClear();
    {
        Vector4 fog_color = {32.0f, 64.0f, 96.0f, 0.0f};
        double centre[4];
        double clip[4];
        double fog;

        x1_nmlModelSetGlobalFogCol(&fog_color);
        x1_nmlModelSetGlobalFogDist(2.0f, 10.0f, 0.0f, 1.0f);
        CHECK_INT(enter(body), 0);
        layout = x1_nmlModelEntryLayout(0);
        skinned_centre(&m, centre);
        transform(clip, centre, &camera->viewMatrix[0][0]);
        fog = (255.0 - 255.0 * 12.0 / 8.0) * 0.5 + (10.0 * 2.0 * 255.0 / 8.0) / clip[3];
        fog = fog < 0.0 ? 0.0 : fog > 255.0 ? 255.0 : fog;
        CHECK(fog > 8.0 && fog < 247.0);
        if (layout) {
            CHECK_NEAR(layout->fields.fogPara.w, 10.0 * 2.0 * 255.0 / 8.0, 1e-3);
            CHECK_NEAR(layout->fields.fogColor.color[1], 64.0, 0);
            CHECK_NEAR(layout->fields.fogIntensity[0] * 255.0, floor(fog), 1.01);
            CHECK_NEAR(layout->fields.fogColor.intensity, floor(fog) * 16.0, 16.5);
            printf("  global fog: fog value %.2f at the centre, the entry has %.2f\n", fog,
                   layout->fields.fogIntensity[0] * 255.0);
        }
        CHECK_INT(x1_nmlModelSetGlobalFogReset() & 0x1000000, 0);
    }

    /* Entered as transparent with depth writes: every block in the alpha group only. */
    x1_nmlModelFlushClear();
    x1_nmlModelSetToumei(1);
    x1_nmlModelSetZwrite(1);
    x1_nmlModelSetStencil(1);
    routing.status = RENDER_TOUMEI | RENDER_ZWRITE | RENDER_STENCIL;
    expected_lists(&m, &routing, &lists);
    CHECK_INT(enter(body), 0);
    CHECK_INT(lists.opaque_count, 0);
    CHECK_INT(lists.alpha_count, m.block_count);
    CHECK_INT(x1_nmlModelGroupCount(0), 0);
    CHECK_INT(x1_nmlModelGroupCount(1), 1);
    if (x1_nmlModelGroupInfo(1, 0, &group) == 0) {
        CHECK_INT(group.gameBlockCount, lists.alpha_count);
        CHECK_INT(group.flags, expected_group_flags(routing.status));
        check_group_slots(&m, body, 1, group.firstSlot, lists.alpha, lists.alpha_count, 0, routing.status);
    }
    printf("  entered as transparent: %d blocks in the alpha group, group flags 0x%x\n", lists.alpha_count,
           (unsigned)group.flags);

    /* Render level 0x800 keeps the transparent materials out of the alpha group. */
    x1_nmlModelFlushClear();
    memset(&routing, 0, sizeof(routing));
    routing.render_level = 0x800;
    x1_nmlModelSetRenderLevel(0x800);
    expected_lists(&m, &routing, &lists);
    CHECK_INT(enter(body), 0);
    CHECK_INT(x1_nmlModelGroupCount(1), 0);
    if (x1_nmlModelGroupInfo(0, 0, &group) == 0)
        CHECK_INT(group.gameBlockCount, lists.opaque_count);

    /* Point lights choose the point light families. A hidden part leaves its blocks out, a
     * part with a transparency moves its blocks to the alpha group and marks its matrix,
     * and a shape weight lands in row 2 of its part's matrix. */
    x1_nmlModelFlushClear();
    part_a = block_part(&m, 0);
    part_b = part_a;
    for (index = 0; index < m.block_count; index++)
        if (block_part(&m, index) != part_a) {
            part_b = block_part(&m, index);
            break;
        }
    memset(&routing, 0, sizeof(routing));
    routing.status = RENDER_POINT_LIGHT;
    routing.hidden_parts[0] = part_a;
    routing.hidden_part_count = 1;
    routing.clear_parts[0] = part_b;
    routing.clear_part_count = part_b != part_a;
    x1_nmlModelSetPointLight(0, &light_position, &light_color);
    x1_nmlModelSetPartsVisible(body, part_a, 0);
    if (part_b != part_a)
        x1_nmlModelSetToumeiParts(part_b, 0.5f);
    x1_nmlModelSetShapeId(part_a, 0.75f);
    expected_lists(&m, &routing, &lists);
    CHECK_INT(enter(body), 0);
    layout = x1_nmlModelEntryLayout(0);
    if (x1_nmlModelGroupInfo(0, 0, &group) == 0) {
        CHECK_INT(group.gameBlockCount, lists.opaque_count);
        check_group_slots(&m, body, 0, group.firstSlot, lists.opaque, lists.opaque_count, 0, routing.status);
    }
    if (x1_nmlModelGroupInfo(1, 0, &group) == 0) {
        CHECK_INT(group.gameBlockCount, lists.alpha_count);
        check_group_slots(&m, body, 1, group.firstSlot, lists.alpha, lists.alpha_count, 0, routing.status);
    }
    if (layout) {
        float half = 0.5f;
        uint32_t expected_bits;
        uint32_t bits;

        memcpy(&expected_bits, &half, 4);
        expected_bits |= 1;
        memcpy(&bits, &layout->fields.weightedMatrices[part_b].matrix[1][3], 4);
        if (part_b != part_a)
            CHECK_INT(bits, expected_bits);
        CHECK_NEAR(layout->fields.weightedMatrices[part_a].matrix[2][3], 0.75, 0);
        /* The model's own matrices are untouched. */
        CHECK_NEAR(read_f32(m.bytes, m.matrices + (size_t)part_a * 64 + 44), 0.0, 0);
    }
    /* The hidden flag of the file is not involved for a model without named parts. */
    CHECK_INT(block_flags(&m, 0) & 0x8, 0);
    printf("  point light, part %d hidden, part %d transparent: %d non-alpha, %d alpha, families %d and %d\n", part_a,
           part_b, lists.opaque_count, lists.alpha_count, expected_family(&m, lists.opaque[0], routing.status),
           expected_family(&m, lists.alpha_count ? lists.alpha[0] : lists.opaque[0], routing.status));

    /* Off screen: the model is marked as culled in its window and its groups carry the
     * flag, which makes the flush pass them over. */
    camera_place(0.0f, 1.0f, 6.0f, 3.14159265f);
    memset(&routing, 0, sizeof(routing));
    routing.status = RENDER_CULLED;
    expected_lists(&m, &routing, &lists);
    CHECK_INT(enter(body), 0);
    layout = x1_nmlModelEntryLayout(0);
    CHECK(layout && (layout->fields.render_status & RENDER_CULLED));
    CHECK(layout && layout->fields.viewportFlags[0] == 1);
    if (x1_nmlModelGroupInfo(0, 0, &group) == 0)
        CHECK_INT(group.flags & 0x40, 0x40);
    if (x1_nmlModelGroupInfo(1, 0, &group) == 0)
        CHECK_INT(group.flags & 0x40, 0x40);
    /* With the view test off it is entered as in view. */
    x1_nmlModelFlushClear();
    x1_nmlModelSetClip(1);
    CHECK_INT(enter(body), 0);
    layout = x1_nmlModelEntryLayout(0);
    CHECK(layout && !(layout->fields.render_status & RENDER_CULLED));
    printf("  off screen: culled flag on the model and on its groups, not with the view test off\n");

    /* The face behind its body: no new groups, and the face's alpha blocks first. */
    camera_place(0.0f, 1.0f, 6.0f, 0.0f);
    memset(&routing, 0, sizeof(routing));
    expected_lists(&m, &routing, &lists);
    routing.status = RENDER_FACE;
    expected_lists(&f, &routing, &face_lists);
    CHECK_INT(enter(body), 0);
    x1_nmlModelSetParent(body);
    CHECK_INT(enter(face), 1);
    layout = x1_nmlModelEntryLayout(1);
    CHECK(layout && (layout->fields.render_status & RENDER_FACE));
    CHECK_INT(x1_nmlModelGroupCount(0), 1);
    CHECK_INT(x1_nmlModelGroupCount(1), lists.alpha_count + face_lists.alpha_count > 0);
    if (x1_nmlModelGroupInfo(0, 0, &group) == 0) {
        CHECK_INT(group.gameBlockCount, lists.opaque_count + face_lists.opaque_count);
        int next = check_group_slots(&m, body, 0, group.firstSlot, lists.opaque, lists.opaque_count, 0, 0);
        check_group_slots(&f, face, 0, next, face_lists.opaque, face_lists.opaque_count, 1, 0);
    }
    if (x1_nmlModelGroupInfo(1, 0, &group) == 0) {
        CHECK_INT(group.firstSlot, POOL_LAST);
        CHECK_INT(group.gameBlockCount, lists.alpha_count + face_lists.alpha_count);
        if (lists.alpha_count > 0 && face_lists.alpha_count > 0) {
            int next = check_group_slots(&f, face, 1, group.firstSlot, face_lists.alpha, face_lists.alpha_count, 1, 0);
            check_group_slots(&m, body, 1, next, lists.alpha, lists.alpha_count, 0, 0);
        }
    }
    printf("  %s behind its body: %d blocks, non-alpha group of %d + %d, alpha group of %d (face) + %d\n", FACE_PATH,
           f.block_count, lists.opaque_count, face_lists.opaque_count, face_lists.alpha_count, lists.alpha_count);
    x1_nml_twin_remove(body);
    x1_nml_twin_remove(texture_set);
    CHECK(x1_nml_twin_get(body) == 0);
    x1_nmlModelFlushClear();
}

static void test_map(void *map, void *body) {
    FileModel m = file_model(map);
    FileModel c = file_model(body);
    static Lists lists;
    static Lists body_lists;
    static unsigned char clip[4096];
    Routing routing;
    NmlEntryGroupInfo group;
    const LayoutStore *layout;
    int index;
    int inside = 0;
    int outside = 0;
    int undecided = 0;
    int wrong = 0;
    int view;
    int inside_total = 0;
    int outside_total = 0;
    int routed;
    int last_part = -1;
    int transparent = 0;
    int normal_indices = 0;

    for (index = 0; index < m.block_count; index++) {
        uint32_t material = block_material(&m, index);

        transparent += (material & 6) != 0;
        normal_indices += (material & 0x10000) != 0;
        if ((material & 6) && last_part < 0)
            last_part = block_part(&m, index);
    }
    printf("%s: %d parts, %d blocks, %d with a transparent material, %d with normal indices\n", MAP_PATH, m.part_count,
           m.block_count, transparent, normal_indices);
    CHECK(block_material(&m, 0) & 0x10);

    /* The name in the file finds the map's entry in the table of culling volumes. */
    CHECK(x1_check_culling_map((const char *)map + 0x11) >= 0);
    x1_xglCullingMapInit();

    /* With the view test off: every block by its material, and the map reads its
     * matrices in the model itself. */
    x1_nmlModelConstruct();
    camera_place(0.0f, 1.0f, 6.0f, 0.0f);
    x1_nmlModelSetMapLastInit();
    x1_nmlModelSetMapEntry();
    x1_nmlModelSetClip(1);
    memset(&routing, 0, sizeof(routing));
    routing.status = RENDER_MAP_ENTRY;
    expected_lists(&m, &routing, &lists);
    CHECK_INT(enter(map), 0);
    layout = x1_nmlModelEntryLayout(0);
    CHECK(layout && (const unsigned char *)layout->fields.weightedMatrices == m.bytes + m.matrices);
    CHECK_INT(x1_nmlModelGroupCount(0), 1);
    CHECK_INT(x1_nmlModelGroupCount(1), lists.alpha_count > 0);
    if (x1_nmlModelGroupInfo(0, 0, &group) == 0) {
        CHECK_INT(group.firstSlot, 1);
        CHECK_INT(group.gameBlockCount, lists.opaque_count);
        CHECK_INT(group.flags, expected_group_flags(routing.status));
        check_group_slots(&m, map, 0, group.firstSlot, lists.opaque, lists.opaque_count, 0, routing.status);
    }
    if (x1_nmlModelGroupInfo(1, 0, &group) == 0) {
        CHECK_INT(group.gameBlockCount, lists.alpha_count);
        CHECK_INT(group.flags, expected_group_flags(routing.status));
        check_group_slots(&m, map, 1, group.firstSlot, lists.alpha, lists.alpha_count, 0, routing.status);
    }
    printf("  view test off: %d blocks in the non-alpha group, %d in the alpha group, %d in both\n", lists.opaque_count,
           lists.alpha_count, lists.both);

    /* With global point lights a map block without normal indices stays on PLAIN. */
    x1_nmlModelFlushClear();
    {
        Vector4 light_position = {0.0f, 2.0f, 0.0f, 1.0f};
        Vector4 light_color = {1.0f, 1.0f, 1.0f, 1.0f};
        int plain = 0;
        int add = 0;

        x1_nmlModelSetGlobalPointLight(0, &light_position, &light_color);
        x1_nmlModelSetMapEntry();
        x1_nmlModelSetClip(1);
        routing.status = RENDER_MAP_ENTRY | RENDER_GLOBAL_POINT_LIGHT;
        CHECK_INT(enter(map), 0);
        layout = x1_nmlModelEntryLayout(0);
        CHECK(layout && memcmp(&layout->fields.pointPosition[0], &light_position, 16) == 0);
        CHECK(layout && layout->fields.pointColor[0].x == 128.0f);
        if (x1_nmlModelGroupInfo(0, 0, &group) == 0)
            check_group_slots(&m, map, 0, group.firstSlot, lists.opaque, lists.opaque_count, 0, routing.status);
        for (index = 0; index < lists.opaque_count; index++) {
            plain += expected_family(&m, lists.opaque[index], routing.status) == 2;
            add += expected_family(&m, lists.opaque[index], routing.status) == 5;
        }
        printf("  global point light: %d non-alpha blocks on PLAIN, %d on ADD\n", plain, add);
        x1_nmlModelSetGlobalPointLightReset();
    }

    /* With the view test: the blocks this test finds inside by a wide margin are there, the
     * ones outside by a wide margin are not, and the lists hold exactly the blocks whose
     * clip byte the entry left clear. Once from inside the map and once from farther back. */
    for (view = 0; view < 2; view++) {
        camera_place(0.0f, 1.0f, view == 0 ? 6.0f : 45.0f, 0.0f);
        inside = outside = undecided = wrong = 0;
        x1_nmlModelSetMapEntry();
        CHECK_INT(enter(map), 0);
        layout = x1_nmlModelEntryLayout(0);
        routed = 0;
        for (index = 0; index < m.block_count; index++) {
            double centre[4];
            double radius;
            int verdict;
            int left_out = layout ? (layout->fields.clipMasks[index] & 0x80) != 0 : 1;

            block_sphere(&m, index, centre, &radius);
            verdict = sphere_in_view(centre, radius);
            inside += verdict > 0;
            outside += verdict < 0;
            undecided += verdict == 0;
            if ((verdict > 0 && left_out) || (verdict < 0 && !left_out))
                wrong++;
            clip[index] = (unsigned char)left_out;
            routed += !left_out;
        }
        CHECK_INT(wrong, 0);
        memset(&routing, 0, sizeof(routing));
        routing.status = RENDER_MAP_ENTRY;
        routing.clip = clip;
        expected_lists(&m, &routing, &lists);
        if (x1_nmlModelGroupInfo(0, 0, &group) == 0) {
            CHECK_INT(group.gameBlockCount, lists.opaque_count);
            check_group_slots(&m, map, 0, group.firstSlot, lists.opaque, lists.opaque_count, 0, routing.status);
        }
        if (lists.alpha_count > 0 && x1_nmlModelGroupInfo(1, 0, &group) == 0) {
            CHECK_INT(group.gameBlockCount, lists.alpha_count);
            check_group_slots(&m, map, 1, group.firstSlot, lists.alpha, lists.alpha_count, 0, routing.status);
        }
        printf("  view test from z = %d: %d blocks inside by a wide margin, %d outside, %d near the edge, %d of %d "
               "kept, 0 "
               "contradictions: %s\n",
               view == 0 ? 6 : 45, inside, outside, undecided, routed, m.block_count, wrong == 0 ? "yes" : "no");
        inside_total += inside;
        outside_total += outside;
    }
    CHECK(inside_total > 0);
    CHECK(outside_total > 0);

    /* Off screen (far above the camera, which looks along the ground): nothing is listed
     * and no group is opened. */
    camera_place(0.0f, 100000.0f, 0.0f, 0.0f);
    x1_nmlModelSetMapEntry();
    CHECK_INT(enter(map), 0);
    layout = x1_nmlModelEntryLayout(0);
    routed = 0;
    for (index = 0; index < m.block_count; index++)
        routed += layout && !(layout->fields.clipMasks[index] & 0x80);
    CHECK_INT(routed, 0);
    CHECK_INT(x1_nmlModelGroupCount(0), 0);
    CHECK_INT(x1_nmlModelGroupCount(1), 0);
    /* The blocks are still handed down: in groups apart, each with its reason, for other views. */
    memset(&routing, 0, sizeof(routing));
    routing.status = RENDER_MAP_ENTRY;
    expected_lists(&m, &routing, &lists);
    {
        int out_blocks = 0;
        int alpha;

        for (alpha = 0; alpha < 2; alpha++) {
            int g;

            CHECK_INT(x1_nmlModelOutGroupCount(alpha), (alpha ? lists.alpha_count : lists.opaque_count) > 0);
            for (g = 0; g < x1_nmlModelOutGroupCount(alpha); g++) {
                NmlEntryGroupInfo info;
                int i;

                CHECK_INT(x1_nmlModelOutGroupInfo(alpha, g, &info), 0);
                CHECK_INT(info.gameBlockCount, 0);
                CHECK_INT(info.blockCount, alpha ? lists.alpha_count : lists.opaque_count);
                for (i = 0; i < info.blockCount; i++) {
                    NmlEntrySlotInfo slot;

                    if (x1_nmlModelSlotInfo(alpha ? info.firstSlot - i : info.firstSlot + i, &slot) != 0) {
                        CHECK(!"the slot is in use");
                        break;
                    }
                    CHECK_INT(slot.cull, ZR_CULL_TESTED | ZR_CULL_BOUNDS);
                    CHECK_INT(slot.blockIndex, alpha ? lists.alpha[i] : lists.opaque[i]);
                    out_blocks++;
                }
            }
        }
        printf("  off screen: %d blocks kept, %d groups, %d blocks handed down apart\n", routed,
               x1_nmlModelGroupCount(0) + x1_nmlModelGroupCount(1), out_blocks);
    }

    /* The sort. The map and four transparent characters at different distances, two of
     * them at the same place, one moved by a sort offset. Then the last entry blocks. */
    camera_place(0.0f, 1.0f, 6.0f, 0.0f);
    x1_nmlModelSetMapLastInit();
    if (last_part >= 0)
        x1_nmlModelSetMapLastEntry(map, last_part);
    memset(&routing, 0, sizeof(routing));
    routing.status = RENDER_MAP_ENTRY;
    routing.last_parts[0] = last_part;
    routing.last_part_count = last_part >= 0;
    expected_lists(&m, &routing, &lists);
    x1_nmlModelSetMapEntry();
    x1_nmlModelSetClip(1);
    CHECK_INT(enter(map), 0);
    CHECK_INT(x1_nmlModelLastEntryCount(), lists.last_count);
    {
        static const float places[4][3] = {
            {0.0f, 0.0f, -3.0f}, {2.0f, 0.0f, 0.0f}, {2.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 2.0f}};
        static const float offsets[4] = {0.0f, 0.0f, 0.0f, 500.0f};
        double keys[8];
        int order[8];
        int entries = 0;
        int groups;
        int map_groups = lists.alpha_count > 0;
        double centre_local[4];
        int k;

        skinned_centre(&c, centre_local);

        if (map_groups) {
            double dx = 10000.0 - camera->position.vector.x;
            double dy = 10000.0 - camera->position.vector.y;
            double dz = 10000.0 - camera->position.vector.z;

            keys[entries] = dx * dx + dy * dy + dz * dz;
            order[entries++] = 0;
        }
        memset(&routing, 0, sizeof(routing));
        routing.status = RENDER_TOUMEI;
        expected_lists(&c, &routing, &body_lists);
        for (index = 0; index < 4; index++) {
            Matrix4 place;
            double dx;
            double dy;
            double dz;

            identity(place);
            place[3][0] = places[index][0];
            place[3][1] = places[index][1];
            place[3][2] = places[index][2];
            x1_nmlModelSetPlace(&place);
            x1_nmlModelSetToumei(1);
            x1_nmlModelSetClip(1);
            x1_nmlModelSetSortOffset(offsets[index]);
            CHECK_INT(enter(body), index + 1);
            dx = centre_local[0] + places[index][0] - camera->position.vector.x;
            dy = centre_local[1] + places[index][1] - camera->position.vector.y;
            dz = centre_local[2] + places[index][2] - camera->position.vector.z;
            keys[entries] = dx * dx + dy * dy + dz * dz + offsets[index];
            order[entries++] = index + 1;
        }
        groups = x1_nmlModelGroupCount(1);
        CHECK_INT(groups, entries);
        for (index = 0; index < groups && index < entries; index++) {
            if (x1_nmlModelGroupInfo(1, index, &group) != 0)
                break;
            CHECK_INT(group.layout->fields.modelIndex, order[index]);
            CHECK_NEAR(group.sortDistance, keys[index], 1e-3 * (1.0 + fabs(keys[index])));
        }
        printf("  frame memory of these %d entries: %zu bytes\n", x1_nmlModelEntryCount(), x1_nml_frame_used());
        printf("  sort keys in entry order:");
        for (index = 0; index < entries; index++)
            printf(" %d:%.3f", order[index], keys[index]);
        printf("\n");
        /* This test's own sort: far to near, equal keys in entry order. The keys of the
         * two characters at the same distance are taken from the library, so that the two
         * compare equal exactly as they do there. */
        if (groups == entries) {
            float library_keys[8];

            for (index = 0; index < entries; index++) {
                x1_nmlModelGroupInfo(1, index, &group);
                library_keys[index] = group.sortDistance;
            }
            CHECK(library_keys[entries - 3] == library_keys[entries - 2]);
            for (index = 1; index < entries; index++) {
                int moving = order[index];
                float key = library_keys[index];

                for (k = index; k > 0 && library_keys[k - 1] < key; k--) {
                    order[k] = order[k - 1];
                    library_keys[k] = library_keys[k - 1];
                }
                order[k] = moving;
                library_keys[k] = key;
            }
            x1_nmlModelGroupSort();
            CHECK_INT(x1_nmlModelGroupCount(1), entries);
            printf("  sorted far to near:");
            for (index = 0; index < entries; index++) {
                x1_nmlModelGroupInfo(1, index, &group);
                CHECK_INT(group.layout->fields.modelIndex, order[index]);
                CHECK(group.sortDistance == library_keys[index]);
                if (index > 0)
                    CHECK(library_keys[index - 1] >= library_keys[index]);
                printf(" %d:%.3f", group.layout->fields.modelIndex, group.sortDistance);
                /* A sorted group still names its own slots. */
                if (order[index] == 0)
                    check_group_slots(&m, map, 1, group.firstSlot, lists.alpha, lists.alpha_count, 0, RENDER_MAP_ENTRY);
                else
                    check_group_slots(&c, body, 1, group.firstSlot, body_lists.alpha, body_lists.alpha_count,
                                      order[index], RENDER_TOUMEI);
            }
            printf("\n");
        }
        /* The last entry blocks: one group each behind the sorted ones, with the key 0. */
        x1_nmlModelGroupLastEntry();
        CHECK_INT(x1_nmlModelGroupCount(1), entries + lists.last_count);
        for (index = 0; index < lists.last_count; index++) {
            if (x1_nmlModelGroupInfo(1, entries + index, &group) != 0)
                break;
            CHECK_INT(group.gameBlockCount, 1);
            CHECK(group.sortDistance == 0.0f);
            CHECK_INT(group.flags, expected_group_flags(RENDER_MAP_ENTRY));
            check_group_slots(&m, map, 1, group.firstSlot, &lists.last[index], 1, 0, RENDER_MAP_ENTRY);
        }
        printf("  last entry part %d: %d blocks, one group each behind the %d sorted groups\n", last_part,
               lists.last_count, entries);
    }

    /* The flush empties every list. */
    x1_nmlModelSendPacketChangeSignal();
    x1_nmlModelFlush();
    CHECK_INT(x1_nmlModelEntryCount(), 0);
    CHECK_INT(x1_nmlModelGroupCount(0), 0);
    CHECK_INT(x1_nmlModelGroupCount(1), 0);
    CHECK_INT(x1_nmlModelLastEntryCount(), 0);
    x1_nmlModelSetMapLastInit();

    /* A map given to the culling table: the entry asks the table for the last entry
     * parts with the map's own address. */
    x1_xglCullingMapSet(map);
    x1_nmlModelSendPacketChangeSignal();
    x1_nmlModelSetMapEntry();
    x1_nmlModelSetClip(1);
    CHECK_INT(enter(map), 0);
    printf("  culling table entry %d for \"%s\": %d last entry blocks\n",
           x1_check_culling_map((const char *)map + 0x11), (const char *)map + 0x11, x1_nmlModelLastEntryCount());
    x1_xglCullingMapInit();
    x1_nmlModelSetMapLastInit();
    x1_nmlModelFlushClear();
}

static void test_refused(void *body, int body_size) {
    char *copy = zmem_alloc(scope, (size_t)body_size + 64, 16, "copy");

    x1_nmlModelConstruct();
    camera_place(0.0f, 1.0f, 6.0f, 0.0f);
    /* Not game data, not aligned, not a model. */
    {
        static unsigned char outside[0x400] __attribute__((aligned(16))) = "lex";

        CHECK_INT(x1_nmlModelLexDataCheck((NmlModel *)outside), 1);
    }
    memcpy(copy + 8, body, (size_t)body_size);
    CHECK_INT(x1_nmlModelLexDataCheck((NmlModel *)(copy + 8)), 1);
    memcpy(copy, body, (size_t)body_size);
    CHECK_INT(x1_nmlModelLexDataCheck((NmlModel *)copy), 0);
    copy[0] = 'L';
    CHECK_INT(x1_nmlModelLexDataCheck((NmlModel *)copy), 1);
    CHECK_INT(enter(copy), -1);
    CHECK_INT(x1_nmlModelGroupCount(0) + x1_nmlModelGroupCount(1), 0);
    copy[0] = 'l';
    CHECK_INT(enter(copy), 0);
    x1_nmlModelFlushClear();
    printf("refused: a model outside game memory, unaligned or without the magic is not entered\n");
}

/* Bytes of a model that differ from the copy taken after reading, outside the two values
 * the library keeps in each block. */
static int changed_bytes(const void *model, const unsigned char *copy, int size) {
    FileModel m = file_model(copy);
    const unsigned char *bytes = model;
    int changed = 0;
    int block;
    int index;

    for (index = 0; index < size; index++) {
        int kept_value = 0;

        if (bytes[index] == copy[index])
            continue;
        for (block = 0; block < m.block_count && !kept_value; block++) {
            size_t start = block_offset(&m, block) + 0x100;

            kept_value = (size_t)index >= start && (size_t)index < start + 0x18;
        }
        changed += !kept_value;
    }
    return changed;
}

int main(void) {
    FILE *probe;
    void *map;
    void *body;
    void *face;
    void *texture_set;
    int map_size = 0;
    int body_size = 0;
    int face_size = 0;
    unsigned char *map_copy;
    unsigned char *body_copy;
    unsigned char *face_copy;

    zrt_float_mode_enter();
    probe = fopen(PACK_PATH, "rb");
    if (!probe) {
        printf("skipped: %s does not exist\n", PACK_PATH);
        return 77;
    }
    fclose(probe);
    if (zmem_reserve(ZMEM_DEFAULT_RANGE) != 0) {
        printf("cannot reserve the game range\n");
        return 1;
    }
    scope = zmem_scope_open(ZMEM_SESSION, "test");
    files = zfs_create(2);
    if (!scope || !files || zfs_mount_pack(files, PACK_PATH, 0, 0) != 0) {
        printf("cannot mount %s\n", PACK_PATH);
        return 1;
    }
    x1_files_set_system(files);

    map = load_file(MAP_PATH, &map_size);
    body = load_file(BODY_PATH, &body_size);
    face = load_file(FACE_PATH, &face_size);
    texture_set = zmem_alloc(scope, 256, 16, "texture set");
    if (!map || !body || !face || !texture_set)
        return 1;
    map_copy = malloc((size_t)map_size);
    body_copy = malloc((size_t)body_size);
    face_copy = malloc((size_t)face_size);
    memcpy(map_copy, map, (size_t)map_size);
    memcpy(body_copy, body, (size_t)body_size);
    memcpy(face_copy, face, (size_t)face_size);

    /* The 512 wide picture, the studios and their cameras. */
    x1_xglRenderSetReso(1);
    camera = x1_xglStudioSelectGetActiveCamera(0);
    if (!camera) {
        printf("no active camera\n");
        return 1;
    }

    test_setters(texture_set);
    test_back_buffer();
    test_refused(body, body_size);
    test_character(body, face, texture_set);
    test_map(map, body);
    /* The library keeps two values in a loaded model: a block's UV scroll and its multiply
     * color (0x18 bytes at +0x100 of a block). Every other byte of the three files is as it
     * was read: in particular no offset became an address. */
    CHECK_INT(changed_bytes(map, map_copy, map_size), 0);
    CHECK_INT(changed_bytes(body, body_copy, body_size), 0);
    CHECK_INT(changed_bytes(face, face_copy, face_size), 0);
    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
