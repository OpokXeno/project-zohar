/* The animation data side and the skeleton code against the converted pack: a motion pack
 * read through the accessors of main/anm.c, curves read through main/fcv2.c, and a skeleton
 * evaluated by main/jnt.c.
 *
 * The expected values come from the layouts in documentation/formats/skeletons-and-motion.md:
 *   - a motion pack is a 16-byte header, one 32-bit offset per entry and, in format 3, one
 *     slot word per entry. The offsets count from the start of the pack
 *   - a curve set is a 16-byte header, an attribute stream that starts with its byte size,
 *     and one record of type 4 per channel followed by one key header per set mask bit
 *   - a key time is a 16-bit fraction of frame_count frames of 1/30 second
 *   - a skeleton file is a 16-byte header, an attribute block that starts with its byte
 *     size, and one 64-byte channel per joint
 *   - a joint matrix holds three unit rows, the scale of each row in its fourth entry, and
 *     the translation in the last row
 * The test walks the same bytes with its own code and compares. It also checks that the
 * file bytes are the same before and after every access, since the original replaced the
 * offsets of a pack by addresses and the port must not.
 * Exit code 77 means that the pack is not there and the test was skipped.
 *
 * The stand-ins below are weak, so that a build that links the real function of a file
 * ported later takes that one. */
#include "main/align.h"
#include "main/anm.h"
#include "main/fcv2.h"
#include "main/jnt.h"
#include "main/matrix_print.h"
#include "main/xgl_2.h"
#include "main/xgl_timer0.h"
#include "anm.h"
#include "fcv2.h"
#include "jnt.h"
#include "vu0_macro.h"
#include "x1_files.h"
#include "x1_vecmath.h"
#include "zohar/zfs.h"
#include "zohar/zmem.h"
#include "zohar/zrt.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#undef printf

#define PACK_PATH "/home/pc/project-zohar/out/x1/main.zpk"
/* A skeleton and a motion pack that carry the same skeleton name ("KOSMOS"), and a pair
 * whose names differ: the skeleton shion.jnt is named "SHION_3" and its field motions
 * "SHION", so the game samples that pair through the variant for unequal names. */
#define MOTION_PATH "data\\motion\\kosmos_cf.fpk"
#define SKELETON_PATH "data\\char\\pc\\kosmos.jnt"
#define OTHER_MOTION_PATH "data\\motion\\shion_cf.fpk"
#define OTHER_SKELETON_PATH "data\\char\\pc\\shion.jnt"
#define ARX_MAGIC 0x00585241u
#define FRAME_TIME (1.0f / 30.0f)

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

void x1_xglMatrixUnit4s(Matrix4 destination);

/* ---- Stand-ins for game symbols of files that this test does not link ---- */
#define STAND_IN __attribute__((weak))

STAND_IN unsigned char x1_GameLoopState[0x2A030] __attribute__((aligned(16)));
STAND_IN unsigned char x1_PadData[0x100] __attribute__((aligned(16)));

/* The system threads and the camera of files that this test does not run. */
STAND_IN void x1_xglRenderEntry(void *argument) {
    (void)argument;
}
STAND_IN void x1_xglStudioEntry(void *argument) {
    (void)argument;
}
STAND_IN void x1_ControlEntry(void *argument) {
    (void)argument;
}
STAND_IN StudioCamera *x1_xglStudioGetCamera2(int camera_id) {
    (void)camera_id;
    return 0;
}

static int clip_calls;
static int hair_calls;

/* The view test of the model library: everything is in view. */
STAND_IN int x1_nmlModelCalcClip(Vector4 *position) {
    (void)position;
    clip_calls++;
    return 0;
}

/* The hair code. The test evaluates with the clock flag that holds the hair at its rest
 * values, so these must not run. */
STAND_IN void x1_EXM_PresetHair(JntWork *work) {
    (void)work;
    hair_calls++;
}
STAND_IN JntStaticChannel *x1_EXM_CalcExMotion(JntWork *work, JntStaticChannel *channel) {
    hair_calls++;
    work->current_index++;
    return channel + 1;
}

/*
 * The current matrix of main/matrix_print.c, which is not ported yet. The current matrix is
 * the four registers 27 to 30 of the vector unit, one row each. Rows 0 to 2 are unit vectors
 * with the scale of the row in the w lane. Each function is the instruction sequence that
 * the documentation of the animation library describes for it, on the vector helpers.
 */
