/* header_harvest: hand-maintained (no TU of the harvest generates it; the sources include it directly). */
#ifndef INCLUDE_OV04_PAD_H
#define INCLUDE_OV04_PAD_H

#include "main/pad_data.h"

/* The PAD_* button bits are in main/xgl_pad.h. PAD_PRESSED gives the bits of the pressed halfword when the pad
   halfwords are read as one doubleword (heldAndPressed). */
#define PAD_PRESSED(buttons) ((buttons) << 16)

#endif
