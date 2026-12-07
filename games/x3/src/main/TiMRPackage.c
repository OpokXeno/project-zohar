#include "common.h"
#include "shared.h"
#include "main/TiDynamicsColl.h"
#include "main/TiMRPackage.h"
#include "main/xenoActor.h"

/* A byte offset read from a header (data-driven, not a field): the record starts at base + off bytes. */
#define BYTE_OFFSET(base, off) ((void *)(base) + (off))

typedef struct TiSolverState TiSolverBody;

void x3_tiWordClearBits(int *word, int bits);
void x3_tiWordSetBits(int *word, int bits);
void x3_tiMRStateFlagsZero(int *word);
void x3_tiMRStateSetRange(TiMRState *motionState, int rangeMin, int rangeMax);
void x3_tiMRPackageSetAnimData(TiMRPackage *pMRPackage, TiOffsetEntry *entry);
void x3_tiMRPackageSetFaceAnimData(TiMRPackage *pMRPackage, TiOffsetEntry *entry);
int x3_tiMRPackageIsAnimEntryValid(TiMRPackage *pMRPackage, int unused, unsigned int index);
void x3_tiMRPackageSetHrcData(TiMRPackage *pMRPackage, TiHrcData *value);
void x3_tiMRPackageSetPartsAnimData(TiMRPackage *pMRPackage, TiPamData *pam);
void x3_tiMRPackageSetNodeTable(TiMRPackage *pMRPackage, TiNodeTable *value);
void x3_tiMRStateSetSpeed(TiMRState *motionState, float value);
void x3_tiMRStateSetPosition(TiMRState *motionState, float value);
void x3_tiMRStateSetValue(TiMRState *motionState, float value);
void x3_tiMRPackageSetSolverPassCount(TiMRPackage *pMRPackage, int packageWord);
void x3_tiMRPackageSetLocalMat(TiMRPackage *pMRPackage, Matrix4 *value);
void x3_tiMRPackageSetGlobalMat(TiMRPackage *pMRPackage, Matrix4 *value);
void x3_tiMRPackageSetBlendMat(TiMRPackage *pMRPackage, Matrix4 *value);
void x3_tiMRPackageSetPartsMat(TiMRPackage *pMRPackage, void *value);
/* Binds each dynamics node of the hierarchy to its solver body: the body's position takes the node's vector (+0x90),
 * the body gets the node pointer and gust 1.0, and the walk steps over the node's collision entries. */
void x3_tiMRPackageBindDynamics(TiMRPackage *pMRPackage, TiSolverBody *nodes);
struct TiXstRange;
void x3_tiMRPackageSetXstHeader(TiMRPackage *pMRPackage, struct TiXstRange *xstHeader);
void x3_tiMRPackageSetVectorUniform(TiMRPackage *pMRPackage, float value);
void x3_tiMRPackageSetVector(TiMRPackage *pMRPackage, float x, float y, float z);
void x3_tiMRPackageSelectEntryA(TiMRPackage *pMRPackage, unsigned int index);
void x3_tiMRPackageSelectEntryB(TiMRPackage *pMRPackage, unsigned int index);
void x3_assertFailed(const char *message, const char *file, int line);

typedef struct TiXglCameraView {
    unsigned char unmodeled_000[0x5F4];
    float advanceScale; /* +0x5F4: multiplies the state speed each frame */
} TiXglCameraView;

TiXglCameraView *x3_xglStudioGetCamera2(int cameraIndex);

#define TI_MR_STATE_FLAG_ENTRY_BOUND 0x40 /* set when an entry is bound to the state */

/* Strings of the TU's .rodata: the argument and source names (the assert literals of the setters follow them). */
const char x3_tiPackageArgName[16] = "pMRPackage";
const char x3_tiSourceFileName[24] = "TiMRPackage.euc.c";
void x3_XenoActorConvertSourceRecord(XenoMotionState *record);

/* Sets the bits of a flag word. */
void x3_tiWordSetBits(int *motionFlags, int bits) {
    *motionFlags |= bits;
}

/* Clears the bits of a flag word. */
void x3_tiWordClearBits(int *motionFlags, int bits) {
    *motionFlags &= ~bits;
}

/* Zeroes one word; the init code passes the flag word of each state. */
void x3_tiMRStateFlagsZero(int *motionFlags) {
    *motionFlags = 0;
}

/*
 * Package initializer: clears the package, sets speed 1.0 and position 0.0 on both states and the
 * scale vector (1, 1, 1), and binds the default targets and the node table.
 */
