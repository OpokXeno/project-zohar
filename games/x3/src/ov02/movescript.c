/*
 * Original TU 67 of the battle overlay: 0x00a9e738..0x00a9ff28 (23 functions)
 *
 * The move scripts (MVS, assert file "movescript.euc.c"): short key tracks of positions, directions and motions that
 * move an E.S. through the air during its attacks. The tables below hold the category, position, direction and motion
 * names read from the scripts file.
 */
#include "common.h"
#include "quadword.h"
#include "vu0_macro.h"
#include "shared.h"
#include "main/xgl_camera.h"
#include "main/xgl_matrix_stack.h"
#include "ov02/movescript.h"
#include "main/assert_fail.h"
#include "main/runtime.h"

typedef signed char s8;

typedef int s32;

typedef float f32;

typedef unsigned char u8;

typedef unsigned short u16;

s32 x3_moveScriptBufferGet(void);

/* Strings of the category and motion tables (.data below) and of the asm functions. */
static const char gMoveScriptPosNameHighest[8] = "HIGHEST";

static const char gMoveScriptPosNameAir[8] = "AIR";

static const char gMoveScriptPosNameGround[8] = "GROUND";

static const char gMoveScriptDirNameUp[8] = "DIR_UP";

static const char gMoveScriptDirNameDownParallel[24] = "DIR_DOWNDIR_PARALLEL";

static const char gMoveScriptCateNameSpecial1[16] = "CATE_SPECIAL1";

static const char gMoveScriptCateNameSpecial0[16] = "CATE_SPECIAL0";

static const char gMoveScriptCateNameShotEscape[24] = "CATE_SHOT_ESCAPE";

static const char gMoveScriptCateNameBlowEscape[24] = "CATE_BLOW_ESCAPE";

static const char gMoveScriptCateNameNearShot[16] = "CATE_NEAR_SHOT";

static const char gMoveScriptCateNameShotDown[16] = "CATE_SHOT_DOWN";

static const char gMoveScriptCateNameShotUp[16] = "CATE_SHOT_UP";

static const char gMoveScriptCateNameShotParallel[24] = "CATE_SHOT_PARALLEL";

static const char gMoveScriptCateNameBlowDown[16] = "CATE_BLOW_DOWN";

static const char gMoveScriptCateNameBlowUp[16] = "CATE_BLOW_UP";

static const char gMoveScriptCateNameBlowParallel[24] = "CATE_BLOW_PARALLEL";

static const char gMoveScriptMotionNameAttackEnd[16] = "ATTACKEND";

static const char gMoveScriptMotionNameDown[8] = "DOWN";

static const char gMoveScriptMotionNameUp[8] = "UP";

static const char gMoveScriptMotionNameLeft[8] = "LEFT";

static const char gMoveScriptMotionNameRight[8] = "RIGHT";

static const char gMoveScriptMotionNameBack[8] = "BACK";

static const char gMoveScriptMotionNameFront[8] = "FRONT";

static const char gMoveScriptMotionNameStand[8] = "STAND";

const char x3_gMoveScriptParamAssert[40] = "pParam->pPos && pParam->pTargetPos";

const char x3_gMoveScriptSourceFile[24] = "movescript.euc.c";

/* JP: カテゴリーが無効です cate:%d
 * EN: Invalid category (cate:%d) */
const char x3_gMoveScriptBadCateMessage[32] =
    "\245\253\245\306\245\264\245\352\241\274\244\254\314\265\270\372\244\307\244\271 cate:%d";

const char x3_gMoveScriptPHeaderAssert[8] = "pHeader";

/* JP: MVSの検索に失敗 category %d
 * EN: Failed to find the MVS script for category %d */
const char x3_gMoveScriptNotFoundMessage[32] = "MVS\244\316\270\241\272\367\244\313\274\272\307\324 category %d";

const char x3_gMoveScriptDumpPosDirFormat[24] = "%s  pos %s  dir %s";

const char x3_gMoveScriptDumpIndexFormat[24] = "%d  index %d  num %d";

const char x3_gMoveScriptDumpAtkFormat[16] = "atk %g,%g,%g,%g";

const char x3_gMoveScriptDumpDefFormat[16] = "def %g,%g,%g,%g";

/* Clears the player, then loads the four vectors from +0xB0 on from gDefaultSpringOffset. */
void x3_moveScriptPlayerReset(MoveScriptPlayer *pPl) {
    memset(pPl, 0, sizeof(MoveScriptPlayer));
    pPl->enabled = 0;
    pPl->pMVS = 0;
    QuadwordCopy(&pPl->vectors[0], &x3_gDefaultSpringOffset);
    QuadwordCopy(&pPl->vectors[1], &x3_gDefaultSpringOffset);
    QuadwordCopy(&pPl->vectors[2], &x3_gDefaultSpringOffset);
    QuadwordCopy(&pPl->vectors[3], &x3_gDefaultSpringOffset);
}

void x3_moveScriptParamInit(MoveScriptParam *pParam, s32 category, s32 selectFlags, const Vector4 *pPos,
                         const Vector4 *pTargetPos, f32 distance) {
    s32 baseBlockId;

    memset(pParam, 0, sizeof(MoveScriptParam));
    baseBlockId = x3_moveScriptBufferGet();
    pParam->distance = distance;
    pParam->selectFlags = selectFlags;
    pParam->category = category;
    pParam->pPos = pPos;
    pParam->pTargetPos = pTargetPos;
    pParam->baseBlockId = baseBlockId;
}

