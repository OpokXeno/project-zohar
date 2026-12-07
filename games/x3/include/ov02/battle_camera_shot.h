#ifndef INCLUDE_OV02_BATTLE_CAMERA_SHOT_H
#define INCLUDE_OV02_BATTLE_CAMERA_SHOT_H

/* Per-frame update of the E.S. battle camera shot: skips the frame after a debug camera update, otherwise runs one
 * battle update step while a shot mode is set. */
void x3_battleCameraShotUpdate(void);

void x3_battleCameraShotReset(void);

s32 x3_roboAttackSeqKindGet(void);

#endif /* INCLUDE_OV02_BATTLE_CAMERA_SHOT_H */
