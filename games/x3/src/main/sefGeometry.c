#include "common.h"
#include "shared.h"
#include <string.h>
#include "main/sefGeometry.h"
#include "main/sefEffectRuntime.h"
#include "main/xenoActor.h"
#include "main/xgl_2.h"
#include "main/m_math.h"
#include "main/vu0_matrix.h"
#include "main/vu0_rotate.h"
#include "main/sv_get_image_item.h"
#include "vu0_macro.h"
#include "quadword.h"
#include "main/sefEffectTable.h"

/* Effect geometry: the points and matrices of the effect kinds, the random generator and noise table, the light points
 * lent to actors, the group timers and centres, and the effect flag word.
 *
 * For the port the vector unit statements are plain C on the vector library, operation by operation in the original
 * order. The views the original read through fixed offsets are gone: the request key block is SefLinkedContext, the
 * kind tables are SefEntry, the part a point is placed on is SefPoint, the line is SefLineData and the slots of the
 * direction table are matrices. The current matrix the emission shapes rotate is x3_vu0CurrentMatrix of
 * main/vu0_matrix.h, where the original kept it in vector registers. */

/* Functions of other files of the effect system. */
SefEntry *x3_sefFindEntryById(const struct XenoActor *key);
f32 x3_sefGetEntryScale(const struct XenoActor *id);
SefEffectRecord *x3_sefGetScheduler(void);
float x3_xglSin(float angle);
float x3_xglCos(float angle);
struct XglCamera *x3_xglStudioGetActiveCamera(void);
void x3_vu0DirectionToAngles(Vector4 *angles, Vector4 *direction, int unusedArg2, int unusedArg3);
Vector4 *x3_vu0QuaternionRotateAboutX(Vector4 *outVector, Vector4 *inputVector, float angle);
AlignedVector4 *x3_quaternionFromAngleY(AlignedVector4 *quaternion, f32 angle);
void *x3_rotationMatrixToQuaternion(void *quaternion, void *rotationMatrix);
void x3_pxySetFieldMode(s32 mode);
void x3_pxyEnableFlag80000(void);

/* The functions of this file that other files call. */
void x3_sefMemFillWords(void *fillMemory, int fillPattern, int fillByteLength);
void x3_sefMemZero(void *zeroedMemory, int byteLength);
void x3_sefNoiseInit(void);
f32 x3_sefRandf(void);
f32 x3_sefNoiseNext(void);
void x3_sefNoiseNextVector(Vector4 *pos);
void x3_sefMergeMatrixPos(Matrix4 *destinationMatrix, Matrix4 *matrix, const Vector4 *position);
void x3_sefApplyMatrixVector(Vector4 *transformedVector, Matrix4 *matrix, Vector4 *vector);
int x3_sefCopyRecordSlotVector(Vector4 *destinationVector, const struct XenoActor *key, int vectorSlot);
void x3_sefGetSourceMatrix(void *matrix, int kindBits);
s32 x3_sefGetBattlePoint(AlignedVector4 *dest, s32 index, s32 kind);
int x3_sefCopyBattleObjectSlot(AlignedVector4 *outVector, int index, int kind);
void x3_sefCopyKindTableMatrix(Matrix4 *dest, int matrixIndex, int kind);
Matrix4 *x3_sefResolveKindPoint(Vector4 *dest, const Vector4 *sourcePoint, int kind);
void x3_sefTransformPartPoint(SefPoint *placement, Vector4 *resultPoint, int transformMode,
                              const Vector4 *offsetVector);
s32 x3_sefFindSearchKey(const SefSearchOwner *owner, s32 key);
void x3_sefGetCubePosBtm(Vector4 *pos, const Vector4 *extent);
void x3_sefGetCubePosTop(Vector4 *pos, const Vector4 *extent);
void x3_sefGetCubePosCenter(Vector4 *destinationPoint, const Vector4 *scale);
void x3_sefGetCirclePos(Vector4 *pos, f32 radius);
void x3_sefRandomDirection(Vector4 *vector, float scale);
void x3_sefSetUnitDirectionScaled(Vector4 *vector, float x, float y, float z, float scale);
void x3_sefTransformByKindMatrix(AlignedVector4 *dest, AlignedVector4 *vector, s32 k);
void x3_sefGetEmissionOffset(Vector4 *dest, const Vector4 *params, const Vector4 *source, s32 k);
short x3_sefSelectRunThreshold(SefTrackKey16 *keys);
void x3_sefBuildKindPairFrame(Matrix4 *dest, Vector4 *pointAOut, Vector4 *pointBOut, int kindA, int kindB);
void x3_sefCopyMatrixMidpoint(Matrix4 *destination, const Matrix4 *source, const Vector4 *reference,
                              const Vector4 *point);
void x3_sefGetKindDistanceOffset(Vector4 *dest, const Vector4 *source, unsigned int kind, int pointKindA,
                                 int pointKindB);
int x3_sefEffectFlagTest(int mask);
void x3_sefEffectFlagSet(int mask);
void x3_sefEffectFlagClear(int mask);

/* The LCG of the seed: multiplier 0xF82D and increment 0x303B. The high 15 bits (SEF_RAND_MASK) are the sample. */
#define SEF_RAND_MULTIPLIER 0xF82Du
#define SEF_RAND_INCREMENT 0x303Bu
#define SEF_RAND_MASK 0x7FFF
#define SEF_NOISE_SCALE 32768.0f

/* 1024 uniform noise samples in [-0.5, 0.5) with a read index. sefNoiseInit fills three floats more (1027 samples). */
typedef struct SefNoiseTable {
    f32 samples[1024];
    unsigned char unmodeled_1000[12];
    int sampleCursor;
} SefNoiseTable;

extern unsigned int x3_sefRandSeed;
extern int x3_sefNoiseReady;
extern SefNoiseTable x3_sefNoiseTable;
extern unsigned int x3_sefRandVectorSeeds[4];
extern unsigned int x3_sefRandVectorIncrements[4];
extern s32 x3_sefVectorMode;
extern SefPoint *x3_gSefLinkedMotionObject;
extern const Vector4 x3_sefDefaultPoint;
extern SefEffectRecord *x3_sefCurrentEffectRecord;
extern int x3_gSefPartTransformMode;
extern int x3_sefEffectRecordCount;
extern SefCameraMatrixBlock x3_sefCameraMatrixBlock;
extern SefEntryTableShort x3_sefEffectEntryTable;
extern Matrix4 x3_sefScratchMatrix;
extern Matrix4 x3_sefCameraMatrix[1];
extern Vector4 x3_gSefDepthOffsetVector;
/* Selects the direction matrix of the request key block in place of the kind 512 matrix (gSefSecondaryMatrixSelect).
 * Nothing in the game code writes it. */
extern short x3_gSefSecondaryMatrixSelect[6];

/* The camera block of the effects (sefCameraMatrixBlock): its first matrix is the camera's travel matrix. */
#define SEF_CAMERA_BLOCK_MATRIX ((Matrix4 *)(void *)&x3_sefCameraMatrixBlock.m0)

/* Stores value into each of the size / 4 words starting at dest. */
void x3_sefMemFillWords(void *fillMemory, int fillPattern, int fillByteLength) {
    int *wordCursor;
    int wordsLeft;

    wordCursor = fillMemory;
    wordsLeft = fillByteLength >> 2;
    if (wordsLeft > 0) {
        do {
            wordsLeft -= 1;
            *wordCursor = fillPattern;
            wordCursor += 1;
        } while (wordsLeft != 0);
    }
}

/* Clears size bytes at dest in 16-byte blocks, then the remaining whole words (a trailing 1..3 bytes stay). */
void x3_sefMemZero(void *zeroedMemory, int byteLength) {
    unsigned char *blocks = zeroedMemory;
    int blockCount = byteLength >> 4;
    int wordCount = (byteLength & 0xf) >> 2;
    unsigned char *tailBlock = blocks + blockCount * 16;
    int i;

    for (i = 0; i < blockCount; i++) {
        memset(blocks + i * 16, 0, 16);
    }
    for (i = 0; i < wordCount; i++) {
        memset(tailBlock + i * 4, 0, 4);
    }
}

/* Fills the noise table once with uniform samples in [-0.5, 0.5) and resets its read index to zero. */
void x3_sefNoiseInit(void) {
    f32 sample;
    f32 *cursor;
    int i;

    if (x3_sefNoiseReady == 0) {
        x3_sefNoiseReady = 1;
        x3_MMathRandomSeed(0);
        x3_sefNoiseTable.sampleCursor = 0;
        cursor = x3_sefNoiseTable.samples;
        for (i = 0; i < 1027; i++) {
            sample = x3_MMathMakeRandom() - 0.5f;
            *cursor = sample;
            cursor++;
        }
    }
}

/* Random float in [0, 1): one LCG step, the high 15 bits scaled by 2^-15. */
f32 x3_sefRandf(void) {
    int bits;

    x3_sefRandSeed = x3_sefRandSeed * SEF_RAND_MULTIPLIER + SEF_RAND_INCREMENT;
    bits = (x3_sefRandSeed >> 16) & SEF_RAND_MASK;
    return bits * (1.0f / 32768.0f);
}

/* Returns the next noise sample and advances the read index of the noise table. */
f32 x3_sefNoiseNext(void) {
    int sampleIndex = x3_sefNoiseTable.sampleCursor;

    x3_sefNoiseTable.sampleCursor = (sampleIndex + 1) & 0x3FF;
    return x3_sefNoiseTable.samples[sampleIndex];
}

/* Random float in [0.75, 1): one LCG step of sefRandSeed, the high 15 bits scaled by 2^-15, times 0.25, plus 0.75. */
f32 x3_sefRandfUpperQuarter(void) {
    unsigned int nextSeed;

    nextSeed = x3_sefRandSeed * SEF_RAND_MULTIPLIER + SEF_RAND_INCREMENT;
    x3_sefRandSeed = nextSeed;
    return (int)((nextSeed >> 16) & SEF_RAND_MASK) * 3.0517578125e-05f * 0.25f + 0.75f;
}

/* Random angle in [0, 2*pi): the same LCG step as sefRandf, scaled by 2^-15 and then by 2*pi. */
f32 x3_sefRandAngle(void) {
    int bits;

    x3_sefRandSeed = x3_sefRandSeed * SEF_RAND_MULTIPLIER + SEF_RAND_INCREMENT;
    bits = (x3_sefRandSeed >> 16) & 0x7FFF;
    return bits * (1.0f / 32768.0f) * 6.28318531f;
}

/* Random vector: steps the x, y and z seeds of the vector LCG (times 0xF82D, then all four lanes plus the increments in
 * one step), keeps the high 15 bits of each lane (only bit 0 in w) and converts them to floats in out. */
