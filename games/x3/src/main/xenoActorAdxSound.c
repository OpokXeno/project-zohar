#include "common.h"


typedef int s32;

s32 x3_xglCdGetFileSize(const char *path);
s32 x3_soundSlotSetPause(s32 index, s32 value);
s32 x3_soundSlotSetVolume(s32 index, s32 level, s32 extra);
void x3_soundSlotStartNumbered(s32 soundSlotNumber, const char *fileNumber);
s32 x3_soundSlotStatus(s32 index);
void x3_xglSleep(void);

typedef struct XevDesc {
    unsigned char unk_0000[0x3F4C];
    s32 streamFlags; /* +0x3F4C: bit 2 set while an ADX sound plays from the disc */
} XevDesc;

extern XevDesc x3_gXevDesc[];

#define gEventDesc (x3_gXevDesc[0])

void x3_xenoActorPlayAdxSound(const char *fileName);

/*
 * Plays the ADX sound named by fileName (the first dot and what follows it are dropped) when
 * snd/adx/<name>.adx exists on the disc. Blocks until sound slot 1 reports done.
 */
void x3_xenoActorPlayAdxSound(const char *fileName) {
    char soundName[64];
    char adxPath[64];
    char *cursor;
    /* kept: the second pointer to adxPath is needed to match the call order */
    char *adxText = adxPath;

    strcpy(soundName, fileName);
    for (cursor = soundName; *cursor != '.'; cursor++) {
    }
    *cursor = '\0';
    sprintf(adxText, "snd/adx/%s.adx", soundName);
    if (x3_xglCdGetFileSize(adxText) > 0) {
        gEventDesc.streamFlags |= 4;
        x3_soundSlotSetPause(1, 1);
        x3_soundSlotSetVolume(1, -1, 0);
        x3_soundSlotStartNumbered(1, soundName);
        while (x3_soundSlotStatus(1) != 3) {
            x3_xglSleep();
        }
        x3_soundSlotSetPause(1, 0);
    }
}

extern s32 x3_gXenoActorBufferA[];

/* Plays the ADX track named by the file name buffer gXenoActorBufferA (it builds no event table). */
void x3_xenoActorPlayBufferedAdx(void) {
    x3_xenoActorPlayAdxSound(x3_gXenoActorBufferA);
}

s32 x3_soundSlotStop(s32);

/* Silences sound slot 1 for the event viewer: unpauses it, sets its volume to 0 and stops it. */
void x3_eventViewerSilenceSound(void) {
    x3_soundSlotSetPause(1, 0);
    x3_soundSlotSetVolume(1, 0, 0);
    x3_soundSlotStop(1);
}

/* Empty completion callback: the CD ring reads pass it as their notify function and it does nothing. */
void x3_xglCdRingReadNoNotify(void) {}
