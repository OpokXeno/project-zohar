#ifndef SSD_SSD_H
#define SSD_SSD_H

/* Declarations shared by every file of the sound driver. The driver reaches the sound
 * hardware through the requests of x1_sound_hw.h. */
#include "x1_sound_hw.h"

/* Driver records: each is defined in the owner header named beside it. */
typedef struct SsdGlobalWork SsdGlobalWork; /* ssd_init.h */
typedef struct SsdVoice SsdVoice;           /* ssd_voic.h */
typedef struct SsdLfoState SsdLfoState;     /* ssd_lfo.h */
typedef struct SsdChannel SsdChannel;       /* ssd_chan.h */
typedef struct SsdMidiDevice SsdMidiDevice; /* ssd_chan.h */
typedef struct SsdSequence SsdSequence;     /* ssd_seq.h */
typedef struct SsdTrack SsdTrack;           /* ssd_seq.h */
typedef struct SsdWaveBank SsdWaveBank;     /* ssd_wave.h */
typedef struct SsdEffectData SsdEffectData; /* ssd_sec.h */
typedef struct SsdProc SsdProc;             /* ssd_init.h */
typedef struct SsdDmaBuffer SsdDmaBuffer;   /* ssd_dma.h */

/* Reverb room type the driver starts both cores with (the large studio). */
#define SSD_REVERB_ROOM_DEFAULT 4

/* The core whose address interrupt and block input the streams use. */
#define SSD_STREAM_CORE 1

#endif
