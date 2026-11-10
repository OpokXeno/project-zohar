#include "common.h"
#include "main/ssd_init.h"
#include "main/ssd_1.h"
#include "ssd/ssd_err.h"
#include "ssd/ssd_mem.h"
#include "ssd/ssd_sec.h"
#include "ssd/ssd_smpl.h"
#include "ssd/ssd_wave.h"

/* File magic read as a little-endian word: "swdm" in wave bank headers, "seds" in effect data headers. */
#define SSD_WAVE_TAG 0x6d647773
#define SSD_EFFECT_TAG 0x73646573

typedef struct RssdEffectData {
    unsigned int tag;
    unsigned char unmodeled_04[4];
    unsigned int size;
} RssdEffectData;

typedef struct SsdWaveHeader {
    unsigned int tag;
    unsigned char unmodeled_04[4];
    int size;
    unsigned char unmodeled_0c[6];
    unsigned short id;
} SsdWaveHeader;

/* Defined in the driver's ssd_dbg.c. No driver header declares it. */
int x1_ssd_SsdCheckSpuMemory(int verbose);

/* The result of the last piece of a wave transfer, as the driver reports it. */
static int WaveTransferResult;

static RssdSampleDmaCallback *SampleDmaCallback;
static void *SampleDmaCallbackArg;
static RssdSampleKeyoffCallback *SampleKeyoffCallback;
static void *SampleKeyoffCallbackArg;
/* Notifications of the driver's sampling voices that wait for the game's next frame. */
static int SampleDmaPending;
static int SampleKeyoffPending;

/* Runs one queued request. These are the requests without a result that the game queues. */
static void RssdExecFuncPacket(const RssdFuncPacket *packet) {
    const int *arguments = packet->arguments;

    x1_SsdResetFuncErrorCode();
    switch (packet->command) {
    case RSSD_CMD_PLAY_EFFECT_NORMAL: x1_ssd_SsdPlayEffectNormal(arguments[0], arguments[1]); break;
    case RSSD_CMD_PLAY_EFFECT_PARAM:
        x1_ssd_SsdPlayEffectParam(arguments[0], arguments[1], arguments[2], arguments[3]);
        break;
    case RSSD_CMD_SET_EFFECT_PARAM:
        x1_ssd_SsdSetEffectParam(arguments[0], arguments[1], arguments[2], arguments[3]);
        break;
    case RSSD_CMD_SET_PLAY_EFFECT_PARAM:
        x1_ssd_SsdSetPlayEffectParam(arguments[0], arguments[1], arguments[2], arguments[3]);
        break;
    case RSSD_CMD_STOP_ALL_EFFECT: x1_ssd_SsdStopAllEffect(); break;
    case RSSD_CMD_STOP_EFFECT: x1_ssd_SsdFadeoutEffect(arguments[0], 0, arguments[1]); break;
    case RSSD_CMD_STOP_EFFECT_FILE_ID: x1_ssd_SsdFadeoutEffectFileID(arguments[0], 0); break;
    case RSSD_CMD_CONTINUE_ONE_EFFECT: x1_ssd_SsdContinueOneEffect(arguments[0], arguments[1], arguments[2]); break;
    case RSSD_CMD_FADEOUT_EFFECT: x1_ssd_SsdFadeoutEffect(arguments[0], arguments[1], arguments[2]); break;
    case RSSD_CMD_FADEOUT_EFFECT_FILE_ID: x1_ssd_SsdFadeoutEffectFileID(arguments[0], arguments[1]); break;
    case RSSD_CMD_PLAY_WAVE_NORMAL: x1_ssd_SsdPlayWaveNormal(arguments[0], arguments[1]); break;
    case RSSD_CMD_PLAY_WAVE_PARAM:
        x1_ssd_SsdPlayWaveParam(arguments[0], arguments[1], arguments[2], arguments[3]);
        break;
    case RSSD_CMD_STOP_WAVE: x1_ssd_SsdStopWave(arguments[0], arguments[1]); break;
    default: printf("Rssd illegal function No.0x%04x\n", packet->command); break;
    }
}

/*
 * Runs count queued 32-byte requests, in their order, as one call under the driver mutex.
 * Does nothing when count is 0.
 */
