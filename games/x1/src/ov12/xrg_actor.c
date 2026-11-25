/*
 * OV12 original TU 80: 0x00a454f8..0x00a48548 (63 functions)
 */
#include "common.h"
#include "shared.h"
#include "main/act_1.h"
#include "main/nml_model_set.h"
#include "ov12/assert_prog.h"
#include "ov12/rg_actor_charid.h"
#include "ov12/rg_actor_motid.h"
#include "ov12/rg_battle_common_data.h"
#include "ov12/rg_debug_flags.h"
#include "ov12/rg_draw.h"
#include "ov12/rg_error.h"
#include "main/xgl_thread.h"
#include "ov12/rg_filesys.h"
#include "ov12/rg_get_frame_time.h"
#include "ov12/rg_heap.h"
#include "ov12/rg_light.h"
#include "ov12/rg_matrices_effector.h"
#include "ov12/rg_vector.h"
#include "ov12/xrg_actor.h"
#include "ov12/xrg_rand_int.h"
#include "ov12/xrg_v_log.h"

/*
 * main/act_2.h declares ACT_setMotion2 with three parameters, but the call
 * sites in _SetMotionToXenoActorWithRgMotID pass the playback bits twice (a
 * fourth argument), so this TU declares the ACT_ functions it uses itself.
 */
extern void x1_ACT_initMotion(Actor *pXenoAct);
extern void x1_ACT_stepLogicFrame(void);
extern void x1_ACT_stepMotionActor(Actor *root, float reached);
extern void x1_ACT_initExMotion(Actor *pXenoAct, unsigned int slot, void *motion);
extern int x1_ACT_jointGetAccessories(Actor *pXenoAct, int jntID);
extern void x1_ACT_updateMotion(Actor *pXenoAct);
extern int x1_ACT_modelDraw(Actor *pXenoAct);
extern void x1_ACT_setMotion2(Actor *pXenoAct, int motionId, int flags, int flagsAgain);
extern void x1_ACT_setArms(Actor *pChildXenoAct, Actor *pParentXenoAct, unsigned int accessoryId, int flags);
extern void x1_ACT_setModelWrapper(Actor *pXenoAct, int flags);
extern void x1_ACT_resetParent(Actor *pChildXenoAct, Actor *pParentXenoAct);
extern void x1_ACT_setHumanHand(Actor *pXenoAct, int hand);

/* Numbers of the original tables and limits. */
#define XENO_DAT_COUNT 25
#define RAW_JNT_DATA_COUNT 12
#define RAW_JNT_ROOT_INDEX 32 /* jointMap entry that roots a constraint effector */
#define RAW_JNT_TOP_INDEX 33  /* jointMap entry that tops it, and roots a combine effector */
#define XRG_ACTOR_MAX_JOINT_ELEMENTS 64
#define XRG_ACTOR_EFFECT_LIMIT 4     /* live effectors a bank accepts */
#define XRG_ACTOR_MODEL_FILE_COUNT 3 /* .xtx, .lex and .jnt of a model */
#define XRG_ACTOR_FILE_NAME_SIZE 64  /* stride of XrgActorEssenceGetFileName's name buffer */

/* Actor.animation.slot.flags: the motion has played to its end. */
#define XRG_MOTION_FLAG_ENDED 0x1000

/* Actor.flags: dropping the weapon also hides the actor. */
#define XRG_ACTOR_FLAGS_DROP_WEAPON 0x408

/* Actor.drawEnv.flags bits the setters raise. */
#define XRG_DRAWENV_TRANSPARENT 0x3
#define XRG_DRAWENV_LIGHT_COST 0x40
#define XRG_DRAWENV_HIDDEN 0x100

/* Actor.shadow_kind/shadowSize and drawEnv.renderLevel pairs. */
#define XRG_ACTOR_SHADOW_KIND 7
#define XRG_ACTOR_SHADOW_SIZE 0x30
#define XRG_ACTOR_LIGHT_COST_SHADOW_KIND 9
#define XRG_ACTOR_LIGHT_COST_SHADOW_SIZE 0x70
#define XRG_ACTOR_LIGHT_COST_RENDER_LEVEL 0x12

/* GS ALPHA register value (Cs - Cd) * As + Cd that XrgActorSetTransparent stores. */
#define XRG_ACTOR_BLEND_ALPHA 0x44

/* nmlModelSetRenderLevel level _ActorDrawFunction raises a child actor to. */
#define XRG_ACTOR_CHILD_RENDER_LEVEL 0x10

/* ACT_setMotion2 id flag of the weapon's motion bank (RgMotID from RG_MOT_WEAPON_BASE up). */
#define XRG_ACT_MOTION_ID_EXTENDED 0x100

/* ACT_setMotion2 playback bits built from smoothPlay and loopPlay. */
#define XRG_PLAY_SMOOTH 1
#define XRG_PLAY_LOOP 8

/* ACT_initExMotion slots. */
#define XRG_EX_MOTION_SLOT_ACTOR 0
#define XRG_EX_MOTION_SLOT_WEAPON 1

typedef struct XenoDatEntry {
    int charID;                /* 0x00 */
    int modelID;               /* 0x04: the model id ACT_create loads (0x2001, 0x2105, ...) */
    const char *m_pszOptFile;  /* 0x08: optional name XrgActorEssenceGetFileName appends as the fourth entry */
    const char *m_pszFileBase; /* 0x0C: base name XrgActorEssenceGetFileName copies when the essence has none;
                                  its assert text (actorAssertEntryModelNameNotNil) calls it m_pszMdlName */
} XenoDatEntry;

/*
 * The joint/skeleton data blob Actor.move points to: only the element count
 * _InitSkeMani reads back is named here.
 */
typedef struct SkeJointData {
    unsigned char unmodeled_00[6];
    unsigned short numElement; /* 0x06 */
} SkeJointData;

/* Each record begins with its actor/joint key, followed by the original
 * signed joint-remapping payload. The payload uses -1 as its list terminator.
 */
typedef struct XrgRawJntData {
    int id;
    int jntID;
    int jointMap[RAW_JNT_TOP_INDEX + 1];
} XrgRawJntData;

/* The actor-data table and the strings used with it. */
static XenoDatEntry s_aDatTbl_1[25];
extern const char x1_actorInvalidCharIdFormat[];   /* "invalid actor char ID = %d" */
extern const char x1_actorAlreadyDisposedFormat[]; /* "already disposed XrgActor %p" */
extern const char x1_actorOver32JointText[];
extern const char x1_actorCharEffectErrorFormat[];
static int nKataJnt_2;
extern const char x1_actorPakaPakaLogFormat[]; /* "actor %p Pakapaka %s -> %d : paka base %d" */
extern const char x1_actorPakaPakaLogThree[];  /* "3\n" */
extern const char x1_actorPakaPakaLogFour[];   /* "4\n" */
extern const char x1_actorAssertActorAndWeaponNotNil[];
extern const char x1_actorAssertEffectNotNil[];
extern const char x1_actorEffectJointLogFormat[];
extern const char x1_actorAssertEffectTypeInRange[];
extern const char x1_actorAssertEffectCountBelowFour[];
extern const char x1_actorAssertWeaponNotNil[];

/* Prototypes of functions used before their definition. */
void x1__LoadXenoActor(XrgActor *pActor, XrgActorEssence *pEss);
void x1__DupXenoActor(XrgActor *pDup, XrgActor *pActor);
void x1__SetMotUseXenoActor(XrgActor *pActor, int motion);
int x1__IsEndOfMotUseXenoActor(XrgActor *pActor);
void x1__DisposeUseXenoActor(XrgActor *pActor);
void x1__SkeManiGet(SkeMani *mani, RgMatrix matrix);
void x1__SkeManiSet(SkeMani *mani, RgMatrix matrix);
void x1__LoadXenoActorMdl(XrgActor *pActor, const char *pszMdlName);
void x1__InitXenoActor(XrgActor *pActor);
void x1__InitAfterLoadXenoActor(XrgActor *pActor);
void x1__AttachChildUseXenoActor(XrgActor *pParent, XrgActor *pChild, int eJntID);
void x1__DetachChildUseXenoActor(XrgActor *pParent, XrgActor *pChild);
void x1__DrawActor(void *pObject, RgDrawStudio *pStudio);
void x1__PassTime(XrgActor *pActor, float dt);
int x1__GetPakaPakaBaseJnt(int charID, int attachID);

const char x1_actorJointToAccIdErrorFormat[48] = "_ActJntToAccID_sub joint=%d error(%s:%d)";

const char x1_actorSourcePath[24] = "../xrg_actor.euc.c";

const char x1_actorAssertXenoActNotNil[16] = "pXenoAct != NIL";

const char x1_actorJointIdErrorFormat[40] = "joint id error (jnt:%d elm:%d)\nat %s %d";

const char x1_actorAssertJointHasMultipleElements[24] = "pJnt->numElement > 1";

/* The two diagnostics share a 48-byte pool, with the second starting at +16. */
const struct {
    char actorNotNil[16];
    char parentMatrixList[32];
} x1_actorAssertTexts = {"pActor != NIL", "parent mat list nul (char %d)"};

const char x1_actorAssertActorAndChildNotNil[32] = "pActor != NIL && pChild != NIL";

const char x1_actorAssertJointIdInRange[72] = "RG_ACTOR_JNT_LEFT_HAND <= (eJntID) && (eJntID) < RG_ACTOR_JNT_MAX";

const char x1_actorAssertSrcActorNotNil[24] = "pSrcActor != NIL";

const char x1_actorAssertActorXenoActNotNil[32] = "pActor->m_pXenoAct != NIL";

const char x1_actorAssertEssenceNotNil[16] = "pEss != NIL";

const char x1_actorAssertDupNotNil[16] = "pDup != NIL";

const char x1_actorAssertNewParentNotNil[24] = "pNewParent != NIL";

const char x1_actorCannotDeleteChildFormat[32] = "cannot delete %p from %p\n";

/* The table _ActJntToAccID_sub indexes: one accessory id per joint id. */
static int s_aJntIDToAccID_0[RG_ACTOR_JNT_MAX] = {0x18, 0x20, 0x19, 0x21, 0x1A, 0x22, 0x1B, 0x23, 0,    1,   2,
                                                  3,    4,    5,    6,    7,    0x11, 0x12, 0x0F, 0x10, 0x17};

int x1__ActJntToAccID_sub(int jntID, const char *sourceFile, int line) {
    if ((unsigned int)jntID >= RG_ACTOR_JNT_MAX) {
        x1_RgError(x1_actorJointToAccIdErrorFormat, x1_actorSourcePath, 62, jntID, sourceFile, line);
    }
    return s_aJntIDToAccID_0[jntID];
}

int x1_XrgActorJntIDtoAccID(int jntID) {
    return x1__ActJntToAccID_sub(jntID, x1_actorSourcePath, 71);
}

/*
 * Returns ACT_jointGetAccessories(pXenoAct, jntID); asserts that pXenoAct is
 * not null.
 */
int x1__AccIDToJoint(Actor *pXenoAct, int jntID) {
    if (pXenoAct == 0) {
        x1_assert_prog(x1_actorAssertXenoActNotNil, x1_actorSourcePath, 78);
    }
    return x1_ACT_jointGetAccessories(pXenoAct, jntID);
}

int x1__ActJntToJoint(Actor *pXenoAct, int jntID) {
    if (pXenoAct == 0) {
        x1_assert_prog(x1_actorAssertXenoActNotNil, x1_actorSourcePath, 86);
    }
    return x1__AccIDToJoint(pXenoAct, x1__ActJntToAccID_sub(jntID, x1_actorSourcePath, 87));
}

/* Returns the table entry for charID, or warns and returns 0. */
XenoDatEntry *x1__GetXenoDatEntry(int charID) {
    unsigned int i;

    for (i = 0; i < XENO_DAT_COUNT; i++) {
        if (s_aDatTbl_1[i].charID == charID) {
            return &s_aDatTbl_1[i];
        }
    }
    x1_RgWarn(x1_actorInvalidCharIdFormat, x1_actorSourcePath, 168, charID);
    return 0;
}

