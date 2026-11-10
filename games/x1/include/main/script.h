#ifndef INCLUDE_MAIN_SCRIPT_H
#define INCLUDE_MAIN_SCRIPT_H

#include "main/jni.h"

/*
 * Queue a funcObserver task that invokes the no-argument script method
 * `method_name` ("()V") on the current Stage object, then run it once.
 * Every caller ignores $v0, so the entry point returns nothing.
 */
extern void x1_CallMethod(const char *method_name);

/*
 * Queue a funcObserver task that invokes the one-int-argument script method
 * `method_name` ("(I)V") on the current Stage object, then run it once.
 * Every caller ignores $v0, so the entry point returns nothing.
 */
extern void x1_CallMethod_I(const char *method_name, int arg1);

int x1_SCRIPT_getCfTime(void);
void x1_SCRIPT_execTalkto(void *x1_actor);
int x1_SCRIPT_load2(const char *path);

/* One of the two script databases: the files of a script and its main thread. */
typedef struct ScriptDbEntry ScriptDbEntry;

/* Functions and data used by other translation units. */
ScriptDbEntry *x1_SCRIPT_exec(void);
ScriptDbEntry *x1_SCRIPT_exec2(void);
/* The data and the length of a file of the current script's event data, or 0. */
void *x1_XTK_findFileData(const char *path, int *length);

/*
 * The host side of the machine, for the game loop, tools and tests.
 */
/* The machine's part of a frame: the hooks of the runnable script threads. */
void x1_SCRIPT_update(void);
/* Turns the trace of native calls on or off (x1_script_mem.h reads it). */
void x1_SCRIPT_traceNatives(int enabled);

typedef struct X1ScriptSlotInfo {
    void *class_image;  /* the script volume, 0 while the slot is empty */
    void *motion_data;
    void *pdb;
    const char *active; /* the name of the script's main class, 0 for none */
    JThread *thread;    /* the thread of the script's main object */
    int class_slot;     /* the slot of the class database that the volume is registered in */
    int skip_count;     /* 0: an event scene, 1: a map */
    int registered;     /* what the class database holds in that slot: a reference or 0 */
} X1ScriptSlotInfo;
/* index 0 is the current slot, 1 the other one. */
void x1_SCRIPT_getSlot(int index, X1ScriptSlotInfo *info);
void x1_XTK_setWindowOwner(void *owner);
void *x1_XTK_getWindowOwner(void);
void x1_SCRIPT_fade(int time);
void x1_SCRIPT_load_DBG(const char *path);

#endif /* INCLUDE_MAIN_SCRIPT_H */
