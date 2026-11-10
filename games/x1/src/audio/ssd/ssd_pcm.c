#include "ssd/ssd_pcm.h"
#include "ssd/ssd_dma.h"
#include "ssd/ssd_init.h"
#include "ssd/ssd_mem.h"

/* AutoDMA stream data is interleaved in 512-byte runs per channel. */
#define SSD_PCM_INTERLEAVE_BYTES 512
#define SSD_PCM_BLOCK_BYTES 1024

typedef struct SsdPcmStreamState {
    unsigned char flags;
    unsigned char playing;
    unsigned char transfer_busy;
    unsigned char reset_control;
    unsigned char active_buffer;
    unsigned char dma_channel;
    void *buffers[2];
    int buffer_bytes;
    void (*fill_callback)(void *context);
    void *callback_context;
    SsdRamp volume;
    SsdProc process;
} SsdPcmStreamState;

SsdPcmStreamState x1_SsdPcmStrWork;

void x1_SsdPcmStreamVolumeFadeProc(SsdGlobalWork *work, void *context);
void x1_SsdPcmStreamCallback(int result, void *argument);
void x1_SsdStreamMonoCopyMemory(unsigned char *destination, const void *source_buffer, int bytes);
void x1_SsdStreamClearMemory(void *buffer, int bytes);

/*
 * Sets up the PCM stream with two buffer halves of buffer_bytes each, from one
 * allocation. The fill callback runs on each DMA transfer completion while playing.
 */
void x1_ssd_SsdInitPcmStream(int buffer_bytes, void (*callback)(void *), void *context) {
    x1_SsdPcmStrWork.flags = SSD_STREAM_FLAG_OPEN;
    x1_SsdPcmStrWork.playing = SSD_STREAM_STOPPED;
    x1_SsdPcmStrWork.transfer_busy = 0;
    x1_SsdPcmStrWork.reset_control = 0;
    x1_SsdPcmStrWork.active_buffer = 0;
    x1_SsdPcmStrWork.dma_channel = 1;
    CpuDisableIntr();
    x1_SsdPcmStrWork.buffers[0] = x1_SsdNewPtr(buffer_bytes * 2);
    CpuEnableIntr();
    if (!x1_SsdPcmStrWork.buffers[0]) {
        printf("Ssd lack of memory  pcm stream dma buffer !  Alloc=%x  Free=%x\n", buffer_bytes * 2,
               x1_ssd_SsdGetMemoryFreeSize());
    } else {
        unsigned char *buffer = x1_SsdPcmStrWork.buffers[0];
        x1_SsdPcmStrWork.buffers[1] = buffer + buffer_bytes;
        x1_SsdPcmStrWork.buffer_bytes = buffer_bytes;
        x1_SsdPcmStrWork.fill_callback = callback;
        x1_SsdPcmStrWork.callback_context = context;
        x1_ssd_SsdSetPcmStreamVolume(0, 0);
        CpuDisableIntr();
        x1_SsdSetPcmStreamCallback(x1_SsdPcmStreamCallback);
        sceSdSetTransIntrHandler(x1_SsdPcmStrWork.dma_channel, x1_SsdStreamInterruptProcess, &x1_SsdWork);
        x1_SsdLinkProc(&x1_SsdPcmStrWork.process, x1_SsdPcmStreamVolumeFadeProc, &x1_SsdPcmStrWork);
        CpuEnableIntr();
    }
}

/* Stops playback, detaches the DMA and callback hooks, and frees the buffer. */
void x1_ssd_SsdDisposePcmStream(void) {
    if (x1_SsdPcmStrWork.playing == SSD_STREAM_PLAYING)
        x1_ssd_SsdStopPcmStream(0);
    sceSdSetParam(x1_SsdPcmStrWork.dma_channel | SD_P_BVOLL, 0);
    sceSdSetParam(x1_SsdPcmStrWork.dma_channel | SD_P_BVOLR, 0);
    CpuDisableIntr();
    x1_SsdUnlinkProc(&x1_SsdPcmStrWork.process);
    sceSdSetTransIntrHandler(x1_SsdPcmStrWork.dma_channel, 0, 0);
    x1_SsdSetPcmStreamCallback(0);
    CpuEnableIntr();
    if (x1_SsdPcmStrWork.buffers[0]) {
        x1_SsdDisposePtr(x1_SsdPcmStrWork.buffers[0]);
        x1_SsdPcmStrWork.buffers[0] = 0;
    }
    x1_SsdPcmStrWork.flags = 0;
}

