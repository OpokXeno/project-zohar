#include "common.h"
#include "act_2.h"
#include "main/act_1.h"
#include "main/res_get_path.h"
#include "main/jnt.h"
#include "main/jc_face.h"
#include "main/enemy_1.h"
#include "main/act_2.h"
#include "main/fcv2.h"
#include "main/look.h"
#include "main/matrix_print.h"
#include "main/xgl_light.h"
#include "main/xgl_studio.h"
#include "quadword.h"

/* Animation slot constants. */
#define ANIM_MOTION_CLEAR 0x80000000U /* ACT_setMotion id that drops the current motion */
#define ANIM_DATA_ID_MASK 0x7ff
#define ANIM_DATA_ID_NONE 0xffff                /* currentDataId / nextDataId with nothing queued */
#define ANIM_SPEED_DEFAULT 0.033333335f         /* one frame per 1/30 s tick */
#define ANIM_BLEND_DURATION_DEFAULT 0.26666668f /* 8 ticks */

/* Accessory and relation ids understood by ACT_setArms / ACT_setRelation.
 * The skeleton's accessory record holds 40 ids, one fewer than the count. */
#define ACT_ACCESSORY_COUNT 0x29
#define ACT_ACCESSORY_ARMS 0x108
#define ACT_RELATION_JOINT_FLAG 0x8000 /* relation is an accessory selector */
#define ACT_RELATION_KIND_MASK 0x7f00
#define ACT_RELATION_KIND_ARMS 0x100
#define ACT_RELATION_KIND_FACE 0x200
#define ACT_RELATION_INDEX_MASK 0x7fff
#define ACT_JOINT_SEBO 36
#define ACT_JOINT_HEAD 48 /* the face model hangs off the head joint */
#define ACT_JOINT_HAND 0x42
#define ACT_PART_FACE 0x46414345 /* "FACE" */

/* ACT_setHumanHand: each half of `hand` selects a hand model, 0x80 means none. */
#define HAND_SELECT_MASK 0x87
#define HAND_SELECT_NONE 0x80
#define HAND_SUFFIX_LEFT 0x5f4c0000  /* "_L" */
#define HAND_SUFFIX_RIGHT 0x5f520000 /* "_R" */
#define HAND_FULL_NAME_MASK 0xffffffff
#define HAND_SUFFIX_ONLY_MASK 0xffff0000

/* Partial shape binding: original lhu loads +2 for the 0x40-byte joint
 * matrix index and +4 for the shape identifier passed to the model renderer. */
typedef struct ActorShapeBinding {
    unsigned char unmodeled_00[2];
    unsigned short jointIndex;
    unsigned short shapeId;
} ActorShapeBinding;

typedef unsigned int ActorMatrixRow __attribute__((mode(TI)));

typedef struct ActorJointMatrix {
    ActorMatrixRow row0;
    ActorMatrixRow row1;
    ActorMatrixRow row2;
    ActorMatrixRow row3;
} ActorJointMatrix;

/* One of the eight Java camera records embedded at `tcamera + n * 0x12c0`.
 * TCAMERA_update uses the four 0x4a0 channel strides and TCAMERA_init uses the
 * 0x12c0 record stride. The channel union names the fields the channel
 * callers use; the rest stays unmodeled storage. */
typedef struct CameraChannelSpline {
    unsigned char unmodeled_00[4];
    unsigned short weight_mode;
    unsigned short first_key;
    unsigned short last_key;
    unsigned short sample_count;
    unsigned int component_count;
    const float *samples;
} CameraChannelSpline;

typedef union CameraChannelData {
    CameraChannelSpline spline;
    struct {
        Vector4 offset;
        int mode;
        float **constraint;
    } constant;
    struct {
        unsigned char unmodeled_00[0x18];
        unsigned char unmodeled_18[0x4a0 - 0x18];
    } unmodeled;
} CameraChannelData;

typedef struct CameraRecord {
    unsigned int class_header; /* +0x00, passed to Java as the object */
    int camera_id;             /* +0x04, selects the studio camera */
    unsigned int unmodeled_08;
    int mode[4];                     /* +0x0c, TCAMERA_update dispatch */
    int frame[4];                    /* +0x1c, per-channel frame counters */
    float debug_cursor;              /* +0x2c, edited by the camera cursor */
    CameraChannelData translate;     /* +0x30 */
    CameraChannelData view;          /* +0x4d0 */
    CameraChannelData roll;          /* +0x970 */
    CameraChannelData fov;           /* +0xe10 */
    SceneObject peer;                /* +0x12b0, seeded by Camera_start */
    float initial_fov;               /* +0x12b4, seeded by Camera_create */
    unsigned char unmodeled_12b8[8]; /* +0x12b8 to the established 0x12c0 stride */
} CameraRecord;

typedef unsigned int Quadword __attribute__((mode(TI)));

struct JntProducer;

struct JntMoveResource;

enum { HAND_NAME, HAND_SUFFIX, HAND_NAME_MASK, HAND_SUFFIX_MASK };

extern Actor x1_actor[64];
extern unsigned int x1_GameLoopState[];
extern EnemyWorkEntry x1_enepc[16];

/* Returns the move element id of move; defined in jnt.c. */
extern int x1_JNT_getMoveElement(void *move);

/* Checks the FCV2 data block at data; defined in fcv2.c. */
extern int x1_FCV2_checkData(void *data);
static void ACT_updateMotionCore(Actor *x1_actor, int pause);
static void ACT_modelDrawSub(Actor *x1_actor);
extern void *x1_PACK_getEntry(void *table, int id);
extern void x1_ANM_getEntry(ActorAnimSlot *slot, void *entry);
extern void x1_MDL_setGroupVisible(void *model, int part, int visible);
extern void x1_MDL_setVisible(void *model, int part, int visible);
extern void x1_JC_setParent(void *work, void *parameter, int flags);
extern void *x1_JNT_getAccessories(struct JntMoveResource *move);
extern void x1_JC_face(void *work, void *parameter, int flags);

Actor *x1_ACT_setParent2(Actor *x1_actor, int type, Actor *parent, int joint, int flags,
                      void (*filter)(void *work, void *parameter, int flags));
