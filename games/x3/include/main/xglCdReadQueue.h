/* header_harvest: hand-maintained (X3 express integration; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_MAIN_XGLCDREADQUEUE_H
#define INCLUDE_MAIN_XGLCDREADQUEUE_H

/* Types owned by main/xglCdReadQueue (the CD read queue) and shared with the files that fill a request. */

#include "shared.h"

/* One CD read request (0x74 bytes). The queue is gXglCdReadQueue[3][64], indexed by channel. */
struct CdFileRequest {
    int channel;                        /* 0x00: queue index */
    const char *path;                   /* 0x04: file to read */
    void *fileBuffer;                   /* 0x08: destination */
    void (*callback)(void *);           /* 0x0C: called when the read completes */
    int callbackParam;                  /* 0x10 */
    int requestFlags;                   /* 0x14: XcLoadCommand.flags (XC_LOAD_FLAG_*) */
    int requestKey;                     /* 0x18: matched against the key argument of xglCdReadQueueContains */
    int ownerBuffer;                    /* 0x1C: the buffer address, set by the XC loaders */
    void (*completionCallback)(void *); /* 0x20: XcLoadCommand.completionCallback */
    char name[80];                      /* 0x24: copy of the path (NUL-terminated) */
};
typedef struct CdFileRequest CdFileRequest;

void x3_xglCdFileRequestClear(struct CdFileRequest *fileRequest);
int x3_xglCdReadRecordPrepare(struct CdFileRequest *fileRequest);
void *x3_xglCdReadRecordAllocate(struct CdFileRequest *fileRequest);
/* Size in bytes of the file at path, or negative; the Aligned variant rounds up to 0x800. */
int x3_xglCdGetAlignedFileSize(const char *path);
int x3_xglCdGetFileSizeForward(const char *path);
int x3_xglCdReadQueueContains(int unit, int key);
/* Pumps the CD control loop while the channel has queued requests; callback, if set, is called first. */
void x3_xglCdWaitQueueDrain(s32 channel, s32 debugPrint, void (*callback)(s32));

#endif
