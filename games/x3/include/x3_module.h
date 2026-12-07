/* The game module descriptor of Episode III. */
#ifndef X3_MODULE_H
#define X3_MODULE_H

#include "zohar/zgame.h"

ZOHAR_EXTERN_C_BEGIN

extern const ZGameModule x3_game_module;
/* The arguments of the running session, or null. */
const ZGameRunArgs *x3_session(void);

ZOHAR_EXTERN_C_END

#endif
