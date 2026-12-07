#include "common.h"
#include "main/xgl_pad.h"

typedef signed char s8;
typedef unsigned char u8;
typedef short s16;
typedef int s32;
typedef float f32;

typedef struct PadRightStick {
    u8 unk_00[0x64];
    s8 rightX;
    s8 rightY;
} PadRightStick;

/* Reads the right stick (rightX and rightY bytes of a PadRecord) as floats in -1..1 (raw byte / 128). */
void x3_padGetRightStick(PadRightStick *controllerPort, f32 *stickX, f32 *stickY) {
    *stickX = controllerPort->rightX * 0.0078125f;
    *stickY = controllerPort->rightY * 0.0078125f;
}

#define PAD_VIBRATION_SMALL_MOTOR 0
#define PAD_VIBRATION_LARGE_MOTOR 1

extern PadRecord x3_PadData[2];

/* The vibration timers (small data; the original loads their address with one gp-relative la): hold counts
 * the frames the small motor keeps running, fadeFramesLeft the remaining steps of the large motor's fade. */
typedef struct PadVibrationTimers {
    s16 hold;
    s16 fadeFramesLeft;
} PadVibrationTimers;

extern unsigned char x3_gVibrationOff[];
static u8 padVibrationFadeStart;               /* large motor value at the start of the fade */
static u8 padVibrationFadeEnd;                 /* large motor value at the end of the fade */
static PadVibrationTimers gPadVibrationTimers; /* the small-motor hold count and the large-motor fade steps left */
static s16 padVibrationFadeFrames;             /* fade length in frames */

/* Stops both motors: clears the small-motor hold and the large-motor fade. */
void x3_Vibration_Stop(void) {
    do {
        gPadVibrationTimers.hold = 0;
        x3_PadData[0].actuator[PAD_VIBRATION_LARGE_MOTOR] = 0;
    } while (0);
    do {
        gPadVibrationTimers.fadeFramesLeft = 0;
        x3_PadData[0].actuator[PAD_VIBRATION_SMALL_MOTOR] = 0;
    } while (0);
}

/* Starts the small motor for holdFrames frames, unless the vibration option is off (gVibrationOff[0], byte 0x42 of the
 * options block). */
void x3_padVibrationSmallStart(s32 holdFrames) {
    if (x3_gVibrationOff[0] == 0) {
        gPadVibrationTimers.hold = holdFrames;
    }
}

/* Starts a fade of the large motor from fadeStartValue to fadeEndValue over framesTotal frames, unless the vibration
 * option is off (gVibrationOff[0]). */
void x3_Vibration_Set_Strong(u8 fadeStartValue, u8 fadeEndValue, s32 framesTotal) {
    if (x3_gVibrationOff[0] == 0) {
        padVibrationFadeStart = fadeStartValue;
        padVibrationFadeEnd = fadeEndValue;
        gPadVibrationTimers.fadeFramesLeft = framesTotal;
        padVibrationFadeFrames = framesTotal;
    }
}

/* Advances the motors one frame: counts the small-motor hold down and steps the large-motor fade toward its end value.
 */
void x3_VibrationEngine(void) {
    if (gPadVibrationTimers.hold != 0) {
        x3_PadData[0].actuator[PAD_VIBRATION_SMALL_MOTOR] = 1;
        if ((s16)(gPadVibrationTimers.hold - 1) < 0) {
            gPadVibrationTimers.hold = 0;
        } else {
            gPadVibrationTimers.hold = gPadVibrationTimers.hold - 1;
        }
    }
    if (gPadVibrationTimers.fadeFramesLeft != 0) {
        int fadeStep;

        fadeStep =
            (padVibrationFadeStart - padVibrationFadeEnd) * gPadVibrationTimers.fadeFramesLeft / padVibrationFadeFrames;
        gPadVibrationTimers.fadeFramesLeft = gPadVibrationTimers.fadeFramesLeft - 1;
        x3_PadData[0].actuator[PAD_VIBRATION_LARGE_MOTOR] = padVibrationFadeEnd + fadeStep;
        if (gPadVibrationTimers.fadeFramesLeft < 0) {
            gPadVibrationTimers.fadeFramesLeft = 0;
        }
    }
}

/* gPadData0Actuators is a label inside PadData[0] (+0x50, defined in xgl_pad.c): the actuator bytes and the axis
   bytes of port 0. The symbol gPadData0Axis (0x4B34D4, read by
   scriptAnalogRead) is PadData[0].axis, the stick bytes of the pad. */
extern signed char gPadData0Actuators[176];