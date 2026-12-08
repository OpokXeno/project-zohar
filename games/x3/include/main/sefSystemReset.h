/* header_harvest: hand-maintained (no TU of the harvest generates it; the sources include it directly). */
#ifndef INCLUDE_MAIN_SEFSYSTEMRESET_H
#define INCLUDE_MAIN_SEFSYSTEMRESET_H

#include "shared.h"

/* Sets the fog override of the effect system (null for none), see sefSystemReset.c. */
void x3_sefSetFogOverride(Vector4 *fogParams, Vector4 *fogColor);

#endif /* INCLUDE_MAIN_SEFSYSTEMRESET_H */
