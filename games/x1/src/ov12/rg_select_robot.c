/*
 * OV12 original TU 71: 0x00a3cd10..0x00a3e518 (26 functions)
 * The robot selection screen.
 */
#include "common.h"
#include "shared.h"
#include "main/act_1.h"
#include "main/act_2.h"
#include "main/xgl_cd.h"
#include "main/xgl_font.h"
#include "main/xgl_light.h"
#include "main/xgl_studio.h"
#include "ov12/assert_prog.h"
#include "ov12/rg_battle_common_data.h"
#include "ov12/rg_dispmodel.h"
#include "ov12/rg_error.h"
#include "ov12/rg_get_frame_time.h"
#include "ov12/rg_filesys.h"
#include "ov12/rg_heap.h"
#include "ov12/rg_select_robot.h"
#include "main/xgl_thread.h"
#include "ov12/xrg_actor.h"
#include "ov12/xrg_rand_int.h"
#include "x1_xrg_models.h"

/* Completion codes of the xglCdReadFile callback. */
#define CD_READ_COMPLETE 4
#define CD_READ_ERROR_LIMIT (-2)

/* Mode of xglCdReadFile: read into the caller's buffer. */
#define CD_READ_MODE_BUFFER 1

/* Size of the heap arena of the preview actors, and of each file's region. */
#define SELECT_ROBOT_ARENA_SIZE 0xC00000U
#define SELECT_ROBOT_REGION_SIZE 0xC0000

/* Size of the weapon child records. */
#define SELECT_ROBOT_CHILD_SIZE sizeof(RgSelectRobot)

#define SELECT_ROBOT_NO_ACTOR (-1)

/* Preview actor setup and fading. */
#define SELECT_ROBOT_EX_MOTION_BLEND 8
#define SELECT_ROBOT_WEAPON_MOTION_BASE 2048
#define SELECT_ROBOT_ALPHA 68
#define SELECT_ROBOT_SHADOW_KIND 7
#define SELECT_ROBOT_SHADOW_SIZE 48
#define SELECT_ROBOT_FADE_STEP 0.2f
#define SELECT_ROBOT_DISPOSE_DELAY 3
#define SELECT_ROBOT_YAW_FOLLOW 0.2f
#define SELECT_ROBOT_WEAPON_BLINK_FRAMES 10
#define SELECT_ROBOT_PI 3.1415927f
#define SELECT_ROBOT_TWO_PI 6.2831855f

typedef union AlignedLightVector {
    double alignment;
    Vector4 value;
    float components[4];
} AlignedLightVector;

typedef struct AlignedLightBlock {
    AlignedLightVector vectors[4];
} AlignedLightBlock;

/* Cancels the pending CD read (main/xgl_cd.c). */
extern void x1_xglCdReadCancel(void);

/*
 * main/xgl_light.c takes the intensity as an XglLightQuadword; this TU's
 * 8-aligned AlignedLightVector blocks are passed as their Vector4 member, since
 * a 16-aligned union would change the data alignment.
 */
extern void x1_xglLightIntensityAmbient(StudioLight *light, const Vector4 *intensity);
extern void x1_xglLightIntensityParallel(StudioLight *light, unsigned int index, const Vector4 *intensity);
/* Defined outside this file: file-name and assertion strings. */
extern const char x1_selectRobotAssertFileNumWithinDataMax[];
extern const char x1_selectRobotFloorModelFileName[];
extern const char x1_selectRobotDataDirectory[];
extern const char x1_selectRobotFloorModelName[];
extern const char x1_selectRobotAssertActStatOk[];
extern const char x1_selectRobotAssertActDataNumAtLeastThree[];
extern const char x1_selectRobotAssertActActorNil[];
extern const char x1_selectRobotAssertNewNotNil[];
extern const char x1_selectRobotAssertWepEssNotNil[];
extern const char x1_selectRobotUnknownActStatError[];
extern const char x1_selectRobotUnknownRobotKindFormat[];
extern const char x1_selectRobotAssertActBufferNotNil[];
extern const char x1_selectRobotDebugStateFormat[];
extern const char x1_selectRobotDebugWeaponFormat[];

/* Declared here: the load state (defined below, in this order; the order
 * fixes the layout of the .bss). */
static int s_bLoading;
static unsigned int s_uReqNum;
static unsigned int s_uOkNum;
static void *s_pWhoAreYou;

static void x1__InitSelRob(RgSelectRobot *pCont);
static void x1__DestructSelRob(RgSelectRobot *pCont);
static void _JobAct(RgSelectRobot *pCont, float deltaTime);
static void *_InitAct(RgSelectRobot *pCont, unsigned char *x1_cursor, int regionBytes, int count);
static void _ActorPosUpdate(RgSelectRobot *pCont);
static void _ActivateAct(RgSelectRobot *pCont);
static void _ReqAct(RgSelectRobot *pCont, XrgActorEssence *essence, RgWeaponEssence **weapons, int *extra);
static void _DestructAct(RgSelectRobot *pCont);
static void _DrawAct(RgSelectRobot *pCont);
static int _ReqLoad(const char *const *names, void *const *buffers, unsigned int count, void *owner);
/* The definition takes no parameter; the original calls pass one node
   pointer, which its empty body ignores. */
static void x1__DumpHead();

static int s_bLoading = 0;

static unsigned int s_uReqNum;
static unsigned int s_uOkNum;
static char s_aszData[RG_SELECT_ROBOT_FILE_MAX][RG_SELECT_ROBOT_NAME_SIZE];
static void *s_apBuf[RG_SELECT_ROBOT_FILE_MAX];
static void *s_pWhoAreYou;

