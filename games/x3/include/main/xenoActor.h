/* header_harvest: hand-maintained (X3 express integration; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_MAIN_XENOACTOR_H
#define INCLUDE_MAIN_XENOACTOR_H

/* Types owned by xenoActor.c and shared with other TUs (unified 2026-11-20 from the TU-local copies; offsets measured
 * with the compiler). */

#include "shared.h"
#include <stddef.h>
#include "main/TiMRPackage.h"
#include "main/undulate.h"

typedef struct XenoActor XenoActor;

/* Indices of XenoActor.rsrc: the model pack (.pxy, xenoActor.c reads it as PxyModelHeader *), the texture (.txy), the
 * hierarchy (.xhr, XenoActorAllocMatrices builds the matrices from it), the motion tables (.xap: slot n is
 * XAct_Rsrc_XAP + n, four motion tables, indices 4..7; indices 8 and 9 are the face channel) and a few entries
 * xenoActor.c reads as pointers. The names of the first seven are those of the original's asserts; no assert names the
 * rest. */
enum XActRsrc {
    XAct_Rsrc_MDL,
    XAct_Rsrc_TEX,
    XAct_Rsrc_XHR,
    XAct_Rsrc_3,   /* entry passed to tiMRPackageSetAnimData */
    XAct_Rsrc_XAP, /* OffsetTable * of slot 0 */
    XAct_Rsrc_5,
    XAct_Rsrc_XAP_Ext2,
    XAct_Rsrc_7,
    XAct_Rsrc_SlotEntry,   /* slot 4, read as an int entry (the motion set's second entry) */
    XAct_Rsrc_SlotTableB,  /* slot 5, read as another table */
    XAct_Rsrc_PAM,         /* non-zero when a PAM pose is active */
    XAct_Rsrc_EntryTableC, /* tiMRPackage range entry C */
    XAct_Rsrc_Count,
    /* The object animation: the word at +0x53C after two unused entries, written through rsrc[14] by
     * src/main/XstAnimTest.c and read as XenoActor.xstHeader. */
    XAct_Rsrc_XST = 14
};

/* XenoActor.drawFlags bits that ov02 sets: the actor is hidden, or fading (set by a fade's start). */
#define ACTOR_STATE_HIDDEN 0x4
#define ACTOR_STATE_FADING 0x10000

/* Transform block at +0x70 of the motion hierarchy (the table at actor +0x710). */
typedef struct XenoTransform {
    unsigned char unmodeled_00[4];
    float translation[3]; /* +0x04 */
    float rotationX;      /* +0x10 */
    float rotationY;      /* +0x14 */
    float rotationZ;      /* +0x18 */
    float scale[3];       /* +0x1C */
    unsigned char unmodeled_28[0x44 - 0x28];
    float point[3]; /* +0x44 */
} XenoTransform;

/* Per-joint record of an actor; the translation is accessed through the vector union (the original's float/word
 * access). It is the actor's view of the solver body of the animation library (TiSolverState, the package's dynMat):
 * the members after the translation follow that record, so that both views have one size and one stride on every
 * host. */
typedef struct XenoJointRecord {
    float row0[4];
    DoublewordVector4 translation; /* +0x10 */
    float rest[4];                 /* +0x20: the accumulated correction of the solver body */
    TiHrcDynamics *node;           /* +0x30: the solver body's node */
    float gust;                    /* +0x34 */
    unsigned char unmodeled_38[0x8];
} XenoJointRecord;
_Static_assert(sizeof(XenoJointRecord) == sizeof(struct TiSolverState), "the two views of a dynamics node");
_Static_assert(offsetof(XenoJointRecord, translation) == offsetof(struct TiSolverState, position), "solver position");

/* Motion hierarchy (HRC) of an actor (actor->table). */
typedef struct XenoHrc {
    unsigned char unmodeled_00[0xC];
    unsigned int numTransform; /* +0x0C */
    int leadCountA;            /* +0x10 */
    int leadCountB;            /* +0x14 */
    int leadCountC;            /* +0x18 */
    int focus;                 /* +0x1C */
    int jointRecordCount;      /* +0x20 */
    unsigned int jointCount;   /* +0x24 */
    unsigned char unmodeled_28[0x3C - 0x28];
    unsigned int count; /* +0x3C */
    unsigned char unmodeled_40[0x4C - 0x40];
    int dataOffset; /* +0x4C */
    unsigned char unmodeled_50[0x5C - 0x50];
    unsigned int flags; /* +0x5C */
    unsigned char unmodeled_60[0x70 - 0x60];
    XenoTransform transform; /* +0x70 */
} XenoHrc;

