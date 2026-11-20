#include "common.h"
#include "shared.h"
#include "main/TiMRPackage.h"
#include "main/TiMtnBlend.h"
#include "main/xgl_vector_ops.h"
#include "main/assert_fail.h"
#include "main/TiMotionSolver.h"
#include "main/xgl_studio.h"

/* Flag bits of TiMRState.flags that the advance and selector functions set. */
#define TI_MR_STATE_FLAG_OUT_OF_RANGE 0x8 /* set while the position is past its range, cleared inside it */
#define TI_MR_STATE_FLAG_ENTRY_BOUND 0x40 /* set when an entry is bound to the state */

extern const char x2_tiMRPackageAssertExpr[];
extern const char x2_tiMRPackageSourceFile[];
extern const char x2_tiMRPackageStateAssertExpr[];
extern const char x2_tiMRPackagePackAssertExpr[];

/* Sets the bits of a flag word. */
void x2_tiWordSetBits(int *word, int bits) {
    *word |= bits;
}

/* Clears the bits of a flag word. */
void x2_tiWordClearBits(int *word, int bits) {
    *word &= ~bits;
}

/* Zeroes one word; the init code passes the flag word of each state. */
void x2_tiWordZero(int *word) {
    *word = 0;
}

/* Package initializer: clears everything, sets speed 1.0 and position 0.0 on both states, vector (1,1,1). */
void x2_tiMRPackageInit(TiMRPackage *pMRPackage) {
    TiMRState *pStateA;
    TiMRState *pStateB;

    pStateA = &pMRPackage->state_a;
    pStateB = &pMRPackage->state_b;
    if (pMRPackage == 0) {
        x2_assertFailed(x2_tiMRPackageAssertExpr, x2_tiMRPackageSourceFile, 38);
    }
    memset(pMRPackage, 0, sizeof(TiMRPackage));
    x2_tiWordZero(&pStateA->flags);
    x2_tiWordZero(&pStateB->flags);
    x2_tiMRStateSetPosition(pStateA, 0.0f);
    x2_tiMRStateSetPosition(pStateB, 0.0f);
    x2_tiMRStateSetBlendFrames(pStateA, 0.0f);
    x2_tiMRStateSetBlendFrames(pStateB, 0.0f);
    x2_tiMRStateSetSpeed(pStateA, 1.0f);
    x2_tiMRStateSetSpeed(pStateB, 1.0f);
    x2_tiMRPackageSetSolverPasses(pMRPackage, 1);
    x2_tiMRPackageSetVector(pMRPackage, 1.0f, 1.0f, 1.0f);
    x2_tiMRPackageSetHrcData(pMRPackage, 0);
    x2_tiMRPackageSetAnimData(pMRPackage, 0);
    x2_tiMRPackageSetLocalMat(pMRPackage, 0);
    x2_tiMRPackageSetGlobalMat(pMRPackage, 0);
    x2_tiMRPackageSetBlendMat(pMRPackage, 0);
    x2_tiMRPackageSetPartsMat(pMRPackage, 0);
    x2_tiMRPackageSetClampRange(pMRPackage, 0);
    x2_tiMRPackageSetEntryTableC(pMRPackage, 0);
    x2_tiMRPackageFillNodes(pMRPackage, 0);
    pMRPackage->targetNode = 0x1D;
}

void x2_tiMRPackageSetLocalMat(TiMRPackage *pMRPackage, Matrix4 *value) {
    if (pMRPackage == 0) {
        x2_assertFailed(x2_tiMRPackageAssertExpr, x2_tiMRPackageSourceFile, 70);
    }
    pMRPackage->localMat = value;
}

void x2_tiMRPackageSetGlobalMat(TiMRPackage *pMRPackage, Matrix4 *value) {
    if (pMRPackage == 0) {
        x2_assertFailed(x2_tiMRPackageAssertExpr, x2_tiMRPackageSourceFile, 80);
    }
    pMRPackage->globalMat = value;
}

void x2_tiMRPackageSetBlendMat(TiMRPackage *pMRPackage, Matrix4 *value) {
    if (pMRPackage == 0) {
        x2_assertFailed(x2_tiMRPackageAssertExpr, x2_tiMRPackageSourceFile, 90);
    }
    pMRPackage->blendMat = value;
}