extern void x1_nmlModelSetZwrite(int enabled);
extern void x1_nmlModelSetStencil(int enabled);
extern void x1_nmlModelSetToumei(int enabled);
extern void x1_nmlModelSetAlpha(unsigned long long alpha);
extern void x1_nmlModelSetTransparency(float transparency);
extern void x1_nmlModelSetFogCol(float *color);
extern void x1_nmlModelSetFogDist(float nearDistance, float farDistance, float nearIntensity, float farIntensity);
extern void x1_nmlModelSetPointLight(int index, float *position, float *color);
extern int x1_MDL_create(void *model, void *resource);
extern void x1_JNT_setModel(void *model, void *move);
extern void x1_JNT_setMatrix(void *matrices);
extern void x1_JNT_setModelMatrix(void);
extern void *x1_ANM_reset(ActorAnimSlot *slot, void *pack);
extern int x1_RES_loadFile(int command, int callback, int resource_id, int flags);
extern int x1_MDL_setNameVisible(void *model, const void *pattern, int visible);
extern int x1_JNT_startProduction(float frame, JntProducer *producer, void *x1_actor);
extern void x1_JNT_setInterpMatrix(void *matrixBuffer, float interpolation);
extern void x1_JNT_setFCurve(void *fcurve, int slot);
extern void x1_JNT_getRootTrans(void *translation);
extern void x1_ANM_update(void *slot);
extern char *strstr(const char *haystack, const char *needle);
static void ACT_updateMotionSub(Actor *x1_actor, int pause);
extern void x1_nmlModelSetLight(void *colorMatrix, void *normalMatrix);
extern void x1_nmlModelSetShapeId(int shapeId, float weight);
void x1_ACT_setDrawEnv(Actor *x1_actor);
extern void x1_nmlModelSetScale(void *scale);
extern void x1_nmlModelClear(void);
extern void x1_nmlModelSetParent(void *parent);
extern void x1_nmlModelSetWindow(unsigned short window);
extern void x1_nmlModelSetRenderLevel(unsigned int level);
extern void x1_nmlModelSetAxisSymmetry(float symmetry);
extern void x1_nmlModelSetFaceModel(int enabled);
extern void x1_nmlModelSetHumanModel(unsigned char human);
extern void x1_nmlModelSetSortOffset(float offset);
extern void x1_nmlModelSetPixelAlpha(unsigned int alpha);
extern void x1_nmlModelSetPartsPixelAlpha(short part, short alpha);
extern void x1_nmlModelSetClip(int clip);
extern void x1_nmlModelSetShadowHeight(float height);
extern void x1_nmlModelSetTexture(const char *texture);
extern void x1_nmlModelSetPlace(void *matrix);
struct NmlModel;
extern void x1_nmlModelEntry(struct NmlModel *model);
extern void x1_nmlModelGetGblPosition(void *position);
extern void x1_MDL_partsSetVisible(void *model);
extern void x1_MDL_draw(void *model, void *matrix);
extern float x1_xglPointLengthXZ(const Vector4 *point1, const Vector4 *point2);
extern int x1_nmlModelAskNonLinearCamera(void);
extern void x1_nmlModelSetMapShadowParts(int partId);
extern void x1_nmlModelSetTexMap(int mode, int size, float weight);
extern void *x1_xglStudioGetLight2(void);
void *x1_JNT_computeMatrix(JntWork *work, JntStaticChannel *channels, int argument);
void *x1_LOOK_sebo_cont(JntWork *work, JntStaticChannel *channels, int argument);
void *x1_LOOK_head_cont(JntWork *work, JntStaticChannel *channels, int argument);
void *x1_LOOK_eyeL_cont(JntWork *work, JntStaticChannel *channels, int argument);
void *x1_LOOK_eyeR_cont(JntWork *work, JntStaticChannel *channels, int argument);

CameraRecord x1_tcamera[8] = {0};

static unsigned int tblHand[9] = {0x54453030, 0x54453031, 0x54453032, 0x54453033, 0x54453034,
                                  0x54453035, 0x54453036, 0x54453037, 0};

float x1_newsToDirection[16] = {0.0f,
                             3.1415927410125732f,
                             1.5707963705062866f,
                             2.3561944961547852f,
                             -1.5707963705062866f,
                             -2.3561944961547852f,
                             0.0f,
                             0.0f,
                             0.0f,
                             0.0f,
                             0.78539818525314331f,
                             0.0f,
                             -0.78539818525314331f,
                             0.0f,
                             0.0f,
                             0.0f};

/*
 * Rebuilds actor's joint matrices from its position, rotation and scale, then
 * resets the joint work for both the current and the previous matrices.
 */
void x1_ACT_resetMatrix(Actor *x1_actor) {
    ActorJointMatrix *matrices = x1_actor->jointMatrices;
    void *move = x1_actor->move;
    void *model = x1_actor->modelResource;
    ActorJointMatrix *previous;
    JntProducer *producer;
    JntWork *work = (JntWork *)0x70000000u;
    void *channels;

    if (!(move && matrices)) {
        return;
    }
    x1_CUR_MATRIX_Unit4s();
    x1_CUR_MATRIX_SetT(&(x1_actor->position));
    x1_CUR_MATRIX_Rx4s((const int *)&(x1_actor->rotation.x));
    x1_CUR_MATRIX_Ry4s((const int *)&(x1_actor->rotation.y));
    x1_CUR_MATRIX_Rz4s((const int *)&(x1_actor->rotation.z));
    x1_CUR_MATRIX_Sxyz4s(&x1_actor->scale);
    x1_CUR_MATRIX_Get((void *)matrices);
    previous = x1_actor->previousJointMatrices;
    QuadwordCopyMatrix(previous, matrices);
    {
        unsigned int flagsBits = 0x8000;

        do {
            x1_JNT_setFlags(flagsBits);
        } while (0);
    }
    do {
        x1_JNT_setModel(model, move);
        producer = &x1_actor->jointProducer;
    } while (0);
    x1_JNT_setMatrix((x1_actor)->jointMatrices);
    work->channel_start_index = 0u;
    work->current_index = 0u;
    producer->deferred_count = 0u;
    work->producer = producer;
    work->current_frame = 0u;
    x1_JNT_resetMatrix(work, work->channels);
    x1_JNT_setMatrix((x1_actor)->previousJointMatrices);
    work->channel_start_index = 0;
    work->current_index = 0;
    producer->deferred_count = 0;
    work->producer = producer;
    work->current_frame = 0;
    x1_JNT_resetMatrix(work, work->channels);
}

/* Detaches actor from its parent: frees its attachment slot and removes it from the child list. */
void x1_ACT_resetParent(Actor *x1_actor, Actor *parent) {
    int childIndex;
    int followingIndex;
    JntProducer *producer = &x1_actor->jointProducer;

    x1_JNT_initProducer(producer);
    for (childIndex = 0; childIndex < parent->childCount; childIndex++) {
        if (parent->children[childIndex] == x1_actor) {
            if (x1_actor->attachmentIndex >= 0) {
                parent->attachmentUsed[x1_actor->attachmentIndex] = 0;
                parent->attachmentCount--;
            }
            x1_actor->attachmentIndex = -1;
            for (followingIndex = childIndex; followingIndex < parent->childCount - 1; followingIndex++) {
                parent->children[followingIndex] = parent->children[followingIndex + 1];
            }
            parent->childCount--;
            break;
        }
    }
    x1_actor->parent = 0;
}

/*
 * Attaches actor to parent at joint, when the parent has a free attachment slot.
 * flags & 1 shares the parent's matrix resource; flags & 2 copies the joint
 * chain instead of using JC_setParent.
 */
