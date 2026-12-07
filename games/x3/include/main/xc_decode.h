/* header_harvest: hand-maintained (its types and prototypes are written by hand; the harvest would drop them). */
#ifndef INCLUDE_MAIN_XC_DECODE_H
#define INCLUDE_MAIN_XC_DECODE_H

#include "shared.h"

#include <stddef.h>

/* The header of one XC block as it is stored in a file: the magic word, the coding, the unpacked size, and a word at
 * +0x0C that selects the long form, whose data starts at +0x40, over the short form at +0x10. */
typedef struct XcBlockEnvelope {
    u16 magic;      /* +0x00: 0x6358, "Xc" */
    u16 version;    /* +0x02: the coding */
    s32 copyLength; /* +0x04: the unpacked size */
    unsigned char unmodeled_08[4];
    s16 useLongForm; /* +0x0C: nonzero selects longFormPayload */
    unsigned char unmodeled_0E[2];
    unsigned char shortFormPayload[0x30]; /* +0x10: the short payload */
    unsigned char longFormPayload[];      /* +0x40: the long payload */
} XcBlockEnvelope;

_Static_assert(offsetof(XcBlockEnvelope, useLongForm) == 0x0C, "the XC header keeps its file layout");
_Static_assert(offsetof(XcBlockEnvelope, shortFormPayload) == 0x10, "the XC header keeps its file layout");
_Static_assert(offsetof(XcBlockEnvelope, longFormPayload) == 0x40, "the XC header keeps its file layout");

/* A request of xcBlockDecode, and the stream a decoder works on: the source (the XC block for xcBlockDecode, its data
 * for a decoder), the unpacked size, the destination, a word passed through without use, and the count of bytes
 * written, which the call fills in. It lives in memory only. */
typedef struct XcStream {
    u8 *sourceAddress;
    s32 copyLength;
    u8 *destinationAddress;
    s32 unk_0C;
    s32 copied;
} XcStream;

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

/* Clears an XcLoadCommand. */
void x3_xcBlockClear(void *clearedBlock);
/* The name of the key in its table, without folder and suffix, or 0. */
char *x3_xcKeyRecordName(int requestId);
/* PORT: the number of entries in the table matching the id bits of tableKey (valid indices are 1..count-1), or 0. */
s32 x3_xcKeyTableEntryCount(u32 tableKey);
/* The key of a name in one table (or in all for 0), or 0. */
int x3_xcKeyFindByName(const char *name, unsigned int key);
/* The suffix of the key's table, or 0. */
const char *x3_xcKeyRecordSuffix(unsigned int key);
/* The folder of the key's table, with the language folder when the table has one, or 0. */
char *x3_xcKeyRecordBaseName(unsigned int key);
/* Writes the path of a key into buffer and returns it, or 0 for a key of 0, an unknown table or an index out of
 * range. */
char *x3_xcKeyBuildFilePath(char *buffer, s32 key);
/* Writes the path of the key's table with name in place of the table entry into buffer and returns it, or 0. */
char *x3_xcKeyBuildNamedPath(char *buffer, int key, const char *suffix);
/* The language folder ("us\") in a buffer of the file. */
char *x3_xcLanguageFolder(void);
/* A debug label of the key in a buffer of the file. */
char *x3_xcFormatKeyLabel(u32 key);
/* Copies the field map names into the tables of the test and check folders. */
void x3_xcLoadTablesReset(void);
/* The two completion handlers of key loads (CdFileRequest.callback), each given the CdFileRequest. */
void x3_xcRunCompletionCallback(void *requestRecord);
void x3_xcTagBlockAndNotify(void *requestRecord);

/* XcLoadCommand.flags bit: xcLoadFile completes the read through xcTagBlockAndNotify, which tags the destination
 * pool block with the key (it releases nothing). */
#define XC_LOAD_FLAG_TAG_BLOCK 0x2

/* Load command handed to xcLoadFile/xcLoadToPool, cleared by xcBlockClear (0x18 bytes on the console). The completion
 * callback is called with the CdFileRequest of the read. The command lives in memory only. */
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

/* Unpacks the XC block at request->sourceAddress into request->destinationAddress and fills request->copied. Returns
 * the decoder's result, or 0 for a block without the XC mark or of an unknown version. */
s32 x3_xcBlockDecode(XcStream *request);
/* Gives the address of the data inside the XC block (after its short or long header) through payloadOut, which is the
 * address of a pointer of the caller's own payload type. Returns whether the block is stored without packing. A block
 * without the XC mark gives a null pointer and 0. */
s32 x3_xcLocatePayload(void *payloadOut, void *block);

#endif /* INCLUDE_MAIN_XC_DECODE_H */
