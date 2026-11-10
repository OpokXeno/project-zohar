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

typedef union StageFadeValues {
    struct {
        float color[3];
        float duration;
    } components;
    unsigned long long aligned_words[2];
} StageFadeValues;

/*
 * The map display record that the game loop state refers to at +0x54, as far as the natives
 * read it: the address of the map's model, which is also the model's part list.
 */
typedef struct StageModel {
    u8 unmodeled_00[4];
    void *id; /* +0x04 */
} StageModel;

/*
 * GameLoopState is the global game-loop record (main 0x00338680, size 0x2a030 in the
 * original). Only the fields that the setters here touch are named: the map display at
 * +0x54 (setPartsLast, setVisible), the three color components at +0x80/+0x84/+0x88
 * (setColor), the fade values at +0x90 and +0xa0 and the render command and background clip
 * words at +0xb0/+0xb4.
 *
 * The record holds pointers, so its members do not lie at the offsets of the original, which
 * the comments give. This view places them the way the script host's view of the record does
 * (ScriptGameLoopState, src/main/script.h): the members of the original in their order, each
 * pointer with the size of a pointer. The record has no single definition yet.
 */
typedef struct StageGameLoopState {
    u8 unmodeled_00[4];
    void *main_actor;     /* +0x04 */
    void *task_scheduler; /* +0x08 */
    u8 unmodeled_0c[0x2c - 0x0c];
    int background_mode;      /* +0x2c */
    int background_parameter; /* +0x30 */
    u8 unmodeled_34[0x54 - 0x34];
    StageModel *model;      /* +0x54 */
    int fade_mode;          /* +0x58 */
    int previous_fade_mode; /* +0x5c */
    u8 unmodeled_60[0x80 - 0x60];
    float color_r; /* +0x80 */
    float color_g; /* +0x84 */
    float color_b; /* +0x88 */
    u8 unmodeled_8c[0x90 - 0x8c];
    StageFadeValues fade;          /* +0x90 */
    StageFadeValues previous_fade; /* +0xa0 */
    int render_command;            /* +0xb0 */
    int bg_clip;                   /* +0xb4 */
} StageGameLoopState;

_Static_assert(offsetof(StageGameLoopState, model) == offsetof(ScriptGameLoopState, scene_reset_counter),
               "one record, two views");
_Static_assert(offsetof(StageGameLoopState, fade) == offsetof(ScriptGameLoopState, fade_out_red),
               "one record, two views");
_Static_assert(offsetof(StageGameLoopState, previous_fade) == offsetof(ScriptGameLoopState, fade_red),
               "one record, two views");

/* The "peer" field name of xeno/Stage (main 0x004dc208). */
extern const char x1_stagePeerFieldName[];

extern StageGameLoopState x1_GameLoopState;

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
