#ifndef SRC_MAIN_FORMAT_H
#define SRC_MAIN_FORMAT_H

#include "shared.h"
#include "main/find_native_method.h"
#include "main/init_vm.h"
#include "main/jni.h"
#include "main/twsys_init.h"
#include "x1_script_mem.h"

/* Byte capacity of the buffer each Format.toString native formats into. */
#define FORMAT_STRING_CAPACITY 255

/*
 * The shared String that Format.toString(float), toString(int) and toString(boolean) format
 * into and return: the String object, the byte array that is its value, and the bytes.
 *
 * The original made the two objects in the script heap on the first call and kept their
 * address in a static pointer for good, also across the resets that empty the heap. In the
 * port the three parts are one record of the game's range that lives as long as the script
 * memory, and the class words are written at every call.
 */
typedef struct FormatSharedString {
    VMStringObject string;
    VMArrayHeader value;
    char text[FORMAT_STRING_CAPACITY + 1];
} FormatSharedString;

extern const char x1_floatFormat[];
extern const char x1_integerFormat[];

/* The byte class is owned by init_vm.c. */
extern JavaClass *x1_classByte;
/* The String object of the shared record, null before the first use. */
extern VMStringObject *x1_JAVA_tmpString;

void *x1_newArray(JavaClass *elementType, int length);
JavaClass *x1_lookupArray(JavaClass *elementType);

#endif /* SRC_MAIN_FORMAT_H */
