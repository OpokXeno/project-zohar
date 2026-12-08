#include "common.h"
#include "shared.h"

#include "quadword.h"
#include "main/vu0_matrix.h"
#include "main/vu0_vector.h"
#include "engine/zgs_vec.h"

typedef int s32;

/* The effect owner record: the 32 effect slot numbers of the owner sit at +0xFC. It is the scheduler entry
 * of sefEffectRuntime.c (SefSchedulerEntry.subSlotBusy), and the slot is an entry of the effect slot table of
 * seft.c. Neither has a shared header yet: both views hold only integers before the members read here, so
 * their offsets are the same on every host. They are to be replaced by the effect library's own types when
 * that library gives them a header. */
typedef struct SefEffectOwner {
    unsigned char unk_00[0xFC];
    short slotIds[32];
} SefEffectOwner;

/* One 0x6C-byte effect slot: its id at +0x60 and its flags at +0x64. */
typedef struct SefEffectSlot {
    unsigned char unk_00[0x60];
    int effectId;
    unsigned int effectFlags;
} SefEffectSlot;

SefEffectSlot *x3_sefGetEffectSlot(s32 index);

/* Not vector maths: counts the effect slots of owner that have an effect id and carry effect flag bit 0x2. */
s32 x3_sefCountFlaggedEffects(SefEffectOwner *owner) {
    short *idCursor;
    short effectSlotIndex;
    s32 flaggedCount;
    s32 i;
    SefEffectSlot *effectSlot;

    flaggedCount = 0;
    if (owner != 0) {
        idCursor = owner->slotIds;
        for (i = 0; i < 32; i++) {
            effectSlotIndex = *idCursor;
            idCursor += 1;
            effectSlot = x3_sefGetEffectSlot(effectSlotIndex);
            if ((effectSlot != 0) && (effectSlot->effectId != 0)) {
                if (effectSlot->effectFlags & 2) {
                    flaggedCount = flaggedCount + 1;
                }
            }
        }
    }
    return flaggedCount;
}

/* Copies sourceVector into destinationVector as one quadword, then sets its w to w. */
void x3_vu0CopyVectorSetW(Vector4 *destinationVector, Vector4 *sourceVector, float w) {
    QuadwordCopyT0(destinationVector, sourceVector);
    destinationVector->w = w;
}

/* Normalizes vector in place: x, y and z times 1 / sqrt(x * x + y * y + z * z), summed as (x + y) + z,
 * and w = 1. The original worked on a register of its vector unit that its callers loaded and stored,
 * so the port takes the vector itself. */
void x3_vu0NormalizeInPlace(Vector4 *vector) {
    Vector4 value = zgs_vec_load(vector);
    float sum = value.x * value.x;
    float scale;

    sum = sum + value.y * value.y;
    sum = sum + value.z * value.z;
    scale = zgs_vec_quotient_root(1.0f, sum);
    value.w = 1.0f;
    value.x = value.x * scale;
    value.y = value.y * scale;
    value.z = value.z * scale;
    zgs_vec_store(vector, value);
}

/* result = vector normalized as x3_vu0NormalizeInPlace does it. The original left the result in a
 * register of its vector unit and has no caller, so the port stores it in result. */
void x3_vu0NormalizeVector(Vector4 *result, const Vector4 *vector) {
    zgs_vec_store(result, zgs_vec_load(vector));
    x3_vu0NormalizeInPlace(result);
}

/* Current matrix = matrix * current matrix: each row of matrix goes through the current matrix, and
 * the four products become the current matrix. */
void x3_vu0CurMatrixMul(Matrix4 matrix) {
    Matrix4 product;
    int row;

    for (row = 0; row < 4; row++) {
        zgs_vec_set_row(product, row, zgs_vec_apply(x3_vu0CurrentMatrix, zgs_vec_row(matrix, row)));
    }
    memcpy(x3_vu0CurrentMatrix, product, sizeof(Matrix4));
}

/* Current matrix = current x M, M given by four rows: each row of the current matrix goes through M. */
void x3_vu0CurMatrixMulRight(Vector4 *rows) {
    Matrix4 m;
    int row;

    memcpy(m, rows, sizeof(Matrix4));
    for (row = 0; row < 4; row++) {
        Vector4 current = zgs_vec_load(x3_vu0CurrentMatrix[row]);

        zgs_vec_store(x3_vu0CurrentMatrix[row], zgs_vec_apply(m, current));
    }
}
