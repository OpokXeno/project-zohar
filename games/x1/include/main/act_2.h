#ifndef INCLUDE_MAIN_ACT_2_H
#define INCLUDE_MAIN_ACT_2_H

typedef struct Actor Actor;

int x1_ACT_jointGetAccessories(Actor *x1_actor, unsigned int accessoryId);
Actor *x1_ACT_setArms(Actor *x1_actor, Actor *parent, unsigned int accessoryId, int flags);
void *x1_ACT_animGetData(Actor *x1_actor, unsigned int dataId);

/* Functions and data used by other translation units. */
void x1_ACT_resetParent(Actor *x1_actor, Actor *parent);
void x1_ACT_modelDraw(Actor *x1_actor);
void x1_ACT_resetMatrix(Actor *x1_actor);
void x1_ACT_setHumanHand(Actor *x1_actor, int hand);
/*
 * acc_id 0x108 is the only accessory kind reset here: ACT_resetParent(actor,
 * other) drops the parent link the accessory got from ACT_setArms, then
 * ACT_setHumanHand(other, 0) puts the character's own hand back to its
 * default (main:0x00306ae8..0x00306b1c).
 */
Actor *x1_ACT_setParent(Actor *x1_actor, int type, Actor *parent, int joint, int flags);
/* ACT_setVisible's third argument is forwarded to both MDL tail calls. */
void x1_ACT_setVisible(Actor *x1_actor, int part, int visible);
extern void x1_ACT_initMotion(Actor *x1_actor);
void x1_ACT_setMotion2(Actor *x1_actor, int motionId, unsigned int flags);
void x1_ACT_resetArms(Actor *x1_actor, Actor *other, int acc_id);
Actor *x1_ACT_setFace(Actor *x1_actor, Actor *parent, int faceId);
void x1_ACT_initMTNResource(void);
void x1_ACT_resourceInit(void);
void x1_ACT_setModelWrapper(Actor *x1_actor, int unused);
void x1_ACT_setMotion(Actor *x1_actor, int motionId);
void x1_ACT_updateMotion(Actor *x1_actor);
/* The two halves of x1_ACT_updateMotion: the logic frame's update and pose, and the pose of the
 * picture, for code that moves the actor between them to where the picture shows it. */
void x1_ACT_updateMotionLogic(Actor *x1_actor);
void x1_ACT_updateMotionShown(Actor *root);
/* A logic frame begins: the poses produced since the last one are forgotten. */
void x1_ACT_stepLogicFrame(void);
void x1_ACT_clearPoseState(Actor *x1_actor);
void x1_ACT_clearAllPoseStates(void);
/* Produces the actors' poses for a picture that shows the part `reached` of the logic frame. */
void x1_ACT_stepMotion(float reached);
void x1_ACT_stepMotionActor(Actor *root, float reached);
void x1_ACT_stepMotionMoved(void);
/* A developer's check of the drawn poses with time frozen, after the actors' draw. */
void x1_ACT_stepAuditDraw(void);
void x1_ACT_initExMotion(Actor *target, unsigned int slot, void *motion);
void x1_ACT_loadMotion(Actor *x1_actor, int id, int bank);
void x1_ACT_loadResource(Actor *x1_actor, int resourceId);

#endif /* INCLUDE_MAIN_ACT_2_H */