STAND_IN void x1_CUR_MATRIX_Unit(void) {
    x1_vu0_vmove(X1_VU0_XYZW, 30, 0);
    x1_vu0_vmr32(X1_VU0_XYZW, 29, 0);
    x1_vu0_vmr32(X1_VU0_XYZW, 28, 29);
    x1_vu0_vmr32(X1_VU0_XYZW, 27, 28);
}
STAND_IN void x1_CUR_MATRIX_Set(Matrix4 matrix) {
    Vu0SetCurrentMatrix(matrix);
}
STAND_IN void x1_CUR_MATRIX_Get(Matrix4 matrix) {
    Vu0GetCurrentMatrix(matrix);
}
STAND_IN void x1_CUR_MATRIX_GetT(Vector4 *translation) {
    x1_vu0_vmove(X1_VU0_XYZ, 20, 30);
    x1_vu0_vmove(X1_VU0_W, 20, 0);
    x1_vu0_sqc2(20, translation);
}
STAND_IN void x1_CUR_MATRIX_SetT(const Vector4 *translation) {
    x1_vu0_lqc2(1, translation);
    x1_vu0_vmove(X1_VU0_XYZ, 30, 1);
}
STAND_IN void x1_CUR_MATRIX_SetR(Matrix4 rotation) {
    x1_vu0_lqc2(20, rotation[0]);
    x1_vu0_lqc2(21, rotation[1]);
    x1_vu0_lqc2(22, rotation[2]);
    x1_vu0_vmove(X1_VU0_XYZ, 27, 20);
    x1_vu0_vmove(X1_VU0_XYZ, 28, 21);
    x1_vu0_vmove(X1_VU0_XYZ, 29, 22);
}
STAND_IN void x1_CUR_MATRIX_4s3(Matrix4 local) {
    x1_vu0_lqc2(20, local[0]);
    x1_vu0_lqc2(21, local[1]);
    x1_vu0_lqc2(22, local[2]);
    x1_vu0_lqc2(23, local[3]);
    x1_vu0_vmula_bc(X1_VU0_XYZ, 27, 20, X1_LANE_X);
    x1_vu0_vmadda_bc(X1_VU0_XYZ, 28, 20, X1_LANE_Y);
    x1_vu0_vmadd_bc(X1_VU0_XYZ, 20, 29, 20, X1_LANE_Z);
    x1_vu0_vmula_bc(X1_VU0_XYZ, 27, 21, X1_LANE_X);
    x1_vu0_vmadda_bc(X1_VU0_XYZ, 28, 21, X1_LANE_Y);
    x1_vu0_vmadd_bc(X1_VU0_XYZ, 21, 29, 21, X1_LANE_Z);
    x1_vu0_vmula_bc(X1_VU0_XYZ, 27, 22, X1_LANE_X);
    x1_vu0_vmadda_bc(X1_VU0_XYZ, 28, 22, X1_LANE_Y);
    x1_vu0_vmadd_bc(X1_VU0_XYZ, 22, 29, 22, X1_LANE_Z);
    x1_vu0_vmul_bc(X1_VU0_XYZ, 24, 27, 27, X1_LANE_W);
    x1_vu0_vmul_bc(X1_VU0_XYZ, 25, 28, 28, X1_LANE_W);
    x1_vu0_vmul_bc(X1_VU0_XYZ, 26, 29, 29, X1_LANE_W);
    x1_vu0_vmove(X1_VU0_W, 30, 0);
    x1_vu0_vmove(X1_VU0_XYZ, 27, 20);
    x1_vu0_vmove(X1_VU0_XYZ, 28, 21);
    x1_vu0_vmove(X1_VU0_XYZ, 29, 22);
    x1_vu0_vmula_bc(X1_VU0_XYZ, 24, 23, X1_LANE_X);
    x1_vu0_vmadda_bc(X1_VU0_XYZ, 25, 23, X1_LANE_Y);
    x1_vu0_vmadda_bc(X1_VU0_XYZ, 26, 23, X1_LANE_Z);
    x1_vu0_vmadd_bc(X1_VU0_XYZ, 30, 30, 0, X1_LANE_W);
}
STAND_IN void x1_CUR_MATRIX_Txyz4s(const Vector4 *displacement) {
    x1_vu0_lqc2(4, displacement);
    x1_vu0_vmul_bc(X1_VU0_W, 20, 27, 4, X1_LANE_X);
    x1_vu0_vmul_bc(X1_VU0_W, 21, 28, 4, X1_LANE_Y);
    x1_vu0_vmul_bc(X1_VU0_W, 22, 29, 4, X1_LANE_Z);
    x1_vu0_vmula_bc(X1_VU0_XYZ, 27, 20, X1_LANE_W);
    x1_vu0_vmadda_bc(X1_VU0_XYZ, 28, 21, X1_LANE_W);
    x1_vu0_vmadda_bc(X1_VU0_XYZ, 29, 22, X1_LANE_W);
    x1_vu0_vmadd_bc(X1_VU0_XYZ, 30, 30, 0, X1_LANE_W);
}
/* Leaves the cosine of the angle in the x lane of register cosine_register and the sine in
 * the x lane of register 1. */
