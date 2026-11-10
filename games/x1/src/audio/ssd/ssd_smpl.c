#include "ssd/ssd_init.h"
#include "ssd/ssd_chan.h"
#include "ssd/ssd_dma.h"
#include "ssd/ssd_mem.h"
#include "ssd/ssd_voic.h"

/* Up to four sampling voices, taken from the end of the voice table (they overlap the VAG stream's). */
#define SSD_SAMPLING_MAX_CHANNELS 4
#define SSD_SAMPLING_FIRST_VOICE 43
#define SSD_SAMPLING_VOICE_PRIORITY 0x90000

typedef void (*SsdSampleKeyoffCallback)(int result, int channel, int argument);

typedef struct SsdSamplingChannel {
    SsdVoice *voice;
    unsigned int unknown04;
    unsigned char state, status;
    unsigned short pitch;
    int volume[4], pan[4];
    unsigned char effect, attributes;
    unsigned short unknown46;
} SsdSamplingChannel;

typedef struct SsdSamplingWork {
    unsigned char voice_count, unknown01;
    unsigned short pitch, volume, pan;
    unsigned char effect, attributes;
    unsigned short unknown10;
    SsdSamplingChannel channels[SSD_SAMPLING_MAX_CHANNELS];
    unsigned int spu_address, buffer_size, next_address;
    SsdDmaCallback dma_callback;
    SsdSampleKeyoffCallback keyoff_callback;
    void *buffer;
    SsdProc process;
} SsdSamplingWork;

SsdSamplingWork x1_SsdSampleWork;

void x1_SsdSampleKeyoffInterProc(SsdGlobalWork *work, void *argument);
void x1_SsdAllocSamplingVoice(int count);
void x1_SsdInitSamplingVoice(void);

/* Sets up sampling on up to four voices, with a buffer of buffer_size bytes outside the driver's heap. */
void x1_ssd_SsdInitSampling(int voice_count, unsigned int spu_address, unsigned int buffer_size) {
    if (voice_count <= SSD_SAMPLING_MAX_CHANNELS) {
        x1_SsdSampleWork.pitch = SSD_VOICE_PITCH_NORMAL;
        x1_SsdSampleWork.volume = SSD_MIDI_VALUE_MAX;
        x1_SsdSampleWork.pan = SSD_MIDI_PAN_CENTER;
        x1_SsdSampleWork.effect = SSD_VOICE_EFFECT_REVERB | SSD_VOICE_EFFECT_DRY;
        x1_SsdSampleWork.attributes = 0;
        x1_SsdSampleWork.spu_address = spu_address;
        x1_SsdSampleWork.buffer_size = buffer_size;
        x1_SsdSampleWork.dma_callback = 0;
        x1_SsdSampleWork.keyoff_callback = 0;
        x1_sound_hw_lock();
        x1_SsdSampleWork.buffer = x1_sound_hw_alloc(buffer_size);
        x1_sound_hw_unlock();
        if (x1_SsdSampleWork.buffer == 0) {
            printf("Ssd lock of sampling memory\n");
            return;
        }
        x1_SsdAllocSamplingVoice(voice_count);
        x1_SsdInitSamplingVoice();
    }
}

/* Unlinks the sampling voices, frees their SPU sample areas and the buffer. */
void x1_ssd_SsdDisposeSampling(void) {
    int channel;
    SsdSamplingChannel *sample;
    SsdVoice *voice;
    for (channel = 0; channel < x1_SsdSampleWork.voice_count; channel++) {
        sample = &x1_SsdSampleWork.channels[channel];
        voice = sample->voice;
        x1_SsdCutoffUnlinkVoice(voice);
        x1_SsdSpuMFree(voice->sample_start);
    }
    x1_sound_hw_lock();
    x1_sound_hw_free(x1_SsdSampleWork.buffer);
    x1_sound_hw_unlock();
}

