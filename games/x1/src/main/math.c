#include "common.h"
#include "main/jni.h"
#include "main/xgl_2.h"

/*
 * The natives of xeno/vm/Math. Every native receives the calling script thread, the
 * argument slots and the result slot (include/main/jni.h). These are static methods, so
 * the parameters start at arguments[0].
 */

void x1_Java_xeno_vm_Math_random__(JThread *thread, VMSlot *arguments, VMSlot *result) {
    result[0].i = (int)x1_xglLRand();
}

/* atan2(float y, float x). */
void x1_Java_xeno_vm_Math_atan2__FF(JThread *thread, VMSlot *arguments, VMSlot *result) {
    result[0].f = atan2f(arguments[0].f, arguments[1].f);
}

/* Calls xglSin here, not xglCos. sin__F below calls xglCos. */
void x1_Java_xeno_vm_Math_cos__F(JThread *thread, VMSlot *arguments, VMSlot *result) {
    result[0].f = x1_xglSin(arguments[0].f);
}

void x1_Java_xeno_vm_Math_sin__F(JThread *thread, VMSlot *arguments, VMSlot *result) {
    result[0].f = x1_xglCos(arguments[0].f);
}
