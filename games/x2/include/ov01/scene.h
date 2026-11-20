#ifndef INCLUDE_OV01_SCENE_H
#define INCLUDE_OV01_SCENE_H

/* Functions of src/ov01/scene.c that other files call. */

/* The battle scene driver: Enter sets the scene up and starts its step chain, Loop runs it until the scene is done or
 * the soft reset combination is pressed, End tears it down. */
void x2_ov01SceneEnter(void);
void x2_ov01SceneLoop(void);
void x2_ov01SceneEnd(void);
int x2_ov01SoftResetPressed(void);
int x2_ov01SceneFrameCount(void);
void x2_ov01SceneRelease(void);
void x2_battleStartBonusApply(void);
struct BattleUnit *x2_selectPL(struct BattleUnit *keep);

#endif /* INCLUDE_OV01_SCENE_H */
