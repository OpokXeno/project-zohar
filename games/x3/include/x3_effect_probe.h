/* The effect probe of the port (game argument effect=): plays effects inside a battle one after another through the
 * game's own effect calls, so that a run with captures shows each effect from its start to its end. The battle is any
 * character battle (battle=N of x3_battle_tools.h, or one the story starts). The probe waits for a party unit's command
 * input, then for each effect of the list reads its file from the disc into the resource pool and registers it as the
 * place's resource lists do (xglCdReadRecordAllocate, srsStartResourceLoad), starts it on the first living unit of the
 * side asked (unitSpawnSef, as the battle's own unit effects do), lets it play, stops it (unitReleaseSef), releases the
 * file's image list and gives its pool block back.
 *
 * Episode III's effect key is category << 12 | event: the category holds the kind in its bits 16 and 17 and the file
 * number in its low ten bits (srsClassifyEffectKey), while individual .esd files also use the low ten bits of event
 * in their name (srsFormatEffectStem).
 *
 *   effect=LIST[,KEY=VALUE...]
 *     LIST   effects joined by +: CATEGORY.EVENT, CATEGORY for the event 1, and A-B for the categories A to B with the
 *            event 1; numbers may be written 0x (the rain of the battles is 0x10032.0xA)
 *     wait=N     battle frames before the first effect (300)
 *     slot=N     frames each effect plays (150)
 *     gap=N      frames between two effects (20)
 *     from=party|enemy   the unit it starts on (party)
 *     quit=1     end the program after the last effect
 * One log line for each effect (channel x3.effect_probe): the key, the unit, the frames the load took and the frame of
 * its start. An effect without a file name (srsEffectPrepare gives none) is started without a load, which is right for
 * the effects the battle keeps loaded and shows nothing for the others. The probe needs no pilot: the battle stays in
 * the party's command input while nobody presses a button. */
#ifndef X3_EFFECT_PROBE_H
#define X3_EFFECT_PROBE_H

#ifdef __cplusplus
extern "C" {
#endif

/* Reads the argument (the text after effect=). Returns 1 when understood. */
int x3_effect_probe_read(const char *spec);
int x3_effect_probe_asked(void);
/* Once per frame of the battle scene's loop (x3_battle_tools_frame calls it). */
void x3_effect_probe_frame(void);
/* The battle ends: an effect still loading keeps its pool block until the read ends, then gives it back. */
void x3_effect_probe_battle_end(void);
/* The number of effects in the list, and the effect key of the Nth one, for tests. */
int x3_effect_probe_count(void);
int x3_effect_probe_key(int index);
/* Forgets the list, for tests. */
void x3_effect_probe_reset(void);

#ifdef __cplusplus
}
#endif

#endif
