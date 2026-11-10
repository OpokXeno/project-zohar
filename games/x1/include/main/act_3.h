#ifndef INCLUDE_MAIN_ACT_3_H
#define INCLUDE_MAIN_ACT_3_H

#include "shared.h"

struct Actor;

/* Functions and data used by other translation units. */
void x1_ACT_DrawShadowBegin(void);
void x1_ACT_DrawShadow(struct Actor *x1_actor);
void x1_ACT_DrawShadowEnd(void);
void x1_ACT_DrawShadowInit(void);

#endif /* INCLUDE_MAIN_ACT_3_H */