/*
 * Copies the manipulator's joint matrix into matrix, translation column
 * dropped. A manipulator whose actor has no parent also multiplies it by the
 * element-0 matrix (translation dropped too). With no actor, matrix is the
 * identity.
 */
void x1__SkeManiGet(SkeMani *mani, RgMatrix matrix) {
    Actor *pXenoAct;
    RgMatrix *jointMatrices;
    RgMatrix tmp;

    pXenoAct = mani->pXenoAct;
    if (pXenoAct != 0) {
        jointMatrices = pXenoAct->jointMatrices;
        if (pXenoAct->parent != 0) {
            x1_XrgCopyMatrix(matrix, jointMatrices[mani->elementIndex]);
            matrix[3] = 0.0f;
            matrix[7] = 0.0f;
            matrix[11] = 0.0f;
        } else {
            x1_XrgCopyMatrix(matrix, jointMatrices[mani->elementIndex]);
            x1_XrgCopyMatrix(tmp, jointMatrices[0]);
            matrix[3] = 0.0f;
            matrix[7] = 0.0f;
            matrix[11] = 0.0f;
            tmp[3] = 0.0f;
            tmp[7] = 0.0f;
            tmp[11] = 0.0f;
            x1_XrgMulMatrix(matrix, tmp, matrix);
        }
    } else {
        x1_XrgUnitMatrix(matrix);
    }
}

/*
 * Stores the manipulator's matrix (translation column dropped) into the
 * joint matrix block element. A manipulator whose actor has no parent first premultiplies
 * matrix by the inverse of the element-0 base matrix (translation dropped).
 */
void x1__SkeManiSet(SkeMani *mani, RgMatrix matrix) {
    Actor *pXenoAct;
    RgMatrix *jointMatrices;
    RgMatrix tmp;
    int elementIndex;
    int row;
    int col;

    pXenoAct = mani->pXenoAct;
    if (pXenoAct != 0) {
        elementIndex = mani->elementIndex;
        jointMatrices = pXenoAct->jointMatrices;
        if (pXenoAct->parent == 0) {
            x1_XrgCopyMatrix(tmp, jointMatrices[0]);
            tmp[3] = 0.0f;
            tmp[7] = 0.0f;
            tmp[11] = 0.0f;
            x1_XrgInvMatrix(tmp, tmp);
            x1_XrgMulMatrix(matrix, tmp, matrix);
        }
        for (col = 0; col < 3; col++) {
            for (row = 0; row < 4; row++) {
                jointMatrices[elementIndex][4 * row + col] = matrix[4 * row + col];
            }
        }
    }
}

/*
 * Binds pMani to element elmID of pXenoAct and returns 1. An element id at or
 * above the joint's element count is warned about and replaced by 1; ids of 0
 * or below return 0. A null pXenoAct clears the binding and returns 1.
 */
int x1__InitSkeMani(SkeMani *pMani, Actor *pXenoAct, int elmID, const char *sourceFile, int line) {
    int result;
    SkeJointData *pJointData;
    unsigned short numElement;

    pMani->get = x1__SkeManiGet;
    pMani->set = x1__SkeManiSet;
    if (pXenoAct != 0) {
        pJointData = pXenoAct->move;
        result = 0;
        if (elmID > 0) {
            numElement = pJointData->numElement;
            if (elmID >= numElement) {
                x1_RgWarn(x1_actorJointIdErrorFormat, x1_actorSourcePath, 256, elmID, numElement, sourceFile, line);
                if (pJointData->numElement < 2) {
                    x1_assert_prog(x1_actorAssertJointHasMultipleElements, x1_actorSourcePath, 257);
                }
                elmID = 1;
            }
            pMani->pXenoAct = pXenoAct;
            pMani->elementIndex = elmID;
            goto bound;
        }
    } else {
        pMani->pXenoAct = 0;
    bound:
        result = 1;
    }
    return result;
}

const char x1_actorAssertUnitNotNil[16] = "pUnit != NIL";

/*
 * Allocates a SkeMani record and binds it to pXenoAct's element elmID through
 * _InitSkeMani; the record is freed and NULL returned when the binding fails.
 */
SkeMani *x1__CreateSkeMani_sub(Actor *pXenoAct, int elmID, const char *sourceFile, int line) {
    SkeMani *pMani;

    pMani = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), sizeof(SkeMani), sourceFile, line);
    if (pMani == 0) {
        x1_assert_prog(x1_actorAssertUnitNotNil, x1_actorSourcePath, 272);
    }
    if (x1__InitSkeMani(pMani, pXenoAct, elmID, sourceFile, line) == 0) {
        x1_RgHeapFree(x1_InstanceOfRgHeap(), pMani, x1_actorSourcePath, 274);
        return 0;
    }
    return pMani;
}

const char x1_actorAssertEntryNotNil[16] = "pEntry != NIL";

/*
 * Allocates a SkeMani record bound through pXenoAct's accessory jntID (see
 * _AccIDToJoint); with no actor the record is left unbound. The record is freed
 * and NULL returned when the binding fails.
 */
SkeMani *x1__CreateAccMani_sub(Actor *pXenoAct, int jntID, const char *sourceFile, int line) {
    SkeMani *pMani;

    pMani = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), sizeof(SkeMani), x1_actorSourcePath, 285);
    if (pMani == 0) {
        x1_assert_prog(x1_actorAssertUnitNotNil, x1_actorSourcePath, 286);
    }
    if (pXenoAct != 0) {
        if (x1__InitSkeMani(pMani, pXenoAct, x1__AccIDToJoint(pXenoAct, jntID), sourceFile, line) == 0) {
            x1_RgHeapFree(x1_InstanceOfRgHeap(), pMani, x1_actorSourcePath, 291);
            return 0;
        }
    } else {
        if (x1__InitSkeMani(pMani, 0, 0, sourceFile, line) == 0) {
            x1_RgHeapFree(x1_InstanceOfRgHeap(), pMani, x1_actorSourcePath, 296);
            return 0;
        }
    }
    return pMani;
}

/* Releases the actor's resource files, ACT instance, effectors and children. */
void x1__DisposeUseXenoActor(XrgActor *pActor) {
    unsigned int i;
    unsigned int j;

    x1_XrgActorShownForget(pActor);

    if (pActor->resourceFiles[0] != 0) {
        x1_DisposeRgFileSysData_sub(pActor->resourceFiles[0], x1_actorSourcePath, 321);
    }
    if (pActor->resourceFiles[1] != 0) {
        x1_DisposeRgFileSysData_sub(pActor->resourceFiles[1], x1_actorSourcePath, 323);
    }
    if (pActor->resourceFiles[2] != 0) {
        x1_DisposeRgFileSysData_sub(pActor->resourceFiles[2], x1_actorSourcePath, 325);
    }
    if (pActor->resourceFiles[3] != 0) {
        x1_DisposeRgFileSysData_sub(pActor->resourceFiles[3], x1_actorSourcePath, 327);
    }
    if (pActor->pXenoAct != 0) {
        x1_ACT_dispose(pActor->pXenoAct);
    }
    for (i = 0; i < XRG_ACTOR_EFFECT_BANKS; i++) {
        for (j = 0; j < pActor->effectorCount[i]; j++) {
            x1_DisposeRgMatricesEffector(pActor->effector[i][j]);
        }
        pActor->effectorCount[i] = 0;
    }
    x1_DisposeRgVector(pActor->children, x1_actorSourcePath, 340);
    pActor->children = 0;
}

/*
 * _copy_matrix copies src into dst and drops its translation column
 * (elements 3, 7 and 11 of the 4x4 RgMatrix), giving dst a rotation-only
 * copy of src.
 */
static void _copy_matrix(RgMatrix dst, const RgMatrix src) {
    x1_XrgCopyMatrix(dst, src);
    dst[3] = 0.0f;
    dst[7] = 0.0f;
    dst[11] = 0.0f;
}

/*
 * _store_matrix copies src into dst but keeps dst's own translation column
 * and bottom-right element (elements 3, 7, 11 and 15 of the 4x4 RgMatrix),
 * so dst takes src's rotation while keeping its position.
 */
static void _store_matrix(RgMatrix dst, const RgMatrix src) {
    float m03;
    float m13;
    float m23;
    float m33;

    m03 = dst[3];
    m13 = dst[7];
    m23 = dst[11];
    m33 = dst[15];
    x1_XrgCopyMatrix(dst, src);
    dst[3] = m03;
    dst[7] = m13;
    dst[11] = m23;
    dst[15] = m33;
}

/*
 * The actors that the last logic frame advanced, for the pictures between two logic frames. An
 * actor moves by a step per logic frame and its picture goes along that step: the position and
 * the turn of a root actor are drawn between the values of the logic frame before and of this
 * one, and the pose is made again for the moment that the picture reaches. The logic keeps the
 * values it produced: the joint matrices are copied before the pose of the picture replaces them
 * and given back before the next logic frame.
 */
#define XRG_SHOWN_MAX 96
/* A root actor that moves further than this in one logic frame was placed, not stepped. */
#define XRG_SHOWN_JUMP 10.0f

typedef struct XrgShown {
    XrgActor *actor;
    unsigned int serial; /* the logic frame that last advanced the actor */
    int moves;           /* a root actor: its position and turn follow its local matrix */
    int pool;            /* the copy of its joint matrices in s_shownPool */
    unsigned int saved;  /* joint matrices copied, 0 while the actor holds the logic's values */
    float positionFrom[3];
    float positionTo[3];
    float rotationFrom;
    float rotationTo;
} XrgShown;

/* The actors in the order of their advance in the last logic frame, the stale ones before. */
static XrgShown s_shown[XRG_SHOWN_MAX];
static int s_shownCount;
static RgMatrix s_shownPool[XRG_SHOWN_MAX][XRG_ACTOR_MAX_JOINT_ELEMENTS];
static unsigned char s_shownPoolUsed[XRG_SHOWN_MAX];

/*
 * The actors attached to a root actor are posed with it. One that the list does not hold gets its
 * joint matrices copied here before the pose of the picture replaces them.
 */
#define XRG_SHOWN_KID_MAX 32

typedef struct XrgShownKid {
    Actor *actor;
    RgMatrix *matrices; /* the joint matrices that were copied */
    unsigned int saved;
} XrgShownKid;

static XrgShownKid s_shownKids[XRG_SHOWN_KID_MAX];
static int s_shownKidCount;
static RgMatrix s_shownKidPool[XRG_SHOWN_KID_MAX][XRG_ACTOR_MAX_JOINT_ELEMENTS];

static int _ShownFind(const XrgActor *pActor) {
    int i;

    for (i = 0; i < s_shownCount; i++) {
        if (s_shown[i].actor == pActor) {
            return i;
        }
    }
    return -1;
}

/* Whether the list holds the actor with its joint matrices copied. */
static int _ShownHolds(const Actor *pXenoAct) {
    int i;

    for (i = 0; i < s_shownCount; i++) {
        if (s_shown[i].actor->pXenoAct == pXenoAct && s_shown[i].saved != 0) {
            return 1;
        }
    }
    return 0;
}

/* Copies the joint matrices of the actors attached to a root that the list does not hold. */
static void _ShownSaveKids(const Actor *pRoot) {
    int c;

    for (c = 0; c < pRoot->childCount; c++) {
        Actor *pKid = pRoot->children[c];
        SkeJointData *pJntData;
        unsigned int count;
        int k;

        if (pKid == 0 || pKid->inUseId == 0 || pKid->jointMatrices == 0 || pKid->move == 0 || _ShownHolds(pKid)) {
            continue;
        }
        for (k = 0; k < s_shownKidCount && s_shownKids[k].actor != pKid; k++) {
        }
        if (k < s_shownKidCount || s_shownKidCount >= XRG_SHOWN_KID_MAX) {
            continue;
        }
        pJntData = pKid->move;
        count = pJntData->numElement;
        if (count > XRG_ACTOR_MAX_JOINT_ELEMENTS) {
            count = XRG_ACTOR_MAX_JOINT_ELEMENTS;
        }
        memcpy(s_shownKidPool[k], pKid->jointMatrices, count * sizeof(RgMatrix));
        s_shownKids[k].actor = pKid;
        s_shownKids[k].matrices = pKid->jointMatrices;
        s_shownKids[k].saved = count;
        s_shownKidCount++;
    }
}