void x3_sefRandVector(Vector4 *randomVector) {
    static const unsigned int mask[4] = {0x7FFF, 0x7FFF, 0x7FFF, 1};
    unsigned int *laneSeeds;
    float lanes[4];
    int lane;

    laneSeeds = x3_sefRandVectorSeeds;
    laneSeeds[0] *= 0xF82D;
    laneSeeds[1] *= 0xF82D;
    laneSeeds[2] *= 0xF82D;
    for (lane = 0; lane < 4; lane++) {
        laneSeeds[lane] += x3_sefRandVectorIncrements[lane];
        lanes[lane] = (float)(int)((laneSeeds[lane] >> 16) & mask[lane]);
    }
    randomVector->x = lanes[0];
    randomVector->y = lanes[1];
    randomVector->z = lanes[2];
    randomVector->w = lanes[3];
}

/* Three random coordinates in [-0.5, 0.5), drawn in x, y, z order, and w is set to 1. */
void x3_sefNoiseNextVector(Vector4 *pos) {
    pos->x = x3_MMathMakeRandom() - 0.5f;
    pos->y = x3_MMathMakeRandom() - 0.5f;
    pos->z = x3_MMathMakeRandom() - 0.5f;
    pos->w = 1.0f;
}

/* Writes the position transformed by the matrix into dest (the position's translation merged into the matrix). */
void x3_sefMergeMatrixPos(Matrix4 *destinationMatrix, Matrix4 *matrix, const Vector4 *position) {
    QuadwordMergeMatrixPosition(destinationMatrix, matrix, position);
}

/* True when x, y or z of a vector has a bit set (the original tested the low doubleword and the word of z). */
static inline int sefVectorXyzNonZero(const Vector4 *vector) {
    unsigned int words[3];

    memcpy(words, vector, sizeof(words));
    return (words[0] | words[1] | words[2]) != 0;
}

/* Builds the effect matrix in out (the work area when out is null): the identity rows of MMathUnitMatrix are copied
 * first, then a nonzero translation becomes row 3, a nonzero rotation is applied, and a scale that is not all ones.
 * Returns how many of the three steps ran. */
int x3_sefBuildEffectMatrix(const Vector4 *rotation, const Vector4 *translation, const Vector4 *scale,
                            Matrix4 *effectMatrix) {
    Matrix4 *destMatrix;
    int stepsRun;

    destMatrix = effectMatrix;
    if (destMatrix == 0) {
        destMatrix = &SEF_SCRATCHPAD(Matrix4, 0x0);
    }
    stepsRun = 0;
    Vu0CopyUnitMatrix(destMatrix, &x3_MMathUnitMatrix);
    if (sefVectorXyzNonZero(translation)) {
        QuadwordCopyT0((*destMatrix)[3], translation);
        stepsRun = 1;
    }
    if (sefVectorXyzNonZero(rotation)) {
        x3_MMathRotateMatrixZYX(destMatrix, destMatrix, rotation);
        stepsRun++;
    }
    if (scale != 0 && !(scale->x == 1.0f && scale->y == 1.0f && scale->z == 1.0f)) {
        x3_MMathScaleMatrix(destMatrix, destMatrix, scale);
        stepsRun++;
    }
    return stepsRun;
}

/* Writes the camera's travel matrix with the default point merged in (into sefCameraMatrix when destMatrix is null). */
void x3_sefGetCameraPos(Matrix4 *destMatrix) {
    struct XglCamera *camera = x3_xglStudioGetActiveCamera();

    if (destMatrix == 0) {
        destMatrix = x3_sefCameraMatrix;
    }
    x3_sefMergeMatrixPos(destMatrix, &camera->travel.transform.rows, &x3_sefDefaultPoint);
}

/* destination = rows 0..2 of matrix times x, y, z of vector, plus (0, 0, 0, 1) times its w (row 3 of the matrix is
 * not read). */
void x3_sefApplyMatrixVector(Vector4 *transformedVector, Matrix4 *matrix, Vector4 *vector) {
    Matrix4 rows;

    memcpy(rows, *matrix, sizeof(Vector4) * 3);
    zgs_vec_set_row(rows, 3, zgs_vec_origin());
    *transformedVector = zgs_vec_apply(rows, *vector);
}

/* Copies one 16-byte vector. */
static inline void sefCopyQuadword(void *destVector, const void *sourceVector) {
    QuadwordCopy(destVector, sourceVector);
}

/* Copies the vector of slot of the entry of the actor key into *destination when that slot's flag byte is set, and
 * returns bit 0 of the flag byte (0 without an entry). */
int x3_sefCopyRecordSlotVector(Vector4 *destinationVector, const struct XenoActor *key, int vectorSlot) {
    SefEntry *foundEntry = x3_sefFindEntryById(key);

    if (foundEntry == 0) {
        return 0;
    }
    if (foundEntry->slotFlags[vectorSlot] != 0) {
        sefCopyQuadword(destinationVector, &foundEntry->slotVectors[vectorSlot]);
    }
    return foundEntry->slotFlags[vectorSlot] & 1;
}

/* Returns bit 0 of flag byte linkIndex of the entry of the request's source (the kind 1 table), or 0 without one. */
int x3_sefGetLinkedFlag(int linkedFlagIndex) {
    SefLinkedContext *linkedContext = x3_sefGetRequestKeys();
    SefEntry *entry = linkedContext->objectTable;

    if (entry == 0) {
        return 0;
    }
    return entry->slotFlags[linkedFlagIndex] & 1;
}

/* Direction from `from` to `to` as a quaternion in outVector (returns 1). When the two points coincide, outVector
 * gets (0, 0, 0, 1) instead (returns 0). */
int x3_sefDirectionToAngles(Vector4 *outVector, const Vector4 *from, const Vector4 *to) {
    AlignedVector4 diff;
    AlignedVector4 angles;
    int result;

    result = 0;
    Vu0SefSubVectorXYZ(&diff, from, to);
    if (!sefVectorXyzNonZero(&diff)) {
        Vu0SetOrigin(outVector);
    } else {
        /* The two argument registers the original left loaded carry nothing the callee reads. */
        x3_vu0DirectionToAngles(&angles, &diff, 0, 0);
        x3_quaternionFromAngleY((AlignedVector4 *)outVector, angles.y);
        x3_vu0QuaternionRotateAboutX(outVector, outVector, angles.x);
        result = 1;
    }
    return result;
}

/* Source matrix for the kind bits: the request's matrices for kinds 256 and 512, the kind tables for the other bits,
 * the unit matrix when no kind bit is set. */
void x3_sefGetSourceMatrix(void *matrix, int kindBits) {
    SefLinkedContext *battle;
    Matrix4 *dest;
    int flags;

    dest = matrix;
    flags = kindBits;
    battle = x3_sefGetRequestKeys();
    if (flags == 256) {
        QuadwordCopyMatrix(dest, battle->kind256Matrix);
    } else if ((flags & 0x100) != 0) {
        x3_sefCopyKindTableMatrix(dest, flags - 257, 1);
    } else if (flags == 512) {
        QuadwordCopyMatrix(dest, battle->kind512Matrix);
    } else if ((flags & 0x200) != 0) {
        x3_sefCopyKindTableMatrix(dest, flags - 513, 0);
    } else if ((flags & 0x400) != 0) {
        x3_sefCopyKindTableMatrix(dest, flags - 1025, 2);
    } else if ((flags & 0x800) != 0) {
        if (battle->actors[1] == 0 && battle->actors[0] != 0) {
            x3_sefCopyKindTableMatrix(dest, flags - 2049, 2);
        } else {
            x3_sefCopyKindTableMatrix(dest, flags - 2049, 3);
        }
    } else if ((flags & 0x1000) != 0) {
        x3_sefCopyKindTableMatrix(dest, flags - 4097, 4);
    } else {
        Vu0CopyUnitMatrix(dest, &x3_MMathUnitMatrix);
    }
}

/* Builds the source matrix for the kind bits and converts it to a quaternion in transformedOutput. */
void x3_sefApplySourceMatrix(void *transformedOutput, int kindBits) {
    Matrix4 matrix;

    x3_sefGetSourceMatrix(matrix, kindBits);
    x3_rotationMatrixToQuaternion(transformedOutput, matrix);
}

/* The entry of a point kind among the request's tables: kinds 1, 0, 2, 3, 4 and 6 select the source's entry, then the
 * target's and those of the four children. Null for another kind. */
static SefEntry *sefKindEntry(const SefLinkedContext *battle, int kind) {
    switch (kind) {
    case 1: return battle->objectTable;
    case 0: return battle->kindTables[0];
    case 2: return battle->kindTables[1];
    case 3: return battle->kindTables[2];
    case 4: return battle->kindTables[3];
    case 6: return battle->kindTables[4];
    default: return 0;
    }
}

/* Battle point lookup by kind: slot vector index of the entry of the kind, its flag byte marked with 0x80 first when it
 * is clear (kind 1 also takes the y of the request block when that is set). Returns the flag bit, 0 when the point is
 * missing. */
s32 x3_sefGetBattlePoint(AlignedVector4 *dest, s32 index, s32 kind) {
    SefLinkedContext *battle = x3_sefGetRequestKeys();
    SefEntry *entry = sefKindEntry(battle, kind);

    if (entry == 0) {
        return 0;
    }
    if (entry->slotFlags[index] == 0) {
        entry->slotFlags[index] = -128;
    }
    sefCopyQuadword(dest, &entry->slotVectors[index]);
    if (kind == 1 && battle->kind1VectorY != 0.0f) {
        dest->y = battle->kind1VectorY;
    }
    return entry->slotFlags[index] & 1;
}

/* Copies kind vector index of the entry selected by kind (1, 0, 2 or 3) into outVector and returns its flag bit.
 * Returns 0 when kind selects no table or the table is missing. */
int x3_sefCopyBattleObjectSlot(AlignedVector4 *outVector, int index, int kind) {
    SefLinkedContext *battle = x3_sefGetRequestKeys();
    SefEntry *table;

    if (kind == 1) {
        table = battle->objectTable;
    } else if (kind == 0) {
        table = battle->kindTables[0];
    } else if (kind == 2) {
        table = battle->kindTables[1];
    } else if (kind == 3) {
        table = battle->kindTables[2];
    } else {
        return 0;
    }
    if (table != 0) {
        sefCopyQuadword(outVector, &table->localPoints[index]);
        return table->slotFlags[index] & 1;
    }
    return 0;
}

/* Copies matrix matrixIndex of the entry selected by kind into dest. Kinds 1 and 0 write nothing when their entry is
 * missing. The other kinds, and any unlisted kind, copy the unit matrix. */
