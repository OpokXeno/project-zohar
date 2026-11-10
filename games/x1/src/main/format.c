#include "common.h"
#include "shared.h"
#include "format.h"
#include "main/init_vm.h"

/*
 * The natives of xeno/util/Format. Every native receives the calling script thread, the
 * argument slots and the result slot (include/main/jni.h). These are static methods, so
 * the parameters start at arguments[0]. The natives never read the thread.
 */

/* Shared temporary String that the toString natives format into and return. */
VMStringObject *x1_JAVA_tmpString = 0;

const char x1_integerFormat[4] = "%d";

const char x1_floatFormat[8] = "%f";

/*
 * The shared String, made on the first use and again after the script memory was closed.
 * Null when the game's range is full or the machine has no String class.
 */
static FormatSharedString *sharedString(void) {
    static FormatSharedString *shared;
    JavaClass *array_class;

    if (x1_classString == 0 || x1_classByte == 0) {
        return 0;
    }
    if (shared == 0 || !x1_script_ptr_ok(shared, sizeof(FormatSharedString))) {
        shared = x1_script_record_alloc(sizeof(FormatSharedString), "x1 Format.toString string");
        if (shared == 0) {
            x1_JAVA_tmpString = 0;
            return 0;
        }
    }
    array_class = x1_lookupArray(x1_classByte);
    shared->string.header.classPointer = zref_from_ptr(x1_classString->classPointer);
    shared->string.value = zref_from_ptr(&shared->value);
    shared->value.classPointer = array_class != 0 ? zref_from_ptr(array_class->classPointer) : 0;
    shared->value.data = zref_from_ptr(shared->text);
    x1_JAVA_tmpString = &shared->string;
    return shared;
}

/* Stores the raw bits of the float argument as the int result. */
void x1_Java_xeno_util_Format_floatToIntBits__F(JThread *thread, VMSlot *arguments, VMSlot *result) {
    result[0].i = arguments[0].i;
}

/* Converts the value of the int argument to a float. The bits are not reinterpreted. */
void x1_Java_xeno_util_Format_intBitsToFloat__I(JThread *thread, VMSlot *arguments, VMSlot *result) {
    result[0].f = (float)arguments[0].i;
}

/* Empty native: it neither computes nor stores a result. */
void x1_Java_xeno_util_Format_toInt__Ljava_lang_String_(JThread *thread, VMSlot *arguments, VMSlot *result) {}

/* Formats the char argument as a decimal number into a new String of the script heap. */
void x1_Java_xeno_util_Format_toString__C(JThread *thread, VMSlot *arguments, VMSlot *result) {
    VMStringObject *string;
    VMArrayHeader *array;
    char *text;
    int character;

    character = arguments[0].s;
    string = x1_newObject(x1_classString);
    array = x1_newArray(x1_classByte, FORMAT_STRING_CAPACITY);
    /* The original wrote through null when the script heap was full. */
    if (string == 0 || array == 0) {
        result[0].i = 0;
        return;
    }
    string->value = zref_from_ptr(array);
    text = zref_to_ptr(array->data);
    snprintf(text, FORMAT_STRING_CAPACITY, x1_integerFormat, character);
    array->length = strlen(text);
    x1_slotSetPtr(&result[0], string);
}

/* Formats the float argument into the shared temporary String and returns it. */
void x1_Java_xeno_util_Format_toString__F(JThread *thread, VMSlot *arguments, VMSlot *result) {
    float value = arguments[0].f;
    FormatSharedString *shared = sharedString();

    if (shared == 0) {
        result[0].i = 0;
        return;
    }
    snprintf(shared->text, sizeof(shared->text), x1_floatFormat, (double)value);
    shared->value.length = strlen(shared->text);
    x1_slotSetPtr(&result[0], &shared->string);
}

/* Formats the int argument into the shared temporary String and returns it. */
void x1_Java_xeno_util_Format_toString__I(JThread *thread, VMSlot *arguments, VMSlot *result) {
    int value = arguments[0].i;
    FormatSharedString *shared = sharedString();
    unsigned char *end;

    if (shared == 0) {
        result[0].i = 0;
        return;
    }
    end = x1_STRING_int((unsigned char *)shared->text, value);
    *end = 0;
    shared->value.length = end - (unsigned char *)shared->text;
    x1_slotSetPtr(&result[0], &shared->string);
}

/* Formats the boolean argument as a decimal integer into the shared temporary String and returns it. */
void x1_Java_xeno_util_Format_toString__Z(JThread *thread, VMSlot *arguments, VMSlot *result) {
    int value = arguments[0].b;
    FormatSharedString *shared = sharedString();

    if (shared == 0) {
        result[0].i = 0;
        return;
    }
    snprintf(shared->text, sizeof(shared->text), x1_integerFormat, value);
    shared->value.length = strlen(shared->text);
    x1_slotSetPtr(&result[0], &shared->string);
}