void x3_tiMRPackageInit(TiMRPackage *pMRPackage) {
    TiMRState *motionStateA;
    TiMRState *motionStateB;

    motionStateA = &pMRPackage->bodyAnimBlend;
    motionStateB = &pMRPackage->faceAnimBlend;
    if (pMRPackage == 0) {
        x3_assertFailed(x3_tiPackageArgName, x3_tiSourceFileName, 46);
    }
    memset(pMRPackage, 0, 0x140);
    x3_tiMRStateFlagsZero(&motionStateA->motionFlags);
    x3_tiMRStateFlagsZero(&motionStateB->motionFlags);
    x3_tiMRStateSetPosition(motionStateA, 0.0f);
    x3_tiMRStateSetPosition(motionStateB, 0.0f);
    x3_tiMRStateSetValue(motionStateA, 0.0f);
    x3_tiMRStateSetValue(motionStateB, 0.0f);
    x3_tiMRStateSetSpeed(motionStateA, 1.0f);
    x3_tiMRStateSetSpeed(motionStateB, 1.0f);
    x3_tiMRPackageSetSolverPassCount(pMRPackage, 1);
    x3_tiMRPackageSetVector(pMRPackage, 1.0f, 1.0f, 1.0f);
    x3_tiMRPackageSetHrcData(pMRPackage, 0);
    x3_tiMRPackageSetAnimData(pMRPackage, 0);
    x3_tiMRPackageSetLocalMat(pMRPackage, 0);
    x3_tiMRPackageSetGlobalMat(pMRPackage, 0);
    x3_tiMRPackageSetBlendMat(pMRPackage, 0);
    x3_tiMRPackageSetPartsMat(pMRPackage, 0);
    x3_tiMRPackageSetPartsAnimData(pMRPackage, 0);
    x3_tiMRPackageSetNodeTable(pMRPackage, 0);
    x3_tiMRPackageBindDynamics(pMRPackage, 0);
    pMRPackage->targetNode = 0x1D;
    pMRPackage->xstRecord = 0;
    x3_tiMRPackageSetXstHeader(pMRPackage, 0);
}

/* Stores the local matrix array of the package (+0xEC). */
void x3_tiMRPackageSetLocalMat(TiMRPackage *pMRPackage, Matrix4 *localMatrix) {
    if (pMRPackage == 0) {
        x3_assertFailed(x3_tiPackageArgName, x3_tiSourceFileName, 82);
    }
    pMRPackage->localMat = localMatrix;
}

/* Stores the global matrix array of the package (+0xF0). */
void x3_tiMRPackageSetGlobalMat(TiMRPackage *pMRPackage, Matrix4 *globalMatrix) {
    if (pMRPackage == 0) {
        x3_assertFailed(x3_tiPackageArgName, x3_tiSourceFileName, 94);
    }
    pMRPackage->globalMat = globalMatrix;
}

/* Stores the blend matrix pointer of the package. */
void x3_tiMRPackageSetBlendMat(TiMRPackage *pMRPackage, Matrix4 *blendMatrix) {
    if (pMRPackage == 0) {
        x3_assertFailed(x3_tiPackageArgName, x3_tiSourceFileName, 106);
    }
    pMRPackage->blendMat = blendMatrix;
}

/* Stores the parts matrix pointer of the package. */
void x3_tiMRPackageSetPartsMat(TiMRPackage *pMRPackage, void *partsMatrix) {
    if (pMRPackage == 0) {
        x3_assertFailed(x3_tiPackageArgName, x3_tiSourceFileName, 118);
    }
    pMRPackage->partsMatrix = partsMatrix;
}

/* Stores the integer range of a state (min at +0x10, max at +0x14); the advance functions loop over it. */
void x3_tiMRStateSetRange(TiMRState *motionState, int positionMin, int positionMax) {
    motionState->rangeMin = positionMin;
    motionState->rangeMax = positionMax;
}

/*
 * Binds entry A: a null entry clears +0xC0; an entry whose float range at +8
 * and +C is valid (min <= max) is stored at +0xC0 and its range copied into
 * state A (tiMRStateSetRange).
 */
void x3_tiMRPackageSetAnimData(TiMRPackage *pMRPackage, TiOffsetEntry *animEntry) {
    if (pMRPackage == 0) {
        x3_assertFailed(x3_tiPackageArgName, x3_tiSourceFileName, 142);
    }
    if (animEntry != 0) {
        if (animEntry->rangeMin <= animEntry->rangeMax) {
            pMRPackage->bodyAnimEntry = animEntry;
            x3_tiMRStateSetRange(&pMRPackage->bodyAnimBlend, animEntry->rangeMin, animEntry->rangeMax);
        }
    } else {
        pMRPackage->bodyAnimEntry = 0;
    }
}

/* Stores the offset table A pointer of the package (+0xC4). */
void x3_tiMRPackageSetAnimTable(TiMRPackage *pMRPackage, OffsetTable *animTable) {
    if (pMRPackage == 0) {
        x3_assertFailed(x3_tiPackageArgName, x3_tiSourceFileName, 165);
    }
    pMRPackage->entryTableA = animTable;
}

