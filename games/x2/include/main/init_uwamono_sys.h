#ifndef INCLUDE_MAIN_INIT_UWAMONO_SYS_H
#define INCLUDE_MAIN_INIT_UWAMONO_SYS_H

#include "shared.h"

struct UwamonoRecord;
struct XenoActor;

/* Functions of src/main/init_uwamono_sys.c that other files call. */

int x2_uwamonoAddMoveStep(int index, float x, float y);
int x2_uwamonoAddRotateStep(int index, float x, float y);
void x2_uwamonoClearMoveResetWord(int index);
void x2_uwamonoClearRotateResetWord(int index);
void x2_uwamonoUpdateTransform(struct UwamonoRecord *record);
int x2_AimMapUnitLookCheck(struct UwamonoRecord *record);
int x2_CrossPointUwamono(const Vector4 *origin, const Vector4 *target, float radius, AlignedVector4 *out);
int x2_HitCheckMapUnit(struct XenoActor *actor);
int x2_HitCheckMapUnitPos(const Vector4 *position);
int x2_HitCheckMapUnitPosSize(const Vector4 *position, float radius);
int x2_HitCheckMapUnitWithNyuru(struct XenoActor *actor);

#endif /* INCLUDE_MAIN_INIT_UWAMONO_SYS_H */
