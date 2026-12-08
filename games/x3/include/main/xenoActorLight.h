#ifndef INCLUDE_MAIN_XENOACTORLIGHT_H
#define INCLUDE_MAIN_XENOACTORLIGHT_H

#include "shared.h"

/* Clears the loader headers and flags, then the global light and the 33 slot lights of the bank. */
void x3_xenoActorLightStateInit(void);

/* Clears the loader header, the global light and every slot light (its first 0x120 bytes) with its record. */
void x3_xenoActorLightResetBlocks(void);

#endif /* INCLUDE_MAIN_XENOACTORLIGHT_H */