/* Binds entry B the same way as tiMRPackageSetAnimData, into +0xC8 and state B at +0x60. */
void x3_tiMRPackageSetFaceAnimData(TiMRPackage *pMRPackage, TiOffsetEntry *faceEntry) {
    if (pMRPackage == 0) {
        x3_assertFailed(x3_tiPackageArgName, x3_tiSourceFileName, 177);
    }
    if (faceEntry != 0) {
        if (faceEntry->rangeMin <= faceEntry->rangeMax) {
            pMRPackage->faceAnimEntry = faceEntry;
            x3_tiMRStateSetRange(&pMRPackage->faceAnimBlend, faceEntry->rangeMin, faceEntry->rangeMax);
        }
    } else {
        pMRPackage->faceAnimEntry = 0;
    }
}

/*
 * Returns 1 when entry `index` of offset table A exists and its range is valid
 * (float at +8 <= float at +C); 0 otherwise. The second argument is not read.
 */
int x3_tiMRPackageIsAnimEntryValid(TiMRPackage *pMRPackage, int unused, unsigned int animEntryIndex) {
    OffsetTable *animTable;
    TiOffsetEntry *animEntry;

    animTable = pMRPackage->entryTableA;
    if (animTable == 0) {
        return 0;
    }
    if (animEntryIndex >= animTable->count) {
        return 0;
    }
    /* entryOffsets holds byte offsets from the table. The pointer form is kept: table->entryOffsets[index] changes the
     * code. */
    animEntry = BYTE_OFFSET(animTable, *(animTable->entryOffsets + animEntryIndex));
    if (animEntry->rangeMin <= animEntry->rangeMax) {
        return 1;
    }
    return 0;
}

/* Stores the face offset table pointer of the package (+0xCC). */
void x3_tiMRPackageSetFaceAnimTable(TiMRPackage *pMRPackage, OffsetTable *faceTable) {
    if (pMRPackage == 0) {
        x3_assertFailed(x3_tiPackageArgName, x3_tiSourceFileName, 228);
    }
    pMRPackage->entryTableB = faceTable;
}

/* Stores the hierarchy data pointer of the package (+0xD0). */
void x3_tiMRPackageSetHrcData(TiMRPackage *pMRPackage, TiHrcData *hrcData) {
    if (pMRPackage == 0) {
        x3_assertFailed(x3_tiPackageArgName, x3_tiSourceFileName, 240);
    }
    pMRPackage->hrcData = hrcData;
}

/* Stores the parts animation data pointer of the package (+0xD4). */
void x3_tiMRPackageSetPartsAnimData(TiMRPackage *pMRPackage, TiPamData *pam) {
    if (pMRPackage == 0) {
        x3_assertFailed(x3_tiPackageArgName, x3_tiSourceFileName, 252);
    }
    pMRPackage->pamData = pam;
}

/* Stores the node table pointer of the package (+0xD8). */
void x3_tiMRPackageSetNodeTable(TiMRPackage *pMRPackage, TiNodeTable *nodePointTable) {
    if (pMRPackage == 0) {
        x3_assertFailed(x3_tiPackageArgName, x3_tiSourceFileName, 264);
    }
    pMRPackage->nodeTable = nodePointTable;
}

/* Stores the rate of a state (speed, +4). */
void x3_tiMRStateSetSpeed(TiMRState *motionState, float speed) {
    if (motionState == 0) {
        x3_assertFailed("pState", x3_tiSourceFileName, 276);
    }
    motionState->speed = speed;
}

/* Stores the position of a state (+8), the value the advance functions accumulate. */
void x3_tiMRStateSetPosition(TiMRState *motionState, float position) {
    if (motionState == 0) {
        x3_assertFailed("pState", x3_tiSourceFileName, 288);
    }
    motionState->position = position;
}

/* Stores the value of a state (+0xC). */
void x3_tiMRStateSetValue(TiMRState *motionState, float channelValue) {
    if (motionState == 0) {
        x3_assertFailed("pState", x3_tiSourceFileName, 300);
    }
    motionState->channelValue = channelValue;
}

/* Stores the dynamics solver pass count of the package (set to 1 by the initializer and by the per-frame update). */
void x3_tiMRPackageSetSolverPassCount(TiMRPackage *pMRPackage, int packageWord) {
    if (pMRPackage == 0) {
        x3_assertFailed("pMRPack", x3_tiSourceFileName, 312);
    }
    pMRPackage->solverPassCount = packageWord;
}