/* Gives the attached actors the joint matrices that the logic produced. */
static void _ShownGiveBackKids(void) {
    int k;

    for (k = 0; k < s_shownKidCount; k++) {
        Actor *pKid = s_shownKids[k].actor;

        if (pKid->inUseId != 0 && pKid->jointMatrices == s_shownKids[k].matrices) {
            memcpy(pKid->jointMatrices, s_shownKidPool[k], s_shownKids[k].saved * sizeof(RgMatrix));
        }
    }
    s_shownKidCount = 0;
}

static void _ShownRemove(int index) {
    int i;

    s_shownPoolUsed[s_shown[index].pool] = 0;
    for (i = index; i < s_shownCount - 1; i++) {
        s_shown[i] = s_shown[i + 1];
    }
    s_shownCount--;
}

/* Gives the actor its place at the end of the list for this logic frame. Returns its record, or
 * 0 when the list is full. continued is set when the logic frame before advanced it too. */
static XrgShown *_ShownNote(XrgActor *pActor, int *continued) {
    XrgShown record;
    int index = _ShownFind(pActor);
    int pool;

    *continued = 0;
    if (index >= 0) {
        if (s_shown[index].serial == x1_RgShownSerial) {
            *continued = 1;
            return &s_shown[index];
        }
        record = s_shown[index];
        *continued = record.serial + 1 == x1_RgShownSerial;
        for (; index < s_shownCount - 1; index++) {
            s_shown[index] = s_shown[index + 1];
        }
        s_shown[s_shownCount - 1] = record;
        s_shown[s_shownCount - 1].serial = x1_RgShownSerial;
        return &s_shown[s_shownCount - 1];
    }
    if (s_shownCount >= XRG_SHOWN_MAX) {
        return 0;
    }
    for (pool = 0; pool < XRG_SHOWN_MAX && s_shownPoolUsed[pool]; pool++) {
    }
    memset(&s_shown[s_shownCount], 0, sizeof(XrgShown));
    s_shown[s_shownCount].actor = pActor;
    s_shown[s_shownCount].serial = x1_RgShownSerial;
    s_shown[s_shownCount].pool = pool;
    s_shownPoolUsed[pool] = 1;
    return &s_shown[s_shownCount++];
}

/* Takes an actor that is going away out of the list. */
static void _ShownForget(XrgActor *pActor) {
    int index = _ShownFind(pActor);

    if (index >= 0) {
        _ShownRemove(index);
    }
    for (index = 0; index < s_shownKidCount; index++) {
        if (s_shownKids[index].actor == pActor->pXenoAct) {
            s_shownKids[index] = s_shownKids[--s_shownKidCount];
            memcpy(s_shownKidPool[index], s_shownKidPool[s_shownKidCount], sizeof(s_shownKidPool[0]));
            break;
        }
    }
}

/* The record of a root actor's step: from where its logic frame before left it. */
static void _ShownMove(XrgShown *shown, const Actor *pXenoAct, int continued) {
    float dx = pXenoAct->position.x - shown->positionTo[0];
    float dy = pXenoAct->position.y - shown->positionTo[1];
    float dz = pXenoAct->position.z - shown->positionTo[2];

    if (continued && shown->moves && dx * dx + dy * dy + dz * dz <= XRG_SHOWN_JUMP * XRG_SHOWN_JUMP) {
        memcpy(shown->positionFrom, shown->positionTo, sizeof(shown->positionFrom));
        shown->rotationFrom = shown->rotationTo;
    } else {
        shown->positionFrom[0] = pXenoAct->position.x;
        shown->positionFrom[1] = pXenoAct->position.y;
        shown->positionFrom[2] = pXenoAct->position.z;
        shown->rotationFrom = pXenoAct->rotation.y;
    }
    shown->positionTo[0] = pXenoAct->position.x;
    shown->positionTo[1] = pXenoAct->position.y;
    shown->positionTo[2] = pXenoAct->position.z;
    shown->rotationTo = pXenoAct->rotation.y;
    shown->moves = 1;
}

/*
 * Re-poses the own joints of a paka-paka actor against the parent actor's joint matrices, then
 * runs each live effector. The poses of a picture between two logic frames make them again.
 */
static void _PoseAfterMotion(XrgActor *pActor, Actor *pXenoAct, XrgActor *pParent) {
    RgMatrix locals[XRG_ACTOR_MAX_JOINT_ELEMENTS];
    RgMatrix a;
    RgMatrix b;
    RgMatrix c;
    Actor *pParentAct;
    SkeJointData *pJntData;
    RgMatrix *pOwnMatrices;
    float *pRoot;
    RgMatrix *pParentMatrices;
    unsigned int numElement;
    unsigned int i;
    unsigned int j;

    pParentAct = pParent == 0 ? 0 : pParent->pXenoAct;
    /* Paka-paka joints: re-pose the own joints relative to the parent's joint matrices. */
    if (pActor->pakaPaka != 0 && pParentAct != 0) {
        nKataJnt_2 = pActor->pakaBaseJnt;
        pJntData = pXenoAct->move;
        pOwnMatrices = pXenoAct->jointMatrices;
        pParentMatrices = pParentAct->jointMatrices;
        if (pJntData != 0 && pParentMatrices != 0 && pOwnMatrices != 0) {
            pRoot = pOwnMatrices[1];
            x1__ActJntToJoint(pParentAct, pActor->attachID);
            if (pActor->pakaBaseMatrixSet == 0) {
                _copy_matrix(b, pParentMatrices[0]);
                _copy_matrix(a, pParentMatrices[nKataJnt_2]);
                x1_XrgMulMatrix(a, b, a);
                _copy_matrix(b, pRoot);
                x1_XrgInvMatrix(c, a);
                x1_XrgMulMatrix(pActor->pakaBaseMatrix, c, b);
                pActor->pakaBaseMatrixSet = 1;
            }
            numElement = pJntData->numElement;
            if (numElement > XRG_ACTOR_MAX_JOINT_ELEMENTS) {
                x1_RgWarn(x1_actorOver32JointText, x1_actorSourcePath, 456);
            }
            _copy_matrix(a, pRoot);
            x1_XrgInvMatrix(c, a);
            for (i = 1; i < numElement; i++) {
                _copy_matrix(a, pOwnMatrices[i]);
                x1_XrgMulMatrix(locals[i], c, a);
            }
            _copy_matrix(b, pParentMatrices[0]);
            _copy_matrix(a, pParentMatrices[nKataJnt_2]);
            x1_XrgMulMatrix(b, b, a);
            x1_XrgMulMatrix(b, b, pActor->pakaBaseMatrix);
            for (i = 1; i < numElement; i++) {
                x1_XrgMulMatrix(a, b, locals[i]);
                _store_matrix(pOwnMatrices[i], a);
            }
        }
    }
    /* Run each live effector; an empty slot is reported. */
    for (i = 0; i < XRG_ACTOR_EFFECT_BANKS; i++) {
        for (j = 0; j < pActor->effectorCount[i]; j++) {
            if (pActor->effector[i][j] != 0) {
                x1_RgMatricesEffectorJob(pActor->effector[i][j]);
            } else {
                x1_RgWarn(x1_actorCharEffectErrorFormat, x1_actorSourcePath, 487, pActor->charID, i, j);
            }
        }
    }
}

/*
 * Advances the actor's motion by dt (or by fixed 1/30 s frames in coma stepping),
 * places a root actor from its local matrix, re-poses the paka-paka joints
 * against the parent actor and runs the effectors.
 */
void x1__PassTime(XrgActor *pActor, float dt) {
    Actor *pXenoAct;
    XrgActor *pParent;
    XrgShown *shown;
    float step;
    float pieceDt;
    float pieceSince;
    int continued = 0;
    const float frameTime = 1.0f / 30.0f;

    if (pActor == 0) {
        x1_assert_prog(x1_actorAssertTexts.actorNotNil, x1_actorSourcePath, 371);
    }
    pXenoAct = pActor->pXenoAct;
    if (pXenoAct == 0) {
        return;
    }
    shown = x1_RgShownTrack ? _ShownNote(pActor, &continued) : 0;
    pParent = pActor->parent;
    if (pParent == 0) {
        pXenoAct->position.x = pActor->local[12];
        pXenoAct->position.y = pActor->local[13] - 1.5f;
        pXenoAct->position.z = pActor->local[14];
        pXenoAct->rotation.y = ZGS_DOUBLE_TO_FLOAT(atan2(-pActor->local[8], -pActor->local[10]));
        if (shown != 0) {
            _ShownMove(shown, pXenoAct, continued);
        }
    }
    /* Coma stepping: play one fixed frame each time 1/30 s has accumulated, else hold. */
    if (pActor->motionComaStep != 0) {
        step = pActor->motionComaStepAccum + dt;
        pActor->motionComaStepAccum = step;
        if (!(frameTime <= step)) {
            pXenoAct->animation.slot.speed = 0.0f;
        } else {
            pActor->motionComaStepAccum = step - frameTime;
            pXenoAct->animation.slot.speed = frameTime;
        }
    } else {
        pXenoAct->animation.slot.speed = dt;
    }
    /* The logic reads the pose of its whole logic frame, whatever part of it the picture shows:
     * the update produces it for a piece of the length one. */
    pieceDt = x1_Step.dt;
    pieceSince = x1_StepSince;
    if (x1_RgShownTrack) {
        x1_Step.dt = 1.0f;
        /* What follows the pose by the time gone by (swinging parts, the look) advances with the
         * pictures, which pose the actor again for each of them. A frame that is a whole logic
         * frame has no such picture: the update keeps its time. */
        if (!(x1_RgShownReached >= 1.0f && x1_RgShownTick)) {
            x1_StepSince = 0.0f;
        }
    }
    x1_ACT_updateMotion(pXenoAct);
    x1_Step.dt = pieceDt;
    x1_StepSince = pieceSince;
    _PoseAfterMotion(pActor, pXenoAct, pParent);
}

/* Takes an actor that is going away out of the list of the pictures between logic frames. */
void x1_XrgActorShownForget(XrgActor *pActor) {
    _ShownForget(pActor);
}

/* Forgets every actor: the loop that advanced them is left. */
void x1_XrgActorShownClear(void) {
    s_shownCount = 0;
    s_shownKidCount = 0;
    memset(s_shownPoolUsed, 0, sizeof(s_shownPoolUsed));
}

/*
 * Gives the actors the values of the logic: the joint matrices that the logic frame produced and
 * the position and turn of the step's end. Runs before a logic frame begins.
 */
void x1_XrgActorShownGiveBack(void) {
    int i;

    _ShownGiveBackKids();
    for (i = 0; i < s_shownCount; i++) {
        XrgShown *shown = &s_shown[i];
        Actor *pXenoAct = shown->actor->pXenoAct;

        if (pXenoAct == 0) {
            continue;
        }
        if (shown->saved != 0 && pXenoAct->jointMatrices != 0) {
            memcpy(pXenoAct->jointMatrices, s_shownPool[shown->pool], shown->saved * sizeof(RgMatrix));
        }
        shown->saved = 0;
        if (shown->moves && shown->serial == x1_RgShownSerial) {
            pXenoAct->position.x = shown->positionTo[0];
            pXenoAct->position.y = shown->positionTo[1];
            pXenoAct->position.z = shown->positionTo[2];
            pXenoAct->rotation.y = shown->rotationTo;
        }
    }
    x1_ACT_stepLogicFrame();
}

