#include "common.h"
#include "main/m_se_obj.h"
#include "main/xgl_camera.h"
#include "main/m_math.h"
#include "quadword.h"
#include "main/xgl_studio.h"
#include "main/sv_get_image_item.h"

/* Builds in destination the rotation that turns the unit vector from onto
 * the unit vector to: the half-angle quaternion (cross(from, to) / s, s / 2)
 * with s = sqrt(2 * (1 + dot(from, to))), expanded to a 4x4 matrix. When s is
 * below 0.01 (opposite vectors) it uses the half turn about y instead and
 * returns 0; otherwise returns 1. A hand-written VU0 macro-mode block; the
 * 0.01 threshold is the assembler's li.s literal. The original keeps an
 * untouched 16-byte frame: without the unused scratch quadword gcc drops the
 * addiu $sp pair (fd.sh: 57 insns for 59). */
int x2_MMathMatrixBetweenVectors(Matrix4 *destination, const Vector4 *from, const Vector4 *to) {
    int rotated;
    Vector4 scratch;

    __asm__ __volatile__(".set noreorder\n"
                         "lqc2 vf2, 0(%2)\n"
                         "lqc2 vf3, 0(%3)\n"
                         "vaddw.xyz vf7, vf0, vf0w\n"
                         "vsub.xyzw vf1, vf0, vf0\n"
                         "li.s $f9, 0.01\n"
                         "vmula.xyz ACC, vf2, vf3\n"
                         "vmaddaw.xy ACC, vf7, vf0w\n"
                         "vmadd.xyz vf4, vf2, vf3\n"
                         "viaddi vi1, vi0, 8\n"
                         "vaddw.y vf1, vf0, vf0w\n"
                         "addi %0, $0, 1\n"
                         "vmulax.z ACC, vf7, vf4x\n"
                         "vmadday.z ACC, vf7, vf4y\n"
                         "vmadd.z vf4, vf7, vf4\n"
                         "vopmula.xyz ACC, vf2, vf3\n"
                         "vmfir.w vf6, vi1\n"
                         "vsqrt Q, vf4z\n"
                         "vopmsub.xyz vf5, vf3, vf2\n"
                         "vitof4.w vf6, vf6\n"
                         "vwaitq\n"
                         "vaddq.x vf4, vf0, Q\n"
                         "vrsqrt Q, vf0w, vf4z\n"
                         "qmfc2.ni $8, vf4\n"
                         "mtc1 $8, $f8\n"
                         "abs.s $f8, $f8\n"
                         "c.lt.s $f8, $f9\n"
                         "vwaitq\n"
                         "vaddq.y vf4, vf0, Q\n"
                         "bc1tl 1f\n"
                         "neg %0, $0\n"
                         "vmulx.w vf1, vf6, vf4x\n"
                         "vmuly.xyz vf1, vf5, vf4y\n"
                         "1:\n"
                         "vadd.xyzw vf2, vf1, vf1\n"
                         "vaddw.xyzw vf9, vf0, vf0w\n"
                         "vsub.xyzw vf8, vf0, vf0\n"
                         "vmulz.xyzw vf5, vf2, vf1z\n"
                         "vmuly.xyzw vf4, vf2, vf1y\n"
                         "vmulx.xyzw vf3, vf2, vf1x\n"
                         "vsub.xyzw vf7, vf0, vf0\n"
                         "vsub.xyzw vf6, vf0, vf0\n"
                         "vaddz.y vf10, vf4, vf5z\n"
                         "vaddx.z vf11, vf5, vf3x\n"
                         "vaddy.x vf12, vf3, vf4y\n"
                         "vaddw.x vf8, vf5, vf4w\n"
                         "vsubw.x vf7, vf4, vf5w\n"
                         "vsuby.x vf6, vf9, vf10y\n"
                         "vsubw.y vf8, vf5, vf3w\n"
                         "vsubz.y vf7, vf9, vf11z\n"
                         "vaddw.y vf6, vf3, vf5w\n"
                         "vsubx.z vf8, vf9, vf12x\n"
                         "vaddw.z vf7, vf4, vf3w\n"
                         "vsubw.z vf6, vf3, vf4w\n"
                         "sqc2 vf0, 0x30(%1)\n"
                         "sqc2 vf8, 0x20(%1)\n"
                         "sqc2 vf7, 0x10(%1)\n"
                         "sqc2 vf6, 0(%1)\n"
                         ".set reorder\n"
                         : "=r"(rotated)
                         : "r"(destination), "r"(from), "r"(to)
                         : "$8", "$f8", "$f9", "memory");
    return rotated;
}

