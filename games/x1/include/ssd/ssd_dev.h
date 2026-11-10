#ifndef SSD_DEV_H
#define SSD_DEV_H

#include "ssd/ssd.h"

/* Functions and data used by other translation units. */
void x1_SsdSetVoiceRRAttr(int voice, int rate, int mode);
void x1_SsdSetMasterVolume(int core, int left, int right);
void x1_SsdSetReverb(int core, int enabled);
void x1_SsdSetReverbModeDepth(int core, int left, int right);

#endif
