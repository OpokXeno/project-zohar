/*
 * TU-local declarations of main/tu255 (src/main/act_2.c).
 */

#ifndef SRC_MAIN_ACT_2_H
#define SRC_MAIN_ACT_2_H

#include "shared.h"
#include "main/act_1.h"
#include "main/act_2.h"

typedef struct ActorMoveHeader {
    unsigned char unmodeled_00[8];
    unsigned short baseJointCount;
    unsigned short extraJointCount;
} ActorMoveHeader;

static void ACT_updateMotionSub(Actor *x1_actor, int pause);
int x1_ACT_jointGetMoveElementID(Actor *x1_actor);
void *x1_ACT_animGetUserData(Actor *x1_actor);
int x1_ACT_animCheckData(Actor *x1_actor);
void x1_ACT_animGetCurrent(Actor *x1_actor);

#endif /* SRC_MAIN_ACT_2_H */
