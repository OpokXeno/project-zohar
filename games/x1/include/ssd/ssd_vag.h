#ifndef SSD_VAG_H
#define SSD_VAG_H

#include "ssd/ssd.h"

/* Functions and data used by other translation units. */
void x1_ssd_SsdInitVagStreamStereo(int bytes, void (*callback)(void *), void *arg);
void x1_ssd_SsdInitVagStreamMono(int bytes, int channels, void (*callback)(void *), void *arg);
void x1_ssd_SsdDisposeVagStream(void);
void x1_ssd_SsdPlayVagStream(int volume, int ticks, int pitch);
void x1_ssd_SsdStopVagStream(int ticks);
int x1_SsdGetVagStreamStatus(void);
int x1_ssd_SsdGetVagStreamParam(int channel, int *pitch, int *volume, int *pan);
void x1_ssd_SsdSetVagStreamDataMono(int channel, const unsigned char *source, int bytes);
void x1_ssd_SsdSetVagStreamVolume(int channel, int volume, int ticks);
void x1_ssd_SsdSetVagStreamParam(int channel, int pitch, int volume, int pan);
void x1_SsdResumeVagStream(void);
void x1_SsdSuspendVagStream(void);

#endif
