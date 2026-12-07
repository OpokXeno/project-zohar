#include "common.h"

typedef int s32;
typedef unsigned int u32;
typedef unsigned char u8;

/* Header of one event cluster in a ring buffer: length is the size of the data it holds (+0x0C). */
typedef struct EventClusterBlock {
    u8 unk_00[0x0C];
    s32 length; /* +0x0C */
} EventClusterBlock;

/* Header of the event file being streamed: readRingSize is the size of its cluster data, so the reads end at 0x1800 +
 * readRingSize (+0x14). */
typedef struct EventFileHeader {
    u8 unk_00[0x14];
    s32 readRingSize; /* +0x14 */
} EventFileHeader;

/* The event descriptor gXevDesc, the static block of the event player (shared with the other TUs that use it; this file
 * reads the fields of its cluster read ring). */
typedef struct XevDesc {
    u8 unk_0000[0x1800];
    EventClusterBlock *slotBuffers[4]; /* +0x1800: the buffer of each read slot */
    char fileName[0xC0];               /* +0x1810: the file name the slot reads use */
    EventFileHeader *stream;           /* +0x18D0 */
    s32 currentActorRecord;            /* +0x18D4: xglCdPollRead does nothing while 0 */
    u8 unk_18D8[0x2628];
    u32 readSlotNumber; /* +0x3F00: the slot read last, 0 to 3 */
    u32 lastPolledSlot; /* +0x3F04: the slot xglCdPollRead last saw */
    s32 readStage;      /* +0x3F08: 0 idle, 2 start the next slot read */
    u8 unk_3F0C[0x0C];
    u32 readPosition; /* +0x3F18: where the next read of the slot starts */
} XevDesc;

extern XevDesc x3_gXevDesc[];
#define gEventDesc (x3_gXevDesc[0])

/* Stores the four buffers of the read ring, one per read slot. */
void x3_xglCdSetReadBuffers(EventClusterBlock *ringSlotZeroBlock, EventClusterBlock *ringSlotOneBlock,
                         EventClusterBlock *ringSlotTwoBlock, EventClusterBlock *ringSlotThreeBlock) {
    gEventDesc.slotBuffers[0] = ringSlotZeroBlock;
    gEventDesc.slotBuffers[1] = ringSlotOneBlock;
    gEventDesc.slotBuffers[2] = ringSlotTwoBlock;
    gEventDesc.slotBuffers[3] = ringSlotThreeBlock;
}

extern s32 x3_xglCdPendingReadStage[];

/* Sets the pending read stage to 2, which asks the ring service to issue the next slot read. */
void x3_xglCdQueueSlotRead(void) {
    x3_xglCdPendingReadStage[0] = 2;
}

void x3_xglCdRingReadNoNotify(void);
s32 x3_xglCdReadFilePart(const char *name, void *buffer, s32 mode, void (*notify)(void), s32 offset, s32 length);

/* Moves to the next read slot (wrapping to 0 after slot 3), reads one 0x800-byte block of the ring file into it at
 * readPosition and sets readStage to 1. */
void x3_xglCdIssueSlotRead(void) {
    u32 nextReadSlotNumber;

    nextReadSlotNumber = gEventDesc.readSlotNumber + 1;
    gEventDesc.readSlotNumber = nextReadSlotNumber;
    if (nextReadSlotNumber >= 4U) {
        gEventDesc.readSlotNumber = 0U;
    }
    x3_xglCdReadFilePart(gEventDesc.fileName, gEventDesc.slotBuffers[gEventDesc.readSlotNumber], 1, x3_xglCdRingReadNoNotify,
                      gEventDesc.readPosition, 0x800);
    gEventDesc.readStage = 1;
}

s32 x3_xglCdGetServicePending(void);

/* While currentActorRecord is set, queues a slot read when the slot after the current one has not been polled yet and
 * no service is pending. */
void x3_xglCdPollRead(void) {
    u32 nextReadSlotNumber;

    if (!(gEventDesc.currentActorRecord != 0)) {
        return;
    }
    nextReadSlotNumber = gEventDesc.readSlotNumber + 1;
    if (nextReadSlotNumber >= 4U) {
        nextReadSlotNumber = 0U;
    }
    if (gEventDesc.lastPolledSlot != nextReadSlotNumber) {
        if (x3_xglCdGetServicePending() == 0) {
            x3_xglCdQueueSlotRead();
        }
    }
}

void x3_xglCdIssueSlotRead(void);

/* Drives the read ring while readStage is not 0: stage 2 issues the next slot read; otherwise, once no service is
 * pending, the finished slot block is read (length + 0xB0 bytes) at readPosition, readPosition moves past it, and it
 * wraps to 0x1800 at the end of the ring (0x1800 + readRingSize). */
void x3_xglCdServiceSlotRead(void) {
    u32 readRingEnd;
    u32 readPosition;
    EventClusterBlock *finishedReadBlock;

    if (gEventDesc.readStage != 0) {
        if (gEventDesc.readStage == 2) {
            x3_xglCdIssueSlotRead();
            return;
        }
        if (x3_xglCdGetServicePending() == 0) {
            gEventDesc.readStage = 0;
            finishedReadBlock = gEventDesc.slotBuffers[gEventDesc.readSlotNumber];
            x3_xglCdReadFilePart(gEventDesc.fileName, finishedReadBlock, 1, x3_xglCdRingReadNoNotify, gEventDesc.readPosition,
                              finishedReadBlock->length + 0xB0);
            readPosition = (gEventDesc.readPosition + finishedReadBlock->length) + 0xB0;
            gEventDesc.readPosition = readPosition;
            readRingEnd = gEventDesc.stream->readRingSize + 0x1800;
            if (readPosition >= readRingEnd) {
                gEventDesc.readPosition = 0x1800U;
            }
        }
    }
}
