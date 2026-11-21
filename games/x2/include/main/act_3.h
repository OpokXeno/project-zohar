#ifndef INCLUDE_MAIN_ACT_3_H
#define INCLUDE_MAIN_ACT_3_H

#include "shared.h"

/* Functions of src/main/act_3.c that other files call. */
struct XenoActor;
void x2_ACT_DrawShadowBegin(void);
void x2_ACT_DrawShadowEnd(void);
/* Draws the actor's shadow of the kind its shadowType selects. */
void x2_ACT_DrawShadow(struct XenoActor *actor);

#endif /* INCLUDE_MAIN_ACT_3_H */
