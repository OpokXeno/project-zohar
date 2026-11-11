#ifndef INCLUDE_OV12_RG_GEOM_COLLISION_H
#define INCLUDE_OV12_RG_GEOM_COLLISION_H

#include "shared.h"
#include "ov12/rg_geom.h"

struct RgBgCollision;

/*
 * A collision-response callback: called with the geometry it belongs to and the
 * hit record (contact point, normal, other collider) the collision job filled.
 * It holds the group handlers of RgGameColiArg, so it has their type.
 */
typedef void (*RgGeomColiCallback)(RgGeom *object, struct RgBgCollision *collision);

/*
 * A pair of geometries to test, each with the callback to run when the other
 * side hits it (InitRgGeomColiArg clears all four words).
 */
typedef struct RgGeomCollisionPair {
    RgGeom *pGeom1;
    RgGeomColiCallback callback1;
    RgGeom *pGeom2;
    RgGeomColiCallback callback2;
} RgGeomCollisionPair;

/* Functions and data used by other translation units. */
void x1_InitRgGeomColiArg(RgGeomCollisionPair *pArg);
int x1_RgGeomCollisionJob(RgGeomCollisionPair *pArg);

#endif /* INCLUDE_OV12_RG_GEOM_COLLISION_H */
