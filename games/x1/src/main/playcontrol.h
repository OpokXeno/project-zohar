#ifndef SRC_MAIN_PLAYCONTROL_H
#define SRC_MAIN_PLAYCONTROL_H

#include "main/find_native_method.h"
#include "main/get_method_signature_class.h"
#include "main/init_vm.h"
#include "main/jni.h"
#include "main/play.h"
#include "main/string_utf_get_hash.h"
#include "x1_script_mem.h"

/* Defined in src/main/play.c. */
Play *x1_PLAY_getCurrent(void);
void x1_PLAY_setup(Play *play);
void x1_PLAY_setObserver(Play *play, int event_id, int event_key, SceneObject observer, JavaMethod *method);
/* Stores its second argument into the playback controller's timeChart field. */
void x1_PLAY_setTimeChart(Play *play, void *time_chart);
TCHParams *x1_PLAY_getCallBackParams(Play *play);

/* Defined in src/main/tch.c: the index of the named entry of a time chart, negative when it has none. */
extern int x1_TCH_getInfoID(void *chart, const char *name, int length);

#endif
