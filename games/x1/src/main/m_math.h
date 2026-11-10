/* Declarations of the game math library (src/main/m_math.c) that the file itself uses. */

#ifndef SRC_MAIN_M_MATH_H
#define SRC_MAIN_M_MATH_H

#include "shared.h"

float x1_MMathMakeRandom(void);
float x1_MMathMakeRandom2PI(void);
float x1_MMathCalcDir(const Vector4 *from, const Vector4 *to);
extern float x1_MMathCalcRotNear(float first, float second);
float x1_MMathCalcRotFar(float first, float second);

#endif /* SRC_MAIN_M_MATH_H */
