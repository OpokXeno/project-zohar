#include "common.h"
#include "main/ssd_init.h"
#include "main/nml_packet_add.h"

/* File magic read as a little-endian word: "swdm" in wave bank headers, "seds" in effect data headers. */
#define SSD_WAVE_TAG 0x6d647773
#define SSD_EFFECT_TAG 0x73646573

/* Commands without a table entry below. */
#define RSSD_CMD_SPU_DIRECT_READ 0x1b
#define RSSD_CMD_ADD_EFFECT_DATA 0x60

/*
 * RssdWork is the RSSD RPC and background-wave work area (0x200 bytes). Only
 * the members this TU accesses are modeled; the other bytes stay unmodeled.
 */
struct SsdMemoryBlock;

typedef struct RssdEffectData {
    unsigned int tag;
    unsigned char unmodeled_04[4];
    unsigned int size;
} RssdEffectData;

enum {
    RSSD_CMD_STOP_EFFECT_FILE_ID = 0x7a,
    RSSD_CMD_CHECK_PLAY_EFFECT_ALL = 0x80,
    RSSD_CMD_CHECK_PLAY_EFFECT = 0x81,
    RSSD_CMD_CHECK_PLAY_EFFECT_FILE_ID = 0x82,
    RSSD_CMD_STOP_WAVE = 0x92,
    RSSD_CMD_INIT_SAMPLING = 0xd0,
    RSSD_CMD_DISPOSE_SAMPLING = 0xd1,
    RSSD_CMD_TRANSFER_SAMPLING = 0xd2,
    RSSD_CMD_TRANSFER_SAMPLING_NEXT = 0xd3,
    RSSD_CMD_PLAY_SAMPLING = 0xd4,
    RSSD_CMD_STOP_SAMPLING = 0xd5,
    RSSD_CMD_SET_SAMPLING_PARAM = 0xd6,
    RSSD_CMD_SET_SAMPLING_EFFECT = 0xd7
};

enum {
    RSSD_CMD_SEND_FUNC_PACKET = 0x04,
    RSSD_CMD_DISPOSE_WAVE_BANK = 0x22,
    RSSD_CMD_CHECK_WAVE_DATA = 0x24,
    RSSD_CMD_SET_SEGMENT_ALLOC_MODE = 0x2c,
    RSSD_CMD_RESET_SEGMENT_ALLOC_MODE = 0x2d,
    RSSD_CMD_DISPOSE_EFFECT_DATA = 0x61,
    RSSD_CMD_CHECK_EFFECT_DATA = 0x62,
    RSSD_CMD_PLAY_EFFECT_NORMAL = 0x70,
    RSSD_CMD_PLAY_EFFECT_PARAM = 0x71,
    RSSD_CMD_STOP_EFFECT = 0x79,
    RSSD_CMD_SET_EFFECT_PARAM = 0x7b,
    RSSD_CMD_SET_PLAY_EFFECT_PARAM = 0x7c,
    RSSD_CMD_CONTINUE_ONE_EFFECT = 0x7d,
    RSSD_CMD_FADEOUT_EFFECT = 0x7e,
    RSSD_CMD_FADEOUT_EFFECT_FILE_ID = 0x7f,
    RSSD_CMD_PLAY_WAVE_NORMAL = 0x90,
    RSSD_CMD_PLAY_WAVE_PARAM = 0x91,
    RSSD_CMD_CHECK_SPU_MEMORY = 0x100
};

enum { RSSD_CMD_STOP_ALL_EFFECT = 0x78 };

typedef struct SsdWaveHeader {
    unsigned int tag;
    unsigned char unmodeled_04[4];
    int size;
    unsigned char unmodeled_0c[6];
    unsigned short id;
} SsdWaveHeader;

enum { RSSD_CMD_ADD_WAVE_DATA = 0x20 };

extern void *sceSifGetNextRequest(void *queue);

extern void sceSifExecRequest(void *request);

extern int x1_SsdSpuDmaCompleted(int wait);

extern int printf(const char *format, ...);

/*
 * Sends count 32-byte packets read from packets over SIF RPC (count << 5 bytes).
 * Does nothing when count is 0.
 */
void x1_SsdSendFuncPacket(void *packets, int count) {
    RssdRequest request;

    if (count != 0) {
        request.arg[0].pointer = packets;
        request.arg[1].value = count;
        x1_RssdWork.flags &= ~RSSD_FLAG_SUCCESS;
        x1_RssdCallFunc(RSSD_CMD_SEND_FUNC_PACKET, &request, packets, count << 5);
    }
}

