#ifndef INCLUDE_MAIN_INIT_CLASS_DB_H
#define INCLUDE_MAIN_INIT_CLASS_DB_H

#include "shared.h"

/* Functions and data used by other translation units. */
/*
 * classDB (size 0x20 in the original) is the class loader's table of the script volumes that
 * classes are searched in, slot 0 first. A slot holds 0 or the volume's header: its address
 * in the original, and in the port the 32-bit reference (zref) of the volume's image in the
 * game's memory range, carried as int. initClassDB clears every slot at JNI_initSystem
 * startup, JNI_loadClassDB (src/main/jni.c) fills a slot.
 */
#define VM_CLASS_DB_SLOTS 8
extern int x1_classDB[VM_CLASS_DB_SLOTS];

/* JNI_loadClassDB: ids at or above this read slot (id & VM_CLASS_DB_SLOT_MASK), ids below it store, negative ids
 * pick a free slot. */
#define VM_CLASS_DB_READ 0x100
#define VM_CLASS_DB_SLOT_MASK 0xFF
void x1_initClassDB(void);

#endif /* INCLUDE_MAIN_INIT_CLASS_DB_H */
