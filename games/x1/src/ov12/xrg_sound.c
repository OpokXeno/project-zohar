/*
 * OV12 original TU 94: 0x00a4e8f0..0x00a4f280 (27 functions)
 */
#include "common.h"
#include "shared.h"
#include "ov12/rg_heap.h"
#include "main/xgl_cd.h"
#include "main/xgl_sound.h"
#include "ssd/ssd_dma.h"
#include "xrg_sound.h"

typedef struct {
    u64 first;
    u64 second;
    u32 third;
    u16 fourth;
    u8 terminator;
} SoundPathAlternatePrefix;

typedef struct {
    u64 first;
    u64 second;
} SoundPathStandardPrefix;

typedef union {
    char text[256];
    SoundPathAlternatePrefix alternate;
    SoundPathStandardPrefix standard;
} SoundPath;

const SoundPathAlternatePrefix x1_soundAlternateSequenceDirectory = {
    0x6d61795c61746164ULL, 0x6e735c6f746f6d61ULL, 0x6d735c64u, 0x5c64u, 0x00u,
};
static const char soundWaveBankExtension[8] = ".SWD";
const SoundPathStandardPrefix x1_soundStandardSequenceDirectory = {
    0x756f735c61746164ULL,
    0x5c646d735c646eULL,
};
static const char soundSequenceExtension[8] = ".SMD";
static const char soundSourcePath[24] = "../xrg_sound.euc.c";
static const char soundMiniBattleBankName[8] = "MINIBAT";
/* Scratch buffers the loaders borrow from the data heap. */
#define XRG_SOUND_BANK_BUFFER_SIZE 0x400000
#define XRG_SOUND_SEQUENCE_BUFFER_SIZE 0x200000

/* The effect bank the game's sound effects come from, and the effect id bit that selects it. */
#define XRG_SOUND_EFFECT_BANK 2
#define XRG_SOUND_EFFECT_ID_BANK 0x20000

#define XRG_SOUND_NO_SEQUENCE -1
#define XRG_SOUND_BGM_CHANNEL 0
#define XRG_SOUND_BGM_VOLUME 127
#define XRG_SOUND_BGM_FADE_TIME 100

/* Gain scale (128 is full), and the centred value (0x40) that a sound's volume and pan start at. */
#define XRG_SOUND_GAIN_MAX 128
#define XRG_SOUND_VOLUME_MAX 127
#define XRG_SOUND_CENTER 0x40

/* XrgSoundRingMoving picks one of this many sound ids by XrgSound::kind. */
#define XRG_SOUND_RING_KINDS 6

static int s_eLoadedSeq = XRG_SOUND_NO_SEQUENCE;
static int s_bNowPlaying = 0;

/* Sequence names, defined at the end of this file. */
extern const char x1_soundBattle1SequenceName[];
extern const char x1_soundBattle2SequenceName[];
extern const char x1_soundBattle3SequenceName[];
extern const char x1_soundUmnModeSequenceName[];

extern void x1_xglSoundLoadEffect(const char *bank_name, void *buffer, int mode);

/*
 * Reads the sequence's wave bank (.SWD) and sequence (.SMD) into buffer and sends them
 * to the sound driver. useAlternatePath selects the alternate directory.
 */