const char x1_selectRobotWhoAreYouWarning[] = "who are you ?";

const char x1_selectRobotSourcePath[] = "../rg_select_robot.euc.c";

const char x1_selectRobotAssertActNotNil[] = "pAct != NIL";

const AlignedLightBlock x1_selectRobotLightIntensityBlock = {
    .vectors = {{.components = {0x1.0p-2f, 0x1.0p-2f, 0x1.0p-2f, 0x1.0p+0f}},
                {.components = {0x1.99999ap-1f, 0x1.99999ap-1f, 0x1.99999ap-1f, 0x1.0p+0f}},
                {.components = {0x1.0p-1f, 0x1.0p-1f, 0x1.0p-1f, 0x1.0p+0f}},
                {.components = {0x1.0p-1f, 0x1.0p-1f, 0x1.0p-1f, 0x1.0p+0f}}}};

const char x1_selectRobotAssertContNotNil[16] = "pCont != NIL";

/*
 * xglCdReadFile's completion callback: only completion code 4 does anything.
 * It counts the read when a requester (s_pWhoAreYou) is on file to receive it,
 * and logs a warning otherwise. Every other code is ignored.
 */
static void _ReadCallback(int completionCode, int value) {
    if (completionCode < CD_READ_ERROR_LIMIT) {
        return;
    }
    if (completionCode < CD_READ_COMPLETE) {
        return;
    }
    if (completionCode != CD_READ_COMPLETE) {
        return;
    }
    if (s_pWhoAreYou != 0) {
        s_uOkNum++;
    } else {
        x1_RgWarn(x1_selectRobotWhoAreYouWarning, x1_selectRobotSourcePath, 55);
    }
    s_bLoading = 0;
}

static void _KillLoad(void) {
    if (s_bLoading != 0) {
        x1_xglCdReadCancel();
        s_bLoading = 0;
    }
    s_uReqNum = (s_uOkNum = 0);
    s_pWhoAreYou = 0;
}

static void _KillLoadIfMe(void *owner) {
    if (s_uReqNum != 0) {
        if (s_pWhoAreYou == owner) {
            _KillLoad();
        }
    }
}

/*
 * Cancels the current asynchronous load, then installs the next request:
 * names[i] is copied into slot i and buffers[i] becomes its buffer.  A
 * request held by another owner refuses the call and returns 0.
 */
static int _ReqLoad(const char *const *names, void *const *buffers, unsigned int count, void *owner) {
    unsigned int i;

    if (count > RG_SELECT_ROBOT_FILE_MAX) {
        x1_assert_prog(x1_selectRobotAssertFileNumWithinDataMax, x1_selectRobotSourcePath, 94);
    }
    if (s_pWhoAreYou == owner || s_pWhoAreYou == 0) {
        _KillLoad();
        for (i = 0; i < count; i++) {
            strcpy(s_aszData[i], names[i]);
            s_apBuf[i] = buffers[i];
        }
        s_uReqNum = count;
        s_pWhoAreYou = owner;
        s_uOkNum = 0;
        return 1;
    }
    return 0;
}

static int _IsEndOfLoad(void) {
    if (s_bLoading == 0) {
        if (s_uReqNum != 0) {
            if (s_uOkNum >= s_uReqNum)
                return 1;
        }
    }
    return 0;
}

static void _JobLoad(void) {
    if (s_uReqNum != 0 && s_uOkNum < s_uReqNum) {
        if (s_bLoading == 0 &&
            x1_xglCdReadFileCallback(s_aszData[s_uOkNum], s_apBuf[s_uOkNum], CD_READ_MODE_BUFFER, _ReadCallback) >= 0) {
            s_bLoading = 1;
        }
        return;
    }
    s_pWhoAreYou = 0;
}

/*
 * Reset the paired request-completion counters through the helper interface
 * used by the load-state owner.  Its parameter order is completion then
 * request, while the reset order is request then completion.
 */
static __inline__ void ResetLoadCounts(unsigned int *completed_count, unsigned int *request_count) {
    *request_count = 0;
    *completed_count = 0;
}

static void _InitLoad(void) {
    s_bLoading = 0;
    ResetLoadCounts(&s_uOkNum, &s_uReqNum);
    s_pWhoAreYou = 0;
    x1_xglCdReadCancel();
}

/*
 * Resets a preview record and carves its file buffers from cursor. With a
 * nonzero count it also allocates the weapon children and reads the floor
 * model. Returns the advanced cursor.
 */