Actor *x1_ACT_setParent(Actor *x1_actor, int type, Actor *parent, int joint, int flags) {
    int slot;
    int slotIndex;
    JntProducer *producer;
    ActorAttachment *attachment;

    x1_actor->parent = parent;
    parent->children[parent->childCount] = x1_actor;
    parent->childCount++;
    if ((flags & 1) != 0) {
        x1_actor->matrixResource = parent->matrixResource;
        if ((x1_actor->flags & 0x4000) != 0) {
            x1_actor->model[0].model.matrixResource = parent->matrixResource;
        }
    }
    if (parent->attachmentCount < 8) {
        slot = -1;
        for (slotIndex = 0; slotIndex < 8; slotIndex++) {
            if (parent->attachmentUsed[slotIndex] == 0) {
                slot = slotIndex;
                break;
            }
        }
        if (slot >= 0) {
            parent->attachmentUsed[slot] = 1;
            x1_actor->attachmentIndex = slot;
            attachment = &parent->attachments[slot];
            producer = &x1_actor->jointProducer;
            attachment->type = type;
            attachment->joint = joint;
            parent->attachmentCount++;
            attachment->matrix = &parent->jointMatrices;
            x1_JNT_initProducer(producer);
            if ((flags & 2) != 0) {
                x1_JNT_addConsumer(producer, 0, (JntProductionConsumer)x1_JC_copyChain, (int)attachment);
            } else {
                x1_JNT_addConsumer(producer, 0, (JntProductionConsumer)x1_JC_setParent, (int)attachment);
            }
        }
    }
    return x1_actor;
}

/*
 * Like ACT_setParent, but the joint consumer is the given filter function
 * instead of JC_setParent or JC_copyChain.
 */
Actor *x1_ACT_setParent2(Actor *x1_actor, int type, Actor *parent, int joint, int flags,
                      void (*filter)(void *work, void *parameter, int flags)) {
    int slot;
    int slotIndex;
    JntProducer *producer;
    ActorAttachment *attachment;

    x1_actor->parent = parent;
    parent->children[parent->childCount] = x1_actor;
    parent->childCount++;
    if ((flags & 1) != 0) {
        x1_actor->matrixResource = parent->matrixResource;
        if ((x1_actor->flags & 0x4000) != 0) {
            x1_actor->model[0].model.matrixResource = parent->matrixResource;
        }
    }
    if (parent->attachmentCount < 8) {
        slot = -1;
        for (slotIndex = 0; slotIndex < 8; slotIndex++) {
            if (parent->attachmentUsed[slotIndex] == 0) {
                slot = slotIndex;
                break;
            }
        }
        if (slot >= 0) {
            parent->attachmentUsed[slot] = 1;
            x1_actor->attachmentIndex = slot;
            attachment = &parent->attachments[slot];
            producer = &x1_actor->jointProducer;
            attachment->type = type;
            attachment->joint = joint;
            parent->attachmentCount++;
            attachment->matrix = &parent->jointMatrices;
            x1_JNT_addConsumer(producer, 0, (JntProductionConsumer)filter, (int)attachment);
        }
    }
    return x1_actor;
}

/* Returns the move element id of actor's joint producer, looking it up on first use. */
int x1_ACT_jointGetMoveElementID(Actor *x1_actor) {
    if (x1_actor->jointProducer.move_element_id < 0) {
        if (x1_actor->move != 0) {
            x1_actor->jointProducer.move_element_id = x1_JNT_getMoveElement(x1_actor->move);
        } else {
            x1_actor->jointProducer.move_element_id = 0;
        }
    }
    return x1_actor->jointProducer.move_element_id;
}

/* Returns the joint id of accessoryId from actor's accessory table, or -1 when there is none. */
int x1_ACT_jointGetAccessories(Actor *x1_actor, unsigned int accessoryId) {
    ActorAccessoryJointTable *accessories;
    ActorAccessoryJointTable *emptyTable;
    int result = -1;

    accessories = x1_actor->jointProducer.accessory_joints;
    if (accessories == 0) {
        x1_actor->jointProducer.accessory_joints = x1_JNT_getAccessories(x1_actor->move);
        accessories = x1_actor->jointProducer.accessory_joints;
    }
    emptyTable = 0;
    if (accessories != emptyTable && accessoryId < ACT_ACCESSORY_COUNT) {
        result = accessories->jointId[accessoryId];
    }
    return result;
}

/* For the arms accessory, detaches actor from other and clears other's hand models. */
void x1_ACT_resetArms(Actor *x1_actor, Actor *other, int acc_id) {
    if (acc_id == ACT_ACCESSORY_ARMS) {
        x1_ACT_resetParent(x1_actor, other);
        x1_ACT_setHumanHand(other, 0);
    }
}

/*
 * Attaches actor to parent as an accessory. Plain accessory ids use the
 * accessory joint table and return 0 when it has no joint. The arms id attaches
 * to the hand joint and sets the hand models.
 */
Actor *x1_ACT_setArms(Actor *x1_actor, Actor *parent, unsigned int accessoryId, int flags) {
    int joint;

    if ((accessoryId & 0xff00) == 0) {
        joint = x1_ACT_jointGetAccessories(parent, accessoryId);
        if (joint > 0) {
            x1_actor = x1_ACT_setParent(x1_actor, 0, parent, joint, flags);
        } else {
            x1_actor = 0;
        }
    } else if (accessoryId == ACT_ACCESSORY_ARMS) {
        x1_actor = x1_ACT_setParent(x1_actor, 2, parent, ACT_JOINT_HAND, flags | 2);
        x1_ACT_setHumanHand(parent, 0x8007);
    }
    return x1_actor;
}

/*
 * Attaches actor to parent from a relation word. A relation with the joint
 * flag picks an accessory, arms or face attachment by its kind; any other
 * relation is a plain joint index.
 */
Actor *x1_ACT_setRelation(Actor *x1_actor, Actor *parent, int relation, int flags) {
    int joint;
    int type;
    void (*filter)(void *work, void *parameter, int flags);

    if ((relation & ACT_RELATION_JOINT_FLAG) != 0) {
        switch (relation & ACT_RELATION_KIND_MASK) {
        case 0:
            joint = x1_ACT_jointGetAccessories(parent, relation & ACT_RELATION_INDEX_MASK);
            type = 0;
            filter = x1_JC_setParent;
            break;
        case ACT_RELATION_KIND_ARMS:
            filter = (void (*)(void *, void *, int))x1_JC_copyChain;
            joint = ACT_JOINT_HAND;
            type = 2;
            x1_ACT_setHumanHand(parent, 0x8007);
            break;
        case ACT_RELATION_KIND_FACE:
            filter = x1_JC_face;
            joint = ACT_JOINT_HEAD;
            type = 2;
            x1_ACT_setVisible(parent, ACT_PART_FACE, 0);
            break;
        default:
            joint = 0;
            type = 0;
            filter = x1_JC_setParent;
            break;
        }
    } else {
        joint = relation & ACT_RELATION_INDEX_MASK;
        type = 0;
        filter = x1_JC_setParent;
    }
    return x1_ACT_setParent2(x1_actor, type, parent, joint, flags, filter);
}

/*
 * Attaches actor to parent's head joint (type 2, id faceId). On success it
 * hides the parent's own FACE part, ACT_PART_FACE ("FACE" read from the most-
 * to least-significant byte).
 */
Actor *x1_ACT_setFace(Actor *x1_actor, Actor *parent, int faceId) {
    Actor *result;

    result = x1_ACT_setParent(x1_actor, 2, parent, ACT_JOINT_HEAD, faceId);
    if (result != 0) {
        x1_ACT_setVisible(parent, ACT_PART_FACE, 0);
    }
    return result;
}

void *x1_ACT_animGetUserData(Actor *x1_actor) {
    return x1_actor->animation.animUserData;
}

int x1_ACT_animCheckData(Actor *x1_actor) {
    return x1_FCV2_checkData(x1_actor->animation.animData);
}

/*
 * Updates the motion of a root actor and then its children. A child is only
 * flagged with 0x1000 when the root has that flag set.
 */
