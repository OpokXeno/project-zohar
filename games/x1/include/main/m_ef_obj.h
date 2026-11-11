#ifndef INCLUDE_MAIN_M_EF_OBJ_H
#define INCLUDE_MAIN_M_EF_OBJ_H

#include "shared.h"

/*
 * mefCamParams: main-owned camera/rotation parameter block that
 * MEfObjExec1st writes every frame, still asm-owned (config/symbols/main.txt
 * "mefCamParams = 0x0043AF40; // size:0x50"). Only the fields this function
 * stores are named; the remaining 4 bytes after rotation are untouched by
 * this TU. ov01/tu022 (src/ov01/m_ef.h) reads the same block through its own
 * TU-local view of the same offsets.
 */
typedef struct MEfObjCamParams {
    StudioCamera *screen;
    Matrix4 *matrix;
    Vector4 *rotation;
    u8 unmodeled_0c[4];
    Matrix4 basis;
} MEfObjCamParams;

/*
 * The head of a pooled effect object of MEfObjCreate: the active flag and two update
 * callbacks for each of the two passes (MEfObjExec1st, MEfObjExec2nd), each given the object
 * and its work area. The original record was 0x420 bytes with the work area at +0x20. The
 * work area follows the head at a 16-byte boundary, whatever the record laid over it.
 */
typedef void (*MEfObjUpdate)(void *object, void *work);

typedef struct MEfObjHead {
    u32 flags;
    MEfObjUpdate exec1st[2];
    MEfObjUpdate exec2nd[2];
} MEfObjHead;

#define MEF_OBJ_WORK_BYTES 0x400

typedef struct MEfObj {
    MEfObjHead head;
    u8 work[MEF_OBJ_WORK_BYTES] __attribute__((aligned(16)));
} MEfObj;

void x1_MEfObjInit(void);
void x1_MEfObjEnabled(short enabled);
void x1_MEfObjExec1st(void);
void x1_MEfObjExec2nd(void);
void *x1_MEfObjCreate(void);
int x1_MEfObjDestroy(void *object);
/* The number of active objects of the pool (a port addition for the effect probe). */
int x1_MEfObjActiveCount(void);

#endif /* INCLUDE_MAIN_M_EF_OBJ_H */
