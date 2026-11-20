#ifndef INCLUDE_MAIN_PXY_PROFILE_H
#define INCLUDE_MAIN_PXY_PROFILE_H

#include "shared.h"
#include "main/pxy_packet_state.h"

/* Functions of src/main/pxy_profile.c that other files call: the per-frame timer entries and the VU0 matrix helper
 * that shares the file. */

float x2_pxyKeyInterpolate(Vector4Elements *keyA, Vector4Elements *keyB, float time, float blend);
void x2__CurMatrixMul33normXYZW(float *dst, const float *src);
void x2_pxyProfileClearEntries(void);
void x2_pxyProfileBegin(const char *name);
float x2_pxyProfileEnd(const char *name);
float x2_pxyProfileEndMs(const char *name);
float x2_pxyProfileGetMs(const char *name);
float x2_pxyProfileGetMsUnchecked(const char *name);
void x2_pxyProfileDrawEntries(void);

#endif /* INCLUDE_MAIN_PXY_PROFILE_H */