s32 x3_xglSRand(void);

typedef struct MoveScriptCategory {
    s16 scriptIndex;
    s16 scriptCount;
} MoveScriptCategory;

typedef struct MoveScriptHeader {
    unsigned char unmodeled_00[0x10];
    MoveScriptCategory categories[11];
} MoveScriptHeader;

/* The selector moveScriptStart builds from pPl->position, pPl->targetPosition and the parameter block. */
typedef struct MoveScriptSelect {
    Vector4 position;
    Vector4 targetPosition;
    unsigned int category;
    s32 selectFlags;
} MoveScriptSelect;

/* The result of the selection: the chosen script index (-1 when none fits), the position and direction modes. */
typedef enum MoveScriptPosMode { MVS_POS_MODE_GROUND, MVS_POS_MODE_AIR, MVS_POS_MODE_HIGHEST } MoveScriptPosMode;

typedef enum MoveScriptDirMode { MVS_DIR_MODE_DOWN = -1, MVS_DIR_MODE_NONE, MVS_DIR_MODE_UP } MoveScriptDirMode;

typedef enum MoveScriptIndex { MVS_INDEX_NONE = -1 } MoveScriptIndex;

typedef struct MoveScriptChoice {
    MoveScriptIndex index;
    MoveScriptPosMode posMode;
    MoveScriptDirMode dirMode;
} MoveScriptChoice;

#define MVS_CATEGORY_COUNT 11
#define MVS_SELECT_BIT_0 0x1
#define MVS_SELECT_BIT_2 0x4
#define MVS_POS_GROUND 0
#define MVS_POS_AIR 1
#define MVS_POS_HIGHEST 2

extern const char *x3_gMoveScriptCateNames[12];
extern const char *x3_gMoveScriptPosDirNames[5];
extern const char *x3_gMoveScriptDirUpNamePtr;
s32 x3_moveScriptChooseScript(const MoveScriptHeader *pHeader, MoveScript *pScripts, s8 *positionKeys,
                           const MoveScriptSelect *pSelect, MoveScriptChoice *pChoice);
void x3_xglMatrixStackInverse(void);
void x3_blockResolveFourOffsets(MoveScriptHeader *pHeader, MoveScript **ppScripts, s8 **ppPositionKeys,
                             s8 **ppDirectionKeys, const u8 **ppMotionKeys);
void x3_moveScriptSetRange(const MoveScript *pMVS, s8 *positionKeys, s32 category, const Vector4 *pPos,
                        const Vector4 *pTargetPos, Vector4 *pRange, f32 *pRatio, f32 distance);

/* Starts a move script on the player: checks the parameter block, copies the positions, chooses the script and fills
 * the player. */
int x3_moveScriptStart(MoveScriptPlayer *pPl, const MoveScriptParam *pParam) {
    Vector4 targetInPlayerSpace;
    MoveScriptSelect select;
    MoveScriptChoice choice;
    MoveScriptHeader *pHeader = (MoveScriptHeader *)pParam->baseBlockId;
    s32 i;

    if (pParam->pPos == 0 || pParam->pTargetPos == 0) {
        x3_assertFailed(x3_gMoveScriptParamAssert, x3_gMoveScriptSourceFile, 0xA5);
    }
    if (!(pParam->category != -1 && pParam->category < MVS_CATEGORY_COUNT)) {
        x3_debugLogSourcePosition(x3_gMoveScriptSourceFile, 0xA8, x3_gMoveScriptBadCateMessage, pParam->category);
        return 0;
    }
    QuadwordCopy(&pPl->position, pParam->pPos);
    QuadwordCopy(&pPl->targetPosition, pParam->pTargetPos);
    x3_xglVectorLookRotation(&pPl->lookRotation, pParam->pPos, pParam->pTargetPos);
    x3_xglMatrixStackUnit();
    x3_xglMatrixStackTrans(&pPl->position);
    x3_xglMatrixStackRotY(pPl->lookRotation.y);
    x3_xglMatrixStackSave(pPl->lookMatrix);
    x3_xglMatrixStackInverse();
    x3_xglMatrixStackSave(pPl->inverseMatrix);
    x3_xglVectorMulMat(&targetInPlayerSpace, pPl->inverseMatrix, pParam->pTargetPos);
    x3_xglVectorMulMat(&pPl->vectors[0], pPl->inverseMatrix, pParam->pPos);
    QuadwordCopy(&select.position, &pPl->position);
    QuadwordCopy(&select.targetPosition, &pPl->targetPosition);
    select.category = pParam->category;
    select.selectFlags = pParam->selectFlags;
    if (pHeader == 0) {
        x3_assertFailed(x3_gMoveScriptPHeaderAssert, x3_gMoveScriptSourceFile, 0xC7);
    }
    x3_blockResolveFourOffsets(pHeader, &pPl->pScripts, &pPl->positionKeys, &pPl->directionKeys, &pPl->motionKeys);
    if (!x3_moveScriptChooseScript(pHeader, pPl->pScripts, pPl->positionKeys, &select, &choice)) {
        x3_debugLogSourcePosition(x3_gMoveScriptSourceFile, 0xCB, x3_gMoveScriptNotFoundMessage, select.category);
        x3_debugLogSourcePosition(x3_gMoveScriptSourceFile, 0xCC, x3_gMoveScriptDumpPosDirFormat,
                               x3_gMoveScriptCateNames[select.category], x3_gMoveScriptPosDirNames[choice.posMode],
                               (&x3_gMoveScriptDirUpNamePtr)[choice.dirMode]);
        for (i = 0; i < MVS_CATEGORY_COUNT; i++) {
            x3_debugLogSourcePosition(x3_gMoveScriptSourceFile, 0xCE, x3_gMoveScriptDumpIndexFormat, i,
                                   pHeader->categories[i].scriptIndex, pHeader->categories[i].scriptCount);
        }
        x3_debugLogSourcePosition(x3_gMoveScriptSourceFile, 0xD0, x3_gMoveScriptDumpAtkFormat, select.position.x,
                               select.position.y, select.position.z, select.position.w);
        x3_debugLogSourcePosition(x3_gMoveScriptSourceFile, 0xD1, x3_gMoveScriptDumpDefFormat, select.targetPosition.x,
                               select.targetPosition.y, select.targetPosition.z, select.targetPosition.w);
        return 0;
    }
    pPl->pMVS = pPl->pScripts + pHeader->categories[select.category].scriptIndex + choice.index;
    x3_moveScriptSetRange(pPl->pMVS, pPl->positionKeys, select.category, &select.position, &select.targetPosition,
                       &pPl->mirrorSign, &pPl->scriptWeight, pParam->distance);
    pPl->currentFrame = 0;
    pPl->category = select.category;
    pPl->scriptIndex = choice.index;
    pPl->motion = 0;
    pPl->attackEnded = 0;
    pPl->enabled = 1;
    return 1;
}

