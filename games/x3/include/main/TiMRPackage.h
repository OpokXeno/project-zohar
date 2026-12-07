/* header_harvest: hand-maintained (X3 express integration; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_MAIN_TIMRPACKAGE_H
#define INCLUDE_MAIN_TIMRPACKAGE_H

/* Types owned by main/tu337 and shared with other TUs (unified 2026-11-20 from the TU-local copies; offsets measured
 * with the compiler). */

#include "shared.h"
#include <stddef.h>
#include "main/TiDynamicsColl.h"

typedef struct OffsetTable OffsetTable;

/* Partial models of the owner's structs (src/main/TiMRPackage.c): only the fields this TU reads. */
typedef struct TiHrcData TiHrcData;

/* Dynamics node: the sphere and matrix entry counts (+0x1C, +0x20); the collision entries (16 bytes each) start at
 * +0xD0, sphere entries first. */
typedef struct TiHrcDynamics TiHrcDynamics;

/* The package: the solver pass count, the state blocks at +0x10 and +0x60, the entry of state A at +0xC0, the hierarchy
 * data at +0xD0 and the matrix and solver arrays at +0xEC, +0xF0 and +0xFC. */
typedef struct TiMRPackage TiMRPackage;

/* Row-major 4x4 float matrix. */
typedef struct TiMRState TiMRState;

typedef struct TiNodeTable TiNodeTable;

/* One entry of an offset table, bound to a state as its animation data. */
typedef struct TiOffsetEntry TiOffsetEntry;

typedef struct TiPamData TiPamData;

/* Solver body the collision lists push: the point (+0x10) and the accumulated correction (+0x20). Other fields are not
 * modeled here. */
typedef struct TiSolverState TiSolverState;

/*
 * Counted table of entries: the entry count sits at +8 and a table of byte
 * offsets, relative to the table itself, starts at +0xC.
 */
struct OffsetTable {
    unsigned char unmodeled_00[8];
    unsigned int count;  /* +0x08 */
    int entryOffsets[1]; /* +0x0C: byte offset of entry i from the table */
};

/* One joint of the hierarchy (0x60 bytes). The default translation is also the range the aim solver reads. */
typedef struct TiHrcJoint {
    int parent;
    float translationDefault[3];
    float orient[3];
    float rotationDefault[3];
    float scaleDefault[3];
    float scale[3];
    float rotationScale;
    int flags;
    unsigned char unmodeled_48[0x18];
} TiHrcJoint;

/* One locator of the hierarchy (0x40 bytes): its scale is at +0x28 and its flag word at +0x34. */
typedef struct TiHrcLocator {
    int parent;
    float translationDefault[3];
    float rotationDefault[3];
    float scaleDefault[3];
    float scale[3];
    int flags;
    unsigned char unmodeled_38[0x8];
} TiHrcLocator;

/*
 * The hierarchy data at +0xD0 of the package: the node counts and table offsets, the collision record
 * tables (spheres, matrix records and capsules, see TiDynamicsColl.h) and the nodes themselves. The struct below
 * reads two locators at +0x70 and the joints from +0x110 (stride 0x60); the solver and the drawing code read one
 * locator and the joints from +0xB0 (both readings agree for a file with hierarchy flag 0x8 set).
 */
struct TiHrcData {
    unsigned char unmodeled_00[0x4];
    float version; /* +4 */
    unsigned char unmodeled_08[0x4];
    unsigned int transformCount; /* +0xC: transforms of the hierarchy; the actor allocates one 0x40-byte matrix each */
    int jointCount;
    int joint2Count;
    int joint3Count;
    int skipCount;
    int dynamicsCount;
    int staticCount;
    int joint2Offset;
    int joint3Offset;
    int skipOffset;
    int dynamicsOffset;
    int staticOffset;
    unsigned int sphereCount; /* +0x3C */
    unsigned int matrixCount;
    unsigned int capsuleCount;
    int linkCellCount; /* +0x48: cells of the link table (tiDynamicsSolveCellPairs) */
    int sphereOffset;  /* +0x4C: offsets of the collision records from the data */
    int matrixOffset;
    int capsuleOffset;
    int linkCellOffset; /* +0x58: offset of the link table from the data */
    int flags;          /* +0x5C: bit 0x8 leaves one locator */
    int curveCount;  /* +0x60: copy-height curves of the hierarchy (0 when none) */
    int curveOffset; /* +0x64: offset of the curve block from the data */
    unsigned char unmodeled_68[8];
    TiHrcLocator locators[2]; /* +0x70 */
    unsigned char unmodeled_f0[0x20];
    TiHrcJoint joints[1]; /* +0x110 */
};

