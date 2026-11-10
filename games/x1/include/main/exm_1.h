#ifndef INCLUDE_MAIN_EXM_1_H
#define INCLUDE_MAIN_EXM_1_H

#include "shared.h"
#include "main/xgl_2.h"
#include "main/jnt.h"

/* The hair code works on the work area of the skeleton code and on the chain links
 * collected there. */
typedef JntChainSlot ExMotionJointState;
typedef struct JntWork ExMotionJointWork;

void x1_EXM_PresetHair(ExMotionJointWork *work);

#endif /* INCLUDE_MAIN_EXM_1_H */
