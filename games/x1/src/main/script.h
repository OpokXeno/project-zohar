/*
 * TU-local declarations of main/tu148 (src/main/script.c).
 */

#ifndef SRC_MAIN_SCRIPT_H
#define SRC_MAIN_SCRIPT_H

#include "shared.h"
#include "main/act_1.h"
#include "main/jni.h"
#include "main/twsys_init.h"

#define SCENE_THREAD_CALL_PENDING 0x8u
#define OBSERVER_TASK_VM_CLAIMED 1u

/*
 * MINIMAL PARTIAL VIEW (explicit limitation, per review 16064):
 * GameModeCfEvent reads only three evidenced offsets, so only those are
 * modeled. The remainder of both objects is unmodeled in this TU; no
 * complete-sized struct is claimed and no reserved/padding spans are
 * invented. Offsets proven by the pinned original bytes (0x00245af8):
 *  - GameLoopState+0x10 : 32-bit flags (lw/sw, cleared with & -2,
 *    event-taken path sets bit31 with | 0x80000000).
 *  - GameLoopState+0x29F40 : event byte (lbu via lui 0x3 + addu + -24768;
 *    base 0x338680 + 0x29F40 = 0x3625C0). Accessed here by explicit
 *    offset so no full 0x2A030 layout is invented.
 *  - PadData+0x28 : 16-bit halfword, masked with 0x10C, compared to 268.
 *  - PadData+0x2A : 16-bit halfword, masked with 0x800.
 * Neutral half_28/half_2a names: the 0x10C-vs-0x800 caller roles are not
 * proven, so no functional pad_input_* labels are claimed.
 */
/* Game-loop members used by the script files: the controlled actor at +4, the
 * task scheduler at +8, mode at +c, and flags at +10 in the original. Remaining
 * storage belongs to the game-loop owner. The record is not visible to scripts,
 * so its addresses are real pointers and the members behind them move. jthread.c
 * and call_java_method.c read the record through this view too. */
typedef struct ScriptGameLoopState {
    unsigned char unmodeled_00[4];
    Actor *main_actor;
    XglTaskScheduler *task_scheduler;
    unsigned short kind;
    unsigned short kindDetail;
    unsigned int flags;
    unsigned char unmodeled_14[0x54 - 0x14];
    /* +0x54: cleared when a scene change starts. The word is the address of the map display
     * record that the Stage and Toolkit natives follow (main/stage_2.h), so it has the size
     * of a pointer. */
    void *scene_reset_counter;
    unsigned char unmodeled_58[0x90 - 0x58];
    float fade_out_red; /* +0x90: fade-out colour, 0.0 to 1.0 per channel */
    float fade_out_green;
    float fade_out_blue;
    float fade_out_frames; /* +0x9c: fade-out length in frames */
    float fade_red;        /* +0xa0: fade-in colour */
    float fade_green;
    float fade_blue;
    float fade_frames; /* +0xac: fade-in length in frames */
    unsigned char unmodeled_b0[8];
    int frame_lock_wait; /* +0xb8: frame-lock scenes store the scene fade time plus 4 here */
    unsigned char unmodeled_bc[0x29f40 - 0xbc];
    unsigned char input_delay; /* +0x29f40: frames before the pause button is read again */
    unsigned char unmodeled_29f41[0x29f50 - 0x29f41];
    Quadword debug_menu_storage; /* +0x29f50: 16-byte debug menu state, cleared as one quadword */
    unsigned short saved_kind;   /* +0x29f60: mode restored when a debug task returns to the menu */
} ScriptGameLoopState;

/* Render state prefix: +0x58 is the flag PauseSkipCheck raises while the
 * pause screen copies the frame. */
typedef struct ScriptRenderState {
    unsigned char unmodeled_00[0x22];
    unsigned short owner_index; /* +0x22: passed to nmlModelSetBackBufferToBattle */
    unsigned char unmodeled_24[0x58 - 0x24];
    unsigned char scene_disabled;
} ScriptRenderState;

typedef struct ScriptObserverTask ScriptObserverTask;

