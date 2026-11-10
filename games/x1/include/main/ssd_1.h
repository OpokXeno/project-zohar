#ifndef INCLUDE_MAIN_SSD_1_H
#define INCLUDE_MAIN_SSD_1_H

/*
 * One queued driver request: a command number and four argument words. The game queues
 * sound effect requests in this form during a frame and hands the queue over once per
 * frame with SsdSendFuncPacket. The numbers are the driver's request numbers.
 */
typedef struct RssdFuncPacket {
    short command;
    unsigned char unmodeled_02[14];
    int arguments[4];
} RssdFuncPacket;

enum {
    RSSD_CMD_PLAY_EFFECT_NORMAL = 0x70,
    RSSD_CMD_PLAY_EFFECT_PARAM = 0x71,
    RSSD_CMD_STOP_ALL_EFFECT = 0x78,
    RSSD_CMD_STOP_EFFECT = 0x79,
    RSSD_CMD_STOP_EFFECT_FILE_ID = 0x7a,
    RSSD_CMD_SET_EFFECT_PARAM = 0x7b,
    RSSD_CMD_SET_PLAY_EFFECT_PARAM = 0x7c,
    RSSD_CMD_CONTINUE_ONE_EFFECT = 0x7d,
    RSSD_CMD_FADEOUT_EFFECT = 0x7e,
    RSSD_CMD_FADEOUT_EFFECT_FILE_ID = 0x7f,
    RSSD_CMD_PLAY_WAVE_NORMAL = 0x90,
    RSSD_CMD_PLAY_WAVE_PARAM = 0x91,
    RSSD_CMD_STOP_WAVE = 0x92
};

typedef void RssdSampleDmaCallback(void *arg);
typedef void RssdSampleKeyoffCallback(int channel, void *arg);

/* Runs the sampling callbacks for the driver's notifications since the last frame. */
void x1_RssdDispatchSampleEvents(void);

/* Functions and data used by other translation units. */
void x1_SsdSendFuncPacket(void *packets, int count);
int x1_SsdSpuDirectRead(unsigned char *spuPtr, int transSize, int size);
int x1_SsdAddWaveData(void *data, int size, int wave);
int x1_SsdNextWaveData(void *data, int size, int wave);
int x1_SsdSetSegmentAllocMode(int segment, int mode);
int x1_SsdResetSegmentAllocMode(int segment);
void x1_SsdDisposeWaveBank(int wave_bank);
int x1_SsdCheckWaveData(int wave);
int x1_SsdSpuDmaCompleted(int wait);
void x1_SsdCheckSpuMemory(int value);
int x1_SsdAddEffectData(void *effectData);
void x1_SsdDisposeEffectData(int effect_bank);
int x1_SsdCheckEffectData(int effect_bank);
void x1_SsdPlayEffectNormal(int effect_id, int mode);
void x1_SsdPlayEffectParam(int effect_id, int volume, int pan, int mode);
void x1_SsdSetPlayEffectParam(int effect_id, int volume, int pan, int mode);
void x1_SsdSetEffectParam(int effect_id, int volume, int pan, int mode);
void x1_SsdStopAllEffect(void);
void x1_SsdStopEffect(int effect_id, int mode);
void x1_SsdContinueOneEffect(int effect_id, int duration);
void x1_SsdFadeoutEffect(int effect_id, int duration, int mode);
void x1_SsdFadeoutEffectFileID(int file_id, int duration);
void x1_SsdPlayWaveNormal(int wave, int mode);
void x1_SsdPlayWaveParam(int wave, int volume, int pan, int mode);
void x1_SsdStopWave(int wave, int mode);
void x1_SsdStopEffectFileID(int file_id);
int x1_SsdCheckPlayEffectAll(void);
int x1_SsdCheckPlayEffect(int effect_id, int mode);
int x1_SsdCheckPlayEffectFileID(int file_id);
void x1_SsdInitSampling(int voiceCount, int workValue, int workSize);
void x1_SsdDisposeSampling(void);
void x1_SsdSetSampleDmaCallback(RssdSampleDmaCallback *callback, void *arg);
void x1_SsdSetSampleKeyoffCallback(RssdSampleKeyoffCallback *callback, void *arg);
void x1_SsdTransferSampling(int voice, void *data, int size);
void x1_SsdTransferSamplingNext(void *data, int size);
void x1_SsdPlaySampling(int voice, int pitch, int volume, int pan);
void x1_SsdStopSampling(int voice);
void x1_SsdSetSamplingParam(int voice, int pitch, int volume, int pan);
void x1_SsdSetSamplingEffect(int voice, int effectFlag1, int effectFlag2);

#endif /* INCLUDE_MAIN_SSD_1_H */
