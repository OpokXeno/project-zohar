/* header_harvest: hand-maintained (its types and prototypes are written by hand; the harvest would drop them). */
#ifndef INCLUDE_UMBRELLA_PUBLIC_H
#define INCLUDE_UMBRELLA_PUBLIC_H

void x3_assertFailed(const char *message, const char *file, int line);

void x3_sefResetDrawState(void);

void *x3_sefLightSetActiveGet(void);

void x3_sefReplayBufferedEffects(void);

void x3_fontQueueSpriteBlack(void);

void advanceState(void);

void x3_xcBlockClear(void *clearedBlock);

int x3_battleUnitCount(void);

void x3_publishEntryRecords(void);

#endif /* INCLUDE_UMBRELLA_PUBLIC_H */