void x2_tiMRPackageSetPartsMat(TiMRPackage *pMRPackage, Matrix4 *value) {
    if (pMRPackage == 0) {
        x2_assertFailed(x2_tiMRPackageAssertExpr, x2_tiMRPackageSourceFile, 100);
    }
    pMRPackage->partsMat = value;
}

/* Stores the integer range of a state (min at +0x10, max at +0x14); the advance functions loop over it. */
void x2_tiMRStateSetRange(TiMRState *pState, int rangeMin, int rangeMax) {
    pState->rangeMin = rangeMin;
    pState->rangeMax = rangeMax;
}

/*
 * Binds entry A: a null entry clears +0xC0; an entry whose float range at +8
 * and +C is valid (min <= max) is stored at +0xC0 and its range copied into
 * state A (tiMRStateSetRange). Same validity test as tiMRPackageIsAnimEntryValid.
 */
void x2_tiMRPackageSetAnimData(TiMRPackage *pMRPackage, TiOffsetEntry *entry) {
    if (pMRPackage == 0) {
        x2_assertFailed(x2_tiMRPackageAssertExpr, x2_tiMRPackageSourceFile, 117);
    }
    if (entry != 0) {
        if (entry->rangeMin <= entry->rangeMax) {
            pMRPackage->entryA = entry;
            x2_tiMRStateSetRange(&pMRPackage->state_a, (int)entry->rangeMin, (int)entry->rangeMax);
        }
    } else {
        pMRPackage->entryA = 0;
    }
}

void x2_tiMRPackageSetAnimTable(TiMRPackage *pMRPackage, OffsetTable *table) {
    if (pMRPackage == 0) {
        x2_assertFailed(x2_tiMRPackageAssertExpr, x2_tiMRPackageSourceFile, 137);
    }
    pMRPackage->entryTableA = table;
}

/* Binds entry B the same way as tiMRPackageSetAnimData, into +0xC8 and state B at +0x60. */
void x2_tiMRPackageSetFaceAnimData(TiMRPackage *pMRPackage, TiOffsetEntry *entry) {
    if (pMRPackage == 0) {
        x2_assertFailed(x2_tiMRPackageAssertExpr, x2_tiMRPackageSourceFile, 147);
    }
    if (entry != 0) {
        if (entry->rangeMin <= entry->rangeMax) {
            pMRPackage->entryB = entry;
            x2_tiMRStateSetRange(&pMRPackage->state_b, (int)entry->rangeMin, (int)entry->rangeMax);
        }
    } else {
        pMRPackage->entryB = 0;
    }
}

/*
 * Returns 1 when entry `index` of offset table A exists and its range is valid
 * (float at +8 <= float at +C); 0 otherwise. The second argument is not read.
 */
int x2_tiMRPackageIsAnimEntryValid(TiMRPackage *pMRPackage, int unused, unsigned int index) {
    OffsetTable *table;
    TiOffsetEntry *entry;

    table = pMRPackage->entryTableA;
    if (table == 0) {
        return 0;
    }
    if (index >= table->count) {
        return 0;
    }
    /* entryOffsets is a byte offset from the table (the form index[table->entryOffsets] is kept:
     * table->entryOffsets[index] changed the code). */
    entry = (TiOffsetEntry *)((unsigned char *)table + index[table->entryOffsets]);
    if (entry->rangeMin <= entry->rangeMax) {
        return 1;
    }
    return 0;
}

void x2_tiMRPackageSetFaceAnimTable(TiMRPackage *pMRPackage, OffsetTable *table) {
    if (pMRPackage == 0) {
        x2_assertFailed(x2_tiMRPackageAssertExpr, x2_tiMRPackageSourceFile, 191);
    }
    pMRPackage->entryTableB = table;
}

void x2_tiMRPackageSetHrcData(TiMRPackage *pMRPackage, TiHrcData *value) {
    if (pMRPackage == 0) {
        x2_assertFailed(x2_tiMRPackageAssertExpr, x2_tiMRPackageSourceFile, 201);
    }
    pMRPackage->hrcData = value;
}

void x2_tiMRPackageSetClampRange(TiMRPackage *pMRPackage, TiPamData *pam) {
    if (pMRPackage == 0) {
        x2_assertFailed(x2_tiMRPackageAssertExpr, x2_tiMRPackageSourceFile, 211);
    }
    pMRPackage->pamData = pam;
}