static void stand_in_sine_cosine(int bits, int cosine_register) {
    x1_vu0_qmtc2_word(4, (uint32_t)bits);
    x1_vu0_micro_call(X1_VU0_MICRO_COS);
    x1_vu0_vmove(X1_VU0_X, cosine_register, 1);
    x1_vu0_qmtc2_word(4, (uint32_t)bits);
    x1_vu0_micro_call(X1_VU0_MICRO_SIN);
}
STAND_IN void x1_CUR_MATRIX_Rx4s(const int *angle) {
    stand_in_sine_cosine(*angle, 20);
    x1_vu0_vmula_bc(X1_VU0_XYZ, 28, 20, X1_LANE_X);
    x1_vu0_vmadd_bc(X1_VU0_XYZ, 9, 29, 1, X1_LANE_X);
    x1_vu0_vmove(X1_VU0_W, 30, 0);
    x1_vu0_vmula_bc(X1_VU0_XYZ, 29, 20, X1_LANE_X);
    x1_vu0_vmsub_bc(X1_VU0_XYZ, 29, 28, 1, X1_LANE_X);
    x1_vu0_vmove(X1_VU0_XYZ, 28, 9);
}
STAND_IN void x1_CUR_MATRIX_Ry4s(const int *angle) {
    stand_in_sine_cosine(*angle, 20);
    x1_vu0_vmula_bc(X1_VU0_XYZ, 27, 20, X1_LANE_X);
    x1_vu0_vmsub_bc(X1_VU0_XYZ, 9, 29, 1, X1_LANE_X);
    x1_vu0_vmove(X1_VU0_W, 30, 0);
    x1_vu0_vmula_bc(X1_VU0_XYZ, 29, 20, X1_LANE_X);
    x1_vu0_vmadd_bc(X1_VU0_XYZ, 29, 27, 1, X1_LANE_X);
    x1_vu0_vmove(X1_VU0_XYZ, 27, 9);
}
STAND_IN void x1_CUR_MATRIX_Rz4s(const int *angle) {
    stand_in_sine_cosine(*angle, 22);
    x1_vu0_vmula_bc(X1_VU0_XYZ, 27, 22, X1_LANE_X);
    x1_vu0_vmadd_bc(X1_VU0_XYZ, 9, 28, 1, X1_LANE_X);
    x1_vu0_vmove(X1_VU0_W, 30, 0);
    x1_vu0_vmula_bc(X1_VU0_XYZ, 28, 22, X1_LANE_X);
    x1_vu0_vmsub_bc(X1_VU0_XYZ, 28, 27, 1, X1_LANE_X);
    x1_vu0_vmove(X1_VU0_XYZ, 27, 9);
}
STAND_IN void x1_CUR_MATRIX_Rzyx4s(const int *angles) {
    stand_in_sine_cosine(angles[2], 20);
    x1_vu0_vadd_bc(X1_VU0_Y, 20, 0, 1, X1_LANE_X);
    stand_in_sine_cosine(angles[1], 21);
    x1_vu0_vadd_bc(X1_VU0_Y, 21, 0, 1, X1_LANE_X);
    stand_in_sine_cosine(angles[0], 22);
    x1_vu0_vmula_bc(X1_VU0_XYZ, 27, 22, X1_LANE_X);
    x1_vu0_vmadd_bc(X1_VU0_XYZ, 9, 28, 1, X1_LANE_X);
    x1_vu0_vmula_bc(X1_VU0_XYZ, 28, 22, X1_LANE_X);
    x1_vu0_vmsub_bc(X1_VU0_XYZ, 28, 27, 1, X1_LANE_X);
    x1_vu0_vmula_bc(X1_VU0_XYZ, 9, 21, X1_LANE_X);
    x1_vu0_vmsub_bc(X1_VU0_XYZ, 8, 29, 21, X1_LANE_Y);
    x1_vu0_vmula_bc(X1_VU0_XYZ, 29, 21, X1_LANE_X);
    x1_vu0_vmadd_bc(X1_VU0_XYZ, 29, 9, 21, X1_LANE_Y);
    x1_vu0_vmove(X1_VU0_XYZ, 27, 8);
    x1_vu0_vmula_bc(X1_VU0_XYZ, 28, 20, X1_LANE_X);
    x1_vu0_vmadd_bc(X1_VU0_XYZ, 9, 29, 20, X1_LANE_Y);
    x1_vu0_vmove(X1_VU0_W, 30, 0);
    x1_vu0_vmula_bc(X1_VU0_XYZ, 29, 20, X1_LANE_X);
    x1_vu0_vmsub_bc(X1_VU0_XYZ, 29, 28, 20, X1_LANE_Y);
    x1_vu0_vmove(X1_VU0_XYZ, 28, 9);
}
STAND_IN void x1_CUR_MATRIX_Sxyz4s(const Vector4 *scale) {
    x1_vu0_lqc2(19, scale);
    x1_vu0_vmul_bc(X1_VU0_W, 27, 27, 19, X1_LANE_X);
    x1_vu0_vmul_bc(X1_VU0_W, 28, 28, 19, X1_LANE_Y);
    x1_vu0_vmul_bc(X1_VU0_W, 29, 29, 19, X1_LANE_Z);
}
STAND_IN void x1_MATRIX_convert4(float (*dst)[4], float (*src)[4]) {
    int row;
    int column;
    Matrix4 result;

    for (row = 0; row < 3; row++) {
        for (column = 0; column < 3; column++)
            result[row][column] = src[row][3] * src[row][column];
        result[row][3] = 0.0f;
    }
    for (column = 0; column < 4; column++)
        result[3][column] = src[3][column];
    memcpy(dst, result, sizeof(result));
}
STAND_IN void x1_MATRIX_transpose3(Matrix4 matrix) {
    int row;
    int column;

    for (row = 0; row < 3; row++) {
        for (column = row + 1; column < 3; column++) {
            float swap = matrix[row][column];
            matrix[row][column] = matrix[column][row];
            matrix[column][row] = swap;
        }
    }
}
STAND_IN void x1_MATRIX_translate4s(Matrix4 matrix, float x, float y, float z) {
    int column;

    for (column = 0; column < 3; column++) {
        matrix[3][column] = matrix[0][column] * matrix[0][3] * x + matrix[1][column] * matrix[1][3] * y +
                            matrix[2][column] * matrix[2][3] * z + matrix[3][column];
    }
}

/* ---- Reading the files ---- */
static ZfsSystem *files;
static ZmemScope *scope;

