/* header_harvest: hand-maintained (its types and prototypes are written by hand; the harvest would drop them). */
#ifndef INCLUDE_MAIN_SOUND_DRIVER_H
#define INCLUDE_MAIN_SOUND_DRIVER_H

/* The volume ramp (its layout is in se_volume.c); the record block uses it for the effect return level. */
typedef struct VolumeRamp VolumeRamp;

#include "main/se_volume.h"
#include "x3_sound.h"

void x3_seVoiceStartDefault(unsigned int voice);
/* Marks every channel that `id` occupies for stopping. */
void x3_soundIdVoicesReset(int id);
/* Sends driver command 0xA0000100 and clears the channel states. */
void x3_soundChannelsReset(void);
/* Like x3_soundChannelsReset, except any channel actively playing `keepCue` is left untouched. */
void x3_soundChannelsResetKeepCue(int keepCue);
/* Starts the sound id at volume and pan (-1 keeps a value); returns the voice handle. */
int x3_soundCueStart(int id, int volume, int pan);
/* The slot records of the sound record block. */
#define SOUND_SLOT_RECORDS 4
/* One sound slot: its ADX player and the work buffer the game gives it (the buffer marks the slot open, the port's
 * player does not use it). The original's 16-byte record held a player handle in place of the pointer. */
typedef struct SoundSlot {
    X3SndStream *stream;
    struct {
        unsigned char *voiceWorkBuffer; /* the voice's work buffer, carved from WorkEnd */
        int voiceWorkSize;
    } voiceWork;     /* what the create call takes */
    VolumeRamp ramp; /* +0x0C */
} SoundSlot;
/* Sound channels 1..63 (channel 0 is not used). */
#define SOUND_CHANNEL_COUNT 64
/* One sound channel's state word: state in the second byte, a counter in the first. */
typedef union SoundChannelState {
    int word;
    unsigned short half; /* counter | state << 8 */
    struct {
        unsigned char counter;
        unsigned char state;
        unsigned char volume; /* the cue's start volume (soundCueStart) */
        unsigned char pan;    /* the cue's start pan */
    } bytes;
} SoundChannelState;

/* Channels in the assignment table of the record block (soundApplySettings counts its channel states with
 * SOUND_CHANNEL_COUNT). */
#define SOUND_ASSIGN_COUNT 0x118
/* The songs with a swapped channel bank keep three banks of SOUND_BANK_CHANNELS channels from
 * SOUND_LIVE_BANK in the save area from SOUND_SAVED_BANK, which runs past the channel table. */
#define SOUND_BANK_CHANNELS 24
#define SOUND_LIVE_BANK 0x60
#define SOUND_SAVED_BANK 0x100
#define SOUND_CHANNEL_SLOTS (SOUND_ASSIGN_COUNT + 2 * SOUND_BANK_CHANNELS)
typedef struct SoundRecordBlock {
    unsigned char master_volume; /* +0x00: the music scale: scales the level of slot 0 */
    unsigned char volumeLevels[3];
    unsigned char layoutMode; /* +0x04: the sound layout mode (selects the bank slot boundary row, soundBankSlotBounds);
                                 0xFF none */
    unsigned char unmodeled_05[3];
    unsigned char *driver_work;                           /* +0x08: the driver work area sSoundDriverWork */
    VolumeRamp effectReturnRamp;                          /* +0x0C: the ramp of the effect (reverb) return level */
    unsigned int channelAssign[SOUND_CHANNEL_SLOTS];      /* +0x10: id << 24 | kind << 16 | group << 8 | index */
    SoundChannelState channelStates[SOUND_CHANNEL_COUNT]; /* +0x530: indexed by channel (1..63; 0 unused) */
    SoundSlot soundSlotRecords[SOUND_SLOT_RECORDS];       /* +0x630 */
} SoundRecordBlock;
extern SoundRecordBlock x3_gSoundRecordBlock;
/* The slot record of soundSlotNumber when it is in range and has a work buffer, else 0. */
SoundSlot *x3_soundSlotGet(int soundSlotNumber);
void x3_soundSlotsReset(void);
void x3_soundSlotStop(int soundSlotNumber);
void x3_soundSlotStartNumbered(int soundSlotNumber, const char *fileNumber);
void x3_soundSlotSetPause(int soundSlotNumber, int level);
int x3_soundSlotSetVolume(int soundSlotNumber, int level, int rampStep);

void x3_soundDriverSetStreamMode(s32 streamEnable);
/* The ADX player of a sound slot, or null. */
X3SndStream *x3_soundSlotStream(int soundSlotNumber);
/* The state word of the channel that a voice handle names with its low byte. */
SoundChannelState x3_soundHandleChannelState(int handle);

int x3_seBankBusy(int id);

/* Switches to the sound layout mode `mode` (which bank slot boundaries apply and how SNDF divides its memory; not a
 * music selection): stops the channels, passes the mode's pair list on as a table and, for the modes with a swapped
 * bank (1, 2 and 4), saves the live bank of the old mode and restores the
 * saved bank for the new one. */
void x3_soundLayoutModeSelect(int mode);

/* A negative driver status resets the channel states (soundChannelsReset). */
void x3_soundDriverCheckStatus(s32 driverStatus);

/* Sends driver command 0xA0000500 for a nonzero outputSelect, else 0xA0000600 (soundDriverSendCommand on channel 0). */
void x3_soundDriverSetOutputMode(s32 outputSelect);

/* Sets the driver level (soundVoicePause) of the slot's voice only while its ramp holds no pause level (ramp.set_level
 * 0). */
void x3_soundSlotSetLevelIfStill(s32 soundSlotNumber, s32 level);

/* Starts the voice through soundCueStart at volume 127 and pan 0xFFFF and returns its channel handle. */
s32 x3_seVoiceStartDriver(s32 voice);

/* Ramps the effect return level (effect_return_ramp) towards level (a level above 0x7FFF goes through
 * gSoundVolumeCurve) and writes it. */
s32 x3_soundEffectReturnRamp(s32 level, s32 levelPerStep);

#endif /* INCLUDE_MAIN_SOUND_DRIVER_H */