/* True when the script is enabled, its attack has not ended yet and its attack end frame has been reached. */
s32 x3_moveScriptIsAttackEndDue(MoveScriptPlayer *pPl) {
    if (pPl == 0) {
        x3_assertFailed("pPl", x3_gMoveScriptSourceFile, 0xE7);
    }
    if (x3_moveScriptIsEnable(pPl) != 0) {
        if (x3_moveScriptIsAttackEnded(pPl) != 0) {
            return 0;
        }
        if (pPl->pMVS->attackEndFrame != 0 && (f32)pPl->pMVS->attackEndFrame <= pPl->currentFrame) {
            return 1;
        }
    }
    return 0;
}

s32 x3_moveScriptIsAttackEnded(MoveScriptPlayer *pPl) {
    return pPl->attackEnded;
}

void x3_moveScriptEndAttack(MoveScriptPlayer *pPl) {
    pPl->attackEnded = 1;
    pPl->motion = MVS_MOTION_ATTACKEND;
}

void x3_moveScriptUpdateVectors(MoveScriptPlayer *pPl, const Vector4 *position, const Vector4 *rotation,
                             const Vector4 *targetPosition) {
    QuadwordCopy(&pPl->vectors[3], &pPl->vectors[0]);
    x3_xglVectorMulMat(&pPl->vectors[0], pPl->inverseMatrix, position);
    x3_xglVectorMulMat(&pPl->vectors[1], pPl->inverseMatrix, targetPosition);
    Vu0SubVectorXYZ(&pPl->vectors[2], rotation, &pPl->lookRotation);
}

const char x3_gMoveScriptResultIndexAssert0[64] = "0 <= pResult->anIndex[0] && pResult->anIndex[0] < nKeyNum";

const char x3_gMoveScriptResultIndexAssert1[64] = "0 <= pResult->anIndex[1] && pResult->anIndex[1] < nKeyNum";

const char x3_gMoveScriptResultIndexAssert2[64] = "0 <= pResult->anIndex[2] && pResult->anIndex[2] < nKeyNum";

const char x3_gMoveScriptResultIndexAssert3[64] = "0 <= pResult->anIndex[3] && pResult->anIndex[3] < nKeyNum";

const char x3_gMoveScriptPmvsAssert[16] = "pPl->pMVS";

typedef struct MoveScriptResult {
    s32 anIndex[4];
    f32 ratio;
} MoveScriptResult;

/* Finds the key interval around frame in a table of keyCount keys (stride bytes apart) and fills pResult with the four
 * key indices and the blend ratio. Returns 0 when there are no keys. */
