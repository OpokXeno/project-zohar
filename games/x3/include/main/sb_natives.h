/* header_harvest: hand-maintained (the argument API of the script natives, written by hand). */
#ifndef INCLUDE_MAIN_SB_NATIVES_H
#define INCLUDE_MAIN_SB_NATIVES_H

/*
 * How a native reads the arguments of its call (main/sb_natives.c). When a native runs, the stack of the thread holds
 * the arguments, one word each, under the argument count, which is the top word. Arguments count from 1: argument 1
 * is the first one the script wrote, and an argument past the count is a fatal error of the machine. Each word has a
 * tag byte: 0 null, 1 number, 2 string index, 3 plain operand, 4 entry pc, 5 message.
 */

#include "main/sb_vm.h"

/* The argument count of the call. */
int x3_VM_PLUGIN_CNT_GET(SbThread *thread);
/* Argument index (from 1) as a word. */
int x3_vmArgGet(SbThread *thread, int index);
/* Argument index as a number with two decimals: the word times 0.01. */
float x3_vmArgFloatGet(SbThread *thread, int index);
/* The tag byte of argument index. */
int x3_vmArgTagGet(SbThread *thread, int index);
/* 1 when argument index has tag 0 (a null word). */
int x3_vmArgTagIsZero(SbThread *thread, int index);
/* Argument index, or fallback when the call has no such argument or its tag is 0. */
int x3_vmArgGetOrDefault(SbThread *thread, int index, int fallback);
float x3_vmArgFloatGetOrDefault(SbThread *thread, int index, float fallback);
/* The text of the string argument index (a string index of the thread's image). */
char *x3_vmStringGet(SbThread *thread, int index);

/* Requests a jump to a slot of the thread (sb_vm.c): key 2 for a call with too few or too many arguments. */
void x3_sbSlotJumpRequest(SbThread *thread, int key);

/* The message records of the image's global section (sbOpSend and sbOpReceive copy them whole). */
SbMessage *x3_sbGlobalEntryGet(SbThread *thread, int globalWordNumber);

void x3_sbNativeOwnersRegister(void);

#endif /* INCLUDE_MAIN_SB_NATIVES_H */
