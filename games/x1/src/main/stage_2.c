#include "common.h"
#include "main/stage_2.h"
#include "stage_2.h"
#include "main/nml_model_set.h"

void x1_nmlModelSetBackBufferClear(void);

/* JThread.flags set when start is called on the running thread itself. */
#define STAGE_THREAD_START_SELF 0x21
#define STAGE_FADE_CANCEL_FRAMES 60
#define STAGE_COLOR_MAX 255.0f /* channel scale of setBgColor's 0..1 floats */

const char x1_stagePeerFieldName[8] = "peer";

/*
 * Native Stage.start(int, Object). With action 1, takes the method name from
 * the second argument, resets the peer thread to run that method and marks it
 * running.
 */
void x1_Java_xeno_Stage_start__ILjava_lang_Object_(SceneVm *thread, StageNativeSlot *arguments,
                                                unsigned int *failure_result) {
    JavaClass *scene_class = x1_classJava_xeno_Stage;
    SceneObject object = arguments[0].object;
    JavaField *peer_field;
    StagePeer *peer;
    StageStringStorage *storage;
    SceneString *name;
    JavaMethod *method;
    JThread *peer_thread;
    StageJavaString *method_object;

    if (x1_JNI_isInstanceOf(object, scene_class) == 0) {
        *failure_result = 0;
        return;
    }

    peer_field = x1_lookupClassField(scene_class, x1_loadConstString(x1_stagePeerFieldName, -1), 0);
    peer = (StagePeer *)*(SceneObject *)(object + peer_field->offset);
    if (arguments[1].integer != 0) {
        if (arguments[1].integer == 1) {
            method_object = arguments[2].method_name;
            peer->stage_state = 0;
            scene_class = ((ObjectHeader *)object)->classPointer->clazz;
            storage = method_object->storage;
            name = x1_loadConstString(storage->text, storage->length);
            method = x1_findMethod(scene_class, name, x1_TYPE_Void);
            peer_thread = x1_JTHREAD_get(peer);
            if (peer_thread != 0) {
                peer_thread->reset = x1_JTHREAD_defaultStage;
                peer_thread->method = method;
                peer_thread->flags |= STAGE_THREAD_RUNNING;
            }
            if (peer_thread == thread) {
                peer_thread->flags |= STAGE_THREAD_START_SELF;
            }
        }
    }
}

/* Native Stage.stop(): clears the running flag of the peer thread. */
void x1_Java_xeno_Stage_stop__(JThread *thread, StageObjectCall *arguments, u32 *failure_result) {
    SceneObject object;
    JavaField *peer_field;
    SceneObject peer;
    JThread *peer_thread;

    object = arguments->object;
    if (x1_JNI_isInstanceOf(object, x1_classJava_xeno_Stage) == 0) {
        *failure_result = 0;
        return;
    }
    peer_field = x1_lookupClassField(x1_classJava_xeno_Stage, x1_loadConstString(x1_stagePeerFieldName, -1), 0);
    peer = *(SceneObject *)(object + peer_field->offset);
    peer_thread = x1_JTHREAD_get(peer);
    if (peer_thread != 0) {
        peer_thread->flags &= ~STAGE_THREAD_RUNNING;
    }
}

/* Native Stage.play(String): loads the named script and runs it on the calling thread. */
void x1_Java_xeno_Stage_play__Ljava_lang_String_(JThread *thread, StagePlayCall *arguments) {
    StageJavaString *script = arguments->string;
    StageStringStorage *storage;

    thread->wait_kind = 7;
    thread->resume_frames = thread->frame_depth;
    storage = script->storage;
    thread->flags |= 0x5;
    x1_SCRIPT_load_DBG(storage->text);
    x1_SCRIPT_exec();
}

void x1_Java_xeno_Stage_setPartsLast__I(JThread *thread, StageIntCall *arguments) {
    StageModel *model;

    model = x1_GameLoopState.model;
    if (model != 0 && model->id != 0) {
        x1_nmlModelSetMapLastEntry((void *)model->id, arguments->value);
    }
}

void x1_Java_xeno_Stage_setPartsLastReset__(void) {
    x1_nmlModelSetMapLastInit();
}

void x1_Java_xeno_Stage_setColor__FFF(JThread *thread, StageColorCall *arguments) {
    x1_GameLoopState.color_r = arguments->r;
    x1_GameLoopState.color_g = arguments->g;
    x1_GameLoopState.color_b = arguments->b;
}

/*
 * Native Stage.setFade(int, int, float, float, float): stores the fade mode,
 * duration and colour, clamps the colour channels to 0..1 and the duration to
 * at least one frame, then starts the fade script.
 */
