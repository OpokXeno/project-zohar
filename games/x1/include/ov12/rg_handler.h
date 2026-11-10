#ifndef INCLUDE_OV12_RG_HANDLER_H
#define INCLUDE_OV12_RG_HANDLER_H

#include "shared.h"

/*
 * The collision record the geometry-group collision job hands to every
 * handler: the hit direction at +0x00 (RgRobotHitByBody's direction), the
 * contact direction at +0x10 and the struck object's geometry at +0x20.
 */
typedef struct RgBgCollision {
    RgVector hitDirection; /* +0x00 */
    RgVector direction;    /* +0x10 */
    RgGeom *geom;          /* +0x20 */
} RgBgCollision;

/* Functions and data used by other translation units. */
void x1_RgHandlerRobotVsRobot(RgGeom *robotGeom, RgBgCollision *collision);
void x1_RgHandlerShotVsRobot(RgGeom *shotGeom, RgBgCollision *collision);
void x1_RgHandlerWeaponVsRobot(RgGeom *weaponGeom, RgBgCollision *collision);
void x1_RgHandlerShotVsBG(RgGeom *shotGeom, RgBgCollision *collision);
void x1_RgHandlerWeaponVsBG(RgGeom *weaponGeom, RgBgCollision *collision);
void x1_RgHandlerCameraVsBG(RgGeom *cameraGeom, RgBgCollision *collision);
void x1_RgHandlerRobotVsBG(RgGeom *robotGeom, RgBgCollision *collision);
void x1_RgHandlerRobotAdvVsBG(RgGeom *robotGeom, RgBgCollision *collision);

#endif /* INCLUDE_OV12_RG_HANDLER_H */