void x1_SsdSendFuncPacket(void *packets, int count) {
    const RssdFuncPacket *packet = packets;

    if (count != 0) {
        if (x1_RssdCallBegin(0) != 0) {
            for (; count > 0; count--, packet++)
                RssdExecFuncPacket(packet);
            x1_RssdCallEnd();
        }
    }
}

/*
 * Reads size bytes of the sound memory at the address transSize into spuPtr. The original
 * received the data in pieces over the following frames. Here it is there when the call
 * returns.
 */
int x1_SsdSpuDirectRead(unsigned char *spuPtr, int transSize, int size) {
    if (x1_RssdCallBegin(0) != 0) {
        if (size > 0)
            x1_sound_hw_read((unsigned int)transSize, spuPtr, (unsigned int)size);
        x1_RssdCallEnd();
    } else {
        printf("Raad spu direct read error !\n");
    }
    return printf("Ssd spu read  SpuPtr=0x%08x  TransSize=0x%0x\n", transSize, size);
}

static void RssdWaveTransferDone(int result, void *argument) {
    WaveTransferResult = result;
}

/*
 * Adds the wave data described by a wave header to the sound memory and returns its
 * wave id, or -1 on error.
 *
 * The original sent the first piece of at most RSSD_TRANSFER_MAX bytes and returned. A
 * thread sent each further piece when the driver reported the piece before it as
 * transferred, and SsdSpuDmaCompleted told the game when the last one was through. Here
 * the pieces go to the driver in the same order inside this call, and the whole bank is in
 * the sound memory when it returns. A piece that the driver reports as failed ends the
 * transfer, as it did there. The reply holds the result of the first piece.
 */
int x1_SsdAddWaveData(void *wave_data, int size, int wave) {
    SsdWaveHeader *data = wave_data;
    RssdRpcResponse *reply;
    SsdWaveBank *bank;
    unsigned char *next;
    int remaining;
    int chunk;
    int bank_id;
    int id;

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
    reply = x1_RssdCallBegin(1);
    if (reply == 0) {
        printf("Raad add wave data !\n");
        return -1;
    }
    x1_SsdSetWaveTransCallback(RssdWaveTransferDone, 0);
    WaveTransferResult = SSD_WAVE_RESULT_FAILED;
    bank_id = x1_ssd_SsdAddWaveData(data, chunk, wave);
    bank = 0;
    if (bank_id >= 0)
        bank = x1_SsdGetWSPtrBank(bank_id);
    reply->value = bank_id;
    reply->arguments[0] = bank != 0;
    if (bank) {
        reply->arguments[1] = (int)bank->spu_address;
        reply->arguments[2] = (int)bank->body_size;
    }
    next = (unsigned char *)data + chunk;
    remaining = size - chunk;
    while (remaining > 0 && WaveTransferResult >= 0) {
        chunk = remaining <= RSSD_TRANSFER_MAX ? remaining : RSSD_TRANSFER_MAX;
        WaveTransferResult = SSD_WAVE_RESULT_FAILED;
        x1_ssd_SsdNextWaveData(next, chunk);
        next += chunk;
        remaining -= chunk;
    }
    x1_SsdSetWaveTransCallback(0, 0);
    x1_RssdCallEnd();
    return id;
}

/*
 * Sends size bytes of data as the next piece of the wave bank being transferred. The third
 * argument is not used by the driver. Always returns 0.
 */
int x1_SsdNextWaveData(void *data, int size, int wave) {
    RSSD_CALL_VALUE(x1_ssd_SsdNextWaveData(data, size));
    return 0;
}

int x1_SsdSetSegmentAllocMode(int segment, int mode) {
    if (x1_RssdCallBegin(1) != 0) {
        x1_ssd_SsdSetSegmentAllocMode((unsigned int)segment, mode);
        x1_RssdCallEnd();
    }
    return 0;
}

int x1_SsdResetSegmentAllocMode(int segment) {
    if (x1_RssdCallBegin(1) != 0) {
        x1_ssd_SsdResetSegmentAllocMode((unsigned int)segment);
        x1_RssdCallEnd();
    }
    return 0;
}