extern unsigned short x2_MSeObjReady; /* unsigned: MSeObjProc tests it with lhu, andi 1, andi 0xffff (as short, fd.sh
                                     MSeObjProc 14/172 in place) */

#define MSE_OBJ_SLOTS 127
#define MSE_OBJ_BUSY 0x1
#define MSE_OBJ_FREE_REQUESTED 0x100

/* The pool lives at a fixed address: MSE_OBJ_SLOTS slots of 0x800 bytes. */
#define MSE_OBJ_POOL_ADDRESS 0x01FB0000

extern int x2_MSeObjCount;
extern MSeObj *x2_MSeObjPool;
extern MSeHook x2_MSeMode1Hook;
extern MSeHook x2_MSeMode2Hook;

/* Initialises the MSe object pool: MSE_OBJ_SLOTS slots of 0x800 bytes at MSE_OBJ_POOL_ADDRESS. */
void x2_MSeObjInit(void) {
    x2_MSeObjPool = (MSeObj *)MSE_OBJ_POOL_ADDRESS;
    x2_MSeObjReady = 0;
    x2_MSeObjCount = 0;
    x2_MSeMode1Hook = 0;
    x2_MSeMode2Hook = 0;
    memset((void *)MSE_OBJ_POOL_ADDRESS, 0, MSE_OBJ_SLOTS * sizeof(MSeObj));
    x2_MSeObjReady = 1;
}

/* Shutdown: clears the ready flag, the live count and the pool pointer. */
void x2_MSeObjShutdown(void) {
    x2_MSeObjReady = 0;
    x2_MSeObjCount = 0;
    x2_MSeObjPool = 0;
}

extern char x2_MSeObjProcInvalidTypeFormat[];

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
        camera = x2_xglStudioGetCamera2(0);
        x2_MEfCamParams.camera = camera;
        QuadwordCopyMatrixT0(x2_MEfCamParams.viewMatrix, camera->volume[0].viewMatrix);
        QuadwordCopyT0(&x2_MEfCamParams.rotation, &camera->travel.rotation);
        x2_MMathRotateMatrixYXZ(&x2_MEfCamParams.rotationMatrix, 0, &x2_MEfCamParams.rotation);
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

/* Takes the first free slot of the pool: its flags become MSE_OBJ_BUSY, the mapper and the four callbacks 0.
 * Returns 0 when the pool already holds MSE_OBJ_SLOTS objects or no slot is free. */
MSeObj *x2_MSeObjAlloc(void) {
    MSeObj *object = x2_MSeObjPool;
    int slot = MSE_OBJ_SLOTS;

    if (x2_MSeObjCount < MSE_OBJ_SLOTS) {
        while (slot-- != 0) {
            if (!(object->flags & MSE_OBJ_BUSY)) {
                /* Volatile keeps the two header stores in source order (fd.sh: plain stores
                 * issue the flags sh before the mapper sw, 26/28 in place; this view 28/28). */
                volatile MSeObj *header = object;

                header->imageMapper = 0;
                header->flags = MSE_OBJ_BUSY;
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
int x2_battleSlotTable[0x420] = {0};
int x2_slotRecordTable[0x100] = {0};

short x2_dataBoxQuantityTable1[0x100] = {0};
short x2_dataBoxQuantityTable2[0x100] = {0};
short x2_dataBoxQuantityTable3[0x100] = {0};
short x2_dataBoxQuantityTable4[0x100] = {0};
int x2_brokenEnemyBuf[0xC00] = {0};
unsigned char x2_unusedWorkBuffer[0x11140] = {0};