/*
 * Poses the actors that the last logic frame advanced for the part of it that the picture shows
 * (x1_RgShownReached): the roots go along their step, the motions are posed for that moment and
 * the effectors apply once more to the new pose without advancing.
 */
void x1_XrgActorShownPlace(void) {
    int i;

    if ((x1_RgShownReached >= 1.0f && x1_RgShownTick)) {
        return;
    }
    for (i = 0; i < s_shownCount; i++) {
        XrgShown *shown = &s_shown[i];
        Actor *pXenoAct = shown->actor->pXenoAct;
        SkeJointData *pJntData;
        unsigned int count;

        if (shown->serial != x1_RgShownSerial || pXenoAct == 0 || shown->saved != 0) {
            continue;
        }
        pJntData = pXenoAct->move;
        if (pJntData == 0 || pXenoAct->jointMatrices == 0) {
            continue;
        }
        count = pJntData->numElement;
        if (count > XRG_ACTOR_MAX_JOINT_ELEMENTS) {
            count = XRG_ACTOR_MAX_JOINT_ELEMENTS;
        }
        memcpy(s_shownPool[shown->pool], pXenoAct->jointMatrices, count * sizeof(RgMatrix));
        shown->saved = count;
    }
    /* The roots take their places first: the poses are built on the transform of the actor. */
    for (i = 0; i < s_shownCount; i++) {
        XrgShown *shown = &s_shown[i];

        if (shown->serial == x1_RgShownSerial && shown->moves && shown->actor->pXenoAct != 0) {
            Actor *pXenoAct = shown->actor->pXenoAct;

            pXenoAct->position.x = x1_RgShownBetween(shown->positionFrom[0], shown->positionTo[0]);
            pXenoAct->position.y = x1_RgShownBetween(shown->positionFrom[1], shown->positionTo[1]);
            pXenoAct->position.z = x1_RgShownBetween(shown->positionFrom[2], shown->positionTo[2]);
            pXenoAct->rotation.y = x1_RgShownBetweenAngle(shown->rotationFrom, shown->rotationTo);
        }
    }
    for (i = 0; i < s_shownCount; i++) {
        Actor *pXenoAct = s_shown[i].actor->pXenoAct;

        if (s_shown[i].serial == x1_RgShownSerial && s_shown[i].saved != 0 && pXenoAct->parent == 0) {
            _ShownSaveKids(pXenoAct);
        }
    }
    for (i = 0; i < s_shownCount; i++) {
        Actor *pXenoAct = s_shown[i].actor->pXenoAct;

        if (s_shown[i].serial == x1_RgShownSerial && s_shown[i].saved != 0 && pXenoAct->parent == 0) {
            /* The time since the pose of the picture before: the part of the logic frame on the
             * picture that starts it, the length of the picture after. */
            const float since = x1_StepSince;
            const int tick = x1_Step.tick;

            /* The time since the picture before is the length of this frame. What a logic frame
             * does once is the update's. */
            x1_StepSince = x1_StepFrameDt;
            x1_Step.tick = 0;
            x1_ACT_stepMotionActor(pXenoAct, x1_RgShownReached);
            x1_StepSince = since;
            x1_Step.tick = tick;
        }
    }
    x1_RgShownReplay = 1;
    for (i = 0; i < s_shownCount; i++) {
        XrgShown *shown = &s_shown[i];

        if (shown->serial == x1_RgShownSerial && shown->saved != 0) {
            _PoseAfterMotion(shown->actor, shown->actor->pXenoAct, shown->actor->parent);
        }
    }
    x1_RgShownReplay = 0;
}

RgFog *x1_s_pUseFog = 0;

/*
 * Applies the fog from s_pUseFog to the model draw when debug flag 2 is set.
 * Child actors also get the child render level.
 */
void x1__ActorDrawFunction(Actor *pXenoAct) {
    RgFog *pFog;
    Vector4 color;

    if (x1_InstanceOfRgDebugFlags()->flags[2] != 0) {
        pFog = x1_s_pUseFog;
        if (pFog != 0) {
            color.x = pFog->color[0];
            color.y = pFog->color[1];
            color.z = pFog->color[2];
            x1_nmlModelSetFogCol(&color);
            x1_nmlModelSetFogDist(pFog->dist[0], pFog->dist[1], pFog->dist[2], pFog->dist[3]);
            if (pXenoAct->parent != 0) {
                x1_nmlModelSetRenderLevel(XRG_ACTOR_CHILD_RENDER_LEVEL);
            }
        }
    }
}

void x1__DrawActor(void *pObject, RgDrawStudio *pStudio) {
    XrgActor *pActor = pObject;
    RgDrawStudio *pDrawStudio;

    if (pActor == 0) {
        x1_assert_prog(x1_actorAssertTexts.actorNotNil, x1_actorSourcePath, 527);
    }
    pDrawStudio = pStudio;
    x1_s_pUseFog = pDrawStudio->m_pFog;
    x1_ACT_modelDraw(pActor->pXenoAct);
}

void x1__SetMotionToXenoActorWithRgMotID(XrgActor *pActor, int rgMotID, int playbackParam) {
    if (rgMotID >= RG_MOT_WEAPON_BASE && pActor->weaponMotionActive != 0) {
        x1_ACT_setMotion2(pActor->pXenoAct, (rgMotID - RG_MOT_WEAPON_BASE) | XRG_ACT_MOTION_ID_EXTENDED, playbackParam,
                       playbackParam);
        return;
    }
    x1_ACT_setMotion2(pActor->pXenoAct, rgMotID, playbackParam, playbackParam);
}

/*
 * Starts motion on the actor's ACT instance with its pending smooth and loop
 * flags, which it then clears. Coma stepping is armed for VX02 motion 63 and
 * for AG04.
 */
void x1__SetMotUseXenoActor(XrgActor *pActor, int motion) {
    Actor *pXenoAct;
    int playbackParam;

    if (pActor == 0) {
        x1_assert_prog(x1_actorAssertTexts.actorNotNil, x1_actorSourcePath, 563);
    }
    pXenoAct = pActor->pXenoAct;
    if (pXenoAct != 0) {
        playbackParam = pActor->smoothPlay != 0;
        if (pActor->loopPlay != 0) {
            playbackParam |= XRG_PLAY_LOOP;
        }
        pActor->smoothPlay = 0;
        pActor->loopPlay = 0;
        if (pActor->parent == 0) {
            x1_ACT_initMotion(pXenoAct);
        }
        x1__SetMotionToXenoActorWithRgMotID(pActor, motion, playbackParam);
        pActor->motionID = motion;
        if (pActor->charID == RG_ACTOR_CHAR_VX02 && motion == 63 || pActor->charID == RG_ACTOR_CHAR_AG04) {
            pActor->motionComaStep = 1;
        } else {
            pActor->motionComaStep = 0;
        }
        pActor->motionComaStepAccum = 0.0f;
    }
}

/* Attaches pChild's ACT instance to pParent's joint eJntID through its accessory id. */
void x1__AttachChildUseXenoActor(XrgActor *pParent, XrgActor *pChild, int eJntID) {
    if (pParent == 0 || pChild == 0) {
        x1_assert_prog(x1_actorAssertActorAndChildNotNil, x1_actorSourcePath, 606);
    }
    if (!(RG_ACTOR_JNT_LEFT_HAND <= eJntID && eJntID < RG_ACTOR_JNT_MAX)) {
        x1_assert_prog(x1_actorAssertJointIdInRange, x1_actorSourcePath, 607);
    }
    if (pParent->pXenoAct == 0) {
        return;
    }
    if (pChild->pXenoAct == 0) {
        return;
    }
    x1_ACT_initMotion(pChild->pXenoAct);
    x1_ACT_allocMatrix(pChild->pXenoAct, -1);
    x1_ACT_setModelWrapper(pChild->pXenoAct, 0);
    x1_ACT_setArms(pChild->pXenoAct, pParent->pXenoAct, x1__ActJntToAccID_sub(eJntID, x1_actorSourcePath, 615), 0);
}

/* Detaches pChild's ACT instance from pParent's and clears pParent's human hand. */
void x1__DetachChildUseXenoActor(XrgActor *pParent, XrgActor *pChild) {
    if (pParent == 0 || pChild == 0) {
        x1_assert_prog(x1_actorAssertActorAndChildNotNil, x1_actorSourcePath, 623);
    }
    if (pParent->pXenoAct == 0) {
        return;
    }
    if (pChild->pXenoAct == 0) {
        return;
    }
    x1_ACT_resetParent(pChild->pXenoAct, pParent->pXenoAct);
    x1_ACT_setHumanHand(pParent->pXenoAct, 0);
}

/* Returns 1 when no motion is set (motionID -1) or the current slot has ended, else 0. */
int x1__IsEndOfMotUseXenoActor(XrgActor *pActor) {
    Actor *pXenoAct = pActor->pXenoAct;

    if (pActor->motionID == -1) {
        return 1;
    }
    if (pXenoAct == 0 || (pXenoAct->animation.slot.flags & XRG_MOTION_FLAG_ENDED) == 0) {
        return 0;
    }
    return 1;
}

/* Does nothing. */
void x1__DumpHead(RgFileSysData *pFile) {}

const char x1_actorAssertModelNameNotNil[18] = "pszMdlName != NIL";

const char x1_actorTextureExtension[5] = ".xtx";

const char x1_actorLexExtension[5] = ".lex";

const char x1_actorJointExtension[5] = ".jnt";

/*
 * Reads the model's .xtx, .lex and .jnt files. The .lex file (duplicated) gives
 * the model resource, the .xtx the matrix resource and the .jnt the joint data.
 */
void x1__LoadXenoActorMdl(XrgActor *pActor, const char *pszMdlName) {
    Actor *pXenoAct;
    char szFileName[XRG_ACTOR_MODEL_FILE_COUNT][128];
    RgFileSysData *pFile;
    RgFileSysData *pJoint;
    RgFileSysData *pDup;

    if (pActor == 0) {
        x1_assert_prog(x1_actorAssertTexts.actorNotNil, x1_actorSourcePath, 681);
    }
    if (pszMdlName == 0) {
        x1_assert_prog(x1_actorAssertModelNameNotNil, x1_actorSourcePath, 682);
    }
    pXenoAct = pActor->pXenoAct;
    if (pXenoAct == 0) {
        x1_assert_prog(x1_actorAssertXenoActNotNil, x1_actorSourcePath, 685);
    }
    strcat(strcpy(szFileName[0], pszMdlName), x1_actorTextureExtension);
    strcat(strcpy(szFileName[1], pszMdlName), x1_actorLexExtension);
    strcat(strcpy(szFileName[2], pszMdlName), x1_actorJointExtension);
    pFile = x1_RgFileSysRead(x1_InstanceOfRgFileSys(), szFileName[0], 0);
    pActor->resourceFiles[1] = pFile;
    pJoint = x1_RgFileSysRead(x1_InstanceOfRgFileSys(), szFileName[2], 0);
    pActor->resourceFiles[3] = pJoint;
    pDup = x1_RgFileSysDup(x1_InstanceOfRgFileSys(), szFileName[1], 0);
    pActor->resourceFiles[2] = pDup;
    if (pDup != 0) {
        pXenoAct->modelResource = pDup->data;
        x1__DumpHead(pDup);
    }
    if (pFile != 0) {
        pXenoAct->matrixResource = pFile->data;
        x1__DumpHead(pFile);
    }
    if (pJoint != 0) {
        pXenoAct->move = pJoint->data;
        x1__DumpHead(pJoint);
    }
}

/*
 * Gives pActor its own copies of pSrcActor's resource files (each re-read or
 * duplicated by name) and points its ACT instance at them.
 */
