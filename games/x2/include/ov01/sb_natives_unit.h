#ifndef INCLUDE_OV01_SB_NATIVES_UNIT_H
#define INCLUDE_OV01_SB_NATIVES_UNIT_H

/* Functions of src/ov01/sb_natives_unit.c that other files call. */

struct XenoLight;
union DoublewordVector4;

/* Registers the samp, deb, bat, math and camera native tables after resetting the native counts and the runtime state.
 */
void x2_runtimeInit(void);
void x2_runtimeInitState(void);
/* Hands out the effect group and record the running script selected. */
void x2_runEffGet(int *group, int *record);
struct XenoLight *x2_lightBlockGet(void);
int x2_bgmIndexGet(void);
/* Hands out the runtime position and direction vectors. */
void x2_runtimeFogPtrGet(union DoublewordVector4 **pos, union DoublewordVector4 **dir);

#endif /* INCLUDE_OV01_SB_NATIVES_UNIT_H */
