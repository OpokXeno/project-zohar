#include "common.h"
#include "main/xgl_mc_request.h"
#include "main/m_se_obj.h"
#include "main/xgl_camera.h"
#include "main/m_math.h"
#include "quadword.h"
#include "main/xgl_studio.h"
#include "main/sv_get_image_item.h"
#include "engine/zgs_vec.h"
#include "main/xgl_thread.h"
#include "zohar/zstep.h"

/* Builds in destination the rotation that turns the unit vector from onto
 * the unit vector to: the half-angle quaternion (cross(from, to) / s, s / 2)
 * with s = sqrt(2 * (1 + dot(from, to))), expanded to a 4x4 matrix as
 * MMathQuatToMatrix does it. When |s| is below 0.01 (opposite vectors) it
 * uses the half turn about y, the quaternion (0, 1, 0, 0), instead and
 * returns 0; otherwise returns 1. The square of s is summed as
 * ((fx tx + 1) + fx tx) + ((fy ty + 1) + fy ty) + (fz tz + fz tz). */
int x2_MMathMatrixBetweenVectors(Matrix4 *destination, const Vector4 *from, const Vector4 *to) {
    int rotated;
    float productX = from->x * to->x;
    float productY = from->y * to->y;
    float productZ = from->z * to->z;
    float sumX = (productX + 1.0f) + productX;
    float sumY = (productY + 1.0f) + productY;
    float sumZ = productZ + productZ;
    float squared;
    float length;
    float reciprocal;
    Vector4 cross;
    Vector4 quaternion = zgs_vec_make(0.0f, 1.0f, 0.0f, 0.0f);

    squared = 1.0f * sumX;
    squared = squared + 1.0f * sumY;
    squared = squared + 1.0f * sumZ;
    rotated = 1;
    cross.x = from->y * to->z - to->y * from->z;
    cross.y = from->z * to->x - to->z * from->x;
    cross.z = from->x * to->y - to->x * from->y;
    length = 0.0f + zgs_vec_root(squared);
    reciprocal = 0.0f + zgs_vec_quotient_root(1.0f, squared);
    if (__builtin_fabsf(length) < 0.01f) {
        rotated = 0;
    } else {
        quaternion.w = 0.5f * length;
        quaternion.x = cross.x * reciprocal;
        quaternion.y = cross.y * reciprocal;
        quaternion.z = cross.z * reciprocal;
    }
    x2_MMathQuatToMatrix((Vector4 *)destination, &quaternion);
    return rotated;
}

extern unsigned short x2_MSeObjReady; /* MSeObjProc tests its bit 0 */

#define MSE_OBJ_SLOTS 127
#define MSE_OBJ_BUSY 0x1
#define MSE_OBJ_FREE_REQUESTED 0x100

/* The pool: MSE_OBJ_SLOTS slots. The original placed it at a fixed address of its memory. */
/* The slots are 0x800 bytes: the effects lay 16-byte aligned blocks (vectors, matrices) in them, so the pool is aligned
 * to 16 as well. */
static _Alignas(16) MSeObj MSeObjPoolStorage[MSE_OBJ_SLOTS];

extern int x2_MSeObjCount;
extern MSeObj *x2_MSeObjPool;
extern MSeHook x2_MSeMode1Hook;
extern MSeHook x2_MSeMode2Hook;

/* Initialises the MSe object pool: MSE_OBJ_SLOTS slots of MSeObjPoolStorage, cleared. */
void x2_MSeObjInit(void) {
    x2_MSeObjPool = MSeObjPoolStorage;
    x2_MSeObjReady = 0;
    x2_MSeObjCount = 0;
    x2_MSeMode1Hook = 0;
    x2_MSeMode2Hook = 0;
    memset(MSeObjPoolStorage, 0, sizeof(MSeObjPoolStorage));
    x2_MSeObjReady = 1;
}

/* Shutdown: clears the ready flag, the live count and the pool pointer. */
void x2_MSeObjShutdown(void) {
    x2_MSeObjReady = 0;
    x2_MSeObjCount = 0;
    x2_MSeObjPool = 0;
}

extern char x2_MSeObjProcInvalidTypeFormat[];

