#ifndef INCLUDE_MAIN_SE_VOLUME_H
#define INCLUDE_MAIN_SE_VOLUME_H

/* Functions of src/main/se_volume.c that other files call. */

/* Sound levels run from 0 to SOUND_LEVEL_MAX. */
#define SOUND_LEVEL_MAX 0x7F

/* A volume ramp: the current level moves toward the target by step on each
 * call to seVolumeRampStep. */
typedef struct VolumeRamp {
    signed char step;          /* +0x00: added to current on each call; cleared when the ramp reaches target */
    unsigned char pause_value; /* +0x01: the pause value soundSlotSetPause last set on a sound slot */
    unsigned char target;      /* +0x02: level the ramp moves toward */
    unsigned char current;     /* +0x03: level sent to the sound driver */
} VolumeRamp;

int x2_seVolumeCurve(int level);
int x2_seVolumeRampSet(VolumeRamp *ramp, int level, int step);
int x2_seVolumeRampStep(VolumeRamp *ramp);

#endif /* INCLUDE_MAIN_SE_VOLUME_H */
