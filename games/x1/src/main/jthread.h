/*
 * TU-local declarations of main/tu253 (src/main/jthread.c).
 */

#ifndef SRC_MAIN_JTHREAD_H
#define SRC_MAIN_JTHREAD_H

#include "shared.h"
#include "main/jni.h"
#include "main/jthread.h"
#include "main/string_utf_get_hash.h"
#include "main/xgl_font.h"

/*
 * The Unit class's native peer, reached through its "peer" Java field
 * (lookupClassField(classJava_xeno_Unit, "peer", 0), the jthreadPeerName string
 * below). src/main/unit.h recovers the whole record as `UnitPeer` for
 * main/tu249; a TU-local header cannot be included from another TU, so
 * only the one word this TU reads is modelled here, under its own tag:
 * bit 1 (0x2) of the flags word at +0x00 gates the call below (andi 0x2 at
 * 0x00305490).
 */
typedef struct JThreadUnitPeer {
    unsigned int flags; /* +0x00 */
} JThreadUnitPeer;

/*
 * The Chr class's native peer, reached the same way through its own "peer"
 * Java field. src/main/chr.h recovers the whole record as `Actor` for
 * main/tu248 with the same flags word at +0x00; only that one word is read
 * here (andi 0x2 at 0x00305558), under its own tag for the same reason.
 */
typedef struct JThreadChrPeer {
    unsigned int flags; /* +0x00 */
} JThreadChrPeer;

/*
 * The thread of a stage belongs to the stage's peer record (STAGE_create), not to the
 * script object: the record's word at +0x2c refers to the "stage" script object that
 * JTHREAD_defaultStage debug-prints and passes to JNI_callMethod as the receiver (lw at
 * 0x003056b4, sw at 0x00305708). The record is declared in main/stage_1.h.
 */

/*
 * JTHREAD_waitFor tests bit 0x800 of the game loop's flags (the word at +0x10 of
 * GameLoopState in the original). The record is declared in script.h.
 */
#include "script.h"

/* The "peer" field-name string both functions below look up, byte-identical
   in the original binary. */
extern const char x1_jthreadPeerName[]; /* "peer" */

/* The "Class.method" debug format JTHREAD_defaultStage prints, byte-identical
   in the original binary. */
extern const char x1_jthreadDottedNameFormat[]; /* "%s.%s" */

extern ScriptGameLoopState x1_GameLoopState;

#include "jni.h"
#include "main/stage_1.h"

#endif /* SRC_MAIN_JTHREAD_H */