/* The camera snapshot of mode 0 (MEfCamParams). */
static void mseObjTakeCamera(XglCamera *camera) {
    x2_MEfCamParams.camera = camera;
    QuadwordCopyMatrixT0(x2_MEfCamParams.viewMatrix, camera->volume[0].viewMatrix);
    QuadwordCopyT0(&x2_MEfCamParams.rotation, &camera->travel.rotation);
    x2_MMathRotateMatrixYXZ(&x2_MEfCamParams.rotationMatrix, 0, &x2_MEfCamParams.rotation);
}

/* Runs one pass over the busy slots of the pool: mode 0 takes the camera snapshot first, mode 2 forces each
 * object's image mapper, mode 3 releases the slots MSeObjRequestFree marked; modes 1 and 2 end with their hook. */
void x2_MSeObjProc(unsigned int mode) {
    MSeObj *object = x2_MSeObjPool;
    int count = x2_MSeObjCount;
    int slot = MSE_OBJ_SLOTS;
    unsigned int mapper = 0;
    XglCamera *camera;

    if (!(x2_MSeObjReady & 1)) {
        return;
    }
    switch (mode) {
    case 0:
        /* PORT: the step takes the logic frame's camera, also in a picture that shows another
         * (x2_xglStudioStepShow). */
        camera = x2_xglStudioStepLogicCamera(x2_xglStudioGetCamera2(0));
        mseObjTakeCamera(camera);
        while (slot-- != 0) {
            if (object->flags & MSE_OBJ_BUSY) {
                if (object->modeProc[0] != 0) {
                    object->modeProc[0](object);
                }
                if (--count == 0) {
                    break;
                }
            }
            object++;
        }
        /* PORT: the snapshot names the studio's camera, as when no picture shows it elsewhere. */
        x2_MEfCamParams.camera = x2_xglStudioGetCamera2(0);
        break;
    case 1:
        while (slot-- != 0) {
            if (object->flags & MSE_OBJ_BUSY) {
                if (object->modeProc[1] != 0) {
                    object->modeProc[1](object);
                }
                if (--count == 0) {
                    break;
                }
            }
            object++;
        }
        if (x2_MSeMode1Hook != 0) {
            x2_MSeMode1Hook();
        }
        break;
    case 2:
        x2_svForceImageMapper(0);
        while (slot-- != 0) {
            if (object->flags & MSE_OBJ_BUSY) {
                if (object->modeProc[2] != 0) {
                    if (object->imageMapper != 0 && object->imageMapper != mapper) {
                        x2_svForceImageMapper(object->imageMapper);
                        mapper = object->imageMapper;
                    }
                    object->modeProc[2](object);
                }
                if (--count == 0) {
                    break;
                }
            }
            object++;
        }
        if (x2_MSeMode2Hook != 0) {
            x2_MSeMode2Hook();
        }
        break;
    case 3:
        while (slot-- != 0) {
            if (object->flags & MSE_OBJ_BUSY) {
                if (object->modeProc[3] != 0) {
                    object->modeProc[3](object);
                }
                if (object->flags & MSE_OBJ_FREE_REQUESTED) {
                    object->flags = 0;
                    x2_MSeObjCount--;
                }
                if (--count == 0) {
                    break;
                }
            }
            object++;
        }
        break;
    default: x2_MOutputDebugStringWarn(x2_MSeObjProcInvalidTypeFormat, mode); break;
    }
}

/*
 * PORT: the effect objects in the pictures of a loop that advances by pieces (the battle's). The
 * step (mode 0) and the advance (mode 3) are the logic's and run once per logic frame: the step in
 * the picture that holds the start of the logic frame, with the logic frame's camera, and the
 * advance after the draw of the last picture of the logic frame, the one before the frame that
 * holds the next start (x2_xglStepRoundTick). Every picture draws the objects (modes 1 and 2) in the
 * state that the step left, projected with the picture's camera, and the logic frame's snapshot of
 * the camera comes back after the draws. At the original rate every picture is a logic frame and
 * this is the original's order.
 */
static MEfCameraParams mseLogicCamParams;
static int mseCamShown;

