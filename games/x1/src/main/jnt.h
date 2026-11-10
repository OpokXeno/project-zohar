/*
 * TU-local declarations of main/tu261 (src/main/jnt.c).
 */

#ifndef SRC_MAIN_JNT_H
#define SRC_MAIN_JNT_H

#include "main/jnt.h"

typedef struct JntProducer JntProducer;

typedef struct JntWork JntWork;

typedef struct JntStaticChannel JntStaticChannel;

typedef void *(*JntProductionConsumer)(JntWork *work, JntStaticChannel *channels, int argument);

int x1_JNT_getFlags(void);
void x1_JNT_setMatrix(JntMatrixBuffer matrix_buffer);
void x1_JNT_setMatrix2(JntMatrixBuffer matrix_buffer, JntMatrixSelect matrix_select);
void x1_JNT_setInterpMatrix(JntMatrixBuffer matrix_buffer, float interpolation);
void x1_JNT_onSmoothHair(void);
void x1_JNT_offSmoothHair(void);

#endif /* SRC_MAIN_JNT_H */