void x1__DupLoadXenoActor(XrgActor *pActor, XrgActor *pSrcActor) {
    RgFileSysData *pDupFile;
    RgFileSysData *pAuxFile;
    RgFileSysData *pJointFile;
    Actor *pXenoAct;

    pDupFile = 0;
    pAuxFile = 0;
    pJointFile = 0;
    if (pActor == 0) {
        x1_assert_prog(x1_actorAssertTexts.actorNotNil, x1_actorSourcePath, 718);
    }
    if (pSrcActor == 0) {
        x1_assert_prog(x1_actorAssertSrcActorNotNil, x1_actorSourcePath, 719);
    }
    pXenoAct = pActor->pXenoAct;
    if (pXenoAct == 0) {
        x1_assert_prog(x1_actorAssertXenoActNotNil, x1_actorSourcePath, 723);
    }
    if (pSrcActor->resourceFiles[1] != 0) {
        pAuxFile = x1_RgFileSysRead(x1_InstanceOfRgFileSys(), x1_RgFileSysDataGetName(pSrcActor->resourceFiles[1]), 0);
        pActor->resourceFiles[1] = pAuxFile;
    }
    if (pSrcActor->resourceFiles[3] != 0) {
        pJointFile = x1_RgFileSysRead(x1_InstanceOfRgFileSys(), x1_RgFileSysDataGetName(pSrcActor->resourceFiles[3]), 0);
        pActor->resourceFiles[3] = pJointFile;
    }
    if (pSrcActor->resourceFiles[2] != 0) {
        pDupFile = x1_RgFileSysDup(x1_InstanceOfRgFileSys(), x1_RgFileSysDataGetName(pSrcActor->resourceFiles[2]), 0);
        pActor->resourceFiles[2] = pDupFile;
    }
    if (pSrcActor->resourceFiles[0] != 0) {
        pActor->resourceFiles[0] =
            x1_RgFileSysRead(x1_InstanceOfRgFileSys(), x1_RgFileSysDataGetName(pSrcActor->resourceFiles[0]), 0);
    }
    if (pDupFile != 0) {
        pXenoAct->modelResource = pDupFile->data;
    }
    if (pAuxFile != 0) {
        pXenoAct->matrixResource = pAuxFile->data;
    }
    if (pJointFile != 0) {
        pXenoAct->move = pJointFile->data;
    }
}

/*
 * Resets a freshly allocated actor: its charID and parent links, a new children
 * vector, the effector counts, the resource file slots, the identity local
 * matrix and the motion and play fields.
 */
void x1__InitXenoActor(XrgActor *pActor) {
    unsigned int i;

    if (pActor == 0) {
        x1_assert_prog(x1_actorAssertTexts.actorNotNil, x1_actorSourcePath, 745);
    }
    pActor->charID = 0;
    pActor->parent = 0;
    pActor->children = x1_CreateRgVector(4, x1_actorSourcePath, 748);
    for (i = 0; i < XRG_ACTOR_EFFECT_BANKS; i++) {
        pActor->effectorCount[i] = 0;
    }
    pActor->resourceFiles[0] = 0;
    pActor->attachID = -1;
    pActor->resourceFiles[2] = 0;
    pActor->resourceFiles[1] = 0;
    pActor->resourceFiles[3] = 0;
    pActor->weaponMotionActive = 0;
    x1_XrgUnitMatrix(pActor->local);
    pActor->pXenoAct = 0;
    pActor->motionID = -1;
    pActor->pakaPaka = 0;
    pActor->smoothPlay = 0;
    do {
        pActor->loopPlay = 0;
    } while (0);
}

/* Starts the battle-common weapon motion in the weapon slot when one is available. */
void x1__SetBattleCommonWepMotion(XrgActor *pActor) {
    void *weaponMotion;
    Actor *pXenoAct;

    weaponMotion = x1_RgBattleCommonDataGetWeaponMot(x1_InstanceOfRgBattleCommonData());
    if (pActor == 0) {
        x1_assert_prog(x1_actorAssertTexts.actorNotNil, x1_actorSourcePath, 776);
    }
    pXenoAct = pActor->pXenoAct;
    if (pXenoAct == 0) {
        x1_assert_prog(x1_actorAssertXenoActNotNil, x1_actorSourcePath, 778);
    }
    if (weaponMotion != 0) {
        pActor->weaponMotionActive = 1;
        x1_ACT_initExMotion(pXenoAct, XRG_EX_MOTION_SLOT_WEAPON, weaponMotion);
    }
}

/*
 * Sets up the ACT instance after its model is loaded: default light, draw
 * callback, shadow and light-cost flags, and the actor's own motion bank.
 */
void x1__InitAfterLoadXenoActor(XrgActor *pActor) {
    Actor *pXenoAct;

    if (pActor == 0) {
        x1_assert_prog(x1_actorAssertTexts.actorNotNil, x1_actorSourcePath, 790);
    }
    pXenoAct = pActor->pXenoAct;
    if (pXenoAct == 0) {
        x1_assert_prog(x1_actorAssertActorXenoActNotNil, x1_actorSourcePath, 791);
        pXenoAct = pActor->pXenoAct;
    }
    pActor->motionComaStep = 0;
    pActor->motionComaStepAccum = 0.0f;
    x1_xglLightSetDefault(&pXenoAct->light);
    pXenoAct->draw = x1__ActorDrawFunction;
    pXenoAct->flags |= 0x8000;
    x1_ACT_allocMatrix(pXenoAct, -1);
    x1_ACT_setModelWrapper(pXenoAct, 0);
    if (pActor->resourceFiles[0] != 0) {
        x1_ACT_initMotion(pXenoAct);
        x1_ACT_initExMotion(pXenoAct, XRG_EX_MOTION_SLOT_ACTOR, pActor->resourceFiles[0]->data);
        x1__SetBattleCommonWepMotion(pActor);
    }
    pXenoAct->shadow_kind = XRG_ACTOR_SHADOW_KIND;
    pXenoAct->shadowSize = XRG_ACTOR_SHADOW_SIZE;
    pXenoAct->drawEnv.flags |= XRG_DRAWENV_LIGHT_COST;
}

void x1_XrgActorSetLightCost(XrgActor *pActor) {
    Actor *pXenoAct;

    if (pActor == 0) {
        x1_assert_prog(x1_actorAssertTexts.actorNotNil, x1_actorSourcePath, 841);
    }
    pXenoAct = pActor->pXenoAct;
    pXenoAct->shadow_kind = XRG_ACTOR_LIGHT_COST_SHADOW_KIND;
    pXenoAct->shadowSize = XRG_ACTOR_LIGHT_COST_SHADOW_SIZE;
    pXenoAct->drawEnv.flags |= XRG_DRAWENV_LIGHT_COST;
    pXenoAct->drawEnv.renderLevel = XRG_ACTOR_LIGHT_COST_RENDER_LEVEL;
}

void x1_XrgActorSetDropWeapon(XrgActor *pActor) {
    Actor *pXenoAct;

    if (pActor == 0) {
        x1_assert_prog(x1_actorAssertTexts.actorNotNil, x1_actorSourcePath, 859);
    }
    pXenoAct = pActor->pXenoAct;
    if (pXenoAct != 0) {
        pXenoAct->flags |= XRG_ACTOR_FLAGS_DROP_WEAPON;
    }
}

void x1_XrgActorSetPlayMotionComaStep(XrgActor *pActor, int step) {
    if (pActor == 0) {
        x1_assert_prog(x1_actorAssertTexts.actorNotNil, x1_actorSourcePath, 872);
    }
    pActor->motionComaStep = step;
    pActor->motionComaStepAccum = 0.0f;
}

const char x1_actorAssertEntryModelNameNotNil[28] = "pEntry->m_pszMdlName != NIL";

/*
 * Loads pActor from essence pEss: creates the ACT model for its character entry,
 * loads the model files and optional resource file, then sets its light (the
 * global light when the essence has none).
 */
void x1__LoadXenoActor(XrgActor *pActor, XrgActorEssence *pEss) {
    XenoDatEntry *pEntry;
    int actorID;

    if (pActor == 0) {
        x1_assert_prog(x1_actorAssertTexts.actorNotNil, x1_actorSourcePath, 882);
    }
    if (pEss == 0) {
        x1_assert_prog(x1_actorAssertEssenceNotNil, x1_actorSourcePath, 883);
    }
    actorID = pEss->actorID;
    pEntry = x1__GetXenoDatEntry(actorID);
    if (pEntry == 0) {
        x1_assert_prog(x1_actorAssertEntryNotNil, x1_actorSourcePath, 887);
    }
    x1__InitXenoActor(pActor);
    pActor->charID = actorID;
    if (pEntry != 0) {
        pActor->pXenoAct = x1_ACT_create(-1, pEntry->modelID);
        if (pActor->pXenoAct == 0) {
            x1_assert_prog(x1_actorAssertXenoActNotNil, x1_actorSourcePath, 894);
        }
        if (pEss->fileName[0] == 0) {
            if (pEntry->m_pszFileBase == 0) {
                x1_assert_prog(x1_actorAssertEntryModelNameNotNil, x1_actorSourcePath, 899);
            }
            x1__LoadXenoActorMdl(pActor, pEntry->m_pszFileBase);
        } else {
            x1__LoadXenoActorMdl(pActor, pEss->fileName);
        }
        if (pEntry->m_pszOptFile != 0) {
            pActor->resourceFiles[0] = x1_RgFileSysRead(x1_InstanceOfRgFileSys(), pEntry->m_pszOptFile, 0);
        }
        x1__InitAfterLoadXenoActor(pActor);
    } else {
        pActor->pXenoAct = 0;
    }
    if (pEss->light != 0) {
        x1_XrgActorSetLight(pActor, pEss->light);
    } else {
        x1_XrgActorSetLight(pActor, x1_InstanceOfGlobalLight());
    }
    pActor->pakaPaka = 0;
    pActor->pakaBaseMatrixSet = 0;
}

/* Makes pDup a copy of pActor's character: its own ACT instance with duplicated resources. */
void x1__DupXenoActor(XrgActor *pDup, XrgActor *pActor) {
    XenoDatEntry *pEntry;

    if (pDup == 0) {
        x1_assert_prog(x1_actorAssertTexts.actorNotNil, x1_actorSourcePath, 933);
    }
    if (pActor == 0) {
        x1_assert_prog(x1_actorAssertSrcActorNotNil, x1_actorSourcePath, 934);
    }
    pEntry = x1__GetXenoDatEntry(pActor->charID);
    if (pEntry == 0) {
        x1_assert_prog(x1_actorAssertEntryNotNil, x1_actorSourcePath, 937);
    }
    pDup->charID = pActor->charID;
    pDup->motionComaStep = 0;
    x1__InitXenoActor(pDup);
    pDup->pXenoAct = x1_ACT_create(-1, pEntry->modelID);
    x1__DupLoadXenoActor(pDup, pActor);
    x1__InitAfterLoadXenoActor(pDup);
    pDup->pakaPaka = 0;
}

XrgActor *x1_CreateXrgActor(XrgActorEssence *pEss) {
    XrgActor *pActor;

    pActor = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), sizeof(XrgActor), x1_actorSourcePath, 957);
    if (pActor == 0) {
        x1_assert_prog(x1_actorAssertTexts.actorNotNil, x1_actorSourcePath, 958);
    }
    x1__LoadXenoActor(pActor, pEss);
    return pActor;
}

/*
 * Duplicates pActor. A child actor (attachID set) is attached again to
 * pNewParent at its attach joint.
 */
XrgActor *x1_DuplicateXrgActor(XrgActor *pActor, XrgActor *pNewParent) {
    XrgActor *pDup;

    pDup = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), sizeof(XrgActor), x1_actorSourcePath, 968);
    if (pDup == 0) {
        x1_assert_prog(x1_actorAssertDupNotNil, x1_actorSourcePath, 969);
    }
    x1__DupXenoActor(pDup, pActor);
    if (pActor->attachID != -1) {
        if (pNewParent == 0) {
            x1_assert_prog(x1_actorAssertNewParentNotNil, x1_actorSourcePath, 974);
        }
        x1_XrgActorAttachChild(pNewParent, pDup, pActor->attachID);
    }
    return pDup;
}

