#include "ssd/ssd_voic.h"
#include "ssd/ssd_chan.h"
#include "ssd/ssd_data.h"
#include "ssd/ssd_dev.h"
#include "ssd/ssd_init.h"

void x1_SsdKeyoffUnlinkVoice(SsdVoice *voice);
void x1_SsdCutoffVoice(SsdVoice *voice);

/* Clears the per-core switch words and gives every voice its index, core and number. */
void x1_SsdInitVoiceManager(void) {
    int i;
    int core;
    int index;
    for (i = 0; i < SSD_CORE_COUNT; ++i) {
        sceSdSetSwitch(i | SD_S_KOFF, SSD_CORE_VOICE_MASK);
        x1_SsdWork.cores.switches.key_on[i] = 0;
        x1_SsdWork.cores.switches.key_off[i] = 0;
        x1_SsdWork.cores.switches.cutoff[i] = 0;
        x1_SsdWork.cores.switches.pitch_modulation[i] = 0;
        x1_SsdWork.cores.switches.noise[i] = 0;
        x1_SsdWork.cores.switches.reverb_mix[i] = 0;
        x1_SsdWork.cores.switches.dry_mix[i] = 0;
    }
    x1_SsdWork.cores.switches.active_voices = 0;
    index = 0;
    for (core = 0; core < SSD_CORE_COUNT; ++core) {
        for (i = 0; i < SSD_CORE_VOICE_COUNT; ++i) {
            x1_SsdWork.voices[index].index = index;
            x1_SsdWork.voices[index].number = i;
            x1_SsdWork.voices[index].core = core;
            x1_SsdWork.voices[index].state = 0;
            x1_SsdWork.voices[index].allocation.priority = 0;
            ++index;
        }
    }
}

/*
 * Chooses and unlinks the voice for a key-on within range. Allocation mode 2 takes
 * range->first only when its priority is below the channel's, else returns null.
 * Other modes take the lowest-priority voice in the range.
 */
SsdVoice *x1_SsdGetKeyonVoice(SsdChannel *channel, SsdVoiceRange *range) {
    SsdVoice *voice;
    int i;
    unsigned int priority;
    int selected;
    switch (channel->allocation_mode) {
    case 2:
        voice = channel->voices;
        if (voice != 0)
            return voice;
        voice = &x1_SsdWork.voices[range->first];
        priority = (channel->priority << 16) + SSD_VOICE_PRIORITY_ACTIVE;
        if (voice->allocation.priority < priority)
            x1_SsdUnlinkChannelVoice(voice);
        else
            voice = 0;
        return voice;
    case 1:
        voice = channel->voices;
        if (voice != 0)
            return voice;
        break;
    case 0:
    default: break;
    }
    i = range->first;
    priority = (channel->priority << 16) + SSD_VOICE_PRIORITY_ACTIVE;
    selected = range->last;
    for (; i <= range->last; ++i) {
        unsigned int candidate = x1_SsdWork.voices[i].allocation.priority;
        if (candidate < priority) {
            selected = i;
            if (candidate == 0)
                break;
            priority = candidate;
        }
    }
    i = selected;
    if (selected >= SSD_VOICE_COUNT) {
        voice = 0;
    } else {
        voice = &x1_SsdWork.voices[i];
        x1_SsdUnlinkChannelVoice(voice);
    }
    return voice;
}

/* Marks a voice active with its flags fully set, and queues key-on for its hardware voice. */
void x1_SsdKeyonVoice(SsdVoice *voice) {
    int core;
    unsigned int mask;
    voice->allocation.priority |= SSD_VOICE_PRIORITY_ACTIVE;
    voice->flags = SSD_VOICE_FLAG_ALL;
    core = voice->core;
    mask = 1 << voice->number;
    x1_SsdWork.cores.switches.key_off[core] &= ~mask;
    x1_SsdWork.cores.switches.cutoff[core] &= ~mask;
    x1_SsdWork.cores.switches.key_on[core] |= mask;
}

/* Moves a voice's key bit from the key-on word to the key-off word. */
void x1_SsdKeyoffUnlinkVoice(SsdVoice *voice) {
    unsigned int mask;
    int core;
    voice->allocation.priority = (unsigned char)voice->allocation.priority;
    mask = 1 << voice->number;
    core = voice->core;
    x1_SsdWork.cores.switches.key_on[core] &= ~mask;
    x1_SsdWork.cores.switches.key_off[core] |= mask;
}

/* Moves a voice's key bit from the key-on word to the cutoff word. */
void x1_SsdCutoffUnlinkVoice(SsdVoice *voice) {
    unsigned int mask;
    int core;
    voice->allocation.priority = (unsigned char)voice->allocation.priority;
    mask = 1 << voice->number;
    core = voice->core;
    x1_SsdWork.cores.switches.key_on[core] &= ~mask;
    x1_SsdWork.cores.switches.cutoff[core] |= mask;
}

