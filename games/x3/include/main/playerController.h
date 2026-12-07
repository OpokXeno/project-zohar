#ifndef INCLUDE_MAIN_PLAYERCONTROLLER_H
#define INCLUDE_MAIN_PLAYERCONTROLLER_H

/* PORT: the player's own step between two logic frames (main/playerController.c). */

/* Places the player's actor at the part r of its logic-frame move for the picture (x3_XenoActorStepPlace). */
void x3_playerStepShow(float r);

/* Pose check of the player's step (X3_STEP_POSE): at the start of logic frame logic, the player's shown pose at the
 * part reached must match the logic frame's pose. */
void x3_playerStepAudit(unsigned long long logic, float reached);

#endif /* INCLUDE_MAIN_PLAYERCONTROLLER_H */