/* Disposes pActor's resources and frees its heap block; reports an already disposed actor. */
void x1_DisposeXrgActor(XrgActor *pActor) {
    if (x1_RgHeapIsInvalidMemory(x1_InstanceOfRgHeap(), pActor) != 0) {
        x1_RgError(x1_actorAlreadyDisposedFormat, x1_actorSourcePath, 985, pActor);
    }
    if (pActor == 0) {
        x1_assert_prog(x1_actorAssertTexts.actorNotNil, x1_actorSourcePath, 987);
    }
    x1__DisposeUseXenoActor(pActor);
    x1_RgHeapFree(x1_InstanceOfRgHeap(), pActor, x1_actorSourcePath, 989);
}

void x1_XrgActorSetLocal(XrgActor *pActor, const RgMatrix matrix) {
    if (pActor == 0) {
        x1_assert_prog(x1_actorAssertTexts.actorNotNil, x1_actorSourcePath, 999);
    }
    x1_XrgCopyMatrix(pActor->local, matrix);
}

/*
 * Copies the ambient colour and the three light colours and directions of light
 * into the ACT instance. A null light resets it to the defaults.
 */
void x1_XrgActorSetLight(XrgActor *pActor, RgLight *light) {
    Actor *pXenoAct;
    int i;

    if (pActor == 0) {
        x1_assert_prog(x1_actorAssertTexts.actorNotNil, x1_actorSourcePath, 1008);
    }
    pXenoAct = pActor->pXenoAct;
    if (pXenoAct != 0) {
        if (light != 0) {
            x1_XrgCopyVector(pXenoAct->light.ambient_color_row, light->ambient_color);
            for (i = 0; i < 3; i++) {
                x1_XrgCopyVector(pXenoAct->light.lights[i].color_row, light->color[i]);
                x1_XrgCopyVector(pXenoAct->light.lights[i].direction_row, light->direction[i]);
            }
        } else {
            x1_xglLightSetDefault(&pXenoAct->light);
        }
    }
}

/* Starts motion; -1 leaves the current motion unchanged. */
void x1_XrgActorSetMotion(XrgActor *pActor, int motion) {
    if (pActor == 0) {
        x1_assert_prog(x1_actorAssertTexts.actorNotNil, x1_actorSourcePath, 1030);
    }
    if (motion != -1) {
        x1__SetMotUseXenoActor(pActor, motion);
    }
}

void x1_XrgActorSetSmoothPlay(XrgActor *pActor, int smoothPlay) {
    if (pActor == 0) {
        x1_assert_prog(x1_actorAssertTexts.actorNotNil, x1_actorSourcePath, 1042);
    }
    pActor->smoothPlay = smoothPlay;
}

void x1_XrgActorSetLoopPlay(XrgActor *pActor, int loopPlay) {
    if (pActor == 0) {
        x1_assert_prog(x1_actorAssertTexts.actorNotNil, x1_actorSourcePath, 1050);
    }
    pActor->loopPlay = loopPlay;
}

/* Copies the source actor's motion bank into pActor; does nothing when the source has none. */
void x1_XrgActorDeriveMotion(XrgActor *pActor, XrgActor *pSrcActor) {
    if (pActor == 0) {
        x1_assert_prog(x1_actorAssertTexts.actorNotNil, x1_actorSourcePath, 1059);
    }
    if (pSrcActor == 0) {
        x1_assert_prog(x1_actorAssertSrcActorNotNil, x1_actorSourcePath, 1060);
    }
    if (pSrcActor->resourceFiles[0] == 0) {
        return;
    }
    x1_ACT_initMotion(pActor->pXenoAct);
    x1_ACT_initExMotion(pActor->pXenoAct, XRG_EX_MOTION_SLOT_ACTOR, pSrcActor->resourceFiles[0]->data);
    x1__SetBattleCommonWepMotion(pActor);
}

void x1_XrgActorSetMotionFrame(XrgActor *pActor, float frame) {
    if (pActor == 0) {
        x1_assert_prog(x1_actorAssertTexts.actorNotNil, x1_actorSourcePath, 1072);
    }
    if ((pActor->pXenoAct != 0) && (pActor->motionID != -1)) {
        if (pActor->parent == 0) {
            x1_ACT_initMotion(pActor->pXenoAct);
        }
        pActor->pXenoAct->animation.slot.frame = frame;
    }
}

void x1_XrgActorSetDraw(XrgActor *pActor, int draw) {
    Actor *pXenoAct;

    if (pActor == 0) {
        x1_assert_prog(x1_actorAssertTexts.actorNotNil, x1_actorSourcePath, 1084);
    }
    pXenoAct = pActor->pXenoAct;
    if (pXenoAct != 0) {
        if (draw == 0) {
            pXenoAct->flags |= ACTOR_FLAG_HIDDEN;
            pXenoAct->drawEnv.flags |= XRG_DRAWENV_HIDDEN;
        } else {
            pXenoAct->flags &= ~ACTOR_FLAG_HIDDEN;
        }
    }
}

void x1_XrgActorSetTransparent(XrgActor *pActor, float transparency) {
    Actor *pXenoAct;

    if (pActor == 0) {
        x1_assert_prog(x1_actorAssertTexts.actorNotNil, x1_actorSourcePath, 1100);
    }
    pXenoAct = pActor->pXenoAct;
    if (pXenoAct != 0) {
        pXenoAct->drawEnv.transparency = transparency;
        pXenoAct->flags |= ACTOR_FLAG_TRANSLUCENT;
        pXenoAct->drawEnv.alpha = XRG_ACTOR_BLEND_ALPHA;
        pXenoAct->drawEnv.flags |= XRG_DRAWENV_TRANSPARENT;
    }
}

int x1_XrgActorIsEndOfMotion(XrgActor *pActor) {
    if (pActor == 0) {
        x1_assert_prog(x1_actorAssertTexts.actorNotNil, x1_actorSourcePath, 1118);
    }
    return x1__IsEndOfMotUseXenoActor(pActor);
}

/* The current motion's length, or 0 when no motion is set or loaded. */
float x1_XrgActorGetMotionLength(XrgActor *pActor) {
    Actor *pXenoAct;

    if (pActor == 0) {
        x1_assert_prog(x1_actorAssertTexts.actorNotNil, x1_actorSourcePath, 1127);
    }
    if (pActor->motionID == -1 || (pXenoAct = pActor->pXenoAct) == 0) {
        return 0.0f;
    }
    return pXenoAct->animation.slot.forwardLimit;
}

/* The current motion's playing time, or 0 when no motion is set or loaded. */
float x1_XrgActorGetPlayingMotTime(XrgActor *pActor) {
    Actor *pXenoAct;

    if (pActor == 0) {
        x1_assert_prog(x1_actorAssertTexts.actorNotNil, x1_actorSourcePath, 1138);
    }
    if (pActor->motionID == -1 || (pXenoAct = pActor->pXenoAct) == 0) {
        return 0.0f;
    }
    return pXenoAct->animation.slot.frame;
}

void x1_XrgActorGetLocal(XrgActor *pActor, RgMatrix matrix) {
    if (pActor == 0) {
        x1_assert_prog(x1_actorAssertTexts.actorNotNil, x1_actorSourcePath, 1149);
    }
    x1_XrgCopyMatrix(matrix, pActor->local);
}

/*
 * Copies the matrix of joint jntID into matrix and returns 1. Returns 0 when the
 * joint is outside 0..19 or the skeleton has no such element.
 */
int x1_XrgActorGetJointLocal(XrgActor *pActor, int jntID, RgMatrix matrix) {
    Actor *pXenoAct;
    RgMatrix *jointMatrices;
    int jointIndex;
    int result;

    result = 0;
    if (pActor == 0) {
        x1_assert_prog(x1_actorAssertTexts.actorNotNil, x1_actorSourcePath, 1161);
    }
    pXenoAct = pActor->pXenoAct;
    if (pXenoAct == 0) {
        x1_assert_prog(x1_actorAssertXenoActNotNil, x1_actorSourcePath, 1163);
    }
    if (!(RG_ACTOR_JNT_LEFT_HAND <= jntID && jntID < RG_ACTOR_JNT_MAX)) {
        x1_assert_prog(x1_actorAssertJointIdInRange, x1_actorSourcePath, 1164);
    }
    if (jntID < 20) {
        if (jntID >= 0) {
            jointIndex = x1__ActJntToJoint(pXenoAct, jntID);
            if (jointIndex >= 0) {
                jointMatrices = pXenoAct->jointMatrices;
                if (jointIndex < ((SkeJointData *)pXenoAct->move)->numElement) {
                    x1_XrgCopyMatrix(matrix, jointMatrices[jointIndex]);
                    result = 1;
                }
            }
        }
    }
    return result;
}

int x1_XrgActorGetAttachedJoint(XrgActor *pActor) {
    if (pActor == 0) {
        x1_assert_prog(x1_actorAssertTexts.actorNotNil, x1_actorSourcePath, 1208);
    }
    if (pActor->parent == 0) {
        return -1;
    }
    return pActor->attachID;
}

/* Adds pChild to pParent's children and attaches it at joint eJntID; a null child does nothing. */
void x1_XrgActorAttachChild(XrgActor *pParent, XrgActor *pChild, int eJntID) {
    if (pParent == 0) {
        x1_assert_prog(x1_actorAssertTexts.actorNotNil, x1_actorSourcePath, 1222);
    }
    if (!(RG_ACTOR_JNT_LEFT_HAND <= eJntID && eJntID < RG_ACTOR_JNT_MAX)) {
        x1_assert_prog(x1_actorAssertJointIdInRange, x1_actorSourcePath, 1223);
    }
    if (pChild != 0) {
        x1_RgVectorPush(pParent->children, pChild);
        x1__AttachChildUseXenoActor(pParent, pChild, eJntID);
        pChild->parent = pParent;
        pChild->attachID = eJntID;
    }
}

/*
 * Looks up the paka-paka base joint of pActor under its parent. When one exists,
 * enables paka-paka for pActor and logs the setup.
 */
void x1_XrgActorCheckPakaPaka(XrgActor *pActor) {
    XrgActor *pParent;
    int baseJnt;
    int charID;

    if (pActor == 0) {
        x1_assert_prog(x1_actorAssertTexts.actorNotNil, x1_actorSourcePath, 1240);
    }
    pParent = pActor->parent;
    if (pParent != 0) {
        baseJnt = x1__GetPakaPakaBaseJnt(pParent->charID, pActor->attachID);
        pActor->pakaBaseJnt = baseJnt;
        if (baseJnt >= 0) {
            /* Read before the pakaPaka store, as the original does. */
            charID = pParent->charID;
            pActor->pakaPaka = 1;
            /* do/while (0) keeps the original's jal: no sibling call. */
            do {
                x1_XrgLog(x1_actorPakaPakaLogFormat, x1_actorSourcePath, 1250, pActor, x1_RgActorCharIDToName(charID),
                       pActor->attachID, pActor->pakaBaseJnt);
            } while (0);
        }
    }
}

/* Removes pChild from pParent's children and clears its parent link. */
void x1_XrgActorDettachChild(XrgActor *pParent, XrgActor *pChild) {
    if (pParent == 0) {
        x1_assert_prog(x1_actorAssertTexts.actorNotNil, x1_actorSourcePath, 1259);
    }
    if (pChild != 0) {
        if (x1_RgVectorRemove(pParent->children, pChild, x1_actorSourcePath, 1261) == 0) {
            x1_RgWarn(x1_actorCannotDeleteChildFormat, x1_actorSourcePath, 1262, pParent->children, pChild);
        }
        x1__DetachChildUseXenoActor(pParent, pChild);
        pChild->parent = 0;
        pChild->attachID = -1;
    }
}

