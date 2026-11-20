#ifndef INCLUDE_MAIN_RUNTIME_UWAMONO_DOOR_H
#define INCLUDE_MAIN_RUNTIME_UWAMONO_DOOR_H

#include "main/runtime_enepc.h"

/* Functions of src/main/runtime_uwamono_door.c that other files call. */

int x2_setCollisionScale(struct SbThread *thread);
int x2_uwamonoSendSignal(struct SbThread *thread);
int x2_uwamonoSetCollisionSize(struct SbThread *thread);
int x2_uwamonoSetDoorAll(struct SbThread *thread);
int x2_uwamonoSetKowaremonoAll(struct SbThread *thread);

void x2_uwamonoRegisterNatives(void);

#endif /* INCLUDE_MAIN_RUNTIME_UWAMONO_DOOR_H */
