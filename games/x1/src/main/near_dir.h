/*
 * TU-local declarations of src/main/near_dir.c: the sequence handlers and the
 * update hooks of the actors.
 */

#ifndef SRC_MAIN_NEAR_DIR_H
#define SRC_MAIN_NEAR_DIR_H

#include "main/xgl_studio.h"
#include "main/near_dir.h"
#include "main/act_1.h"
#include "main/play.h"
#include "main/spl.h"
#include "main/xgl_2.h"

/* The sequence handlers. Each takes the actor and works on the actor's entry of actSequence. */
void x1_SEQ_scaleSPL(Actor *x1_actor);
void x1_SEQ_scale(Actor *x1_actor);
void x1_SEQ_rotate(Actor *x1_actor);
void x1_SEQ_rotateSPL(Actor *x1_actor);
void x1_SEQ_moveSPL(Actor *x1_actor);
void x1_SEQ_moveChr(Actor *x1_actor);
void x1_SEQ_setMotion(Actor *x1_actor);
void x1_SEQ_setPositionRAND(Actor *x1_actor);
void x1_SEQ_setRotY2Player(Actor *x1_actor);
void x1_SEQ_moveNPC_XZ(Actor *x1_actor);
void x1_SEQ_moveXZ(Actor *x1_actor);
void x1_SEQ_motion(Actor *x1_actor);

/* The update hooks. */
void x1_ACT_updateSequence(Actor *x1_actor);
void x1_ACT_updateNPC(Actor *x1_actor);
void x1_ACT_updateDefault(Actor *x1_actor);
void x1_ACT_updateRECTRand(Actor *x1_actor);
void x1_ACT_updatePlayer(Actor *x1_actor);
void x1_ACT_updateMPack(Actor *x1_actor);

void x1_ACT_initSequenceAt(Actor *x1_actor);
void x1_ACT_initSequence(void);
void x1_ACT_initVMObject(Actor *entry);
Actor *x1_ACT_createChr(int type, int id);
Actor *x1_ACT_createNPC(int type, int id);
void x1_ACT_info(void);
void x1_ACT_setHand(Actor *x1_actor, int hand);
void x1_ACT_filterGuno(Actor *x1_actor);
void x1_ACT_filterStealth(Actor *x1_actor);

/* Defined in other files and not declared by their public headers. */
void x1_xglStudioGetCamera(StudioCamera **camera_out, int camera_index);
Play *x1_PLAY_getCurrent(void);
void x1_UnduParamInit(UnduParam *query);
float x1_UnduCheck(float *sample, void *output, UnduParam *query);

#endif /* SRC_MAIN_NEAR_DIR_H */
