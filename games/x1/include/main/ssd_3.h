#ifndef INCLUDE_MAIN_SSD_3_H
#define INCLUDE_MAIN_SSD_3_H

#include "shared.h"

/* Functions and data used by other translation units. */
void x1_SsdInitPcmStream(int chunk_size, int slots);
void x1_SsdDisposePcmStream(void);
void x1_SsdPlayPcmStream(int volume, int duration);
void x1_SsdStopPcmStream(int duration);
void x1_SsdSetPcmStreamData(void *data, int size);
int x1_SsdGetPcmStreamStatus(void);
void x1_SsdSetPcmStreamVolume(int volume, int duration);
void x1_SsdInitVagStreamStereo(int chunk_size, int slots);
void x1_SsdInitVagStreamMono(int chunk_size, int channels, int slots);
void x1_SsdDisposeVagStream(void);
void x1_SsdStopVagStream(int ticks);
void x1_SsdPlayVagStream(int volume, int ticks, int pitch);
int x1_SsdGetVagStreamStatusStereo(void);
int x1_SsdGetVagStreamStatusMono(int channel);
int x1_SsdGetVagStreamParam(int channel);
int x1_SsdGetVagStreamStatusAll(void);
/* data is the chunk to queue. The original passed its address as an integer. */
void x1_SsdSetVagStreamDataStereo(int channel, const void *data, int size);
void x1_SsdSetVagStreamDataMono(int channel, const void *data, int size);
void x1_SsdSetVagStreamPitch(int channel, int pitch, int duration);
void x1_SsdSetVagStreamVolume(int channel, int volume, int ticks);
void x1_SsdSetVagStreamPanpot(int channel, int panpot, int duration);
void x1_SsdSetVagStreamParam(int channel, int pitch, int volume, int pan);
void x1_SsdClearStreamRingBuffer(int channel);

#endif /* INCLUDE_MAIN_SSD_3_H */