static uint64_t hash_bytes(const void *data, size_t size) {
    const unsigned char *bytes = data;
    uint64_t hash = 0xcbf29ce484222325ull;
    size_t index;

    for (index = 0; index < size; index++) {
        hash ^= bytes[index];
        hash *= 0x100000001b3ull;
    }
    return hash;
}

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
    data = zmem_alloc(scope, (size_t)size + 16, 16, path);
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
        printf("%s: %d bytes packed, %d expanded\n", path, size, expanded_size);
        data = expanded;
        size = expanded_size;
    } else {
        printf("%s: %d bytes\n", path, size);
    }
    *size_out = size;
    return data;
}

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

/* ---- The test's own walk of a curve set ---- */
typedef struct WalkResult {
    int channels;      /* channel records before the end */
    int headers;       /* key headers */
    int runs;          /* spline runs */
    int keys;          /* keys of all runs */
    size_t end_offset; /* where the walk stopped, from the start of the pack */
    int end_record;    /* 1 when the walk stopped at an end record */
    size_t run_offset; /* the key header of the first run that suits the curve test, or 0 */
    int inherit_channel;
} WalkResult;

static int key_size(unsigned type) {
    return type == 1 ? 16 : type == 4 ? 12 : 8;
}

/* A run suits the curve test when it has two neighbouring keys that are at least four
 * frames apart and no step key. */
static int run_suits_test(const unsigned char *pack, size_t header, unsigned frame_count) {
    unsigned count = read_u16(pack, header);
    size_t key = header + 4;
    unsigned index;
    int wide = 0;
    unsigned previous_time = 0;

    for (index = 0; index < count; index++) {
        unsigned type = read_u16(pack, key);
        unsigned time = read_u16(pack, key + 2);

        if (type == 3 || type > 4)
            return 0;
        if (index > 0 && time <= previous_time)
            return 0;
        if (index > 0 && (double)(time - previous_time) * frame_count / 65535.0 >= 4.0)
            wide = 1;
        previous_time = time;
        key += (size_t)key_size(type);
    }
    return wide && count >= 3;
}

/* wanted_run chooses which of the runs that suit the curve test is reported: the first is 0. */
static WalkResult walk_curve_set(const unsigned char *pack, size_t set_offset, size_t pack_size, int wanted_run) {
    int suiting = 0;
    WalkResult result;
    unsigned frame_count = read_u16(pack, set_offset + 6);
    size_t offset = set_offset + 0x10 + read_u32(pack, set_offset + 0x10);

    memset(&result, 0, sizeof(result));
    result.inherit_channel = -1;
    while (offset + 8 <= pack_size) {
        unsigned size = read_u16(pack, offset);
        unsigned type = read_u16(pack, offset + 2);
        unsigned flags = read_u16(pack, offset + 4);
        unsigned mask = read_u16(pack, offset + 6);
        int bit;

        if (type != 4 || flags == 0xFFFF) {
            result.end_record = type == 4;
            break;
        }
        if (flags & 0x8000)
            result.inherit_channel = result.channels;
        offset += 4 + size;
        for (bit = 0; bit < 10; bit++) {
            unsigned header_type;

            if (!(mask & (1u << bit)))
                continue;
            header_type = read_u16(pack, offset + 2) & 0xf;
            result.headers++;
            if (header_type == 1) {
                offset += 8;
            } else if (header_type == 3) {
                unsigned count = read_u16(pack, offset);
                unsigned index;

                if (run_suits_test(pack, offset, frame_count) && suiting++ == wanted_run)
                    result.run_offset = offset;
                result.runs++;
                result.keys += (int)count;
                offset += 4;
                for (index = 0; index < count; index++)
                    offset += (size_t)key_size(read_u16(pack, offset));
            } else {
                offset += 4;
            }
        }
        result.channels++;
    }
    result.end_offset = offset;
    return result;
}

/* The same walk through the game's reader: one attribute per channel, one value per set
 * mask bit. */
static WalkResult walk_with_reader(FpkFcvPack *pack, FCV2CurveData *curve) {
    WalkResult result;
    FCV2Pack cursor;

    memset(&result, 0, sizeof(result));
    memset(&cursor, 0, sizeof(cursor));
    x1_FCV2_resetPack(&cursor, curve);
    for (;;) {
        FcvPackAttribute *attribute = x1_FCV2_getPackAttribute(&cursor.x1_cursor);
        int bit;

        if (attribute->channel_flags == 0xFFFF)
            break;
        for (bit = 0; bit < 10; bit++) {
            if (attribute->value_mask & (1u << bit)) {
                (void)x1_FCV2_getPackValue(&cursor, 0.0f);
                result.headers++;
            }
        }
        result.channels++;
    }
    result.end_offset = (size_t)((unsigned char *)cursor.x1_cursor - (unsigned char *)pack);
    return result;
}