/* Assert messages of tiMRPackageAdvanceFrame, the advance of the package. */
const char x3_gTiMRPackageGlobalMatAssertText[24] = "pMRPackage->pGlobalMat";
const char x3_gTiMRPackageLocalMatAssertText[24] = "pMRPackage->pLocalMat";
const char x3_gTiMRPackageHrcVersionAssertText[88] =
    "pMRPackage->pHrcData->fileVersion >= CURRENT_XHR_VERSION && \"illegal xhr version\"";
const char x3_gTiMRPackageAnimVersionAssertText[88] =
    "pMRPackage->pAnimData->fileVersion >= CURRENT_XAC_VERSION && \"illegal xac version\"";
const char x3_gTiMRPackageFaceAnimVersionAssertText[88] =
    "pMRPackage->pFaceAnimData->fileVersion >= CURRENT_XAC_VERSION && \"illegal fac version\"";

/* Sets the package scale vector to one value. */
void x3_tiMRPackageSetVectorUniform(TiMRPackage *pMRPackage, float scaleValue) {
    pMRPackage->scale[2] = scaleValue;
    pMRPackage->scale[1] = scaleValue;
    pMRPackage->scale[0] = scaleValue;
}

/* Sets the package scale vector. */
void x3_tiMRPackageSetVector(TiMRPackage *pMRPackage, float x, float y, float z) {
    pMRPackage->scale[0] = x;
    pMRPackage->scale[1] = y;
    pMRPackage->scale[2] = z;
}

/* Advances the body blend position by its speed times the camera advance scale. A position past a range end wraps to
 * the other end (flag 0x8 set, flag 0x2 cleared at the range end); the PAM limits wrap the same way with flag 0x8 only.
 */
void x3_tiMRPackageAdvanceAnim(TiMRPackage *pMRPackage) {
    TiXglCameraView *camera;
    TiPamData *pam;

    if (pMRPackage == 0) {
        x3_assertFailed(x3_tiPackageArgName, x3_tiSourceFileName, 350);
    }
    camera = x3_xglStudioGetCamera2(0);
    pMRPackage->bodyAnimBlend.position =
        pMRPackage->bodyAnimBlend.position + pMRPackage->bodyAnimBlend.speed * camera->advanceScale;
    if (pMRPackage->xstData != 0) {
        if (pMRPackage->bodyAnimBlend.rangeMax <= pMRPackage->bodyAnimBlend.position) {
            pMRPackage->bodyAnimBlend.position = pMRPackage->bodyAnimBlend.rangeMin;
            x3_tiWordSetBits(&pMRPackage->bodyAnimBlend.motionFlags, 8);
            x3_tiWordClearBits(&pMRPackage->bodyAnimBlend.motionFlags, 2);
        } else if (pMRPackage->bodyAnimBlend.position < pMRPackage->bodyAnimBlend.rangeMin) {
            pMRPackage->bodyAnimBlend.position = pMRPackage->bodyAnimBlend.rangeMax;
            x3_tiWordSetBits(&pMRPackage->bodyAnimBlend.motionFlags, 8);
            x3_tiWordClearBits(&pMRPackage->bodyAnimBlend.motionFlags, 2);
        } else {
            x3_tiWordClearBits(&pMRPackage->bodyAnimBlend.motionFlags, 8);
        }
    }
    if (pMRPackage->bodyAnimEntry != 0) {
        if (pMRPackage->bodyAnimBlend.rangeMax <= pMRPackage->bodyAnimBlend.position) {
            pMRPackage->bodyAnimBlend.position = pMRPackage->bodyAnimBlend.rangeMin;
            x3_tiWordSetBits(&pMRPackage->bodyAnimBlend.motionFlags, 8);
            x3_tiWordClearBits(&pMRPackage->bodyAnimBlend.motionFlags, 2);
        } else if (pMRPackage->bodyAnimBlend.position < pMRPackage->bodyAnimBlend.rangeMin) {
            pMRPackage->bodyAnimBlend.position = pMRPackage->bodyAnimBlend.rangeMax;
            x3_tiWordSetBits(&pMRPackage->bodyAnimBlend.motionFlags, 8);
            x3_tiWordClearBits(&pMRPackage->bodyAnimBlend.motionFlags, 2);
        } else {
            x3_tiWordClearBits(&pMRPackage->bodyAnimBlend.motionFlags, 8);
        }
    }
    pam = pMRPackage->pamData;
    if (pam != 0) {
        if (pam->upperLimit <= pMRPackage->bodyAnimBlend.position) {
            pMRPackage->bodyAnimBlend.position = pam->lowerLimit;
            x3_tiWordSetBits(&pMRPackage->bodyAnimBlend.motionFlags, 8);
        } else if (pMRPackage->bodyAnimBlend.position < pam->lowerLimit) {
            pMRPackage->bodyAnimBlend.position = pam->upperLimit;
            x3_tiWordSetBits(&pMRPackage->bodyAnimBlend.motionFlags, 8);
        } else {
            x3_tiWordClearBits(&pMRPackage->bodyAnimBlend.motionFlags, 8);
        }
    }
}

