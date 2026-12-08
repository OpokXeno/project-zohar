#ifndef INCLUDE_MAIN_SOUND_DRIVER_H
#define INCLUDE_MAIN_SOUND_DRIVER_H

#include "main/se_volume.h"

/* Functions of src/main/sound_driver.c that other files call. */

struct X2SndStream;

/* One sound slot: a stream player and its output level. The original kept the handle of its
 * stream library here (16 bytes in all) and gave the create call the work buffer and its size. */
typedef struct SoundSlot {
    struct X2SndStream *stream; /* the stream player, null before the first reopen */
    struct {
        unsigned char *buffer; /* the voice's work buffer, carved from WorkEnd */
        int buffer_size;
    } create;        /* what the create call takes */
    VolumeRamp ramp; /* +0x0C */
} SoundSlot;

/* The sound control block: a 16-byte head with the song number, the levels and the master volume
 * ramp, then the two sound slots (the label soundSlots is slots[0]). The original also viewed the
 * block as three slot records, the head having a slot's size there; with the port's pointer sizes
 * the head is smaller, and the code addresses the slots directly. */
typedef struct SoundControl {
    unsigned char
        initialized; /* +0x00: soundInitIfNeeded flushes the MIDI batch queue while this is 0; nothing sets it */
    unsigned char unmodeled_01[2];
    unsigned char song;          /* +0x03: number of the loaded song (seBgmLoad) */
    unsigned char master_volume; /* +0x04: scales every level */
    unsigned char master_level;  /* +0x05: default master (music) level */
    unsigned char voice_level;   /* +0x06: default voice level */
    unsigned char slot_level;    /* +0x07: default sound slot level */
    unsigned char unmodeled_08[4];
    VolumeRamp master_ramp; /* +0x0C */
    SoundSlot slots[2];     /* +0x10 */
} SoundControl;

extern SoundControl x2_soundCtrl;
extern SoundSlot soundSlots[];

int x2_soundDriverReset(void);
int x2_soundDriverResetKeepVoice(int unit, int slot, int note);
int x2_soundDriverResetKeepSkipSe(void);
void x2_soundStereoSet(int flag);
void x2_soundApplySettings(void);
void x2_soundSetMuted(int muted);
void x2_soundSlotSetPause(int index, int value);
void x2_soundSlotSetPauseIfNotHeld(int index, int value);
/* The state of slot index's stream player (X2_SND_STREAM_ in x2_sound.h), or -1 for an invalid index. */
int x2_soundSlotStatus(int index);
/* Starts the ADX file at the game path `path` (sound\adx\<name>.adx, as adxSetSlotFile builds it) on slot index. */
void x2_soundSlotStartFile(int index, const char *path);
int x2_soundSlotLoopCountGet(int index);
void x2_soundSlotStartKey(int index, const char *path);
void x2_soundSetDefaults(void);
int x2_soundSlotSetVolume(int index, int level, int extra);
void x2_soundSlotStop(int index);
int x2_soundSlotsRestart(void);
int x2_soundSlotReopen(int index);
void x2_soundSlotsReopen(void);
void x2_soundInitIfNeeded(void);
void x2_soundDriverInit(void);
/* Gives the ADX file name (looked up under adxPathPrefix) to the sound slot index to play. */
void x2_adxSetSlotFile(int index, const char *name);

#endif /* INCLUDE_MAIN_SOUND_DRIVER_H */