/* ---- The pack through the accessors ---- */
static void test_pack(FpkFcvPack *pack, int pack_size) {
    const unsigned char *bytes = (const unsigned char *)pack;
    uint64_t hash_before = hash_bytes(pack, (size_t)pack_size);
    int count = (int)read_u32(bytes, 8);
    unsigned format = read_u16(bytes, 4);
    int index;
    int channel_total = 0;
    int header_total = 0;
    int run_total = 0;
    int key_total = 0;

    CHECK_INT(read_u32(bytes, 0), 0x004B5046);
    CHECK_INT(format, 3);
    CHECK_INT(x1_PACK_getSize(pack), count);
    CHECK(x1_PACK_getEntry(pack, -1) == 0);
    CHECK(x1_PACK_getEntry(pack, count) == 0);
    CHECK(x1_PACK_getEntry(0, 0) == 0);
    for (index = 0; index < count; index++) {
        uint32_t offset = read_u32(bytes, 0x10 + 4 * (size_t)index);
        unsigned slot = read_u16(bytes, 0x10 + 4 * (size_t)count + 4 * (size_t)index);
        FCV2CurveData *entry = x1_PACK_getEntry(pack, index);
        FpkAnimationAttributeSlot *attribute = x1_PACK_getAttr(pack, index);
        AnmClock clock;
        WalkResult own;
        WalkResult reader;

        CHECK(offset != 0 && offset < (uint32_t)pack_size);
        CHECK((unsigned char *)entry == bytes + offset);
        CHECK_INT(read_u32(bytes, offset) & 0xffffff, 0x564346);
        CHECK(attribute != 0 && attribute->attribute_index == slot);

        /* The clock's view of the same entry. */
        memset(&clock, 0, sizeof(clock));
        clock.current_data_id = (u16)index;
        CHECK(x1_ANM_getEntry(&clock, pack) == entry);
        CHECK_INT(clock.attribute_index, slot);
        CHECK(x1_ANM_reset(&clock, pack) == entry);
        CHECK(clock.pack == pack && clock.entry == entry);
        CHECK_NEAR(clock.reverse_limit, read_u16(bytes, offset + 8) * FRAME_TIME, 1e-5);
        CHECK_NEAR(clock.forward_limit, read_u16(bytes, offset + 10) * FRAME_TIME, 1e-5);
        CHECK_NEAR(clock.speed, FRAME_TIME, 1e-7);
        CHECK_NEAR(clock.frame, clock.reverse_limit, 0);

        own = walk_curve_set(bytes, offset, (size_t)pack_size, 0);
        reader = walk_with_reader(pack, entry);
        CHECK_INT(reader.channels, own.channels);
        CHECK_INT(reader.headers, own.headers);
        /* The reader steps over the end record, which is 8 bytes. */
        CHECK_INT(reader.end_offset, own.end_offset + (own.end_record ? 8 : 0));
        channel_total += own.channels;
        header_total += own.headers;
        run_total += own.runs;
        key_total += own.keys;
    }
    /* What the original undid has nothing to undo. */
    CHECK(x1_PACK_unlink(pack, 0) == 0);
    CHECK_INT(read_u32(bytes, 0), 0x004B5046);
    CHECK(hash_bytes(pack, (size_t)pack_size) == hash_before);
    printf("pack: format %u, %d entries, %d channel records, %d key headers, %d spline runs, %d keys\n", format, count,
           channel_total, header_total, run_total, key_total);
    printf("pack: hash %016llx before and %016llx after the accessors\n", (unsigned long long)hash_before,
           (unsigned long long)hash_bytes(pack, (size_t)pack_size));
}

/* ---- One curve against the documented interpolation ---- */
typedef struct TestKey {
    unsigned type;
    double time; /* seconds */
    double value;
    double in_tangent;
    double out_tangent;
} TestKey;

static double reference_segment(const TestKey *previous, const TestKey *next, double time) {
    double span = next->time - previous->time;
    double offset = time - previous->time;
    double s = offset / span;

    if (previous->type == 0)
        return previous->value + (next->value - previous->value) * s;
    return previous->value * (2 * s * s * s - 3 * s * s + 1) + next->value * (3 * s * s - 2 * s * s * s) +
           previous->out_tangent * (s * s * s - 2 * s * s + s) * span + next->in_tangent * (s * s * s - s * s) * span;
}

/* Checks one run. Returns the number of segments compared and counts them by the type of
 * their earlier key. */