/* Advances the body blend position as tiMRPackageAdvanceAnim does, without the wrap: a position past either end only
 * sets flag 0x8 (and clears flag 0x2 at the range end), and the PAM limits only set or clear flag 0x8. */
void x3_tiMRPackageAdvanceAnimUnwrapped(TiMRPackage *pMRPackage) {
    TiXglCameraView *camera;
    TiPamData *pam;

    if (pMRPackage == 0) {
        x3_assertFailed(x3_tiPackageArgName, x3_tiSourceFileName, 434);
    }
    camera = x3_xglStudioGetCamera2(0);
    pMRPackage->bodyAnimBlend.position =
        pMRPackage->bodyAnimBlend.position + pMRPackage->bodyAnimBlend.speed * camera->advanceScale;
    if (pMRPackage->bodyAnimEntry != 0) {
        if (pMRPackage->bodyAnimBlend.rangeMax <= pMRPackage->bodyAnimBlend.position) {
            x3_tiWordSetBits(&pMRPackage->bodyAnimBlend.motionFlags, 8);
            if (pMRPackage->bodyAnimBlend.motionFlags & 2) {
                x3_tiWordClearBits(&pMRPackage->bodyAnimBlend.motionFlags, 2);
            }
        } else if (pMRPackage->bodyAnimBlend.position < pMRPackage->bodyAnimBlend.rangeMin) {
            x3_tiWordSetBits(&pMRPackage->bodyAnimBlend.motionFlags, 8);
            if (pMRPackage->bodyAnimBlend.motionFlags & 2) {
                x3_tiWordClearBits(&pMRPackage->bodyAnimBlend.motionFlags, 2);
            }
        } else {
            x3_tiWordClearBits(&pMRPackage->bodyAnimBlend.motionFlags, 8);
        }
    }
    pam = pMRPackage->pamData;
    if (pam != 0) {
        if (pam->upperLimit <= pMRPackage->bodyAnimBlend.position) {
            x3_tiWordSetBits(&pMRPackage->bodyAnimBlend.motionFlags, 8);
        } else if (pMRPackage->bodyAnimBlend.position < pam->lowerLimit) {
            x3_tiWordSetBits(&pMRPackage->bodyAnimBlend.motionFlags, 8);
        } else {
            x3_tiWordClearBits(&pMRPackage->bodyAnimBlend.motionFlags, 8);
        }
    }
}

/* Advances the face blend position by its speed times the camera advance scale, wrapping it at the range ends like the
 * body. */
void x3_tiMRPackageAdvanceFaceAnim(TiMRPackage *pMRPackage) {
    TiXglCameraView *camera;

    if (pMRPackage == 0) {
        x3_assertFailed(x3_tiPackageArgName, x3_tiSourceFileName, 490);
    }
    camera = x3_xglStudioGetCamera2(0);
    pMRPackage->faceAnimBlend.position =
        pMRPackage->faceAnimBlend.position + pMRPackage->faceAnimBlend.speed * camera->advanceScale;
    if (pMRPackage->faceAnimEntry != 0) {
        if (pMRPackage->faceAnimBlend.rangeMax <= pMRPackage->faceAnimBlend.position) {
            pMRPackage->faceAnimBlend.position = pMRPackage->faceAnimBlend.rangeMin;
            x3_tiWordSetBits(&pMRPackage->faceAnimBlend.motionFlags, 8);
            x3_tiWordClearBits(&pMRPackage->faceAnimBlend.motionFlags, 2);
        } else if (pMRPackage->faceAnimBlend.position < pMRPackage->faceAnimBlend.rangeMin) {
            pMRPackage->faceAnimBlend.position = pMRPackage->faceAnimBlend.rangeMax;
            x3_tiWordSetBits(&pMRPackage->faceAnimBlend.motionFlags, 8);
            x3_tiWordClearBits(&pMRPackage->faceAnimBlend.motionFlags, 2);
        } else {
            x3_tiWordClearBits(&pMRPackage->faceAnimBlend.motionFlags, 8);
        }
    }
}

/* The part of the camera that the advance functions read: the step at +0x5F4 (set to 1.0f when the camera is
 * initialized). */
/* Advances state B: position += speed * advanceScale, then sets flag 0x8 (and clears 0x2) past rangeMax or below
 * rangeMin, else clears 0x8. */