static void *_InitAct(RgSelectRobot *pCont, unsigned char *x1_cursor, int regionBytes, int count) {
    RgSelectRobot *child;
    unsigned int i;

    if (pCont == 0) {
        x1_assert_prog(x1_selectRobotAssertActNotNil, x1_selectRobotSourcePath, 183);
    }
    pCont->screenPos = 0.0f;
    pCont->actorID = SELECT_ROBOT_NO_ACTOR;
    pCont->state = RG_SELECT_ROBOT_STATE_IDLE;
    pCont->x1_actor = 0;
    pCont->nameCount = 0;
    pCont->parent = 0;
    pCont->drawCount = 0;
    pCont->displayYaw = pCont->screenPos;
    pCont->displayPosition = pCont->screenPos;
    pCont->screenPosBefore = pCont->screenPos;
    pCont->screenPosSerial = 0;
    pCont->displayYawBefore = pCont->displayYaw;
    pCont->shownSerial = 0;
    pCont->actorKnown = 0;

    for (i = 0; i < RG_SELECT_ROBOT_FILE_MAX; i++) {
        pCont->names[i][0] = 0;
        pCont->buffers[i] = x1_cursor;
        x1_cursor += regionBytes;
    }
    if (count != 0) {
        pCont->hasWeapons = 1;
        for (i = 0; i < RG_SELECT_ROBOT_WEAPON_NUM; i++) {
            child = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), SELECT_ROBOT_CHILD_SIZE, x1_selectRobotSourcePath, 204);
            pCont->weapons[i] = child;
            x1_cursor = _InitAct(child, x1_cursor, regionBytes, 0);
            child->parent = pCont;
            child->weaponSlot = i;
            pCont->weaponActive[i] = 0;
            child->weapon = 0;
        }

        pCont->fileData = x1_RgFileSysRead(x1_InstanceOfRgFileSys(), x1_selectRobotFloorModelFileName, x1_selectRobotDataDirectory);
        if (pCont->fileData != 0) {
            pCont->displayModel = x1_CreateXrgDispModelImpl(pCont->fileData->data, x1_selectRobotFloorModelName);
        }
    } else {
        pCont->displayModel = 0;
        pCont->hasWeapons = 0;
        do {
            pCont->fileData = 0;
        } while (0);
    }
    return x1_cursor;
}

/* Sets the ambient light and three parallel lights of a preview actor, with the intensities scaled by 0.8. */
void x1__select_light(StudioLight *light) {
    static AlignedLightBlock asDirection = {
        .vectors = {{.components = {0.0f, 0.0f, 0.0f, 0x1.0p+0f}},
                    {.components = {-0x1.0c3e5p-2f, 0x1.0ffa8ep-1f, -0x1.45216cp-6f, 0x1.0p+0f}},
                    {.components = {0x1.2d97c8p+1f, 0x1.45facp+0f, 0x1.921fb6p+1f, 0x1.0p+0f}},
                    {.components = {0x1.71e67ep-2f, 0x1.e350ap+1f, 0x1.d38938p-6f, 0x1.0p+0f}}}};
    AlignedLightBlock intensity;
    int i;

    intensity.vectors[0] = x1_selectRobotLightIntensityBlock.vectors[0];
    intensity.vectors[1] = x1_selectRobotLightIntensityBlock.vectors[1];
    intensity.vectors[2] = x1_selectRobotLightIntensityBlock.vectors[2];
    intensity.vectors[3] = x1_selectRobotLightIntensityBlock.vectors[3];

    for (i = 0; i < 4; i++) {
        intensity.vectors[i].components[0] *= 0.8f;
        intensity.vectors[i].components[1] *= 0.8f;
        intensity.vectors[i].components[2] *= 0.8f;
    }

    for (i = 0; i < 4; i++) {
        if (i == 0) {
            x1_xglLightIntensityAmbient(light, &intensity.vectors[0].value);
        } else {
            x1_xglLightIntensityParallel(light, i - 1, &intensity.vectors[i].value);
            x1_xglLightAngle(light, i - 1, &asDirection.vectors[i].value);
        }
    }
}

/* The screen position that the picture shows: on its way from where the last logic frame found it. */
static float _ShownScreenPos(const RgSelectRobot *pCont) {
    if ((x1_RgShownReached >= 1.0f && x1_RgShownTick) || pCont->screenPosSerial != x1_RgShownSerial) {
        return pCont->screenPos;
    }
    return x1_RgShownBetween(pCont->screenPosBefore, pCont->screenPos);
}

/* The turn of the floor model that the picture shows. */
static float _ShownYaw(const RgSelectRobot *pCont) {
    if ((x1_RgShownReached >= 1.0f && x1_RgShownTick) || pCont->shownSerial != x1_RgShownSerial) {
        return pCont->displayYaw;
    }
    return x1_RgShownBetweenAngle(pCont->displayYawBefore, pCont->displayYaw);
}

/* The two positions _ActorPos interpolates between, weighted by
   RgSelectRobot::screenPos: index 1 is the weighted argument, index 0 the
   complement-weighted one. */
static void _ActorPos(RgSelectRobot *pCont, RgVector position, float screenPos) {
    static RgVector s_aPos[2] = {{0x1.333334p+1f, -0x1.8p+0f, -0x1.a66666p+2f, 0.0f},
                                 {-0x1.333334p+1f, -0x1.8p+0f, -0x1.a66666p+2f, 0.0f}};
    x1_XrgLinearIntpVector(position, s_aPos[1], s_aPos[0], screenPos);
}

/*
 * Places the root preview actor at its screen position and eases its displayed
 * yaw toward displayPosition, keeping the yaw wrapped to +/-PI.
 */