void x3_sefCopyKindTableMatrix(Matrix4 *dest, int matrixIndex, int kind) {
    SefLinkedContext *linkedContext = x3_sefGetRequestKeys();
    SefEntry *table;

    if (kind == 1 || kind == 0) {
        table = sefKindEntry(linkedContext, kind);
        if (table == 0) {
            return;
        }
        QuadwordCopyMatrix(dest, table->matrices[matrixIndex]);
        return;
    }
    table = sefKindEntry(linkedContext, kind);
    if (table != 0) {
        QuadwordCopyMatrix(dest, table->matrices[matrixIndex]);
        return;
    }
    Vu0CopyUnitMatrix(dest, &x3_MMathUnitMatrix);
}

/* A slot of the direction table as a matrix (sefGetActiveTableSlot), null when the slot is not in use. */
static inline Matrix4 *sefTableMatrix(int index) {
    return (Matrix4 *)x3_sefGetActiveTableSlot(index);
}

/* Reports a slot of the direction table that a record names and that is no longer in use. */
static int sefTableSlotsMissing(const Matrix4 *a, const Matrix4 *b) {
    if (a != 0 && b != 0) {
        return 0;
    }
    /* B39: a record names a slot of the direction table that is no longer in use, and the original read
     * the matrix through a null pointer. The port leaves the point at the origin. */
    return 1;
}

/* The matrix index bytes of the current record (+0x144 to +0x149), negative when the record has none. */
#define SEF_RECORD_BYTE(index) (x3_sefCurrentEffectRecord->bytes144[(index)])

/* Resolves the point of kind into dest, reading the source point when one is given: camera, part, battle-matrix or
 * table point, selected by the kind range. Returns the matrix to apply later, or 0 when dest is already final. */
Matrix4 *x3_sefResolveKindPoint(Vector4 *dest, const Vector4 *sourcePoint, int kind) {
    Vector4 flatOffset;
    Vector4 shiftedOffset;
    Vector4 shiftedOffset2;
    SefLinkedContext *battle;
    Matrix4 *matrixBlock;
    Matrix4 *entryBlock;
    Matrix4 *entryBlock2;
    Matrix4 *entryBlock3;
    const Vector4 *attachOffset;
    int vectorMode;
    int useScale;
    int hasSourcePoint;
    int index;
    int keepSourceY;
    float length;

    matrixBlock = 0;
    useScale = 0;
    battle = x3_sefGetRequestKeys();
    vectorMode = x3_sefVectorMode;
    if (sourcePoint != 0) {
        hasSourcePoint = sefVectorXyzNonZero(sourcePoint);
    } else {
        hasSourcePoint = 0;
    }
    Vu0SetOrigin(dest);
    if (kind == 1 || kind == 4 || kind == 5 || kind == 6) {
        if (sourcePoint == 0) {
            sourcePoint = &x3_sefDefaultPoint;
        }
        flatOffset = *sourcePoint;
        flatOffset.y = 0.0f;
        x3_sefApplyMatrixVector(dest, SEF_CAMERA_BLOCK_MATRIX, &flatOffset);
        dest->y = sourcePoint->y;
        Vu0AddVectorXYZ(dest, dest, (*SEF_CAMERA_BLOCK_MATRIX)[3]);
        return 0;
    }
    if (kind == 2) {
        struct XglCamera *camera = x3_xglStudioGetActiveCamera();

        if (sourcePoint == 0) {
            sourcePoint = &x3_sefDefaultPoint;
        }
        x3_sefApplyMatrixVector(dest, &camera->travel.transform.rows, (Vector4 *)sourcePoint);
        Vu0AddVectorXYZ(dest, dest, camera->travel.transform.rows[3]);
        return 0;
    }
    if (kind < 9) {
        if (hasSourcePoint != 0) {
            *dest = *sourcePoint;
        }
        return 0;
    }
    if ((kind == 59 && (index = SEF_RECORD_BYTE(0)) >= 0) || (kind == 61 && (index = SEF_RECORD_BYTE(1)) >= 0)) {
        if (vectorMode == 0) {
            matrixBlock = sefTableMatrix(index);
            useScale = 1;
        }
    } else if (kind == 62 && SEF_RECORD_BYTE(3) >= 0) {
        if (vectorMode != 0) {
            entryBlock = sefTableMatrix(SEF_RECORD_BYTE(5));
            if (sefTableSlotsMissing(entryBlock, entryBlock)) {
                return 0;
            }
            *dest = zgs_vec_row(*entryBlock, 0);
        } else {
            entryBlock = sefTableMatrix(SEF_RECORD_BYTE(3));
            entryBlock2 = sefTableMatrix(SEF_RECORD_BYTE(0));
            if (sefTableSlotsMissing(entryBlock, entryBlock2)) {
                return 0;
            }
            *dest = zgs_vec_row(*entryBlock, 3);
            x3_sefMergeMatrixPos(&x3_sefScratchMatrix, entryBlock2, dest);
            matrixBlock = &x3_sefScratchMatrix;
        }
    } else if (kind == 63 && SEF_RECORD_BYTE(4) >= 0) {
        if (x3_sefVectorMode == -1) {
            entryBlock = sefTableMatrix(SEF_RECORD_BYTE(1));
            entryBlock2 = sefTableMatrix(SEF_RECORD_BYTE(4));
            if (sefTableSlotsMissing(entryBlock, entryBlock2)) {
                return 0;
            }
            length = x3_MMathCalcLength((const Vector4 *)(*entryBlock)[0]);
            *dest = zgs_vec_row(*entryBlock2, 3);
            x3_MMathScaleMatrixRotS(&x3_sefScratchMatrix, entryBlock, zgs_console_div(1.0f, length));
            x3_sefMergeMatrixPos(&x3_sefScratchMatrix, &x3_sefScratchMatrix, dest);
            matrixBlock = &x3_sefScratchMatrix;
        } else if (vectorMode != 0) {
            entryBlock = sefTableMatrix(SEF_RECORD_BYTE(5));
            if (sefTableSlotsMissing(entryBlock, entryBlock)) {
                return 0;
            }
            *dest = zgs_vec_row(*entryBlock, 1);
        } else {
            entryBlock = sefTableMatrix(SEF_RECORD_BYTE(4));
            entryBlock2 = sefTableMatrix(SEF_RECORD_BYTE(1));
            if (sefTableSlotsMissing(entryBlock, entryBlock2)) {
                return 0;
            }
            *dest = zgs_vec_row(*entryBlock, 3);
            x3_sefMergeMatrixPos(&x3_sefScratchMatrix, entryBlock2, dest);
            matrixBlock = &x3_sefScratchMatrix;
        }
    } else if ((kind == 64 || kind == 65) && SEF_RECORD_BYTE(2) >= 0 && SEF_RECORD_BYTE(5) >= 0) {
        entryBlock = sefTableMatrix(SEF_RECORD_BYTE(5));
        entryBlock2 = sefTableMatrix(SEF_RECORD_BYTE(2));
        entryBlock3 = sefTableMatrix(SEF_RECORD_BYTE(4));
        if (sefTableSlotsMissing(entryBlock, entryBlock2) || sefTableSlotsMissing(entryBlock3, entryBlock3)) {
            return 0;
        }
        attachOffset = (const Vector4 *)(*entryBlock)[2];
        if (sourcePoint != 0) {
            Vu0AddVectorXYZ(&shiftedOffset, sourcePoint, attachOffset);
        } else {
            shiftedOffset = *attachOffset;
        }
        *dest = zgs_vec_row(*entryBlock3, 3);
        x3_sefMergeMatrixPos(&x3_sefScratchMatrix, entryBlock2, dest);
        x3_MMathApplyMatrix(dest, &x3_sefScratchMatrix, &shiftedOffset);
        if (kind == 65) {
            if (sourcePoint != 0) {
                dest->y = sourcePoint->y;
            } else {
                dest->y = 0.0f;
            }
        }
        return &x3_sefScratchMatrix;
    } else if (kind == 256) {
        if (battle->source != 0 && vectorMode == 0) {
            matrixBlock = &battle->kind256Matrix;
            useScale = 1;
        }
    } else if (kind == 323) {
        if (battle->source != 0 && vectorMode == 0) {
            QuadwordCopyMatrix(&x3_sefScratchMatrix, battle->kind256Matrix);
            if (sourcePoint != 0) {
                x3_sefScratchMatrix[3][1] = sourcePoint->y;
            } else {
                x3_sefScratchMatrix[3][1] = 0.0f;
            }
            matrixBlock = &x3_sefScratchMatrix;
            useScale = 1;
        }
    } else if (kind == 512) {
        if (battle->target != 0) {
            matrixBlock = x3_gSefSecondaryMatrixSelect[0] != 0 ? &battle->directionMatrix : &battle->kind512Matrix;
        }
    } else if (kind & 0x100) {
        keepSourceY = 0;
        if (kind == 324) {
            keepSourceY = 1;
            kind = 260;
        }
        if (vectorMode != 0) {
            x3_sefCopyBattleObjectSlot((AlignedVector4 *)dest, kind - 257, 1);
            if (keepSourceY) {
                if (sourcePoint != 0) {
                    dest->y = sourcePoint->y;
                } else {
                    dest->y = 0.0f;
                }
            }
        } else {
            x3_sefGetBattlePoint(dest, kind - 257, 1);
            if (keepSourceY) {
                if (sourcePoint != 0) {
                    dest->y = sourcePoint->y;
                } else {
                    dest->y = 0.0f;
                }
                useScale = 1;
            }
            x3_sefMergeMatrixPos(&x3_sefScratchMatrix, &battle->kind256Matrix, dest);
            matrixBlock = &x3_sefScratchMatrix;
        }
    } else if (kind & 0x200) {
        if (kind == 577 || kind == 578) {
            if (sourcePoint != 0) {
                Vu0AddVectorXYZ(&shiftedOffset2, sourcePoint, &x3_gSefDepthOffsetVector);
            } else {
                shiftedOffset2 = x3_gSefDepthOffsetVector;
            }
            x3_sefGetBattlePoint(dest, 3, 0);
            x3_sefMergeMatrixPos(&x3_sefScratchMatrix, &battle->directionMatrix, dest);
            x3_MMathApplyMatrix(dest, &x3_sefScratchMatrix, &shiftedOffset2);
            if (kind == 578) {
                if (sourcePoint != 0) {
                    dest->y = sourcePoint->y;
                } else {
                    dest->y = 0.0f;
                }
            }
            return &x3_sefScratchMatrix;
        }
        if (kind == 579) {
            if (battle->target != 0) {
                QuadwordCopyMatrix(&x3_sefScratchMatrix, battle->kind512Matrix);
                if (sourcePoint != 0) {
                    x3_sefScratchMatrix[3][1] = sourcePoint->y;
                } else {
                    x3_sefScratchMatrix[3][1] = 0.0f;
                }
            }
        } else {
            x3_sefGetBattlePoint(dest, kind - 513, 0);
            if (x3_gSefSecondaryMatrixSelect[0] != 0) {
                x3_sefMergeMatrixPos(&x3_sefScratchMatrix, &battle->directionMatrix, dest);
            } else {
                x3_sefMergeMatrixPos(&x3_sefScratchMatrix, &battle->kind512Matrix, dest);
            }
        }
        matrixBlock = &x3_sefScratchMatrix;
    } else if (kind & 0x400) {
        if (vectorMode != 0) {
            x3_sefCopyBattleObjectSlot((AlignedVector4 *)dest, kind - 1025, 2);
            if (kind != 0) {
                vectorMode = 0;
            }
        } else {
            x3_sefGetBattlePoint(dest, kind - 1025, 2);
            x3_sefMergeMatrixPos(&x3_sefScratchMatrix, &battle->actorMatrices[0], dest);
            matrixBlock = &x3_sefScratchMatrix;
        }
    } else if (kind & 0x800) {
        if (vectorMode != 0) {
            x3_sefCopyBattleObjectSlot((AlignedVector4 *)dest, kind - 2049, 3);
        } else {
            if (battle->actors[1] == 0 && battle->actors[0] != 0) {
                x3_sefGetBattlePoint(dest, kind - 2049, 2);
            } else {
                x3_sefGetBattlePoint(dest, kind - 2049, 3);
            }
            x3_sefMergeMatrixPos(&x3_sefScratchMatrix, &battle->actorMatrices[1], dest);
            matrixBlock = &x3_sefScratchMatrix;
        }
    } else if (kind & 0x1000) {
        if (vectorMode != 0) {
            x3_sefCopyBattleObjectSlot((AlignedVector4 *)dest, kind - 4097, 4);
        } else {
            x3_sefGetBattlePoint(dest, kind - 4097, 4);
            x3_sefMergeMatrixPos(&x3_sefScratchMatrix, &battle->actorMatrices[2], dest);
            matrixBlock = &x3_sefScratchMatrix;
        }
    } else if (kind == 16) {
        if (x3_gSefLinkedMotionObject != 0) {
            *dest = x3_gSefLinkedMotionObject->position;
        }
    } else if (kind == 17) {
        if (x3_gSefLinkedMotionObject != 0) {
            x3_sefTransformPartPoint(x3_gSefLinkedMotionObject, dest, x3_gSefPartTransformMode, sourcePoint);
            return 0;
        }
    } else if (kind >= 0x2000) {
        return 0;
    } else if (kind == 32) {
        *dest = x3_sefEffectEntryTable.originVector;
    }
    if (matrixBlock != 0) {
        if (hasSourcePoint != 0) {
            if (useScale != 0 && x3_sefCurrentEffectRecord != 0) {
                Vu0SefMulVectorXYZ(dest, &x3_sefCurrentEffectRecord->scale, sourcePoint);
                x3_MMathApplyMatrix(dest, matrixBlock, dest);
            } else {
                x3_MMathApplyMatrix(dest, matrixBlock, sourcePoint);
            }
        } else {
            *dest = zgs_vec_row(*matrixBlock, 3);
        }
    } else if (hasSourcePoint != 0) {
        Vu0AddVectorXYZ(dest, dest, sourcePoint);
    }
    return matrixBlock;
}

