#ifndef INCLUDE_OV12_RG_CHARMGR_H
#define INCLUDE_OV12_RG_CHARMGR_H

#include "shared.h"

/* Capacity of the manager's character table. */
#define RG_CHAR_MAX 256

/*
 * The character manager: up to RG_CHAR_MAX registered character pointers and
 * how many of them are in use (InstanceOfRgCharMgr allocates exactly
 * sizeof(RgCharMgr) bytes for it).
 */
struct RgCharMgr {
    RgChar *chars[RG_CHAR_MAX]; /* +0x000 */
    unsigned int count;         /* +0x400 */
};

/* Functions and data used by other translation units. */
RgChar *x1_RgCharMgrEntry(RgCharMgr *manager, RgChar *pChar);
void x1_RgCharMgrFree(RgCharMgr *manager, RgChar *pChar);
RgChar *x1_RgCharMgrSearch(RgCharMgr *manager, int type);
int x1_RgCharMgrIsFullOfBuffer(RgCharMgr *manager, int count);
void x1_RgCharMgrGC(RgCharMgr *manager);
void x1_RgCharMgrControl(RgCharMgr *manager);
void x1_RgCharMgrPassTime(RgCharMgr *manager, float deltaTime);
void x1_RgCharMgrDisp(RgCharMgr *manager);
void x1_InitRgCharMgr(RgCharMgr *manager);
RgCharMgr *x1_InstanceOfRgCharMgr(void);
RgCharMgr *x1_InstanceOfRgCharMgrClear(void);
void x1_RgCharMgrDump(RgCharMgr *manager);

#endif /* INCLUDE_OV12_RG_CHARMGR_H */