static void ACT_updateMotionCore(Actor *x1_actor, int pause) {
    int childIndex;
    Actor **children;

    if (x1_actor->parent != 0) {
        return;
    }
    ACT_updateMotionSub(x1_actor, pause);
    if (x1_actor->childCount > 0) {
        if ((x1_actor->flags & 0x1000) == 0) {
            children = x1_actor->children;
            for (childIndex = 0; childIndex < x1_actor->childCount; childIndex++) {
                ACT_updateMotionSub(children[childIndex], pause);
            }
        } else {
            children = x1_actor->children;
            for (childIndex = 0; childIndex < x1_actor->childCount; childIndex++) {
                children[childIndex]->flags |= 0x1000;
            }
        }
    }
}

void x1_ACT_updateMotion(Actor *x1_actor) {
    ACT_updateMotionCore(x1_actor, 0);
}

void x1_ACT_updateMotionPause(Actor *x1_actor) {
    ACT_updateMotionCore(x1_actor, 1);
}

/*
 * Starts the queued next motion when queue has flag 0x1000 set. GameLoopState[1]
 * is skipped while enepc[0] holds an encounter lock.
 */
static inline void ACT_runQueuedMotion(Actor *x1_actor, ActorAnimSlot *queue) {
    if ((queue->flags & 0x1000) && queue->nextDataId != ANIM_DATA_ID_NONE) {
        if ((unsigned int)x1_actor != x1_GameLoopState[1] || x1_enepc[0].encount_lock == 0) {
            x1_ACT_setMotion2(x1_actor, queue->nextDataId, queue->animQueuedFlags);
        }
    }
}

/*
 * Advances one actor's animation by a frame: counts down its pause, transition
 * and hold counters, applies the queued motion, rebuilds and swaps the joint
 * matrices, and runs the joint production.
 */
static void ACT_updateMotionSub(Actor *x1_actor, int pause) {
    ActorAnimationState *animation = &x1_actor->animation;
    ActorAnimSlot *slot = &animation->slot;
    ActorAnimSlot *pending = slot;
    unsigned int slotFlags = slot->flags;
    unsigned int flags = slotFlags;
    void *matrices;
    void *model;
    void *move;
    float frame;

    /* Counts down the pause counter, unless the update is paused. */
    if (pause == 0) {
        if (x1_actor->pauseCounter > 0) {
            x1_actor->pauseCounter--;
        } else {
            x1_actor->pauseCounter = 0;
        }
    }
    if (0x408 == (*(unsigned long long *)x1_actor & 0x408)) {
        return;
    }
    /* Counts down the transition and hold frames. */
    if (0 != x1_actor->transitionFrames) {
        x1_actor->transitionFrames -= 1;
        x1_actor->animation.slot.flags &= 0xbfffffff;
        flags = pending->flags;
    } else if (x1_actor->holdFrames >= 0) {
        x1_actor->holdFrames = x1_actor->holdFrames + -1;
        x1_actor->animation.slot.flags |= 0x40000000;
        if (0 > x1_actor->holdFrames) {
            x1_actor->animation.slot.flags &= 0xbfffffff;
        }
        flags = pending->flags;
    }
    ACT_runQueuedMotion(x1_actor, pending);
    slot = &animation->slot;
    model = x1_actor->modelResource;
    move = x1_actor->move;
    matrices = x1_actor->jointMatrices;
    if (matrices == 0 || (model != 0 && (*(unsigned long long *)model & 0xffffff) != 0x78656c) ||
        (0 != move && (*(unsigned short *)move != 0x4e4a || ((char *)move)[2] != 'T'))) {
        return;
    }
    /* Rebuilds the joint matrix from the actor's transform. */
    x1_CUR_MATRIX_Unit4s();
    x1_CUR_MATRIX_SetT(&x1_actor->position);
    x1_CUR_MATRIX_Rx4s((const int *)&x1_actor->rotation.x);
    x1_CUR_MATRIX_Ry4s((const int *)&x1_actor->rotation.y);
    x1_CUR_MATRIX_Rz4s((const int *)&x1_actor->rotation.z);
    x1_CUR_MATRIX_Sxyz4s(&x1_actor->scale);
    x1_CUR_MATRIX_Get(matrices);
    x1_actor->flags &= ~0x1000;
    /* Swaps the current and previous matrix buffers when the slot asks for it. */
    if ((slotFlags & 0x10000) != 0) {
        void *swapTmp;
        void *valueTmp;

        swapTmp = x1_actor->jointMatrices;
        valueTmp = x1_actor->valueRecords;
        x1_actor->jointMatrices = x1_actor->previousJointMatrices;
        x1_actor->previousJointMatrices = swapTmp;
        x1_actor->animation.slot.bufferIndex = (x1_actor->animation.slot.bufferIndex + 1u) & 1u;
        swapTmp = x1_actor->staticValueRecords;
        x1_actor->staticValueRecords = valueTmp;
        x1_actor->valueRecords = swapTmp;
        QuadwordCopyMatrix(x1_actor->jointMatrices, *&x1_actor->previousJointMatrices);
    }
    x1_FCV2_setStep(slot->speed);
    x1_JNT_animSetFlags(slot->flags);
    /* Blends from the previous pose while the slot has flag 2 and the actor is not paused; otherwise uses the plain
     * flags. */
    if ((slotFlags & 2) != 0 && x1_actor->pauseCounter == 0) {
        unsigned int pausedFlags = 0x8002u;

        if (1 == x1_actor->kind) {
            pausedFlags = 0x8082u;
        }
        if ((x1_actor->flags & 0x200) != 0) {
            pausedFlags |= 0x100;
        }
        if ((x1_actor->flags & 8) != 0 && (x1_actor->drawEnv.flags & 0x100) == 0) {
            pausedFlags |= 0x200;
        }
        if (model != 0) {
            if (strstr((char *)model + 0x10, "chaos") != 0) {
                pausedFlags |= 0x40000;
            }
            if (strstr((char *)model + 0x10, "boss_016") != 0 || strstr((char *)model + 0x10, "boss_019") != 0) {
                pausedFlags |= 0x20000;
            }
        }
        x1_JNT_setFlags(pausedFlags);
        frame = 1.0f - (animation->blendEndFrame - slot->frame) * (1.0f / animation->blendDuration);
        x1_JNT_setInterpMatrix(x1_actor->previousJointMatrices, frame);
        x1_JNT_setCurve(x1_actor->staticValueRecords, x1_actor->valueRecords);
    } else {
        unsigned int plainFlags = 0x8000u;

        if ((x1_actor->flags & 0x200) != 0) {
            plainFlags = 0x8100;
        }

        if ((x1_actor->flags & 8) != 0 && (x1_actor->drawEnv.flags & 0x100) == 0) {
            plainFlags |= 0x200;
        }
        x1_JNT_setFlags(plainFlags);
    }
    x1_JNT_setClipR(animation->blendWork[3]);
    if (x1_FCV2_checkData(animation->animData) != 0 && animation->animData != 0) {
        animation->animData = 0;
    }
    x1_JNT_setModel(model, move);
    x1_JNT_setFCurve(animation->animData, slot->channelMask);
    x1_JNT_setMatrix(x1_actor->jointMatrices);
    x1_JNT_setCurve(x1_actor->staticValueRecords, x1_actor->valueRecords);
    /* Clamps the frame to the forward or reverse limit, by playback direction. */
    frame = slot->frame;
    if (0.0f <= slot->speed) {
        if (slot->forwardLimit < frame) {
            frame = slot->forwardLimit;
        }
    } else {
        if (frame < slot->reverseLimit) {
            frame = slot->reverseLimit;
        }
    }
    x1_JNT_startProduction(frame, &x1_actor->jointProducer, x1_actor);
    x1_JNT_getRootTrans(&x1_actor->rootTranslation);
    if ((x1_actor->jointProducer.pending_output & 0x10) != 0) {
        x1_actor->flags |= 0x2000;
    }
    flags = slot->flags;
    if ((flags & 0x10000000) != 0 && (x1_actor->jointProducer.pending_output & 0x40) != 0) {
        x1_actor->flags = (x1_actor->flags | 0x1000) & 0xffffdfff;
    }
    if ((slotFlags & 0x10000) != 0) {
        slot->flags = slot->flags & 0xfffeffff;
    }
    x1_ANM_update(slot);
}