s32 x3_moveScriptFindKeyRange(const s8 *keys, s32 stride, s32 keyCount, f32 frame, MoveScriptResult *pResult) {
    s32 lastKey;
    s32 upperKey;
    s32 keyIndex;
    f32 keyLow;
    f32 keySpan;
    s32 hasKeys;

    lastKey = keyCount - 1;
    upperKey = lastKey;
    hasKeys = 0;
    if (keyCount <= 0) {
        return hasKeys;
    }
    hasKeys = 1;
    if (keyCount == 1) {
        pResult->anIndex[3] = 0;
        pResult->anIndex[2] = 0;
        pResult->anIndex[1] = 0;
        pResult->anIndex[0] = 0;
        pResult->ratio = 0.0f;
        return hasKeys;
    }
    for (keyIndex = 0; keyIndex < keyCount; keyIndex++) {
        if (frame < (f32)keys[stride * keyIndex]) {
            upperKey = keyIndex;
            break;
        }
    }
    pResult->anIndex[0] = upperKey - 2;
    pResult->anIndex[1] = upperKey - 1;
    pResult->anIndex[2] = upperKey;
    pResult->anIndex[3] = upperKey + 1;
    if (pResult->anIndex[0] < 0) {
        pResult->anIndex[0] = 0;
    }
    if (pResult->anIndex[1] < 0) {
        pResult->anIndex[1] = 0;
    }
    if (pResult->anIndex[2] >= keyCount) {
        pResult->anIndex[2] = lastKey;
    }
    if (pResult->anIndex[3] >= keyCount) {
        pResult->anIndex[3] = lastKey;
    }
    keyLow = (f32)keys[stride * pResult->anIndex[1]];
    keySpan = (f32)keys[stride * pResult->anIndex[2]] - keyLow;
    if (keySpan != 0.0f) {
        pResult->ratio = (frame - keyLow) / keySpan;
        if (1.0f < (frame - keyLow) / keySpan) {
            pResult->ratio = 1.0f;
        }
    } else {
        pResult->ratio = 0.0f;
    }
    if (!(0 <= pResult->anIndex[0] && pResult->anIndex[0] < keyCount)) {
        x3_assertFailed(x3_gMoveScriptResultIndexAssert0, x3_gMoveScriptSourceFile, 0x137);
    }
    if (!(0 <= pResult->anIndex[1] && pResult->anIndex[1] < keyCount)) {
        x3_assertFailed(x3_gMoveScriptResultIndexAssert1, x3_gMoveScriptSourceFile, 0x138);
    }
    if (!(0 <= pResult->anIndex[2] && pResult->anIndex[2] < keyCount)) {
        x3_assertFailed(x3_gMoveScriptResultIndexAssert2, x3_gMoveScriptSourceFile, 0x139);
    }
    if (!(0 <= pResult->anIndex[3] && pResult->anIndex[3] < keyCount)) {
        x3_assertFailed(x3_gMoveScriptResultIndexAssert3, x3_gMoveScriptSourceFile, 0x13A);
    }
    return hasKeys;
}

/* Interpolates the player position from the four position keys around the current frame (Catmull-Rom weights), rotates
 * it by lookMatrix and adds the height from scriptWeight. Returns 0 when no key interval is found. */
int x3_moveScriptPositionFromKeys(MoveScriptPlayer *pPl, Vector4 *pOut) {
    MoveScriptResult keyRange;
    Vector4 splinePosition;
    f32 keyRows[4][4];
    const s8 *keys;
    const s8 *key;
    f32 ratio;
    f32 ratioSquared;
    f32 ratioCubed;
    f32 weightPrev;
    f32 weightStart;
    f32 weightEnd;
    f32 weightNext;
    f32 basisPrev;
    f32 basisStart;
    f32 basisEnd;
    f32 basisNext;
    s32 i;
    s32 axis;

    if (pPl->pMVS == 0) {
        x3_assertFailed(x3_gMoveScriptPmvsAssert, x3_gMoveScriptSourceFile, 0x147);
    }
    keys = pPl->positionKeys + (pPl->pMVS->positionKeyIndex << 2);
    if (x3_moveScriptFindKeyRange(keys, 4, pPl->pMVS->positionKeyCount, pPl->currentFrame, &keyRange) == 0) {
        return 0;
    }
    ratio = keyRange.ratio;
    ratioSquared = ratio * ratio;
    ratioCubed = ratioSquared * ratio;
    for (i = 0; i < 4; i++) {
        key = keys + keyRange.anIndex[i] * 4;
        keyRows[i][0] = (f32)key[1];
        keyRows[i][1] = (f32)key[2];
        keyRows[i][2] = (f32)key[3];
    }
    {
        f32 negRatioCubed = -ratioCubed;
        basisPrev = negRatioCubed + (ratioSquared + ratioSquared) - ratio;
    }
    basisStart = (ratioCubed * 3.0f - ratioSquared * 5.0f) + ratio * 0.0f;
    basisNext = (ratioCubed - ratioSquared) + ratio * 0.0f;
    basisEnd = ratioCubed * -3.0f + ratioSquared * 4.0f + ratio;
    weightPrev = basisPrev + 0.0f;
    weightNext = basisNext + 0.0f;
    weightStart = basisStart + 2.0f;
    weightEnd = basisEnd + 0.0f;
    {
        f32 *outFloats = (f32 *)&splinePosition;
        for (axis = 0; axis < 3; axis++) {
            outFloats[axis] = (weightPrev * keyRows[0][axis] + weightStart * keyRows[1][axis] +
                               weightEnd * keyRows[2][axis] + weightNext * keyRows[3][axis]) *
                              0.5f;
        }
    }
    splinePosition.w = 1.0f;
    __asm__ __volatile__("lqc2 vf3, 0(%1)\n"
                         "lqc2 vf2, 0(%0)\n"
                         "vmul.xyz vf2, vf2, vf3\n"
                         "sqc2 vf2, 0(%0)\n"
                         :
                         : "r"(&splinePosition), "r"(&pPl->mirrorSign)
                         : "memory");
    x3_xglVectorMulMat(pOut, pPl->lookMatrix, &splinePosition);
    pOut->y = pOut->y + pPl->scriptWeight * pPl->currentFrame;
    if (pOut->y < 0.0f) {
        pOut->y = 0.0f;
    }
    return 1;
}

