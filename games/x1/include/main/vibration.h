#ifndef INCLUDE_MAIN_VIBRATION_H
#define INCLUDE_MAIN_VIBRATION_H

void x1_Vibration_Set_Weak(int duration);
void x1_VibrationEngine(void);

/* Functions and data used by other translation units. */
void x1_Vibration_Stop(void);
void x1_Vibration_Set_Strong(int x1_start, int end, int duration);

#endif /* INCLUDE_MAIN_VIBRATION_H */
