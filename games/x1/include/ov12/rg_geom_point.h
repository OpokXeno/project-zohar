#ifndef INCLUDE_OV12_RG_GEOM_POINT_H
#define INCLUDE_OV12_RG_GEOM_POINT_H

#include "shared.h"
#include "ov12/rg_geom.h"

/* Functions and data used by other translation units. */
float x1_RgGetGeomGravity(void);
void x1_InitRgGeomPoint(RgGeomPoint *point, float weight);
RgGeomPoint *x1_CreateRgGeomPoint(float weight);
void x1_RgGeomPointSetPos(RgGeomPoint *point, RgVector position);
void x1_RgGeomPointMovePos(RgGeomPoint *point, RgVector position);
void x1_RgGeomPointResetPos(RgGeomPoint *point);
void x1_RgGeomPointSetVel(RgGeomPoint *point, RgVector velocity);
void x1_RgGeomPointAddForce(RgGeomPoint *point, RgVector force);
void x1_RgGeomPointSetWeight(RgGeomPoint *point, float weight);
void x1_RgGeomPointSetMoveResist(RgGeomPoint *point, float moveResist);
void x1_RgGeomPointSetMaxXYSpd(RgGeomPoint *point, float maxXYSpd);
void x1___RgGeomPointGetPos(RgGeomPoint *point, RgVector destination, const char *source_file, int source_line);
void x1___RgGeomPointGetOldPos(RgGeomPoint *point, RgVector destination, const char *source_file, int source_line);
void x1_RgGeomPointGetVel(RgGeomPoint *point, RgVector velocity);
float x1_RgGeomPointGetSpeed(RgGeomPoint *point);
float x1_RgGeomPointGetWeight(RgGeomPoint *point);
float x1_RgGeomPointGetMoveResist(RgGeomPoint *point);
void x1_RgGeomPointPassTime(RgGeomPoint *pPoint, float deltaTime);

#endif /* INCLUDE_OV12_RG_GEOM_POINT_H */
