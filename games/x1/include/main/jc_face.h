#ifndef INCLUDE_MAIN_JC_FACE_H
#define INCLUDE_MAIN_JC_FACE_H

#include "main/jnt.h"
#include "main/xgl_2.h"

typedef struct JntWork JntWork;

/*
 * What an attach consumer receives as its argument: the joint of this skeleton that takes
 * the matrix, the joint of the other skeleton that gives it, and the place where the other
 * actor keeps the address of its joint matrices.
 */
typedef struct JcChain {
    unsigned short index;
    unsigned short static_index;
    void **source;
} JcChain;

/* The attach consumers (JntProductionConsumer). The argument is a JcChain. */
void *x1_JC_face(JntWork *work, JntStaticChannel *elements, void *argument);
void *x1_JC_setParent(JntWork *work, JntStaticChannel *elements, void *argument);
void *x1_JC_setParent2(JntWork *work, JntStaticChannel *elements, void *argument);
void *x1_JC_copyChain(JntWork *work, JntStaticChannel *element, void *argument);

#endif /* INCLUDE_MAIN_JC_FACE_H */