void x3_tiMRPackageAdvanceFaceAnimUnwrapped(TiMRPackage *pMRPackage) {
    TiXglCameraView *camera;

    if (pMRPackage == 0) {
        x3_assertFailed(x3_tiPackageArgName, x3_tiSourceFileName, 528);
    }
    camera = x3_xglStudioGetCamera2(0);
    pMRPackage->faceAnimBlend.position =
        pMRPackage->faceAnimBlend.position + pMRPackage->faceAnimBlend.speed * camera->advanceScale;
    if (pMRPackage->faceAnimEntry != 0) {
        if (pMRPackage->faceAnimBlend.rangeMax <= pMRPackage->faceAnimBlend.position) {
            x3_tiWordSetBits(&pMRPackage->faceAnimBlend.motionFlags, 8);
            if (pMRPackage->faceAnimBlend.motionFlags & 2) {
                x3_tiWordClearBits(&pMRPackage->faceAnimBlend.motionFlags, 2);
            }
        } else if (pMRPackage->faceAnimBlend.position < pMRPackage->faceAnimBlend.rangeMin) {
            x3_tiWordSetBits(&pMRPackage->faceAnimBlend.motionFlags, 8);
            if (pMRPackage->faceAnimBlend.motionFlags & 2) {
                x3_tiWordClearBits(&pMRPackage->faceAnimBlend.motionFlags, 2);
            }
        } else {
            x3_tiWordClearBits(&pMRPackage->faceAnimBlend.motionFlags, 8);
        }
    }
}

extern float tiMRPackageFloatConstantA;
extern float tiMRPackageFloatConstantB;
extern float tiMRPackageFloatConstantC;
extern float tiMRPackageFloatConstantD;
extern float tiMRPackageFloatConstantE;
void x3_tiMotionSolveLocalMatrices(TiMRPackage *pMRPackage);
void x3_tiMotionSolveFaceNodes(TiMRPackage *pMRPackage);
void x3_tiMotionSolvePoseRecord(TiMRPackage *pMRPackage, Matrix4 *globalMat);
void x3_tiMotionSolveGlobalMatrices(TiMRPackage *pMRPackage);
void x3_tiMRPackageSelectXstElement(TiMRPackage *pMRPackage);
void x3_tiMtnBlendUpdateLocal(TiMRPackage *pMRPackage);

/* Advances the package one frame: checks the version of every attached data block, runs the solve passes (the xst
 * playback when xstRecord is bound, else the local and face solves), then the blend, and sets the solver pass count
 * to 1. */
void x3_tiMRPackageAdvanceFrame(TiMRPackage *pMRPackage) {
    if (pMRPackage == 0) {
        x3_assertFailed(x3_tiPackageArgName, x3_tiSourceFileName, 567);
    }
    if (pMRPackage->globalMat == 0) {
        x3_assertFailed(x3_gTiMRPackageGlobalMatAssertText, x3_tiSourceFileName, 568);
    }
    if (pMRPackage->localMat == 0) {
        x3_assertFailed(x3_gTiMRPackageLocalMatAssertText, x3_tiSourceFileName, 569);
    }
    x3_tiWordClearBits(&pMRPackage->bodyAnimBlend.motionFlags, 32);
    x3_tiWordClearBits(&pMRPackage->faceAnimBlend.motionFlags, 32);
    if (!(2.3f <= pMRPackage->hrcData->version)) {
        x3_assertFailed(x3_gTiMRPackageHrcVersionAssertText, x3_tiSourceFileName, 575);
    }
    if (pMRPackage->bodyAnimEntry != 0) {
        if (!(1.2f <= pMRPackage->bodyAnimEntry->version)) {
            x3_assertFailed(x3_gTiMRPackageAnimVersionAssertText, x3_tiSourceFileName, 576);
        }
    }
    if (pMRPackage->faceAnimEntry != 0) {
        if (!(1.2f <= pMRPackage->faceAnimEntry->version)) {
            x3_assertFailed(x3_gTiMRPackageFaceAnimVersionAssertText, x3_tiSourceFileName, 577);
        }
    }
    x3_tiMRPackageSelectXstElement(pMRPackage);
    if (pMRPackage->xstRecord != 0) {
        x3_tiMotionSolvePoseRecord(pMRPackage, pMRPackage->xstRecord);
    } else {
        if (pMRPackage->bodyAnimEntry != 0) {
            if (1.4f <= pMRPackage->bodyAnimEntry->version) {
                x3_tiMotionSolveLocalMatrices(pMRPackage);
            }
        } else {
            x3_tiMotionSolveLocalMatrices(pMRPackage);
        }
        if (pMRPackage->faceAnimEntry != 0) {
            if (1.4f <= pMRPackage->faceAnimEntry->version) {
                x3_tiMotionSolveFaceNodes(pMRPackage);
            }
        } else {
            x3_tiMotionSolveFaceNodes(pMRPackage);
        }
    }
    if (pMRPackage->xstRecord != 0) {
        x3_tiMotionSolveGlobalMatrices(pMRPackage);
    } else {
        x3_tiMtnBlendUpdateLocal(pMRPackage);
        x3_tiMotionSolveGlobalMatrices(pMRPackage);
    }
    x3_tiMRPackageSetSolverPassCount(pMRPackage, 1);
}