s32 x3_moveScriptFindKeyRange(const s8 *keys, s32 stride, s32 nKeyNum, f32 fValue, MoveScriptResult *pResult);
f32 x3_xglWrapAngleSigned(f32 value);

/* Rotation of the player toward its target at the current frame: blends the two direction keys around it (angles in
 * degrees, mirrored by mirrorSign) and adds the yaw of lookRotation. Returns 0 when no key interval is found. */
s32 x3_moveScriptRotationFromKeys(MoveScriptPlayer *pPl, Vector4 *pOut) {
    MoveScriptResult keyRange;
    Vector4 localLook;
    Vector4 targetInPlayerSpace;
    DoublewordVector4 startRotation;
    DoublewordVector4 endRotation;
    Vector4 rotationDelta;
    const s8 *keys;
    const s8 *startKey;
    const s8 *endKey;
    f32 mirrorScale;
    f32 startAngle;
    f32 endAngle;

    if (pPl->pMVS == 0) {
        x3_assertFailed(x3_gMoveScriptPmvsAssert, x3_gMoveScriptSourceFile, 0x183);
    }
    keys = pPl->directionKeys + (pPl->pMVS->directionKeyIndex << 2);
    if (x3_moveScriptFindKeyRange(keys, 4, pPl->pMVS->directionKeyCount, pPl->currentFrame, &keyRange) == 0) {
        return 0;
    }
    x3_xglVectorMulMat(&targetInPlayerSpace, pPl->inverseMatrix, &pPl->targetPosition);
    x3_xglVectorLookRotation(&localLook, &pPl->vectors[0], &targetInPlayerSpace);
    mirrorScale = (pPl->mirrorSign < 0.0f) ? -1.0f : 1.0f;
    memset(&startRotation.vector, 0, 16);
    startRotation.vector.w = 1.0f;
    memset(&endRotation.vector, 0, 16);
    endRotation.vector.w = 1.0f;
    startKey = keys + keyRange.anIndex[1] * 4;
    endKey = keys + keyRange.anIndex[2] * 4;
    startAngle = (f32) * (s16 *)(startKey + 2) / 180.0f * 3.1415927f * mirrorScale;
    startRotation.vector.y = startAngle;
    if (startKey[1] == 1) {
        startRotation.vector.y = startAngle + localLook.y;
    }
    endAngle = (f32) * (s16 *)(endKey + 2) / 180.0f * 3.1415927f * mirrorScale;
    endRotation.vector.y = endAngle;
    if (endKey[1] == 1) {
        endRotation.vector.y = endAngle + localLook.y;
    }
    Vu0SubVectorXYZ(&rotationDelta, &endRotation.vector, &startRotation.vector);
    rotationDelta.x = x3_xglWrapAngleSigned(rotationDelta.x);
    rotationDelta.y = x3_xglWrapAngleSigned(rotationDelta.y);
    rotationDelta.z = x3_xglWrapAngleSigned(rotationDelta.z);
    x3_xglVectorScaleXYZ(&rotationDelta, &rotationDelta, keyRange.ratio);
    Vu0AddVectorXYZ(pOut, &rotationDelta, &startRotation.vector);
    pOut->w = 1.0f;
    pOut->y = pOut->y + pPl->lookRotation.y;
    return 1;
}

/* The motion of the last motion key reached at the current frame (STAND before the first one). The keys are
 * (frame, motion) byte pairs. When mirrorSign is negative, the LEFT and UP motions are exchanged. */
/* A motion key is a (frame, motion) byte pair. */

s32 x3_moveScriptMotionAtFrameGet(MoveScriptPlayer *pPl) {
    const u8 *motionKeyBytes;
    s32 motion = MVS_MOTION_STAND;
    s32 i;

    if (pPl->pMVS == 0) {
        x3_assertFailed(x3_gMoveScriptPmvsAssert, x3_gMoveScriptSourceFile, 0x1C0);
    }
    motionKeyBytes = pPl->motionKeys + pPl->pMVS->motionKeyIndex * MVS_POS_HIGHEST;
    /* The motion is taken in the increment: with it at the end of the body (the plain form) the loop test is not
     * duplicated before the loop and 39 words differ. */
    for (i = 0; i < pPl->pMVS->motionKeyCount; motion = motionKeyBytes[i * MVS_POS_HIGHEST + 1], i++) {
        if (pPl->currentFrame < (f32)motionKeyBytes[i * MVS_POS_HIGHEST]) {
            break;
        }
    }
    if (pPl->mirrorSign < 0.0f) {
        if (motion == MVS_MOTION_UP) {
            motion = MVS_MOTION_LEFT;
        } else if (motion == MVS_MOTION_LEFT) {
            motion = MVS_MOTION_UP;
        }
    }
    return motion;
}

const s32 x3_gMoveScriptMotionIndexTable[8] = {0, 0, 1, 2, 3, 4, 5, 6};

f32 x3_xglPointLengthXZ(const Vector4 *a, const Vector4 *b);

/* Chooses the motion index for the player: the motion of the key reached at the current frame when there is one,
 * otherwise a motion from the height difference and the yaw toward the target. Returns 0 before the first frame when no
 * motion applies. */
