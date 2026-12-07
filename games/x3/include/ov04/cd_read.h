/* header_harvest: hand-maintained (its types and prototypes are written by hand; the harvest would drop them). */
#ifndef INCLUDE_OV04_CD_READ_H
#define INCLUDE_OV04_CD_READ_H

#include "shared.h"
#include "main/xglCdReadQueue.h"
#include "main/xc_decode.h"

/* One of the four slots of xglCdReadFileTable (cdReadSlotStart / cdReadSlotsUpdate). */
typedef struct CdFileReadSlot {
    s16 state;
    u8 unmodeled_02[2];
    void *result;
    XcLoadCommand load; /* 0x08 */
    struct CdFileRequest fileReadRecord;
} CdFileReadSlot;

extern CdFileReadSlot x3_xglCdReadFileTable[];

void x3_cdReadSlotsUpdate(void);
void x3_cdReadSlotStart(s16 slotNumber, int fileNumber, void *buffer);

/* The main CD functions OV04 calls. */
int x3_xglCdReadQueuedCount(int mode);

/* The file names of the OV04 files, by file number. */
extern const char *x3_gSoundFilePaths[];
void x3_xglCdReadFileTableClear(void);

/* States of a CD read slot (cdReadSlotsUpdate; the switch also accepts state 4 and does nothing for it). */
#define CD_READ_STATE_FREE 0
#define CD_READ_STATE_REQUESTED 1
#define CD_READ_STATE_IN_PROGRESS 2
#define CD_READ_STATE_DONE 3

#endif