/* Starts a direct read of size bytes into SPU memory at spuPtr. transSize is sent as the first request argument. */
int x1_SsdSpuDirectRead(unsigned char *spuPtr, int transSize, int size) {
    RssdRequest request;

    x1_SsdSpuDmaCompleted(1);
    x1_RssdWork.spu_write_ptr = spuPtr;
    x1_RssdWork.spu_bytes_remaining = size;
    x1_RssdWork.flags = (x1_RssdWork.flags | RSSD_FLAG_SPU_DMA) & ~RSSD_FLAG_SUCCESS;
    x1_RssdWork.wave_chunk_index = 0;
    request.arg[0].value = transSize;
    request.arg[1].value = size;
    if (x1_RssdCallFunc(RSSD_CMD_SPU_DIRECT_READ, &request, 0, 0) < 0) {
        x1_RssdWork.flags &= ~RSSD_FLAG_SPU_DMA;
        printf("Raad spu direct read error !\n");
    }
    return printf("Ssd spu read  SpuPtr=0x%08x  TransSize=0x%0x\n", transSize, size);
}

/*
 * Adds the wave data described by a wave header to SPU memory and returns its
 * wave id, or -1 on error. The first chunk is at most RSSD_TRANSFER_MAX bytes.
 */
int x1_SsdAddWaveData(SsdWaveHeader *data, int size, int wave) {
    /*
     * The request record with plain int argument words: the original's stores
     * do not alias the wave header's id halfword, which RssdRequestWord's
     * halfword view would make them do.
     */
    typedef struct RssdAddWaveRequest {
        int header[4];
        int arg[4];
    } RssdAddWaveRequest;
    RssdAddWaveRequest request;
    int chunk;
    int id;

    x1_SsdSpuDmaCompleted(1);
    if (data->tag != SSD_WAVE_TAG) {
        printf("Rssd add wave data  data error !\n");
        return -1;
    }
    if (size <= 0) {
        size = data->size;
    } else {
        size = data->size < size ? data->size : size;
    }
    id = data->id;
    chunk = size > RSSD_TRANSFER_MAX ? RSSD_TRANSFER_MAX : size;
    request.arg[0] = (int)data;
    request.arg[2] = wave;
    x1_RssdWork.spu_bytes_remaining = size - chunk;
    x1_RssdWork.spu_write_ptr = (unsigned char *)data + chunk;
    x1_RssdWork.flags |= RSSD_FLAG_SUCCESS | RSSD_FLAG_SPU_DMA;
    x1_RssdWork.wave_id = id;
    request.arg[1] = chunk;
    x1_RssdWork.wave_chunk_index = 0;
    if (x1_RssdCallFunc(RSSD_CMD_ADD_WAVE_DATA, (RssdRequest *)&request, data, chunk) < 0) {
        x1_RssdWork.flags &= ~RSSD_FLAG_SPU_DMA;
        printf("Raad add wave data !\n");
        return -1;
    }
    return id;
}

/*
 * Waits for the previous SPU DMA transfer to complete (SsdSpuDmaCompleted,
 * wait = 1), then sends size bytes of data as the next chunk of streaming
 * wave data for wave. Always returns 0.
 */
int x1_SsdNextWaveData(void *data, int size, int wave) {
    RssdRequest request;

    x1_SsdSpuDmaCompleted(1);
    request.arg[0].pointer = data;
    request.arg[1].value = size;
    request.arg[2].value = wave;
    x1_RssdWork.flags |= RSSD_FLAG_SUCCESS | RSSD_FLAG_SPU_DMA;
    x1_RssdCallFunc(RSSD_CMD_NEXT_WAVE_DATA, &request, data, size);
    return 0;
}

int x1_SsdSetSegmentAllocMode(int segment, int mode) {
    RssdRequest request;

    request.arg[0].value = segment;
    request.arg[1].value = mode;
    x1_RssdWork.flags |= RSSD_FLAG_SUCCESS;
    x1_RssdCallFunc(RSSD_CMD_SET_SEGMENT_ALLOC_MODE, &request, 0, 0);
    return 0;
}

int x1_SsdResetSegmentAllocMode(int segment) {
    RssdRequest request;

    request.arg[0].value = segment;
    x1_RssdWork.flags |= RSSD_FLAG_SUCCESS;
    x1_RssdCallFunc(RSSD_CMD_RESET_SEGMENT_ALLOC_MODE, &request, 0, 0);
    return 0;
}