/*
 * Applies the actor's draw environment to the model renderer: Z write, stencil,
 * transparency, fog and point lights, each when its flag bit is set.
 */
void x1_ACT_setDrawEnv(Actor *x1_actor) {
    ActorDrawEnv *environment = &x1_actor->drawEnv;
    unsigned int flags = environment->flags;
    int lightIndex;

    x1_nmlModelSetZwrite(flags & 2);
    x1_nmlModelSetStencil(flags & 4);
    if ((flags & 1) != 0) {
        x1_nmlModelSetToumei(flags & 1);
        x1_nmlModelSetAlpha(environment->alpha);
        x1_nmlModelSetTransparency(environment->transparency);
    }
    if ((flags & 8) != 0) {
        x1_nmlModelSetFogCol(environment->fogColor);
        x1_nmlModelSetFogDist(environment->fogDistance[0], environment->fogDistance[1], environment->fogDistance[2],
                           environment->fogDistance[3]);
    }
    if ((flags & 0x20) != 0) {
        for (lightIndex = 0; lightIndex < 3; lightIndex++) {
            x1_nmlModelSetPointLight(lightIndex, environment->lightPosition[lightIndex],
                                  environment->lightColor[lightIndex]);
        }
    }
}

/* Draws a root actor, then its children unless the actor has flag 0x1008. */
void x1_ACT_modelDraw(Actor *x1_actor) {
    Actor **children;
    int childIndex;

    if (x1_actor->parent == 0) {
        ACT_modelDrawSub(x1_actor);
        if ((x1_actor->flags & 0x1008) == 0) {
            if (x1_actor->childCount > 0) {
                children = x1_actor->children;
                for (childIndex = 0; childIndex < x1_actor->childCount; childIndex++) {
                    ACT_modelDrawSub(children[childIndex]);
                }
            }
        }
    }
}

/*
 * Draws one actor's model. Pending deferred shape bindings are applied first,
 * then the light, scale and render state are set, and the model is submitted.
 */
