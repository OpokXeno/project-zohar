#include "common.h"
#include "shared.h"
#include "jthread.h"
#include "main/game_loop_state.h"
#include "main/jni.h"
#include "main/jthread.h"
#include "main/init_vm.h"
#include "main/act_1.h"
#include "main/twsys_init.h"
#include "main/scene_1.h"
#include "zohar/zdbg_problems.h"

/*
 * The VM thread list node, `JThread` in include/main/jni.h. The functions
 * below read these members of it (its `previous` at +0x04 is not read here):
 *
 *   +0x08 next           walked from jthreadTop by JTHREAD_info, JTHREAD_get
 *                        and JTHREAD_cntl.
 *   +0x0c kind           JTHREAD_cntl runs a runnable node's reset hook only
 *                        when this is nonzero.
 *   +0x0d wait_kind      JTHREAD_waitFor switches on `wait_kind & 0xf`.
 *   +0x10 object         JTHREAD_get compares it with its own argument.
 *   +0x14 reset          the per-node hook JTHREAD_cntl calls with the node
 *                        itself.
 *   +0x24 flags          JTHREAD_cntl only considers nodes carrying bit
 *                        0x10; JTHREAD_waitFor updates it once a wait is
 *                        satisfied.
 *   +0x30 wait_target    what JTHREAD_waitFor's node waits on, per
 *                        wait_kind.
 *   +0x34 wait_parameter the wait's second operand: a frame count or a
 *                        motion number.
 */

/*
 * One entry of a thread's symbol chain: JTHREAD_getSymbol scans a flat
 * array of these, terminated by a zero `valid` word.
 */
typedef struct JThreadSymbol {
    int id;    /* +0x00 */
    int valid; /* +0x04, zero terminates the chain */
} JThreadSymbol;

const char x1_jthreadPeerName[] = "peer";

const char x1_jthreadDottedNameFormat[8] = "%s.%s";

void x1_JTHREAD_fault(JThread *thread, const char *format, ...) {
    char text[200];
    va_list arguments;

    va_start(arguments, format);
    vsnprintf(text, sizeof(text), format, arguments);
    va_end(arguments);
    x1_script_fault("script thread %p: %s", (void *)thread, text);
    zdbg_report_script_stopped("a script thread: %s", text);
    if (thread != 0) {
        thread->flags |= JTHREAD_FLAG_FAULTED | JTHREAD_FLAG_DONE | JTHREAD_FLAG_WAITING;
        thread->flags &=
            ~(JTHREAD_FLAG_WOKEN | JTHREAD_FLAG_CALL_RUNNING | JTHREAD_FLAG_RUNNABLE | JTHREAD_FLAG_FRAME_RETURNED);
    }
}

/*
 * The engine record behind the "peer" field of the script object that the thread belongs
 * to, as library_class declares the field. The field holds a reference: of a record in the
 * game's range or of a peer handle (x1_script_peer). Null after the thread was stopped,
 * when the object has no such field or no peer. The original followed both without a test.
 */
static void *threadPeer(JThread *thread, JavaClass *library_class) {
    JavaField *field = x1_lookupClassField(library_class, x1_loadConstString(x1_jthreadPeerName, -1), 0);
    void *peer;

    if (field == 0 || !x1_script_ptr_ok(thread->object, field->offset + 4)) {
        x1_JTHREAD_fault(thread, "its object has no peer field");
        return 0;
    }
    peer = x1_script_peer(JNI_FIELD_REF(thread->object, field->offset));
    if (peer == 0) {
        x1_JTHREAD_fault(thread, "its object has no peer");
    }
    return peer;
}

/* Runs the thread's method on the object with the object as the receiver. */
static void callThreadMethod(JThread *thread, SceneObject object, VMSlot *result) {
    VMSlot arguments[4];

    memset(arguments, 0, sizeof(arguments));
    x1_slotSetPtr(&arguments[0], object);
    x1_JNI_callMethod(thread, thread->method, arguments, result);
}

