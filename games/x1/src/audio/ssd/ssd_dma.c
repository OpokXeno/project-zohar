#include "ssd/ssd_dma.h"
#include "ssd/ssd_err.h"
#include "ssd/ssd_init.h"
#include "ssd/ssd_mem.h"

void x1_SsdResetDmaManager(void);
void x1_SsdDmaStartBuffer(SsdGlobalWork *work);
SsdDmaBuffer *x1_SsdGetDmaQueueBuffer(SsdGlobalWork *work);
void x1_SsdDmaStartTransfer(SsdGlobalWork *work, unsigned int spu_address, void *memory, unsigned int size,
                            SsdDmaCallback callback, void *argument, int operation);

void x1_SsdInitDmaManager(void) {
    x1_SsdWork.dma_buffers = x1_SsdNewPtr(SSD_DMA_BUFFER_COUNT * sizeof(SsdDmaBuffer));
    x1_SsdResetDmaManager();
}
void x1_SsdSetPcmStreamCallback(SsdDmaCallback callback) {
    x1_SsdWork.pcm_callback = callback;
}
void x1_SsdSetVagStreamCallback(SsdDmaCallback callback) {
    x1_SsdWork.vag_callback = callback;
}
void x1_SsdSetIrqCallback(SsdDmaCallback callback) {
    x1_SsdWork.irq_callback = callback;
}
void x1_SsdSpuDmaWrite(unsigned int spu_address, void *memory, unsigned int size, SsdDmaCallback callback,
                       void *argument) {
    x1_SsdDmaStartTransfer(&x1_SsdWork, spu_address, memory, size, callback, argument, SSD_DMA_OP_WRITE);
}
void x1_SsdSpuDmaRead(unsigned int spu_address, void *memory, unsigned int size, SsdDmaCallback callback,
                      void *argument) {
    x1_SsdDmaStartTransfer(&x1_SsdWork, spu_address, memory, size, callback, argument, SSD_DMA_OP_READ);
}
/*
 * Transfers size bytes between memory and the sound memory. The original queued the
 * transfer for a DMA channel and an interrupt finished it later. Here the data is copied
 * at once: the transfer is complete, and its callback has run, when this function returns.
 * The queue is kept, because a callback may start another transfer: that one waits in the
 * queue until the callback returns, which is the order the original had.
 */
void x1_SsdDmaStartTransfer(SsdGlobalWork *work, unsigned int spu_address, void *memory, unsigned int size,
                            SsdDmaCallback callback, void *argument, int operation) {
    SsdDmaBuffer *buffer;
    SsdDmaBuffer *tail;
    x1_sound_hw_lock();
    buffer = x1_SsdGetDmaQueueBuffer(work);
    if (!buffer) {
        x1_SsdSeqErrorProc(SSD_ERROR_DMA_QUEUE_FULL, x1_SsdPtrToOffset(memory));
        x1_sound_hw_unlock();
        return;
    }
    buffer->operation = operation & 15;
    buffer->progress = 0;
    buffer->memory = memory;
    buffer->spu_address = spu_address;
    buffer->size = size;
    buffer->callback = callback;
    /* The original did not store argument either: a callback receives the slot's cleared word. */
    buffer->next = 0;
    if (!work->dma_queue) {
        work->dma_queue = buffer;
        x1_SsdDmaStartBuffer(work);
    } else {
        tail = work->dma_queue;
        while (tail->next)
            tail = tail->next;
        tail->next = buffer;
    }
    x1_sound_hw_unlock();
}
/* Returns the operation of the queued transfer, or 0 when the queue is empty. The original waited here for the
 * running transfer when bit 0 of wait was set. A transfer is complete when it returns, so there is nothing to wait
 * for. */
int x1_ssd_SsdSpuDmaCompleted(int wait) {
    if (x1_SsdWork.dma_queue != 0) {
        return x1_SsdWork.dma_queue->operation;
    }
    return 0;
}
/* Returns the first DMA buffer that is not in use, or 0 when all are in use. */
SsdDmaBuffer *x1_SsdGetDmaQueueBuffer(SsdGlobalWork *work) {
    SsdDmaBuffer *buffer = work->dma_buffers;
    int i;
    for (i = 0; i < SSD_DMA_BUFFER_LIMIT; i++, buffer++) {
        if (!buffer->operation)
            return buffer;
    }
    return 0;
}
/* Completion of a wave transfer: runs its callback and starts the next queued transfer. */
int x1_SsdWaveTransferInterruptProcess(int channel, void *argument) {
    SsdGlobalWork *work = argument;
    SsdDmaBuffer *buffer;
    work->wave_interrupt_count++;
    work->flags |= SSD_FLAG_IN_TRANSFER_INTR;
    buffer = work->dma_queue;
    if (buffer) {
        if (buffer->callback)
            buffer->callback(SSD_DMA_RESULT_DONE, buffer->callback_argument);
        buffer->operation = 0;
        work->flags &= ~SSD_FLAG_DMA_BUSY;
        work->dma_queue = buffer->next;
        if (work->dma_queue)
            x1_SsdDmaStartBuffer(work);
    }
    work->flags &= ~SSD_FLAG_IN_TRANSFER_INTR;
    return 0;
}
/* Completion of a stream transfer: calls the PCM callback with the channel. */
int x1_SsdStreamInterruptProcess(int channel, void *argument) {
    SsdGlobalWork *work = argument;
    work->stream_interrupt_count++;
    work->flags |= SSD_FLAG_IN_TRANSFER_INTR;
    if (work->pcm_callback)
        work->pcm_callback(channel, work->pcm_argument);
    work->flags &= ~SSD_FLAG_IN_TRANSFER_INTR;
    return 0;
}
/* Copies the head of the queue to or from the sound memory and completes it. */
void x1_SsdDmaStartBuffer(SsdGlobalWork *work) {
    SsdDmaBuffer *buffer = work->dma_queue;
    work->flags |= SSD_FLAG_DMA_BUSY;
    switch (buffer->operation) {
    case SSD_DMA_OP_NONE: break;
    case SSD_DMA_OP_WRITE: x1_sound_hw_write(buffer->spu_address, buffer->memory, buffer->size); break;
    case SSD_DMA_OP_READ: x1_sound_hw_read(buffer->spu_address, buffer->memory, buffer->size); break;
    }
    x1_SsdWaveTransferInterruptProcess(0, work);
}
/* Handler of the interrupt at a sound memory address: calls the IRQ callback with the channel minus one. */
int x1_SsdIrqInterruptProcess(int channel, void *argument) {
    SsdGlobalWork *work = argument;
    channel--;
    work->flags |= SSD_FLAG_IN_IRQ_INTR;
    work->irq_interrupt_count++;
    if (work->irq_callback)
        work->irq_callback(channel, work->irq_argument);
    work->flags &= ~SSD_FLAG_IN_IRQ_INTR;
    return 0;
}
/* Clears every DMA buffer, empties the queue and clears the busy flag. */
void x1_SsdResetDmaManager(void) {
    SsdDmaBuffer *buffer = x1_SsdWork.dma_buffers;
    int i;
    for (i = SSD_DMA_BUFFER_COUNT - 1; i >= 0; i--, buffer++)
        buffer->operation = 0;
    x1_SsdWork.dma_queue = 0;
    x1_SsdWork.flags &= ~SSD_FLAG_DMA_BUSY;
}