void x1_SsdDisposeWaveBank(int wave_bank) {
    RssdRequest request;

    request.arg[0].value = wave_bank;
    x1_RssdWork.flags &= ~RSSD_FLAG_SUCCESS;
    x1_RssdCallFunc(RSSD_CMD_DISPOSE_WAVE_BANK, &request, 0, 0);
}

int x1_SsdCheckWaveData(int wave) {
    RssdRequest request;

    request.arg[0].value = wave;
    x1_RssdWork.flags |= RSSD_FLAG_SUCCESS;
    x1_RssdCallFunc(RSSD_CMD_CHECK_WAVE_DATA, &request, 0, 0);
    return 0;
}

/*
 * Returns the SPU DMA busy bit of RssdWork. With wait set, processes pending
 * SIF requests until the bit clears.
 */
int x1_SsdSpuDmaCompleted(int wait) {
    int busy = (x1_RssdWork.flags >> RSSD_FLAG_SPU_DMA_SHIFT) & 1;

    if (wait) {
        while (busy) {
            void *request;

            while ((request = sceSifGetNextRequest(x1_RssdWork.rpc_queue)) != 0) {
                sceSifExecRequest(request);
            }
            busy = (x1_RssdWork.flags >> RSSD_FLAG_SPU_DMA_SHIFT) & 1;
        }
    }
    return busy;
}

/* Sends value (an SPU memory size or address) to RSSD as a memory check request. */
void x1_SsdCheckSpuMemory(int value) {
    RssdRequest request;

    request.arg[0].value = value;
    x1_RssdWork.flags &= ~RSSD_FLAG_SUCCESS;
    x1_RssdCallFunc(RSSD_CMD_CHECK_SPU_MEMORY, &request, 0, 0);
}

/* Adds the effect data described by an effect header and returns the response value, or -1 when the tag is wrong. */
int x1_SsdAddEffectData(RssdEffectData *effectData, int unused) {
    RssdRequest request;
    int size;

    if (effectData->tag != SSD_EFFECT_TAG) {
        printf("Rssd effect data error !\n", unused, effectData);
        return -1;
    }

    size = effectData->size;
    request.arg[0].pointer = effectData;
    x1_RssdWork.flags |= RSSD_FLAG_SUCCESS;
    x1_RssdCallFunc(RSSD_CMD_ADD_EFFECT_DATA, &request, effectData, size);
    return x1_RssdWork.response.value;
}

void x1_SsdDisposeEffectData(int effect_bank) {
    RssdRequest request;

    request.arg[0].value = effect_bank;
    x1_RssdWork.flags &= ~RSSD_FLAG_SUCCESS;
    x1_RssdCallFunc(RSSD_CMD_DISPOSE_EFFECT_DATA, &request, 0, 0);
}

int x1_SsdCheckEffectData(int effect_bank) {
    RssdRequest request;

    request.arg[0].value = effect_bank;
    x1_RssdWork.flags |= RSSD_FLAG_SUCCESS;
    x1_RssdCallFunc(RSSD_CMD_CHECK_EFFECT_DATA, &request, 0, 0);
    return 0;
}

void x1_SsdPlayEffectNormal(int effect_id, int source_id) {
    RssdRequest request;

    request.arg[0].value = effect_id;
    request.arg[1].value = source_id;
    x1_RssdWork.flags &= ~RSSD_FLAG_SUCCESS;
    x1_RssdCallFunc(RSSD_CMD_PLAY_EFFECT_NORMAL, &request, 0, 0);
}

void x1_SsdPlayEffectParam(int effect_id, int source_id, int volume, int pan) {
    RssdRequest request;

    request.arg[0].value = effect_id;
    request.arg[1].value = source_id;
    request.arg[2].value = volume;
    request.arg[3].value = pan;
    x1_RssdWork.flags &= ~RSSD_FLAG_SUCCESS;
    x1_RssdCallFunc(RSSD_CMD_PLAY_EFFECT_PARAM, &request, 0, 0);
}

void x1_SsdSetPlayEffectParam(int effect_id, int source_id, int volume, int pan) {
    RssdRequest request;

    request.arg[0].value = effect_id;
    request.arg[1].value = source_id;
    request.arg[2].value = volume;
    request.arg[3].value = pan;
    x1_RssdWork.flags &= ~RSSD_FLAG_SUCCESS;
    x1_RssdCallFunc(RSSD_CMD_SET_PLAY_EFFECT_PARAM, &request, 0, 0);
}