typedef struct XenoMatrix {
    float m[4][4];
} XenoMatrix;

/* The 0x180-byte light set of an actor: the battle actors copy it whole (unitCreateSide in X2 src/ov01/unit_cmd.c), and
 * uwamonoLightBlendStep blends the vectors. */
typedef struct XenoLight {
    float directions[3][4]; /* +0x00 */
    unsigned char unmodeled_30[0x70 - 0x30];
    float colors[3][4]; /* +0x70 */
    unsigned char unmodeled_a0[0xD0 - 0xA0];
    float ambient[4]; /* +0xD0 */
    unsigned char unmodeled_e0[0xF0 - 0xE0];
    float fourthDirection[4];               /* +0xF0 */
    u64 unmodeled_100[(0x12C - 0x100) / 8]; /* copied as doublewords with the rest of the block */
    unsigned char unmodeled_128[4];
    float intensity; /* +0x12C */
    u64 unmodeled_130[(0x180 - 0x130) / 8];
} XenoLight;

/* The actor of a map object, a battle unit or a cut-scene model: one record of the pool of src/main/xenoActor.c
 * (0x6D0 bytes each on the console). Names of the original's asserts are used where the code shows them. The offsets
 * in the comments are the console's. On a 64-bit host the record grows: the resource set, the matrix buffers, the
 * motion package and the collision object hold real pointers, and every reader goes through the members. */