/* Kinds 321 and 322 are passed on as kind 256, and a null source reads sefDefaultPoint. The w component is set to 1.0f.
 */
void x3_sefGetPosition(Vector4 *resultPoint, const Vector4 *sourcePoint, int pointKind) {
    if ((unsigned int)(pointKind - 321) < 2) {
        pointKind = 256;
    }
    if (sourcePoint == 0) {
        sourcePoint = &x3_sefDefaultPoint;
    }
    x3_sefResolveKindPoint(resultPoint, sourcePoint, pointKind);
    resultPoint->w = 1.0f;
}

/* Every row of the current matrix times one lane of scale: row i times lane i. */
static void sefScaleCurrentRows(const Vector4 *scale) {
    const float lanes[4] = {scale->x, scale->y, scale->z, scale->w};
    int row;
    int lane;

    for (row = 0; row < 4; row++) {
        for (lane = 0; lane < 4; lane++) {
            x3_vu0CurrentMatrix[row][lane] = x3_vu0CurrentMatrix[row][lane] * lanes[row];
        }
    }
}

/* The point of a part: the part's matrix (rows 0..2) and position (row 3) become the current matrix. With a mode the
 * rows are scaled by the part's scale and, for a mode >= 0, the part's point goes through them (row 3 takes the
 * result). Mode 0 transforms the point first and scales after. An offset then goes through the current matrix into
 * row 3, which is the result. */
void x3_sefTransformPartPoint(SefPoint *placement, Vector4 *resultPoint, int transformMode,
                              const Vector4 *offsetVector) {
    memcpy(x3_vu0CurrentMatrix, placement->matrix, sizeof(Vector4) * 3);
    zgs_vec_set_row(x3_vu0CurrentMatrix, 3, placement->position);
    if (transformMode != 0) {
        sefScaleCurrentRows(&placement->scale);
        if (transformMode >= 0) {
            x3_vu0TransformPoint(&placement->partValue);
        }
    } else {
        x3_vu0TransformPoint(&placement->partValue);
        sefScaleCurrentRows(&placement->scale);
    }
    if (offsetVector != 0) {
        zgs_vec_set_row(x3_vu0CurrentMatrix, 3, zgs_vec_apply(x3_vu0CurrentMatrix, *offsetVector));
    }
    *resultPoint = zgs_vec_row(x3_vu0CurrentMatrix, 3);
}

/* One entry of the search table of a part's data: its key, then the point of the key at +0x10. */
typedef struct SefSearchEntry {
    s32 key;
    unsigned char unmodeled_04[12];
    Vector4 point; /* +0x10 */
} SefSearchEntry;

/* The search table of a part's data, at the offset its header holds: the entry count, then the entries at +0x10. */
typedef struct SefSearchTable {
    s32 count;
    unsigned char unmodeled_04[12];
    SefSearchEntry entries[];
} SefSearchTable;

static inline const SefSearchTable *sefSearchTable(const SefSearchOwner *owner) {
    return (const SefSearchTable *)((const unsigned char *)owner + owner->tableOffset);
}

/* Part point for kind: the entry of the part's search table found by kind (bit 0x100 or 0x200) applied to dest
 * through the point's matrix, scale and offset. Returns with dest unchanged when the point or the table is missing. */
void x3_sefGetPartKindPoint(Vector4 *dest, const SdvPartRef *partRef, int kind, int applyScale) {
    SefLinkedContext *battle;
    SefPoint *allocator;
    const SefSearchOwner *partData;
    const SefSearchTable *pointTable;
    Matrix4 stackMatrix;
    Vector4 stackVector;
    SefLineData *lineData;
    const Vector4 *keyPoint;
    int index;
    int lineValue;
    int lineKind;
    float scale;

    index = -1;
    battle = x3_sefGetRequestKeys();
    scale = 1.0f;
    allocator = x3_sevGetPtAllocator2(partRef->point);
    partData = partRef->part;
    pointTable = sefSearchTable(partData);
    if (allocator == 0 || pointTable == 0) {
        return;
    }

    if ((kind & 0x100) != 0) {
        index = x3_sefFindSearchKey(partData, kind - 257);
        if (applyScale != 0) {
            scale = x3_sefGetEntryScale(battle->source);
        }
    } else if ((kind & 0x200) != 0) {
        index = x3_sefFindSearchKey(partData, kind - 513);
        if (applyScale != 0) {
            scale = x3_sefGetEntryScale(battle->target);
        }
    }

    if (index >= 0) {
        keyPoint = &pointTable->entries[index].point;
        if ((allocator->flags & 0x20) != 0) {
            Vu0AddVectorXYZ(dest, &allocator->partValue, keyPoint);
            Vu0SefMulVectorXYZ(dest, dest, &allocator->scale);
        } else {
            Vu0SefMulVectorXYZ(dest, keyPoint, &allocator->scale);
            Vu0AddVectorXYZ(dest, dest, &allocator->partValue);
        }
        x3_MMathApplyMatrix(dest, &allocator->matrix, dest);

        if (applyScale != 0 && scale != 1.0f) {
            Vu0SefScaleVectorXYZ(dest, dest, scale);
            dest->x = dest->x + allocator->position.x;
            dest->y =
                dest->y + (allocator->parentPosition.y + (allocator->position.y - allocator->parentPosition.y) * scale);
            dest->z = dest->z + allocator->position.z;
        } else {
            if (((int)((x3_gSbStudioBlock[2] >> 2) & 3)) != 0) {
                lineData = x3_sefGetLineAdr(allocator->lineIndex);
                if ((allocator->flags & 0x8000) != 0) {
                    if (lineData->angleKeys != 0) {
                        lineValue = SEF_KEY_HEADER(lineData->angleKeys, -2);
                    } else {
                        lineValue = 0;
                    }
                    if (lineData->keys[0] != 0) {
                        lineKind = SEF_KEY_HEADER(lineData->keys[0], -2);
                    } else {
                        lineKind = 0;
                    }
                    x3_sefGetSourceMatrix(&stackMatrix, lineValue);
                    x3_sefResolveKindPoint((Vector4 *)stackMatrix[3], 0, lineKind);
                    x3_MMathApplyMatrix(&stackVector, &stackMatrix, &allocator->position);
                    Vu0AddVectorXYZ(dest, dest, &stackVector);
                    dest->w = 1.0f;
                    return;
                }
            }
            Vu0AddVectorXYZ(dest, dest, &allocator->position);
        }
        dest->w = 1.0f;
    } else {
        Vu0AddVectorXYZ(dest, &allocator->position, &allocator->partValue);
    }
}

/* Index of the first entry of the owner's search table whose key equals key, or -1 when there is none. */
s32 x3_sefFindSearchKey(const SefSearchOwner *owner, s32 key) {
    const SefSearchTable *table;
    u32 index;

    table = sefSearchTable(owner);
    for (index = 0; index < (u32)table->count; index++) {
        if (key == table->entries[index].key) {
            return index;
        }
    }
    return -1;
}

/* Random point on the circle of the given radius in the XZ plane, y zero: the seed steps once, the angle is the
 * sampled fraction of a turn. */