static void _ActorPosUpdate(RgSelectRobot *pCont) {
    Actor *x1_actor;
    RgVector position;
    float yawDelta;
    float yaw;
    float wrappedYaw;

    if (pCont->x1_actor == 0) {
        return;
    }
    if (pCont->parent != 0) {
        return;
    }
    _ActorPos(pCont, position, pCont->screenPos);
    x1_actor = pCont->x1_actor;
    if (x1_RgShownTrack) {
        /* The picture before shows the actor where the logic frame before put it (the values the
         * pictures between wrote into the actor are not the logic's). */
        if (pCont->actorKnown && pCont->shownSerial + 1 == x1_RgShownSerial) {
            memcpy(pCont->actorFrom, pCont->actorTo, sizeof(pCont->actorFrom));
        } else {
            pCont->actorFrom[0] = position[0];
            pCont->actorFrom[1] = position[1];
            pCont->actorFrom[2] = position[2];
            pCont->actorFrom[3] = pCont->displayYaw;
        }
        pCont->actorTo[0] = position[0];
        pCont->actorTo[1] = position[1];
        pCont->actorTo[2] = position[2];
        pCont->actorTo[3] = pCont->displayYaw;
        pCont->actorKnown = 1;
        pCont->displayYawBefore = pCont->displayYaw;
        pCont->shownSerial = x1_RgShownSerial;
    }
    x1_actor->position.x = position[0];
    x1_actor->position.y = position[1];
    x1_actor->position.z = position[2];
    x1_actor->rotation.x = 0.0f;
    x1_actor->rotation.y = pCont->displayYaw;
    x1_actor->rotation.z = 0.0f;
    if (x1_RgShownTrack && !(x1_RgShownReached >= 1.0f && x1_RgShownTick)) {
        /* The logic's pose of the whole logic frame. The pictures pose the actor again and take
         * the time that goes by. */
        const ZstepPiece piece = x1_Step;
        const float since = x1_StepSince;

        x1_Step.dt = 1.0f;
        x1_StepSince = 0.0f;
        x1_ACT_updateMotion(x1_actor);
        x1_Step = piece;
        x1_StepSince = since;
    } else {
        x1_ACT_updateMotion(x1_actor);
    }
    yawDelta = pCont->displayPosition - pCont->displayYaw;
    while (yawDelta > SELECT_ROBOT_PI) {
        yawDelta -= SELECT_ROBOT_TWO_PI;
    }
    while (yawDelta < -SELECT_ROBOT_PI) {
        yawDelta += SELECT_ROBOT_TWO_PI;
    }
    yaw = pCont->displayYaw + yawDelta * SELECT_ROBOT_YAW_FOLLOW;
    pCont->displayYaw = yaw;
    wrappedYaw = yaw;
    while (wrappedYaw > SELECT_ROBOT_PI) {
        wrappedYaw -= SELECT_ROBOT_TWO_PI;
    }
    while (wrappedYaw < -SELECT_ROBOT_PI) {
        wrappedYaw += SELECT_ROBOT_TWO_PI;
    }
    pCont->displayYaw = wrappedYaw;
}

/*
 * Creates the preview actor for a record from its buffers. A weapon child is
 * attached to its parent robot's actor and takes the weapon's motion.
 */
static void _ActivateAct(RgSelectRobot *pCont) {
    Actor *x1_actor;
    RgSelectRobot *parent;
    void *modelResource;
    void *matrixResource;
    void *moveResource;
    void *extraResource;
    void *exMotion;
    unsigned int i;
    unsigned int code;
    int value;
    void *weapon;

    if (pCont == 0) {
        x1_assert_prog(x1_selectRobotAssertActNotNil, x1_selectRobotSourcePath, 324);
    }
    if (pCont->state != RG_SELECT_ROBOT_STATE_ACTIVE) {
        x1_assert_prog(x1_selectRobotAssertActStatOk, x1_selectRobotSourcePath, 325);
    }
    if (pCont->nameCount < 3) {
        x1_assert_prog(x1_selectRobotAssertActDataNumAtLeastThree, x1_selectRobotSourcePath, 326);
    }
    if (pCont->x1_actor != 0) {
        x1_assert_prog(x1_selectRobotAssertActActorNil, x1_selectRobotSourcePath, 327);
    }
    parent = pCont->parent;
    if (parent != 0) {
        if (parent->state != RG_SELECT_ROBOT_STATE_ACTIVE) {
            return;
        }
        if (parent->x1_actor == 0) {
            return;
        }
    }
    matrixResource = pCont->buffers[0];
    modelResource = pCont->buffers[1];
    moveResource = pCont->buffers[2];
    extraResource = 0;
    if (pCont->nameCount == RG_SELECT_ROBOT_FILE_MAX) {
        extraResource = pCont->buffers[3];
    }
    x1__DumpHead(modelResource);
    x1__DumpHead(matrixResource);
    x1__DumpHead(moveResource);
    x1_actor = x1_ACT_create(-1, 1);
    pCont->x1_actor = x1_actor;
    if (x1_actor == 0) {
        x1_assert_prog(x1_selectRobotAssertNewNotNil, x1_selectRobotSourcePath, 346);
    }
    for (i = 0; i < ACTOR_RESOURCE_COUNT; i++) {
        ACTOR_RESOURCES(x1_actor)[i] = 0;
    }
    x1_xrg_models_files_read(pCont->names[0], RG_SELECT_ROBOT_NAME_SIZE, pCont->buffers, pCont->nameCount);
    x1_actor->modelResource = modelResource;
    x1_actor->matrixResource = matrixResource;
    x1_actor->move = moveResource;
    x1_ACT_allocMatrix(x1_actor, -1);
    x1_ACT_setModelWrapper(x1_actor, 0);
    x1__select_light(&x1_actor->light);
    x1_actor->flags |= 0x8000 | ACTOR_FLAG_TRANSLUCENT;
    x1_actor->drawEnv.flags |= 3;
    x1_actor->drawEnv.alpha = SELECT_ROBOT_ALPHA;
    x1_actor->drawEnv.transparency = 0.0f;
    x1_ACT_initMotion(x1_actor);
    if ((exMotion = extraResource) != 0) {
        x1_ACT_initExMotion(x1_actor, 0, exMotion);
        x1_ACT_setMotion2(x1_actor, 0, SELECT_ROBOT_EX_MOTION_BLEND);
    }
    x1_actor->shadow_kind = SELECT_ROBOT_SHADOW_KIND;
    x1_actor->shadowSize = SELECT_ROBOT_SHADOW_SIZE;
    /* A weapon child mounts on its parent robot's actor and takes the weapon motion. */
    if (pCont->parent != 0) {
        RgSelectRobot *up = pCont->parent;
        RgWeaponEssence *table = pCont->weapon;
        int slot = pCont->weaponSlot;
        int mount = x1_RgEquipMountPos(&table->equip, slot, up->actorID, table->databaseName);
        int jnt = x1_RgEquipPosToJntID(mount);
        int acc = x1_XrgActorJntIDtoAccID(jnt);
        x1_ACT_setArms(x1_actor, up->x1_actor, acc, 0);
        code = up->actorID;
        if (code < RG_SELECT_CHAR_NUM) {
            value = table->shotEndMotionTable[code][slot];
            if (value != -1) {
                if (value >= SELECT_ROBOT_WEAPON_MOTION_BASE) {
                    if ((weapon = x1_RgBattleCommonDataGetWeaponMot(x1_InstanceOfRgBattleCommonData())) != 0) {
                        x1_ACT_initExMotion(x1_actor, 0, weapon);
                        x1_ACT_setMotion2(x1_actor, value - SELECT_ROBOT_WEAPON_MOTION_BASE, SELECT_ROBOT_EX_MOTION_BLEND);
                    }
                }
            }
        }
    }
    if (pCont->parent != 0) {
        _ActorPosUpdate(pCont->parent);
    }
    _ActorPosUpdate(pCont);
}

