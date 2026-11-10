#ifndef INCLUDE_OV12_RG_GEOM_ROBOT_H
#define INCLUDE_OV12_RG_GEOM_ROBOT_H

#include "shared.h"
#include "ov12/rg_geom.h"

/* Functions and data used by other translation units. */
RgGeom *x1_CreateRgGeomRobot(void);
void x1_InitRgGeomRobot(RgGeom *geom);
void x1_RgGeomRobotSetRotate(RgGeom *geom, float rotate);
void x1_RgGeomRobotSetDir(RgGeom *geom, RgVector direction);
void x1_RgGeomRobotSetRotVel(RgGeom *geom, float rotVel);
void x1_RgGeomRobotAddRotForce(RgGeom *geom, float force);
void x1_RgGeomRobotSetRotResist(RgGeom *geom, float resist);
void x1_RgGeomRobotSetMaxRotVel(RgGeom *geom, float maxRotVel);
float x1_RgGeomRobotGetRotate(const RgGeom *geom);
float x1_RgGeomRobotGetRotVel(const RgGeom *geom);
float x1_RgGeomRobotGetRotForce(const RgGeom *geom);
void x1_RgGeomRobotCalcLocal(RgGeom *geom, RgMatrix matrix);
void x1_RgGeomRobotPassTime(RgGeom *geom, float deltaTime);

#endif /* INCLUDE_OV12_RG_GEOM_ROBOT_H */
