#ifndef SSD_DBG_H
#define SSD_DBG_H

#include "ssd/ssd.h"

struct SsdWavePatch;

/* Functions and data used by other translation units. */
int x1_ssd_SsdCheckSpuMemory(int verbose);
void x1_SsdDebOpenDevice(void);
void x1_SsdDebCloseDevice(void);
void x1_SsdDebWaveKeyon(struct SsdWavePatch *patch, unsigned int count, int user_id);
void x1_SsdDebWaveKeyoff(int user_id);
void x1_SsdDebPlayEffect(void);

#endif
