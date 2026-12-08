/* Optional field quick-heal for Episode II (the setting field.quick_heal, triggered by R3 in the field). */
#ifndef X2_QUICK_HEAL_H
#define X2_QUICK_HEAL_H

#include "engine/zgs_quick_heal.h"

/* Nonzero while the program's field.quick_heal setting is on. */
int x2_quick_heal_on(void);

/* Configured quick-heal priority: ZGAME_QUICK_HEAL_ITEMS_FIRST or ZGAME_QUICK_HEAL_SKILLS_FIRST. */
int x2_quick_heal_priority(void);

/* Heals every member of the current party (characters on foot, or E.S. units in split mode) to
 * maximum HP using field-usable medicinal items and learned field healing ethers in the given
 * priority order. Writes the summary to out (when non-null) and returns ZGAME_QUICK_HEAL_*. */
int x2_quick_heal_run(int priority, ZgsQuickHealResult *out);

/* Runs x2_quick_heal_run, plays the field sound effect for the outcome and reports the result to
 * the session's notice line. */
void x2_quick_heal_trigger(void);

#endif