s32 x3_moveScriptChooseMotion(MoveScriptPlayer *pPl, s32 *motionIndex) {
    AlignedVector4 lookRotation;
    f32 pointLength;
    f32 heightHalf;
    f32 absHeight;
    f32 yawAngle;
    f32 absYawAngle;
    s32 motion;

    pointLength = x3_xglPointLengthXZ(&pPl->vectors[3], &pPl->vectors[0]);
    heightHalf = (pPl->vectors[0].y - pPl->vectors[3].y) * 0.5f;
    motion = x3_moveScriptMotionAtFrameGet(pPl);
    if (motion != MVS_MOTION_STAND) {
        *motionIndex = x3_gMoveScriptMotionIndexTable[motion];
        return 1;
    }
    if (pPl->currentFrame < 1.0f) {
        return 0;
    }
    absHeight = __builtin_fabsf(heightHalf);
    if (pointLength < absHeight) {
        if (absHeight < 0.25f) {
            *motionIndex = 0;
        } else {
            if (heightHalf >= 0.0f) {
                *motionIndex = 5;
            } else {
                *motionIndex = 6;
            }
        }
    } else if (pointLength < 0.25f) {
        *motionIndex = 0;
    } else {
        x3_xglVectorLookRotation(&lookRotation, &pPl->vectors[3], &pPl->vectors[0]);
        __asm__ __volatile__("lqc2 vf3, 0(%0)\n\t"
                             "lqc2 vf2, 0(%1)\n\t"
                             "vsub.xyz vf2, vf2, vf3\n\t"
                             "sqc2 vf2, 0(%1)"
                             :
                             : "r"(&pPl->vectors[2]), "r"(&lookRotation)
                             : "memory");
        yawAngle = x3_xglWrapAngleSigned(lookRotation.y);
        absYawAngle = __builtin_fabsf(yawAngle);
        if (absYawAngle < 0.6108653f) {
            *motionIndex = 1;
        } else if (2.5307276f <= absYawAngle) {
            *motionIndex = 2;
        } else if (yawAngle < 0.0f) {
            *motionIndex = 3;
        } else {
            *motionIndex = 4;
        }
    }
    return 1;
}

void x3_moveScriptSetMotion(MoveScriptPlayer *pPl, s32 motion) {
    pPl->motion = motion;
}

void x3_moveScriptAdvance(MoveScriptPlayer *pPl, f32 frames) {
    if (x3_moveScriptIsEnable(pPl) != 0) {
        pPl->currentFrame += frames;
        if (pPl->pMVS->nTotalFrame == 0) {
            x3_assertFailed("pPl->pMVS->nTotalFrame", x3_gMoveScriptSourceFile, 0x22C);
        }
        if ((f32)pPl->pMVS->nTotalFrame < pPl->currentFrame) {
            pPl->currentFrame = (f32)pPl->pMVS->nTotalFrame;
        }
    }
}

s32 x3_moveScriptIsEnable(MoveScriptPlayer *pPl) {
    return pPl->enabled;
}

s32 x3_moveScriptIsFinished(MoveScriptPlayer *pPl) {
    if (x3_moveScriptIsEnable(pPl) == 0) {
        x3_assertFailed("MVSIsEnable(pPl)", x3_gMoveScriptSourceFile, 0x23D);
    }
    if (pPl->pMVS->nTotalFrame <= pPl->currentFrame) {
        return 1;
    }
    return 0;
}

extern const char *x3_gMoveScriptMotionNames[];

/* s_aszMotionName in the assert text, MVS_MOTION_COUNT names */
const char *x3_moveScriptMotionNameGet(unsigned int motion) {
    if (motion >= MVS_MOTION_COUNT) {
        x3_assertFailed("eMotion < (int)NUM_OF(s_aszMotionName)", x3_gMoveScriptSourceFile, 0x247);
    }
    return x3_gMoveScriptMotionNames[motion];
}

/* The height range moveScriptClampHeight keeps a position in. */
#define MVS_HEIGHT_MAX 45.0f

s32 x3_moveScriptClampHeight(Vector4 *position) {
    f32 height;

    height = position->y;
    if (height > MVS_HEIGHT_MAX) {
        position->y = MVS_HEIGHT_MAX;
        return 1;
    }
    if (height < 0.0f) {
        position->y = 0.0f;
        return -1;
    }
    return 0;
}

/* The y of the script's last position key; keys are four bytes (frame, x, y, z). */
#define MVS_POSITION_KEY_BYTES 4

f32 x3_moveScriptLastKeyHeight(s8 *positionKeys, const MoveScript *pMVS) {
    return (positionKeys + (pMVS->positionKeyIndex + pMVS->positionKeyCount) * MVS_POSITION_KEY_BYTES)[-2];
}

const char x3_gMoveScriptGroundDownAssert[64] = "!(ePosMode == GROUND && eDirMode == MVS_DIFFHEIGHT_DOWN)";

const char x3_gMoveScriptHighestUpAssert[56] = "!(ePosMode == HIGHEST && eDirMode == MVS_DIFFHEIGHT_UP)";

const char x3_gMoveScriptMVSNumAssert[16] = "0 < nMVSNum";

/* JP: %d このカテゴリーにはスクリプトが存在しません
 * EN: %d: no script exists for this category */