void x1_XrgActorDraw(XrgActor *pActor) {
    x1_RgDrawReq(x1_InstanceOfRgDraw(), pActor, &x1__DrawActor, 0, 0, -1);
}

void x1_XrgActorPassTime(XrgActor *pActor, float dt) {
    if (pActor == 0) {
        x1_assert_prog(x1_actorAssertTexts.actorNotNil, x1_actorSourcePath, 1285);
    }
    x1__PassTime(pActor, dt);
}

void x1_InitXrgActorEssence(XrgActorEssence *pEss, int actorID) {
    if (pEss == 0) {
        x1_assert_prog(x1_actorAssertEssenceNotNil, x1_actorSourcePath, 1295);
    }
    pEss->actorID = actorID;
    pEss->fileName[0] = 0;
    pEss->light = 0;
}

const char x1_actorDebugHeaderFormat[] = "actor %p (xeno %p) ---------\n";

const char x1_actorDebugTimeFormat[] = "time = %f start %f end %f\n";

const char x1_actorDebugFlagsFormat[] = "flags = %x(end %x) next %x\n";

/*
 * Writes the model's .xtx, .lex and .jnt file names into pFileName at a 64-byte
 * stride, then the optional file name when the entry has one. Returns the number
 * of names, or 0 when the actor is unknown.
 */
int x1_XrgActorEssenceGetFileName(XrgActorEssence *pEss, char *pFileName) {
    XenoDatEntry *pEntry;
    int count;

    if (pEss == 0) {
        x1_assert_prog(x1_actorAssertEssenceNotNil, x1_actorSourcePath, 1308);
    }
    pEntry = x1__GetXenoDatEntry(pEss->actorID);
    if (pEntry == 0) {
        return 0;
    }
    count = 0;
    if (pEss->fileName[0] == 0) {
        if (pEntry->m_pszFileBase == 0) {
            x1_assert_prog(x1_actorAssertEntryModelNameNotNil, x1_actorSourcePath, 1318);
        }
        if (pFileName != 0) {
            count = XRG_ACTOR_MODEL_FILE_COUNT;
            strcat(strcpy(pFileName, pEntry->m_pszFileBase), x1_actorTextureExtension);
            strcat(strcpy(pFileName + XRG_ACTOR_FILE_NAME_SIZE, pEntry->m_pszFileBase), x1_actorLexExtension);
            strcat(strcpy(pFileName + 2 * XRG_ACTOR_FILE_NAME_SIZE, pEntry->m_pszFileBase), x1_actorJointExtension);
        }
    } else {
        if (pFileName != 0) {
            count = XRG_ACTOR_MODEL_FILE_COUNT;
            strcat(strcpy(pFileName, pEss->fileName), x1_actorTextureExtension);
            strcat(strcpy(pFileName + XRG_ACTOR_FILE_NAME_SIZE, pEss->fileName), x1_actorLexExtension);
            strcat(strcpy(pFileName + 2 * XRG_ACTOR_FILE_NAME_SIZE, pEss->fileName), x1_actorJointExtension);
        }
    }
    if (pEntry->m_pszOptFile != 0) {
        strcpy(pFileName + count * XRG_ACTOR_FILE_NAME_SIZE, pEntry->m_pszOptFile);
        count++;
    }
    return count;
}

XrgRawJntData x1_s_aRawJntData[RAW_JNT_DATA_COUNT] = {
    {0, 0, {53, 55, 56, 57, 58, 59, 60, 61, 62, 63, 64, 80, -1, 0, 0, 0,  0,
            0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0, 0, 53, 53}},
    {0, 1, {67, 69, 70, 71, 72, 73, 74, 75, 76, 77, 78, 83, -1, 0, 0, 0,  0,
            0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0, 0, 67, 67}},
    {1, 0, {128, 129, 130, 131, 132, 133, 134, 135, 136, 137, 138, -1, 0, 0, 0, 0,   0,
            0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,  0, 0, 0, 138, 138}},
    {1, 1, {139, 140, 141, 142, 143, 144, 145, 146, 147, 148, 149, -1, 0, 0, 0, 0,   0,
            0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,  0, 0, 0, 149, 149}},
    {3, 0, {73, 76, 119, 120, 121, 122, 123, 124, 125, 126, -1, 0, 0, 0, 0, 0,   0,
            0,  0,  0,   0,   0,   0,   0,   0,   0,   0,   0,  0, 0, 0, 0, 126, 126}},
    {3, 1, {87, 90, 127, 128, 129, 130, 131, 132, 133, 134, -1, 0, 0, 0, 0, 0,   0,
            0,  0,  0,   0,   0,   0,   0,   0,   0,   0,   0,  0, 0, 0, 0, 134, 134}},
    {2, 0, {50, 53, 54, 55, 56, 57, 58, 59, 77, -1, 0, 0, 0, 0, 0, 0,  0,
            0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0, 0, 0, 0, 0, 49, 77}},
    {2, 1, {65, 68, 69, 70, 71, 72, 73, 74, 80, -1, 0, 0, 0, 0, 0, 0,  0,
            0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0, 0, 0, 0, 0, 64, 80}},
    {4, 0, {40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 52, 53, -1, 0,  0,
            0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  40, 40}},
    {4, 1, {59, 60, 61, 62, 63, 64, 65, 66, 67, 68, 69, 70, 71, 72, -1, 0,  0,
            0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  59, 59}},
    {5, 0, {118, 119, 120, 121, 122, 123, -1, 0, 0, 0, 0, 0, 0, 0, 0, 0,   0,
            0,   0,   0,   0,   0,   0,   0,  0, 0, 0, 0, 0, 0, 0, 0, 119, 119}},
    {5, 1, {125, 126, 127, 128, 129, 130, -1, 0, 0, 0, 0, 0, 0, 0, 0, 0,   0,
            0,   0,   0,   0,   0,   0,   0,  0, 0, 0, 0, 0, 0, 0, 0, 126, 126}}};

/* Returns the raw joint record for actor id and joint jntID, or 0. */
XrgRawJntData *x1__FindRawJntData(int id, int jntID) {
    unsigned int i;
    XrgRawJntData *entry;

    entry = x1_s_aRawJntData;
    for (i = 0; i < RAW_JNT_DATA_COUNT; i++, entry++) {
        if (entry->id == id && entry->jntID == jntID) {
            return entry;
        }
    }
    return 0;
}

/*
 * Returns the paka-paka base joint for attach ids 4 and 5 of VX01 and VX02
 * (logging the VX02 cases), or -1.
 */
int x1__GetPakaPakaBaseJnt(int charID, int attachID) {
    switch (charID) {
    case RG_ACTOR_CHAR_VX01:
        switch (attachID) {
        case 4: return 0x35;
        case 5: return 0x43;
        }
        break;
    case RG_ACTOR_CHAR_VX02:
        switch (attachID) {
        case 4: x1_XrgLog(x1_actorPakaPakaLogThree, x1_actorSourcePath, 0x5A8); return 0x31;
        case 5: x1_XrgLog(x1_actorPakaPakaLogFour, x1_actorSourcePath, 0x5AB); return 0x40;
        }
        break;
    }
    return -1;
}

/*
 * Creates a constraint effector on pActor for effect eEffID from its raw joint
 * record. The weapon pWep supplies the top (its accessory joint) and its element
 * joints as manipulators. Returns 0 when the actor has no record for eEffID.
 */
MatrixEffector *x1_XrgActorCreateEffConstraint(XrgActor *pActor, unsigned int eEffID, XrgActor *pWep) {
    MatrixConstraint *pCon;
    XrgRawJntData *pRaw;
    SkeJointData *pJointData;
    SkeMani *pMani;
    int accID;
    int i;
    const char *loadFile;

    pCon = x1_CreateRgMatEffConstraint();
    if (pActor == 0 || pWep == 0) {
        x1_assert_prog(x1_actorAssertActorAndWeaponNotNil, x1_actorSourcePath, 1471);
    }
    if (pCon == 0) {
        x1_assert_prog(x1_actorAssertEffectNotNil, x1_actorSourcePath, 1472);
    }
    pRaw = x1__FindRawJntData(pActor->charID, eEffID);
    if (pRaw == 0) {
        x1_DisposeRgMatricesEffector(&pCon->effector);
        return 0;
    }
    for (i = 0; pRaw->jointMap[i] >= 0; i++) {
        pMani = x1__CreateSkeMani_sub(pActor->pXenoAct, pRaw->jointMap[i], x1_actorSourcePath, 1483);
        x1_RgMatricesEffectorAddManipulator(&pCon->effector, pMani);
    }
    loadFile = x1_actorSourcePath;
    x1_RgMatEffConstraintSetRoot(pCon,
                              x1__CreateSkeMani_sub(pActor->pXenoAct, pRaw->jointMap[RAW_JNT_ROOT_INDEX], loadFile, 1488),
                              x1__CreateSkeMani_sub(pActor->pXenoAct, pRaw->jointMap[RAW_JNT_TOP_INDEX], loadFile, 1489));
    accID = x1__ActJntToAccID_sub(8, loadFile, 1492);
    x1_XrgLog(x1_actorEffectJointLogFormat, loadFile, 1492, 8, accID);
    accID = x1__ActJntToAccID_sub(8, loadFile, 1493);
    pMani = x1__CreateAccMani_sub(pWep->pXenoAct, accID, loadFile, 1493);
    x1_RgMatEffConstraintSetTop(pCon, pMani);
    pJointData = pWep->pXenoAct->move;
    for (i = 1; i < pJointData->numElement; i++) {
        if (pWep->pXenoAct != 0) {
            pMani = x1__CreateSkeMani_sub(pWep->pXenoAct, i, x1_actorSourcePath, 1500);
            x1_RgMatricesEffectorAddManipulator(&pCon->effector, pMani);
        }
    }
    if (eEffID >= XRG_ACTOR_EFFECT_BANKS) {
        x1_assert_prog(x1_actorAssertEffectTypeInRange, x1_actorSourcePath, 1505);
    }
    if ((unsigned int)pActor->effectorCount[eEffID] >= XRG_ACTOR_EFFECT_LIMIT) {
        x1_assert_prog(x1_actorAssertEffectCountBelowFour, x1_actorSourcePath, 1506);
    }
    x1_RgMatricesEffectorSetActivity(&pCon->effector, 0);
    pActor->effector[eEffID][pActor->effectorCount[eEffID]++] = &pCon->effector;
    return &pCon->effector;
}

/*
 * Creates a combine effector on pActor for effect eEffID that pairs its joints
 * with pSrcActor's, and the weapon pWpn's element joints with pSubWpn's. Returns
 * 0 when the actor has no record for eEffID.
 */
