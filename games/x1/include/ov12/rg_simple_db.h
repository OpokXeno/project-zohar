#ifndef INCLUDE_OV12_RG_SIMPLE_DB_H
#define INCLUDE_OV12_RG_SIMPLE_DB_H

#include "shared.h"

/* Functions and data used by other translation units. */
RgSimpleDB *x1_CreateRgSimpleDB(int capacity, int entry_size);
void x1_DisposeRgSimpleDB(RgSimpleDB *pDB);
int x1_RgSimpleDBFind(RgSimpleDB *pDB, const char *pszName);
int x1_RgSimpleDBSize(RgSimpleDB *pDB);
void *x1_RgSimpleDBGet(RgSimpleDB *pDB, int nDataID);
char *x1_RgSimpleDBGetName(RgSimpleDB *pDB, int nDataID);
void x1_RgSimpleDBEntry(RgSimpleDB *pDB, void *pDat, const char *pszName);
void x1_RgSimpleDBClear(RgSimpleDB *pDB);
void x1_RgSimpleDBDump(RgSimpleDB *pDB);

#endif /* INCLUDE_OV12_RG_SIMPLE_DB_H */