struct XenoActor {
    unsigned short attr; /* +0x000: bit 0 = live pool record; 0 marks a free one */
    unsigned char unmodeled_002[0x4 - 0x2];
    union {
        int unmodeled_004; /* +0x004: cleared by the actor init */
        int shape;         /* +0x004: the shape of the collision body of a map unit's actor: 0 cylinder, 1 box */
    };
    unsigned char unmodeled_008[0x10 - 0x8];
    union {
        struct {
            union {
                float unmodeled_010; /* +0x010: 0.3 in the actor init */
                float radius;        /* +0x010: the radius of the actor's circle and drop shadows and of its fade */
            };
            float height; /* +0x014: the vertical bound of the body (extents.y), read by the path agents */
            unsigned char unmodeled_018[0x20 - 0x18];
        };
        Vector4 extents; /* +0x010: the size of the body of a map unit's actor: x radius or width, y height, z depth, w
                            the radius of the box */
    };
    DoublewordAlignedVector4 position; /* +0x020 */
    Vector4 previousPosition;          /* +0x030: copy of the row at 0x20 (x and z before this frame's move) */
    float angle[4];                    /* +0x040: copy of rotation, its three angles wrapped into [0, 2*pi) */
    DoublewordAlignedVector4 rotation; /* +0x050: y is the facing angle */
    Vector4 vector60;                  /* +0x060: its w is 1.0 in the actor init */
    DoublewordAlignedVector4 vector70; /* +0x070: copied with ld/sd in the original */
    DoublewordAlignedVector4 scale;    /* +0x080 */
    int drawFlags;                     /* +0x090 */
    float alpha;                       /* +0x094 */
    float cameraFalloff;               /* +0x098: 1.0 in the actor init */
    short shadowKind;                  /* +0x09C: shadow kind 1..9, cleared by the actor init */
    unsigned char unmodeled_09e[0xA0 - 0x9E];
    union {
        float unmodeled_0a0; /* +0x0A0 */
        float shadowStrength; /* +0x0A0: the strength of the shadow, 0..1 (the alpha of the shadow is 90 times it) */
    };
    int renderLevel;         /* +0x0A4: the render level the draw passes to pxyAddRenderLevel */
    float animTime;          /* +0x0A8: animation time passed to the draw */
    float unmodeled_0ac;     /* +0x0AC: 1.0 in the actor init */
    float localMatrix[4][4]; /* +0x0B0: the actor's own matrix, used when overrideMatrix is 0 */
    float focusX;            /* +0x0F0 */
    float focusY;            /* +0x0F4 */
    union {
        float unmodeled_0f8; /* +0x0F8: cleared by the actor init */
        float groundHeight;  /* +0x0F8: the ground height the shadow and the track callers take */
    };
    float unmodeled_0fc;     /* +0x0FC: shadow offset y, sort offset */
    float sweepPhase;        /* +0x100: clip sweep phase, written by the sweep keys of the object animation */
    float sweepSpeed;        /* +0x104 */
    float clipValue;         /* +0x108 */
    short sweepActive;       /* +0x10C */
    short moveState;         /* +0x10E */
    float clipPlaneScale;    /* +0x110 */
    float clipValue3;        /* +0x114 */
    float unmodeled_118;     /* +0x118: height offset added to the y of the model position */
    float shadowPlaneA;      /* +0x11C: cleared by the actor init */
    float shadowPlaneB;      /* +0x120 */
    float unmodeled_124;     /* +0x124: 0.5 in the actor init */
    float unmodeled_128;     /* +0x128: -1.0 in the actor init */
    float unmodeled_12c;     /* +0x12C: 1.0 in the actor init */
    int unmodeled_130;       /* +0x130 */
    float alphaScale;        /* +0x134: distance fade factor of the draw xglFontCmdAlpha (measured from X3 asm) */
    float fadeRadius;        /* +0x138: radius override of the camera fade, 0 = use the pack sphere */
    float unmodeled_13c;     /* +0x13C */
    XenoLight light;         /* +0x140: the light set the actor init defaults (xglLightSetDefaults) */
    float fogDistances[4];   /* +0x2C0 */
    union {
        struct {
            float colorBlock[3];             /* +0x2D0 */
            unsigned char unmodeled_2dc[0x4];
        };
        DoublewordAlignedVector4 fogColour; /* +0x2D0: the fog colour the light code copies in (xenoActorLightBindActor) */
    };
    Vector4 localPosition; /* +0x2E0: the vector the draw path copies the position into and transforms by localMatrix */
    unsigned int visibility[8];     /* +0x2F0 */
    unsigned int subVisibility[8];  /* +0x310 */
    unsigned int geometryMask[8];   /* +0x330: one bit per model geometry (set when its flag 0x100000 is), 0xFF bytes in
                                       the actor init */
    unsigned char partAlpha[0x100]; /* +0x350: per-part alpha bytes, 0xFF in the actor init */
    unsigned char
        *partFlags; /* +0x450: byte table of the stage parts, set by XenoActorSetPartFlags, cleared by the actor init */
    float *partWeights; /* +0x454: weight table of the stage parts, set by XenoActorSetPartWeights */
    unsigned char unmodeled_458[0x460 - 0x458];
    AlignedVector4 clipPlaneA; /* +0x460 */
    AlignedVector4
        clipPlaneSecondA;      /* +0x470: the row after clipPlaneA (plane argument of the second pxyAddClipPlanePair) */
    AlignedVector4 clipPlaneB; /* +0x480 */
    AlignedVector4
        clipPlaneSecondB; /* +0x490: the row after clipPlaneB (angle argument of the second pxyAddClipPlanePair) */
    Vector4 clipRotation; /* +0x4A0: the rotation rows pxySetClipPlaneWithAngle fills */
    DoublewordAlignedVector4 sourceBlock; /* +0x4B0: 0xFF in the actor init */
    void *overrideMatrix;                 /* +0x4C0 */
    struct XenoActor *parent;             /* +0x4C4 */
    short attachSlotIndex;                /* +0x4C8: slot of the attachment, -1 after the init */
    unsigned char unmodeled_4ca[0x2];
    struct XenoActor *children[8];        /* +0x4CC */
    unsigned int resetFlags;              /* +0x4EC */
    float frame;                          /* +0x4F0: loop frame of the current motion (the cached play position) */
    short currentMotionSlot;              /* +0x4F4 */
    short currentMotionTable;             /* +0x4F6 */
    short requestedMotionSlot;            /* +0x4F8 */
    unsigned char unmodeled_4fa[2];
    float selectorRangeMin; /* +0x4FC: cached range minimum of package B's entry */
    short selectedEntry;    /* +0x500: selected entry of package B */
    unsigned char unmodeled_502[2];
    /* The resource set: pointers to the files the actor was made from (32-bit words in the original). The code
     * reaches the object animation at +0x53C as entry 14 (XAct_Rsrc_XST of src/main/XstAnimTest.c) and as xstHeader:
     * the union keeps the two names on one place whatever the size of a pointer. */
    union {
        void *rsrc[XAct_Rsrc_XST + 1]; /* +0x504 */
        struct {
            void *rsrcNamed[XAct_Rsrc_Count];
            void *rsrcUnused[XAct_Rsrc_XST - XAct_Rsrc_Count]; /* +0x534: always 0 */
            void *xstHeader; /* +0x53C: the object animation (.xst) of package B (tiMRPackageSetXstHeader) */
        };
    };
    void *pLocalMat;   /* +0x540: heap-5 buffers (names from the original asserts), one 0x40-byte matrix per hierarchy
                          transform */
    void *pGlobalMat;  /* +0x544 */
    void *pBlendMat;   /* +0x548 */
    void *partsMatrix; /* +0x54C: the parts matrix of the model pack, stored by the rebuild (tiMRPackageSetPartsMat) */
    void *pDynamics;   /* +0x550: heap-5 block of jointRecordCount * 64 bytes, bound by tiMRPackageBindDynamics */
    unsigned char unmodeled_554[0x560 - 0x554];
    /*
     * The actor's motion package (the original's motionPack, assert texts "pAct->motionPack.pHrcData / .pGlobalMat /
     * .pPartsInfo"): the animation library's own record, from +0x560 to +0x6A0. The actor's code names some of its
     * parts with names of its own, which the second arm of the union gives: the same members in the same order, so
     * that the two arms agree on every host (the asserts below the record hold it).
     */
    union {
        TiMRPackage motionPack; /* +0x560 */
        struct {
            int unmodeled_560[4]; /* the solver passes, the aim target node */
            int stateFlags;       /* +0x570: state A (bodyAnimBlend), its flag word */
            float stateSpeed;     /* +0x574 */
            unsigned char unmodeled_578[0x580 - 0x578];
            unsigned char shadowC[0x10]; /* +0x580: the play range of state A */
            Vector4 aimVector;           /* +0x590: the aim point of state A */
            Vector4 focusCopy;           /* +0x5A0: written from focusSource by XenoActorSetFocusTarget */
            Vector4 focusSource;         /* +0x5B0 */
            unsigned char unmodeled_5c0[0x620 - 0x5C0]; /* state B (faceAnimBlend) and the scale vector */
            struct TiOffsetEntry *motionKeys[4]; /* +0x620: body entry, body table, face entry, face table */
            struct XenoHrc *pHrcData;            /* +0x630: hrcData */
            void *motionPamData;                 /* +0x634: pamData */
            void *motionNodeTable;               /* +0x638: nodeTable */
            void *motionXstData; /* +0x63C: xstData; nonzero selects the position copy with the motion keys */
            void *xstEntry;      /* +0x640: xstRecord, the xst entry of the object animation (xenoActorApplyXstVisuals
                                    reads it) */
            void *xstEntryKey;   /* +0x644: eventSetRecord, the set record (EMAP) of the event that places the actor */
            int xstEntryIndex;   /* +0x648: xstFrameOffset, the index the visual curves are read at */
            struct XenoMatrix *focusMatrices;  /* +0x64C: localMat, the matrix block the focus is read from */
            struct XenoMatrix *jointMatrices;  /* +0x650: globalMat */
            struct XenoMatrix *motionBlendMat; /* +0x654: blendMat */
            void *motionPartsMat;              /* +0x658: partsMatrix, nonzero for a parts model */
            XenoJointRecord *jointRecords;     /* +0x65C: dynMat */
            float (*currentMatrix)[4]; /* +0x660: placeMat, the matrix the package is evaluated against (localMatrix) */
            unsigned char unmodeled_664[0x670 - 0x664];
            float unmodeled_670[(0x690 - 0x670) / 4]; /* the copy curves of the package */
            float motionTimeScale;                    /* +0x690: timeScale */
            void *pPartsInfo; /* +0x694: partsStates, 12-byte parts info entries, freed by XenoActorRelease */
            unsigned char unmodeled_698[0x6A0 - 0x698];
        };
    };
    /* +0x6A0: the collision object the actor init initializes (mapCollisionObjectInit). An array of one, so that the
     * callers that pass actor->collision to the probe keep passing its address. */
    MapCollisionObject collision[1];
};

