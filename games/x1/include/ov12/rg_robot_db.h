#ifndef INCLUDE_OV12_RG_ROBOT_DB_H
#define INCLUDE_OV12_RG_ROBOT_DB_H

#include "shared.h"
#include "ov12/rg_robot_spec.h"

struct RgReadText;

/* Functions and data used by other translation units. */
RgSimpleDB *x1_InstanceOfRgRobotDB(void);
void x1_RgRobotDBClear(RgSimpleDB *database);
void *x1_RgRobotDBGet(RgSimpleDB *database, const char *name);
void *x1_RgRobotDBGetByID(RgSimpleDB *database, int charID);
RgRobotSpec *x1_RgRobotDBGetDefault(void);
void x1_RgRobotDBRead(RgSimpleDB *database, struct RgReadText *pReader);
void x1_RgRobotDBDump(RgSimpleDB *database);

#endif /* INCLUDE_OV12_RG_ROBOT_DB_H */