void x1_ssd_SsdSetSampleDmaCallback(SsdDmaCallback callback) {
    x1_SsdSampleWork.dma_callback = callback;
}

void x1_ssd_SsdSetSampleKeyoffCallback(SsdSampleKeyoffCallback callback) {
    x1_SsdSampleWork.keyoff_callback = callback;
}

/* Copies data into the buffer and starts an SPU DMA write of size bytes to the channel's sample area. */
void x1_ssd_SsdTransferSampling(int channel, const void *data, unsigned int size) {
    unsigned int address;
    SsdSamplingChannel *sample;
    x1_SsdMemoryCopy(x1_SsdSampleWork.buffer, data, size);
    sample = &x1_SsdSampleWork.channels[channel];
    address = sample->voice->sample_start;
    x1_SsdSpuDmaWrite(address, x1_SsdSampleWork.buffer, size, x1_SsdSampleWork.dma_callback, &x1_SsdSampleWork);
    x1_SsdSampleWork.next_address = address + size;
}

/* Writes size bytes of data to the SPU address that follows the previous transfer. */
void x1_ssd_SsdTransferSamplingNext(void *data, unsigned int size) {
    unsigned int address = x1_SsdSampleWork.next_address;
    x1_SsdSpuDmaWrite(address, data, size, x1_SsdSampleWork.dma_callback, &x1_SsdSampleWork);
    x1_SsdSampleWork.next_address = address + size;
}

/* Links the keyoff process and starts the channel's voice at pitch, volume and pan. */
void x1_ssd_SsdPlaySampling(int channel, int pitch, int volume, int pan) {
    SsdSamplingChannel *sample;
    SsdVoice *voice;
    x1_sound_hw_lock();
    x1_SsdLinkProc(&x1_SsdSampleWork.process, x1_SsdSampleKeyoffInterProc, &x1_SsdSampleWork);
    x1_sound_hw_unlock();
    sample = &x1_SsdSampleWork.channels[channel];
    voice = sample->voice;
    sample->state = 0;
    sample->status = 0;
    sample->volume[0] = volume;
    sample->pan[0] = pan;
    sample->status = 0;
    voice->pitch = pitch;
    x1_SsdCalcDirectVoiceVolume(&voice->left_volume, volume, pan);
    x1_sound_hw_lock();
    voice->flags = SSD_VOICE_FLAG_ALL;
    x1_SsdKeyonVoice(voice);
    x1_sound_hw_unlock();
}

/* Unlinks the keyoff process when it is linked and stops the channel's voice. */
void x1_ssd_SsdStopSampling(int channel) {
    SsdSamplingChannel *sample;
    x1_sound_hw_lock();
    if (x1_SsdSampleWork.process.kind & 1)
        x1_SsdUnlinkProc(&x1_SsdSampleWork.process);
    x1_sound_hw_unlock();
    sample = &x1_SsdSampleWork.channels[channel];
    sample->state = 0;
    sample->status = 0;
    x1_SsdCutoffUnlinkVoice(sample->voice);
}

/* Updates the pitch, volume and pan of a sampling channel. */
void x1_ssd_SsdSetSamplingParam(int channel, int pitch, int volume, int pan) {
    SsdSamplingChannel *sample = &x1_SsdSampleWork.channels[channel];
    SsdVoice *voice = sample->voice;
    sample->volume[0] = volume;
    sample->pan[0] = pan;
    voice->pitch = pitch;
    x1_SsdCalcDirectVoiceVolume(&voice->left_volume, volume, pan);
    voice->flags |= SSD_VOICE_FLAG_PITCH | SSD_VOICE_FLAG_VOLUME;
}

