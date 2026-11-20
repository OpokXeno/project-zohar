#ifndef INCLUDE_MAIN_XGL_VECTOR_OPS_H
#define INCLUDE_MAIN_XGL_VECTOR_OPS_H

#include "shared.h"
#include "main/xenoActor.h"
#include "main/TiMRPackage.h"

/* Functions of src/main/xgl_vector_ops.c that other files call. */

void x2_tiMRPackageFillNodes(TiMRPackage *pMRPackage, TiDynamicsOut *nodes);
void x2_XenoActorConvertSourceRecord(XenoMotionState *record);
void x2_xglVectorAddXYZ_00292E38(Vector4 *destination, const Vector4 *first, const Vector4 *second);
void x2_tiVu0LoadIdentityMatrix(void);

#endif /* INCLUDE_MAIN_XGL_VECTOR_OPS_H */
