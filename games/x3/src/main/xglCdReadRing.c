/* The read ring of the event player: four buffers that the blocks (clusters) of an event file stream through,
 * one after the other, in a loop.
 *
 * Port: the original reached the event descriptor through a view of fixed offsets of its own and through a second
 * symbol for the read stage (xglCdPendingReadStage, the address of the descriptor's readStage). Here the file uses the
 * descriptor's real members (main/XenoActorEvent.h). */
#include "common.h"
#include "main/XenoActorEvent.h"
#include "main/xgl_cd.h"
#include "main/xglCdReadRing.h"

/* The header of an event file comes before its clusters, and the ring wraps back to the first cluster. */
#define XEV_CLUSTERS_START ((u32)sizeof(XevHeader))
/* The bytes of a cluster before its data, and the head of a cluster that a first read brings in. */
#define XEV_CLUSTER_HEAD_BYTES ((u32)sizeof(XevCluster))
#define XEV_HEAD_READ_BYTES 0x800
#define XEV_RING_ENTRIES 4

/* The read stage of the ring (XevDesc.readStage). */
#define RING_STAGE_IDLE 0
#define RING_STAGE_HEAD_READ 1
#define RING_STAGE_REQUESTED 2

/* Stores the four buffers of the read ring, one per read slot. */
void x3_xglCdSetReadBuffers(XevCluster *ringSlotZeroBlock, XevCluster *ringSlotOneBlock, XevCluster *ringSlotTwoBlock,
                            XevCluster *ringSlotThreeBlock) {
    x3_gXevDesc.ringEntry[0] = ringSlotZeroBlock;
    x3_gXevDesc.ringEntry[1] = ringSlotOneBlock;
    x3_gXevDesc.ringEntry[2] = ringSlotTwoBlock;
    x3_gXevDesc.ringEntry[3] = ringSlotThreeBlock;
}

/* Sets the read stage to 2, which asks the ring service to issue the next slot read. */
void x3_xglCdQueueSlotRead(void) {
    x3_gXevDesc.readStage = RING_STAGE_REQUESTED;
}

/* Moves to the next read slot (wrapping to 0 after slot 3), reads the first 0x800 bytes of the next cluster into it at
 * readOffset and sets the read stage to 1. */
void x3_xglCdIssueSlotRead(void) {
    u32 nextReadSlotNumber;

    nextReadSlotNumber = x3_gXevDesc.ringReadIndex + 1;
    x3_gXevDesc.ringReadIndex = nextReadSlotNumber;
    if (nextReadSlotNumber >= XEV_RING_ENTRIES) {
        x3_gXevDesc.ringReadIndex = 0;
    }
    x3_xglCdReadFilePart(x3_gXevDesc.pathXev, x3_gXevDesc.ringEntry[x3_gXevDesc.ringReadIndex], CD_READ_ASYNC,
                         x3_xglCdRingReadNoNotify, (int)x3_gXevDesc.readOffset, XEV_HEAD_READ_BYTES);
    x3_gXevDesc.readStage = RING_STAGE_HEAD_READ;
}

/* While a cluster is current, asks for a slot read when the slot after the one read last is not the one the player
 * is in and no read is active. */
void x3_xglCdPollRead(void) {
    u32 nextReadSlotNumber;

    if (!(x3_gXevDesc.cluster != 0)) {
        return;
    }
    nextReadSlotNumber = x3_gXevDesc.ringReadIndex + 1;
    if (nextReadSlotNumber >= XEV_RING_ENTRIES) {
        nextReadSlotNumber = 0;
    }
    if (x3_gXevDesc.ringEntryIndex != nextReadSlotNumber) {
        if (x3_xglCdGetServicePending() == 0) {
            x3_xglCdQueueSlotRead();
        }
    }
}

/* Drives the read ring while the read stage is not 0: stage 2 issues the next slot read. Otherwise, once no read is
 * active, the whole cluster (its data size plus the head) is read at readOffset into the slot whose head came in,
 * readOffset moves past it, and it wraps to the first cluster at the end of the clusters. */
void x3_xglCdServiceSlotRead(void) {
    u32 readRingEnd;
    u32 readPosition;
    XevCluster *finishedReadBlock;

    if (x3_gXevDesc.readStage != RING_STAGE_IDLE) {
        if (x3_gXevDesc.readStage == RING_STAGE_REQUESTED) {
            x3_xglCdIssueSlotRead();
            return;
        }
        if (x3_xglCdGetServicePending() == 0) {
            x3_gXevDesc.readStage = RING_STAGE_IDLE;
            finishedReadBlock = x3_gXevDesc.ringEntry[x3_gXevDesc.ringReadIndex];
            x3_xglCdReadFilePart(x3_gXevDesc.pathXev, finishedReadBlock, CD_READ_ASYNC, x3_xglCdRingReadNoNotify,
                                 (int)x3_gXevDesc.readOffset, finishedReadBlock->dataSize + (int)XEV_CLUSTER_HEAD_BYTES);
            readPosition = (x3_gXevDesc.readOffset + finishedReadBlock->dataSize) + XEV_CLUSTER_HEAD_BYTES;
            x3_gXevDesc.readOffset = readPosition;
            readRingEnd = x3_gXevDesc.eventHeader->clusterBytes + XEV_CLUSTERS_START;
            if (readPosition >= readRingEnd) {
                x3_gXevDesc.readOffset = XEV_CLUSTERS_START;
            }
        }
    }
}
