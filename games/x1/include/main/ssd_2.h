#ifndef INCLUDE_MAIN_SSD_2_H
#define INCLUDE_MAIN_SSD_2_H

#include "shared.h"

struct SsdTimeCode;

/* Functions and data used by other translation units. */
int x1_SsdPlaySequence(void *sequence, int volume, int fade);
int x1_SsdAddSequenceData(void *data);
int x1_SsdAddSeqEffectData(void *data);
int x1_SsdDisposeSequence(int sequence);
void x1_SsdStartSequence(int sequence, int volume, int fade);
void x1_SsdResumeSequence(int sequence, int volume, int duration);
void x1_SsdStopSequence(int sequence);
void x1_SsdPauseSequence(int sequence, int fade);
int x1_SsdGetSeqPlayStatus(int sequence);
void x1_SsdSetSeqMasterTempo(int sequence, int tempo, int duration);
void x1_SsdSetSeqMasterVolume(int sequence, int volume, int duration);
void x1_SsdSetSeqMasterNote(int sequence, int note, int duration);
void x1_SsdSetSeqMasterPanpot(int sequence, int panpot, int duration);
void x1_SsdSetSeqNoteFader(int sequence, int track, int note);
void x1_SsdSetSeqVolumeFader(int sequence, int track, int volume);
void x1_SsdSetSeqPanpotFader(int sequence, int track, int panpot);
void x1_SsdSetSequenceOutputVolume(int volume, int unused);
void x1_SsdSetEffectOutVolume(int volume, int unused);
void x1_SsdSetSeqPatchNumber(int sequence, int patch);
void x1_SsdSetTrackPatchSet(int sequence, void *patch);
void x1_SsdSetSeqMute(int sequence, int mute);
void x1_SsdGetTimeCode(unsigned int ticks, struct SsdTimeCode *time_code);
void x1_SsdSetSeqSignal(int sequence, int signal);

#endif /* INCLUDE_MAIN_SSD_2_H */
