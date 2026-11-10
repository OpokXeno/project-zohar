#include "common.h"
#include "shared.h"
#include "main/vibration.h"
#include "main/game_loop_state.h"

typedef struct VibrationPadData {
    unsigned char unmodeled_00[0x50];
    unsigned char weak_active;
    unsigned char strong_output;
} VibrationPadData;

extern VibrationPadData x1_PadData;

/* Stops both motors: clears the strong and weak durations and their outputs. */
void x1_Vibration_Stop(void) {
    x1_GameLoopState.vibration.strong_duration = 0;
    x1_PadData.weak_active = 0;
    x1_GameLoopState.vibration.weak_duration = 0;
    x1_PadData.strong_output = 0;
}

/* Sets how long the weak motor runs, counted down by VibrationEngine. */
void x1_Vibration_Set_Weak(int duration) {
    x1_GameLoopState.vibration.weak_duration = duration;
}

/* Starts the strong motor: its output falls from start to end over duration VibrationEngine calls. */
void x1_Vibration_Set_Strong(int x1_start, int end, int duration) {
    x1_GameLoopState.vibration.strong_duration = duration;
    x1_GameLoopState.vibration.strong_start = (unsigned char)x1_start;
    x1_GameLoopState.vibration.strong_end = (unsigned char)end;
    x1_GameLoopState.vibration.strong_total_duration = duration;
}

/*
 * Advances both motors by one step: counts the weak duration down, and sets the strong output on a
 * linear ramp from start to end while counting its duration down.
 */
void x1_VibrationEngine(void) {
    if (x1_GameLoopState.vibration.weak_duration != 0) {
        int remaining = x1_GameLoopState.vibration.weak_duration - 1;
        int clamped = remaining < 0 ? 0 : remaining;
        x1_PadData.weak_active = 1;
        x1_GameLoopState.vibration.weak_duration = clamped;
    }

    if (x1_GameLoopState.vibration.strong_duration != 0) {
        int remaining = x1_GameLoopState.vibration.strong_duration - 1;
        int clamped = remaining < 0 ? 0 : remaining;
        x1_PadData.strong_output = x1_GameLoopState.vibration.strong_end + (x1_GameLoopState.vibration.strong_start - x1_GameLoopState.vibration.strong_end) *
                                                               x1_GameLoopState.vibration.strong_duration /
                                                               x1_GameLoopState.vibration.strong_total_duration;
        x1_GameLoopState.vibration.strong_duration = clamped;
    }
}