/*
 * The VM thread, completed from the two evidenced words this unit reads.
 *
 * A SceneVm handle and a SceneThread are the same object: JTHREAD_defaultScene
 * (0x00305638) is handed a thread and passes it unchanged as JNI_callMethod's
 * first argument, which is the SceneVm parameter every other caller here fills
 * with stageVM or evtVM.  src/main/scene_1.h carries the same declaration for
 * the same reason.
 *
 *   +0x10 object  the instance the thread belongs to.  JTHREAD_get
 *                 (0x00305958) walks the jthreadTop list comparing this word
 *                 with its argument, so it is the search key; CallMethod reads
 *                 the Stage object of the current script through it (lw 0x10
 *                 at 0x00261b9c, and the same load in CallMethod_I,
 *                 CallMethod_II and createTalkTask at 0x00261690); and
 *                 DB_evtMonitor follows its class chain to print the thread as
 *                 "class.method" (0x002641dc..0x0026421c).
 *   +0x14 reset   the hook JTHREAD_cntl calls once per visit with the thread
 *                 as its only argument (lw 0x14/jalr at
 *                 0x00305910..0x00305920); SCENE_start installs
 *                 JTHREAD_defaultScene here.
 *   +0x18 method  the method `reset` runs: JTHREAD_defaultScene loads it,
 *                 returns when it is null and otherwise calls it on `object`
 *                 (lw 0x18 at 0x00305654).
 *   +0x24 flags   bit 3 is the pending-call bit this unit tests after
 *                 JNI_callMethod (talktoObserver 0x00261998, funcObserver
 *                 0x00261f28): JTHREAD_defaultScene keeps the thread runnable
 *                 while it is set (andi 8 at 0x0030567c) and JTHREAD_waitFor
 *                 clears it in the thread it wakes (0x003057c0).  Bit 4, which
 *                 src/main/scene_1.c sets, is "there is a method to run".
 *
 * JThread (include/main/jni.h) is the record; this unit uses it directly.
 */

/*
 * The observer task of the script system, behind the scheduler's 0x80-byte
 * pool node.
 *
 * The first 16 bytes are the XglTaskPrefix xglTaskEntryNext maintains
 * (src/main/xgl_task.c); everything after them belongs to the entry point that
 * allocated the node.  Four entry points of this unit fill one in and they
 * agree on every member below: createTalkTask (0x00261620) for talktoObserver,
 * and CallMethod (0x00261b58), CallMethod_I (0x00261c28) and CallMethod_II
 * (0x00261d08) for funcObserver.  attrObserver, sceneObserver and
 * sceneObserver2, still assembler in this TU, read the same offsets.
 *
 *   +0x10 state_flags     bit 0 is the "a VM slot has been claimed" latch:
 *                         every entry point clears the word (sw $0,0x10 at
 *                         0x002616f4, 0x00261774, 0x00261bec, 0x00261cc8,
 *                         0x00261da8), funcObserver tests it before it calls
 *                         getEmptyVM, and getEmptyVM sets it when it takes a
 *                         slot.
 *   +0x14 object          the object the task works on.  CallMethod and its
 *                         two siblings store the Stage object they resolved
 *                         (sw 0x14 at 0x00261bf8) and funcObserver re-reads it
 *                         to notice the Stage changed; createTalkTask stores
 *                         its own first argument, the actor whose talk command
 *                         is running (sw $21,0x14 at 0x002617d8), which is
 *                         what talkCancel hands to actTalkAfter (lw 0x14 at
 *                         0x002619fc).
 *   +0x18 receiver        the method receiver talktoObserver calls on:
 *                         createTalkTask stores the current script's own Stage
 *                         object here (sw $30,0x14... 0x18 at 0x002617c4).
 *   +0x1c owner           &GameLoopState, stored by every entry point (sw 0x1c
 *                         at 0x002616f8, 0x00261778, 0x00261be8, 0x00261cc4,
 *                         0x00261da4) and read by both task bodies for its
 *                         flags word.
 *   +0x20 argument1       the second element of the JNI argument array:
 *                         CallMethod_I and CallMethod_II write their int
 *                         argument here (sw 0x20 at 0x00261cd8, 0x00261dbc).
 *   +0x24 argument2       the third element.  CallMethod_II writes its second
 *                         int argument (sw 0x24 at 0x00261dc0); createTalkTask
 *                         writes 0 for the no-argument talk signature
 *                         (0x00261704) and the window it built for the other
 *                         one (sw $16,0x24 at 0x002617c0), which talkCancel
 *                         reads back to close and dispose it (lw 0x24 at
 *                         0x00261a00).
 *   +0x30 method_name     the JNI method name bytes (sw 0x30 at 0x002617cc,
 *                         0x00261bfc, 0x00261cdc, 0x00261dc4).
 *   +0x34 method_signature
 *                         the JNI signature bytes (sw 0x34 at 0x0026170c,
 *                         0x0026178c, 0x00261c00, 0x00261ce0, 0x00261dc8).
 *   +0x38 vm_slot         the event-VM index getEmptyVM claimed, -1 when none;
 *                         attrObserver reads it as a signed byte (lb s1,56(s2)
 *                         at 0x002622a0).
 *   +0x3c method          the method the body resolved, 0 until findMethod
 *                         found it (sw 0x3c at 0x002617d0).
 *
 * The record is not complete.  The eight bytes at +0x28 and the two at +0x3a
 * are touched by nothing in any of the six images and stay byte ranges, and
 * the node runs to 0x80 bytes.
 */