_Static_assert(sizeof(TiHrcJoint) == 0x60, "joint record of the hierarchy file");
_Static_assert(sizeof(TiHrcLocator) == 0x40, "locator record of the hierarchy file");
_Static_assert(offsetof(TiHrcData, locators) == 0x70, "locators of the hierarchy file");
_Static_assert(offsetof(TiHrcData, joints) == 0x110, "joints of the hierarchy file");

/* One dynamics node: 0xD0 bytes followed by its collision entries (sphereCount spheres, then matrixCount matrix
 * records, then capsuleCount capsules). The solver reads the first doubleword (parent and solverFlags) whole. */
struct TiHrcDynamics {
    union {
        unsigned long long header;
        struct {
            int parent;
            unsigned int solverFlags; /* +0x04: bits 0x1, 0x2, 0x4 lock the X, Y, Z Euler angle and bits 0x10 to 0x200
                                         enable the lower and upper limits (tiDynamicsNodeApplyLimits) */
        };
    };
    float normalScale;          /* +0x08 */
    float biasY;                /* +0x0C */
    float damping;              /* +0x10: the accumulator is scaled by it after each step */
    float pullScale;            /* +0x14: how strongly the point is pulled to its target */
    float timeStep;             /* +0x18: multiplies the wind push (tiWindDirApply) */
    unsigned int sphereCount;   /* +0x1C */
    unsigned int matrixCount;   /* +0x20 */
    unsigned int capsuleCount;  /* +0x24 */
    int flags;                  /* +0x28: bit 0x2 is the object mode bit */
    float weight;               /* +0x2C */
    Vector4 translationDefault; /* +0x30 */
    float orient[3];            /* +0x40 */
    unsigned char unmodeled_4C[0x4];
    float rotationDefault[3]; /* +0x50 */
    unsigned char unmodeled_5C[0x4];
    float scaleDefault[3]; /* +0x60 */
    unsigned char unmodeled_6C[0x4];
    float scale[3]; /* +0x70 */
    unsigned char unmodeled_7C[0x90 - 0x7C];
    Vector4 bodyPosition; /* +0x90 */
    unsigned char unmodeled_A0[0xD0 - 0xA0];
    TiCollEntry entries[0]; /* +0xD0 */
};

/*
 * One state block, reached at +0x10 (state A) and +0x60 (state B) of TiMRPackage.
 * Its first word is a flag word: the advance functions test bits 0x2, 0x8 and
 * 0x20 of it and the table selectors set bit 0x40. `speed` (+4) is the rate the
 * advance functions multiply by the global step; `position` (+8) is the value
 * they accumulate and compare with the range. The block size of 0x50 follows
 * from the second block's offset. `value` (+0xC) is stored by tiMRStateSetValue and
 * passed by XenoActorSetBlendFrames (and its B variant) to the channel blocks
 * of XenoActor at +0x650 and +0x6A0; no reader of it is found in this TU.
 * State A also holds the aim target of tiMotionAimTarget (flag 0x10 applies its angle): the world
 * position to aim at, the smoothing bounds and the current rotations.
 */
struct TiMRState {
    union {
        long long flagsAndSpeed; /* +0x0: the doubleword of the two, tested whole by tiMtnBlend */
        struct {
            int motionFlags; /* +0x0: flag word (tiWordSetBits/tiWordClearBits) */
            float speed;     /* +4 */
        };
    };
    float position;
    float channelValue;
    int rangeMin; /* +0x10: the range of the advance (tiMRStateSetRange) */
    int rangeMax; /* +0x14 */
    unsigned char unmodeled_18[0x8];
    Vector4 aimVector;  /* +0x20 */
    float aimBounds[4]; /* +0x30 */
    float aimRotateX;   /* +0x40 */
    float aimAngle;     /* +0x44 */
    float aimRotateZ;   /* +0x48 */
    unsigned char unmodeled_4C[0x4];
};

