#include "ssd/ssd_dbg.h"
#include "ssd/ssd_chan.h"
#include "ssd/ssd_data.h"
#include "ssd/ssd_init.h"
#include "ssd/ssd_mem.h"
#include "ssd/ssd_sec.h"
#include "ssd/ssd_seq.h"
#include "ssd/ssd_voic.h"
#include "ssd/ssd_wave.h"

int QueryMaxFreeMemSize(void);

/* Wave keyon request of the debug interface. */
typedef struct SsdWavePatch {
    unsigned short bank_id;
    unsigned char wave_index, hardware_effect;
    unsigned short note;
    unsigned char base_key;
    signed char transpose;
    signed char velocity_offset;
    unsigned char velocity, pan;
    unsigned char unmodeled_0b;
    SsdVoiceRange voice_range;
    unsigned char unmodeled_0e[10];
    unsigned short adsr1, adsr2;
    SsdLfoParam lfo[4];
} SsdWavePatch;

typedef struct SsdDebugState {
    SsdEffectEntry *effect_data;
    int effect_id;
    union {
        short parameter;
        unsigned short bank_id;
    } selection;
    int data_size;
    SsdMidiDevice *device;
    SsdChannel *channel;
    char text[1024];
} SsdDebugState;

SsdDebugState x1_SsdDebWork;

extern const char *x1_SsdSpuMemTypeTextTable[SSD_SPU_BLOCK_TYPE_COUNT];

void x1_SsdDebSetWaveToVoiceControl(SsdChannel *channel, SsdVoice *voice, SsdWavePatch *patch, SsdWaveBank *bank);
void x1_SsdMidiDevSetMidiEvent(void);
void x1_SsdMidiDevSetHWEffect(int device_id, int hardware_effect);
void x1_SsdDebAddEffect(const void *data, int size, int effect_id, short parameter);
char *x1_NextTextPtr(char *text);

/*
 * Returns the free SPU memory. When verbose, also prints a report of every SPU
 * memory block and the free sizes.
 */
int x1_ssd_SsdCheckSpuMemory(int verbose) {
    int spu_free;
    if (verbose) {
        char *text = x1_SsdDebWork.text;
        int next_index;
        SsdSpuMemoryBlock *block;
        unsigned int ordinal;
        int wave_type;
        int line_end;
        int main_free;
        int system_free;
        sprintf(text, "Ssd spu memory check  Ver 1.0.1\n");
        text = x1_NextTextPtr(text);
        block = x1_SsdWork.spu_memory.blocks;
        ordinal = 0;
        CpuDisableIntr();
        wave_type = SSD_SPU_BLOCK_WAVE;
        line_end = '\n';
        /* One line per SPU block, following the block links from the first block. */
        do {
            sprintf(text, "  Block %02d : Adrs=0x%06x-0x%06x   Size=0x%06x  %s", ordinal, block->address,
                    block->address + block->size, block->size, x1_SsdSpuMemTypeTextTable[block->type]);
            text = x1_NextTextPtr(text);
            if (block->type == wave_type) {
                SsdWaveBank *bank = x1_SsdGetWSPtrSpuAdrs(block->address);
                sprintf(text, "  Bank=0x%04x", bank->bank_id);
                text = x1_NextTextPtr(text);
            }
            *text++ = line_end;
            next_index = block->next_index;
            if (next_index) {
                SsdSpuMemoryBlock *blocks = x1_SsdWork.spu_memory.blocks;
                block = &blocks[next_index];
                ++ordinal;
            }
        } while (next_index);
        spu_free = x1_SsdGetSpuMemoryFree();
        main_free = x1_ssd_SsdGetMemoryFreeSize();
        system_free = QueryMaxFreeMemSize();
        CpuEnableIntr();
        sprintf(text, "  Spu free size=0x%06x  Ssd free size=0x%06x  Iop free size=0x%06x\n", spu_free, main_free,
                system_free);
        printf(x1_SsdDebWork.text);
    } else {
        spu_free = x1_SsdGetSpuMemoryFree();
    }
    return spu_free;
}

/* Creates the debug MIDI device and resets its parameters and channels. */
void x1_SsdDebOpenDevice(void) {
    SsdMidiDevice *device = x1_SsdNewMidiDevice(1, 0, 0);
    x1_SsdDebWork.device = device;
    x1_SsdDebWork.channel = device->channels;
    x1_SsdResetMidiDeviceParam(device, 0);
    x1_SsdResetChannelAll(device, 0);
}

/* Disposes the debug MIDI device. */
void x1_SsdDebCloseDevice(void) {
    x1_SsdDisposeMidiDevice(x1_SsdDebWork.device);
    x1_SsdDebWork.device = 0;
    x1_SsdDebWork.channel = 0;
}

/* Keys on count voices, one per patch entry, all tagged with user_id. */
void x1_SsdDebWaveKeyon(SsdWavePatch *patch, unsigned int count, int user_id) {
    SsdWaveBank *bank = x1_SsdGetWSPtrBank(patch->bank_id);
    if (bank) {
        SsdChannel *channel = x1_SsdDebWork.channel;
        CpuDisableIntr();
        while (count) {
            SsdVoice *voice = x1_SsdGetKeyonVoice(channel, &patch->voice_range);
            x1_SsdDebSetWaveToVoiceControl(channel, voice, patch, bank);
            x1_SsdInitLfoParam(&channel->lfo, patch->lfo);
            x1_SsdResetLfoProc(&voice->lfo, &channel->lfo);
            voice->user_id = user_id;
            x1_SsdKeyonChannelVoice(channel, voice);
            --count;
            ++patch;
        }
        CpuEnableIntr();
    }
}