/*
 * Applies a selection to a preview record. When the file names already match,
 * only its weapon children are refreshed; otherwise the names are replaced and
 * the state is updated.
 */
static void _ReqAct(RgSelectRobot *pCont, XrgActorEssence *essence, RgWeaponEssence **weapons, int *extra) {
    unsigned int robotKind;
    char nameBuf[RG_SELECT_ROBOT_FILE_MAX][RG_SELECT_ROBOT_NAME_SIZE];
    int count;
    unsigned int i;
    unsigned int code;
    int failed;

    code = -1;
    failed = 0;
    if (pCont == 0) {
        x1_assert_prog(x1_selectRobotAssertActNotNil, x1_selectRobotSourcePath, 447);
    }
    if (extra != 0) {
        for (i = 0; i < RG_SELECT_ROBOT_WEAPON_NUM; i++) {
            pCont->weaponActive[i] = extra[i];
        }
    }
    if (essence == 0 || essence->actorID == SELECT_ROBOT_NO_ACTOR) {
        count = 0;
        failed = 1;
        for (i = 0; i < RG_SELECT_ROBOT_FILE_MAX; i++) {
            pCont->names[i][0] = 0;
        }
    } else {
        code = essence->actorID;
        count = x1_XrgActorEssenceGetFileName(essence, nameBuf[0]);
        for (i = 0; i < count; i++) {
            if (strcmp(pCont->names[i], nameBuf[i]) != 0) {
                failed = 1;
                break;
            }
        }
    }

    if (failed == 0) {
        if (pCont->hasWeapons == 0) {
            return;
        }
        if (weapons == 0) {
            x1_assert_prog(x1_selectRobotAssertWepEssNotNil, x1_selectRobotSourcePath, 479);
        }
        for (i = 0; i < RG_SELECT_ROBOT_WEAPON_NUM; i++) {
            _ReqAct(pCont->weapons[i], &weapons[i]->actorSpec[i], 0, 0);
            pCont->weapons[i]->weapon = weapons[i];
        }
        return;
    }

    /* A new selection: retire the current actor if there is one, then take the new names. */
    robotKind = pCont->state;
    pCont->actorID = code;
    switch (robotKind) {
    case RG_SELECT_ROBOT_STATE_ACTIVE:
        if (pCont->x1_actor != 0) {
            Actor *x1_actor = pCont->x1_actor;
            RgSelectRobot *parent;
            unsigned int bits;
            int clearMask;

            pCont->disposeCounter = SELECT_ROBOT_DISPOSE_DELAY;
            clearMask = ~ACTOR_FLAGS_INITIAL;
            parent = pCont->parent;
            bits = x1_actor->flags;
            pCont->state = RG_SELECT_ROBOT_STATE_DISPOSING;
            x1_actor->flags = (bits | ACTOR_FLAG_HIDDEN) & clearMask;
            if (parent != 0) {
                x1_ACT_resetParent(x1_actor, parent->x1_actor);
            }
        } else {
            pCont->state = RG_SELECT_ROBOT_STATE_IDLE;
        }
        /* fall through */
    case RG_SELECT_ROBOT_STATE_IDLE:
    case RG_SELECT_ROBOT_STATE_LOADING:
    case RG_SELECT_ROBOT_STATE_DISPOSING:
        pCont->nameCount = count;
        for (i = 0; i < count; i++) {
            strcpy(pCont->names[i], nameBuf[i]);
        }
        if (pCont->state == RG_SELECT_ROBOT_STATE_LOADING) {
            pCont->state = RG_SELECT_ROBOT_STATE_IDLE;
        }
        _KillLoadIfMe(pCont);
        break;
    default: x1_RgError(x1_selectRobotUnknownActStatError, x1_selectRobotSourcePath, 521); break;
    }

    if (pCont->hasWeapons != 0) {
        for (i = 0; i < RG_SELECT_ROBOT_WEAPON_NUM; i++) {
            RgSelectRobot *child = pCont->weapons[i];
            _ReqAct(child, 0, 0, 0);
            robotKind = child->state;
            if ((unsigned int)(robotKind - RG_SELECT_ROBOT_STATE_LOADING) < 2) {
                x1_RgError(x1_selectRobotUnknownRobotKindFormat, x1_selectRobotSourcePath, 531, robotKind);
            }
        }
    }
}