void x2_MSeObjShowTake(void) {
    if (mseCamShown) {
        mseCamShown = 0;
        x2_MEfCamParams = mseLogicCamParams;
    }
}

void x2_MSeObjPicture3D(void) {
    XglCamera *camera;

    x2_MSeObjShowTake();
    if (!x2_StepDrawRun) {
        x2_MSeObjProc(0);
    }
    if (zstep_active() && (x2_MSeObjReady & 1)) {
        camera = x2_xglStudioGetCamera2(0);
        if (x2_StepDrawRun || x2_xglStudioStepLogicCamera(camera) != camera) {
            mseLogicCamParams = x2_MEfCamParams;
            mseCamShown = 1;
            mseObjTakeCamera(camera);
        }
    }
    x2_MSeObjProc(1);
}

void x2_MSeObjPicture2D(void) {
    x2_MSeObjProc(2);
    if (x2_xglStepRoundTick()) {
        x2_MSeObjShowTake();
        x2_MSeObjProc(3);
    }
}

/* Takes the first free slot of the pool: its flags become MSE_OBJ_BUSY, the mapper and the four callbacks 0.
 * Returns 0 when the pool already holds MSE_OBJ_SLOTS objects or no slot is free. */
MSeObj *x2_MSeObjAlloc(void) {
    MSeObj *object = x2_MSeObjPool;
    int slot = MSE_OBJ_SLOTS;

    if (x2_MSeObjCount < MSE_OBJ_SLOTS) {
        while (slot-- != 0) {
            if (!(object->flags & MSE_OBJ_BUSY)) {
                object->imageMapper = 0;
                object->flags = MSE_OBJ_BUSY;
                x2_MSeObjCount++;
                object->modeProc[0] = 0;
                object->modeProc[1] = 0;
                object->modeProc[2] = 0;
                object->modeProc[3] = 0;
                return object;
            }
            object++;
        }
    }
    return 0;
}

/* Marks the object (its flags word is the first field) for release: MSeObjProc mode 3 clears slots carrying
 * MSE_OBJ_FREE_REQUESTED. */
void x2_MSeObjRequestFree(void *object) {
    unsigned short *flags = object;

    *flags |= MSE_OBJ_FREE_REQUESTED;
}

/* Sets the callback that MSeObjProc calls with no arguments after its mode 1 pass (MSeMode1Hook). */
void x2_MSeSetMode1Hook(MSeHook hook) {
    x2_MSeMode1Hook = hook;
}

/* Sets the callback that MSeObjProc calls with no arguments after its mode 2 pass (MSeMode2Hook). */
void x2_MSeSetMode2Hook(MSeHook hook) {
    x2_MSeMode2Hook = hook;
}
/* Data of this unit's section .sdata: the MSe pool state and hooks, the trace format, the word of
 * saveReadImage and saveWriteImage (startStockCount) and the trace string. */
unsigned short x2_MSeObjReady = 0;
int x2_MSeObjCount = 0;
MSeObj *x2_MSeObjPool = 0;
MSeHook x2_MSeMode1Hook = 0;
MSeHook x2_MSeMode2Hook = 0;
int x2_startStockCount = 0;
const char x2_tracePrintFormat[8] = "%s";

/* Data of this unit's section .data: the save blocks and tables that saveReadImage and saveWriteImage copy
 * (zero until the first save or load), and the two large zero areas. */
/* The camera snapshot of MSeObjProc mode 0 (include/main/m_se_obj.h). */
MEfCameraParams x2_MEfCamParams = {0};
/* The battle blocks of the sixteen unit slots (ov01/unit_cmd.h StatBlock), copied whole into the save image. */
SaveBattleSlots x2_battleSlotTable = {{0}};
int x2_slotRecordTable[0x100] = {0};

short x2_dataBoxQuantityTable1[0x100] = {0};
short x2_dataBoxQuantityTable2[0x100] = {0};
short x2_dataBoxQuantityTable3[0x100] = {0};
short x2_dataBoxQuantityTable4[0x100] = {0};
int x2_brokenEnemyBuf[0xC00] = {0};
unsigned char x2_unusedWorkBuffer[0x11140] = {0};