/*
 * The Java runtime installs this as the thread's `entry` hook for a
 * xeno.Unit instance. It runs the pending method unless the Unit's native
 * peer (peer->flags bit 0x2) or the thread itself (object == 0) says not
 * to.
 */
void x1_JTHREAD_defaultUnit(JThreadHandle *thread) {
    SceneObject object;
    JThreadUnitPeer *peer;
    unsigned int flags;
    unsigned int flags_after_call;

    /* The original read the peer before this test, through a null object. */
    object = thread->object;
    if (object == 0) {
        return;
    }
    peer = threadPeer(thread, x1_classJava_xeno_Unit);
    if (peer == 0) {
        return;
    }
    if (!(peer->flags & 0x2)) {
        flags = thread->flags;
        if (flags & JTHREAD_FLAG_RUNNABLE) {
            if (flags & JTHREAD_FLAG_WAITING) {
                thread->flags = (flags & ~JTHREAD_FLAG_WAITING) | JTHREAD_FLAG_WOKEN;
            }
            callThreadMethod(thread, object, 0);
            flags_after_call = thread->flags;
            if (flags_after_call & JTHREAD_FLAG_DONE) {
                thread->flags = flags_after_call & ~JTHREAD_FLAG_RUNNABLE;
            }
        }
    }
}

/*
 * The Java runtime installs this as the thread's `entry` hook for a
 * xeno.Chr instance; otherwise identical to JTHREAD_defaultUnit, reached
 * through xeno.Chr's own "peer" field instead.
 */
void x1_JTHREAD_defaultChr(JThreadHandle *thread) {
    SceneObject object;
    JThreadChrPeer *peer;
    unsigned int flags;
    unsigned int flags_after_call;

    object = thread->object;
    if (object == 0) {
        return;
    }
    peer = threadPeer(thread, x1_classJava_xeno_Chr);
    if (peer == 0) {
        return;
    }
    if (!(peer->flags & 0x2)) {
        flags = thread->flags;
        if (flags & JTHREAD_FLAG_RUNNABLE) {
            if (flags & JTHREAD_FLAG_WAITING) {
                thread->flags = (flags & ~JTHREAD_FLAG_WAITING) | JTHREAD_FLAG_WOKEN;
            }
            callThreadMethod(thread, object, 0);
            flags_after_call = thread->flags;
            if (flags_after_call & JTHREAD_FLAG_DONE) {
                thread->flags = flags_after_call & ~JTHREAD_FLAG_RUNNABLE;
            }
        }
    }
}

/*
 * The Java runtime installs this as the thread's `entry` hook for the
 * default script method: when the thread has both a live object and a
 * method to run, it invokes the method and, if the call left flag 0x8 set,
 * clears flag 0x10 the same way JTHREAD_defaultUnit/JTHREAD_defaultChr do.
 */
void x1_JTHREAD_default(JThreadHandle *thread) {
    SceneObject object;
    JavaMethod *method;
    unsigned int flags;
    VMSlot result;

    object = thread->object;
    if (object != 0) {
        method = thread->method;
        if (method != 0) {
            callThreadMethod(thread, object, &result);
            flags = thread->flags;
            if (flags & JTHREAD_FLAG_DONE) {
                thread->flags = flags & ~JTHREAD_FLAG_RUNNABLE;
            }
        }
    }
}

/*
 * Identical to JTHREAD_default; installed as the `entry` hook for a
 * xeno.Scene instance's default script method.
 */
void x1_JTHREAD_defaultScene(JThreadHandle *thread) {
    SceneObject object;
    JavaMethod *method;
    unsigned int flags;
    VMSlot result;

    object = thread->object;
    if (object != 0) {
        method = thread->method;
        if (method != 0) {
            callThreadMethod(thread, object, &result);
            flags = thread->flags;
            if (flags & JTHREAD_FLAG_DONE) {
                thread->flags = flags & ~JTHREAD_FLAG_RUNNABLE;
            }
        }
    }
}