/* Hides the preview actors and frees the weapon children and the loaded data. */
static void _DestructAct(RgSelectRobot *pCont) {
    unsigned int i;

    if (pCont == 0) {
        x1_assert_prog(x1_selectRobotAssertActNotNil, x1_selectRobotSourcePath, 540);
    }

    if (pCont->x1_actor != 0) {
        pCont->x1_actor->flags = (pCont->x1_actor->flags | ACTOR_FLAG_HIDDEN) & ~ACTOR_FLAGS_INITIAL;
    }

    if (pCont->hasWeapons != 0) {
        for (i = 0; i < RG_SELECT_ROBOT_WEAPON_NUM; i++) {
            if (pCont->weapons[i] == 0) {
                continue;
            }
            if (pCont->weapons[i]->x1_actor != 0) {
                pCont->weapons[i]->x1_actor->flags =
                    (pCont->weapons[i]->x1_actor->flags | ACTOR_FLAG_HIDDEN) & ~ACTOR_FLAGS_INITIAL;
            }
            x1_RgHeapFree(x1_InstanceOfRgHeap(), pCont->weapons[i], x1_selectRobotSourcePath, 553);
        }
    }

    if (pCont->displayModel != 0) {
        x1_DisposeRgDispModel(pCont->displayModel);
    }
    if (pCont->fileData != 0) {
        x1_DisposeRgFileSysData_sub(pCont->fileData, x1_selectRobotSourcePath, 561);
    }
}

/*
 * Advances a preview record: an idle record with names starts its load, a
 * loading record waits for it, and an active record creates its actor and fades
 * it in. A disposing actor is removed after its delay. Weapon children follow.
 */
static void _JobAct(RgSelectRobot *pCont, float deltaTime) {
    const char *names[RG_SELECT_ROBOT_FILE_MAX];
    void *buffers[RG_SELECT_ROBOT_FILE_MAX];
    unsigned int i;
    unsigned int child;
    float timer;
    unsigned int id;

    if (pCont == 0) {
        x1_assert_prog(x1_selectRobotAssertActNotNil, x1_selectRobotSourcePath, 568);
    }
    id = pCont->state;
    switch (id) {
    case RG_SELECT_ROBOT_STATE_IDLE:
        if (pCont->nameCount != 0) {
            for (i = 0; i < pCont->nameCount; i++) {
                if (pCont->buffers[i] == 0) {
                    x1_assert_prog(x1_selectRobotAssertActBufferNotNil, x1_selectRobotSourcePath, 576);
                }
                names[i] = pCont->names[i];
                buffers[i] = pCont->buffers[i];
            }
            if (pCont->parent == 0 || pCont->parent->state == RG_SELECT_ROBOT_STATE_ACTIVE) {
                if (_ReqLoad(names, buffers, pCont->nameCount, pCont) != 0) {
                    pCont->state = RG_SELECT_ROBOT_STATE_LOADING;
                }
            }
        }
        break;
    case RG_SELECT_ROBOT_STATE_LOADING:
        if (_IsEndOfLoad()) {
            pCont->state = RG_SELECT_ROBOT_STATE_ACTIVE;
        }
        break;
    case RG_SELECT_ROBOT_STATE_ACTIVE: {
        Actor *x1_actor = pCont->x1_actor;
        if (x1_actor == 0) {
            if (pCont->nameCount != 0) {
                _ActivateAct(pCont);
            }
        } else {
            if (x1_RgShownTrack) {
                /* The logic gets its transparency back from the pictures between logic frames. */
                if (pCont->fadePlaced) {
                    x1_actor->drawEnv.transparency = pCont->fadeTo;
                    pCont->fadePlaced = 0;
                }
                pCont->fadeFrom = x1_actor->drawEnv.transparency;
            }
            timer = x1_actor->drawEnv.transparency + SELECT_ROBOT_FADE_STEP;
            if (1.0f < timer) {
                x1_actor->drawEnv.flags &= ~1u;
                timer = 1.0f;
            }
            x1_actor->drawEnv.transparency = timer;
            if (x1_RgShownTrack) {
                pCont->fadeActor = x1_actor;
                pCont->fadeTo = timer;
                pCont->fadeSerial = x1_RgShownSerial;
            }
            _ActorPosUpdate(pCont);
        }
        break;
    }
    case RG_SELECT_ROBOT_STATE_DISPOSING: {
        Actor *x1_actor = pCont->x1_actor;
        if (x1_actor != 0) {
            pCont->fadePlaced = 0;
            if (pCont->disposeCounter-- <= 0) {
                x1_ACT_dispose(x1_actor);
                pCont->x1_actor = 0;
                pCont->state = RG_SELECT_ROBOT_STATE_IDLE;
            }
        }
        break;
    }
    default: break;
    }
    if (pCont->hasWeapons != 0) {
        for (child = 0; child < RG_SELECT_ROBOT_WEAPON_NUM; child++) {
            _JobAct(pCont->weapons[child], deltaTime);
        }
    }
}