/* Clears the voice's key-on bit and sets its cutoff bit. */
void x1_SsdCutoffVoice(SsdVoice *voice) {
    unsigned int mask;
    int core;
    voice->allocation.priority &= SSD_VOICE_PRIORITY_KEYOFF_MASK;
    mask = 1 << voice->number;
    core = voice->core;
    x1_SsdWork.cores.switches.key_on[core] &= ~mask;
    x1_SsdWork.cores.switches.cutoff[core] |= mask;
}

/* Clears the voice's key-on bit and sets its key-off bit. */
void x1_SsdKeyoffVoice(SsdVoice *voice) {
    unsigned int mask;
    int core;
    voice->allocation.priority &= SSD_VOICE_PRIORITY_KEYOFF_MASK;
    mask = 1 << voice->number;
    core = voice->core;
    x1_SsdWork.cores.switches.key_on[core] &= ~mask;
    x1_SsdWork.cores.switches.key_off[core] |= mask;
}

/* Writes the dirty parameters of every active voice to the SPU, then applies the switches. */
void x1_SsdSetVoiceKeyon(void) {
    unsigned short changes[2];
    SsdVoice *voice = x1_SsdWork.voices;
    int i;
    int core;
    int hardware_voice;
    unsigned short dirty;
    unsigned int mask;
    changes[1] = 0;
    changes[0] = 0;
    /* Push each dirty active voice's parameters to its hardware voice. */
    for (i = 0; i < SSD_VOICE_COUNT; ++i) {
        if (voice->allocation.priority & SSD_VOICE_PRIORITY_ACTIVE) {
            dirty = voice->flags;
            if (dirty != 0) {
                core = voice->core;
                hardware_voice = voice->number << 1;
                if (dirty & SSD_VOICE_FLAG_VOLUME) {
                    sceSdSetParam(core | hardware_voice | SD_VP_VOLL, voice->left_volume);
                    sceSdSetParam(core | hardware_voice | SD_VP_VOLR, voice->right_volume);
                }
                if (dirty & SSD_VOICE_FLAG_PITCH)
                    sceSdSetParam(core | hardware_voice | SD_VP_PITCH, voice->pitch);
                if (dirty & SSD_VOICE_FLAG_SAMPLE_ADDRESS)
                    sceSdSetAddr(core | hardware_voice | SD_VA_SSA, voice->sample_start);
                if (dirty & SSD_VOICE_FLAG_ADSR1)
                    sceSdSetParam(core | hardware_voice | SD_VP_ADSR1, voice->adsr1);
                if (dirty & SSD_VOICE_FLAG_ADSR2)
                    sceSdSetParam(core | hardware_voice | SD_VP_ADSR2, voice->adsr2);
                if (dirty & SSD_VOICE_FLAG_EFFECTS) {
                    mask = 1 << voice->number;
                    if (dirty & SSD_VOICE_FLAG_PITCH_MOD) {
                        changes[core] |= SSD_VOICE_FLAG_PITCH_MOD;
                        if (voice->effects & SSD_VOICE_EFFECT_PITCH_MOD)
                            x1_SsdWork.cores.switches.pitch_modulation[core] |= mask;
                        else
                            x1_SsdWork.cores.switches.pitch_modulation[core] &= ~mask;
                    }
                    if (dirty & SSD_VOICE_FLAG_NOISE) {
                        changes[core] |= SSD_VOICE_FLAG_NOISE;
                        if (voice->effects & SSD_VOICE_EFFECT_NOISE)
                            x1_SsdWork.cores.switches.noise[core] |= mask;
                        else
                            x1_SsdWork.cores.switches.noise[core] &= ~mask;
                    }
                    if (dirty & SSD_VOICE_FLAG_REVERB) {
                        changes[core] |= SSD_VOICE_FLAG_REVERB;
                        if (voice->effects & SSD_VOICE_EFFECT_REVERB)
                            x1_SsdWork.cores.switches.reverb_mix[core] |= mask;
                        else
                            x1_SsdWork.cores.switches.reverb_mix[core] &= ~mask;
                    }
                    if (dirty & SSD_VOICE_FLAG_DRY) {
                        changes[core] |= SSD_VOICE_FLAG_DRY;
                        if (voice->effects & SSD_VOICE_EFFECT_DRY)
                            x1_SsdWork.cores.switches.dry_mix[core] |= mask;
                        else
                            x1_SsdWork.cores.switches.dry_mix[core] &= ~mask;
                    }
                }
                voice->flags = 0;
            }
        }
        ++voice;
    }
    /* Apply the changed effect switches, then send each core's pending key-on bits. */
    for (core = 0; core < SSD_CORE_COUNT; ++core) {
        if (changes[core] & SSD_VOICE_FLAG_EFFECTS) {
            if (changes[core] & SSD_VOICE_FLAG_PITCH_MOD)
                sceSdSetSwitch(core | SD_S_PMON, x1_SsdWork.cores.switches.pitch_modulation[core]);
            if (changes[core] & SSD_VOICE_FLAG_NOISE)
                sceSdSetSwitch(core | SD_S_NON, x1_SsdWork.cores.switches.noise[core]);
            if (changes[core] & SSD_VOICE_FLAG_REVERB) {
                sceSdSetSwitch(core | SD_S_VMIXEL, x1_SsdWork.cores.switches.reverb_mix[core]);
                sceSdSetSwitch(core | SD_S_VMIXER, x1_SsdWork.cores.switches.reverb_mix[core]);
            }
            if (changes[core] & SSD_VOICE_FLAG_DRY) {
                sceSdSetSwitch(core | SD_S_VMIXL, x1_SsdWork.cores.switches.dry_mix[core]);
                sceSdSetSwitch(core | SD_S_VMIXR, x1_SsdWork.cores.switches.dry_mix[core]);
            }
        }
        if (x1_SsdWork.cores.switches.key_on[core] != 0) {
            sceSdSetSwitch(core | SD_S_KON, x1_SsdWork.cores.switches.key_on[core]);
            x1_SsdWork.cores.switches.key_on[core] = 0;
        }
    }
}