void x1_Java_xeno_Stage_setFade__IIFFF(JThread *thread, StageFadeCall *arguments) {
    int channel;

    x1_GameLoopState.fade_mode = arguments->mode;
    x1_GameLoopState.fade.components.duration = (float)arguments->duration_frames;
    x1_GameLoopState.fade.components.color[0] = arguments->red;
    x1_GameLoopState.fade.components.color[1] = arguments->green;
    x1_GameLoopState.fade.components.color[2] = arguments->blue;

    x1_EnemySound_StopAll(1);
    for (channel = 0; channel < 3; channel++) {
        float value = x1_GameLoopState.fade.components.color[channel];
        if (value > 1.0f) {
            value = x1_GameLoopState.fade.components.color[channel] = 1.0f;
        }
        if (value < 0.0f) {
            x1_GameLoopState.fade.components.color[channel] = 0.0f;
        }
    }
    if (x1_GameLoopState.fade.components.duration < 1.0f) {
        x1_GameLoopState.fade.components.duration = 1.0f;
    }
    x1_GameLoopState.previous_fade_mode = x1_GameLoopState.fade_mode;
    /* Snapshot both naturally aligned doubleword lanes of the fade record. */
    x1_GameLoopState.previous_fade.aligned_words[0] = x1_GameLoopState.fade.aligned_words[0];
    x1_GameLoopState.previous_fade.aligned_words[1] = x1_GameLoopState.fade.aligned_words[1];
    x1_SCRIPT_fade(arguments->duration_frames);
}

/*
 * Native Stage.setEventFade: passes the first four arguments to
 * nmlModelSetFadeInInterrupt, then sets up a fade from the last four.
 */
void x1_Java_xeno_Stage_setEventFade__IFFFIFFF(JThread *thread, StageNativeSlot *arguments) {
    x1_nmlModelSetFadeInInterrupt(arguments[0].integer, arguments[1].floating, arguments[2].floating,
                               arguments[3].floating);

    x1_GameLoopState.fade_mode = 0;
    x1_GameLoopState.fade.components.duration = (float)arguments[4].integer;
    x1_GameLoopState.fade.components.color[0] = arguments[5].floating;
    x1_GameLoopState.fade.components.color[1] = arguments[6].floating;
    x1_GameLoopState.fade.components.color[2] = arguments[7].floating;
    x1_SCRIPT_fade(arguments[4].integer);
}

void x1_Java_xeno_Stage_setFrameRender__II(JThread *thread, StageFrameRenderCall *arguments) {
    x1_nmlModelSetBackBuffer(arguments->model_id, arguments->count, -1, 0);
}

/* Native Stage.setFadeCancel(int): cancels the fade-in (2), fade-out (1) or both (0). */
void x1_Java_xeno_Stage_setFadeCancel__I(JThread *thread, StageIntCall *arguments) {
    switch (arguments->value) {
    case 0:
        x1_nmlModelSetFadeInCancel(STAGE_FADE_CANCEL_FRAMES);
        x1_nmlModelSetFadeOutCancel(STAGE_FADE_CANCEL_FRAMES);
        break;
    case 1: x1_nmlModelSetFadeOutCancel(STAGE_FADE_CANCEL_FRAMES); break;
    case 2: x1_nmlModelSetFadeInCancel(STAGE_FADE_CANCEL_FRAMES); break;
    }
}

/*
 * Native Stage.setVisible(int, boolean): shows or hides one part of the current
 * model. A negative part index applies the visibility to all parts.
 */
void x1_Java_xeno_Stage_setVisible__IZ(JThread *thread, StageVisibleCall *arguments) {
    StageModel *model = x1_GameLoopState.model;
    NmlModelPartListView *parts;

    if (model == 0 || model->id == 0) {
        return;
    }
    /* The model's integer ID is also the address of its part list. */
    parts = (NmlModelPartListView *)model->id;
    if (arguments->part_index >= 0) {
        if (arguments->part_index < parts->part_count) {
            x1_nmlModelSetPartsVisible(parts, arguments->part_index, arguments->visible);
        }
    } else {
        return x1_nmlModelInitPartsVisible(parts, arguments->visible);
    }
}

/*
 * Native Stage.setCFBG: draw type 0 clears the background mode; types 1 and 2
 * run the matching background draw routine.
 */
void x1_Java_xeno_Stage_setCFBG__II_F(JThread *thread, StageCFBGCall *arguments) {
    StageBackground *background = arguments->background;

    switch (arguments->draw_type) {
    case 0:
        x1_GameLoopState.background_mode = 0;
        x1_GameLoopState.background_parameter = 0;
        break;
    case 1: x1_GameBgDrawType1Entry(background->draw_parameter, background); break;
    case 2: x1_GameBgDrawType2Entry(background->draw_parameter, background); break;
    }
}

void x1_Java_xeno_Stage_setEffectRender__I(JThread *thread, StageIntCall *arguments) {
    x1_nmlModelSetEffectWrite(arguments->value);
}

void x1_Java_xeno_Stage_renderCommand__I(JThread *thread, StageIntCall *arguments) {
    x1_GameLoopState.render_command = arguments->value;
}

/*
 * Native Stage.setBgColor(float, float, float): packs the 0..1 red, green and
 * blue values into a 0x00BBGGRR colour and sets it as the render clear colour.
 */
void x1_Java_xeno_Stage_setBgColor__FFF(JThread *thread, StageBgColorCall *arguments) {
    x1_xglRenderClearColor((((unsigned int)(arguments->blue * STAGE_COLOR_MAX) & 0xffu) << 16) +
                        (((unsigned int)(arguments->green * STAGE_COLOR_MAX) & 0xffu) << 8) +
                        ((unsigned int)(arguments->red * STAGE_COLOR_MAX) & 0xffu));
}

void x1_Java_xeno_Stage_setBgClip__I(JThread *thread, StageIntCall *arguments) {
    x1_GameLoopState.bg_clip = arguments->value;
}

void x1_Java_xeno_Stage_clrBackBuffer__(void) {
    x1_nmlModelSetBackBufferClear();
}
