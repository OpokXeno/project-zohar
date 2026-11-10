#ifndef INCLUDE_OV12_XRG_SOUND_H
#define INCLUDE_OV12_XRG_SOUND_H

/* A ring sound-effect object; the layout is private to src/ov12/xrg_sound.c. */
typedef struct XrgSound XrgSound;

/* Background sequences XrgSoundSystemPlayBGM loads. */
#define XRG_SEQ_BATTLE1 0
#define XRG_SEQ_BATTLE2 1
#define XRG_SEQ_BATTLE3 2
#define XRG_SEQ_UMNMODE 3

/* Functions and data used by other translation units. */
void x1_InitXrgSoundSystem(void);
void x1_DisposeXrgSoundSystem(void);
void x1__LoadSeq(int sequence);
void x1_XrgSoundSystemPlayBGM(int sequence);
void x1_XrgSoundSystemPlayJingle(void);
void x1_XrgSoundSystemStopSequence(void);
void x1_XrgSoundSystemDisposeSequence(int sequenceId);
void x1_XrgSoundSystemStop(void);
void x1_XrgSoundSystemRing(int soundId);
void x1_XrgSoundSystemCursor(void);
void x1_XrgSoundSystemOk(void);
void x1_XrgSoundSystemCancel(void);
void x1_XrgSoundSystemNG(void);
XrgSound *x1_CreateXrgSound(int unused, int kind);
void x1_DisposeXrgSound(XrgSound *sound);
void x1_XrgSoundSetVolume(XrgSound *sound, float volume);
void x1_XrgSoundRingMoving(XrgSound *sound, int forceRestart, float timer);
void x1_XrgSoundRingStopMoving(XrgSound *sound);
void x1_XrgSoundRing(XrgSound *sound, int soundId);
void x1_XrgSoundRingVol(XrgSound *sound, int soundId, int gain);
void x1_XrgSoundRingStop(XrgSound *sound, int soundId);
void x1_XrgSoundPassTime(XrgSound *sound, float dt);

#endif /* INCLUDE_OV12_XRG_SOUND_H */
