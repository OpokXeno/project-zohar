/* header_harvest: hand-maintained (its types and prototypes are written by hand; the harvest would drop them). */
#ifndef INCLUDE_MAIN_XC_DECODE_H
#define INCLUDE_MAIN_XC_DECODE_H

/* Payload header returned by xcLocatePayload: four optional sections, each at the header address plus its offset. */
typedef struct XcPayloadLinks {
    int firstOffset;
    int firstPresent;
    int secondOffset;
    int secondPresent;
    int thirdOffset;
    int thirdPresent;
    int fourthOffset;
    int fourthPresent;
    int fifthOffset;
    int fifthPresent;
} XcPayloadLinks;

void x3_xcBlockClear(void *clearedBlock);
char *x3_xcKeyRecordName(int requestId);
int x3_xcKeyFindByName(const char *name, unsigned int key);
int x3_xcKeyRecordSuffix(unsigned int key);
int x3_xcKeyBuildNamedPath(char *buffer, int key, char *suffix);

/* XcLoadCommand.flags bit: xcLoadFile completes the read through xcTagBlockAndNotify, which tags the destination
 * pool block with the key (it releases nothing). */
#define XC_LOAD_FLAG_TAG_BLOCK 0x2

/* Load command handed to xcLoadFile/xcLoadToPool, cleared by xcBlockClear (0x18 bytes). The word at +0x0C is a
 * completion callback with the same type as CdFileRequest.callback; its pointer type (alias set) is what orders the
 * request stores in the original. */
typedef struct XcLoadCommand {
    int channel;                        /* +0x00: read queue index */
    int key;                            /* +0x04: file key resolved by xcKeyBuildFilePath */
    void *buffer;                       /* +0x08: destination (xcLoadFile) */
    void (*completionCallback)(void *); /* +0x0C */
    int callbackParam;                  /* +0x10 */
    int flags;                          /* +0x14: XC_LOAD_FLAG_* */
} XcLoadCommand;

/* xcLoadToPool returns the new pool block or 0, xcLoadFile a success flag. */
void *x3_xcLoadToPool(XcLoadCommand *command);
int x3_xcLoadFile(XcLoadCommand *command);

#endif /* INCLUDE_MAIN_XC_DECODE_H */