/* Binds entry `index` of table A to state A and sets flag 0x40 of state A. */
void x3_tiMRPackageSelectEntryA(TiMRPackage *pMRPackage, unsigned int animEntryIndex) {
    OffsetTable *animTable;
    int animEntryOffset;

    animTable = pMRPackage->entryTableA;
    if (animTable == 0) {
        return;
    }
    if (animEntryIndex < animTable->count) {
        animEntryOffset = *(animTable->entryOffsets + animEntryIndex);
        x3_tiMRPackageSetAnimData(pMRPackage, BYTE_OFFSET(animTable, animEntryOffset));
        x3_tiWordSetBits(&pMRPackage->bodyAnimBlend.motionFlags, TI_MR_STATE_FLAG_ENTRY_BOUND);
    }
}

/* Stores table A (the argument), then binds entry `index` of it to state A as tiMRPackageSelectEntryA. */
void x3_tiMRPackageSetAnimTableAndEntry(TiMRPackage *pMRPackage, OffsetTable *animTable, unsigned int animEntryIndex) {
    int animEntryOffset;

    if (animTable == 0) {
        return;
    }
    if (animEntryIndex < animTable->count) {
        animEntryOffset = *(animTable->entryOffsets + animEntryIndex);
        x3_tiMRPackageSetAnimTable(pMRPackage, animTable);
        x3_tiMRPackageSetAnimData(pMRPackage, BYTE_OFFSET(animTable, animEntryOffset));
        x3_tiWordSetBits(&pMRPackage->bodyAnimBlend.motionFlags, TI_MR_STATE_FLAG_ENTRY_BOUND);
    }
}

/* Binds entry `index` of table B to state B and sets flag 0x40 of state B. */
void x3_tiMRPackageSelectEntryB(TiMRPackage *pMRPackage, unsigned int faceEntryIndex) {
    OffsetTable *faceTable;
    int faceEntryOffset;

    faceTable = pMRPackage->entryTableB;
    if (faceTable == 0) {
        return;
    }
    if (faceEntryIndex < faceTable->count) {
        faceEntryOffset = *(faceTable->entryOffsets + faceEntryIndex);
        x3_tiMRPackageSetFaceAnimData(pMRPackage, BYTE_OFFSET(faceTable, faceEntryOffset));
        x3_tiWordSetBits(&pMRPackage->faceAnimBlend.motionFlags, TI_MR_STATE_FLAG_ENTRY_BOUND);
    }
}

#include "quadword.h"

/*
 * Binds each dynamics node of the hierarchy to its solver body: the body's position takes the node's vector
 * (+0x90), the body gets the node pointer and gust 1.0, and the walk steps over the node's collision entries.
 */
void x3_tiMRPackageBindDynamics(TiMRPackage *pMRPackage, TiSolverBody *solverBodies) {
    TiHrcData *hrc;
    TiHrcDynamics *dynamics;
    TiSolverBody *solverBody;
    TiCollEntry *collEntries;
    unsigned int dynamicsIndex;

    pMRPackage->dynMat = solverBodies;
    if (solverBodies != 0) {
        hrc = pMRPackage->hrcData;
        dynamicsIndex = 0;
        dynamics = BYTE_OFFSET(hrc, hrc->dynamicsOffset);
        if (hrc->dynamicsCount != 0) {
            solverBody = solverBodies;
            do {
                QuadwordCopy(&solverBody->position, &dynamics->bodyPosition);
                dynamicsIndex++;
                solverBody->node = dynamics;
                solverBody->gust = 1.0f;
                solverBody++;
                collEntries = dynamics->entries;
                dynamics =
                    BYTE_OFFSET(collEntries, (dynamics->sphereCount + dynamics->matrixCount + dynamics->capsuleCount) *
                                                 sizeof(TiCollEntry));
            } while (dynamicsIndex < pMRPackage->hrcData->dynamicsCount);
        }
    }
}

/* Converts the source value (range[0]) of a motion state to the float at +8 of the state. */
void x3_XenoActorConvertSourceRecord(XenoMotionState *motionState) {
    motionState->frame = motionState->range[0];
}

/* The range words of an Xst header: min at +0xC and max at +0x10 (the state A range). */
struct TiXstRange {
    unsigned char unmodeled_00[0xC];
    int xstRangeMin; /* +0xC */
    int xstRangeMax; /* +0x10 */
};