/* Sets the dry and reverb routing of a sampling channel. */
void x1_ssd_SsdSetSamplingEffect(int channel, int dry, int reverb) {
    unsigned char effect = 0;
    unsigned short updates = 0;
    SsdSamplingChannel *sample;
    SsdVoice *voice;
    if (dry) {
        effect = SSD_VOICE_EFFECT_DRY;
        updates = SSD_VOICE_FLAG_DRY;
    }
    if (reverb) {
        effect |= SSD_VOICE_EFFECT_REVERB;
        updates = SSD_VOICE_FLAG_REVERB;
    }
    sample = &x1_SsdSampleWork.channels[channel];
    voice = sample->voice;
    sample->effect = effect;
    voice->effects = effect;
    voice->flags |= updates;
}

/* Takes count voices from the voice table for sampling and gives them the sampling priority. */
void x1_SsdAllocSamplingVoice(int count) {
    int channel;
    int first_voice = SSD_SAMPLING_FIRST_VOICE;
    x1_SsdSampleWork.voice_count = count;
    for (channel = 0; channel < count; channel++) {
        SsdVoice *voices = x1_SsdWork.voices;
        SsdVoice *voice = &voices[first_voice + channel];
        SsdSamplingChannel *sample = &x1_SsdSampleWork.channels[channel];
        x1_SsdUnlinkChannelVoice(voice);
        voice->allocation.priority = (unsigned short)voice->allocation.priority | SSD_SAMPLING_VOICE_PRIORITY;
        sample->voice = voice;
    }
}

/* Initializes each sampling channel and allocates its SPU sample area. */
void x1_SsdInitSamplingVoice(void) {
    if (x1_SsdSampleWork.voice_count) {
        int channel = 0;
        short pitch = SSD_VOICE_PITCH_NORMAL;
        int volume = SSD_MIDI_VALUE_MAX;
        int pan = SSD_MIDI_PAN_CENTER;
        unsigned char effect = SSD_VOICE_EFFECT_REVERB | SSD_VOICE_EFFECT_DRY;
        int adsr1 = SSD_VOICE_ADSR1_RAW;
        do {
            SsdSamplingChannel *sample = &x1_SsdSampleWork.channels[channel];
            SsdVoice *voice = sample->voice;
            sample->pitch = pitch;
            sample->state = 0;
            sample->status = 0;
            sample->volume[0] = volume;
            sample->pan[0] = pan;
            sample->effect = effect;
            sample->attributes = 0;
            voice->pitch = sample->pitch;
            x1_SsdCalcDirectVoiceVolume(&voice->left_volume, sample->volume[0], sample->pan[0]);
            voice->flags = 0;
            voice->effects = sample->effect;
            voice->attributes = sample->attributes;
            voice->reserved_volume[0] = 0;
            voice->reserved_volume[1] = 0;
            voice->modulation = 0;
            voice->sample_start = x1_SsdSpuMallocAdrsDynamic(x1_SsdSampleWork.buffer_size, x1_SsdSampleWork.spu_address,
                                                             SSD_SPU_BLOCK_SAMPLING);
            voice->adsr1 = adsr1;
            voice->adsr2 = SSD_VOICE_ADSR2_RAW;
            channel++;
        } while (channel < x1_SsdSampleWork.voice_count);
    }
}

/*
 * Process callback: marks a channel once its envelope is active, then reports it
 * through the keyoff callback when the envelope drops back to zero.
 */
void x1_SsdSampleKeyoffInterProc(SsdGlobalWork *work, void *argument) {
    int channel;
    for (channel = 0; channel < x1_SsdSampleWork.voice_count; channel++) {
        SsdSamplingChannel *sample = &x1_SsdSampleWork.channels[channel];
        unsigned char state = sample->state;
        int active = sample->voice->allocation.envx;
        if (state & 2) {
            if (active == 0) {
                x1_SsdSampleWork.keyoff_callback(1, channel, 0);
                if (x1_SsdSampleWork.process.kind & 1)
                    x1_SsdUnlinkProc(&x1_SsdSampleWork.process);
                sample->state = 0;
            }
        } else if (active) {
            sample->state = state | 2;
        }
    }
}
