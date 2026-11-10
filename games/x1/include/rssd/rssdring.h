#ifndef RSSD_RSSDRING_H
#define RSSD_RSSDRING_H

/* Ring of fixed-size blocks: a 16-byte ring header, then capacity slots of a
 * 16-byte slot header followed by blockSize bytes of data. */
#define RING_HEADER_SIZE 16
#define RING_SLOT_HEADER_SIZE 16

typedef struct RingBuffer {
    signed char capacity;
    unsigned char count;
    signed char input;
    signed char output;
    int blockSize;
} RingBuffer;

/* Functions and data used by other translation units. */
extern RingBuffer *x1_InitRingBuffer(int blockSize, int capacity);
extern void x1_DisposeRingBuffer(RingBuffer *ring);
extern void *x1_GetRingInBufferPtr(RingBuffer *ring);
extern void x1_IncRingInBufferPtr(RingBuffer *ring, int size);
extern int x1_InRingBuffer(RingBuffer *ring, const void *source, int size);
extern void *x1_OutRingBuffer(RingBuffer *ring, int *size);
extern void x1_ClearRingBuffer(RingBuffer *ring);

#endif
