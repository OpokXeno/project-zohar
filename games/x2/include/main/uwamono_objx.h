#ifndef INCLUDE_MAIN_UWAMONO_OBJX_H
#define INCLUDE_MAIN_UWAMONO_OBJX_H

#include "shared.h"

/* Functions of src/main/uwamono_objx.c that other files call. */

struct SbThread;

/* Functions of src/main/uwamono_objx.c: the objx script natives and the record creation and movement they use. */

int x2_uwamonoFindIndexByShortKey(short key);
int x2_uwamonoFindIndexByKey(short key);
void x2_uwamonoObjectEntryPositionGet(Vector4 *destination, int index);
void x2_uwamonoObjectEntryAnglesGet(Vector4 *angles, int index);
void x2_scriptRegisterModules(void);
void x2_objxRegisterNatives(void);
void x2_uwamonoStartMove(int index, Vector4Elements *destination, int frames, signed char hasMotion, int motion,
                      signed char mode);
void x2_uwamonoStartScale(int index, Vector4Elements *scale, int frames);
void x2_uwamonoStartTransparency(int index, int frames, float value);
int x2_uwamonoSetTarget(int index, int target, short flag);

#endif /* INCLUDE_MAIN_UWAMONO_OBJX_H */