void x2_tiMRPackageSetEntryTableC(TiMRPackage *pMRPackage, TiNodeTable *value) {
    if (pMRPackage == 0) {
        x2_assertFailed(x2_tiMRPackageAssertExpr, x2_tiMRPackageSourceFile, 221);
    }
    pMRPackage->nodeTable = value;
}

/* Stores the rate of a state (speed, +4). */
void x2_tiMRStateSetSpeed(TiMRState *pState, float value) {
    if (pState == 0) {
        x2_assertFailed(x2_tiMRPackageStateAssertExpr, x2_tiMRPackageSourceFile, 231);
    }
    pState->speed = value;
}

/* Stores the position of a state (+8), the value the advance functions accumulate. */
void x2_tiMRStateSetPosition(TiMRState *pState, float value) {
    if (pState == 0) {
        x2_assertFailed(x2_tiMRPackageStateAssertExpr, x2_tiMRPackageSourceFile, 241);
    }
    pState->position = value;
}

void x2_tiMRStateSetBlendFrames(TiMRState *pState, float frames) {
    if (pState == 0) {
        x2_assertFailed(x2_tiMRPackageStateAssertExpr, x2_tiMRPackageSourceFile, 251);
    }
    pState->blendFrames = frames;
}

/* Stores the first word of the package (set to 1 by the initializer and by the per-frame update). */
void x2_tiMRPackageSetSolverPasses(TiMRPackage *pMRPackage, int value) {
    if (pMRPackage == 0) {
        x2_assertFailed(x2_tiMRPackagePackAssertExpr, x2_tiMRPackageSourceFile, 261);
    }
    pMRPackage->solverPasses = value;
}

/* Sets the package scale vector to one value. */
void x2_tiMRPackageSetVectorUniform(TiMRPackage *pMRPackage, float value) {
    pMRPackage->scale[2] = value;
    pMRPackage->scale[1] = value;
    pMRPackage->scale[0] = value;
}

/* Sets the package scale vector. */
void x2_tiMRPackageSetVector(TiMRPackage *pMRPackage, float x, float y, float z) {
    pMRPackage->scale[0] = x;
    pMRPackage->scale[1] = y;
    pMRPackage->scale[2] = z;
}

#include "main/xgl_camera.h"

/*
 * Advances state A: position += speed times the global step; a position past
 * rangeMax wraps to rangeMin and a position below rangeMin jumps to rangeMax,
 * each setting flag 0x8 and clearing 0x2; the limit shorts of the parts data at +0xD4 then sets or
 * clears 0x8 again. Called from XenoActorUpdateTree.
 */
void x2_tiMRPackageAdvanceAnim(TiMRPackage *pMRPackage) {
    XglCamera *camera;
    TiPamData *limits;

    if (pMRPackage == 0) {
        x2_assertFailed(x2_tiMRPackageAssertExpr, x2_tiMRPackageSourceFile, 287);
    }
    camera = x2_xglStudioGetCamera2(0);
    pMRPackage->state_a.position = pMRPackage->state_a.position + pMRPackage->state_a.speed * camera->unknown_5f4;
    if (pMRPackage->entryA != 0) {
        if ((float)pMRPackage->state_a.rangeMax <= pMRPackage->state_a.position) {
            pMRPackage->state_a.position = (float)pMRPackage->state_a.rangeMin;
            x2_tiWordSetBits(&pMRPackage->state_a.flags, TI_MR_STATE_FLAG_OUT_OF_RANGE);
            x2_tiWordClearBits(&pMRPackage->state_a.flags, 0x2);
        } else if (pMRPackage->state_a.position < (float)pMRPackage->state_a.rangeMin) {
            pMRPackage->state_a.position = (float)pMRPackage->state_a.rangeMax;
            x2_tiWordSetBits(&pMRPackage->state_a.flags, TI_MR_STATE_FLAG_OUT_OF_RANGE);
            x2_tiWordClearBits(&pMRPackage->state_a.flags, 0x2);
        } else {
            x2_tiWordClearBits(&pMRPackage->state_a.flags, TI_MR_STATE_FLAG_OUT_OF_RANGE);
        }
    }
    limits = pMRPackage->pamData;
    if (limits == 0) {
        return;
    }
    if ((float)limits->upperLimit <= pMRPackage->state_a.position) {
        pMRPackage->state_a.position = (float)limits->lowerLimit;
        x2_tiWordSetBits(&pMRPackage->state_a.flags, TI_MR_STATE_FLAG_OUT_OF_RANGE);
        return;
    }
    if (pMRPackage->state_a.position < (float)limits->lowerLimit) {
        pMRPackage->state_a.position = (float)limits->upperLimit;
        x2_tiWordSetBits(&pMRPackage->state_a.flags, TI_MR_STATE_FLAG_OUT_OF_RANGE);
        return;
    }
    x2_tiWordClearBits(&pMRPackage->state_a.flags, TI_MR_STATE_FLAG_OUT_OF_RANGE);
}

