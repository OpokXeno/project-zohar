/* The Episode I game module, as the program sees it. */
#ifndef X1_MODULE_H
#define X1_MODULE_H

#include "zohar/zgame.h"

ZOHAR_EXTERN_C_BEGIN

extern const ZGameModule x1_game_module;

/* The session's services, for the port's own glue code. Valid while the module runs. */
const ZGameRunArgs *x1_session(void);

ZOHAR_EXTERN_C_END

#endif