/* The two arms of the motion package's union name the same places on every host. */
_Static_assert(offsetof(struct XenoActor, stateFlags) == offsetof(struct XenoActor, motionPack.bodyAnimBlend),
               "state A");
_Static_assert(offsetof(struct XenoActor, aimVector) == offsetof(struct XenoActor, motionPack.bodyAnimBlend.aimVector),
               "aim vector");
_Static_assert(offsetof(struct XenoActor, unmodeled_5c0) == offsetof(struct XenoActor, motionPack.faceAnimBlend),
               "state B");
_Static_assert(offsetof(struct XenoActor, motionKeys) == offsetof(struct XenoActor, motionPack.bodyAnimEntry),
               "motion entries");
_Static_assert(offsetof(struct XenoActor, pHrcData) == offsetof(struct XenoActor, motionPack.hrcData), "hierarchy");
_Static_assert(offsetof(struct XenoActor, motionXstData) == offsetof(struct XenoActor, motionPack.xstData), "xst data");
_Static_assert(offsetof(struct XenoActor, xstEntry) == offsetof(struct XenoActor, motionPack.xstRecord), "xst record");
_Static_assert(offsetof(struct XenoActor, xstEntryIndex) == offsetof(struct XenoActor, motionPack.xstFrameOffset),
               "xst frame");