MatrixEffector *x1_XrgActorCreateEffArmCombine(XrgActor *pActor, XrgActor *pSrcActor, XrgActor *pWpn, XrgActor *pSubWpn,
                                            unsigned int eEffID) {
    MatrixCombine *pCon;
    XrgRawJntData *pRaw;
    SkeJointData *pJointData;
    SkeMani *pRoot;
    SkeMani *pJoint;
    Actor *pXenoAct;
    Actor *pSrcXeno;
    Actor *pWpnXeno;
    Actor *pSubXeno;
    int effectorIndex;
    int i;
    int jointID;
    SkeMani *jointSubMani;
    SkeMani *jointMani;

    if (pActor == 0) {
        x1_assert_prog(x1_actorAssertTexts.actorNotNil, x1_actorSourcePath, 1528);
    }
    if (pSrcActor == 0) {
        x1_assert_prog(x1_actorAssertSrcActorNotNil, x1_actorSourcePath, 1529);
    }
    if (pWpn == 0) {
        x1_assert_prog(x1_actorAssertWeaponNotNil, x1_actorSourcePath, 1530);
    }
    pSrcXeno = pSrcActor->pXenoAct;
    pXenoAct = pActor->pXenoAct;
    pRaw = x1__FindRawJntData(pActor->charID, eEffID);
    if (pRaw == 0) {
        return 0;
    }
    pCon = x1_CreateRgMatEffCombine();
    /* Each record joint, paired with the same joint of the source actor. */
    for (i = 0; pRaw->jointMap[i] >= 0; i++) {
        jointID = pRaw->jointMap[i];
        jointMani = x1__CreateSkeMani_sub(pXenoAct, jointID, x1_actorSourcePath, 1553);
        jointSubMani = x1__CreateSkeMani_sub(pSrcXeno, jointID, x1_actorSourcePath, 1554);
        x1_RgMatricesEffectorAddDoubleMani(&pCon->effector, jointMani, jointSubMani);
    }
    i = pRaw->jointMap[RAW_JNT_TOP_INDEX];
    pRoot = x1__CreateSkeMani_sub(pXenoAct, i, x1_actorSourcePath, 1560);
    pJoint = x1__CreateSkeMani_sub(pSrcXeno, i, x1_actorSourcePath, 1560);
    x1_RgMatEffCombineSetRoot(pCon, pRoot, pJoint);
    /* The weapon's element joints, paired with the sub-weapon's joints. */
    if (pWpn != 0) {
        if (pSubWpn != 0) {
            pWpnXeno = pWpn->pXenoAct;
            pSubXeno = pSubWpn->pXenoAct;
            pJointData = pWpnXeno->move;
            for (i = 1; i < pJointData->numElement; i++) {
                SkeMani *pMani;
                SkeMani *pSubMani;
                pMani = x1__CreateSkeMani_sub(pWpnXeno, i, x1_actorSourcePath, 1569);
                pSubMani = x1__CreateSkeMani_sub(pSubXeno, i, x1_actorSourcePath, 1570);
                if (pMani != 0 && pSubMani != 0) {
                    x1_RgMatricesEffectorAddDoubleMani(&pCon->effector, pMani, pSubMani);
                }
            }
        }
    }
    if (eEffID >= XRG_ACTOR_EFFECT_BANKS) {
        x1_assert_prog(x1_actorAssertEffectTypeInRange, x1_actorSourcePath, 1577);
    }
    if ((unsigned int)pActor->effectorCount[eEffID] >= XRG_ACTOR_EFFECT_LIMIT) {
        x1_assert_prog(x1_actorAssertEffectCountBelowFour, x1_actorSourcePath, 1578);
    }
    x1_RgMatricesEffectorSetActivity(&pCon->effector, 0);
    effectorIndex = pActor->effectorCount[eEffID];
    pActor->effectorCount[eEffID] = effectorIndex + 1;
    pActor->effector[eEffID][effectorIndex] = &pCon->effector;
    return &pCon->effector;
}

const char x1_actorEffectOverflowFormat[18] = "eff over (%d)->%d";

/*
 * Disposes pEffector when it is one of pActor's effectors, then compacts the
 * remaining effectors of each bank.
 */
void x1_XrgActorDisposeEffector(XrgActor *pActor, MatrixEffector *pEffector) {
    MatrixEffector *kept[XRG_ACTOR_EFFECT_BANKS][XRG_ACTOR_EFFECT_LIMIT];
    int keptCount[XRG_ACTOR_EFFECT_BANKS];
    unsigned int bank;
    unsigned int i;
    int cnt;

    if (pActor == 0) {
        x1_assert_prog(x1_actorAssertTexts.actorNotNil, x1_actorSourcePath, 1595);
    }
    for (bank = 0; bank < XRG_ACTOR_EFFECT_BANKS; bank++) {
        keptCount[bank] = pActor->effectorCount[bank];
        for (i = 0; i < pActor->effectorCount[bank]; i++) {
            kept[bank][i] = pActor->effector[bank][i];
        }
    }
    for (bank = 0; bank < XRG_ACTOR_EFFECT_BANKS; bank++) {
        for (i = 0; i < keptCount[bank]; i++) {
            if (kept[bank][i] == pEffector) {
                if (pEffector != 0) {
                    x1_DisposeRgMatricesEffector(pEffector);
                    kept[bank][i] = 0;
                }
            }
        }
    }
    for (bank = 0; bank < XRG_ACTOR_EFFECT_BANKS; bank++) {
        cnt = 0;
        for (i = 0; i < keptCount[bank]; i++) {
            if (kept[bank][i] != 0) {
                pActor->effector[bank][cnt] = kept[bank][i];
                cnt++;
            }
        }
        pActor->effectorCount[bank] = cnt;
        if (cnt >= XRG_ACTOR_EFFECT_LIMIT) {
            x1_RgError(x1_actorEffectOverflowFormat, x1_actorSourcePath, 1623, bank, keptCount[bank]);
        }
    }
}

/* Logs the actor's ACT instance and its motion slot. */
void x1_XrgActorDebugDisp(XrgActor *pActor) {
    Actor *pXenoAct;
    ActorAnimSlot *pMotion;

    if (pActor == 0) {
        x1_assert_prog(x1_actorAssertTexts.actorNotNil, x1_actorSourcePath, 1634);
    }
    pXenoAct = pActor->pXenoAct;
    if (pXenoAct != 0) {
        pMotion = &pXenoAct->animation.slot;
        x1_XrgLog(x1_actorDebugHeaderFormat, x1_actorSourcePath, 1638, pActor, pXenoAct);
        x1_XrgLog(x1_actorDebugTimeFormat, x1_actorSourcePath, 1639, pMotion->frame, pMotion->reverseLimit,
               pMotion->forwardLimit);
        x1_XrgLog(x1_actorDebugFlagsFormat, x1_actorSourcePath, 1640, pMotion->flags, XRG_MOTION_FLAG_ENDED,
               pMotion->nextDataId);
    }
}

extern const char x1_actorVx01ArchiveFile[];
extern const char x1_actorVx01ModelDirectory[];
extern const char x1_actorAg05ArchiveFile[];
extern const char x1_actorAg05ModelDirectory[];
extern const char x1_actorVx02ArchiveFile[];
extern const char x1_actorVx02ModelDirectory[];
extern const char x1_actorAg04ArchiveFile[];
extern const char x1_actorAg04ModelDirectory[];
extern const char x1_actorVx06ArchiveFile[];
extern const char x1_actorVx06ModelDirectory[];
extern const char x1_actorAg02ArchiveFile[];
extern const char x1_actorAg02ModelDirectory[];

static XenoDatEntry s_aDatTbl_1[25] = {
    {.charID = 0, .modelID = 8193, .m_pszOptFile = x1_actorVx01ArchiveFile, .m_pszFileBase = x1_actorVx01ModelDirectory},
    {.charID = 1, .modelID = 8453, .m_pszOptFile = x1_actorAg05ArchiveFile, .m_pszFileBase = x1_actorAg05ModelDirectory},
    {.charID = 2, .modelID = 8194, .m_pszOptFile = x1_actorVx02ArchiveFile, .m_pszFileBase = x1_actorVx02ModelDirectory},
    {.charID = 3, .modelID = 8452, .m_pszOptFile = x1_actorAg04ArchiveFile, .m_pszFileBase = x1_actorAg04ModelDirectory},
    {.charID = 4, .modelID = 8198, .m_pszOptFile = x1_actorVx06ArchiveFile, .m_pszFileBase = x1_actorVx06ModelDirectory},
    {.charID = 5, .modelID = 8450, .m_pszOptFile = x1_actorAg02ArchiveFile, .m_pszFileBase = x1_actorAg02ModelDirectory},
    {.charID = 6, .modelID = 13829, .m_pszOptFile = 0, .m_pszFileBase = 0},
    {.charID = 7, .modelID = 13837, .m_pszOptFile = 0, .m_pszFileBase = 0},
    {.charID = 8, .modelID = 13847, .m_pszOptFile = 0, .m_pszFileBase = 0},
    {.charID = 9, .modelID = 13826, .m_pszOptFile = 0, .m_pszFileBase = 0},
    {.charID = 10, .modelID = 13836, .m_pszOptFile = 0, .m_pszFileBase = 0},
    {.charID = 11, .modelID = 13834, .m_pszOptFile = 0, .m_pszFileBase = 0},
    {.charID = 12, .modelID = 13846, .m_pszOptFile = 0, .m_pszFileBase = 0},
    {.charID = 13, .modelID = 13827, .m_pszOptFile = 0, .m_pszFileBase = 0},
    {.charID = 14, .modelID = 13831, .m_pszOptFile = 0, .m_pszFileBase = 0},
    {.charID = 15, .modelID = 13832, .m_pszOptFile = 0, .m_pszFileBase = 0},
    {.charID = 16, .modelID = 13845, .m_pszOptFile = 0, .m_pszFileBase = 0},
    {.charID = 17, .modelID = 13828, .m_pszOptFile = 0, .m_pszFileBase = 0},
    {.charID = 18, .modelID = 13839, .m_pszOptFile = 0, .m_pszFileBase = 0},
    {.charID = 19, .modelID = 13849, .m_pszOptFile = 0, .m_pszFileBase = 0},
    {.charID = 20, .modelID = 13861, .m_pszOptFile = 0, .m_pszFileBase = 0},
    {.charID = 21, .modelID = 13838, .m_pszOptFile = 0, .m_pszFileBase = 0},
    {.charID = 22, .modelID = 13852, .m_pszOptFile = 0, .m_pszFileBase = 0},
    {.charID = 23, .modelID = 13854, .m_pszOptFile = 0, .m_pszFileBase = 0},
    {.charID = 24, .modelID = 13830, .m_pszOptFile = 0, .m_pszFileBase = 0}};

const char x1_actorAg02ModelDirectory[24] = "data\\robo\\ag\\ag_02";

const char x1_actorAg02ArchiveFile[32] = "data\\nisimori\\ag02_all.fpk";

const char x1_actorVx06ModelDirectory[24] = "data\\robo\\vx\\vx_06";

const char x1_actorVx06ArchiveFile[32] = "data\\nisimori\\vx06_all.fpk";

const char x1_actorAg04ModelDirectory[24] = "data\\robo\\ag\\ag_04";

const char x1_actorAg04ArchiveFile[32] = "data\\nisimori\\ag04_all.fpk";

const char x1_actorVx02ModelDirectory[24] = "data\\robo\\vx\\vx_02";

const char x1_actorVx02ArchiveFile[32] = "data\\nisimori\\vx02_all.fpk";

const char x1_actorAg05ModelDirectory[24] = "data\\robo\\ag\\ag_05";

const char x1_actorAg05ArchiveFile[32] = "data\\nisimori\\ag05_all.fpk";

const char x1_actorVx01ModelDirectory[24] = "data\\robo\\vx\\vx_01";

const char x1_actorVx01ArchiveFile[32] = "data\\nisimori\\vx01_all.fpk";

const char x1_actorInvalidCharIdFormat[32] = "invalid actor char ID = %d";

const char x1_actorOver32JointText[24] = "over 32 joint actor";

const char x1_actorCharEffectErrorFormat[32] = "char %s -> eff %d %d error\n";

const char x1_actorAlreadyDisposedFormat[32] = "already disposed XrgActor %p";

const char x1_actorPakaPakaLogFormat[56] = "\n***\n***\nactor %p Pakapaka %s -> %d : paka base %d\n";

const char x1_actorPakaPakaLogThree[8] = "3\n";

const char x1_actorPakaPakaLogFour[8] = "4\n";

const char x1_actorAssertActorAndWeaponNotNil[32] = "pActor != NIL && pWep != NIL";

const char x1_actorAssertEffectNotNil[16] = "pEff != NIL";

const char x1_actorEffectJointLogFormat[24] = "jntID = %d accID = %d\n";

const char x1_actorAssertEffectTypeInRange[48] = "0 <= eEffID && eEffID < RG_ACTOR_EFF_TYPE_NUM";

const char x1_actorAssertEffectCountBelowFour[32] = "pActor->m_auEffsNum[eEffID] < 4";

const char x1_actorAssertWeaponNotNil[16] = "pWpn != NIL";

static int nKataJnt_2;
