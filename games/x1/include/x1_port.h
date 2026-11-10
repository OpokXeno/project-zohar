/* Definitions that the scripted source passes rely on. Included by every file of the game code. */
#ifndef X1_PORT_H
#define X1_PORT_H

#include <stdint.h>

/* The type long had 64 bits on the console. */
typedef int64_t x1_s64;
typedef uint64_t x1_u64;

/* A call from the main unit into an overlay. The original called a fixed address and relied
 * on the right overlay being loaded there. The port calls the function by name and checks. */
void x1_overlay_expect(int overlay);
#define X1_OVERLAY_CALL(overlay, function) (x1_overlay_expect(overlay), function)

#endif
