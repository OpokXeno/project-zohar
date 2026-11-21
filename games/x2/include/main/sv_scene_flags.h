#ifndef INCLUDE_MAIN_SV_SCENE_FLAGS_H
#define INCLUDE_MAIN_SV_SCENE_FLAGS_H

/* Functions of src/main/sv_scene_flags.c that other files call. */

/* Scene flag word (defined in sef_print.c): a plain global, not part of the save image. sv_get_image_item.c tests
 * bit 0 (effects drawn in 2D) and bit 1 (mask 0x2). */
extern unsigned int x2_svSceneFlags;

void x2_svSceneFlagsSet(unsigned int mask);
void x2_svSceneFlagsClear(unsigned int mask);

#endif /* INCLUDE_MAIN_SV_SCENE_FLAGS_H */
