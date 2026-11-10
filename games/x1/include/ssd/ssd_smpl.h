#ifndef SSD_SMPL_H
#define SSD_SMPL_H

#include "ssd/ssd.h"
#include "ssd/ssd_dma.h"

/* Functions and data used by other translation units. */
void x1_ssd_SsdInitSampling(int voice_count, unsigned int spu_address, unsigned int buffer_size);
void x1_ssd_SsdDisposeSampling(void);
void x1_ssd_SsdSetSampleDmaCallback(SsdDmaCallback callback);
void x1_ssd_SsdSetSampleKeyoffCallback(void (*callback)(int result, int channel, int argument));
void x1_ssd_SsdTransferSampling(int channel, const void *data, unsigned int size);
void x1_ssd_SsdPlaySampling(int channel, int pitch, int volume, int pan);
void x1_ssd_SsdStopSampling(int channel);
void x1_ssd_SsdSetSamplingParam(int channel, int pitch, int volume, int pan);
void x1_ssd_SsdSetSamplingEffect(int channel, int dry, int reverb);

#endif