const char x3_gMoveScriptNoScriptFormat[48] =
    "%d "
    "\244\263\244\316\245\253\245\306\245\264\245\352\241\274\244\313\244\317\245\271\245\257\245\352\245\327\245\310"
    "\244\254\302\270\272\337\244\267\244\336\244\273\244\363";

const char x3_gMoveScriptFirstSelectFormat[40] = "[MVS] first select cate:%d %d/%d";

const char x3_gMoveScriptLastSelectFormat[32] = "[MVS] last select cate:%d %d/%d";

const char x3_gMoveScriptSecondOverFormat[32] = "[MVS] second over cate:%d %d/%d";

const char x3_gMoveScriptRandomSelectFormat[40] = "[MVS] random cate:%d %d/%d";

/* Picks the script of the category that fits the start and target heights and stores its index in pChoice->index (-1
 * when none fits). Returns 1 when one was found. */
s32 x3_moveScriptChooseScript(const MoveScriptHeader *pHeader, MoveScript *pScripts, s8 *positionKeys,
                           const MoveScriptSelect *pSelect, MoveScriptChoice *pChoice) {
    s32 posMode = MVS_POS_GROUND;
    s32 dirMode;
    s32 scriptCount;
    s32 choiceIndex;
    s32 i;
    s32 candidateDiffHeight;
    s32 isRejected;
    MoveScript *categoryScripts;

    if (!(pSelect->position.y < 3.0f)) {
        posMode = MVS_POS_HIGHEST;
        if (!(42.0f <= pSelect->position.y)) {
            posMode = MVS_POS_AIR;
        }
    }
    dirMode = x3_moveScriptDiffHeightGet(pSelect->targetPosition.y - pSelect->position.y);
    if (posMode == MVS_POS_GROUND && dirMode == MVS_DIFFHEIGHT_DOWN) {
        x3_assertFailed(x3_gMoveScriptGroundDownAssert, x3_gMoveScriptSourceFile, 0x274);
    }
    if (posMode == MVS_POS_HIGHEST && dirMode == MVS_DIFFHEIGHT_UP) {
        x3_assertFailed(x3_gMoveScriptHighestUpAssert, x3_gMoveScriptSourceFile, 0x275);
    }
    scriptCount = pHeader->categories[pSelect->category].scriptCount;
    categoryScripts = pScripts + pHeader->categories[pSelect->category].scriptIndex;
    pChoice->index = -1;
    pChoice->posMode = posMode;
    pChoice->dirMode = dirMode;
    if (scriptCount <= 0) {
        x3_assertFailedWithFormat(x3_gMoveScriptMVSNumAssert, x3_gMoveScriptSourceFile, 0x27E, x3_gMoveScriptNoScriptFormat,
                               pSelect->category);
    }
    if (pSelect->selectFlags & MVS_SELECT_BIT_1) {
        choiceIndex = 0;
        x3_debugLogSourcePosition(x3_gMoveScriptSourceFile, 0x282, x3_gMoveScriptFirstSelectFormat, pSelect->category,
                               choiceIndex, scriptCount);
    } else if (pSelect->selectFlags & MVS_SELECT_BIT_2) {
        choiceIndex = scriptCount - 1;
        x3_debugLogSourcePosition(x3_gMoveScriptSourceFile, 0x285, x3_gMoveScriptLastSelectFormat, pSelect->category,
                               choiceIndex, scriptCount);
    } else if (pSelect->selectFlags & MVS_SELECT_BIT_3) {
        choiceIndex = x3_xglSRand() % (scriptCount - 1) + 1;
        if (choiceIndex >= scriptCount) {
            choiceIndex = scriptCount - 1;
        }
        x3_debugLogSourcePosition(x3_gMoveScriptSourceFile, 0x289, x3_gMoveScriptSecondOverFormat, pSelect->category,
                               choiceIndex, scriptCount);
    } else {
        choiceIndex = x3_xglSRand() % scriptCount;
        x3_debugLogSourcePosition(x3_gMoveScriptSourceFile, 0x28D, x3_gMoveScriptRandomSelectFormat, pSelect->category,
                               choiceIndex, scriptCount);
    }
    for (i = 0; i < scriptCount; i++) {
        isRejected = 0;
        candidateDiffHeight =
            x3_moveScriptDiffHeightGet(x3_moveScriptLastKeyHeight(positionKeys, &categoryScripts[choiceIndex]));
        if (!(pSelect->selectFlags & MVS_SELECT_BIT_0) || candidateDiffHeight == MVS_DIFFHEIGHT_NONE) {
            switch (pSelect->category) {
            case 0:
                if (candidateDiffHeight != MVS_DIFFHEIGHT_NONE) {
                    isRejected = 1;
                }
                break;
            case 1:
                if (candidateDiffHeight != MVS_DIFFHEIGHT_UP) {
                    isRejected = 1;
                }
                break;
            case 2:
                if (candidateDiffHeight != MVS_DIFFHEIGHT_DOWN) {
                    isRejected = 1;
                }
                break;
            case 3:
            case 4:
            case 5:
            case 6:
            case 7:
            case 8:
                if ((posMode == MVS_POS_HIGHEST && candidateDiffHeight == MVS_DIFFHEIGHT_UP) ||
                    (posMode == MVS_POS_GROUND && candidateDiffHeight == MVS_DIFFHEIGHT_DOWN) ||
                    (posMode == MVS_POS_AIR &&
                     ((dirMode == MVS_DIFFHEIGHT_UP && candidateDiffHeight != MVS_DIFFHEIGHT_UP) ||
                      (dirMode == MVS_DIFFHEIGHT_DOWN && candidateDiffHeight != MVS_DIFFHEIGHT_DOWN)))) {
                    isRejected = 1;
                }
                break;
            }
        } else {
            isRejected = 1;
        }
        if (isRejected) {
            choiceIndex++;
            if (choiceIndex >= scriptCount) {
                choiceIndex = 0;
            }
            continue;
        }
        pChoice->index = choiceIndex;
        break;
    }
    return pChoice->index >= 0;
}

