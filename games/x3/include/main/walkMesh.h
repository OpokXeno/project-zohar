#ifndef INCLUDE_MAIN_WALKMESH_H
#define INCLUDE_MAIN_WALKMESH_H

#include "shared.h"

/* Stores in dst the point src moved by a random offset of at most radius on x and z. */
void x3_vectorRandomOffsetXZ(Vector4 *dst, const Vector4 *src, float radius);

#endif /* INCLUDE_MAIN_WALKMESH_H */