void x1_SsdSetEffectParam(int effect_id, int source_id, int volume, int pan) {
    RssdRequest request;

    request.arg[0].value = effect_id;
    request.arg[1].value = source_id;
    request.arg[2].value = volume;
    request.arg[3].value = pan;
    x1_RssdWork.flags &= ~RSSD_FLAG_SUCCESS;
    x1_RssdCallFunc(RSSD_CMD_SET_EFFECT_PARAM, &request, 0, 0);
}

void x1_SsdStopAllEffect(void) {
    x1_RssdWork.flags &= ~RSSD_FLAG_SUCCESS;
    x1_RssdCallFunc(RSSD_CMD_STOP_ALL_EFFECT, 0, 0, 0);
}

void x1_SsdStopEffect(int effect_id, int source_id) {
    RssdRequest request;

    request.arg[0].value = effect_id;
    request.arg[1].value = source_id;
    x1_RssdWork.flags &= ~RSSD_FLAG_SUCCESS;
    x1_RssdCallFunc(RSSD_CMD_STOP_EFFECT, &request, 0, 0);
}

void x1_SsdContinueOneEffect(int effect_id, int source_id) {
    RssdRequest request;

    request.arg[0].value = effect_id;
    request.arg[1].value = source_id;
    x1_RssdWork.flags &= ~RSSD_FLAG_SUCCESS;
    x1_RssdCallFunc(RSSD_CMD_CONTINUE_ONE_EFFECT, &request, 0, 0);
}

void x1_SsdFadeoutEffect(int effect_id, int source_id, int fade_time) {
    RssdRequest request;

    request.arg[0].value = effect_id;
    request.arg[1].value = source_id;
    request.arg[2].value = fade_time;
    x1_RssdWork.flags &= ~RSSD_FLAG_SUCCESS;
    x1_RssdCallFunc(RSSD_CMD_FADEOUT_EFFECT, &request, 0, 0);
}

void x1_SsdFadeoutEffectFileID(int file_id, int fade_time) {
    RssdRequest request;

    request.arg[0].value = file_id;
    request.arg[1].value = fade_time;
    x1_RssdWork.flags &= ~RSSD_FLAG_SUCCESS;
    x1_RssdCallFunc(RSSD_CMD_FADEOUT_EFFECT_FILE_ID, &request, 0, 0);
}

void x1_SsdPlayWaveNormal(int wave, int source) {
    RssdRequest request;

    request.arg[0].value = wave;
    request.arg[1].value = source;
    x1_RssdWork.flags &= ~RSSD_FLAG_SUCCESS;
    x1_RssdCallFunc(RSSD_CMD_PLAY_WAVE_NORMAL, &request, 0, 0);
}

void x1_SsdPlayWaveParam(int wave, int source, int volume, int pan) {
    RssdRequest request;

    request.arg[0].value = wave;
    request.arg[1].value = source;
    request.arg[2].value = volume;
    request.arg[3].value = pan;
    x1_RssdWork.flags &= ~RSSD_FLAG_SUCCESS;
    x1_RssdCallFunc(RSSD_CMD_PLAY_WAVE_PARAM, &request, 0, 0);
}

void x1_SsdStopWave(int wave, int source) {
    RssdRequest request;

    request.arg[0].value = wave;
    request.arg[1].value = source;
    x1_RssdWork.flags &= ~RSSD_FLAG_SUCCESS;
    x1_RssdCallFunc(RSSD_CMD_STOP_WAVE, &request, 0, 0);
}

void x1_SsdStopEffectFileID(int file_id) {
    RssdRequest request;

    request.arg[0].value = file_id;
    x1_RssdWork.flags &= ~RSSD_FLAG_SUCCESS;
    x1_RssdCallFunc(RSSD_CMD_STOP_EFFECT_FILE_ID, &request, 0, 0);
}

int x1_SsdCheckPlayEffectAll(void) {
    RssdRequest request;

    x1_RssdWork.flags |= RSSD_FLAG_SUCCESS;
    x1_RssdCallFunc(RSSD_CMD_CHECK_PLAY_EFFECT_ALL, &request, 0, 0);
    return 0;
}