/* Binds the Xst header to the package and takes its range as state A's range; 0 unbinds it. */
void x3_tiMRPackageSetXstHeader(TiMRPackage *pMRPackage, struct TiXstRange *xstHeader) {
    if (xstHeader != 0) {
        pMRPackage->xstData = xstHeader;
        x3_tiMRStateSetRange(&pMRPackage->bodyAnimBlend, xstHeader->xstRangeMin, xstHeader->xstRangeMax);
        return;
    }
    pMRPackage->xstData = 0;
}

/* Four-character tag of an Xst file record, read as one word and as its bytes. */
typedef union TiFourCC {
    unsigned int fourCC;
    unsigned char fourCCChars[4];
} TiFourCC;

/* The Xst file header that localMat points at: tag "XST ", the cluster count at +8, the first cluster at +0x40. */
typedef struct TiXstHeader {
    TiFourCC tag;
    unsigned char unmodeled_04[4];
    unsigned int clusterCount; /* +8 */
    unsigned char unmodeled_0C[0x34];
    struct TiXstCluster *firstCluster; /* +0x40 */
} TiXstHeader;

/* One cluster: tag "CLST", the float range (int fields) at +4 and +8, its size at +0xC, the flag at +0x18 and the
 * element offset at +0x1C. */
typedef struct TiXstCluster {
    TiFourCC tag;
    int clusterRangeMin; /* +4 */
    int clusterRangeMax; /* +8 */
    int clusterSize;     /* +0xC: the next cluster is size + 0xB0 bytes on */
    unsigned char unmodeled_10[8];
    int validFlag;  /* +0x18: must be 1 */
    int echrOffset; /* +0x1C: offset from the header to the element, 0 when none */
} TiXstCluster;

/* The element a cluster points at: tag "ECHR". */
typedef struct TiXstElement {
    TiFourCC tag;
} TiXstElement;

/* Assert and log messages of tiMRPackageSelectXstElement. */
const char x3_gTiMRPackageXstTagMessageText[24] = "*** Xst is not \"XST \"\n";
const char x3_gTiMRPackageClusterTagMessageText[32] = "*** Cluster is not \"CLST\"\n";
const char x3_gTiMRPackageXstCharMessageText[40] = "*** Xst has illegal character %d\n";
const char x3_gTiMRPackageElementTagMessageText[40] = "*** Element is not \"ECHR\" %c%c%c%c\n";

/*
 * Finds the cluster whose range holds the state A position and binds its element to xstRecord (0 when none); the
 * offset of the position inside that cluster goes to unmodeled_e8. A failed tag check prints its message and stops.
 */
void x3_tiMRPackageSelectXstElement(TiMRPackage *pMRPackage) {
    TiXstHeader *xstHeader;
    TiXstCluster *cluster;
    TiXstElement *xstElement;
    unsigned int i;

    xstHeader = pMRPackage->xstData;
    if (xstHeader != 0) {
        if (xstHeader->tag.fourCC != 0x20545358) {
            printf(x3_gTiMRPackageXstTagMessageText);
        } else {
            unsigned int clusterTotal = xstHeader->clusterCount;
            /* kept: the record pointer is cleared as one word; the word store decides the emitted code. */
            *(unsigned int *)&pMRPackage->xstRecord = 0;
            /* kept: the first cluster is computed at +0x40, not read from firstCluster; a pointer load changes the
             * code. */
            cluster = BYTE_OFFSET(xstHeader, 0x40);
            i = 0;
            if (clusterTotal != 0) {
                do {
                    if (cluster->tag.fourCC != 0x54534C43) {
                        printf(x3_gTiMRPackageClusterTagMessageText);
                        break;
                    }
                    if (cluster->validFlag != 1) {
                        printf(x3_gTiMRPackageXstCharMessageText, cluster->validFlag);
                        break;
                    }
                    if ((float)cluster->clusterRangeMin <= pMRPackage->bodyAnimBlend.position &&
                        pMRPackage->bodyAnimBlend.position <= (float)cluster->clusterRangeMax) {
                        if (cluster->echrOffset != 0) {
                            xstElement = BYTE_OFFSET(xstHeader, cluster->echrOffset);
                            pMRPackage->xstRecord = xstElement;
                            pMRPackage->unmodeled_e8 =
                                (int)(pMRPackage->bodyAnimBlend.position - (float)cluster->clusterRangeMin);
                            if (xstElement->tag.fourCC != 0x52484345) {
                                printf(x3_gTiMRPackageElementTagMessageText, xstElement->tag.fourCCChars[0],
                                       xstElement->tag.fourCCChars[1], xstElement->tag.fourCCChars[2],
                                       xstElement->tag.fourCCChars[3]);
                                pMRPackage->xstRecord = 0;
                            }
                        }
                        break;
                    }
                    cluster = BYTE_OFFSET(cluster, cluster->clusterSize + 0xB0);
                    i++;
                } while (i < xstHeader->clusterCount);
            }
        }
    }
}