/*
 * The Java runtime installs this as the thread's `entry` hook for a
 * xeno.Stage instance: when the "stage" reference at +0x2c of the thread's
 * object (the stage's peer record) and the thread's method are both live, it
 * prints "Class.method" through xglFontDebugPrintf, then forwards the stage
 * object to JNI_callMethod as the call's own object argument.
 */
void x1_JTHREAD_defaultStage(JThreadHandle *thread) {
    StagePeerRecord *peer;
    SceneObject stage_object;
    JavaClass *scene_class;
    JavaMethod *method;
    VMSlot result;

    /* The original read the record without this test. */
    peer = thread->object;
    if (peer == 0) {
        return;
    }
    if (peer->stage != 0) {
        stage_object = x1_JNI_objectFromRef(peer->stage, sizeof(ObjectHeader));
        scene_class = stage_object != 0 ? x1_JNI_getObjectClass(stage_object) : 0;
        if (scene_class == 0) {
            x1_JTHREAD_fault(thread, "the stage record refers to no stage object");
            return;
        }
        method = thread->method;
        if (method != 0) {
            x1_xglFontDebugPrintf(0, 8, x1_jthreadDottedNameFormat, scene_class->name->bytes, method->name->bytes);
            callThreadMethod(thread, stage_object, &result);
        }
    }
}

void x1_JTHREAD_init(void) {}

/*
 * Checks the wait that the thread's wait_kind names. Once the wait is
 * satisfied, it clears the call-running flag (0x4) or, for the actor and game
 * waits, the busy flags (0x5), and sets the woken flag (0x2). Unknown
 * wait_kind values do nothing.
 *
 * The targets are engine records and threads, kept as addresses by the native that started
 * the wait. A wait without a target stops the thread with a report: the original read
 * through the null address.
 */
void x1_JTHREAD_waitFor(JThread *thread) {
    int kind = thread->wait_kind & JTHREAD_WAIT_KIND_MASK;

    if (kind != JTHREAD_WAIT_FRAMES && kind != JTHREAD_WAIT_GAME && kind >= JTHREAD_WAIT_THREAD &&
        kind <= JTHREAD_WAIT_ACTOR_IDLE_2 && thread->wait_target.object == 0) {
        x1_JTHREAD_fault(thread, "wait of kind %d without a target", kind);
        return;
    }
    switch (kind) {
    case JTHREAD_WAIT_FRAMES:
        thread->wait_target.elapsed_frames = thread->wait_target.elapsed_frames + 1;
        if (thread->wait_target.elapsed_frames >= thread->wait_parameter) {
            thread->flags = (thread->flags & ~JTHREAD_FLAG_CALL_RUNNING) | JTHREAD_FLAG_WOKEN;
        }
        break;

    case JTHREAD_WAIT_COMPONENT:
        if (((TComponent *)thread->wait_target.object)->state == 2) {
            thread->flags = (thread->flags & ~JTHREAD_FLAG_CALL_RUNNING) | JTHREAD_FLAG_WOKEN;
        }
        break;

    case JTHREAD_WAIT_THREAD: {
        JThread *other = thread->wait_target.thread;
        if (other->flags & JTHREAD_FLAG_DONE) {
            other->flags &= ~JTHREAD_FLAG_DONE;
            thread->flags = (thread->flags & ~JTHREAD_FLAG_CALL_RUNNING) | JTHREAD_FLAG_WOKEN;
        }
        break;
    }

    case JTHREAD_WAIT_ACTOR_IDLE:
        if (!(((Actor *)thread->wait_target.object)->flags & 0x2)) {
            thread->flags = (thread->flags & ~JTHREAD_FLAGS_BUSY) | JTHREAD_FLAG_WOKEN;
        }
        break;

    case JTHREAD_WAIT_ACTOR_IDLE_2:
        if (!(((Actor *)thread->wait_target.object)->flags & 0x2)) {
            thread->flags = (thread->flags & ~JTHREAD_FLAGS_BUSY) | JTHREAD_FLAG_WOKEN;
        }
        break;

    case JTHREAD_WAIT_SIGNAL:
        if (((Actor *)thread->wait_target.object)->signal == thread->wait_parameter) {
            thread->flags = (thread->flags & ~JTHREAD_FLAG_CALL_RUNNING) | JTHREAD_FLAG_WOKEN;
        }
        break;

    case JTHREAD_WAIT_GAME:
        if (!(x1_GameLoopState.flags & 0x800)) {
            thread->flags = (thread->flags & ~JTHREAD_FLAGS_BUSY) | JTHREAD_FLAG_WOKEN;
        }
        break;
    }
}