void x1_SsdDisposeWaveBank(int wave_bank) {
    RSSD_CALL(x1_ssd_SsdDisposeWaveBank((unsigned short)wave_bank));
}

int x1_SsdCheckWaveData(int wave) {
    RSSD_CALL_VALUE(x1_ssd_SsdCheckWaveData(wave));
    return 0;
}

/*
 * Returned whether a transfer into the sound memory was still running, and with wait set
 * returned only after it had ended. A transfer is complete when the call that starts it
 * returns, so the answer is always 0.
 */
int x1_SsdSpuDmaCompleted(int wait) {
    return 0;
}

/* Asks the driver for the free sound memory, which the reply holds. A nonzero value also prints a report of the
 * sound memory. */
void x1_SsdCheckSpuMemory(int value) {
    RssdRpcResponse *reply = x1_RssdCallBegin(0);

    if (reply != 0) {
        reply->value = x1_ssd_SsdCheckSpuMemory(value);
        x1_RssdCallEnd();
    }
}

/* Adds the effect data described by an effect header and returns the driver's result, or -1 when the tag is wrong. */
int x1_SsdAddEffectData(void *effect_data) {
    RssdEffectData *effectData = effect_data;
    RssdRpcResponse *reply;

    if (effectData->tag != SSD_EFFECT_TAG) {
        printf("Rssd effect data error !\n");
        return -1;
    }

    reply = x1_RssdCallBegin(1);
    if (reply != 0) {
        reply->value = x1_ssd_SsdAddEffectData(effect_data);
        reply->arguments[0] = x1_ssd_SsdGetMemoryFreeSize();
        reply->arguments[1] = x1_SsdGetMemoryBlockCount();
        x1_RssdCallEnd();
    }
    return x1_RssdResultValue();
}

void x1_SsdDisposeEffectData(int effect_bank) {
    RSSD_CALL(x1_ssd_SsdDisposeEffectData(effect_bank));
}

int x1_SsdCheckEffectData(int effect_bank) {
    RSSD_CALL_VALUE(x1_ssd_SsdCheckEffectData(effect_bank));
    return 0;
}

void x1_SsdPlayEffectNormal(int effect_id, int mode) {
    RSSD_CALL(x1_ssd_SsdPlayEffectNormal(effect_id, mode));
}

void x1_SsdPlayEffectParam(int effect_id, int volume, int pan, int mode) {
    RSSD_CALL(x1_ssd_SsdPlayEffectParam(effect_id, volume, pan, mode));
}

void x1_SsdSetPlayEffectParam(int effect_id, int volume, int pan, int mode) {
    RSSD_CALL(x1_ssd_SsdSetPlayEffectParam(effect_id, volume, pan, mode));
}

void x1_SsdSetEffectParam(int effect_id, int volume, int pan, int mode) {
    RSSD_CALL(x1_ssd_SsdSetEffectParam(effect_id, volume, pan, mode));
}

void x1_SsdStopAllEffect(void) {
    RSSD_CALL(x1_ssd_SsdStopAllEffect());
}

/* Stops an effect at once: the driver fades it out over no time. */
void x1_SsdStopEffect(int effect_id, int mode) {
    RSSD_CALL(x1_ssd_SsdFadeoutEffect(effect_id, 0, mode));
}

/* The original left the driver's third argument, the mode, unset. It is 0 here, which selects every mode. */
void x1_SsdContinueOneEffect(int effect_id, int duration) {
    RSSD_CALL(x1_ssd_SsdContinueOneEffect(effect_id, duration, 0));
}

void x1_SsdFadeoutEffect(int effect_id, int duration, int mode) {
    RSSD_CALL(x1_ssd_SsdFadeoutEffect(effect_id, duration, mode));
}

void x1_SsdFadeoutEffectFileID(int file_id, int duration) {
    RSSD_CALL(x1_ssd_SsdFadeoutEffectFileID(file_id, duration));
}

void x1_SsdPlayWaveNormal(int wave, int mode) {
    RSSD_CALL(x1_ssd_SsdPlayWaveNormal(wave, mode));
}

void x1_SsdPlayWaveParam(int wave, int volume, int pan, int mode) {
    RSSD_CALL(x1_ssd_SsdPlayWaveParam(wave, volume, pan, mode));
}

