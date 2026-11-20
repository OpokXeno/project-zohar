#ifndef INCLUDE_OV01_SCENE_SCRIPT_H
#define INCLUDE_OV01_SCENE_SCRIPT_H

/* Functions of src/ov01/scene_script.c that other files call. */

struct SbImageHeader;

struct SbImageHeader *x2_ov01ScriptKeyGet(void);
struct SbImageHeader *x2_ov01ScriptImageGet(void);
void x2_ov01SceneInitDummy(void);

#endif