static void ACT_modelDrawSub(Actor *x1_actor) {
    void *model;
    void *matrixResource;
    void *move;
    f32(*matrices)[4];
    Actor *parent;
    unsigned int flagsNow;
    Matrix4 matrixBuffer;
    AlignedVector4 scaleVector;
    void (*drawHook)(Actor *);
    int lightFlag;
    int i;
    short (*partAlpha)[2];
    unsigned int texMode;
    unsigned int parentFlags;

    if ((x1_actor->flags & 0x1008) != 0) {
        return;
    }
    model = x1_actor->modelResource;
    matrixResource = x1_actor->matrixResource;
    move = x1_actor->move;
    if (model == 0) {
        return;
    }
    if (move != 0 && (x1_actor->flags & 0x2000) != 0) {
        x1_JNT_animSetFlags(x1_actor->animation.slot.flags);
        x1_JNT_setFlags(0x8000);
        x1_JNT_setModel(model, move);
        x1_JNT_setMatrix(x1_actor->jointMatrices);
        x1_JNT_setModelMatrix();
        i = 0u;
        if (1 <= x1_actor->jointProducer.deferred_count) {
            while (x1_actor->jointProducer.deferred_count > i) {
                ActorShapeBinding *shapeRecord = x1_actor->jointProducer.deferred_limits[i];
                Matrix4 *jointRow = (Matrix4 *)x1_actor->jointMatrices + shapeRecord->jointIndex;

                if ((x1_actor->drawEnv.flags & 0x400) == 0) {
                    x1_nmlModelSetShapeId(shapeRecord->shapeId, (*jointRow)[3][2]);
                }
                i = i + 1;
            }
        }
        x1_actor->flags &= 0xffffdfffu;
        matrices = x1_actor->jointMatrices;
    } else {
        matrices = x1_actor->jointMatrices;
    }
    lightFlag = 1;
    x1_MATRIX_convert4(matrixBuffer, matrices);
    drawHook = x1_actor->draw;
    flagsNow = x1_actor->flags;
    parent = x1_actor->parent;
    if ((flagsNow & ACTOR_FLAG_TRANSLUCENT) == 0) {
        if (((unsigned int)drawHook - 0x1f0000 < 0x1e10000) && (((unsigned int)drawHook & 3) == 0)) {
            drawHook(x1_actor);
            flagsNow = x1_actor->flags;
        } else if (parent != 0) {
            parentFlags = parent->flags;
            if ((parentFlags & 0x8000) != 0) {
                x1_nmlModelSetLight(&parent->light.color_modifier_matrix, &parent->light.normal_matrix);
                lightFlag = 0;
                parentFlags = parent->flags;
            }
            drawHook = parent->draw;
            if ((parentFlags & ACTOR_FLAG_TRANSLUCENT) != 0) {
                x1_ACT_setDrawEnv(parent);
            } else {
                if (((unsigned int)drawHook - 0x1f0000 < 0x1e10000) && (((unsigned int)drawHook & 3) == 0)) {
                    drawHook(parent);
                }
            }
            flagsNow = x1_actor->flags;
        }
    } else {
        x1_ACT_setDrawEnv(x1_actor);
        flagsNow = x1_actor->flags;
    }
    if ((flagsNow & 0x8000) != 0) {
        x1_xglLightCalcMatrix(&x1_actor->light);
        x1_nmlModelSetLight(&x1_actor->light.color_modifier_matrix, &x1_actor->light.normal_matrix);
    } else if (lightFlag) {
        StudioLight *light = x1_xglStudioGetLight2();
        x1_xglLightCalcMatrix(light);
        x1_nmlModelSetLight(&light->color_modifier_matrix, &light->normal_matrix);
    }
    scaleVector = x1_actor->scale;
    if (parent != 0) {
        __asm__ __volatile__("lqc2 vf3, 0(%0)\n\t"
                             "lqc2 vf2, 0(%1)\n\t"
                             "vmul.xyz vf2, vf2, vf3\n\t"
                             "sqc2 vf2, 0(%0)"
                             :
                             : "r"(&scaleVector), "r"(&parent->scale)
                             : "memory");
    }
    x1_nmlModelSetScale(&scaleVector);
    /* Sets the cull bit when the actor is farther from the camera than its cull distance. */
    if (((x1_actor->drawEnv.renderLevel & 0x80) != 0) && x1_nmlModelAskNonLinearCamera() != 0) {
        StudioCamera *camera = x1_xglStudioSelectGetActiveCamera(0);
        x1_actor->drawEnv.renderLevel = x1_actor->drawEnv.renderLevel & 0xfffffeff;
        if (x1_actor->drawEnv.cameraCullDistance < x1_xglPointLengthXZ(&x1_actor->globalPosition, &camera->position.vector)) {
            x1_actor->drawEnv.renderLevel = x1_actor->drawEnv.renderLevel | 0x100;
        }
    }
    /* A child model takes the parent's window and render level; a root model sets its shadow texture. */
    if (parent != 0) {
        if (x1_actor->kind == 1 && (parent->drawEnv.flags & 0x80) != 0) {
            x1_nmlModelClear();
            return;
        }
        x1_nmlModelSetParent(parent->modelResource);
        x1_nmlModelSetWindow(parent->windowId);
        x1_nmlModelSetRenderLevel(parent->drawEnv.renderLevel);
        if ((parent->drawEnv.flags & 0x10) != 0) {
            x1_nmlModelSetAxisSymmetry(parent->position.y);
        }
    } else {
        for (i = 0; i < x1_actor->mapShadowPartCount; i = i + 1) {
            x1_nmlModelSetMapShadowParts(x1_actor->mapShadowPartIds[i]);
        }
        texMode = 0;
        switch (x1_actor->shadow_kind) {
        case 5: x1_nmlModelSetTexMap(1, x1_actor->shadowSize, x1_actor->shadowClipScale); break;
        case 10:
            texMode = 0x40000;
            x1_nmlModelSetTexMap(texMode | 1, x1_actor->shadowSize, x1_actor->shadowClipScale);
            break;
        case 6: x1_nmlModelSetTexMap(3, x1_actor->shadowSize, x1_actor->shadowClipScale); break;
        case 7:
            texMode = 0x10000;
            x1_nmlModelSetTexMap(texMode | 1, x1_actor->shadowSize, x1_actor->shadowClipScale);
            break;
        case 8:
            texMode = 0x20000;
            x1_nmlModelSetTexMap(texMode | 1, x1_actor->shadowSize, x1_actor->shadowClipScale);
            break;
        case 9: x1_nmlModelSetTexMap(0x30000, x1_actor->shadowSize, x1_actor->shadowClipScale); break;
        default: break;
        }
        x1_nmlModelSetWindow(x1_actor->windowId);
        x1_nmlModelSetRenderLevel(x1_actor->drawEnv.renderLevel);
        if ((x1_actor->drawEnv.flags & 0x10) != 0) {
            x1_nmlModelSetAxisSymmetry(x1_actor->position.y);
        }
    }
    /* Per-model render state, then the draw call. */
    x1_nmlModelSetFaceModel(x1_actor->kind == 1);
    x1_nmlModelSetHumanModel(x1_actor->humanKind);
    x1_nmlModelSetSortOffset(x1_actor->sortOffset);
    x1_nmlModelSetPixelAlpha(x1_actor->drawEnv.pixelAlpha);
    i = 0;
    if (x1_actor->drawEnv.partAlphaCount >= 1) {
        partAlpha = x1_actor->drawEnv.partAlpha;
        do {
            x1_nmlModelSetPartsPixelAlpha((*partAlpha)[1], (*partAlpha)[0]);
            i = i + 1;
            partAlpha++;
        } while (i < x1_actor->drawEnv.partAlphaCount);
    }
    if ((x1_actor->drawEnv.flags & 0x200) != 0) {
        x1_nmlModelSetClip(1);
    }
    if ((x1_actor->drawEnv.flags & 0x40) != 0) {
        x1_nmlModelSetShadowHeight(0.0f);
    }
    /* Draws through the actor's own model when flag 0x4000 is set, else through the shared model entry. */
    if ((x1_actor->flags & 0x4000) != 0) {
        x1_MDL_draw(&x1_actor->model[0].model, matrixBuffer);
        x1_nmlModelGetGblPosition(&x1_actor->globalPosition);
    } else {
        x1_nmlModelSetTexture(matrixResource);
        x1_nmlModelSetPlace(matrixBuffer);
        x1_MDL_partsSetVisible(&x1_actor->model[0].model);
        x1_nmlModelEntry(model);
        x1_nmlModelGetGblPosition(&x1_actor->globalPosition);
    }
    (void)move;
    (void)scaleVector;
}

/*
 * Creates the actor's model from its resource. With a move, the actor's joint
 * matrices start after the base and extra joints.
 */
void x1_ACT_setModelWrapper(Actor *x1_actor, int unused) {
    ActorModelState *modelState = x1_actor->model;
    void *resource = x1_actor->modelResource;
    ActorMoveHeader *move = x1_actor->move;
    void *matrixResource = x1_actor->matrixResource;
    Matrix4 *rootMatrices;

    if (resource != 0) {
        if (move == 0) {
            x1_MDL_create(&modelState->model, resource);
            return;
        }
        x1_MDL_create(&modelState->model, resource);
        rootMatrices = x1_JNT_getRootElement(move);
        rootMatrices = &rootMatrices[move->baseJointCount + move->extraJointCount];
        modelState->model.matrixResource = matrixResource;
        x1_actor->flags |= 0x4000;
        modelState->jointMatrices = rootMatrices;
    }
}

/*
 * Loads actor's model, matrices and move from resource resourceId, retrying with
 * the low byte cleared. For an id without a sub-id, the actor's face actor is
 * also created.
 */
void x1_ACT_loadResource(Actor *x1_actor, int resourceId) {
    int fileId = resourceId & 0x00ffffff;
    ActorResource *resource = (ActorResource *)x1_RES_loadFile(-1, 0, fileId, 0);
    void *model;
    void *matrices;
    void *move;
    Actor *face;

    if (0 == resource) {
        if ((fileId & 0x00ff0000) == 0) {
            resource = (ActorResource *)x1_RES_loadFile(-1, 0, fileId & 0x00ffff00, 0);
        }
    }
    if (0 != resource) {
        model = resource->model;
        matrices = resource->matrices;
        move = resource->move;
    } else {
        model = 0;
        matrices = 0;
        move = 0;
    }
    x1_actor->modelResource = model;
    x1_actor->matrixResource = matrices;
    x1_actor->move = move;
    x1_ACT_allocMatrix(x1_actor, -1);
    x1_ACT_setModelWrapper(x1_actor, 0);
    if (0 == (resourceId & 0x00fff000u)) {
        int kind = x1_actor->inUseId;

        {
            if (0x600 >= (kind & 0x00ffff00)) {
                face = x1_ACT_create(-2, kind + 0x10000);
                x1_ACT_loadResource(face, kind + 0x10000);
                if (face->modelResource != 0) {
                    face->shadow_kind = 0u;
                    face->flags &= ~0x20;
                    x1_ACT_initMotion(face);
                    x1_ACT_setRelation(face, x1_actor, 0x8200u, 1);
                } else {
                    x1_ACT_dispose2(face, 1u);
                }
            }
        }
        x1_ACT_setHumanHand(x1_actor, 0);
        if (0 == move) {
            x1_actor->shadow_kind = 0;
            x1_actor->flags &= ~0x20;
        }
    }
}