struct ScriptObserverTask {
    XglTaskPrefix task; /* +0x00 */
    u32 state_flags;    /* +0x10 */
    void *object;       /* +0x14: Stage or native actor by callback */

    SceneObject receiver;              /* +0x18 */
    struct ScriptGameLoopState *owner; /* +0x1c */
    int argument1;                     /* +0x20 */
    /* +0x24: an int for CallMethod_II, or the talk window of createTalkTask. The original
       kept the window's address in the same word. */
    int argument2;
    struct TComponent *window;
    u8 unmodeled_28[8];                /* +0x28 */
    const char *method_name;           /* +0x30 */
    const char *method_signature;      /* +0x34 */
    signed char vm_slot;               /* +0x38 */
    u8 invocation_state;               /* +0x39: cleared before the initial call */
    u8 unmodeled_3a[2];                /* +0x3a */
    JavaMethod *method;                /* +0x3c */
    /* The count of machine resets when the task was made, see SCRIPT_OBSERVER_STALE. */
    unsigned int generation;
};

_Static_assert(sizeof(struct ScriptObserverTask) <= 0x80, "an observer has to fit a task slot");

/* Task node of sceneObserver and sceneObserver2, which wait for a script
 * thread to finish and then fade the scene out and back in. */
typedef struct ScriptSceneTask {
    XglTaskPrefix task; /* +0x00 */
    u32 state_flags;    /* +0x10: bit 0 set once the task has initialised itself */
    JThread *thread;    /* +0x14: the JNI-created thread being watched */
    unsigned char unmodeled_18[4];
    struct ScriptGameLoopState *owner; /* +0x1c */
    int fade_started;                  /* +0x20: set once the fade-out has begun */
    int elapsed_frames;                /* +0x24: frames since the fade-out began */
    unsigned int generation;           /* the count of machine resets when the task was made */
} ScriptSceneTask;

_Static_assert(sizeof(ScriptSceneTask) <= 0x80, "an observer has to fit a task slot");

/* The file browser state xglCdFileSelect drives; 0x268 bytes in its owner
 * (src/main/set_path.c). */
typedef struct ScriptFileSelect {
    unsigned char unmodeled_00[0xc];
    int selection;     /* +0xc: cleared when the browser opens */
    char directory[1]; /* +0x10 */
    unsigned char unmodeled_11[0x11c - 0x11];
    char file_path[1]; /* +0x11c */
    unsigned char unmodeled_11d[0x268 - 0x11d];
} ScriptFileSelect;

/* Task node of the debug menu tasks (SCRIPT_debugMenu and the DB_ tasks). */
typedef struct ScriptMenuTask {
    XglTaskPrefix task; /* +0x00 */
    u32 state_flags;    /* +0x10: bit 0 set once the task has set itself up */
    void *window;       /* +0x14: the menu, the slider or the file browser of the task */
    unsigned char unmodeled_18[4];
    struct ScriptGameLoopState *owner; /* +0x1c */
    int phase;                         /* +0x20 */
    int map_no;                        /* +0x24 */
    int loaded_map;                    /* +0x28 */
} ScriptMenuTask;

/* Wind debug parameter block, shared with the engine's wind module; only its
 * address is taken in this unit. */

/*
 * The entry points of src/main/script.c that the game loop and the jump natives call. Files
 * that are not ported yet declare some of them with types of their own, so the declarations
 * live here and not in include/main/script.h.
 */
extern JThread *x1_defaultVM;
extern JThread *x1_stageVM;
extern JThread *x1_evtVM[2];
extern int x1_UseVMFlag;

/* Starts the machine. The memory argument of the original is not used and comes back as it is. */
void *x1_SCRIPT_init(void *heap_base);
/* Empties the machine's heap and builds its fixed threads and library classes again. */
void x1_SCRIPT_reset(void);
int x1_SCRIPT_load(const char *path);
void x1_SCRIPT_eventFinish(void);
void x1_SCRIPT_execEntered(int attribute);
void x1_SCRIPT_execTouchto(void *x1_actor);
void x1_CallMethod_II(const char *method_name, int argument1, int argument2);

#endif /* SRC_MAIN_SCRIPT_H */
