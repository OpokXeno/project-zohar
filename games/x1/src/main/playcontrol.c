#include "common.h"
#include "shared.h"
#include "main/jni.h"
#include "main/play.h"
#include "playcontrol.h"
#include "main/init_vm.h"
#include "main/string_utf_get_hash.h"

/*
 * The natives of xeno/PlayControl. Every native receives the calling script thread, the
 * argument slots and the result slot (include/main/jni.h). For an instance method
 * arguments[0] is the controller and the declared parameters follow.
 *
 * A PlayControl object is the playback controller record of main/play.c itself, which lies
 * in the game's range. The camera data and the time chart that a script hands over are
 * objects that Toolkit.loadResource returned: references to file data.
 *
 * The original read through a null controller, observer or string. Here such a call does
 * nothing.
 */

/* The controller record of the PlayControl object in a slot. */
static Play *playOf(const VMSlot *slot) {
    return x1_JNI_objectFromRef(x1_slotRef(slot), sizeof(Play));
}

/* The method name()V of the observer's class, or null when a reference is bad. */
static JavaMethod *observerMethod(SceneObject observer, zref name) {
    int length;
    const char *bytes = x1_JNI_getStringBytes(name, &length);
    JavaClass *observer_class = observer != 0 ? x1_JNI_getObjectClass(observer) : 0;

    if (bytes == 0 || observer_class == 0) {
        return 0;
    }
    return x1_findMethod(observer_class, x1_loadConstString(bytes, length), x1_TYPE_Void);
}

/*
 * PlayControl.create(): returns the current playback controller as a script object. The
 * class word that the original writes is that of xeno/util/Window, not of a class of its
 * own.
 */
void x1_Java_xeno_PlayControl_create__(JThread *thread, VMSlot *arguments, VMSlot *result) {
    JavaClass *window_class;
    Play *play;

    window_class = x1_classJava_xeno_util_Window;
    play = x1_PLAY_getCurrent();
    if (play == 0) {
        result[0].i = 0;
        return;
    }
    x1_slotSetRef(&result[0], x1_JNI_bindRecord(play, window_class));
}

/* Returns the playback controller's signal word. */
void x1_Java_xeno_PlayControl_getSignal__(JThread *thread, VMSlot *arguments, VMSlot *result) {
    Play *play = playOf(&arguments[0]);

    result[0].i = play != 0 ? (int)play->signal : 0;
}

/* Sets the playback controller's signal word to the given value. */
void x1_Java_xeno_PlayControl_signal__I(JThread *thread, VMSlot *arguments, VMSlot *result) {
    Play *play = playOf(&arguments[0]);

    if (play != 0) {
        play->signal = arguments[1].i;
    }
}

/* Stores the camera index (the low halfword of its slot) and flags, then sets up the playback controller. */
void x1_Java_xeno_PlayControl_init__II(JThread *thread, VMSlot *arguments, VMSlot *result) {
    Play *play = playOf(&arguments[0]);

    if (play == 0) {
        return;
    }
    play->cameraIndex = arguments[1].s;
    play->flags = arguments[2].i;
    x1_PLAY_setup(play);
}

/*
 * PlayControl.init(int camera, int flags, int startFrame, int endFrame, float step):
 * initializes the playback controller like init__II, and converts the frame range
 * and frame step to seconds for the start time, end time and current time.
 */
void x1_Java_xeno_PlayControl_init__IIIIF(JThread *thread, VMSlot *arguments, VMSlot *result) {
    Play *control = playOf(&arguments[0]);
    int start_frame;
    int end_frame;
    float start_time;
    float frame_step;

    if (control == 0) {
        return;
    }
    start_frame = arguments[3].i;
    end_frame = arguments[4].i;
    frame_step = arguments[5].f;
    control->cameraIndex = arguments[1].s;
    control->flags = arguments[2].i;
    x1_PLAY_setup(control);
    start_time = (float)start_frame * PLAY_SECONDS_PER_FRAME;
    control->startTime = start_time;
    control->endTime = (float)end_frame * PLAY_SECONDS_PER_FRAME;
    control->currentTime = start_time;
    control->frameStep = frame_step * PLAY_SECONDS_PER_FRAME;
}

