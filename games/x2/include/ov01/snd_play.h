#ifndef INCLUDE_OV01_SND_PLAY_H
#define INCLUDE_OV01_SND_PLAY_H

/* Functions of src/ov01/snd_play.c that other files call. */

#include "ov01/unit_cmd.h"

void x2_seObjectVoiceStart(BattleUnit *object, int code, int volume);
void x2_seObjectVoiceStartDefault(BattleUnit *object, int code);
void x2_streamSlotSetFile(int slot, const char *file);
void x2_streamSlotStop(int index);
void x2_bgmPlayTrack(int track);
void x2_streamPlayByKey(struct BattleUnit *unit, int mode);
/* Starts the stream of the unit's action (the technique's gateFlag picks it). */
void x2_unitPlayActionSound(struct BattleUnit *unit, int action);

#endif /* INCLUDE_OV01_SND_PLAY_H */
