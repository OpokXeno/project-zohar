#ifndef INCLUDE_MAIN_SEFLINKEDOBJECT_H
#define INCLUDE_MAIN_SEFLINKEDOBJECT_H

/* Replays the buffered effects of gEffectBuffer: each one with an effect key is respawned from its corners and actors
 * and runs for its frames (20 frames at speed 10 when fixedTimingFlag is set). Then sefRunCompactedEffects runs. */
void x3_sefReplayBufferedEffects(void);

#endif /* INCLUDE_MAIN_SEFLINKEDOBJECT_H */