/* Copies a wave patch's sample addresses, pitch, envelope and velocity into voice. */
void x1_SsdDebSetWaveToVoiceControl(SsdChannel *channel, SsdVoice *voice, SsdWavePatch *patch, SsdWaveBank *bank) {
    SsdWaveSample *wave = &bank->samples[patch->wave_index];
    voice->sample_start = wave->body_offset + bank->spu_address;
    voice->loop_start = voice->sample_start + wave->loop_offset;
    voice->key = patch->base_key;
    voice->note = patch->note + ((patch->base_key + patch->transpose) << 8);
    voice->effects = channel->effects & patch->hardware_effect;
    voice->adsr1 = patch->adsr1;
    voice->adsr2 = patch->adsr2;
    voice->release_rate = patch->adsr2 & SSD_ADSR2_RELEASE_RATE_MASK;
    voice->wave_index = patch->wave_index;
    voice->base_velocity = patch->velocity;
    voice->base_panpot = patch->pan;
    voice->base_note = patch->note;
    voice->velocity = patch->velocity * patch->velocity_offset;
    voice->events = SSD_VOICE_EVENT_PARAMETERS;
    voice->flags = SSD_VOICE_FLAG_ALL;
}

/* Keys off the debug channel's voices tagged with user_id. */
void x1_SsdDebWaveKeyoff(int user_id) {
    SsdChannel *channel = x1_SsdDebWork.channel;
    SsdVoice *voice = channel->voices;
    CpuDisableIntr();
    while (voice) {
        if (voice->user_id == user_id) {
            x1_SsdKeyoffChannelVoice(channel, voice);
            voice->user_id = 0;
        }
        voice = voice->next;
    }
    CpuEnableIntr();
}

void x1_SsdMidiDevSetMidiEvent(void) {}

/* Sets the hardware effect mask on the debug channel and on each of its voices. */
void x1_SsdMidiDevSetHWEffect(int device_id, int hardware_effect) {
    SsdChannel *channel = x1_SsdDebWork.channel;
    SsdVoice *voice = channel->voices;
    channel->effects = hardware_effect;
    while (voice) {
        voice->effects = hardware_effect;
        voice->flags |= 255;
        voice = voice->next;
    }
}

/* Replaces the stored effect with a copy of data and plays it. */
void x1_SsdDebAddEffect(const void *data, int size, int effect_id, short parameter) {
    if (x1_SsdDebWork.effect_data) {
        x1_ssd_SsdStopEffect(x1_SsdDebWork.effect_id, 0);
        x1_SsdDisposePtr(x1_SsdDebWork.effect_data);
    }
    x1_SsdDebWork.effect_data = x1_SsdNewPtr(size);
    x1_SsdMemoryCopy(x1_SsdDebWork.effect_data, data, size);
    x1_SsdDebWork.effect_id = effect_id;
    x1_SsdDebWork.selection.parameter = parameter;
    x1_SsdDebWork.data_size = size;
    x1_SsdDebPlayEffect();
}

/* Plays the stored effect as a normal sequence effect in the selected bank. */
void x1_SsdDebPlayEffect(void) {
    SsdEffectPlayParam parameters[1];
    SsdEffectEntry *data = x1_SsdDebWork.effect_data;
    if (data) {
        SsdSequence *sequence = x1_SsdWork.effect_sequence;
        unsigned char track_count;
        parameters->mode = 0;
        parameters->start_track = 0;
        parameters->effect_id = x1_SsdDebWork.effect_id;
        parameters->bank_id = x1_SsdDebWork.selection.bank_id;
        do {
            parameters->first_track = sequence->track_count - data->track_count;
        } while (0);
        track_count = data->track_count;
        parameters->priority = SSD_MIDI_VALUE_MAX;
        parameters->volume = SSD_MIDI_VALUE_MAX;
        parameters->pan = 63;
        parameters->track_count = track_count;
        parameters->flags = data->flags;
        parameters->effect_data = data;
        x1_SsdSaechSeqFreeTrack(parameters);
        x1_SsdPlaySeqEffectNormal(parameters);
    }
}

/* Returns a pointer to the terminating NUL of text. */
char *x1_NextTextPtr(char *text) {
    while (*text++) {
    }
    return text - 1;
}

/* Names of the SPU memory block types printed by the memory report. */
char x1_SsdSpuMemUnuseText[] = "Unuse";
char x1_SsdSpuMemSystemText[] = "System";
char x1_SsdSpuMemDriverText[] = "Driver";
char x1_SsdSpuMemStreamText[] = "Stream";
char x1_SsdSpuMemRevCore0Text[] = "RevCore0";
char x1_SsdSpuMemRevCore1Text[] = "RevCore1";
char x1_SsdSpuMemRevCore2Text[] = "RevCore2";
char x1_SsdSpuMemRevCore3Text[] = "RevCore3";
char x1_SsdSpuMemOWBlockText[] = "OWBlock";
char x1_SsdSpuMemWaveText[] = "Wave";
char x1_SsdSpuMemSampleText[] = "Sampling";

const char *x1_SsdSpuMemTypeTextTable[SSD_SPU_BLOCK_TYPE_COUNT] = {
    x1_SsdSpuMemUnuseText,
    x1_SsdSpuMemSystemText,
    x1_SsdSpuMemDriverText,
    x1_SsdSpuMemStreamText,
    x1_SsdSpuMemRevCore0Text,
    x1_SsdSpuMemRevCore1Text,
    x1_SsdSpuMemRevCore2Text,
    x1_SsdSpuMemRevCore3Text,
    x1_SsdSpuMemOWBlockText,
    x1_SsdSpuMemWaveText,
    x1_SsdSpuMemSampleText,
    0,
    0,
};
