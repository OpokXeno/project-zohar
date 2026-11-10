/*
 * TU-local declarations of ov01/tu007 (src/ov01/entry_first_init.c).
 */

#ifndef SRC_OV01_ENTRY_FIRST_INIT_H
#define SRC_OV01_ENTRY_FIRST_INIT_H

#include "shared.h"

#include "obj.h"
#include "ov01/gr_gp_init.h"

int x1_fadeEndChk(void);

/* The battle entry sequencer's current phase, one of the entryPhaseNN
   functions of this TU, all shaped int (void). */
typedef int (*EntryPhaseFunc)(void);

/*
 * vramCopyObj's task: the object task node of the battle's object system (obj.h), then the
 * source and destination buffer indices (gr_gp_init.h) it hands to grVramCopyFBtoFB before
 * releasing the one-shot task.
 */
typedef struct VramCopyObjTask {
    ObjectTaskNode node;
    int srcAddr;
    int dstAddr;
} VramCopyObjTask;

/*
 * The fade tasks and the encounter effect task: a countdown (`life`) that fadeOutObj
 * decrements by `speed` each tick (fadeInObj raises it), and a `delay` tick count counted
 * down to zero first, before `life` is touched at all. When a fade ends, fadeEndChk reports
 * it and the task is released. The encounter effect task keeps its life at full and uses
 * speed as the size of the window of the battle picture copied into the grid's picture.
 */
typedef struct FadeObjTask {
    ObjectTaskNode node;
    int life;
    int speed;
    int delay;
} FadeObjTask;

_Static_assert(sizeof(VramCopyObjTask) <= OBJ_TASK_SLOT_SIZE && sizeof(FadeObjTask) <= OBJ_TASK_SLOT_SIZE,
               "the entry tasks fit an object task slot");

/*
 * entryPhase35's view of the think-script spawn table thinkMonsTblGet
 * returns: 8-byte entries, a charaId halfword (the end-of-table sentinel: 0 stops spawning)
 * and the per-entry pointer entryPhase35 hands to unitEnCreate as its
 * s16 *pl argument. The remaining 6 bytes are unitEnCreate's own, not read
 * here.
 */
typedef struct ThinkMonsEntry {
    short charaId;
    unsigned char unmodeled_02[6];
} ThinkMonsEntry;

#endif /* SRC_OV01_ENTRY_FIRST_INIT_H */