void x3_sefGetCirclePos(Vector4 *pos, f32 radius) {
    f32 angle;

    x3_sefRandSeed = x3_sefRandSeed * SEF_RAND_MULTIPLIER + SEF_RAND_INCREMENT;
    angle = (int)((x3_sefRandSeed >> 16) & SEF_RAND_MASK) / SEF_NOISE_SCALE * 6.28318531f;
    Vu0SetOrigin(pos);
    pos->x = x3_xglCos(angle) * radius;
    pos->z = x3_xglSin(angle) * radius;
}

/* Random unit direction in xyz scaled by scale, with w set to 1.0 before the scale. */
void x3_sefRandomDirection(Vector4 *vector, float scale) {
    vector->x = x3_MMathMakeRandom() - 0.5f;
    vector->y = x3_MMathMakeRandom() - 0.5f;
    vector->z = x3_MMathMakeRandom() - 0.5f;
    vector->w = 1.0f;
    Vu0SefScaleVectorXYZ(vector, vector, 32768.0f);
    x3_MMathNormalizeVector2(vector, vector);
    Vu0SefScaleVectorXYZ(vector, vector, scale);
}

/* Unit direction from the three floats x, y and z (w is left as it was), normalized and then scaled by scale in x, y
 * and z. */
void x3_sefSetUnitDirectionScaled(Vector4 *vector, float x, float y, float z, float scale) {
    vector->x = x;
    vector->y = y;
    vector->z = z;
    x3_MMathNormalizeVector2(vector, vector);
    Vu0SefScaleVectorXYZ(vector, vector, scale);
}

/* Random point of the cube [-0.5, 0.5) x [0, 1) x [-0.5, 0.5) scaled by extent: the bottom-aligned cube. */
void x3_sefGetCubePosBtm(Vector4 *pos, const Vector4 *extent) {
    f32 shiftedY;

    x3_sefNoiseNextVector(pos);
    shiftedY = pos->y + 0.5f;
    pos->y = shiftedY;
    Vu0SefMulVectorXYZ(pos, pos, extent);
}

/* The top-aligned cube: sefGetCubePosBtm with y negated. */
void x3_sefGetCubePosTop(Vector4 *pos, const Vector4 *extent) {
    x3_sefGetCubePosBtm(pos, extent);
    pos->y = -pos->y;
}

/* Random point of the centred cube [-0.5, 0.5)^3 scaled by the extent vector. */
void x3_sefGetCubePosCenter(Vector4 *destinationPoint, const Vector4 *scale) {
    x3_sefNoiseNextVector(destinationPoint);
    Vu0SefMulVectorXYZ(destinationPoint, destinationPoint, scale);
}

/* A matrix with rows 0 to 2 from rows and row 3 the default point (0, 0, 0, 1). */
static inline void sefRowsWithDefaultPoint(Matrix4 out, const float (*rows)[4]) {
    memcpy(out, rows, sizeof(Vector4) * 3);
    zgs_vec_set_row(out, 3, x3_sefDefaultPoint);
}

/* Point of kind transformed by the request's matrices (camera, studio camera, kind tables, the effect record
 * when present). Does nothing when dest or src is 0. */
void x3_sefGetMatrixPoint(Vector4 *dest, Vector4 *src, int kind) {
    SefLinkedContext *battle = x3_sefGetRequestKeys();
    int vectorMode = x3_sefVectorMode;
    Matrix4 recordMatrix;
    Matrix4 workMatrix;

    if (dest == 0 || src == 0) {
        return;
    }
    if (kind == 1 || kind == 4 || kind == 5) {
        x3_sefApplyMatrixVector(dest, SEF_CAMERA_BLOCK_MATRIX, src);
        return;
    }
    if (kind == 2) {
        x3_sefApplyMatrixVector(dest, &x3_xglStudioGetActiveCamera()->travel.transform.rows, src);
        return;
    }
    if (kind < 9) {
        *dest = *src;
        return;
    }
    if (kind == 256) {
        SefEffectRecord *effectRecord;

        if (battle->source == 0 || vectorMode != 0) {
            return;
        }
        effectRecord = x3_sefCurrentEffectRecord;
        if (effectRecord != 0) {
            sefRowsWithDefaultPoint(recordMatrix, battle->kind256Matrix);
            /* The scaled point is written to dest, then the matrix is applied to src: the scale only counts when
             * dest and src are the same vector, as in the original. */
            Vu0SefMulVectorXYZ(dest, &effectRecord->scale, src);
            x3_MMathApplyMatrix(dest, &recordMatrix, src);
        } else {
            sefRowsWithDefaultPoint(workMatrix, battle->kind256Matrix);
            x3_MMathApplyMatrix(dest, &workMatrix, src);
        }
        return;
    }
    if (kind & 0x100) {
        if (battle->objectTable == 0) {
            return;
        }
        sefRowsWithDefaultPoint(workMatrix, battle->objectTable->matrices[kind - 257]);
        x3_MMathApplyMatrix(dest, &workMatrix, src);
        return;
    }
    if (kind & 0x200) {
        if (kind == 577 || kind == 578) {
            if (battle->kindTables[0] == 0) {
                return;
            }
            sefRowsWithDefaultPoint(workMatrix, battle->kindTables[0]->matrices[31]);
            x3_MMathApplyMatrix(dest, &workMatrix, src);
            sefRowsWithDefaultPoint(workMatrix, battle->directionMatrix);
            x3_MMathApplyMatrix(dest, &workMatrix, dest);
        } else if (kind == 579) {
            if (battle->target == 0) {
                return;
            }
            sefRowsWithDefaultPoint(workMatrix, battle->kind512Matrix);
            x3_MMathApplyMatrix(dest, &workMatrix, src);
        } else {
            if (battle->kindTables[0] == 0) {
                return;
            }
            sefRowsWithDefaultPoint(workMatrix, battle->kindTables[0]->matrices[31]);
            x3_MMathApplyMatrix(dest, &workMatrix, src);
            if (x3_gSefSecondaryMatrixSelect[0] != 0) {
                sefRowsWithDefaultPoint(workMatrix, battle->directionMatrix);
            } else {
                sefRowsWithDefaultPoint(workMatrix, battle->kind512Matrix);
            }
            x3_MMathApplyMatrix(dest, &workMatrix, dest);
        }
        return;
    }
    if (kind & 0x400) {
        if (battle->kindTables[1] == 0) {
            return;
        }
        /* The original applies the table matrix to dest here, not to src. */
        sefRowsWithDefaultPoint(workMatrix, battle->kindTables[1]->matrices[kind - 1025]);
        x3_MMathApplyMatrix(dest, &workMatrix, dest);
        if (vectorMode == 0) {
            sefRowsWithDefaultPoint(workMatrix, battle->actorMatrices[0]);
            x3_MMathApplyMatrix(dest, &workMatrix, dest);
        }
        return;
    }
    if (kind & 0x800) {
        if (battle->actors[1] == 0) {
            return;
        }
        if (battle->kindTables[2] == 0) {
            /* B39: the second child of the request has no effect entry, and the original read the
             * matrix table through a null pointer. The port leaves dest as it is. */
            return;
        }
        sefRowsWithDefaultPoint(workMatrix, battle->kindTables[2]->matrices[kind - 2049]);
        x3_MMathApplyMatrix(dest, &workMatrix, dest);
        if (vectorMode == 0) {
            sefRowsWithDefaultPoint(workMatrix, battle->actorMatrices[1]);
            x3_MMathApplyMatrix(dest, &workMatrix, dest);
        }
    }
}

/* Transforms vector into dest by the matrix of kind k: the current record's direction table slot first, then the
 * request's kind matrices and kind 0x11. With no matrix the vector is copied. */
void x3_sefTransformByKindMatrix(AlignedVector4 *dest, AlignedVector4 *vector, s32 k) {
    SefLinkedContext *block = x3_sefGetRequestKeys();
    Matrix4 *slot;

    if ((k == 0x3B || k == 0x3E) && SEF_RECORD_BYTE(0) >= 0) {
        slot = sefTableMatrix(SEF_RECORD_BYTE(0));
        if (sefTableSlotsMissing(slot, slot)) {
            return;
        }
        x3_sefApplyMatrixVector(dest, slot, vector);
        return;
    }
    if ((k == 0x3D || k == 0x3F || k == 0x40 || k == 0x41) && SEF_RECORD_BYTE(1) >= 0) {
        slot = sefTableMatrix(SEF_RECORD_BYTE(1));
        if (sefTableSlotsMissing(slot, slot)) {
            return;
        }
        x3_sefApplyMatrixVector(dest, slot, vector);
        return;
    }
    if ((k & 0x200) && block->target != 0) {
        if (x3_gSefSecondaryMatrixSelect[0]) {
            x3_sefApplyMatrixVector(dest, &block->directionMatrix, vector);
        } else {
            x3_sefApplyMatrixVector(dest, &block->kind512Matrix, vector);
        }
        return;
    }
    if ((k & 0x100) && block->source != 0) {
        x3_sefApplyMatrixVector(dest, &block->kind256Matrix, vector);
        return;
    }
    if ((k & 0x400) && block->actors[0] != 0) {
        x3_sefApplyMatrixVector(dest, &block->actorMatrices[0], vector);
        return;
    }
    if ((k & 0x800) && block->actors[1] != 0) {
        x3_sefApplyMatrixVector(dest, &block->actorMatrices[1], vector);
        return;
    }
    if ((k & 0x1000) && block->actors[2] != 0) {
        x3_sefApplyMatrixVector(dest, &block->actorMatrices[2], vector);
        return;
    }
    if (k == 0x11) {
        if (x3_gSefLinkedMotionObject != 0) {
            x3_sefApplyMatrixVector(dest, &x3_gSefLinkedMotionObject->matrix, vector);
            return;
        }
    }
    *dest = *vector;
}

#define SEF_DEG_TO_RAD 0.0174532925f

/* The current matrix = the identity rotated by the x and z angles (degrees) in y and z of angles. */
static void sefRotateCurrentMatrix(const AlignedVector4 *angles) {
    memcpy(x3_vu0CurrentMatrix, x3_vu0IdentityMatrix, sizeof(Vector4) * 3);
    zgs_vec_set_row(x3_vu0CurrentMatrix, 3, zgs_vec_origin());
    if (angles->y != 0.0f) {
        x3_vu0RotateCurrentX(angles->y * SEF_DEG_TO_RAD);
    }
    if (angles->z != 0.0f) {
        x3_vu0RotateCurrentZ(angles->z * SEF_DEG_TO_RAD);
    }
}