int x1_SsdCheckPlayEffect(int effect_id, int source_id) {
    RssdRequest request;

    request.arg[0].value = effect_id;
    request.arg[1].value = source_id;
    x1_RssdWork.flags |= RSSD_FLAG_SUCCESS;
    x1_RssdCallFunc(RSSD_CMD_CHECK_PLAY_EFFECT, &request, 0, 0);
    return 0;
}

int x1_SsdCheckPlayEffectFileID(int file_id) {
    RssdRequest request;

    request.arg[0].value = file_id;
    x1_RssdWork.flags |= RSSD_FLAG_SUCCESS;
    x1_RssdCallFunc(RSSD_CMD_CHECK_PLAY_EFFECT_FILE_ID, &request, 0, 0);
    return 0;
}

void x1_SsdInitSampling(int voiceCount, int workValue, int workSize) {
    RssdRequest request;

    request.arg[0].value = voiceCount;
    request.arg[1].value = workValue;
    request.arg[2].value = workSize;
    x1_RssdWork.flags &= ~RSSD_FLAG_SUCCESS;
    x1_RssdCallFunc(RSSD_CMD_INIT_SAMPLING, &request, 0, 0);
}

void x1_SsdDisposeSampling(void) {
    RssdRequest request;

    x1_RssdWork.flags &= ~RSSD_FLAG_SUCCESS;
    x1_RssdCallFunc(RSSD_CMD_DISPOSE_SAMPLING, &request, 0, 0);
}

void x1_SsdSetSampleDmaCallback(void *callback, void *arg) {
    x1_RssdWork.sample_dma_callback = callback;
    x1_RssdWork.sample_dma_callback_arg = arg;
}

void x1_SsdSetSampleKeyoffCallback(void *callback, void *arg) {
    x1_RssdWork.sample_keyoff_callback = callback;
    x1_RssdWork.sample_keyoff_callback_arg = arg;
}

void x1_SsdTransferSampling(int voice, void *data, int size) {
    RssdRequest request;

    request.arg[0].value = voice;
    request.arg[1].pointer = data;
    request.arg[2].value = size;
    x1_RssdWork.flags &= ~RSSD_FLAG_SUCCESS;
    x1_RssdCallFunc(RSSD_CMD_TRANSFER_SAMPLING, &request, data, size);
}

void x1_SsdTransferSamplingNext(void *data, int size) {
    RssdRequest request;

    request.arg[0].pointer = data;
    request.arg[1].value = size;
    x1_RssdWork.flags &= ~RSSD_FLAG_SUCCESS;
    x1_RssdCallFunc(RSSD_CMD_TRANSFER_SAMPLING_NEXT, &request, data, size);
}

void x1_SsdPlaySampling(int voice, int pitch, int volume, int pan) {
    RssdRequest request;

    request.arg[0].value = voice;
    request.arg[1].value = pitch;
    request.arg[2].value = volume;
    request.arg[3].value = pan;
    x1_RssdWork.flags &= ~RSSD_FLAG_SUCCESS;
    x1_RssdCallFunc(RSSD_CMD_PLAY_SAMPLING, &request, 0, 0);
}

void x1_SsdStopSampling(int voice) {
    RssdRequest request;

    request.arg[0].value = voice;
    x1_RssdWork.flags &= ~RSSD_FLAG_SUCCESS;
    x1_RssdCallFunc(RSSD_CMD_STOP_SAMPLING, &request, 0, 0);
}

void x1_SsdSetSamplingParam(int voice, int pitch, int volume, int pan) {
    RssdRequest request;

    request.arg[0].value = voice;
    request.arg[1].value = pitch;
    request.arg[2].value = volume;
    request.arg[3].value = pan;
    x1_RssdWork.flags &= ~RSSD_FLAG_SUCCESS;
    x1_RssdCallFunc(RSSD_CMD_SET_SAMPLING_PARAM, &request, 0, 0);
}

void x1_SsdSetSamplingEffect(int voice, int effectFlag1, int effectFlag2) {
    RssdRequest request;

    request.arg[0].value = voice;
    request.arg[1].value = effectFlag1;
    request.arg[2].value = effectFlag2;
    x1_RssdWork.flags &= ~RSSD_FLAG_SUCCESS;
    x1_RssdCallFunc(RSSD_CMD_SET_SAMPLING_EFFECT, &request, 0, 0);
}

int x1_RssdRequestCall(int command) {
    return x1_RssdCallFunc(command, 0, 0, 0);
}
