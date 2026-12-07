/* header_harvest: hand-maintained (its types and prototypes are written by hand; the harvest would drop them). */
#ifndef INCLUDE_OV02_SOUND_EFFECT_H
#define INCLUDE_OV02_SOUND_EFFECT_H

#include "shared.h"

/* Starts the default sound effect voice `voice`. */
void x3_seStartDefaultVoice(s32 voice);
/* The sound bank (the payload section) the sound state and the state index are set from. */
void x3_seCurrentBankSet(void *bank);
void x3_seLoadEventBank(void *bank);

struct BattleActor;
/* Assigns the bank to the sound slot of the unit bound to the actor. */
void x3_seBindObjectSound(struct BattleActor *actor, void *bank);
s32 x3_seReleaseIfReady(void);

struct BattleActor;
/* Assigns the bank to the sound slot of the unit bound to the actor. */
void x3_seBindObjectSound(struct BattleActor *actor, void *bank);

void x3_seResetInitialized(void);
void x3_seInitOnce(void);

void x3_seInitFlagClearThunk(void);

#endif /* INCLUDE_OV02_SOUND_EFFECT_H */