/* The current matrix applied to a point, all four lanes. */
static inline void sefApplyCurrentMatrix(AlignedVector4 *dest, const AlignedVector4 *source) {
    *dest = zgs_vec_apply(x3_vu0CurrentMatrix, *source);
}

/* Writes the emission offset dest of particle kind k from the parameters, the source direction and random draws. */
void x3_sefGetEmissionOffset(Vector4 *dest_in, const Vector4 *params_in, const Vector4 *source_in, s32 k) {
    AlignedVector4 out_v;
    AlignedVector4 params_v;
    AlignedVector4 source_v;
    AlignedVector4 *dest = &out_v;
    AlignedVector4 *params = 0;
    AlignedVector4 *source = 0;

    if (params_in != 0) {
        memcpy(&params_v, params_in, sizeof(params_v));
        params = &params_v;
    }
    if (source_in != 0) {
        memcpy(&source_v, source_in, sizeof(source_v));
        source = &source_v;
    }
    Vu0SetOrigin(dest);
    if (k == 0) {
        if (params->x != 0.0f) {
            x3_sefRandomDirection(dest, x3_sefRandf() * params->x);
        }
    } else if (k == 1) {
        if (params->x != 0.0f) {
            x3_sefSetUnitDirectionScaled(dest, x3_sefNoiseNext(), x3_sefRandf(), x3_sefNoiseNext(),
                                         x3_sefRandf() * params->x);
        }
    } else if (k == 2) {
        if (params->x != 0.0f) {
            x3_sefSetUnitDirectionScaled(dest, x3_sefNoiseNext(), -x3_sefRandf(), x3_sefNoiseNext(),
                                         x3_sefRandf() * params->x);
        }
    } else if (k == 3) {
        if (params->x != 0.0f) {
            x3_sefSetUnitDirectionScaled(dest, x3_sefNoiseNext(), x3_sefNoiseNext(), x3_sefRandf(),
                                         x3_sefRandf() * params->x);
        }
    } else if (k == 4) {
        if (params->x != 0.0f) {
            x3_sefSetUnitDirectionScaled(dest, x3_sefNoiseNext(), x3_sefNoiseNext(), -x3_sefRandf(),
                                         x3_sefRandf() * params->x);
        }
    } else if (k == 5) {
        if (params->x != 0.0f) {
            x3_sefSetUnitDirectionScaled(dest, -x3_sefRandf(), x3_sefNoiseNext(), x3_sefNoiseNext(),
                                         x3_sefRandf() * params->x);
        }
    } else if (k == 6) {
        if (params->x != 0.0f) {
            x3_sefSetUnitDirectionScaled(dest, x3_sefRandf(), x3_sefNoiseNext(), x3_sefNoiseNext(),
                                         x3_sefRandf() * params->x);
        }
    } else if (k == 7) {
        dest->x = x3_sefRandf();
        dest->y = x3_sefRandf();
        dest->z = x3_sefRandf();
        x3_MMathNormalizeVector2(dest, dest);
        dest->x *= x3_sefRandf() * params->x;
        dest->y *= x3_sefRandf() * params->y;
        dest->z *= x3_sefRandf() * params->z;
    } else if (k == 0x17) {
        AlignedVector4 unitDir;

        x3_MMathNormalizeVector2(&unitDir, source);
        Vu0SefScaleVectorXYZ(dest, &unitDir, x3_sefRandf() * params->x);
    } else if (k == 0x1A) {
        AlignedVector4 unitDir;

        x3_MMathNormalizeVector2(&unitDir, source);
        Vu0SefScaleVectorXYZ(dest, &unitDir, x3_sefRandf() * params->x);
        if (x3_MMathCalcLengthSquared(source) > x3_MMathCalcLengthSquared(dest)) {
            Vu0AddVectorXYZ(dest, source, dest);
            if (x3_MMathCalcLengthSquared(dest) > params->x * params->x) {
                Vu0SefScaleVectorXYZ(dest, &unitDir, params->x);
            }
        }
    } else if (k == 0x1B) {
        AlignedVector4 unitDir;

        x3_MMathNormalizeVector2(&unitDir, source);
        Vu0SefScaleVectorXYZ(dest, &unitDir, x3_sefRandf() * params->x);
        if (x3_MMathCalcLengthSquared(source) < x3_MMathCalcLengthSquared(dest)) {
            Vu0SubVectorXYZ(dest, dest, source);
            if (x3_MMathCalcLengthSquared(dest) > x3_MMathCalcLengthSquared(source)) {
                Vu0SetOrigin(dest);
            }
        }
    } else if (k == 8) {
        if (params->x != 0.0f) {
            x3_sefRandomDirection(dest, params->x);
        }
    } else if (k == 9) {
        if (params->x != 0.0f) {
            x3_sefSetUnitDirectionScaled(dest, x3_sefNoiseNext(), x3_sefRandf(), x3_sefNoiseNext(), params->x);
        }
    } else if (k == 10) {
        if (params->x != 0.0f) {
            x3_sefSetUnitDirectionScaled(dest, x3_sefNoiseNext(), -x3_sefRandf(), x3_sefNoiseNext(), params->x);
        }
    } else if (k == 11) {
        if (params->x != 0.0f) {
            x3_sefSetUnitDirectionScaled(dest, x3_sefNoiseNext(), x3_sefNoiseNext(), x3_sefRandf(), params->x);
        }
    } else if (k == 12) {
        if (params->x != 0.0f) {
            x3_sefSetUnitDirectionScaled(dest, x3_sefNoiseNext(), x3_sefNoiseNext(), -x3_sefRandf(), params->x);
        }
    } else if (k == 13) {
        if (params->x != 0.0f) {
            x3_sefSetUnitDirectionScaled(dest, -x3_sefRandf(), x3_sefNoiseNext(), x3_sefNoiseNext(), params->x);
        }
    } else if (k == 14) {
        if (params->x != 0.0f) {
            x3_sefSetUnitDirectionScaled(dest, x3_sefRandf(), x3_sefNoiseNext(), x3_sefNoiseNext(), params->x);
        }
    } else if (k == 15) {
        dest->x = x3_sefRandf();
        dest->y = x3_sefRandf();
        dest->z = x3_sefRandf();
        x3_MMathNormalizeVector2(dest, dest);
        dest->x *= params->x;
        dest->y *= params->y;
        dest->z *= params->z;
    } else if (k == 0x18) {
        AlignedVector4 unitDir;

        x3_MMathNormalizeVector2(&unitDir, source);
        Vu0SefScaleVectorXYZ(dest, &unitDir, params->x);
    } else if (k == 0x10) {
        x3_sefGetCubePosCenter(dest, params);
    } else if (k == 0x11) {
        x3_sefGetCubePosTop(dest, params);
    } else if (k == 0x12) {
        x3_sefGetCubePosBtm(dest, params);
    } else if (k == 0x13) {
        AlignedVector4 circlePoint;

        x3_sefGetCirclePos(&circlePoint, params->x);
        sefRotateCurrentMatrix(params);
        sefApplyCurrentMatrix(dest, &circlePoint);
    } else if (k == 0x19) {
        AlignedVector4 unitDir;

        x3_MMathNormalizeVector2(&unitDir, source);
        Vu0SefScaleVectorXYZ(&unitDir, &unitDir, params->x);
        sefRotateCurrentMatrix(params);
        sefApplyCurrentMatrix(dest, &unitDir);
    } else if (k == 0x14) {
        AlignedVector4 cubeCorner;

        cubeCorner.z = cubeCorner.y = cubeCorner.x = params->x * 2.0f;
        cubeCorner.w = 1.0f;
        do {
            x3_sefGetCubePosCenter(dest, &cubeCorner);
        } while (!(x3_MMathCalcLengthSquared(dest) <= params->x * params->x));
        dest->y = x3_sefRandf() * params->y;
    } else if (k == 0x15) {
        AlignedVector4 cubeCorner;

        cubeCorner.z = cubeCorner.y = cubeCorner.x = params->x * 2.0f;
        cubeCorner.w = 1.0f;
        do {
            x3_sefGetCubePosCenter(dest, &cubeCorner);
        } while (!(x3_MMathCalcLengthSquared(dest) <= params->x * params->x));
        dest->y = x3_sefNoiseNext() * params->y;
    }
    memcpy(dest_in, &out_v, sizeof(out_v));
}

/* Returns the short after the time of the first key whose time reaches 4096 (the end key of a vector track holds the
 * kind of the second point there, -1 for none). */
short x3_sefSelectRunThreshold(SefTrackKey16 *keys) {
    short payload;
    s32 index;

    index = 0;
    while (keys[index].key < 4096) {
        index++;
    }
    memcpy(&payload, &keys[index].nextKeyIndex, sizeof(payload));
    return payload;
}

/* Builds the frame dest from the points of kindA and kindB: the first axis is the normalized axis that the kindB
 * lookup returns (when there is one), the second the offset direction, the third their cross product. */
void x3_sefBuildKindPairFrame(Matrix4 *dest, Vector4 *pointAOut, Vector4 *pointBOut, int kindA, int kindB) {
    Vector4 pointA;
    Vector4 pointB;
    Vector4 pointOffset;
    Vector4 unitOffset;
    Matrix4 frame;
    Matrix4 *pointBAxis;

    x3_sefResolveKindPoint(&pointA, 0, kindA);
    pointBAxis = x3_sefResolveKindPoint(&pointB, 0, kindB);
    Vu0SefSubVectorXYZ(&pointOffset, &pointB, &pointA);
    x3_MMathNormalizeVector2(&unitOffset, &pointOffset);
    if (pointBAxis != 0) {
        x3_MMathNormalizeVector2((Vector4 *)frame[0], (const Vector4 *)(*pointBAxis)[0]);
        QuadwordCopyT0(frame[1], &unitOffset);
        x3_MMathVectorCrossProduct((Vector4 *)frame[2], (const Vector4 *)frame[0], (const Vector4 *)frame[1]);
        Vu0SetOrigin(frame[3]);
        frame[0][3] = frame[1][3] = frame[2][3] = 0.0f;
    } else {
        Vu0CopyUnitMatrix(frame, &x3_MMathUnitMatrix);
    }
    if (pointAOut != 0) {
        QuadwordCopyT0(pointAOut, &pointA);
    }
    if (pointBOut != 0) {
        QuadwordCopyT0(pointBOut, &pointB);
    }
    if (dest != 0) {
        QuadwordCopyMatrix(dest, frame);
    }
}

/* Copies source to destination, then writes the midpoint of reference and point into its translation row:
 * row 3 = (point - reference) * 0.5 + reference on x, y and z, w that of point. */