/* Advances state A like tiMRPackageAdvanceAnim; clears flag 0x2 only when it is set. */
void x2_tiMRPackageAdvanceAnimUnwrapped(TiMRPackage *pMRPackage) {
    XglCamera *camera;
    TiPamData *limits;

    if (pMRPackage == 0) {
        x2_assertFailed(x2_tiMRPackageAssertExpr, x2_tiMRPackageSourceFile, 344);
    }
    camera = x2_xglStudioGetCamera2(0);
    pMRPackage->state_a.position = pMRPackage->state_a.position + pMRPackage->state_a.speed * camera->unknown_5f4;
    if (pMRPackage->entryA != 0) {
        if ((float)pMRPackage->state_a.rangeMax <= pMRPackage->state_a.position ||
            pMRPackage->state_a.position < (float)pMRPackage->state_a.rangeMin) {
            x2_tiWordSetBits(&pMRPackage->state_a.flags, TI_MR_STATE_FLAG_OUT_OF_RANGE);
            if (pMRPackage->state_a.flags & 0x2) {
                x2_tiWordClearBits(&pMRPackage->state_a.flags, 0x2);
            }
        } else {
            x2_tiWordClearBits(&pMRPackage->state_a.flags, TI_MR_STATE_FLAG_OUT_OF_RANGE);
        }
    }
    limits = pMRPackage->pamData;
    if (limits == 0) {
        return;
    }
    if ((float)limits->upperLimit <= pMRPackage->state_a.position) {
        x2_tiWordSetBits(&pMRPackage->state_a.flags, TI_MR_STATE_FLAG_OUT_OF_RANGE);
        return;
    }
    if (pMRPackage->state_a.position < (float)limits->lowerLimit) {
        x2_tiWordSetBits(&pMRPackage->state_a.flags, TI_MR_STATE_FLAG_OUT_OF_RANGE);
        return;
    }
    x2_tiWordClearBits(&pMRPackage->state_a.flags, TI_MR_STATE_FLAG_OUT_OF_RANGE);
}

/* Advances state B: position += speed times the global step, with the same wrap at its range. */
void x2_tiMRPackageAdvanceFaceAnim(TiMRPackage *pMRPackage) {
    XglCamera *camera;

    if (pMRPackage == 0) {
        x2_assertFailed(x2_tiMRPackageAssertExpr, x2_tiMRPackageSourceFile, 398);
    }
    camera = x2_xglStudioGetCamera2(0);
    pMRPackage->state_b.position = pMRPackage->state_b.position + pMRPackage->state_b.speed * camera->unknown_5f4;
    if (pMRPackage->entryB == 0) {
        return;
    }
    if ((float)pMRPackage->state_b.rangeMax <= pMRPackage->state_b.position) {
        pMRPackage->state_b.position = (float)pMRPackage->state_b.rangeMin;
        x2_tiWordSetBits(&pMRPackage->state_b.flags, TI_MR_STATE_FLAG_OUT_OF_RANGE);
        x2_tiWordClearBits(&pMRPackage->state_b.flags, 0x2);
        return;
    }
    if (pMRPackage->state_b.position < (float)pMRPackage->state_b.rangeMin) {
        pMRPackage->state_b.position = (float)pMRPackage->state_b.rangeMax;
        x2_tiWordSetBits(&pMRPackage->state_b.flags, TI_MR_STATE_FLAG_OUT_OF_RANGE);
        x2_tiWordClearBits(&pMRPackage->state_b.flags, 0x2);
        return;
    }
    x2_tiWordClearBits(&pMRPackage->state_b.flags, TI_MR_STATE_FLAG_OUT_OF_RANGE);
}