/* Clears the suspended flag and restarts the looped DMA transfer while playing. */
void x1_SsdResumePcmStream(void) {
    if (x1_SsdPcmStrWork.playing == SSD_STREAM_PLAYING) {
        x1_SsdPcmStrWork.transfer_busy = 1;
        CpuDisableIntr();
        x1_SsdPcmStrWork.flags &= ~SSD_STREAM_FLAG_SUSPENDED;
        sceSdBlockTrans(x1_SsdPcmStrWork.dma_channel, SD_BLOCK_LOOP, x1_SsdPcmStrWork.buffers[0],
                        x1_SsdPcmStrWork.buffer_bytes * 2);
        CpuEnableIntr();
        x1_SsdPcmStrWork.transfer_busy = 0;
    }
}

/* Stops the DMA transfer and marks the stream suspended while playing. */
void x1_SsdSuspendPcmStream(void) {
    if (x1_SsdPcmStrWork.playing == SSD_STREAM_PLAYING) {
        x1_SsdPcmStrWork.transfer_busy = 1;
        CpuDisableIntr();
        x1_SsdPcmStrWork.flags |= SSD_STREAM_FLAG_SUSPENDED;
        sceSdBlockTrans(x1_SsdPcmStrWork.dma_channel, SD_TRANS_MODE_STOP, 0, 0);
        CpuEnableIntr();
        x1_SsdPcmStrWork.transfer_busy = 0;
    }
}

/*
 * Starts playback at volume, ramped over duration. When the stream was not
 * playing, its buffer is cleared and the looped DMA transfer is restarted.
 */
void x1_ssd_SsdPlayPcmStream(int volume, int duration) {
    x1_SsdPcmStrWork.volume.remaining = 0;
    if (x1_SsdPcmStrWork.playing != SSD_STREAM_PLAYING) {
        x1_SsdStreamClearMemory(x1_SsdPcmStrWork.buffers[0], x1_SsdPcmStrWork.buffer_bytes * 2);
        x1_SsdPcmStrWork.transfer_busy = 1;
        x1_SsdPcmStrWork.volume.current.value = 0;
        sceSdSetParam(x1_SsdPcmStrWork.dma_channel | SD_P_BVOLL, 0);
        sceSdSetParam(x1_SsdPcmStrWork.dma_channel | SD_P_BVOLR, 0);
        CpuDisableIntr();
        sceSdBlockTrans(x1_SsdPcmStrWork.dma_channel, SD_BLOCK_LOOP, x1_SsdPcmStrWork.buffers[0],
                        x1_SsdPcmStrWork.buffer_bytes * 2);
        CpuEnableIntr();
        x1_SsdPcmStrWork.transfer_busy = 0;
    }
    x1_ssd_SsdSetPcmStreamVolume(volume, duration);
    x1_SsdPcmStrWork.playing = SSD_STREAM_PLAYING;
}

/*
 * Ramps the volume to zero over duration. With duration 0 the DMA transfer is
 * also stopped when the stream is playing.
 */
void x1_ssd_SsdStopPcmStream(int duration) {
    x1_ssd_SsdSetPcmStreamVolume(0, duration);
    if (!duration) {
        CpuDisableIntr();
        if (x1_SsdPcmStrWork.playing == SSD_STREAM_PLAYING) {
            x1_SsdPcmStrWork.transfer_busy = 1;
            x1_SsdPcmStrWork.playing = SSD_STREAM_STOPPED;
            sceSdBlockTrans(x1_SsdPcmStrWork.dma_channel, SD_TRANS_MODE_STOP, 0, 0);
            x1_SsdPcmStrWork.transfer_busy = 0;
        }
        CpuEnableIntr();
    }
}

int x1_ssd_SsdGetPcmStreamStatus(void) {
    return x1_SsdPcmStrWork.playing;
}

/*
 * Copies source (silence when null) into the buffer half the DMA is not reading.
 * Mono expansion is used when output_mode is 0.
 */
void x1_ssd_SsdSetPcmStreamData(const void *source) {
    int active;
    void *destination;
    int bytes;
    active = sceSdBlockTransStatus(x1_SsdPcmStrWork.dma_channel, 0) >> 24;
    x1_SsdPcmStrWork.active_buffer = active;
    destination = x1_SsdPcmStrWork.buffers[active ^ 1];
    bytes = x1_SsdPcmStrWork.buffer_bytes;
    if (source) {
        if (!x1_SsdWork.output_mode)
            x1_SsdStreamMonoCopyMemory(destination, source, bytes);
        else
            x1_SsdStreamCopyMemory(destination, source, bytes);
    } else {
        x1_SsdStreamClearMemory(destination, bytes);
    }
}

