#ifndef INCLUDE_MAIN_SSD_3_H
#define INCLUDE_MAIN_SSD_3_H

#include "shared.h"

/* Functions and data used by other translation units. */
void x1_SsdInitVagStreamStereo(int channel, int volume);
void x1_SsdDisposeVagStream(void);
void x1_SsdStopVagStream(int channel);
void x1_SsdPlayVagStream(int channel, int x1_start, int loop);
int x1_SsdGetVagStreamStatusStereo(void);
void x1_SsdSetVagStreamDataStereo(int channel, int address, int size);

#endif /* INCLUDE_MAIN_SSD_3_H */
