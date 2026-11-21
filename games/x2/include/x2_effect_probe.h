/* The effect probe of the port (game argument effect=): plays effects inside a battle one after
 * another through the game's own effect calls, so that a step run with captures shows each effect
 * from its start to its end. The battle is any battle (battle=SET, scene=6309 or 6313): the probe
 * waits for the party's input, then for each effect of the list loads it (sefLoadEffect, as the
 * scene scripts' loadEffect does), waits for the load, starts it on the first party unit
 * (unitEffectStart, as the technique effects of the battle do) and lets it play.
 *
 *   effect=LIST[,KEY=VALUE...]
 *     LIST   effects joined by +: GROUP.RECORD (the effect key is GROUP << 12 | RECORD), GROUP for the
 *            record 1, and A-B for the groups A to B; numbers may be written 0x
 *     wait=N     battle frames before the first effect (300)
 *     slot=N     frames each effect plays (150)
 *     gap=N      frames between two effects (20)
 *     from=party|enemy   the unit that casts it (party)
 *     quit=1     end the program after the last effect
 * One log line for each effect (channel x2.effect_probe): the key, the caster, the frames the load
 * took and the frame of its start. While the probe runs the pilot is not needed: the battle stays
 * in the party's command input unless the enemies act. */
#ifndef X2_EFFECT_PROBE_H
#define X2_EFFECT_PROBE_H

#include "zohar/zbase.h"

ZOHAR_EXTERN_C_BEGIN

/* Reads the argument (the text after effect=). Returns 1 when understood. */
int x2_effect_probe_read(const char *spec);
int x2_effect_probe_asked(void);
/* Once per frame of the battle scene's loop. */
void x2_effect_probe_frame(void);
/* The number of effects in the list, and the effect key of the Nth one, for tests. */
int x2_effect_probe_count(void);
int x2_effect_probe_key(int index);

ZOHAR_EXTERN_C_END

#endif
