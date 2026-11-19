#include "common.h"
#include "shared.h"
#include "main/xgl_studio.h"
#include "main/m_ef_obj.h"
#include "m_ef_obj.h"
#include "main/xgl_thread.h"
#include "zohar/zstep.h"

/* The pool holds 96 objects. */
#define MEFOBJ_COUNT 0x60

#define MEFOBJ_ACTIVE 1
/* An object whose post step ended it on a logic frame that is still being drawn: it stays
 * drawn until the next logic frame begins. */
#define MEFOBJ_DYING 2
#define MEFOBJ_SYS_READY 1
#define MEFOBJ_SYS_ENABLED 2

extern void x1_MOutputDebugStringWarn(const char *format, ...);

static u32 mefObjSysFlags = 0;

static MEfObj mefObjBuff[MEFOBJ_COUNT];

/*
 * The objects run in the render step of every drawn frame. Their first callback of the first
 * pass (the update: movement, counters, random trails) and the second callback of the second
 * pass (the post step: the life count, the hit and the end) belong to the logic frame: they run
 * on a drawn frame that holds the start of one. The draws (the model of the first pass, the
 * packets of the second) run on every drawn frame and show the state as it stands, each part of
 * the logic frame that the picture reaches (x1_MEfShownReached). An object that ends in its post
 * step is therefore kept, drawn, until the logic frame after: the pictures of the logic frame
 * that ended it still show its last state.
 */

/* Ends an object for good: no callbacks and not active. */
static void mefObjEnd(MEfObj *obj) {
    obj->head.exec1st[0] = 0;
    obj->head.exec1st[1] = 0;
    obj->head.exec2nd[0] = 0;
    obj->head.exec2nd[1] = 0;
    obj->head.flags = 0;
}

/* Clears the object pool and marks the system ready. */
void x1_MEfObjInit(void) {
    memset(mefObjBuff, 0, sizeof(mefObjBuff));
    mefObjSysFlags = 1;
}

/* Enables object updates when `enabled` is nonzero, and disables them otherwise. */
void x1_MEfObjEnabled(short enabled) {
    if (enabled != 0) {
        mefObjSysFlags |= MEFOBJ_SYS_ENABLED;
        return;
    }
    mefObjSysFlags &= ~MEFOBJ_SYS_ENABLED;
}

/*
 * Updates the effect camera parameters from the current studio camera, then runs the
 * first update callbacks of every active object.  Does nothing unless ready and enabled.
 */
void x1_MEfObjExec1st(void) {
    if ((mefObjSysFlags & (MEFOBJ_SYS_READY | MEFOBJ_SYS_ENABLED)) == (MEFOBJ_SYS_READY | MEFOBJ_SYS_ENABLED)) {
        StudioCamera *camera;
        Vector4 *rotation;
        Matrix4 *viewMatrix;
        MEfObj *objects;
        int index;

        camera = x1_xglStudioGetCamera2(0);
        rotation = &camera->rotation.vector;
        viewMatrix = &camera->viewMatrix;
        x1_mefCamParams.screen = camera;
        x1_mefCamParams.matrix = viewMatrix;
        x1_mefCamParams.rotation = rotation;
        x1_MMathRotateMatrixYXZ(&x1_mefCamParams.basis, 0, rotation);

        objects = mefObjBuff;
        for (index = 0; index < MEFOBJ_COUNT; index++) {
            MEfObj *obj = &objects[index];
            if ((obj->head.flags & MEFOBJ_DYING) && x1_StepDrawTick) {
                mefObjEnd(obj);
            }
            if (obj->head.flags & MEFOBJ_ACTIVE) {
                if (obj->head.exec1st[0] != 0 && x1_StepDrawTick && !(obj->head.flags & MEFOBJ_DYING)) {
                    obj->head.exec1st[0](obj, obj->work);
                }
                if (obj->head.exec1st[1] != 0) {
                    obj->head.exec1st[1](obj, obj->work);
                }
            }
        }
    }
}

/* Runs the second update callbacks of every active object, when the system is ready and enabled. */
void x1_MEfObjExec2nd(void) {
    if ((mefObjSysFlags & (MEFOBJ_SYS_READY | MEFOBJ_SYS_ENABLED)) == (MEFOBJ_SYS_READY | MEFOBJ_SYS_ENABLED)) {
        MEfObj *objects = mefObjBuff;
        int index;

        for (index = 0; index < MEFOBJ_COUNT; index++) {
            MEfObj *obj = &objects[index];
            if (obj->head.flags & MEFOBJ_ACTIVE) {
                if (obj->head.exec2nd[0] != 0) {
                    obj->head.exec2nd[0](obj, obj->work);
                }
                if (obj->head.exec2nd[1] != 0 && x1_StepDrawTick && !(obj->head.flags & MEFOBJ_DYING)) {
                    MEfObjHead kept = obj->head;

                    obj->head.exec2nd[1](obj, obj->work);
                    if (zstep_active() && (obj->head.flags & MEFOBJ_ACTIVE) == 0) {
                        /* Ended by this post step: ends when the next logic frame begins. */
                        obj->head = kept;
                        obj->head.flags |= MEFOBJ_DYING;
                    }
                }
            }
        }
    }
}

/* Returns a free pool object, marked active with no callbacks; returns 0 when not ready or the pool is full. */
void *x1_MEfObjCreate(void) {
    MEfObj *object;
    int index;

    object = mefObjBuff;
    if ((mefObjSysFlags & MEFOBJ_SYS_READY) == 0) {
        x1_MOutputDebugStringWarn("MEfObjCreate: MEfObj is not be initialized");
        return 0;
    }

    for (index = 0; index < MEFOBJ_COUNT; index++) {
        if ((object->head.flags & MEFOBJ_ACTIVE) == 0) {
            object->head.exec1st[0] = 0;
            object->head.flags = MEFOBJ_ACTIVE;
            object->head.exec1st[1] = 0;
            object->head.exec2nd[0] = 0;
            object->head.exec2nd[1] = 0;
            return object;
        }
        object = &object[1];
    }

    x1_MOutputDebugStringWarn("MEfObjCreate: Failed to create an Object");
    return 0;
}

/* Deactivates `object` and clears its callbacks; returns 1 on success, 0 when not ready or not active. */
int x1_MEfObjDestroy(void *object) {
    MEfObj *effect = object;

    if ((mefObjSysFlags & MEFOBJ_SYS_READY) == 0) {
        x1_MOutputDebugStringWarn("MEfObjDestroy: MEfObj is not be initialized");
        return 0;
    }

    if ((effect->head.flags & MEFOBJ_ACTIVE) == 0) {
        x1_MOutputDebugStringWarn("MEfObjDestroy: Not alive");
        return 0;
    }

    effect->head.exec1st[0] = 0;
    effect->head.exec1st[1] = 0;
    effect->head.exec2nd[0] = 0;
    effect->head.flags &= ~MEFOBJ_ACTIVE;
    effect->head.exec2nd[1] = 0;
    return 1;
}

/* The port's count of the active objects of the pool, for the effect probe (x1_boot.h). */
int x1_MEfObjActiveCount(void) {
    int index;
    int count = 0;

    for (index = 0; index < MEFOBJ_COUNT; index++) {
        if ((mefObjBuff[index].head.flags & MEFOBJ_ACTIVE) && !(mefObjBuff[index].head.flags & MEFOBJ_DYING)) {
            count++;
        }
    }
    return count;
}
