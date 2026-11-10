#ifndef SSD_PCM_H
#define SSD_PCM_H

#include "ssd/ssd.h"

/* Stream status values (SsdGetPcmStreamStatus, SsdGetVagStreamStatus). */
#define SSD_STREAM_STOPPED 0
#define SSD_STREAM_PLAYING 1

/* Flags of the PCM and VAG stream records. */
#define SSD_STREAM_FLAG_OPEN 0x1
#define SSD_STREAM_FLAG_SUSPENDED 0x2

/* Functions and data used by other translation units. */
void x1_ssd_SsdInitPcmStream(int buffer_bytes, void (*callback)(void *), void *context);
void x1_ssd_SsdDisposePcmStream(void);
void x1_ssd_SsdPlayPcmStream(int volume, int duration);
void x1_ssd_SsdStopPcmStream(int duration);
int x1_ssd_SsdGetPcmStreamStatus(void);
void x1_ssd_SsdSetPcmStreamData(const void *source);
void x1_ssd_SsdSetPcmStreamVolume(int volume, int duration);
void x1_SsdResumePcmStream(void);
void x1_SsdSuspendPcmStream(void);
void x1_SsdStreamCopyMemory(void *destination_buffer, const void *source_buffer, int bytes);

#endif