/* No-op: reads no argument and changes no state. */
void x1_ACT_initMTNResource(void) {}

/* No-op. */
void x1_ACT_resourceInit(void) {}

/*
 * Resets actor's animation slot and blend state, sets up its joint producer
 * with the default consumers, and adds the eye and head look consumers.
 */
void x1_ACT_initMotion(Actor *x1_actor) {
    static float min[3];
    static float max[3];
    ActorAnimationState *animation = &x1_actor->animation;
    ActorAnimSlot *slot = &animation->slot;
    int enemyIndex;
    Vector4 *cleared = x1_actor->cleared600;
    unsigned short channelMask = 0x1ff;
    int flags = 8;

    slot->currentDataId = ANIM_DATA_ID_NONE;
    slot->nextDataId = ANIM_DATA_ID_NONE;
    slot->flags = flags;
    slot->channelMask = channelMask;
    slot->speed = ANIM_SPEED_DEFAULT;
    animation->blendDuration = ANIM_BLEND_DURATION_DEFAULT;
    animation->blendWork[2] = 0;
    animation->blendWork[0] = 0;
    animation->blendWork[1] = 0;
    animation->blendWork[3] = 0;
    animation->animData = 0;
    QuadwordZero(&cleared[0]);
    QuadwordZero(&cleared[1]);
    x1_actor->attachmentCount = 0;
    x1_JNT_initProducer(&x1_actor->jointProducer);
    x1_JNT_addConsumer(&x1_actor->jointProducer, 0, x1_JNT_computeMatrix, 0);

    do {
        if (x1_actor->modelResource != 0 && strstr((char *)x1_actor->modelResource + 0x10, "_face") != 0) {
            x1_JNT_addConsumer(&x1_actor->jointProducer, 5, x1_LOOK_eyeL_cont, (int)x1_actor);
            x1_JNT_addConsumer(&x1_actor->jointProducer, 8, x1_LOOK_eyeR_cont, (int)x1_actor);
            break;
        }

        enemyIndex = x1_actor->number;
        if (enemyIndex < ENEMY_COUNT) {
            x1_enepc[enemyIndex].look_target.lookat_point = 0;
            x1_enepc[enemyIndex].look_target.control = 0;
            x1_enepc[enemyIndex].look_angles.x = x1_enepc[enemyIndex].look_angles.y = x1_enepc[enemyIndex].look_angles.z = 0.0f;
            x1_enepc[enemyIndex].look_limits.minimum = min;
            x1_enepc[enemyIndex].look_limits.maximum = max;
            min[0] = -0.52359879f;
            min[1] = -1.39626348f;
            min[2] = max[0] = 0.52359879f;
            max[1] = 1.39626348f;
            max[2] = 1.91986215f;
        }
        x1_JNT_addConsumer(&x1_actor->jointProducer, ACT_JOINT_SEBO, x1_LOOK_sebo_cont, (int)x1_actor);
        x1_JNT_addConsumer(&x1_actor->jointProducer, ACT_JOINT_HEAD, x1_LOOK_head_cont, (int)x1_actor);
    } while (0);
}

/*
 * Sets the current motion of actor to motionId. ANIM_MOTION_CLEAR drops the
 * motion and resets the joint matrices instead.
 */
void x1_ACT_setMotion(Actor *x1_actor, int motionId) {
    ActorAnimationState *animation = &x1_actor->animation;
    ActorAnimSlot *slot = &animation->slot;

    if (motionId == ANIM_MOTION_CLEAR) {
        void *move;
        void *model;

        x1_ACT_resetMatrix(x1_actor);
        animation->animPack = 0;
        animation->animData = 0;
        animation->animUserData = 0;
        animation->slot.flags &= 0xdfffeff6;
        animation->slot.speed = ANIM_SPEED_DEFAULT;
        animation->slot.currentDataId = 0;
        animation->slot.frame = 0;
        animation->slot.reverseLimit = 0;
        animation->slot.forwardLimit = 0;
        move = x1_actor->move;
        model = x1_actor->modelResource;
        x1_JNT_setFlags(0x8000);
        x1_JNT_setModel(model, move);
        x1_JNT_setMatrix(x1_actor->jointMatrices);
        x1_JNT_setModelMatrix();
        return;
    }
    if (slot->currentDataId == motionId && (slot->flags & 0x20000000) == 0) {
        return;
    }
    slot->currentDataId = motionId & ANIM_DATA_ID_MASK;
    slot->nextDataId = ANIM_DATA_ID_NONE;
    slot->animQueuedFlags = 0;
    x1_ANM_reset(slot, x1_actor->animPackTables[(motionId >> 8) & 7]);
    slot->flags = (slot->flags & 0xdffffff6) | 0x10000;
}

/*
 * Starts motion motionId on actor with flags; ANIM_MOTION_CLEAR drops the motion
 * instead. Requesting the current motion only ORs in flags. A new motion is
 * queued as the next one while flag 2 is set in the slot, unless flag 0x20 is
 * set, which starts it at once.
 */
void x1_ACT_setMotion2(Actor *x1_actor, int motionId, unsigned int flags) {
    ActorAnimationState *animation = &x1_actor->animation;
    ActorAnimSlot *slot = &animation->slot;
    unsigned int slotFlags;
    unsigned int bank;

    if (motionId == ANIM_MOTION_CLEAR) {
        void *move;
        void *model;

        x1_ACT_resetMatrix(x1_actor);
        slot->currentDataId = 0u;
        animation->animPack = (void *)0;
        animation->animData = 0u;
        animation->animUserData = 0u;
        slot->flags &= 0xdfffeff6u;
        slot->frame = 0.0f;
        slot->speed = ANIM_SPEED_DEFAULT;
        slot->reverseLimit = 0.0f;
        slot->forwardLimit = 0.0f;
        move = x1_actor->move;
        model = x1_actor->modelResource;
        x1_JNT_setFlags(0x8000u);
        x1_JNT_setModel(model, move);
        x1_JNT_setMatrix(x1_actor->jointMatrices);
        x1_JNT_setModelMatrix();
    } else {
        if (slot->currentDataId != motionId || (flags & 0x20000000) != 0) {
            if (slot->currentDataId == motionId) {
                slotFlags = slot->flags;
            } else {
                slotFlags = slot->flags;
                if (0 == (slotFlags & 0x2)) {
                    flags |= 0x10000;
                } else if (slot->nextDataId == ANIM_DATA_ID_NONE) {
                    void *swapTmp;
                    void *valueTmp;

                    if (0 == (slotFlags & 0x20u)) {
                        slot->nextDataId = motionId;
                        slot->animQueuedFlags = flags;
                        slot->forwardLimit = animation->blendEndFrame;
                        return;
                    }
                    swapTmp = x1_actor->jointMatrices;
                    valueTmp = x1_actor->valueRecords;
                    x1_actor->jointMatrices = x1_actor->previousJointMatrices;
                    x1_actor->previousJointMatrices = swapTmp;
                    x1_actor->animation.slot.bufferIndex = (x1_actor->animation.slot.bufferIndex + 1) & 1;
                    swapTmp = x1_actor->staticValueRecords;
                    x1_actor->staticValueRecords = valueTmp;
                    x1_actor->valueRecords = swapTmp;
                    QuadwordCopyMatrix(x1_actor->jointMatrices, x1_actor->previousJointMatrices);
                    animation->previousDataId = slot->currentDataId;
                    slot->nextDataId = ANIM_DATA_ID_NONE;
                    slot->currentDataId = motionId & ANIM_DATA_ID_MASK;
                    flags &= 0xdfffffff;
                    slot->flags = (slot->flags & 0xdffffff7) | flags;
                    slot->animQueuedFlags = 0;
                    bank = (motionId >> 8) & 7;
                    x1_ANM_reset(slot, x1_actor->animPackTables[bank]);
                    return;
                }
            }
            animation->previousDataId = slot->currentDataId;
            slot->nextDataId = ANIM_DATA_ID_NONE;
            slot->currentDataId = motionId & ANIM_DATA_ID_MASK;
            flags &= 0xdfffffff;
            slot->flags = (slotFlags & 0xdffffff6) | flags;
            slot->animQueuedFlags = 0;
            bank = (motionId >> 8) & 7;
            x1_ANM_reset(slot, x1_actor->animPackTables[bank]);
        } else {
            flags &= 0xdfffffff;
            slot->flags |= flags;
        }
    }
}

