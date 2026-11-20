#ifndef INCLUDE_MAIN_XENO_ACTOR_SET_H
#define INCLUDE_MAIN_XENO_ACTOR_SET_H

#include "shared.h"
#include "main/xenoActor.h"

void x2_cfeDampDirOffset(struct XenoActor *actor, int dir);
int x2_XenoActorGetHrcPoint(struct XenoActor *actor, Vector4 *out);
void x2_XenoActorSetChannelFlag80(struct XenoActor *actor);
void x2_XenoActorSetState(struct XenoActor *actor, void (*state)(int, int));

#endif /* INCLUDE_MAIN_XENO_ACTOR_SET_H */