_Static_assert(offsetof(struct XenoActor, focusMatrices) == offsetof(struct XenoActor, motionPack.localMat),
               "local matrices");
_Static_assert(offsetof(struct XenoActor, jointMatrices) == offsetof(struct XenoActor, motionPack.globalMat),
               "global matrices");
_Static_assert(offsetof(struct XenoActor, motionPartsMat) == offsetof(struct XenoActor, motionPack.partsMatrix),
               "parts matrices");
_Static_assert(offsetof(struct XenoActor, jointRecords) == offsetof(struct XenoActor, motionPack.dynMat),
               "dynamics nodes");
_Static_assert(offsetof(struct XenoActor, currentMatrix) == offsetof(struct XenoActor, motionPack.placeMat),
               "place matrix");
_Static_assert(offsetof(struct XenoActor, motionTimeScale) == offsetof(struct XenoActor, motionPack.timeScale),
               "time scale");
_Static_assert(offsetof(struct XenoActor, pPartsInfo) == offsetof(struct XenoActor, motionPack.partsStates),
               "parts states");
_Static_assert(offsetof(struct XenoActor, rsrc[XAct_Rsrc_XST]) == offsetof(struct XenoActor, xstHeader), "xst entry");

int x3_XenoActorIsDone(XenoActor *actor);
/* The matrix or the point of the node named nodeKey of the actor's motion package, in world space. 0 when the node is
 * not found. */
int x3_XenoActorMulMatrix(XenoActor *actor, u32 nodeKey, struct XenoMatrix *matrix, int useGlobalMatrix);
int x3_XenoActorMulVector(struct XenoActor *actor, u32 nodeKey, Vector4 *vector, int useGlobalMatrix);

/* One motion state of the actor's TiMRPackage channel block (TiMRPackage.c's TiMRState, 0x50 bytes). */
typedef struct XenoMotionState {
    int flags;    /* +0x00 */
    float speed;  /* +0x04 */
    float frame;  /* +0x08 */
    float value;  /* +0x0C */
    int range[2]; /* +0x10 */
    unsigned char unmodeled_18[8];
    Vector4 vectors[3]; /* +0x20 */
} XenoMotionState;

