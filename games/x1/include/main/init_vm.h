#ifndef INCLUDE_MAIN_INIT_VM_H
#define INCLUDE_MAIN_INIT_VM_H

#include "shared.h"
#include "main/find_native_method.h"
#include "main/jni.h"
#include "zohar/zmem.h"

/*
 * References in slots. A slot (VMSlot, main/jni.h) holds an integer, a float or an object
 * reference. In the port a reference is a zref: a 32-bit offset from the base of the game's
 * memory range, 0 for null. The machine reads and writes it through the slot's integer view
 * with the two helpers below, so that it never depends on the width of the slot's pointer
 * view.
 */
static inline zref x1_slotRef(const VMSlot *slot) {
    return (zref)slot->i;
}
static inline void x1_slotSetRef(VMSlot *slot, zref reference) {
    slot->i = (int)reference;
}
/* Stores the reference of a pointer into the game's range. */
static inline void x1_slotSetPtr(VMSlot *slot, const void *pointer) {
    slot->i = (int)zref_from_ptr(pointer);
}

/*
 * JThread.flags: a guard of the machine stopped the thread (a bad reference, a stack that is
 * full, a method that cannot be resolved). The interpreter sets it together with DONE and
 * WAITING and clears RUNNABLE, and does not run the thread again until JNI_initThread clears
 * its flags.
 */
#define JTHREAD_FLAG_FAULTED 0x100

void x1_initVM(void);

extern JavaClass *x1_classClass;
extern JavaClass *x1_classObject;
extern JavaClass *x1_classString;

/* Functions and data used by other translation units. */
extern SceneString *x1_TYPE_Void;
extern JavaClass *x1_classBoolean;
extern JavaClass *x1_classChar;
extern JavaClass *x1_classShort;
extern JavaClass *x1_classInt;
extern JavaClass *x1_classLong;
extern JavaClass *x1_classFloat;
extern JavaClass *x1_classDouble;
extern SceneString *x1_NAME_Constructor;
extern SceneString *x1_NAME_Init;
extern void *x1_initVMThread;
extern SceneString *x1_ATTR_Code;
extern SceneString *x1_ATTR_Exceptions;
extern SceneString *x1_ATTR_LineNumberTable;
extern SceneString *x1_ATTR_ConstantValue;
extern void (*x1_jthreadResetFunc)(void);
/* The head of the list of script threads. initVM clears it, JNI_createThread fills it. */
extern void *x1_jthreadTop;
/* An 8-byte record that initVM clears a halfword at a time and never reads back. */
#define XTK_PEER_GROUP_COUNT 4
extern unsigned short x1_XTK_peerGroup[XTK_PEER_GROUP_COUNT];

#endif /* INCLUDE_MAIN_INIT_VM_H */
