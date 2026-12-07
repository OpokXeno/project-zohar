/* header_harvest: hand-maintained (its types and prototypes are written by hand; the harvest would drop them). */
#ifndef INCLUDE_OV04_VOICE_H
#define INCLUDE_OV04_VOICE_H

#include "shared.h"

/* Functions of ov04/voice.c that other OV04 files call. */
void x3_actorVoicePlay(s16 actorIndex, s16 sound);
int x3_soundPlay(s16 actorIndex, s16 bank, int track);
int x3_voicePlay(s16 actorIndex, s16 bank, int track);
void x3_stageGroupClearReward(s16 stage);
/* Plays voice line voiceOffset of the character slot cueGroup (0 to 3). */
void x3_characterVoicePlay(s16 cueGroup, s16 voiceOffset);
void x3_actorSoundReleaseChannel(s16 actorIndex, s16 channel);
void x3_actorSoundReleaseHandle(s16 handle);
void x3_voiceStartCountsReset(void);

#endif
