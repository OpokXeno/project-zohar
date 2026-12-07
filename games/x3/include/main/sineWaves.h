#ifndef INCLUDE_MAIN_SINEWAVES_H
#define INCLUDE_MAIN_SINEWAVES_H

typedef unsigned char u8;

void x3_sineWavesReset(void);

u8 x3_sineWaveMidGet(void);

/* The fast sine value (multiplier 16, period 32 phase steps). */
u8 x3_sineWaveFastGet(void);

void x3_sineWavesAdvance(void);

u8 x3_sineWaveSlowGet(void);

void x3_sineWavesSetPhase(s8 newPhase);

#endif /* INCLUDE_MAIN_SINEWAVES_H */