/* One copy-height curve of the package (16 bytes): the value it held before the matrix arrays were swapped (written by
 * TiMtnBlend), the sampled value and the duration (end time minus start) of the curve. The duration of the first curve is
 * added to the global matrix heights by tiMotionApplyCopyHeight. */
typedef struct TiPackageCurve {
    float swappedValue; /* +0x00: receives sampledValue when TiMtnBlend swaps a matrix array with blendMat */
    float sampledValue; /* +0x04 */
    float unmodeled_08;
    float duration; /* +0x0C */
} TiPackageCurve;

/*
 * The package (0x140 bytes: the initializer memsets 0x140). The solver pass count, the target node of the aim at +0x04,
 * the two state blocks, the scale vector, the entry and table pointers of each state, the hierarchy pointer and
 * the matrix and solver arrays at +0xEC, +0xF0, +0xF4 and +0xFC are evidenced.
 */
struct TiMRPackage {
    int solverPassCount; /* +0x00: dynamics solve passes per frame (tiMRPackageSetSolverPassCount; 1 after the
                            initializer) */
    int targetNode;      /* +0x04: node index that the aim solver targets (0x1D after the initializer) */
    unsigned char unmodeled_08[8];
    TiMRState bodyAnimBlend; /* +0x10 */
    TiMRState faceAnimBlend; /* +0x60 */
    float scale[3]; /* +0xB0: (1, 1, 1) after the initializer; multiplies the translation of the second locator */
    unsigned char unmodeled_bc[4];
    struct TiOffsetEntry
        *bodyAnimEntry; /* +0xC0: entry of state A; the update checks its version float as pAnimData (xac) */
    struct OffsetTable *entryTableA; /* +0xC4: offset table of state A (tiMRPackageSelectAnimEntry) */
    struct TiOffsetEntry
        *faceAnimEntry; /* +0xC8: entry of state B; the update checks its version float as pFaceAnimData (fac) */
    struct OffsetTable *entryTableB; /* +0xCC: offset table of state B (tiMRPackageSelectFaceAnimEntry) */
    struct TiHrcData *hrcData;       /* +0xD0: pHrcData, version float at +4 */
    struct TiPamData *pamData;       /* +0xD4: parts animation data, its two shorts at +8 and +A bound state A */
    struct TiNodeTable *nodeTable;   /* +0xD8: pStatus, the node point table (tiMRPackageSetNodeTable) */
    void *xstData;                   /* +0xDC: header tagged "XST ": its ints at +0xC and +0x10 are the range of state A
                                        (tiMRPackageSetXstHeader) */
    void *xstRecord; /* +0xE0: the record of xstData that tiMRPackageSelectXstElement selected for the playback
                        position, 0 when none */
    void *eventSetRecord; /* +0xE4: the set record (EMAP) of the event that places the actor, written by
                             xenoActorEventUpdateSlots; xenoActorLight tests it */
    int xstFrameOffset;   /* +0xE8 */
    Matrix4 *localMat;  /* +0xEC: pLocalMat, one matrix per node (stored by tiMRPackageSetLocalMat) */
    Matrix4 *globalMat; /* +0xF0: pGlobalMat, the placed matrices (stored by tiMRPackageSetGlobalMat) */
    Matrix4 *blendMat;  /* +0xF4: the blend matrices (stored by tiMRPackageSetBlendMat) */
    void *partsMatrix;  /* +0xF8: stored by tiMRPackageSetPartsMat */
    struct TiSolverState
        *dynMat; /* +0xFC: pDynMat, one solver body per dynamics node (stored by tiMRPackageBindDynamics) */
    Matrix4 *placeMat; /* +0x100: the matrix the package is evaluated against (the actor stores its localMatrix here
                          before tiMRPackageAdvanceFrame, the aim solver reads it) */
    unsigned char unmodeled_104[0xC];
    TiPackageCurve copyCurves[2]; /* +0x110 and +0x120: the two copy-height curves, sampled by tiMotionSolveLocalMatrices */
    float timeScale;                   /* stored as 1.0f by tiDynamicsNodeSolveNext (name provisional) */
    struct XrgPartsState *partsStates; /* +0x134: one parts state per record of pamData (TiPartsAnim.c) */
    unsigned char unmodeled_138[0x8];
};