/* Advances state B like tiMRPackageAdvanceFaceAnim; clears flag 0x2 only when it is set. */
void x2_tiMRPackageAdvanceFaceAnimUnwrapped(TiMRPackage *pMRPackage) {
    XglCamera *camera;

    if (pMRPackage == 0) {
        x2_assertFailed(x2_tiMRPackageAssertExpr, x2_tiMRPackageSourceFile, 434);
    }
    camera = x2_xglStudioGetCamera2(0);
    pMRPackage->state_b.position = pMRPackage->state_b.position + pMRPackage->state_b.speed * camera->unknown_5f4;
    if (pMRPackage->entryB == 0) {
        return;
    }
    if ((float)pMRPackage->state_b.rangeMax <= pMRPackage->state_b.position) {
        x2_tiWordSetBits(&pMRPackage->state_b.flags, TI_MR_STATE_FLAG_OUT_OF_RANGE);
        if (pMRPackage->state_b.flags & 0x2) {
            x2_tiWordClearBits(&pMRPackage->state_b.flags, 0x2);
        }
        return;
    }
    if (pMRPackage->state_b.position < (float)pMRPackage->state_b.rangeMin) {
        x2_tiWordSetBits(&pMRPackage->state_b.flags, TI_MR_STATE_FLAG_OUT_OF_RANGE);
        if (pMRPackage->state_b.flags & 0x2) {
            x2_tiWordClearBits(&pMRPackage->state_b.flags, 0x2);
        }
        return;
    }
    x2_tiWordClearBits(&pMRPackage->state_b.flags, TI_MR_STATE_FLAG_OUT_OF_RANGE);
}

extern const char x2_tiMRPackageGlobalMatAssertExpr[];
extern const char x2_tiMRPackageLocalMatAssertExpr[];
extern const char x2_tiMRPackageHrcVersionAssertExpr[];
extern const char x2_tiMRPackageAnimVersionAssertExpr[];
extern const char x2_tiMRPackageFaceVersionAssertExpr[];

/*
 * Per-frame update of the package. Checks the matrices (pLocalMat +0xDC,
 * pGlobalMat +0xE0), clears flag 0x20 on both states, checks the version
 * floats of pHrcData (+0xD0, xhr), pAnimData (+0xC0, xac) and pFaceAnimData
 * (+0xC8, fac), runs the animation updates and ends by setting solverPasses to 1.
 */
void x2_tiMRPackageUpdate(TiMRPackage *pMRPackage) {
    TiHrcData *block;
    TiOffsetEntry *entry;
    int i;

    if (pMRPackage == 0) {
        x2_assertFailed(x2_tiMRPackageAssertExpr, x2_tiMRPackageSourceFile, 471);
    }
    if (pMRPackage->globalMat == 0) {
        x2_assertFailed(x2_tiMRPackageGlobalMatAssertExpr, x2_tiMRPackageSourceFile, 472);
    }
    if (pMRPackage->localMat == 0) {
        x2_assertFailed(x2_tiMRPackageLocalMatAssertExpr, x2_tiMRPackageSourceFile, 473);
    }
    x2_tiWordClearBits(&pMRPackage->state_a.flags, 0x20);
    x2_tiWordClearBits(&pMRPackage->state_b.flags, 0x20);

    block = pMRPackage->hrcData;
    if (!(2.3f <= block->version)) {
        x2_assertFailed(x2_tiMRPackageHrcVersionAssertExpr, x2_tiMRPackageSourceFile, 479);
    }
    entry = pMRPackage->entryA;
    if (entry != 0) {
        if (!(1.2f <= entry->version)) {
            x2_assertFailed(x2_tiMRPackageAnimVersionAssertExpr, x2_tiMRPackageSourceFile, 480);
        }
    }
    entry = pMRPackage->entryB;
    if (entry != 0) {
        if (!(1.2f <= entry->version)) {
            x2_assertFailed(x2_tiMRPackageFaceVersionAssertExpr, x2_tiMRPackageSourceFile, 481);
        }
    }

    entry = pMRPackage->entryA;
    if (entry != 0) {
        if (!(1.4f <= entry->version)) {
            x2_tiMotionSolveLocalMatricesOld(pMRPackage);
        } else {
            x2_tiMotionSolveLocalMatrices(pMRPackage);
        }
    } else {
        x2_tiMotionSolveLocalMatrices(pMRPackage);
    }

    entry = pMRPackage->entryB;
    if (entry != 0) {
        if (!(1.4f <= entry->version)) {
            x2_tiMotionSolveSkipNodesOld(pMRPackage);
        } else {
            x2_tiMotionSolveSkipNodes(pMRPackage);
        }
    } else {
        x2_tiMotionSolveSkipNodes(pMRPackage);
    }

    for (i = 0; i < pMRPackage->solverPasses; i++) {
        x2_tiMtnBlendUpdateLocal(pMRPackage);
        x2_tiMotionUpdateGlobal(pMRPackage);
    }
    x2_tiMRPackageSetSolverPasses(pMRPackage, 1);
}