void *x1_ACT_animGetData(Actor *x1_actor, unsigned int dataId) {
    dataId &= ANIM_DATA_ID_MASK;
    return x1_PACK_getEntry(x1_actor->animPackTables[dataId >> 8], dataId & 0xff);
}

void x1_ACT_animGetCurrent(Actor *x1_actor) {
    ActorAnimSlot *slot = &x1_actor->animation.slot;

    x1_ANM_getEntry(slot, x1_actor->animPackTables[(slot->currentDataId >> 8) & 7]);
}

/* Loads the animation pack for id from bank into the actor's pack table 0, with a default pack as fallback. */
void x1_ACT_loadMotion(Actor *x1_actor, int id, int bank) {
    unsigned short kind;
    int kindFlags;
    void *pack;

    if ((id & 0x00ff0000) != 0) {
        return;
    }
    id &= 0x00ffffff;
    kindFlags = x1_actor->inUseId & 0xf000;
    kind = x1_actor->inUseId;
    if (kindFlags == 0x5000 || kindFlags == 0x6000) {
        x1_actor->animPackTables[0] = 0;
        x1_ACT_setMotion(x1_actor, 0x8000);
        return;
    }
    bank = bank == 2 ? 1 : bank;
    pack = 0;
    if ((int)x1_GameLoopState[6] <= 0x0fffffff) {
        pack = (void *)x1_RES_loadFile(-1, 2, ((unsigned int)bank << 24) + id, 0);
        if (pack == 0) {
            pack = (void *)x1_RES_loadFile(-1, 2, 0x01000001, 0);
            kind = x1_actor->inUseId;
        } else {
            kind = x1_actor->inUseId;
        }
    }
    x1_actor->animPackTables[0] = pack;
    if ((kind & 0xf000) != 0x5000 && (kind & 0xf000) != 0x6000) {
        x1_ACT_setMotion(x1_actor, 0x8000);
    }
}

/* Sets pack table slot to motion for target, or for every actor when target is 0. */
void x1_ACT_initExMotion(Actor *target, unsigned int slot, void *motion) {
    int i;

    if (target == 0) {
        for (i = 0; i < ACTOR_COUNT; i++) {
            x1_actor[i].animPackTables[slot] = motion;
        }
        return;
    }

    target->animPackTables[slot] = motion;
}

/* Shows or hides model part; part numbers from 128 up are group parts. */
void x1_ACT_setVisible(Actor *x1_actor, int part, int visible) {
    if ((unsigned int)part >= 128) {
        x1_MDL_setGroupVisible(x1_actor->model, part, visible);
    } else {
        x1_MDL_setVisible(x1_actor->model, part, visible);
    }
}

/*
 * Shows the hand models selected by hand: bits 0-7 pick the right hand and
 * bits 8-15 the left, with 0x80 meaning none. Other hand models are hidden first.
 */
void x1_ACT_setHumanHand(Actor *x1_actor, int hand) {
    int left;
    int right;
    int handNameIndex;
    unsigned int pattern[4];

    if ((x1_actor->flags & 0x4000) != 0) {
        right = hand & HAND_SELECT_MASK;
        left = (hand >> 8) & HAND_SELECT_MASK;
        if (left != right) {
            if (left != HAND_SELECT_NONE) {
                for (handNameIndex = 0; tblHand[handNameIndex] != 0; handNameIndex++) {
                    pattern[HAND_SUFFIX] = HAND_SUFFIX_LEFT;
                    pattern[HAND_NAME_MASK] = HAND_FULL_NAME_MASK;
                    pattern[HAND_SUFFIX_MASK] = HAND_SUFFIX_ONLY_MASK;
                    pattern[HAND_NAME] = tblHand[handNameIndex];
                    x1_MDL_setNameVisible(x1_actor->model, &pattern, 0);
                }
                pattern[HAND_NAME] = tblHand[left];
                pattern[HAND_SUFFIX] = HAND_SUFFIX_LEFT;
                pattern[HAND_NAME_MASK] = HAND_FULL_NAME_MASK;
                pattern[HAND_SUFFIX_MASK] = HAND_SUFFIX_ONLY_MASK;
                x1_MDL_setNameVisible(x1_actor->model, &pattern, 1);
            }
            if (right != HAND_SELECT_NONE) {
                for (handNameIndex = 0; tblHand[handNameIndex] != 0; handNameIndex++) {
                    pattern[HAND_SUFFIX] = HAND_SUFFIX_RIGHT;
                    pattern[HAND_NAME_MASK] = HAND_FULL_NAME_MASK;
                    pattern[HAND_SUFFIX_MASK] = HAND_SUFFIX_ONLY_MASK;
                    pattern[HAND_NAME] = tblHand[handNameIndex];
                    x1_MDL_setNameVisible(x1_actor->model, &pattern, 0);
                }
                pattern[HAND_NAME] = tblHand[right];
                pattern[HAND_SUFFIX] = HAND_SUFFIX_RIGHT;
                pattern[HAND_NAME_MASK] = HAND_FULL_NAME_MASK;
                pattern[HAND_SUFFIX_MASK] = HAND_SUFFIX_ONLY_MASK;
                x1_MDL_setNameVisible(x1_actor->model, &pattern, 1);
            }
        } else if (left != HAND_SELECT_NONE) {
            for (handNameIndex = 0; tblHand[handNameIndex] != 0; handNameIndex++) {
                pattern[HAND_SUFFIX] = 0;
                pattern[HAND_NAME_MASK] = HAND_FULL_NAME_MASK;
                pattern[HAND_SUFFIX_MASK] = 0;
                pattern[HAND_NAME] = tblHand[handNameIndex];
                x1_MDL_setNameVisible(x1_actor->model, &pattern, 0);
            }
            pattern[HAND_NAME] = tblHand[left];
            pattern[HAND_SUFFIX] = 0;
            pattern[HAND_NAME_MASK] = HAND_FULL_NAME_MASK;
            pattern[HAND_SUFFIX_MASK] = 0;
            x1_MDL_setNameVisible(x1_actor->model, &pattern, 1);
        }
    }
}