/*
 * Draws the floor model, then shows the active weapon children one at a time,
 * switching every blink period.
 */
static void _DrawAct(RgSelectRobot *pCont) {
    unsigned int count;
    unsigned int i;
    unsigned int index;
    RgVector position;
    RgMatrix matrix;
    int ids[RG_SELECT_ROBOT_WEAPON_NUM];

    if (pCont == 0) {
        x1_assert_prog(x1_selectRobotAssertActNotNil, x1_selectRobotSourcePath, 653);
    }
    if (pCont->displayModel != 0) {
        _ActorPos(pCont, position, _ShownScreenPos(pCont));
        x1_XrgUnitMatrix(matrix);
        x1_XrgRotMatrixY(matrix, matrix, _ShownYaw(pCont));
        matrix[12] = position[0];
        matrix[13] = position[1];
        matrix[14] = position[2];
        x1_RgDispModelSetLocal(pCont->displayModel, matrix);
        x1_RgDispModelDisplay(pCont->displayModel);
    }
    if (pCont->hasWeapons != 0) {
        count = 0;
        for (i = 0; i < RG_SELECT_ROBOT_WEAPON_NUM; i++) {
            if (pCont->weaponActive[i] != 0) {
                ids[count] = i;
                count++;
            } else {
                Actor *x1_actor;
                RgSelectRobot *weapon;

                weapon = pCont->weapons[i];
                x1_actor = weapon->x1_actor;
                if (weapon->state == RG_SELECT_ROBOT_STATE_ACTIVE) {
                    if (x1_actor != 0) {
                        x1_actor->flags &= ~ACTOR_FLAG_HIDDEN;
                    }
                }
            }
        }
        /* The blink counts the logic frames. */
        if (x1_RgShownTick) {
            pCont->drawCount++;
        }
        if (count != 0) {
            index = (pCont->drawCount / SELECT_ROBOT_WEAPON_BLINK_FRAMES) % (count + 1);
            for (i = 0; i < count; i++) {
                Actor *x1_actor;
                RgSelectRobot *weapon = pCont->weapons[ids[i]];

                x1_actor = weapon->x1_actor;
                if (weapon->state == RG_SELECT_ROBOT_STATE_ACTIVE) {
                    if (x1_actor != 0) {
                        if (index == i) {
                            x1_actor->flags &= ~ACTOR_FLAG_HIDDEN;
                        } else {
                            x1_actor->flags |= ACTOR_FLAG_HIDDEN;
                        }
                    }
                }
            }
        }
    }
}

void x1__InitSelRob(RgSelectRobot *pCont) {
    void *heapBuffer;

    if (pCont == 0) {
        x1_assert_prog(x1_selectRobotAssertContNotNil, x1_selectRobotSourcePath, 720);
    }
    _InitLoad();
    heapBuffer = x1_RgHeapAlloc(x1_InstanceOfRgHeapData(), SELECT_ROBOT_ARENA_SIZE, x1_selectRobotSourcePath, 726);
    pCont->heapBuffer = heapBuffer;
    _InitAct(pCont, heapBuffer, SELECT_ROBOT_REGION_SIZE, 1);
}

void x1__DestructSelRob(RgSelectRobot *pCont) {
    if (pCont == 0) {
        x1_assert_prog(x1_selectRobotAssertContNotNil, x1_selectRobotSourcePath, 734);
    }
    _KillLoad();
    _DestructAct(pCont);
    x1_xrg_models_range_freed(pCont->heapBuffer, SELECT_ROBOT_ARENA_SIZE);
    x1_RgHeapFree(x1_InstanceOfRgHeapData(), pCont->heapBuffer, x1_selectRobotSourcePath, 737);
    x1_ACT_init();
}

/* pStudio is accepted and ignored. */
RgSelectRobot *x1_CreateRgSelectRobot(struct RgDrawStudio *pStudio) {
    RgSelectRobot *pCont;

    pCont = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), sizeof(RgSelectRobot), x1_selectRobotSourcePath, 745);
    x1__InitSelRob(pCont);
    return pCont;
}

void x1_DisposeRgSelectRobot(RgSelectRobot *pCont) {
    if (pCont == 0) {
        x1_assert_prog(x1_selectRobotAssertContNotNil, x1_selectRobotSourcePath, 753);
    }
    x1__DestructSelRob(pCont);
    x1_RgHeapFree(x1_InstanceOfRgHeap(), pCont, x1_selectRobotSourcePath, 755);
    x1_xglCdReadCancel();
}

void x1_RgSelectRobotScreenPos(RgSelectRobot *pCont, float screenPos) {
    if (pCont == 0) {
        x1_assert_prog(x1_selectRobotAssertContNotNil, x1_selectRobotSourcePath, 766);
    }
    if (x1_RgShownTrack && pCont->screenPosSerial != x1_RgShownSerial) {
        pCont->screenPosBefore = pCont->screenPos;
        pCont->screenPosSerial = x1_RgShownSerial;
    }
    pCont->screenPos = screenPos;
}

void x1_RgSelectRobotSetMode(RgSelectRobot *pCont, int mode) {
    if (pCont == 0) {
        x1_assert_prog(x1_selectRobotAssertContNotNil, x1_selectRobotSourcePath, 774);
    }
    switch (mode) {
    case -1: pCont->displayPosition = 0.0f; break;
    case 0: pCont->displayPosition = -0.98172f; break;
    case 1: pCont->displayPosition = 1.178125f; break;
    case 2: pCont->displayPosition = -2.748864f; break;
    default: break;
    }
}

