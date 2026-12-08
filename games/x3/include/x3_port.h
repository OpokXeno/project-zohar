/* Definitions that every file of the game code sees: the types the scripted passes rely on
 * and, through the engine's support header, the host's C library and the replacements for
 * what the console's runtime library provided. */
#ifndef X3_PORT_H
#define X3_PORT_H

#include "engine/zgs_compat.h"

/* The type long had 64 bits on the console. */
typedef int64_t x3_s64;
typedef uint64_t x3_u64;

#endif
