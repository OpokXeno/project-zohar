#ifndef INCLUDE_OV12_RG_GEOM_PILLAR_H
#define INCLUDE_OV12_RG_GEOM_PILLAR_H

#include "shared.h"
#include "ov12/rg_geom.h"

/* Functions and data used by other translation units. */
void x1_InitRgGeomPillar(RgGeom *pPillar);
RgGeom *x1_CreateRgGeomPillar(void);
int x1_RgGeomPillarCheckPoint(RgGeomTray *pillar, RgGeomBall *ball, RgVector contact);
int x1_RgGeomPillarCheckBall(RgGeomTray *pillar, RgGeomBall *ball, RgVector worldResults[3]);

#endif /* INCLUDE_OV12_RG_GEOM_PILLAR_H */