/* Binds entry `index` of table A to state A and sets flag 0x40 of state A. */
void x2_tiMRPackageSelectAnimEntry(TiMRPackage *pMRPackage, unsigned int index) {
    OffsetTable *table;
    int entryOffset;

    table = pMRPackage->entryTableA;
    if (table == 0) {
        return;
    }
    if (index < table->count) {
        entryOffset = index[table->entryOffsets];
        x2_tiMRPackageSetAnimData(pMRPackage, (TiOffsetEntry *)((unsigned char *)table + entryOffset));
        x2_tiWordSetBits(&pMRPackage->state_a.flags, TI_MR_STATE_FLAG_ENTRY_BOUND);
    }
}

/* Stores table A (the argument), then binds entry `index` of it to state A as tiMRPackageSelectAnimEntry. */
void x2_tiMRPackageSetAnimTableAndEntry(TiMRPackage *pMRPackage, OffsetTable *table, unsigned int index) {
    int entryOffset;

    if (table == 0) {
        return;
    }
    if (index < table->count) {
        entryOffset = index[table->entryOffsets];
        x2_tiMRPackageSetAnimTable(pMRPackage, table);
        x2_tiMRPackageSetAnimData(pMRPackage, (TiOffsetEntry *)((unsigned char *)table + entryOffset));
        x2_tiWordSetBits(&pMRPackage->state_a.flags, TI_MR_STATE_FLAG_ENTRY_BOUND);
    }
}

/* Binds entry `index` of table B to state B and sets flag 0x40 of state B. */
void x2_tiMRPackageSelectFaceAnimEntry(TiMRPackage *pMRPackage, unsigned int index) {
    OffsetTable *table;
    int entryOffset;

    table = pMRPackage->entryTableB;
    if (table == 0) {
        return;
    }
    if (index < table->count) {
        entryOffset = index[table->entryOffsets];
        x2_tiMRPackageSetFaceAnimData(pMRPackage, (TiOffsetEntry *)((unsigned char *)table + entryOffset));
        x2_tiWordSetBits(&pMRPackage->state_b.flags, TI_MR_STATE_FLAG_ENTRY_BOUND);
    }
}

const char x2_tiMRPackageAssertExpr[16] = "pMRPackage";
const char x2_tiMRPackageSourceFile[24] = "../TiMRPackage.euc.c";
const char x2_tiMRPackageStateAssertExpr[8] = "pState";
const char x2_tiMRPackagePackAssertExpr[8] = "pMRPack";
const char x2_tiMRPackageGlobalMatAssertExpr[24] = "pMRPackage->pGlobalMat";
const char x2_tiMRPackageLocalMatAssertExpr[24] = "pMRPackage->pLocalMat";
const char x2_tiMRPackageHrcVersionAssertExpr[88] =
    "pMRPackage->pHrcData->fileVersion >= CURRENT_XHR_VERSION && \"illegal xhr version\"";
const char x2_tiMRPackageAnimVersionAssertExpr[88] =
    "pMRPackage->pAnimData->fileVersion >= CURRENT_XAC_VERSION && \"illegal xac version\"";
const char x2_tiMRPackageFaceVersionAssertExpr[88] =
    "pMRPackage->pFaceAnimData->fileVersion >= CURRENT_XAC_VERSION && \"illegal fac version\"";
