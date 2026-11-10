#ifndef INCLUDE_OV12_RG_FILESYS_H
#define INCLUDE_OV12_RG_FILESYS_H

#include "shared.h"

/* Functions and data used by other translation units. */
RgFileSys *x1_InstanceOfRgFileSys(void);
RgFileSysData *x1_RgFileSysRead(RgFileSys *pSys, const char *pszName, const char *pszRoot);
RgFileSysData *x1_RgFileSysDup(RgFileSys *pSys, const char *pszName, const char *pszRoot);
RgFileSysData *x1_RgFileSysOnMemory(RgFileSys *pSys, const char *pszName, void *pBuf, unsigned int nSize);
void x1_RgFileSysPrepareFile(RgFileSys *pSys, const char *pszName, const char *pszRoot);
void x1_RgFileSysDisposePrepares(RgFileSys *pSys);
void x1_RgFileSysClear(RgFileSys *pSys);
void x1_RgFileSysDump(RgFileSys *pSys);
void x1_DisposeRgFileSysData_sub(RgFileSysData *pFile, const char *source_file, int line);
char *x1_RgFileSysDataGetName(RgFileSysData *pFile);

#endif /* INCLUDE_OV12_RG_FILESYS_H */