/* Sets the volume at once when duration is 0, otherwise ramps to it over duration. */
void x1_ssd_SsdSetPcmStreamVolume(int volume, int duration) {
    int target = volume << 16;
    if (!duration) {
        int level;
        x1_SsdPcmStrWork.volume.current.value = target;
        target >>= 16;
        target = target * target * 2;
        level = target;
        sceSdSetParam(x1_SsdPcmStrWork.dma_channel | SD_P_BVOLL, level);
        sceSdSetParam(x1_SsdPcmStrWork.dma_channel | SD_P_BVOLR, level);
    } else {
        int difference = target - x1_SsdPcmStrWork.volume.current.value;
        x1_SsdPcmStrWork.volume.step = difference / duration;
    }
    /* In the immediate path, target holds the squared amplitude when it is stored below. */
    x1_SsdPcmStrWork.volume.target = target;
    x1_SsdPcmStrWork.volume.remaining = duration;
}

/* Per-frame proc: advances the volume ramp and writes its squared level to both channels. */
void x1_SsdPcmStreamVolumeFadeProc(SsdGlobalWork *work, void *context) {
    SsdPcmStreamState *stream = context;
    int volume;
    int level;

    if (stream->volume.remaining) {
        x1_SsdCalculateModulate(&stream->volume);
        volume = stream->volume.current.value;
        level = volume >> 16;
        level = (level * level) << 1;
        sceSdSetParam(stream->dma_channel | SD_P_BVOLL, level);
        sceSdSetParam(stream->dma_channel | SD_P_BVOLR, level);
        /*
         * Always false: (volume << 16) has no low bits set. The original keeps
         * the raw volume word live in a callee-saved register across both SDK
         * writes with no visible later use; this guard reproduces that lifetime.
         * Combine folds it and the dead store is deleted after register
         * allocation, so it emits no code.
         */
        if ((volume << 16) & 0xffff) {
            stream->volume.current.value = volume;
        }
    }
}

/* DMA completion callback: calls the fill callback while the stream plays and is not suspended. */
void x1_SsdPcmStreamCallback(int result, void *argument) {
    if (x1_SsdPcmStrWork.flags & SSD_STREAM_FLAG_SUSPENDED)
        return;
    if (x1_SsdPcmStrWork.playing != SSD_STREAM_PLAYING)
        return;
    if (x1_SsdPcmStrWork.fill_callback)
        x1_SsdPcmStrWork.fill_callback(x1_SsdPcmStrWork.callback_context);
}

/* Writes each 1024-byte source block to destination as two copies of its first 512 bytes. */
void x1_SsdStreamMonoCopyMemory(unsigned char *destination, const void *source_buffer, int bytes) {
    const unsigned char *source = source_buffer;
    int block;
    for (block = 0; block < bytes / SSD_PCM_BLOCK_BYTES; block++) {
        x1_SsdStreamCopyMemory(destination, source, SSD_PCM_INTERLEAVE_BYTES);
        destination += SSD_PCM_INTERLEAVE_BYTES;
        x1_SsdStreamCopyMemory(destination, source, SSD_PCM_INTERLEAVE_BYTES);
        destination += SSD_PCM_INTERLEAVE_BYTES;
        source += SSD_PCM_BLOCK_BYTES;
    }
}

/* Copies bytes from source to destination 16 bytes at a time. */
void x1_SsdStreamCopyMemory(void *destination_buffer, const void *source_buffer, int bytes) {
    unsigned int *destination = destination_buffer;
    const unsigned int *source = source_buffer;
    while (bytes > 0) {
        unsigned int first;
        unsigned int second;
        unsigned int third;
        unsigned int fourth;
        bytes -= 16;
        first = source[0];
        second = source[1];
        third = source[2];
        fourth = source[3];
        destination[0] = first;
        destination[1] = second;
        destination[2] = third;
        destination[3] = fourth;
        source += 4;
        destination += 4;
    }
}

/* Zeroes bytes of buffer 16 bytes at a time. */
void x1_SsdStreamClearMemory(void *buffer, int bytes) {
    unsigned int *destination = buffer;
    while (bytes > 0) {
        bytes -= 16;
        destination[3] = 0;
        destination[2] = 0;
        destination[1] = 0;
        destination[0] = 0;
        destination += 4;
    }
}