static int _LoadSequence(const char *sequenceName, void *buffer, int useAlternatePath) {
    int readResult;
    SoundPath path;

    if (sequenceName == 0 || buffer == 0) {
        x1_xglSoundSendSwd(0, -1);
        return x1_xglSoundSendSmd2(0, 0);
    }

    if (useAlternatePath != 0) {
        path.alternate.first = x1_soundAlternateSequenceDirectory.first;
        path.alternate.second = x1_soundAlternateSequenceDirectory.second;
        path.alternate.third = x1_soundAlternateSequenceDirectory.third;
        path.alternate.fourth = x1_soundAlternateSequenceDirectory.fourth;
        path.alternate.terminator = x1_soundAlternateSequenceDirectory.terminator;
        strcat(strcat(path.text, sequenceName), soundWaveBankExtension);
    } else {
        path.standard.first = x1_soundStandardSequenceDirectory.first;
        path.standard.second = x1_soundStandardSequenceDirectory.second;
        strcat(strcat(path.text, sequenceName), soundWaveBankExtension);
    }

    readResult = x1_xglCdReadFile(path.text, buffer, 0, 0);

    if (readResult > 0) {
        x1_xglSoundSendSwd(buffer, -1);
        while (x1_SsdSpuDmaCompleted(0) != 0) {
        }
    }

    if (useAlternatePath != 0) {
        path.alternate.first = x1_soundAlternateSequenceDirectory.first;
        path.alternate.second = x1_soundAlternateSequenceDirectory.second;
        path.alternate.third = x1_soundAlternateSequenceDirectory.third;
        path.alternate.fourth = x1_soundAlternateSequenceDirectory.fourth;
        path.alternate.terminator = x1_soundAlternateSequenceDirectory.terminator;
        strcat(strcat(path.text, sequenceName), soundSequenceExtension);
    } else {
        path.standard.first = x1_soundStandardSequenceDirectory.first;
        path.standard.second = x1_soundStandardSequenceDirectory.second;
        strcat(strcat(path.text, sequenceName), soundSequenceExtension);
    }

    readResult = x1_xglCdReadFile(path.text, buffer, 0, 0);

    if (readResult > 0) {
        return x1_xglSoundSendSmd2(buffer, 0);
    }
    return readResult;
}

/* Loads the mini battle effect bank through a temporary data-heap buffer and clears the sequence state. */
void x1_InitXrgSoundSystem(void) {
    void *scratch = x1_RgHeapAlloc(x1_InstanceOfRgHeapData(), XRG_SOUND_BANK_BUFFER_SIZE, soundSourcePath, 0x66);

    x1_xglSoundLoadEffect(soundMiniBattleBankName, scratch, XRG_SOUND_EFFECT_BANK);
    x1_RgHeapFree(x1_InstanceOfRgHeapData(), scratch, soundSourcePath, 0x6C);
    s_eLoadedSeq = XRG_SOUND_NO_SEQUENCE;
    s_bNowPlaying = 0;
}

/* Unloads the effect bank and the sequence data. */
void x1_DisposeXrgSoundSystem(void) {
    x1_xglSoundLoadEffect(0, 0, XRG_SOUND_EFFECT_BANK);
    _LoadSequence(0, 0, 0);
}

/* Loads the sequence for an XRG_SEQ_* id, unless it is already loaded; stops the BGM channel first. */
void x1__LoadSeq(int sequence) {
    void *buffer;

    if (sequence == s_eLoadedSeq) {
        return;
    }
    buffer = x1_RgHeapAlloc(x1_InstanceOfRgHeapData(), XRG_SOUND_SEQUENCE_BUFFER_SIZE, soundSourcePath, 0x84);
    s_bNowPlaying = 0;
    x1_xglSoundSequenceStop2(XRG_SOUND_BGM_CHANNEL);
    switch (sequence) {
    case XRG_SEQ_BATTLE1:
        _LoadSequence(x1_soundBattle1SequenceName, buffer, 1);
        s_eLoadedSeq = sequence;
        break;
    case XRG_SEQ_BATTLE2:
        _LoadSequence(x1_soundBattle2SequenceName, buffer, 1);
        s_eLoadedSeq = sequence;
        break;
    case XRG_SEQ_BATTLE3:
        _LoadSequence(x1_soundBattle3SequenceName, buffer, 1);
        s_eLoadedSeq = sequence;
        break;
    case XRG_SEQ_UMNMODE:
        _LoadSequence(x1_soundUmnModeSequenceName, buffer, 0);
        s_eLoadedSeq = sequence;
        break;
    }
    x1_RgHeapFree(x1_InstanceOfRgHeapData(), buffer, soundSourcePath, 0x9D);
}