void x3_sefCopyMatrixMidpoint(Matrix4 *destination, const Matrix4 *source, const Vector4 *reference,
                              const Vector4 *point) {
    Vector4 halfOffset;

    QuadwordCopyMatrix(destination, source);
    Vu0SubVectorXYZ(&halfOffset, point, reference);
    Vu0SefScaleVectorXYZ(&halfOffset, &halfOffset, 0.5f);
    Vu0AddVectorXYZ((*destination)[3], &halfOffset, reference);
}

/* Writes the emission offset of kind into dest from source and the distance of the two point kinds: kinds below 16
 * scale all of source by half the distance, the others only y. Kind 20 is emitted as kind 21. */
void x3_sefGetKindDistanceOffset(Vector4 *dest, const Vector4 *source, unsigned int kind, int pointKindA,
                                 int pointKindB) {
    Vector4 pointA;
    Vector4 pointB;
    Vector4 offset;
    float pointDistance;

    x3_sefResolveKindPoint(&pointA, 0, pointKindA);
    x3_sefResolveKindPoint(&pointB, 0, pointKindB);
    if (kind < 16) {
        pointDistance = x3_MMathCalcDist(&pointA, &pointB) * 0.5f;
        offset.x = pointDistance * source->x;
        offset.y = pointDistance * source->y;
        offset.z = pointDistance * source->z;
    } else {
        offset.x = source->x;
        offset.y = x3_MMathCalcDist(&pointA, &pointB) * source->y;
        offset.z = source->z;
        if (kind == 20) {
            kind = 21;
        }
    }
    x3_sefGetEmissionOffset(dest, &offset, 0, kind);
}

/* The point of one of the two emission shapes of a line at time: the volume of the shape (blended from the work area's
 * previous volume before time 1) as an emission offset around the emission point, through the frame of the two kinds
 * of a pair or through the kind matrix of the position track. */
static void sefEvalShapePoint(AlignedVector4 *out, SefLineData *line, float time, SefTrackKey16 *positionKeys,
                              SefTrackKey16 *volumeKeys, const AlignedVector4 *volume, int previousVolumeOffset,
                              const AlignedVector4 *emitPoint) {
    AlignedVector4 interpolated;
    Matrix4 frame;
    AlignedVector4 pointA;
    AlignedVector4 pointB;
    int kind = SEF_KEY_HEADER(volumeKeys, -8);
    int index = x3_sefSelectRunThreshold(positionKeys);

    if (time < 1.0f) {
        x3_MMathLerpKeyPoint(&interpolated, &SEF_SCRATCHPAD(AlignedVector4, previousVolumeOffset), volume, time);
    } else {
        interpolated = *volume;
    }
    if (index >= 0) {
        x3_sefGetKindDistanceOffset(out, &interpolated, kind, SEF_KEY_HEADER(positionKeys, -2), index);
        Vu0AddVectorXYZ(out, emitPoint, out);
        if (!(line->inUse & 1)) {
            x3_sefBuildKindPairFrame(&frame, &pointA, &pointB, SEF_KEY_HEADER(positionKeys, -2), index);
            x3_sefCopyMatrixMidpoint(&frame, &frame, &pointA, &pointB);
            x3_MMathApplyMatrix(out, &frame, out);
        }
    } else {
        x3_sefGetEmissionOffset(out, &interpolated, 0, kind);
        if (x3_sefVectorMode == 0 && !(line->inUse & 0x20000)) {
            x3_sefTransformByKindMatrix(out, out, SEF_KEY_HEADER(positionKeys, -2));
        }
        Vu0AddVectorXYZ(out, emitPoint, out);
    }
}

/* The point of the first shape of a line: the first volume (+0x110) around the emission point (+0x10). */
void x3_sefEvalLinePoint(AlignedVector4 *out, SefLineData *line, float time) {
    sefEvalShapePoint(out, line, time, line->keys[0], line->keys[1], &line->firstVolume, 0x20, &line->emitPoint);
}

/* The point of the second shape: the second volume (+0x130) around the second emission point (+0x30). */
void x3_sefEvalSecondLinePoint(AlignedVector4 *out, SefLineData *line, float time) {
    sefEvalShapePoint(out, line, time, line->keys[2], line->keys[3], &line->secondVolume, 0x30, &line->secondEmitPoint);
}

/* Zeroes the origin, then clears the flags of every entry and the count of its light points. */
void x3_sefResetEntryFlagsAndOrigin(void) {
    SefEntry *effectEntry;
    int i;

    Vu0SetOrigin(&x3_sefEffectEntryTable.originVector);
    for (i = 0; i < x3_sefEffectEntryTable.effectEntryCount; i++) {
        effectEntry = &x3_sefEffectEntryTable.effectEntries[i];
        effectEntry->effectEntryFlags = 0;
        effectEntry->lightPointCount = 0;
    }
}

/* Places the part: the combined matrix of the placement and the camera part transform (its translation first offset
 * by the transform's position when the scale applies), applied to the placement's point when mode >= 0, otherwise the
 * matrix's position row copied to out. Returns the transform's scale when the scale applies, else 1. */
float x3_sefPlacePart(SefPoint *placement, Vector4 *resultPoint, int placeMode) {
    Matrix4 combined;
    float scale = 1.0f;
    AlignedVector4 localTranslation;

    if (x3_gSdvCameraPartTransform.scaled) {
        Vu0SubVectorXYZ(&localTranslation, &placement->position, &x3_gSdvCameraPartTransform.position);
        x3_sefMergeMatrixPos(&combined, &placement->matrix, &localTranslation);
        x3_MMathMulMatrix(&combined, &x3_gSdvCameraPartTransform.matrix, &combined);
        scale = x3_gSdvCameraPartTransform.scale;
    } else {
        x3_sefMergeMatrixPos(&combined, &placement->matrix, &placement->position);
    }
    if (placeMode >= 0) {
        x3_MMathApplyMatrix(resultPoint, &combined, &placement->partValue);
        return scale;
    }
    sefCopyQuadword(resultPoint, combined[3]);
    return scale;
}

/* An actor's light set as the light points read it: the light directions 0 to 6, then their colours. Light slots 3 to
 * 5 carry the effect light points. */
_Static_assert(sizeof(XglLightSet) == sizeof(XenoLight), "the light set of an actor is 0x180 bytes");

static inline XglLightSet *sefActorLights(struct XenoActor *actor) {
    return (XglLightSet *)(void *)&actor->light;
}

/* Bits 2 and 3 of x3_gSbStudioBlock[2]: the scene mode, 0 in battle. */
static inline int sefSceneMode(void) {
    return (int)((x3_gSbStudioBlock[2] >> 2) & 3);
}

/* The entry of the active light set (sefLightSetActiveGet). */
void *x3_sefLightSetActiveGet(void);

/* In scene mode 0 (battle), every active entry with an actor and a kind other than 2 hands its points to the actor's
 * light set: an entry without points clears its handover flag and takes lights 3 to 5 of the active set back, one
 * with points copies lights 3 to 5 of the active set, then fills light slots 3 to 5 with its points, the flagged ones
 * first. */
void x3_sefHandOverLightPoints(void) {
    s32 i;
    s32 j;

    if (sefSceneMode() == 0) {
        for (i = 0; i < x3_sefEffectEntryTable.effectEntryCount; i++) {
            SefEntry *entry = &x3_sefEffectEntryTable.effectEntries[i];

            if (entry->owner != 0 && entry->modeValue != 2) {
                XglLightSet *lights = sefActorLights(entry->owner);
                XglLightSet *active = x3_sefLightSetActiveGet();

                if (entry->lightPointCount == 0) {
                    if (entry->lightHandoverFlag != 0) {
                        entry->lightHandoverFlag = 0;
                        for (j = 0; j < 3; j++) {
                            sefCopyQuadword(lights->colors[j + 3], active->colors[j + 3]);
                            sefCopyQuadword(lights->directions[j + 3], active->directions[j + 3]);
                        }
                    }
                } else {
                    s32 slot = 3;

                    x3_pxySetFieldMode(0);
                    x3_pxyEnableFlag80000();
                    entry->lightHandoverFlag = 1;
                    entry->owner->drawFlags |= 8;
                    for (j = 0; j < 3; j++) {
                        sefCopyQuadword(lights->colors[j + 3], active->colors[j + 3]);
                        sefCopyQuadword(lights->directions[j + 3], active->directions[j + 3]);
                    }
                    for (j = 0; j < entry->lightPointCount && slot < 6; j++) {
                        if (entry->lightPointFlags[j] != 0) {
                            sefCopyQuadword(lights->directions[slot], &entry->lightPoints[j]);
                            sefCopyQuadword(lights->colors[slot], &entry->lightColors[j]);
                            slot++;
                        }
                    }
                    if (slot < 6) {
                        for (j = 0; j < entry->lightPointCount && slot < 6; j++) {
                            if (entry->lightPointFlags[j] == 0) {
                                sefCopyQuadword(lights->directions[slot], &entry->lightPoints[j]);
                                sefCopyQuadword(lights->colors[slot], &entry->lightColors[j]);
                                slot++;
                            }
                        }
                    }
                }
            }
        }
    }
}

/* Adds one point per entry within rad of point: the offset from the entry's probe point 3 to point, weighted by its
 * falloff and coloured by color. An entry without points first clears its light slots 3 to 5 and its flags, and the
 * request's source or target counts a flag. */
void x3_sefAddLightPointsNearPoint(AlignedVector4 *point, s32 *color, f32 rad) {
    s32 i;
    AlignedVector4 slotVector;
    AlignedVector4 offset;
    f32 radiusSquared = rad * rad;
    SefLinkedContext *request = x3_sefGetRequestKeys();

    for (i = 0; i < x3_sefEffectEntryTable.effectEntryCount; i++) {
        SefEntry *entry = &x3_sefEffectEntryTable.effectEntries[i];

        if (entry->owner != 0 && entry->lightPointCount < 16 && entry->modeValue != 2) {
            if (x3_sefCopyRecordSlotVector(&slotVector, entry->owner, 3) != 0) {
                f32 distanceSquared;

                Vu0SefSubVectorXYZ(&offset, point, &slotVector);
                distanceSquared = x3_MMathVectorDotProduct(&offset, &offset);
                if (distanceSquared < radiusSquared) {
                    f32 falloff;
                    s32 j;
                    XglLightSet *lights;
                    Vector4 *lightColor;

                    lights = sefActorLights(entry->owner);
                    falloff = zgs_console_div((radiusSquared - distanceSquared), radiusSquared) / 128.0f;
                    if (entry->lightPointCount == 0) {
                        for (j = 0; j < 3; j++) {
                            Vu0SetOrigin(lights->colors[j + 3]);
                            Vu0SetOrigin(lights->directions[j + 3]);
                        }
                        memset(entry->lightPointFlags, 0, sizeof(entry->lightPointFlags));
                    }
                    if (request->source == entry->owner || request->target == entry->owner) {
                        entry->lightPointFlags[entry->lightPointCount]++;
                    }
                    sefCopyQuadword(&entry->lightPoints[entry->lightPointCount], &offset);
                    lightColor = &entry->lightColors[entry->lightPointCount];
                    lightColor->x = (f32)color[0] * falloff;
                    lightColor->y = (f32)color[1] * falloff;
                    lightColor->z = (f32)color[2] * falloff;
                    /* The original stored the integer 0, the same bits as 0.0f. */
                    lightColor->w = 0.0f;
                    entry->lightPointCount++;
                }
            }
        }
    }
}

