#ifndef SSD_STRM_H
#define SSD_STRM_H

#include "ssd/ssd.h"

/*
 * The stream rings between the game and the stream voices.
 *
 * The game hands stream data to the driver in chunks, once per frame, and the driver's
 * streams ask for the next half buffer from the mix, on the thread that renders the voice
 * bank. Between the two stands one ring of chunks per stream channel: the game queues
 * chunks while the ring has free slots, and the stream's fill callback takes the oldest
 * chunk without waiting for anything. The original kept these rings in the module that
 * received the game's calls on the sound processor.
 *
 * Every function here runs with the driver mutex held: the game's calls take it around
 * each call, and the fill callbacks run inside the mix, which holds it.
 */

/* Stream status word: bit 0 = the driver's stream plays, bit 1 = the channel has queued
 * data that has not run out, bits 8 and up = free ring slots. */
#define SSD_EE_STREAM_STATUS_PLAYING 1
#define SSD_EE_STREAM_STATUS_ACTIVE 2
#define SSD_EE_STREAM_STATUS_FREE_SHIFT 8

/* Ring slots of channels of a mono stream. The stream voices serve four of them. */
#define SSD_EE_VAG_CHANNEL_MAX 7

/* Functions and data used by other translation units. */
void x1_SsdInitEEPcmStream(int chunk_size, int slots);
void x1_SsdDisposeEEPcmStream(void);
int x1_SsdSetEEPcmStreamData(const void *data, int size);
int x1_SsdGetEEPcmStreamStatus(void);
void x1_SsdInitEEVagStreamStereo(int chunk_size, int slots);
void x1_SsdInitEEVagStreamMono(int chunk_size, int channels, int slots);
void x1_SsdDisposeEEVagStream(void);
void x1_SsdPlayEEVagStream(int volume, int ticks, int pitch);
void x1_SsdStopEEVagStream(int ticks);
int x1_SsdSetEEVagStreamDataStereo(int channel, const void *data, int size);
int x1_SsdSetEEVagStreamDataMono(int channel, const void *data, int size);
int x1_SsdGetEEVagStreamStatusStereo(void);
int x1_SsdGetEEVagStreamStatusMono(int channel, int *pitch, int *volume, int *pan);
int x1_SsdGetEEVagStreamStatusAll(int *status, int capacity);
void x1_SsdEEClearRingBuffer(int index);
int x1_SsdEETakeStreamFinished(void);

#endif