static int test_run(FpkFcvPack *pack, int entry, size_t set_offset, size_t run_offset, int segments_by_type[5]) {
    const unsigned char *bytes = (const unsigned char *)pack;
    unsigned frame_count = read_u16(bytes, set_offset + 6);
    double shift = (int16_t)read_u16(bytes, set_offset + 12) * (double)FRAME_TIME;
    TestKey keys[64];
    unsigned key_count = read_u16(bytes, run_offset);
    unsigned key_index;
    size_t key = run_offset + 4;
    int segments = 0;
    FCV2Pack cursor;
    float value;

    if (key_count > 64)
        return 0;
    for (key_index = 0; key_index < key_count; key_index++) {
        TestKey *k = &keys[key_index];

        k->type = read_u16(bytes, key);
        k->time = read_u16(bytes, key + 2) * (double)frame_count / 65535.0 / 30.0;
        k->value = read_f32(bytes, key + 4);
        k->in_tangent = (k->type == 1 || k->type == 4) ? read_f32(bytes, key + 8) : 0.0;
        k->out_tangent = k->type == 1 ? read_f32(bytes, key + 12) : k->type == 4 ? read_f32(bytes, key + 8) : 0.0;
        key += (size_t)key_size(k->type);
    }
    for (key_index = 0; key_index < key_count; key_index++) {
        /* At a key time the curve has the key's value. The reader adds the set's time
         * shift, so the test takes it off. The cursor ends behind the run. */
        memset(&cursor, 0, sizeof(cursor));
        x1_FCV2_resetPack(&cursor, x1_PACK_getEntry(pack, entry));
        cursor.x1_cursor = (unsigned char *)pack + run_offset;
        value = x1_FCV2_getPackValue(&cursor, (float)(keys[key_index].time - shift));
        CHECK_NEAR(value, keys[key_index].value, 1e-6 + 1e-6 * fabs(keys[key_index].value));
        CHECK((unsigned char *)cursor.x1_cursor == bytes + key);

        /* Between two keys that are far enough apart, the documented interpolation. */
        if (key_index + 1 < key_count && keys[key_index + 1].time - keys[key_index].time >= 4.0 * FRAME_TIME) {
            double fractions[3] = {0.25, 0.5, 0.75};
            int f;

            for (f = 0; f < 3; f++) {
                double time = keys[key_index].time + (keys[key_index + 1].time - keys[key_index].time) * fractions[f];
                double expected = reference_segment(&keys[key_index], &keys[key_index + 1], time);

                memset(&cursor, 0, sizeof(cursor));
                x1_FCV2_resetPack(&cursor, x1_PACK_getEntry(pack, entry));
                cursor.x1_cursor = (unsigned char *)pack + run_offset;
                value = x1_FCV2_getPackValue(&cursor, (float)(time - shift));
                CHECK_NEAR(value, expected, 2e-4 + 2e-4 * fabs(expected));
            }
            segments++;
            segments_by_type[keys[key_index].type]++;
        }
    }
    /* Before the first key and after the last one the end values hold. */
    memset(&cursor, 0, sizeof(cursor));
    x1_FCV2_resetPack(&cursor, x1_PACK_getEntry(pack, entry));
    cursor.x1_cursor = (unsigned char *)pack + run_offset;
    CHECK_NEAR(x1_FCV2_getPackValue(&cursor, (float)(keys[0].time - shift - 1.0)), keys[0].value, 1e-6);
    cursor.x1_cursor = (unsigned char *)pack + run_offset;
    CHECK_NEAR(x1_FCV2_getPackValue(&cursor, (float)(keys[key_count - 1].time - shift + 1.0)),
               keys[key_count - 1].value, 1e-6);
    return segments;
}

/* The first eight suiting runs of every entry. */
static void test_curve(FpkFcvPack *pack, int pack_size) {
    const unsigned char *bytes = (const unsigned char *)pack;
    int count = (int)x1_PACK_getSize(pack);
    int segments_by_type[5] = {0};
    int runs = 0;
    int segments = 0;
    int index;
    int wanted;

    x1_FCV2_setStep(FRAME_TIME);
    for (index = 0; index < count; index++) {
        uint32_t offset = read_u32(bytes, 0x10 + 4 * (size_t)index);

        for (wanted = 0; wanted < 8; wanted++) {
            WalkResult own = walk_curve_set(bytes, offset, (size_t)pack_size, wanted);

            if (own.run_offset == 0)
                break;
            segments += test_run(pack, index, offset, own.run_offset, segments_by_type);
            runs++;
        }
    }
    CHECK(runs > 0 && segments > 0);
    printf("curves: %d runs, %d segments compared with the documented interpolation: %d linear (type 0), "
           "%d with two tangents (type 1), %d eased (type 2), %d with one tangent (type 4)\n",
           runs, segments, segments_by_type[0], segments_by_type[1], segments_by_type[2], segments_by_type[4]);
}

/* ---- The skeleton ---- */

/* The test's own composition of a joint from its parent and its local values. A matrix
 * holds unit rows with the scale in the fourth entry, so a translation moves along the
 * scaled rows. The rotations turn the rows about z, then y, then x. */
static void reference_translate(Matrix4 m, const float *t) {
    int column;

    for (column = 0; column < 3; column++)
        m[3][column] += m[0][column] * m[0][3] * t[0] + m[1][column] * m[1][3] * t[1] + m[2][column] * m[2][3] * t[2];
}
static void reference_turn(Matrix4 m, int first, int second, float angle) {
    float c = cosf(angle);
    float s = sinf(angle);
    int column;

    for (column = 0; column < 3; column++) {
        float a = m[first][column];
        float b = m[second][column];

        m[first][column] = a * c + b * s;
        m[second][column] = b * c - a * s;
    }
}
static void reference_joint(Matrix4 result, const Matrix4 parent, const JntInterruptElement *element, int with_scale) {
    memcpy(result, parent, sizeof(Matrix4));
    reference_translate(result, &element->translation.x);
    reference_turn(result, 0, 1, element->rotation[0]);
    reference_turn(result, 2, 0, element->rotation[1]);
    reference_turn(result, 1, 2, element->rotation[2]);
    if (with_scale) {
        result[0][3] *= element->scale.x;
        result[1][3] *= element->scale.y;
        result[2][3] *= element->scale.z;
    }
}

typedef struct PoseResult {
    int built;      /* joints with a matrix */
    int compared;   /* joints compared with the test's own composition */
    int chain;      /* joints built by the chain code, not compared */
    double largest; /* largest difference of a compared entry */
} PoseResult;

