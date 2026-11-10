/*
 * TU-local declarations of main/tu254 (src/main/act_1.c).
 */

#ifndef SRC_MAIN_ACT_1_H
#define SRC_MAIN_ACT_1_H

#include "shared.h"
#include "main/act_1.h"
#include "main/rsrc.h"

/*
 * The model resource at resource[0] (+0x8d0), as ACT_info's second page
 * prints it: numParts under "numParts %d", then two three-float rows under
 * "     MIN      MAX" (+0x80 first column, +0x70 second) and four floats
 * under "  CENTER" (+0x90..+0x9c).
 */
typedef struct ActModel {
    unsigned char unmodeled_0[0x40];
    int numParts; /* +0x40 */
    unsigned char unmodeled_44[0x70 - 0x44];
    float boxMax[3]; /* +0x70 */
    unsigned char unmodeled_7c[0x80 - 0x7c];
    float boxMin[3]; /* +0x80 */
    unsigned char unmodeled_8c[0x90 - 0x8c];
    float center[4]; /* +0x90 */
} ActModel;

/*
 * ACT_info's selection state: bit 0 of the first word is toggled by the debug pad and
 * enables the printer, the second word is the printed actor's slot (wraps
 * within 0..63) and the third the printed page (wraps within 0..2).
 */
typedef struct ActInfoState {
    int visible;
    int actorIndex;
    int page;
} ActInfoState;

extern Actor x1_actor[ACTOR_COUNT];

void x1_ACT_resetMatrix(Actor *x1_actor);
void x1_ACT_updateMotionPause(Actor *x1_actor);

#endif /* SRC_MAIN_ACT_1_H */
