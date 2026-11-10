#ifndef INCLUDE_OV12_RG_GEOM_POLY_H
#define INCLUDE_OV12_RG_GEOM_POLY_H

#include "shared.h"
#include "ov12/rg_colidata.h"
#include "ov12/rg_geom.h"

/* Functions and data used by other translation units. */
RgGeom *x1_CreateRgGeomPoly(void);
void x1_InitRgGeomPoly(RgGeom *geom);
void x1_RgGeomPolySetColiData(RgGeom *geom, RgColiData *coliData);
RgColiData *x1_RgGeomPolyGetData(const RgGeom *geom);
void x1_RgGeomPolySetLocal(RgGeom *geom, const RgMatrix local);
void x1_RgGeomPolyGetLocal(const RgGeom *geom, RgMatrix destination);
void x1_RgGeomPolyGetInvLocal(const RgGeom *geom, RgMatrix destination);
int x1_RgGeomPolyCheckBall(RgGeom *pPoly, RgColiBall *pOrgArg, RgColiBallResult *pResult);
int x1_RgGeomPolyCheckRay(RgGeom *pPoly, RgColiSegment *pOrgArg, RgColiSegmentHit *pResult);

#endif /* INCLUDE_OV12_RG_GEOM_POLY_H */