static PoseResult evaluate(JntHairIdSource *skeleton, FCV2CurveData *motion, JntMatrix *matrices, float time, int check,
                           int names_match) {
    JntWork *work = x1_JNT_getWork();
    JntProducer producer;
    PoseResult result;
    JntStaticChannel *channels;
    int joints = skeleton->channel_limit;
    int sampled = skeleton->primary_id;
    int index;

    memset(&result, 0, sizeof(result));
    memset(&producer, 0, sizeof(producer));
    memset(matrices, 0, (size_t)joints * sizeof(JntMatrix));
    x1_xglMatrixUnit4s(matrices[0].elements);

    x1_JNT_initProducer(&producer);
    x1_JNT_addConsumer(&producer, 0, x1_JNT_computeMatrix, 0);
    x1_JNT_setFlags(0x8000);
    x1_JNT_animSetFlags(0x40000000); /* the hair holds its rest values */
    x1_JNT_setClipR(0.0f);
    x1_JNT_setModel(0, skeleton);
    x1_JNT_setFCurve(motion, 0x1ff);
    x1_JNT_setMatrix(matrices);
    x1_JNT_setCurve(0, 0);
    x1_JNT_startProduction(time, &producer, 0);
    channels = work->channels;
    if (!check)
        return result;

    CHECK_INT(work->attribute_difference == 0, names_match);
    CHECK((producer.pending_output & 0x18) == 0x18);
    for (index = 0; index < joints; index++) {
        const JntStaticChannel *channel = &channels[index];
        float (*m)[4] = matrices[index].elements;
        int row;
        int column;
        int finite = 1;

        if (channel->type == 6 || channel->type == 0)
            continue;
        result.built++;
        for (row = 0; row < 4; row++)
            for (column = 0; column < 4; column++)
                finite &= isfinite(m[row][column]) != 0;
        CHECK(finite);
        if (!finite)
            continue;
        /* The rotation part: three unit rows at right angles. */
        for (row = 0; row < 3; row++) {
            int other = (row + 1) % 3;
            double length =
                sqrt((double)m[row][0] * m[row][0] + (double)m[row][1] * m[row][1] + (double)m[row][2] * m[row][2]);
            double dot =
                (double)m[row][0] * m[other][0] + (double)m[row][1] * m[other][1] + (double)m[row][2] * m[other][2];

            CHECK_NEAR(length, 1.0, 2e-3);
            CHECK_NEAR(dot, 0.0, 2e-3);
        }
        /* The hierarchy: the joints that the motion drives directly, without a link to
         * another joint, against the test's own composition from the same local values. */
        if (index >= 1 && index < sampled && (channel->type == 1 || channel->type == 3 || channel->type == 5)) {
            const JntInterruptElement *element = &work->elements[index];

            if ((element->key & 0xe) == 0 && channel->rotation_limits_offset == 0 && !(element->key & 0x8000)) {
                Matrix4 expected;

                reference_joint(expected, matrices[channel->matrix_index].elements, element, channel->type != 3);
                for (row = 0; row < 4; row++) {
                    for (column = 0; column < 4; column++) {
                        double difference = fabs((double)expected[row][column] - m[row][column]);

                        if (row == 3 && column == 3)
                            continue;
                        if (difference > result.largest)
                            result.largest = difference;
                        CHECK_NEAR(m[row][column], expected[row][column], 2e-3);
                    }
                }
                result.compared++;
                continue;
            }
        }
        if (channel->type == 2 || channel->type == 4)
            result.chain++;
    }
    return result;
}