void x1_SsdStopWave(int wave, int mode) {
    RSSD_CALL(x1_ssd_SsdStopWave(wave, mode));
}

/* Stops every effect of an effect file at once: the driver fades them out over no time. */
void x1_SsdStopEffectFileID(int file_id) {
    RSSD_CALL(x1_ssd_SsdFadeoutEffectFileID(file_id, 0));
}

int x1_SsdCheckPlayEffectAll(void) {
    RSSD_CALL_VALUE(x1_ssd_SsdCheckPlayEffectAll());
    return 0;
}

int x1_SsdCheckPlayEffect(int effect_id, int mode) {
    RSSD_CALL_VALUE(x1_ssd_SsdCheckPlayEffect(effect_id, mode));
    return 0;
}

int x1_SsdCheckPlayEffectFileID(int file_id) {
    RSSD_CALL_VALUE(x1_ssd_SsdCheckPlayEffectFileID(file_id));
    return 0;
}

/* The driver's sampling notifications. They run under the driver mutex, the second inside the mix. */
static void RssdSamplingDmaCallbackProc(int status, void *argument) {
    SampleDmaPending++;
}

static void RssdSamplingKeyoffCallbackProc(int status, int channel, int argument) {
    SampleKeyoffPending++;
}

/*
 * Runs the game's sampling callbacks, once per notification of the driver since the last
 * frame. The original received each notification as a request from the sound processor.
 */
void x1_RssdDispatchSampleEvents(void) {
    int dma;
    int keyoff;

    x1_sound_hw_lock();
    dma = SampleDmaPending;
    keyoff = SampleKeyoffPending;
    SampleDmaPending = 0;
    SampleKeyoffPending = 0;
    x1_sound_hw_unlock();
    for (; dma > 0; dma--) {
        if (SampleDmaCallback != 0)
            SampleDmaCallback(SampleDmaCallbackArg);
    }
    for (; keyoff > 0; keyoff--) {
        if (SampleKeyoffCallback != 0)
            SampleKeyoffCallback(0, SampleKeyoffCallbackArg);
    }
}

void x1_SsdInitSampling(int voiceCount, int workValue, int workSize) {
    if (x1_RssdCallBegin(0) != 0) {
        x1_ssd_SsdInitSampling(voiceCount, (unsigned int)workValue, (unsigned int)workSize);
        x1_ssd_SsdSetSampleDmaCallback(RssdSamplingDmaCallbackProc);
        x1_ssd_SsdSetSampleKeyoffCallback(RssdSamplingKeyoffCallbackProc);
        x1_RssdCallEnd();
    }
}

void x1_SsdDisposeSampling(void) {
    RSSD_CALL(x1_ssd_SsdDisposeSampling());
}

void x1_SsdSetSampleDmaCallback(RssdSampleDmaCallback *callback, void *arg) {
    SampleDmaCallback = callback;
    SampleDmaCallbackArg = arg;
}

void x1_SsdSetSampleKeyoffCallback(RssdSampleKeyoffCallback *callback, void *arg) {
    SampleKeyoffCallback = callback;
    SampleKeyoffCallbackArg = arg;
}

void x1_SsdTransferSampling(int voice, void *data, int size) {
    RSSD_CALL(x1_ssd_SsdTransferSampling(voice, data, (unsigned int)size));
}

/* The driver's side did nothing for this request. It still counts as a call without a result. */
void x1_SsdTransferSamplingNext(void *data, int size) {
    RSSD_CALL((void)data);
}

void x1_SsdPlaySampling(int voice, int pitch, int volume, int pan) {
    RSSD_CALL(x1_ssd_SsdPlaySampling(voice, pitch, volume, pan));
}

void x1_SsdStopSampling(int voice) {
    RSSD_CALL(x1_ssd_SsdStopSampling(voice));
}

void x1_SsdSetSamplingParam(int voice, int pitch, int volume, int pan) {
    RSSD_CALL(x1_ssd_SsdSetSamplingParam(voice, pitch, volume, pan));
}

void x1_SsdSetSamplingEffect(int voice, int effectFlag1, int effectFlag2) {
    RSSD_CALL(x1_ssd_SsdSetSamplingEffect(voice, effectFlag1, effectFlag2));
}
