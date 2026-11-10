#include "common.h"

#include "ssd_init.h"
#include "main/ssd_2.h"
#include "ssd/ssd_mem.h"
#include "ssd/ssd_musc.h"
#include "ssd/ssd_out.h"
#include "ssd/ssd_seq.h"

/* Defined in the driver's ssd_seq.c. No driver header declares them. */
void x1_ssd_SsdSetSeqNoteFader(int id, int track, short fader);
void x1_ssd_SsdSetSeqPanpotFader(int id, int track, signed char fader);
void x1_ssd_SsdGetTimeCode(unsigned int ticks, SsdTimeCode *timeCode);

/* Plays the music data at once. Returns the driver's result. */
int x1_SsdPlaySequence(void *sequence, int volume, int fade) {
    RSSD_CALL_VALUE(x1_ssd_SsdPlaySequence(sequence, volume, fade));
    return x1_RssdResultValue();
}

/*
 * Adds music data to the driver, which copies it, and returns the driver's result: the
 * sequence id or a negative error. The reply also holds the free size and the block count
 * of the driver's memory after the call.
 */
int x1_SsdAddSequenceData(void *data) {
    RssdRpcResponse *reply = x1_RssdCallBegin(1);

    if (reply != 0) {
        reply->value = x1_ssd_SsdAddSequenceData(data);
        reply->arguments[0] = x1_ssd_SsdGetMemoryFreeSize();
        reply->arguments[1] = x1_SsdGetMemoryBlockCount();
        x1_RssdCallEnd();
    }
    return x1_RssdResultValue();
}

int x1_SsdAddSeqEffectData(void *data) {
    RssdRpcResponse *reply = x1_RssdCallBegin(1);

    if (reply != 0) {
        reply->value = x1_ssd_SsdAddSeqEffectData(data);
        reply->arguments[0] = x1_ssd_SsdGetMemoryFreeSize();
        reply->arguments[1] = x1_SsdGetMemoryBlockCount();
        x1_RssdCallEnd();
    }
    return x1_RssdResultValue();
}

/* The call counts as one that reports a value, but the driver's side stored none: the reply's value is 0. */
int x1_SsdDisposeSequence(int sequence) {
    if (x1_RssdCallBegin(1) != 0) {
        x1_ssd_SsdDisposeSequence(sequence);
        x1_RssdCallEnd();
    }
    return 0;
}

void x1_SsdStartSequence(int sequence, int volume, int fade) {
    RSSD_CALL(x1_ssd_SsdStartSequence(sequence, volume, fade));
}

void x1_SsdResumeSequence(int sequence, int volume, int duration) {
    x1_SsdSetSeqMasterVolume(sequence, volume, duration);
}

void x1_SsdStopSequence(int sequence) {
    RSSD_CALL(x1_ssd_SsdStopSequence(sequence));
}

void x1_SsdPauseSequence(int sequence, int fade) {
    RSSD_CALL(x1_ssd_SsdPauseSequence(sequence, fade));
}

int x1_SsdGetSeqPlayStatus(int sequence) {
    RSSD_CALL_VALUE(x1_ssd_SsdGetSeqPlayStatus(sequence));
    return x1_RssdResultValue();
}

void x1_SsdSetSeqMasterTempo(int sequence, int tempo, int duration) {
    RSSD_CALL(x1_ssd_SsdSetSeqMasterTempo(sequence, tempo, duration));
}

void x1_SsdSetSeqMasterVolume(int sequence, int volume, int duration) {
    RSSD_CALL(x1_ssd_SsdSetSeqMasterVolume(sequence, volume, duration));
}

void x1_SsdSetSeqMasterNote(int sequence, int note, int duration) {
    RSSD_CALL(x1_ssd_SsdSetSeqMasterNote(sequence, note, duration));
}

void x1_SsdSetSeqMasterPanpot(int sequence, int panpot, int duration) {
    RSSD_CALL(x1_ssd_SsdSetSeqMasterPanpot(sequence, panpot, duration));
}

void x1_SsdSetSeqNoteFader(int sequence, int track, int note) {
    RSSD_CALL(x1_ssd_SsdSetSeqNoteFader(sequence, track, (short)note));
}

void x1_SsdSetSeqVolumeFader(int sequence, int track, int volume) {
    RSSD_CALL(x1_ssd_SsdSetSeqVolumeFader(sequence, track, volume));
}

void x1_SsdSetSeqPanpotFader(int sequence, int track, int panpot) {
    RSSD_CALL(x1_ssd_SsdSetSeqPanpotFader(sequence, track, (signed char)panpot));
}

void x1_SsdSetSequenceOutputVolume(int volume, int unused) {
    RSSD_CALL(x1_ssd_SsdSetSequenceOutputVolume(volume, unused));
}

void x1_SsdSetEffectOutVolume(int volume, int unused) {
    RSSD_CALL(x1_SsdSetEffectOutputVolume(volume, unused));
}

void x1_SsdSetSeqPatchNumber(int sequence, int patch) {
    RSSD_CALL(x1_ssd_SsdSetSeqPatchNumber(sequence, patch));
}

/* patch is a track patch set: a 4-byte header with the entry count, then 8 bytes per entry. */
void x1_SsdSetTrackPatchSet(int sequence, void *patch) {
    RSSD_CALL(x1_ssd_SsdSetTrackPatchSet(sequence, patch));
}

void x1_SsdSetSeqMute(int sequence, int mute) {
    RSSD_CALL(x1_ssd_SsdSetSeqMute(sequence, mute));
}

/*
 * Converts a count of driver ticks into hours, minutes, seconds and frames. The original
 * computed this in the main program with the tick rate the driver had reported at start,
 * 500 per second, which is the rate the driver's own function of this name uses.
 */
void x1_SsdGetTimeCode(unsigned int ticks, struct SsdTimeCode *time_code) {
    x1_ssd_SsdGetTimeCode(ticks, time_code);
}

void x1_SsdSetSeqSignal(int sequence, int signal) {
    RSSD_CALL(x1_ssd_SsdSetSeqSignal(sequence, signal));
}