static void test_skeleton(FpkFcvPack *pack, int pack_size, JntHairIdSource *skeleton, int skeleton_size,
                          int names_match) {
    const unsigned char *bytes = (const unsigned char *)skeleton;
    uint64_t pack_hash = hash_bytes(pack, (size_t)pack_size);
    uint64_t skeleton_hash = hash_bytes(skeleton, (size_t)skeleton_size);
    int joints = (int)read_u16(bytes, 6);
    int type_counts[8] = {0};
    JntMatrix *first;
    JntMatrix *second;
    JntMatrix *third;
    FCV2CurveData *idle = x1_PACK_getEntry(pack, 0);
    FCV2CurveData *walk = x1_PACK_getEntry(pack, 1);
    PoseResult pose;
    double difference = 0.0;
    double other_motion = 0.0;
    int index;
    int moved = 0;

    /* The file against its documented layout. */
    CHECK_INT(read_u32(bytes, 0), 0x00544E4A);
    CHECK_INT(read_u16(bytes, 4), 3);
    CHECK_INT(read_u16(bytes, 8) + read_u16(bytes, 10) + read_u16(bytes, 12) + read_u16(bytes, 14), joints);
    CHECK_INT(0x10 + (int)read_u32(bytes, 0x10) + 64 * joints, skeleton_size);
    CHECK((unsigned char *)x1_JNT_getRootElement(skeleton) == bytes + 0x10 + read_u32(bytes, 0x10));
    for (index = 0; index < joints; index++) {
        size_t channel = 0x10 + read_u32(bytes, 0x10) + 64 * (size_t)index;
        unsigned type = read_u16(bytes, channel);
        unsigned parent = read_u16(bytes, channel + 0xe);

        if (type < 8)
            type_counts[type]++;
        CHECK(type >= 1 && type <= 6);
        CHECK(type == 6 || index == 0 || parent < (unsigned)index);
    }
    printf("skeleton: %d joints (body %u, hair %u, third %u, fourth %u), types 1..6: %d %d %d %d %d %d\n", joints,
           read_u16(bytes, 8), read_u16(bytes, 10), read_u16(bytes, 12), read_u16(bytes, 14), type_counts[1],
           type_counts[2], type_counts[3], type_counts[4], type_counts[5], type_counts[6]);

    first = zmem_alloc(scope, (size_t)joints * sizeof(JntMatrix), 16, "joint matrices");
    second = zmem_alloc(scope, (size_t)joints * sizeof(JntMatrix), 16, "joint matrices");
    third = zmem_alloc(scope, (size_t)joints * sizeof(JntMatrix), 16, "joint matrices");
    CHECK(first != 0 && second != 0 && third != 0 && idle != 0 && walk != 0);
    if (!first || !second || !third || !idle || !walk)
        return;

    /* The first frame of the first motion. */
    pose = evaluate(skeleton, idle, first, idle->first_frame * FRAME_TIME, 1, names_match);
    CHECK(pose.built > 0 && pose.compared > 0);
    CHECK_INT(hair_calls, 0);
    CHECK(clip_calls > 0);
    printf("pose: skeleton \"%s\", name keys %s\n", x1_JNT_getWork()->attribute_name,
           names_match ? "equal" : "different");
    printf("pose: %d joints built, %d compared with the reference composition (largest difference %.2g), "
           "%d built by the chain code\n",
           pose.built, pose.compared, pose.largest, pose.chain);
    {
        float root[4];
        JntWork *work = x1_JNT_getWork();

        x1_JNT_getRootTrans(root);
        CHECK(memcmp(root, &work->root_translation, 16) == 0);
        printf("pose: inherit channel %d, root translation %.4f %.4f %.4f\n", work->channel_start_index, root[0],
               root[1], root[2]);
        CHECK(work->channel_start_index > 0);
    }

    /* Two frames of the second motion give two poses, and both differ from the first. */
    (void)evaluate(skeleton, walk, second, walk->first_frame * FRAME_TIME, 1, names_match);
    (void)evaluate(skeleton, walk, third, (walk->first_frame + walk->last_frame) * 0.5f * FRAME_TIME, 1, names_match);
    for (index = 0; index < (int)read_u16(bytes, 8); index++) {
        double joint_difference = 0.0;
        int entry;

        for (entry = 0; entry < 16; entry++) {
            joint_difference += fabs((double)second[index].flat[entry] - third[index].flat[entry]);
            other_motion += fabs((double)first[index].flat[entry] - second[index].flat[entry]);
        }
        difference += joint_difference;
        if (joint_difference > 1e-3)
            moved++;
    }
    CHECK(difference > 1e-2);
    CHECK(moved > 4);
    CHECK(other_motion > 1e-2);
    printf("pose: frames %u and %u of entry 1 differ by %.3f over %d joints, entry 0 and entry 1 by %.3f\n",
           walk->first_frame, (walk->first_frame + walk->last_frame) / 2, difference, moved, other_motion);

    /* The same frame twice gives the same pose. */
    (void)evaluate(skeleton, idle, second, idle->first_frame * FRAME_TIME, 0, names_match);
    CHECK(memcmp(first, second, (size_t)read_u16(bytes, 8) * sizeof(JntMatrix)) == 0);

    /* A producer whose consumer is not registered produces nothing, as the original
     * refused an address outside the program's code. */
    {
        JntProducer producer;

        memset(&producer, 0, sizeof(producer));
        x1_JNT_initProducer(&producer);
        producer.count = 1;
        producer.consumers[0] = JNT_CONSUMER_TABLE_SIZE + 5;
        clip_calls = 0;
        x1_JNT_setFlags(0);
        x1_JNT_startProduction(0.0f, &producer, 0);
        CHECK_INT(clip_calls, 0);
        CHECK_INT(producer.pending_output, 0);
        CHECK(x1_JNT_consumerAt(0) == 0);
        CHECK(x1_JNT_consumerAt(x1_JNT_registerConsumer(x1_JNT_computeMatrix)) == x1_JNT_computeMatrix);
    }

    CHECK(hash_bytes(pack, (size_t)pack_size) == pack_hash);
    CHECK(hash_bytes(skeleton, (size_t)skeleton_size) == skeleton_hash);
}

int main(void) {
    FILE *probe;
    FpkFcvPack *pack;
    JntHairIdSource *skeleton;
    FpkFcvPack *other_pack;
    JntHairIdSource *other_skeleton;
    int pack_size = 0;
    int skeleton_size = 0;
    int other_pack_size = 0;
    int other_skeleton_size = 0;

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

    pack = load_file(MOTION_PATH, &pack_size);
    skeleton = load_file(SKELETON_PATH, &skeleton_size);
    other_pack = load_file(OTHER_MOTION_PATH, &other_pack_size);
    other_skeleton = load_file(OTHER_SKELETON_PATH, &other_skeleton_size);
    if (!pack || !skeleton || !other_pack || !other_skeleton)
        return 1;

    test_pack(pack, pack_size);
    test_curve(pack, pack_size);
    test_skeleton(pack, pack_size, skeleton, skeleton_size, 1);
    test_pack(other_pack, other_pack_size);
    test_curve(other_pack, other_pack_size);
    test_skeleton(other_pack, other_pack_size, other_skeleton, other_skeleton_size, 0);
    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
