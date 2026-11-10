#include "common.h"
#include "shared.h"
#include "main/jni.h"
#include "main/toolkit.h"
#include "main/xgl_pad.h"

/*
 * The natives of xeno/util/Input. Every native receives the calling script thread, the
 * argument slots and the result slot (include/main/jni.h).
 *
 * An Input object stands for one controller: its "id" field selects the pad record that the
 * getters read. The button words of a record are those at +0x28 (held), +0x2a (pressed) and
 * +0x2c (repeat) of the original.
 */

/* Number of pad records. */
#define INPUT_PAD_COUNT 2

extern XglPadRecord x1_PadData[INPUT_PAD_COUNT];

/* The "id" field name every lookup below looks up. */
const char x1_inputIdFieldName[] = "id";

/*
 * The pad record of an Input object. The original indexed the pad records with the id
 * without a test and read whatever lay behind them for an id that is no controller. Here
 * such an object is reported and has no record.
 */
static const XglPadRecord *inputPad(const VMSlot *slot) {
    SceneObject object = x1_XTK_argObject(slot);
    int id;

    if (object == 0) {
        return 0;
    }
    id = x1_XTK_field(object, x1_classJava_xeno_util_Input, x1_inputIdFieldName)->i;
    if (id < 0 || id >= INPUT_PAD_COUNT) {
        x1_script_fault("Input object with controller number %d", id);
        return 0;
    }
    return &x1_PadData[id];
}

/*
 * Input.create(int) builds the xeno/util/Input instance the getters below
 * are called on: it allocates the instance, stores the requested controller
 * number in the class's "id" field and returns the new reference through
 * the call's result slot.
 */
void x1_Java_xeno_util_Input_create__I(JThread *thread, VMSlot *arguments, VMSlot *result) {
    int id = arguments[0].i;
    SceneObject object;

    object = x1_newObject(x1_classJava_xeno_util_Input);
    /* The original wrote the field of a null object when the script heap was full. */
    if (object == 0) {
        result[0].i = 0;
        return;
    }
    x1_XTK_field(object, x1_classJava_xeno_util_Input, x1_inputIdFieldName)->i = id;
    x1_slotSetPtr(&result[0], object);
}

void x1_Java_xeno_util_Input_getButton__(JThread *thread, VMSlot *arguments, VMSlot *result) {
    const XglPadRecord *pad = inputPad(&arguments[0]);

    result[0].i = pad != 0 ? pad->buttons : 0;
}

void x1_Java_xeno_util_Input_getEdge__(JThread *thread, VMSlot *arguments, VMSlot *result) {
    const XglPadRecord *pad = inputPad(&arguments[0]);

    result[0].i = pad != 0 ? pad->pressed : 0;
}

void x1_Java_xeno_util_Input_getRepeat__(JThread *thread, VMSlot *arguments, VMSlot *result) {
    const XglPadRecord *pad = inputPad(&arguments[0]);

    result[0].i = pad != 0 ? pad->repeated : 0;
}
