#include "common.h"
#include "shared.h"
#include "main/pad.h"
#include "main/game_camera.h"
#include "main/game_data.h"
#include "main/vibration.h"

/* Indices into PadData[0].actuator: the small-motor on/off byte and the large-motor strength byte. */
enum { VIBRATION_SMALL_MOTOR = 0, VIBRATION_LARGE_MOTOR = 1 };
/* Clears the fade state: the hold countdown, the fade value and the running flag. */

void x2_Vibration_Stop(void) {
    do {
        x2_gameWork.vibrationHold = 0;
        x2_PadData[0].actuator[VIBRATION_LARGE_MOTOR] = 0;
    } while (0);
    do {
        x2_gameWork.vibrationFramesLeft = 0;
        x2_PadData[0].actuator[VIBRATION_SMALL_MOTOR] = 0;
    } while (0);
}

/* Keeps the small motor running for frames frames (VibrationEngine counts it down). */
void x2_Vibration_Set_Weak(int frames) {
    x2_gameWork.vibrationHold = frames;
}

/* Starts a fade of the large motor: it begins at startValue and ends near endValue over framesTotal steps. */
void x2_Vibration_Set_Strong(unsigned char startValue, unsigned char endValue, int framesTotal) {
    x2_gameWork.vibrationStart = startValue;
    x2_gameWork.vibrationEnd = endValue;
    x2_gameWork.vibrationFramesLeft = framesTotal;
    x2_gameWork.vibrationFramesTotal = framesTotal;
}

void x2_VibrationEngine(void) {
    if (x2_gameWork.vibrationHold != 0) {
        int remaining;

        remaining = 0;
        if (x2_gameWork.vibrationHold - 1 >= 0) {
            remaining = x2_gameWork.vibrationHold - 1;
        }
        x2_PadData[0].actuator[VIBRATION_SMALL_MOTOR] = 1;
        x2_gameWork.vibrationHold = remaining;
    }
    if (x2_gameWork.vibrationFramesLeft != 0) {
        int remaining;
        int fadeStep;

        fadeStep = (x2_gameWork.vibrationStart - x2_gameWork.vibrationEnd) * x2_gameWork.vibrationFramesLeft /
                   x2_gameWork.vibrationFramesTotal;
        remaining = 0;
        if (x2_gameWork.vibrationFramesLeft - 1 >= 0) {
            remaining = x2_gameWork.vibrationFramesLeft - 1;
        }
        x2_gameWork.vibrationFramesLeft = remaining;
        x2_PadData[0].actuator[VIBRATION_LARGE_MOTOR] = x2_gameWork.vibrationEnd + fadeStep;
    }
}