/* Walks the thread list from jthreadTop without using the nodes. */
void x1_JTHREAD_info(void) {
    JThread *thread = x1_jthreadTop;

    if (thread != 0) {
        do {
            thread = thread->next;
        } while (thread != 0);
    }
}

/*
 * Searches the given symbol chain for an entry whose id matches, returning
 * that entry or 0 once the chain's terminating zero `valid` word is
 * reached.
 */
JThreadSymbol *x1_JTHREAD_getSymbol(JThreadSymbol *symbols, int id) {
    while (symbols->valid != 0) {
        if (id == symbols->id) {
            return symbols;
        }
        symbols++;
    }
    return 0;
}

/*
 * Runs the reset hook of each runnable node with a nonzero kind. When
 * jthreadResetFunc is set, the walk stops early, then that function is called
 * once and cleared.
 *
 * A hook does not reset the machine itself: a jump native only sets jthreadResetFunc, and the
 * function runs here after the walk, when no script call is on the C stack. A thread that a
 * guard stopped has lost its runnable flag and is passed over, so the other threads go on.
 */
void x1_JTHREAD_cntl(void) {
    JThread *node = x1_jthreadTop;

    while (node != 0) {
        if ((node->flags & JTHREAD_FLAG_RUNNABLE) != 0 && node->kind != 0) {
            if (node->reset != 0) {
                node->reset(node);
            }
            if (x1_jthreadResetFunc != 0) {
                break;
            }
        }
        node = node->next;
    }
    if (x1_jthreadResetFunc != 0) {
        /* Taken out first: the function resets the machine and may set a new one. */
        void (*reset)(void) = x1_jthreadResetFunc;

        x1_jthreadResetFunc = 0;
        reset();
    }
}

/*
 * Searches the active thread list from jthreadTop for the node whose
 * object matches, returning it or 0 when none does.
 */
JThread *x1_JTHREAD_get(SceneObject object) {
    JThread *node = x1_jthreadTop;

    if (node != 0) {
        do {
            if (node->object == object) {
                return node;
            }
            node = node->next;
        } while (node != 0);
    }
    return 0;
}

int x1_JTHREAD_count(int *faulted) {
    JThread *node;
    int count = 0;
    int stopped = 0;

    for (node = x1_jthreadTop; node != 0; node = node->next) {
        count++;
        if (node->flags & JTHREAD_FLAG_FAULTED) {
            stopped++;
        }
    }
    if (faulted != 0) {
        *faulted = stopped;
    }
    return count;
}

/* Defined here, not with the data above: in the original object it follows data that the functions above emit into the
 * same section. */
const char x1_JTHREADAlgUnitName[24] = "JTHREAD_ALG_UNIT";

const char x1_JTHREADAlgDefaultName[24] = "JTHREAD_ALG_DEFAULT";

const char x1_JTHREADAlgSceneName[24] = "JTHREAD_ALG_SCENE";

const char x1_JTHREADAlgStageName[24] = "JTHREAD_ALG_STAGE";

const char x1_JTHREADAlgChrName[16] = "JTHREAD_ALG_CHR";

const char x1_JTHREADAlgSystemName[24] = "JTHREAD_ALG_SYSTEM";
