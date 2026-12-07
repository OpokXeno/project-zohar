/* header_harvest: hand-maintained (X3 express integration; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_MAIN_SDV_H
#define INCLUDE_MAIN_SDV_H

/* Key sequence type of sdv.c, shared with the effect files (offsets measured with the compiler). */

#include "shared.h"

/* A key sequence: the frame counter (fractional, in thousandths), the key rows and the row it has reached. */
typedef struct SdvSequence {
    float elapsed;        /* +0x00 frames since the sequence started */
    short *keys;          /* +0x04 */
    signed char position; /* +0x08 current row */
    signed char stride;   /* +0x09 halfwords per row */
} SdvSequence;

/* Camera schedule types of sdv.c, shared with other files (offsets measured with the compiler). */

/* One key track of a camera schedule. */
typedef struct SdvScheduleChannel {
    short keyIndex; /* +0x00 */
    unsigned char unmodeled_02[2];
    short *keys; /* +0x04 */
} SdvScheduleChannel;

/* A camera schedule (memset to 0x2C by its owner): the selected camera and four key tracks. */
typedef struct SdvCameraSchedule {
    unsigned char unmodeled_00[4];
    int camera; /* +0x04: the selected camera's script address, 0 when none */
    unsigned char unmodeled_08;
    unsigned char animation; /* +0x09: cleared on selection */
    unsigned char unmodeled_0a[2];
    SdvScheduleChannel channels[4]; /* +0x0c */
} SdvCameraSchedule;

/* The camera pad override sdv fills (sdvSetCameraPadOverride) and the camera pad updates of xgl_camera.c read
 * instead of the pads while it is active; sdvInitSpecialWork clears it. */
typedef struct CameraPadOverride {
    unsigned short held;
    unsigned short pressed;
    unsigned short repeated;
    unsigned char unmodeled_06[2];
    signed char rightX;
    signed char rightY;
    signed char leftX;
    signed char leftY;
    unsigned int active;
} CameraPadOverride;

extern CameraPadOverride x3_sdvSpecialBuf;

#endif
