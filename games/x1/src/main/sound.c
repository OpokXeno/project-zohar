#include "common.h"
#include "main/jni.h"
#include "main/xgl_sound.h"

/*
 * The natives of xeno/Sound. Every native receives the calling script thread, the argument
 * slots and the result slot (include/main/jni.h). These are static methods, so the
 * parameters start at arguments[0]. The natives never read the thread.
 */

/* streamPlay converts the script's sample rate into the driver's 4.12 pitch (1.0 at 48 kHz). */
#define SOUND_STREAM_SAMPLE_RATE 48000

/* Defined in src/main/xgl_sound.c. */
extern void x1_xglSoundSequenceFadeOut(int time);
extern void x1_xglSoundEffectParamID(int sound_id, int volume, int pan, int flags);

/* Sound.sequencePlay(int volume). */
void x1_Java_xeno_Sound_sequencePlay__I(JThread *thread, VMSlot *arguments, VMSlot *result) {
    x1_xglSoundSequenceNormal(arguments[0].i);
}

/* Sound.sequencePlay(int channel, int volume). */
void x1_Java_xeno_Sound_sequencePlay__II(JThread *thread, VMSlot *arguments, VMSlot *result) {
    x1_xglSoundSequenceNormal2(arguments[0].i, arguments[1].i);
}

/* Sound.sequenceStop(int time). */
void x1_Java_xeno_Sound_sequenceStop__I(JThread *thread, VMSlot *arguments, VMSlot *result) {
    x1_xglSoundSequenceFadeOut(arguments[0].i);
}

/* Sound.sequenceStop(int channel, int time). */
void x1_Java_xeno_Sound_sequenceStop__II(JThread *thread, VMSlot *arguments, VMSlot *result) {
    x1_xglSoundSequenceFadeOut2(arguments[0].i, arguments[1].i);
}

/* Sound.effectPlay(int id, int volume, int pan): the engine call's last argument is fixed to 0. */
void x1_Java_xeno_Sound_effectPlay__III(JThread *thread, VMSlot *arguments, VMSlot *result) {
    x1_xglSoundEffectParamID(arguments[0].i, arguments[1].i, arguments[2].i, 0);
}

void x1_Java_xeno_Sound_effectStop__I(JThread *thread, VMSlot *arguments, VMSlot *result) {
    x1_xglSoundEffectStopID(arguments[0].i, 0);
}

/*
 * Sound.streamPlay(int id, int rate, int volume, int pan): opens the voice stream. The source
 * id is written as six decimal digits into data\sound\vda\s<id>.vdm for ids below 1000000
 * (mono) or .vds above that (stereo). The pitch is scaled from 48 kHz into the driver's 4.12
 * format.
 */
void x1_Java_xeno_Sound_streamPlay__IIII(JThread *thread, VMSlot *arguments, VMSlot *result) {
    static char base[17] = "data\\sound\\vda\\s";
    char path[256];
    const char *prefix;
    char *path_end;
    int quotient;
    int digit_index;
    int pitch = arguments[1].i;
    int volume = arguments[2].i;
    int pan = arguments[3].i;

    prefix = base;
    quotient = arguments[0].i;
    path_end = path;
    if ((*path_end = *prefix) != '\0') {
        do {
            prefix++;
            path_end++;
            *path_end = *prefix;
        } while (*prefix != '\0');
    }

    for (digit_index = 5; digit_index >= 0; digit_index--) {
        path_end[digit_index] = '0' + quotient % 10;
        quotient /= 10;
    }

    path_end[6] = '.';
    path_end[7] = 'v';
    path_end[8] = 'd';

    if (quotient == 0) {
        path_end[9] = 'm';
        path_end[10] = '\0';
        x1_xglSoundStreamStop(0);
        x1_xglSoundStreamOpenVagMultiParam(0, path, (pitch << 12) / SOUND_STREAM_SAMPLE_RATE, volume, pan);
        return;
    }

    path_end[9] = 's';
    path_end[10] = '\0';
    x1_xglSoundStreamStop(0);
    x1_xglSoundStreamOpenVagStereoParam(0, path, (pitch << 12) / SOUND_STREAM_SAMPLE_RATE, volume);
}