/* One joint key of an offset entry: the joint is chosen by the last key whose frame has been reached. */
typedef struct XenoJointKey {
    float frame; /* +0x0 */
    int jointId; /* +0x4 */
} XenoJointKey;

/* The joint key table of an offset entry (at keyTableOffset): its count, then the keys. */
typedef struct XenoJointKeyTable {
    int count;            /* +0x0 */
    XenoJointKey keys[1]; /* +0x4 */
} XenoJointKeyTable;

int x3_XenoActorReleaseChild(XenoActor *parent, XenoActor *child);

void x3_XenoActorSetFaceMode(XenoActor *actor, int selector);

void x3_XenoActorSetSolverPasses(XenoActor *actor, int value);

/* Default pool init: clears the counters, sets the scale to 1.0 and initializes the pool at XenoActorDefaultPool with
 * 128 records. */
unsigned char *x3_XenoActorPoolInitDefault(void);

/* Stores the stage-part flag table that XenoActorUpdatePartDistanceFade reads. */
void x3_XenoActorSetPartFlags(XenoActor *actor, unsigned char *visibilityFlags);

/* Stores the stage-part weight table that XenoActorUpdatePartDistanceFade reads (null = weight 1.0). */
void x3_XenoActorSetPartWeights(XenoActor *actor, float *partWeights);

/* Calls XenoActorSetMode only when motionSlot is not the current slot. */
void x3_XenoActorCheckMode(XenoActor *actor, int motionSlot);

/* Draws the root records of the active table (XenoActorDrawMotion), then their shadows when one has shadow mode 6 or 7
 * (ACT_DrawShadowBegin and ACT_DrawShadowEnd around actorDrawShadowByType). Clears gXenoActorSuppressFogFlag at the
 * end. */
void x3_XenoActorDisp(void);

/* Per-frame update of the active records: XenoActorUpdateJointAttach for every live record without drawFlags 0x400,
 * then, unless the hold flag is set, XenoActorUpdateTree for every live root record (no parent) without drawFlags
 * 0x400. */
void x3_XenoActorDoit(void);

/* PORT: begins the draws of a draw run between two logic frames (x3_StepDrawRun): the actors are
 * drawn from the copies that the logic frame's draws kept, in their order, each in its form at the
 * part of the logic frame reached (x3_StepReached). */
void x3_XenoActorDrawAgainBegin(void);
/* PORT: gives back any actor form shown for a picture and clears the per-picture actor places. */
void x3_XenoActorStepRestore(void);
/* PORT: the pose check of the actors (X3_STEP_POSE): at the start of logic frame logic, the form of
 * each actor shown at the part reached must be the form the logic frame before drew, and the pose
 * that the animation library produces again there must be the logic frame's pose to the bit. */
void x3_XenoActorStepAudit(unsigned long long logic, float reached);
/* PORT: the position of a motion clock that a picture at r (0 to 1) of a logic frame shows. way 0:
 * the logic frame's position frame at every r (a motion that begins); 1: along the way from from,
 * the position the logic frame before posed; 2: from from by advance times r, held at lower and
 * upper (a clock that started over shows its way on to the limit it passed). At r 1 it is frame. */
float x3_XenoActorPoseMoment(int way, float from, float frame, float advance, float lower, float upper, float r);
/* PORT: the place and turn that the next draw of the actors shows for an actor that takes its own
 * step on the pieces of a logic frame (the player): its matrix is made from them in place of the
 * matrix along its logic step. */
void x3_XenoActorStepPlace(struct XenoActor *actor, const Vector4 *position, const Vector4 *rotation);
/* PORT: the world position that a picture at r (0 to 1) of a logic frame shows for an actor: its
 * per-picture place (x3_XenoActorStepPlace) when it takes its own step, else its interpolated
 * position between the last two logic frames when paired, else actor->position. */
void x3_XenoActorStepShowPosition(const XenoActor *actor, float r, Vector4 *out);
/* PORT: a matrix of an actor's form on its way from from to to at r (0 to 1): the place and the
 * lengths of the rows along a line, the turn along the shorter arc. At r 1 it is to. */
void x3_XenoActorStepMatrixAt(float out[4][4], const float from[4][4], const float to[4][4], float r);

#endif
