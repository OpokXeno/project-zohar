#include "common.h"
#include "main/stage_2.h"
#include "stage_2.h"
#include "main/nml_model_set.h"

/*
 * The natives of xeno/Stage. Every native receives the calling script thread, the argument
 * slots and the result slot (include/main/jni.h). start, stop and play are called on a
 * Stage object, which is arguments[0]. The other natives are static: their parameters start
 * at arguments[0].
 */

/* JThread.flags set when start is called on the running thread itself. */
#define STAGE_THREAD_START_SELF 0x21
#define STAGE_FADE_CANCEL_FRAMES 60
#define STAGE_COLOR_MAX 255.0f /* channel scale of setBgColor's 0..1 floats */
#define STAGE_SCRIPT_NAME_SIZE 256

const char x1_stagePeerFieldName[8] = "peer";

/*
 * Native Stage.start(int, Object). With action 1, takes the method name from
 * the second argument, resets the peer thread to run that method and marks it
 * running. The thread is looked up by the stage's peer record.
 */
void x1_Java_xeno_Stage_start__ILjava_lang_Object_(JThread *thread, VMSlot *arguments, VMSlot *failure_result) {
    JavaClass *scene_class = x1_classJava_xeno_Stage;
    SceneObject object = x1_XTK_argObject(&arguments[0]);
    int action = arguments[1].i;
    zref method_name = x1_slotRef(&arguments[2]);
    StagePeerRecord *peer;
    SceneString *name;
    JavaMethod *method;
    JThread *peer_thread;

    /* The class test of the original read the class word of a null object. */
    if (object == 0 || x1_JNI_isInstanceOf(object, scene_class) == 0) {
        failure_result[0].i = 0;
        return;
    }

    peer = x1_XTK_peer(object, scene_class, x1_stagePeerFieldName);
    if (action != 0) {
        if (action == 1) {
            int length;
            const char *bytes = x1_JNI_getStringBytes(method_name, &length);

            /* The original wrote the state of a null peer and read a null name. */
            if (peer == 0 || bytes == 0) {
                return;
            }
            peer->words[STAGE_PEER_STATE_INDEX] = 0;
            peer->words[STAGE_PEER_STATE_INDEX + 1] = 0;
            scene_class = x1_JNI_getObjectClass(object);
            name = x1_loadConstString(bytes, length);
            method = x1_findMethod(scene_class, name, x1_TYPE_Void);
            peer_thread = x1_JTHREAD_get(peer);
            if (peer_thread != 0) {
                peer_thread->reset = x1_JTHREAD_defaultStage;
                peer_thread->method = method;
                peer_thread->flags |= STAGE_THREAD_RUNNING;
            }
            /* The original set the flags of a null thread when the peer had no thread and
             * the call came without one. */
            if (peer_thread != 0 && peer_thread == thread) {
                peer_thread->flags |= STAGE_THREAD_START_SELF;
            }
        }
    }
}

/* Native Stage.stop(): clears the running flag of the peer thread. */
void x1_Java_xeno_Stage_stop__(JThread *thread, VMSlot *arguments, VMSlot *failure_result) {
    SceneObject object = x1_XTK_argObject(&arguments[0]);
    void *peer;
    JThread *peer_thread;

    if (object == 0 || x1_JNI_isInstanceOf(object, x1_classJava_xeno_Stage) == 0) {
        failure_result[0].i = 0;
        return;
    }
    peer = x1_XTK_peer(object, x1_classJava_xeno_Stage, x1_stagePeerFieldName);
    peer_thread = x1_JTHREAD_get(peer);
    if (peer_thread != 0) {
        peer_thread->flags &= ~STAGE_THREAD_RUNNING;
    }
}

/*
 * Native Stage.play(String): loads the named script with the development loader and runs
 * it, and makes the calling thread wait until the game state's flag 0x800 is clear. The
 * loader takes the name as a C string, so it gets a copy that ends with a NUL.
 */
void x1_Java_xeno_Stage_play__Ljava_lang_String_(JThread *thread, VMSlot *arguments, VMSlot *result) {
    char name[STAGE_SCRIPT_NAME_SIZE];
    int length = x1_JNI_getStringUTF(x1_slotRef(&arguments[1]), name, sizeof(name));

    thread->wait_kind = JTHREAD_WAIT_GAME;
    thread->resume_frames = thread->frame_depth;
    thread->flags |= JTHREAD_FLAGS_BUSY;
    /* The original read the text of a null string. */
    if (length < 0) {
        return;
    }
    x1_SCRIPT_load_DBG(name);
    x1_SCRIPT_exec();
}

void x1_Java_xeno_Stage_setPartsLast__I(JThread *thread, VMSlot *arguments, VMSlot *result) {
    StageModel *model;

    model = x1_GameLoopState.model;
    if (model != 0 && model->id != 0) {
        x1_nmlModelSetMapLastEntry(model->id, arguments[0].i);
    }
}

void x1_Java_xeno_Stage_setPartsLastReset__(JThread *thread, VMSlot *arguments, VMSlot *result) {
    x1_nmlModelSetMapLastInit();
}

void x1_Java_xeno_Stage_setColor__FFF(JThread *thread, VMSlot *arguments, VMSlot *result) {
    x1_GameLoopState.color_r = arguments[0].f;
    x1_GameLoopState.color_g = arguments[1].f;
    x1_GameLoopState.color_b = arguments[2].f;
}

