/*
 * Declarations of src/main/stage_2.c: the natives of xeno/Stage.
 */

#ifndef SRC_MAIN_STAGE_2_H
#define SRC_MAIN_STAGE_2_H

#include "shared.h"
#include "main/find_native_method.h"
#include "main/get_method_signature_class.h"
#include "main/init_vm.h"
#include "main/jni.h"
#include "main/jthread.h"
#include "main/nml_model_set.h"
#include "main/script.h"
#include "script.h"
#include "main/stage_1.h"
#include "main/game_loop_state.h"
#include "main/string_utf_get_hash.h"
#include "main/toolkit.h"
#include "main/xgl_render.h"
#include "x1_script_mem.h"
#include "zohar/zrt.h"

/*
 * The "runnable" bit of JThread.flags: tested by JTHREAD_cntl (0x003058e0) and cleared by
 * JTHREAD_default unless 0x8 is set (0x00305610).
 */
#define STAGE_THREAD_RUNNING 0x10u

/* The state word at +0x0c of the stage's peer record, which Stage.start clears: two of the
 * record's halfwords (StagePeerRecord, main/stage_1.h). */
#define STAGE_PEER_STATE_INDEX 6


extern void x1_EnemySound_StopAll(signed char which);
extern void x1_nmlModelSetFadeInInterrupt(int frames, float red, float green, float blue);
extern void x1_nmlModelSetBackBufferClear(void);
extern void x1_SCRIPT_fade(int frames);
/* Neither entry reads arguments. The original passed two to both. */
extern void x1_GameBgDrawType1Entry(void);
extern void x1_GameBgDrawType2Entry(int parameter, struct StageBackground *background);
/* Partial view of the map model (NmlModel, include/main/nml_model_set.h): the parts helpers
 * below read only part_count. */
typedef struct NmlModelPartListView {
    u8 unmodeled_00[0x40];
    int part_count; /* +0x40 */
} NmlModelPartListView;

extern void x1_nmlModelSetPartsVisible(NmlModelPartListView *parts, int part_index, int visible);
extern void x1_nmlModelInitPartsVisible(NmlModelPartListView *parts, int visible);

#endif /* SRC_MAIN_STAGE_2_H */