void x1_RgSelectRobotSet(RgSelectRobot *pCont, struct RgSelectRobotChoice *selection) {
    XrgActorEssence essence;

    if (pCont == 0) {
        x1_assert_prog(x1_selectRobotAssertContNotNil, x1_selectRobotSourcePath, 801);
    }
    x1_InitXrgActorEssence(&essence, selection->actorID);
    _ReqAct(pCont, &essence, selection->weapons, selection->weaponActive);
}

void x1_RgSelectRobotPassTime(RgSelectRobot *pCont, float deltaTime) {
    if (pCont == 0) {
        x1_assert_prog(x1_selectRobotAssertContNotNil, x1_selectRobotSourcePath, 820);
    }
    _JobAct(pCont, deltaTime);
}

/* Places the preview actor for the picture: on its way from where the logic frame before put it,
 * and posed for the moment that the picture reaches. */
static void _ShownPlaceAct(RgSelectRobot *pCont) {
    Actor *x1_actor = pCont->x1_actor;

    if ((x1_RgShownReached >= 1.0f && x1_RgShownTick) || x1_actor == 0 || pCont->parent != 0 || !pCont->actorKnown ||
        pCont->shownSerial != x1_RgShownSerial) {
        return;
    }
    x1_actor->position.x = x1_RgShownBetween(pCont->actorFrom[0], pCont->actorTo[0]);
    x1_actor->position.y = x1_RgShownBetween(pCont->actorFrom[1], pCont->actorTo[1]);
    x1_actor->position.z = x1_RgShownBetween(pCont->actorFrom[2], pCont->actorTo[2]);
    x1_actor->rotation.y = x1_RgShownBetweenAngle(pCont->actorFrom[3], pCont->actorTo[3]);
    /* The pose of the part of the logic frame that the picture shows, on the frame that starts
     * the logic frame too. */
    {
        const float since = x1_StepSince;
        const int tick = x1_Step.tick;

        x1_StepSince = x1_StepFrameDt;
        x1_Step.tick = 0;
        x1_ACT_stepMotionActor(x1_actor, x1_RgShownReached);
        x1_StepSince = since;
        x1_Step.tick = tick;
    }
}

/* Shows the fade-in of the actor of a robot or weapon for the part of the logic frame that the
 * picture reaches. The logic gets its transparency back before its next step. */
static void _ShownPlaceFade(RgSelectRobot *pCont) {
    Actor *x1_actor = pCont->x1_actor;

    if ((x1_RgShownReached >= 1.0f && x1_RgShownTick) || x1_actor == 0 || pCont->fadeActor != x1_actor ||
        pCont->fadeSerial != x1_RgShownSerial || pCont->state != RG_SELECT_ROBOT_STATE_ACTIVE) {
        return;
    }
    x1_actor->drawEnv.transparency = x1_RgShownBetween(pCont->fadeFrom, pCont->fadeTo);
    pCont->fadePlaced = 1;
}

void x1_RgSelectRobotDisp(RgSelectRobot *pCont) {
    unsigned int i;
    int weapon;

    if (pCont == 0) {
        x1_assert_prog(x1_selectRobotAssertContNotNil, x1_selectRobotSourcePath, 0x33D);
    }
    x1_xglFontDebugPrintf(0, 8, x1_selectRobotDebugStateFormat, pCont->state);
    /* y and the weapon pointer are left to gcc's induction variables. */
    for (i = 0; i < RG_SELECT_ROBOT_WEAPON_NUM; i++) {
        weapon = pCont->weapons[i]->state;
        x1_xglFontDebugPrintf(0, 16 + i * 8, x1_selectRobotDebugWeaponFormat, i, weapon);
    }
    _ShownPlaceAct(pCont);
    if (x1_RgShownTrack) {
        _ShownPlaceFade(pCont);
        if (pCont->hasWeapons != 0) {
            for (i = 0; i < RG_SELECT_ROBOT_WEAPON_NUM; i++) {
                _ShownPlaceFade(pCont->weapons[i]);
            }
        }
    }
    x1_ACT_draw();
    _DrawAct(pCont);
    /* The loading advances once per logic frame. */
    if (x1_RgShownTick) {
        _JobLoad();
    }
}

static void x1__DumpHead(void) {}

const char x1_selectRobotAssertFileNumWithinDataMax[24] = "uFileNum <= DAT_MAX";

const char x1_selectRobotFloorModelFileName[16] = "sel_yuka.rbg";

const char x1_selectRobotDataDirectory[16] = "data\\nisimori\\";

const char x1_selectRobotFloorModelName[8] = "SA_yuka";

const char x1_selectRobotAssertActStatOk[24] = "pAct->m_eStat == OK";

const char x1_selectRobotAssertActDataNumAtLeastThree[24] = "pAct->m_uDataNum >= 3";

const char x1_selectRobotAssertActActorNil[24] = "pAct->m_pActor == NIL";

const char x1_selectRobotAssertNewNotNil[16] = "pNew != NIL";

const char x1_selectRobotAssertWepEssNotNil[16] = "apWepEss != NIL";

const char x1_selectRobotUnknownActStatError[24] = "unknow Act stat %d";

const char x1_selectRobotUnknownRobotKindFormat[16] = "hoge \? %d";

const char x1_selectRobotAssertActBufferNotNil[24] = "pAct->m_apBuf[i] != NIL";

const char x1_selectRobotDebugStateFormat[8] = "ROB %d";

const char x1_selectRobotDebugWeaponFormat[16] = "WEP(%d) %d";