/* Loads the sequence and starts it on the BGM channel unless it is already playing. */
void x1_XrgSoundSystemPlayBGM(int sequence) {
    x1__LoadSeq(sequence);
    if (s_eLoadedSeq != XRG_SOUND_NO_SEQUENCE && s_bNowPlaying == 0) {
        x1_xglSoundSequenceNormal2(XRG_SOUND_BGM_CHANNEL, XRG_SOUND_BGM_VOLUME);
        s_bNowPlaying = 1;
    }
}

void x1_XrgSoundSystemPlayJingle(void) {}

/* Fades out the BGM channel when a sequence is loaded. */
void x1_XrgSoundSystemStopSequence(void) {
    if (s_eLoadedSeq != XRG_SOUND_NO_SEQUENCE) {
        x1_xglSoundSequenceFadeOut2(XRG_SOUND_BGM_CHANNEL, XRG_SOUND_BGM_FADE_TIME);
        s_bNowPlaying = 0;
    }
}

/*
 * Forgets the loaded sequence. The body never reads sequenceId; the one caller
 * (rg_main.c _DisposeBattleDatas) passes 0, and the original prototype takes the argument.
 */
void x1_XrgSoundSystemDisposeSequence(int sequenceId) {
    s_eLoadedSeq = XRG_SOUND_NO_SEQUENCE;
}

void x1_XrgSoundSystemStop(void) {
    x1_xglSoundEffectStopBank(XRG_SOUND_EFFECT_BANK);
}

void x1_XrgSoundSystemRing(int soundId) {
    if (soundId > 0) {
        x1_xglSoundEffectNormalID(soundId, 0);
    }
}

void x1_XrgSoundSystemCursor(void) {
    x1_xglSoundEffectNormalID(SE_CURSOR, 0);
}

void x1_XrgSoundSystemOk(void) {
    x1_xglSoundEffectNormalID(SE_DECIDE, 0);
}

void x1_XrgSoundSystemCancel(void) {
    x1_xglSoundEffectNormalID(SE_CANCEL, 0);
}

void x1_XrgSoundSystemNG(void) {
    x1_xglSoundEffectNormalID(SE_BUZZER, 0);
}

static void _InitSound(XrgSound *sound, int kind) {
    if (sound != 0) {
        sound->kind = kind;
        sound->handle = 0;
        sound->cleared_word = 0;
        sound->volume = XRG_SOUND_CENTER;
        sound->pan = XRG_SOUND_CENTER;
    }
}

static void _DestructSound(void) {}

XrgSound *x1_CreateXrgSound(int unused, int kind) {
    XrgSound *sound;

    sound = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), sizeof(XrgSound), soundSourcePath, 253);
    _InitSound(sound, kind);
    return sound;
}

void x1_DisposeXrgSound(XrgSound *sound) {
    if (sound != 0) {
        _DestructSound();
        x1_RgHeapFree(x1_InstanceOfRgHeap(), sound, soundSourcePath, 0x107);
    }
}

/* Plays a sound effect id in the effect bank, with gain scaled by the sound's volume and its pan. */
static void _ring(XrgSound *sound, int soundId, int gain) {
    if (sound != 0) {
        if (soundId > 0) {
            x1_xglSoundEffectParamID(soundId | XRG_SOUND_EFFECT_ID_BANK, (gain * sound->volume) >> 7, sound->pan, 0);
        }
    }
}

static void _stop(XrgSound *sound, int soundId) {
    if (sound != 0) {
        if (soundId > 0) {
            x1_xglSoundEffectStopID(soundId | XRG_SOUND_EFFECT_ID_BANK, 0);
        }
    }
}