#define SEF_GROUP_ENTRY_COUNT 8

/*
 * One group timer, 0x20 bytes, eight of them in sefGroupTimers. sefRegisterGroupCenter fills it for a tracked group
 * (the centre of the group's objects, the effect key and the creation step that name the group) with 600 frames on the
 * timer. sefTickGroupTimers counts remaining down and sefGetGroupCenter reads the centre back by effect key and
 * creation step.
 */
typedef struct SefGroupTimer {
    float center[4];               /* +0x00: x, y, z, w of the group centre */
    int effectKey;                 /* +0x10 */
    short remaining;               /* +0x14: frames left, zero or less when the entry is free */
    unsigned short createdStep;    /* +0x16: the step counter (gSefExecSteps) when the group was created */
    unsigned char unmodeled_18[8]; /* +0x18 */
} SefGroupTimer;

/* The eight group timers (sefGroupTimers, defined in seft.c for now). */
extern SefGroupTimer x3_sefGroupTimers[SEF_GROUP_ENTRY_COUNT];
/* sefEffectFlags is one flag word. sefExecEffect tests bit 1 of it through sefEffectFlagTest. */
extern int x3_sefEffectFlags;

/* Counts every group timer down by one frame, stopping at zero. */
void x3_sefTickGroupTimers(void) {
    SefGroupTimer *groupTimer;
    int timerIndex;

    groupTimer = x3_sefGroupTimers;
    for (timerIndex = SEF_GROUP_ENTRY_COUNT - 1; timerIndex >= 0; timerIndex--) {
        if (groupTimer->remaining > 0) {
            groupTimer->remaining = groupTimer->remaining - 1;
        }
        groupTimer++;
    }
}

/* Writes the origin (0, 0, 0, 1) to center, then copies the centre of the first timer whose effect key and creation
 * step match. Leaves center at the origin when no timer matches. */
void x3_sefGetGroupCenter(float *center, int effectKey, unsigned short createdStep) {
    SefGroupTimer *groupTimer;
    int timerIndex;

    Vu0SetOrigin(center);
    groupTimer = x3_sefGroupTimers;
    for (timerIndex = 0; timerIndex < SEF_GROUP_ENTRY_COUNT; timerIndex++) {
        if (groupTimer->effectKey == effectKey && groupTimer->createdStep == createdStep) {
            QuadwordCopyT0(center, groupTimer->center);
            return;
        }
        groupTimer++;
    }
}

#define SEF_GROUP_MEMBER_MAX 24
#define SEF_GROUP_TIMER_FRAMES 600
#define SEF_RECORD_EXCLUDE_FLAG 0x8000000

/*
 * Gathers the live effect records of the effect key created at step createdStep. Each distinct object is counted once
 * and its position is summed into the group centre. The centre is averaged when two or more objects contributed. It is
 * written to the timer of (effectKey, createdStep) when there is one, otherwise to the first free timer, which gets
 * 600 frames.
 */
void x3_sefRegisterGroupCenter(int effectKey, unsigned short createdStep) {
    int scanIndex;
    int seenCount;
    int seenIndex;
    SefEffectRecord *effectRecords;
    SefEffectRecord *effectRecord;
    SefRecordOwner *groupMember;
    SefRecordOwner *seen[SEF_GROUP_MEMBER_MAX];
    AlignedVector4 centerSum;
    Vector4 *center;
    SefGroupTimer *groupTimer;

    effectRecords = x3_sefGetScheduler();
    center = &centerSum;
    seenCount = 0;
    Vu0SetOrigin(center);
    for (scanIndex = 0; scanIndex < x3_sefEffectRecordCount; scanIndex++) {
        effectRecord = &effectRecords[scanIndex];
        if (effectRecord->inUse == 0 || effectRecord->effectKey != effectKey) {
            continue;
        }
        groupMember = effectRecord->ownedObject;
        if (groupMember == 0 || effectRecord->createdStep != createdStep) {
            continue;
        }
        if (effectRecord->ownerGroupFlags & SEF_RECORD_EXCLUDE_FLAG) {
            continue;
        }
        for (seenIndex = 0; seenIndex < seenCount; seenIndex++) {
            if (seen[seenIndex] == effectRecord->ownedObject) {
                break;
            }
        }
        if (seenIndex != seenCount) {
            continue;
        }
        Vu0AddVectorXYZ(center, center, &groupMember->position);
        seen[seenCount] = groupMember;
        seenCount++;
        if (seenCount >= SEF_GROUP_MEMBER_MAX) {
            break;
        }
    }
    if (seenCount >= 2) {
        x3_MMathDivVectorS(center, center, seenCount);
    }

    for (scanIndex = 0; scanIndex < SEF_GROUP_ENTRY_COUNT; scanIndex++) {
        groupTimer = &x3_sefGroupTimers[scanIndex];
        if (groupTimer->effectKey == effectKey && groupTimer->createdStep == createdStep) {
            groupTimer->remaining = SEF_GROUP_TIMER_FRAMES;
            groupTimer->createdStep = createdStep;
            QuadwordCopyT0(groupTimer->center, center);
            return;
        }
    }

    for (scanIndex = 0; scanIndex < SEF_GROUP_ENTRY_COUNT; scanIndex++) {
        groupTimer = &x3_sefGroupTimers[scanIndex];
        if (groupTimer->remaining == 0) {
            groupTimer->remaining = SEF_GROUP_TIMER_FRAMES;
            groupTimer->effectKey = effectKey;
            groupTimer->createdStep = createdStep;
            QuadwordCopyT0(groupTimer->center, center);
            return;
        }
    }
}

/* The fog override block (sefOverrideFlag and the two override vectors after it, one object on the console):
 * sefSetFogOverride (sefSystemReset.c) fills it and the effect draw reads it through sefGetFogOverrideBlock. The same
 * layout as the copies of the type in sefSystemReset.c and sv_get_image_item.c. */
typedef struct SefFogOverrideBlock {
    int enabled; /* +0x00: set when either vector was given */
    unsigned char unmodeled_04[0x10 - 0x04];
    float dist[4];    /* +0x10: the fog distances */
    Vector4 fogColor; /* +0x20 */
} SefFogOverrideBlock;

static SefFogOverrideBlock sefFogOverride;

/* Returns the fog override block. */
SefFogOverrideBlock *x3_sefGetFogOverrideBlock(void) {
    return &sefFogOverride;
}

/* Sets the mask bits of sefEffectFlags. */
void x3_sefEffectFlagSet(s32 mask) {
    x3_sefEffectFlags |= mask;
}

/* Clears the mask bits of sefEffectFlags. */
void x3_sefEffectFlagClear(s32 mask) {
    x3_sefEffectFlags &= ~mask;
}

/* Returns the mask bits of sefEffectFlags that are set. */
int x3_sefEffectFlagTest(int mask) {
    return x3_sefEffectFlags & mask;
}

/* Toggles the mask bits of sefEffectFlags. */
void x3_sefFlagToggle(int mask) {
    x3_sefEffectFlags ^= mask;
}

/* Bit 1 of sefEffectFlags follows the sign of selector: negative toggles it, positive sets it, zero clears it. */
void x3_sefEffectFlagUpdateFromSign(int selector) {
    if (selector < 0) {
        x3_sefFlagToggle(1);
        return;
    }
    if (selector > 0) {
        x3_sefEffectFlagSet(1);
        return;
    }
    x3_sefEffectFlagClear(1);
}

/* Counts the records of the effect key created at step createdStep that the owner-group flags do not exclude. */
int x3_sefCountOwnerGroupRecords(int effectKey, unsigned short createdStep) {
    SefEffectRecord *effectRecord;
    int scanIndex;
    int matchCount;

    matchCount = 0;
    effectRecord = x3_sefGetScheduler();
    for (scanIndex = 0; scanIndex < x3_sefEffectRecordCount; scanIndex++) {
        if (effectRecord->inUse != 0 && effectRecord->effectKey == effectKey &&
            effectRecord->createdStep == createdStep) {
            if ((effectRecord->ownerGroupFlags & SEF_RECORD_EXCLUDE_FLAG) == 0) {
                matchCount += 1;
            }
        }
        effectRecord++;
    }
    return matchCount;
}

/* Clears the mask bits of the records of the effect key created at step createdStep, except records that carry
 * SEF_RECORD_EXCLUDE_FLAG. */
void x3_sefClearOwnerGroupFlags(int effectKey, unsigned short createdStep, int mask) {
    SefEffectRecord *effectRecord;
    int scanIndex;

    effectRecord = x3_sefGetScheduler();
    for (scanIndex = 0; scanIndex < x3_sefEffectRecordCount; scanIndex++) {
        if (effectRecord->inUse != 0 && effectRecord->effectKey == effectKey &&
            effectRecord->createdStep == createdStep) {
            if ((effectRecord->ownerGroupFlags & SEF_RECORD_EXCLUDE_FLAG) == 0) {
                effectRecord->ownerGroupFlags &= ~mask;
            }
        }
        effectRecord++;
    }
}

/* Scratch and noise state, zero until sefNoiseInit and the first draw. */
Matrix4 x3_sefScratchMatrix;
SefNoiseTable x3_sefNoiseTable;

int x3_sefEffectFlags = 0;
unsigned int x3_sefRandSeed = 0x0027A9EB;
int x3_sefNoiseReady = 0;
short x3_gSefSecondaryMatrixSelect[6];

Vector4 x3_gSefDepthOffsetVector = {0.0f, 0.0f, 0.5f, 1.0f};
unsigned int x3_sefRandVectorSeeds[4] = {0x0005CFED, 0x00198DBB, 0x000EC96F, 0x00000001};
unsigned int x3_sefRandVectorIncrements[4] = {0x0000303B, 0x0000303B, 0x0000303B, 0};
/* The camera's travel matrix with the default point (sefGetCameraPos without a destination). */
Matrix4 x3_sefCameraMatrix[1] = {{{0.0f}}};