/*
 * Applies pending key-offs per core. Cut-off voices first get their ADSR2 low bits
 * set to 0x66; the key-off switch write then clears both pending masks.
 */
void x1_SsdSetVoiceKeyoff(void) {
    int core;
    int voice;
    unsigned int bits;
    for (core = 0; core < SSD_CORE_COUNT; ++core) {
        bits = x1_SsdWork.cores.switches.cutoff[core];
        if (bits != 0) {
            for (voice = 0; voice < SSD_CORE_VOICE_COUNT; ++voice) {
                if (bits & (1 << voice)) {
                    unsigned short entry = core | (voice << 1) | SD_VP_ADSR2;
                    unsigned short adsr = sceSdGetParam(entry);
                    sceSdSetParam(entry, (adsr & 0xffc0) | 0x66);
                }
            }
        }
        bits |= x1_SsdWork.cores.switches.key_off[core];
        if (bits != 0) {
            sceSdSetSwitch(core | SD_S_KOFF, bits);
            x1_SsdWork.cores.switches.key_off[core] = x1_SsdWork.cores.switches.cutoff[core] = 0;
        }
    }
}

/* Converts a note to a pitch: looks up the pitch table, then shifts the value by a key-table term. */
int x1_SsdNoteToPitch(int note) {
    int key = x1_SsdAllKeyTable[(unsigned)(note & 0x7fff) >> 8];
    int pitch;
    int distance;
    unsigned normalized;
    note &= 0xff;
    do {
        note += (key & 0xf) << 8;
    } while (0);
    pitch = x1_SsdAllPitchTable[note];
    distance = 6 - (key >> 4);
    normalized = (unsigned)distance;
    distance >>= 31;
    normalized = (normalized ^ ((unsigned)distance & 224U)) & 255U;
    do {
        return (pitch) >> (normalized);
    } while (0);
}

/* Applies the release attribute to every voice, sends key-off to both cores and unlinks all voices. */
void x1_SsdCompellingKeyoff(void) {
    int i;
    SsdVoice *voice;
    for (i = 0; i < SSD_VOICE_COUNT; ++i) {
        x1_SsdSetVoiceRRAttr(i, 6, 3);
    }
    sceSdSetSwitch(0 | SD_S_KOFF, SSD_CORE_VOICE_MASK);
    sceSdSetSwitch(1 | SD_S_KOFF, SSD_CORE_VOICE_MASK);
    voice = x1_SsdWork.voices;
    for (i = 0; i < SSD_VOICE_COUNT; ++i) {
        x1_SsdUnlinkChannelVoice(voice);
        ++voice;
    }
}

/*
 * Computes the left and right output volumes from a volume and a pan value.
 * The volume is squared first; mono output uses one level for both sides.
 */
void x1_SsdCalcDirectVoiceVolume(short output[2], int volume, int pan) {
    int left;
    int right;
    volume *= volume;
    pan = (pan - 1) << 8;
    if (pan > SSD_PAN_RANGE)
        pan = SSD_PAN_RANGE;
    if (pan < 0)
        pan = 0;
    if (x1_SsdWork.output_mode) {
        if (pan < SSD_PAN_CENTER) {
            right = pan * SSD_PAN_CENTER_GAIN / SSD_PAN_CENTER;
            left = SSD_PAN_UNITY_GAIN - pan * SSD_PAN_ATTENUATION / SSD_PAN_CENTER;
        } else {
            pan = SSD_PAN_RANGE - pan;
            left = pan * SSD_PAN_CENTER_GAIN / SSD_PAN_CENTER;
            right = SSD_PAN_UNITY_GAIN - pan * SSD_PAN_ATTENUATION / SSD_PAN_CENTER;
        }
        left = left * volume >> 15;
        right = right * volume >> 15;
    } else {
        right = volume * SSD_PAN_CENTER_GAIN >> 15;
        left = right;
    }
    output[0] = left & 0x7fff;
    output[1] = right & 0x7fff;
}