/* One entry of the indexed node table (0x1C bytes): its matrix index and transform. */
typedef struct TiNodeSlot {
    int matrixIndex;
    float offset[3];
    float rotation[3];
} TiNodeSlot;

/* Keyed node entry (0x20 bytes) of the node table when its version (threshold) is 1.1f or more: its id, matrix index,
 * offset and rotation. */
typedef struct TiNodeKey {
    u32 id;            /* +0x00 */
    int matrixIndex;   /* +0x04 */
    float offset[3];   /* +0x08 */
    float rotation[3]; /* +0x14 */
} TiNodeKey;

/* The node table at +0xD8 of the package: a format version (threshold) at +4 (below 1.1f the slots are indexed, else
 * the keys are searched by id), the entry count at +8 and the entries from +0x10. */
struct TiNodeTable {
    unsigned char unmodeled_00[4];
    float version;
    unsigned int count;
    unsigned char unmodeled_0C[4];
    TiNodeSlot slots[0];
};

/* Animation data of the first format (version below 1.4): the joint, second joint and dynamics tables. */
typedef struct TiXacTables1 {
    int jointCount;
    int joint2Count;
    int unmodeled_08;
    int dynamicsCount;
    int jointOffset;
    int joint2Offset;
    int unmodeled_18;
    int dynamicsOffset;
} TiXacTables1;

/* Animation data of the second format: it adds the skip, third joint and visibility tables. */
typedef struct TiXacTables2 {
    int jointCount;
    int joint2Count;
    int skipCount;
    int dynamicsCount;
    unsigned int visibilityCount;
    int joint3Count;
    int curveCount;     /* entry +0x28: the extra curve count read by the copy-height code (not a skip offset) */
    unsigned int flags; /* +0x2C: flag word of the entry, tested by the joint key update (xenoActor.c) */
    int jointOffset;
    int joint2Offset;
    int faceOffset; /* entry +0x38: the face stream offset */
    int dynamicsOffset;
    int visibilityOffset;
    int joint3Offset;
} TiXacTables2;

/*
 * One entry of an offset table, bound to a state as its animation data: the
 * per-frame update checks its version float at +4; its float range is at +8
 * (min) and +C (max). The tables from +0x10 have one of two layouts by version.
 */
struct TiOffsetEntry {
    unsigned char unmodeled_00[4];
    float version;  /* +4 */
    float rangeMin; /* +8 */
    float rangeMax; /* +C */
    union {
        TiXacTables1 first;
        TiXacTables2 second;
    } tables; /* +0x10 */
    int curveOffset;    /* +0x48: offset of the copy-height curve streams from the entry (second format) */
    int keyTableOffset; /* +0x4C: offset of the joint key table (count, then key records) from the entry */
};

/* The parts animation data at +0xD4 of the package: two shorts bound state A (lower at +8, upper at +A), the joint
 * curves follow from +0xC (tiPartsAnimSamplePose reads them). */
struct TiPamData {
    unsigned char unmodeled_00[8];
    short lowerLimit;        /* +8 */
    short upperLimit;        /* +A */
    int animPartCount;       /* +0xC: records of the parts table */
    unsigned char curves[0]; /* +0x10: the records follow */
};

/* One solver body (the pDynMat entry of a dynamics node, 0x40 bytes): the point, the accumulated correction and
 * the node. The vectors are DoublewordVector4 unions: the pair solvers copy and add them through the union, so
 * their stores carry alias set 0 (check.py). */
struct TiSolverState {
    unsigned char previous_position[0x10];
    DoublewordVector4 position;    /* +0x10 */
    DoublewordVector4 accumulator; /* +0x20 */
    struct TiHrcDynamics *node;    /* +0x30 */
    float gust;                    /* +0x34: wind gust factor, redrawn by the wind passes */
    unsigned char unmodeled_38[0x8];
};

#endif
