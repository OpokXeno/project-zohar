#ifndef INCLUDE_MAIN_TEST_129_H
#define INCLUDE_MAIN_TEST_129_H

/* Functions of src/main/test_129.c that other files call. */

#include "main/TiWatSim.h"

/* The data of src/main/test_129.c that TiWater.c reads: the debug panel (mode, selected parameter values, steps and
 * labels; the values are floats the panel edits in place) and the water table registry. */
extern float x2_tiWaterTwoPi;
extern int x2_tiWaterDebugMode;
extern int x2_tiWaterSubCount;
extern TiWaterSub *x2_tiWaterSubList[];
extern const char *x2_tiWaterDebugLabels[];
extern float *x2_tiWaterDebugValues[];
extern float x2_tiWaterDebugSteps[];
extern float x2_tiWaterEffectNum;
extern float x2_tiWaterCx;
extern float x2_tiWaterCy;
extern float x2_tiWaterAlphaType;
extern float x2_tiWaterAlpha;
extern float x2_tiWaterFbp;
extern float x2_tiWaterBlur;
extern float x2_tiWaterDecrease;
extern float x2_tiWaterIntVals[4];

int x2_testLoadFile(int *bufferCursor, const char *name);
/* Converts the two-byte Shift-JIS character at first/second to EUC in place. */
void x2_sjisToEuc(unsigned char *first, unsigned char *second);

#endif /* INCLUDE_MAIN_TEST_129_H */
