/*
 * TU-local declarations of main/tu255 (src/main/act_2.c).
 */

#ifndef SRC_MAIN_ACT_2_H
#define SRC_MAIN_ACT_2_H

#include "shared.h"
#include "main/act_1.h"
#include "main/act_2.h"

Actor *x1_ACT_setParent2(Actor *x1_actor, int type, Actor *parent, int joint, int flags, JntProductionConsumer filter);
Actor *x1_ACT_setRelation(Actor *x1_actor, Actor *parent, int relation, int flags);
void x1_ACT_setDrawEnv(Actor *x1_actor);
void x1_ACT_updateMotionPause(Actor *x1_actor);
int x1_ACT_jointGetMoveElementID(Actor *x1_actor);
void *x1_ACT_animGetUserData(Actor *x1_actor);
int x1_ACT_animCheckData(Actor *x1_actor);
void x1_ACT_animGetCurrent(Actor *x1_actor);

#endif /* SRC_MAIN_ACT_2_H */