/* Fills the range pRange (reset to 1, with a random sign on x) and the height ratio *pRatio of the chosen script, by
 * category. */
void x3_moveScriptSetRange(const MoveScript *pMVS, s8 *positionKeys, s32 category, const Vector4 *pPos,
                        const Vector4 *pTargetPos, Vector4 *pRange, f32 *pRatio, f32 distance) {
    f32 lastHeight;
    f32 posY;
    f32 targetY;
    f32 upperHeight;
    f32 heightSpan;
    f32 keyHeight;
    f32 clampedHeight;

    lastHeight = x3_moveScriptLastKeyHeight(positionKeys, pMVS);
    posY = pPos->y;
    targetY = pTargetPos->y;
    upperHeight = posY + lastHeight;
    heightSpan = targetY - posY;
    pRange->w = 1.0f;
    pRange->z = 1.0f;
    pRange->y = 1.0f;
    pRange->x = 1.0f;
    *pRatio = 0.0f;
    if (((u16)x3_xglSRand() & 1) != 0) {
        pRange->x = -1.0f;
    }
    switch (category) {
    case 0:
    case 1:
    case 2:
        keyHeight = x3_moveScriptLastKeyHeight(positionKeys, pMVS);
        *pRatio = (pTargetPos->y - (pPos->y + keyHeight)) / (f32)pMVS->nTotalFrame;
        if (pMVS->baseDistance != 0) {
            pRange->z = distance / (f32)pMVS->baseDistance;
        }
        break;
    case 4:
    case 5:
        if (lastHeight != 0.0f) {
            pRange->y = __builtin_fabsf(heightSpan / lastHeight);
        }
        break;
    case 3:
    case 6:
    case 7:
    case 8:
        clampedHeight = 0.0f;
        if (lastHeight == 0.0f) {
            break;
        }
        if (!(upperHeight < clampedHeight)) {
            clampedHeight = 45.0f;
            if (!(45.0f < upperHeight)) {
                break;
            }
        }
        pRange->y = __builtin_fabsf((clampedHeight - pPos->y) / lastHeight);
        break;
    }
}

/* Height differences within this either way count as none. */
#define MVS_DIFFHEIGHT_LIMIT 3.0f

s32 x3_moveScriptDiffHeightGet(f32 difference) {
    if (difference < -MVS_DIFFHEIGHT_LIMIT) {
        return MVS_DIFFHEIGHT_DOWN;
    }
    if (difference > MVS_DIFFHEIGHT_LIMIT) {
        return MVS_DIFFHEIGHT_UP;
    }
    return MVS_DIFFHEIGHT_NONE;
}

#define MVS_CATEGORY_BIT_COUNT 0x20

const s32 x3_gMoveScriptCategoryList[32] = {0, 3, 7, 8, 0, 6, 7, 8, 1,  4,  7,  8,  1,  6,  7,  8,
                                         2, 5, 7, 8, 2, 6, 7, 8, -1, -1, -1, -1, -1, -1, -1, -1};

s32 x3_moveScriptCategoryGet(unsigned int bit) {
    if (bit >= MVS_CATEGORY_BIT_COUNT) {
        x3_assertFailed("nBit < (int)NUM_OF(s_aCateList)", x3_gMoveScriptSourceFile, 0x337);
    }
    return x3_gMoveScriptCategoryList[bit];
}

const char *x3_gMoveScriptPosDirNames[5] = {gMoveScriptPosNameGround, gMoveScriptPosNameAir, gMoveScriptPosNameHighest, 0,
                                         gMoveScriptDirNameDownParallel};

const char *x3_gMoveScriptDirUpNamePtr = gMoveScriptDirNameUp;

const char *x3_gMoveScriptCateNames[12] = {
    gMoveScriptCateNameBlowParallel, gMoveScriptCateNameBlowUp,     gMoveScriptCateNameBlowDown,
    gMoveScriptCateNameShotParallel, gMoveScriptCateNameShotUp,     gMoveScriptCateNameShotDown,
    gMoveScriptCateNameNearShot,     gMoveScriptCateNameBlowEscape, gMoveScriptCateNameShotEscape,
    gMoveScriptCateNameSpecial0,     gMoveScriptCateNameSpecial1,   0,
};

const char *x3_gMoveScriptMotionNames[8] = {
    gMoveScriptMotionNameStand, gMoveScriptMotionNameFront, gMoveScriptMotionNameBack, gMoveScriptMotionNameRight,
    gMoveScriptMotionNameLeft,  gMoveScriptMotionNameUp,    gMoveScriptMotionNameDown, gMoveScriptMotionNameAttackEnd,
};