/* Sets the sound's volume from 0.0 to 1.0, clamped to that range. */
void x1_XrgSoundSetVolume(XrgSound *sound, float volume) {
    if (sound != 0) {
        float max_volume = 1.0f;

        if (volume < 0.0f) {
            volume = 0.0f;
        } else if (volume > max_volume) {
            volume = max_volume;
        }
        sound->volume = (int)(volume * (float)XRG_SOUND_VOLUME_MAX);
    }
}

/*
 * Plays the effect chosen by the sound's kind and records the timer. A nonzero forceRestart
 * restarts an effect that is already playing.
 */
void x1_XrgSoundRingMoving(XrgSound *sound, int forceRestart, float timer) {
    int soundEffectId = 0;

    if (sound != 0) {
        int restart = forceRestart != 0;

        if ((unsigned int)sound->kind < XRG_SOUND_RING_KINDS) {
            switch (sound->kind) {
            case 0: soundEffectId = (restart + 1) | XRG_SOUND_EFFECT_ID_BANK; break;
            case 4: soundEffectId = (restart + 5) | XRG_SOUND_EFFECT_ID_BANK; break;
            case 2: soundEffectId = (restart + 7) | XRG_SOUND_EFFECT_ID_BANK; break;
            case 5: soundEffectId = (restart + 3) | XRG_SOUND_EFFECT_ID_BANK; break;
            case 3: soundEffectId = (restart + 9) | XRG_SOUND_EFFECT_ID_BANK; break;
            case 1: soundEffectId = (restart + 11) | XRG_SOUND_EFFECT_ID_BANK; break;
            }
        }

        if (soundEffectId != 0) {
            int currentHandle = sound->handle;

            if (soundEffectId != currentHandle) {
                if (currentHandle == 0 || forceRestart != 0) {
                    x1_xglSoundEffectStopID(currentHandle, 0);
                    _ring(sound, soundEffectId, XRG_SOUND_GAIN_MAX);
                    sound->handle = soundEffectId;
                }
            }
            sound->timer = timer;
        }
    }
}

void x1_XrgSoundRingStopMoving(XrgSound *sound) {
    int handle;

    if (sound != 0) {
        handle = sound->handle;
        if (handle > 0) {
            x1_xglSoundEffectStopID(handle, 0);
            sound->handle = 0;
        }
    }
}

void x1_XrgSoundRing(XrgSound *sound, int soundId) {
    if (sound != 0) {
        if (soundId > 0) {
            _ring(sound, soundId, XRG_SOUND_GAIN_MAX);
        }
    }
}

void x1_XrgSoundRingVol(XrgSound *sound, int soundId, int gain) {
    if (sound != 0) {
        if (soundId > 0) {
            int maxGain = XRG_SOUND_GAIN_MAX;

            if (gain < 0) {
                gain = 0;
            } else if (gain > maxGain) {
                gain = maxGain;
            }
            _ring(sound, soundId, gain);
        }
    }
}

void x1_XrgSoundRingStop(XrgSound *sound, int soundId) {
    if (sound != 0) {
        if (soundId > 0) {
            _stop(sound, soundId);
        }
    }
}

/* Counts the sound's timer down by dt and stops its effect when it runs out. A timer of 1e8 never runs out. */
void x1_XrgSoundPassTime(XrgSound *sound, float dt) {
    if (sound != 0) {
        if (sound->timer != 1e8f) {
            sound->timer -= dt;
            if (sound->timer < 0.0f) {
                if (sound->handle != 0) {
                    x1_xglSoundEffectStopID(sound->handle, 0);
                    sound->handle = 0;
                }
            }
        }
    }
}

const char x1_soundBattle1SequenceName[8] = "BATTLE1";

const char x1_soundBattle2SequenceName[8] = "BATTLE2";

const char x1_soundBattle3SequenceName[8] = "BATTLE3";

const char x1_soundUmnModeSequenceName[16] = "Umnmode";