/* PlayControl.loadCamera(Object): stores the camera data that the object refers to as the
 * playback controller's source. */
void x1_Java_xeno_PlayControl_loadCamera__Ljava_lang_Object_(JThread *thread, VMSlot *arguments, VMSlot *result) {
    Play *play = playOf(&arguments[0]);

    if (play != 0) {
        play->source = x1_script_peer(x1_slotRef(&arguments[1]));
    }
}

/* PlayControl.loadTimeChart(Object): hands the time chart that the object refers to to PLAY_setTimeChart. */
void x1_Java_xeno_PlayControl_loadTimeChart__Ljava_lang_Object_(JThread *thread, VMSlot *arguments,
                                                                VMSlot *result) {
    Play *play = playOf(&arguments[0]);

    if (play != 0) {
        x1_PLAY_setTimeChart(play, x1_script_peer(x1_slotRef(&arguments[1])));
    }
}

void x1_Java_xeno_PlayControl_start__(JThread *thread, VMSlot *arguments, VMSlot *result) {
    Play *play = playOf(&arguments[0]);

    if (play != 0) {
        play->flags |= PLAY_FLAG_ENABLED;
    }
}

void x1_Java_xeno_PlayControl_stop__(JThread *thread, VMSlot *arguments, VMSlot *result) {
    Play *play = playOf(&arguments[0]);

    if (play != 0) {
        play->flags &= ~PLAY_FLAG_ENABLED;
    }
}

/* PlayControl.setObserver(int event, int key, Object observer, String method): registers
 * the named method of the observer object as the callback for the event. */
void x1_Java_xeno_PlayControl_setObserver__IILjava_lang_Object_Ljava_lang_String_(JThread *thread,
                                                                                  VMSlot *arguments,
                                                                                  VMSlot *result) {
    Play *control = playOf(&arguments[0]);
    SceneObject observer = x1_JNI_objectFromRef(x1_slotRef(&arguments[3]), sizeof(ObjectHeader));
    JavaMethod *method;

    if (control == 0 || observer == 0) {
        return;
    }
    method = observerMethod(observer, x1_slotRef(&arguments[4]));
    x1_PLAY_setObserver(control, arguments[1].i, arguments[2].i, observer, method);
}

/*
 * PlayControl.setObserver(int event, String chart, Object observer, String method):
 * registers the named method of the observer as the callback for the event of the
 * named time chart's entry. Does nothing when the chart has no such entry.
 */
void x1_Java_xeno_PlayControl_setObserver__ILjava_lang_String_Ljava_lang_Object_Ljava_lang_String_(
    JThread *thread, VMSlot *arguments, VMSlot *result) {
    Play *control = playOf(&arguments[0]);
    SceneObject observer = x1_JNI_objectFromRef(x1_slotRef(&arguments[3]), sizeof(ObjectHeader));
    JavaMethod *method;
    int chart_name_length;
    const char *chart_name;
    int event_key;

    if (control == 0 || observer == 0) {
        return;
    }
    method = observerMethod(observer, x1_slotRef(&arguments[4]));
    chart_name = x1_JNI_getStringBytes(x1_slotRef(&arguments[2]), &chart_name_length);
    if (chart_name == 0) {
        return;
    }
    event_key = x1_TCH_getInfoID(control->timeChart, chart_name, chart_name_length);
    if (event_key < 0) {
        return;
    }

    x1_PLAY_setObserver(control, arguments[1].i, event_key, observer, method);
}

/* Returns the playback controller's callback-parameter object, which is part of the
 * controller's record. */
void x1_Java_xeno_PlayControl_getParams__(JThread *thread, VMSlot *arguments, VMSlot *result) {
    Play *play = playOf(&arguments[0]);

    if (play == 0) {
        result[0].i = 0;
        return;
    }
    x1_slotSetPtr(&result[0], x1_PLAY_getCallBackParams(play));
}