/*
 * Native Stage.setFade(int, int, float, float, float): stores the fade mode,
 * duration and colour, clamps the colour channels to 0..1 and the duration to
 * at least one frame, then starts the fade script.
 */
void x1_Java_xeno_Stage_setFade__IIFFF(JThread *thread, VMSlot *arguments, VMSlot *result) {
    int channel;
    int duration_frames = arguments[1].i;

    x1_GameLoopState.fade_mode = arguments[0].i;
    x1_GameLoopState.fade.components.duration = (float)duration_frames;
    x1_GameLoopState.fade.components.color[0] = arguments[2].f;
    x1_GameLoopState.fade.components.color[1] = arguments[3].f;
    x1_GameLoopState.fade.components.color[2] = arguments[4].f;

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
    /* Snapshot both doubleword lanes of the fade record. */
    x1_GameLoopState.previous_fade.aligned_words[0] = x1_GameLoopState.fade.aligned_words[0];
    x1_GameLoopState.previous_fade.aligned_words[1] = x1_GameLoopState.fade.aligned_words[1];
    x1_SCRIPT_fade(duration_frames);
}

/*
 * Native Stage.setEventFade: passes the first four arguments to
 * nmlModelSetFadeInInterrupt, then sets up a fade from the last four.
 */
void x1_Java_xeno_Stage_setEventFade__IFFFIFFF(JThread *thread, VMSlot *arguments, VMSlot *result) {
    int frames = arguments[4].i;

    x1_nmlModelSetFadeInInterrupt(arguments[0].i, arguments[1].f, arguments[2].f, arguments[3].f);

    x1_GameLoopState.fade_mode = 0;
    x1_GameLoopState.fade.components.duration = (float)frames;
    x1_GameLoopState.fade.components.color[0] = arguments[5].f;
    x1_GameLoopState.fade.components.color[1] = arguments[6].f;
    x1_GameLoopState.fade.components.color[2] = arguments[7].f;
    x1_SCRIPT_fade(frames);
}

void x1_Java_xeno_Stage_setFrameRender__II(JThread *thread, VMSlot *arguments, VMSlot *result) {
    x1_nmlModelSetBackBuffer(arguments[0].i, arguments[1].i, -1, 0);
}

/* Native Stage.setFadeCancel(int): cancels the fade-in (2), fade-out (1) or both (0). */
void x1_Java_xeno_Stage_setFadeCancel__I(JThread *thread, VMSlot *arguments, VMSlot *result) {
    switch (arguments[0].i) {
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
void x1_Java_xeno_Stage_setVisible__IZ(JThread *thread, VMSlot *arguments, VMSlot *result) {
    StageModel *model = x1_GameLoopState.model;
    NmlModelPartListView *parts;
    int part_index = arguments[0].i;
    int visible = arguments[1].b;

    if (model == 0 || model->id == 0) {
        return;
    }
    /* The address of the map's model is also that of its part list. */
    parts = model->id;
    if (part_index >= 0) {
        if (part_index < parts->part_count) {
            x1_nmlModelSetPartsVisible(parts, part_index, visible);
        }
    } else {
        x1_nmlModelInitPartsVisible(parts, visible);
    }
}

/*
 * Native Stage.setCFBG(int, int, float[]): draw type 0 clears the background mode. Types 1
 * and 2 run the entry of the matching background draw routine. The original handed both
 * entries the address of the array's elements and the array. Neither reads them: the first
 * takes no arguments here and the second gets the array.
 */
void x1_Java_xeno_Stage_setCFBG__II_F(JThread *thread, VMSlot *arguments, VMSlot *result) {
    StageBackground *background = x1_JNI_objectFromRef(x1_slotRef(&arguments[2]), sizeof(StageBackground));

    switch (arguments[0].i) {
    case 0:
        x1_GameLoopState.background_mode = 0;
        x1_GameLoopState.background_parameter = 0;
        break;
    case 1: x1_GameBgDrawType1Entry(); break;
    case 2: x1_GameBgDrawType2Entry(0, background); break;
    }
}

void x1_Java_xeno_Stage_setEffectRender__I(JThread *thread, VMSlot *arguments, VMSlot *result) {
    x1_nmlModelSetEffectWrite(arguments[0].i);
}

void x1_Java_xeno_Stage_renderCommand__I(JThread *thread, VMSlot *arguments, VMSlot *result) {
    x1_GameLoopState.render_command = arguments[0].i;
}

/*
 * Native Stage.setBgColor(float, float, float): packs the 0..1 red, green and
 * blue values into a 0x00BBGGRR colour and sets it as the render clear colour.
 */
void x1_Java_xeno_Stage_setBgColor__FFF(JThread *thread, VMSlot *arguments, VMSlot *result) {
    unsigned int red = (unsigned int)zrt_float_to_int(arguments[0].f * STAGE_COLOR_MAX) & 0xffu;
    unsigned int green = (unsigned int)zrt_float_to_int(arguments[1].f * STAGE_COLOR_MAX) & 0xffu;
    unsigned int blue = (unsigned int)zrt_float_to_int(arguments[2].f * STAGE_COLOR_MAX) & 0xffu;

    x1_xglRenderClearColor((blue << 16) + (green << 8) + red);
}

void x1_Java_xeno_Stage_setBgClip__I(JThread *thread, VMSlot *arguments, VMSlot *result) {
    x1_GameLoopState.bg_clip = arguments[0].i;
}

void x1_Java_xeno_Stage_clrBackBuffer__(JThread *thread, VMSlot *arguments, VMSlot *result) {
    x1_nmlModelSetBackBufferClear();
}
