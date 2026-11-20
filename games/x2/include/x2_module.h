/* The game module descriptor of Episode II. */
#ifndef X2_MODULE_H
#define X2_MODULE_H

#include "zohar/zgame.h"

ZOHAR_EXTERN_C_BEGIN

extern const ZGameModule x2_game_module;
/* The arguments of the running session, or null. */
const ZGameRunArgs *x2_session(void);

ZOHAR_EXTERN_C_END

#endif
