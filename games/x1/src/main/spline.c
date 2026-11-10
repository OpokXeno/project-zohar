#include "common.h"
#include "shared.h"
#include "main/jni.h"
#include "main/spline.h"
#include "spline.h"
#include "main/spl.h"
#include "spl.h"

/* The record under the names of main/spl.c, whose functions work on it. */
_Static_assert(sizeof(Spline) == sizeof(SplineState), "one record, two views");
_Static_assert(offsetof(Spline, weight_mode) == offsetof(SplineState, first_key), "one record, two views");
_Static_assert(offsetof(Spline, duration) == offsetof(SplineState, last_key), "one record, two views");
_Static_assert(offsetof(Spline, control_points) == offsetof(SplineState, samples), "one record, two views");
_Static_assert(offsetof(Spline, coefficients) == offsetof(SplineState, coefficients), "one record, two views");

/*
 * The natives of xeno/util/Spline. Every native receives the calling script thread, the
 * argument slots and the result slot (include/main/jni.h).
 */

#define SPLINE_HEAP_CATEGORY 0xE /* xmalloc category used for the Spline object */
#define SPLINE_POINT_FLOATS 4    /* a control point is a weight and three components */

/* The spline record of the Spline object in a slot. Null after a report for a bad reference. */
static Spline *splineOf(const VMSlot *slot) {
    return x1_JNI_objectFromRef(x1_slotRef(slot), sizeof(Spline));
}

/* Spline.create(): allocates a spline record in the script heap, stores the Spline class
 * word in it and returns it. Null when the heap is full, where the original wrote the class
 * word through null. */
void x1_Java_xeno_util_Spline_create__(JThread *thread, VMSlot *arguments, VMSlot *result) {
    JavaClass *spline_class;
    Spline *spline;

    spline_class = x1_classJava_xeno_util_Spline;
    spline = x1_xmalloc(sizeof(Spline), SPLINE_HEAP_CATEGORY);
    if (spline == 0) {
        result[0].i = 0;
        return;
    }
    spline->class_pointer = zref_from_ptr(spline_class->classPointer);
    x1_slotSetPtr(&result[0], spline);
}

/*
 * Spline.setCtrlVertex(float[] points, int order, int weightMode, int duration):
 * initializes the spline from its arguments, with three components per point. The array
 * holds four floats per point, and the spline keeps the address of its elements.
 *
 * The original read through a null spline or array. Here such a call does nothing.
 */
void x1_Java_xeno_util_Spline_setCtrlVertex__aFIII(JThread *thread, VMSlot *arguments, VMSlot *result) {
    Spline *spline = splineOf(&arguments[0]);
    VMArrayHeader *control_points = x1_JNI_objectFromRef(x1_slotRef(&arguments[1]), sizeof(VMArrayHeader));
    int order = arguments[2].i;
    int weight_mode = arguments[3].i;
    int point_count;
    float *values;

    if (spline == 0 || control_points == 0 || control_points->length <= 0) {
        return;
    }
    values = x1_script_ref(control_points->data, (size_t)control_points->length * sizeof(float));
    if (values == 0) {
        return;
    }
    spline->weight_mode = weight_mode;
    point_count = (unsigned int)control_points->length / SPLINE_POINT_FLOATS;
    spline->duration = arguments[4].i;
    x1_SPL_init2(spline, order, values, point_count, 3);
}

/*
 * Spline.getValue(int frame): evaluates the spline at frame and returns the point as a
 * shared Vector4f with w set to 1.
 *
 * The vector was a static record of the original. Scripts read its fields, so the port
 * keeps it in the game's range: it is made on the first call and again after the script
 * memory was closed. Every call overwrites it.
 */
void x1_Java_xeno_util_Spline_getValue__I(JThread *thread, VMSlot *arguments, VMSlot *result) {
    static SplineValueVector4f *value;
    Spline *spline = splineOf(&arguments[0]);
    float frame = (float)arguments[1].i;
    float coordinates[3];
    JavaClass *vector_class;
    SplineValueVector4f *vector;

    if (spline == 0) {
        result[0].i = 0;
        return;
    }
    if (value == 0 || !x1_script_ptr_ok(value, sizeof(SplineValueVector4f))) {
        value = x1_script_record_alloc(sizeof(SplineValueVector4f), "x1 Spline.getValue vector");
        if (value == 0) {
            result[0].i = 0;
            return;
        }
    }
    x1_SPL_getValueXYZ(coordinates, spline, frame);
    vector = value;
    vector_class = x1_classJava_xeno_util_Vector4f;
    vector->x = coordinates[0];
    vector->y = coordinates[1];
    vector->z = coordinates[2];
    vector->w = 1.0f;
    vector->class_ref = zref_from_ptr(vector_class->classPointer);
    x1_slotSetPtr(&result[0], vector);
}
