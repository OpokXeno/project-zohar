#ifndef INCLUDE_MAIN_EASE_STEP_H
#define INCLUDE_MAIN_EASE_STEP_H

/* Functions of src/main/ease_step.c that other files call. */

int x2_deltaPerStep(int start, int target, int divisor);
int x2_easeAngleStep(int start, int target);
void x2_easeStepOverrideSet(int value);
void x2_easeStepOverrideClear(void);

#endif /* INCLUDE_MAIN_EASE_STEP_H */
