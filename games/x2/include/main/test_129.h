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

/* Loads a debug file at the next 16-byte aligned place of the test heap cursor *bufferCursor and moves the cursor
 * past it; returns the file's address, or 0 for an empty file. */
void *x2_testLoadFile(unsigned char **bufferCursor, const char *name);
/* The bump allocator of the test heap: sets the cursor, and returns the next 16-byte aligned address and moves the
 * cursor past size bytes. */
void x2_testHeapSetCursor(unsigned char *newCursor);
void *x2_testHeapAlloc(int size);

/* The water state template TiWater.c patches and sends, as doublewords (60 words in the original). */
#define TI_WATER_STATE_TEMPLATE_DOUBLEWORDS 30
extern u64 x2_tiWaterStateTemplate[TI_WATER_STATE_TEMPLATE_DOUBLEWORDS];
/* Word 0 set: per-vertex view direction in the water's grazing pass; clear: one direction per sheet. */
extern unsigned int x2_tiWaterPerVertexDirection[2];
/* The GIF tag quadwords tiWaterSendGrid copies in front of the surface and the depth grids. */
extern unsigned int x2_tiWaterSurfaceGridHeader[4];
extern unsigned int x2_tiWaterDepthGridHeader[4];
/* Converts the two-byte Shift-JIS character at first/second to EUC in place. */
void x2_sjisToEuc(unsigned char *first, unsigned char *second);

#endif /* INCLUDE_MAIN_TEST_129_H */
