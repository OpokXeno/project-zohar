#ifndef INCLUDE_OV12_RG_ROBOT_SUBCON_H
#define INCLUDE_OV12_RG_ROBOT_SUBCON_H

#include "shared.h"

/* Functions and data used by other translation units. */
void x1_RgRobSubAcceralate(RgGeomPoint *geometry, RgVector direction, float scale);
void x1_RgRobSubBreak(RgGeomPoint *geometry, float linear_scale, float rotational_scale);
float x1_RgRobSubTargetting(RgGeomPoint *geometry, RgVector targetPosition, float speed, float turnRate);
float x1_RgRobSubHoming(RgGeomPoint *geometry, RgGeomPoint *targetGeometry, float speed, float deltaTime);
void x1_RgRobSubDirTo(RgGeomPoint *geometry, RgVector direction);
int x1_RgRobSubGetAdvanceMot(RgGeomPoint *geometry, int dash);
int x1_RgRobSubGetRollMotion(RgGeomPoint *geometry);
int x1_RgRobSubGetDamageMotion(RgGeomPoint *geometry, RgVector direction);

#endif /* INCLUDE_OV12_RG_ROBOT_SUBCON_H */
