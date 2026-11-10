#include "common.h"
#include "shared.h"
#include "format.h"
#include "main/init_vm.h"

/*
 * The script VM's per-thread context (JThread, declared in src/main/chr.h).
 * These natives never read the context.
 */
typedef struct JThread JThread;

/* Byte capacity of the buffer each Format.toString native formats into. */
#define FORMAT_STRING_CAPACITY 255

extern unsigned int strlen(const char *string);

/* Shared temporary String that the toString natives format into and return. */
FormatString *x1_JAVA_tmpString = 0;

const char x1_integerFormat[4] = "%d";

const char x1_floatFormat[8] = "%f";

void x1_Java_xeno_util_Format_floatToIntBits__F(JThread *thread, int *arguments, unsigned int *result) {
    result[0] = arguments[0];
}

void x1_Java_xeno_util_Format_intBitsToFloat__I(JThread *thread, int *arguments, float *result) {
    result[0] = (float)arguments[0];
}

/* Empty native: it neither computes nor stores a result. */
void x1_Java_xeno_util_Format_toInt__Ljava_lang_String_(JThread *thread, void *arguments, unsigned int *result) {}

/* Formats the char argument as a decimal number into a new String. */
void x1_Java_xeno_util_Format_toString__C(JThread *thread, VMSlot *arguments, VMSlot *result) {
    FormatString *string;
    FormatByteArray *allocated_array;
    FormatByteArray *stored_array;
    int character;

    string = x1_newObject(x1_classString);
    allocated_array = x1_newArray(x1_classByte, FORMAT_STRING_CAPACITY);
    string->value = allocated_array;
    character = arguments[0].s;
    sprintf((char *)allocated_array->data, x1_integerFormat, character);
    stored_array = string->value;
    stored_array->length = strlen((char *)stored_array->data);
    result[0].ref = string;
}

/* Formats the float argument into the shared temporary String and returns it. */
void x1_Java_xeno_util_Format_toString__F(JThread *thread, float *arguments, int *result) {
    FormatByteArray *array;
    FormatString **string_slot;

    if (x1_JAVA_tmpString == 0) {
        x1_JAVA_tmpString = x1_newObject(x1_classString);
        x1_JAVA_tmpString->value = x1_newArray(x1_classByte, FORMAT_STRING_CAPACITY);
    }

    sprintf((char *)x1_JAVA_tmpString->value->data, x1_floatFormat, (double)arguments[0]);
    array = x1_JAVA_tmpString->value;
    array->length = strlen((char *)array->data);
    string_slot = &x1_JAVA_tmpString;
    *result = (int)*string_slot;
}

/* Formats the int argument into the shared temporary String and returns it. */
void x1_Java_xeno_util_Format_toString__I(JThread *thread, int *arguments, int *result) {
    unsigned char *end;
    FormatByteArray *source_array;
    FormatByteArray *stored_array;

    if (x1_JAVA_tmpString == 0) {
        x1_JAVA_tmpString = x1_newObject(x1_classString);
        x1_JAVA_tmpString->value = x1_newArray(x1_classByte, FORMAT_STRING_CAPACITY);
    }

    source_array = x1_JAVA_tmpString->value;
    end = x1_STRING_int(source_array->data, arguments[0]);
    *end = 0;
    stored_array = x1_JAVA_tmpString->value;
    stored_array->length = end - stored_array->data;
    *result = (int)x1_JAVA_tmpString;
}

/* Formats the argument as a decimal integer into the shared temporary String and returns it. */
void x1_Java_xeno_util_Format_toString__Z(JThread *thread, unsigned char *arguments, int *result) {
    FormatString *string;
    FormatString **string_slot;
    FormatByteArray *array;

    string = x1_JAVA_tmpString;
    if (string == 0) {
        x1_JAVA_tmpString = x1_newObject(x1_classString);
        x1_JAVA_tmpString->value = x1_newArray(x1_classByte, FORMAT_STRING_CAPACITY);
        string = x1_JAVA_tmpString;
    }

    sprintf((char *)string->value->data, x1_integerFormat, arguments[0]);
    array = x1_JAVA_tmpString->value;
    array->length = strlen((char *)array->data);
    string_slot = &x1_JAVA_tmpString;
    *result = (int)*string_slot;
}
