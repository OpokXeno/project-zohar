/* Definitions that every file of the game code sees: the types the scripted passes rely on
 * and, through the engine's support header, the host's C library and the replacements for
 * what the console's runtime library provided. */
#ifndef X1_PORT_H
#define X1_PORT_H

#include "engine/zgs_compat.h"

/* The type long had 64 bits on the console. */
typedef int64_t x1_s64;
typedef uint64_t x1_u64;

/* A call from the main unit into an overlay. The original called a fixed address and relied
 * on the right overlay being loaded there. The port calls the function by name and checks. */
void x1_overlay_expect(int overlay);
#define X1_OVERLAY_CALL(overlay, function) (x1_overlay_expect(overlay), function)

#endif
