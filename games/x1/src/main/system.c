#include "common.h"
#include "shared.h"
#include "system.h"

/*
 * The natives of xeno/vm/System. Every native receives the calling script thread, the
 * argument slots and the result slot (include/main/jni.h). These are static methods, so
 * the parameters start at arguments[0].
 */

#define SYSTEM_MARK_SUSPENDED(thread, flagsValue)                                                                      \
    do {                                                                                                               \
        (thread)->flags = (flagsValue);                                                                                \
    } while (0)

#define SYSTEM_COMMIT_WAIT_STATE(thread, targetValue, kind, frameValue, flagsValue)                                    \
    do {                                                                                                               \
        (thread)->wait_target.object = (targetValue);                                                                  \
        (thread)->wait_kind = (kind);                                                                                  \
        (thread)->resume_frames = (frameValue);                                                                        \
        SYSTEM_MARK_SUSPENDED(thread, flagsValue);                                                                     \
    } while (0)

/* Size of the buffer that println copies a marker's text into. */
#define SYSTEM_MARKER_SIZE 512

static void System_waitFor(JThread *vmThread, SceneObject wait_target, int wait_kind, int wait_parameter);

const char x1_systemFloatFormat[6] = "%8.2f";

static char tmpString[SYSTEM_MARKER_SIZE];

/*
 * System.arraycopy(Object source, int sourceIndex, Object destination, int destinationIndex,
 * int count): copies count elements with memcpy. The element width comes from the innermost
 * element class of the destination, and is 4 bytes for elements that are references.
 *
 * The original copied without a test. Here both spans have to lie in live memory of the
 * game's range: a copy that does not is reported and left out.
 */
void x1_Java_xeno_vm_System_arraycopy__Ljava_lang_Object_ILjava_lang_Object_II(JThread *thread, VMSlot *arguments,
                                                                               VMSlot *result) {
    VMArrayHeader *source = x1_JNI_objectFromRef(x1_slotRef(&arguments[0]), sizeof(VMArrayHeader));
    int source_index = arguments[1].i;
    VMArrayHeader *destination = x1_JNI_objectFromRef(x1_slotRef(&arguments[2]), sizeof(VMArrayHeader));
    int destination_index = arguments[3].i;
    unsigned int count = (unsigned int)arguments[4].i;
    JavaClass *element_class;
    unsigned int element_width;
    unsigned int byte_count;
    unsigned char *source_bytes;
    unsigned char *destination_bytes;

    if (source == 0 || destination == 0) {
        return;
    }
    element_class = x1_JNI_getObjectClass(destination);
    while (element_class != 0 && element_class->name->bytes[0] == '[') {
        element_class = element_class->elementClass;
    }
    if (element_class == 0) {
        return;
    }

    element_width = sizeof(int);
    if (element_class->flags & VM_CLASS_FLAG_PRIMITIVE) {
        element_width = element_class->elementSize;
    }
    byte_count = count * element_width;
    if (byte_count == 0) {
        return;
    }
    source_bytes = x1_script_ref(source->data + (zref)(source_index * (int)element_width), byte_count);
    destination_bytes =
        x1_script_ref(destination->data + (zref)(destination_index * (int)element_width), byte_count);
    if (source_bytes == 0 || destination_bytes == 0) {
        return;
    }
    memcpy(destination_bytes, source_bytes, byte_count);
}

/*
 * System.sleep(int): starts a wait of `frames` frames (negative counts become
 * 0) on the calling thread. Nothing happens while a call is already running on
 * the thread.
 */
void x1_Java_xeno_vm_System_sleep__I(JThread *thread, VMSlot *arguments, VMSlot *result) {
    int frames;

    if ((thread->flags & JTHREAD_FLAG_CALL_RUNNING) == 0) {
        u16 suspendedFrame;

        thread->wait_kind = JTHREAD_WAIT_FRAMES;
        suspendedFrame = thread->frame_depth;

        thread->flags |= JTHREAD_FLAG_CALL_RUNNING;
        thread->resume_frames = suspendedFrame;
        thread->wait_target.elapsed_frames = 0;
        frames = arguments[0].i;
        if (frames < 0) {
            frames = 0;
        }
        thread->wait_parameter = frames;
    }
}

/*
 * Returns the first occurrence of `character` in the first `length` bytes of
 * `start`, or 0 when there is none. A NUL byte ends the search.
 */
static const char *getStrIndex(const char *x1_start, int length, int character) {
    int index = 0;

    if (length > 0) {
        const char *current;
        int value;
        int more;

        do {
            current = &x1_start[index];
            more = ++index < length;
            value = *current;
            if (value == character || value == '\0') {
                break;
            }
        } while (more);
        if (value == character) {
            return current;
        }
    }
    return 0;
}

/*
 * System.println(String): walks the string's /[...] markers. Each marker's text is copied
 * into a temporary buffer and, for #n markers, register n is formatted as a float.
 * The formatted text is not emitted, so the native shows nothing.
 *
 * Three things differ from the original, none of them visible. The original searched for
 * the closing bracket up to two bytes past the end of the text and copied a marker of any
 * length into the buffer: both are bounded here. And a slash that no bracket follows made
 * the original search from the same place again without end: here it ends the walk.
 */
void x1_Java_xeno_vm_System_println__Ljava_lang_String_(JThread *thread, VMSlot *arguments, VMSlot *result) {
    int remaining;
    const char *text = x1_JNI_getStringBytes(x1_slotRef(&arguments[0]), &remaining);
    const char *end;
    int openingBracket = '[';

    if (text == 0) {
        return;
    }
    end = text + remaining;

    for (;;) {
        const char *slash;
        const char *substitution;
        const char *closing;
        int segmentLength;

        slash = getStrIndex(text, remaining, '/');
        if (slash == 0) {
            return;
        }
        substitution = slash + 2;
        if (substitution > end || slash[1] != openingBracket) {
            return;
        }
        segmentLength = slash - text;
        remaining -= segmentLength;
        closing = getStrIndex(substitution, remaining - 2, ']');
        text = closing;
        if (closing == 0) {
            return;
        }
        segmentLength = closing - slash - 2;
        if (segmentLength > SYSTEM_MARKER_SIZE - 1) {
            segmentLength = SYSTEM_MARKER_SIZE - 1;
        }
        memcpy(tmpString, substitution, segmentLength);
        tmpString[segmentLength] = 0;
        /* A $ marker is skipped. A # marker formats a register value first. */
        if (tmpString[0] == '#') {
            int registerIndex = x1_PARSE_int(tmpString + 1, segmentLength - 1, 10);
            unsigned int registerBits = x1_JNI_getRegister(registerIndex);
            float registerValue;
            char formattedValue[64];

            __builtin_memcpy(&registerValue, &registerBits, sizeof(registerValue));
            snprintf(formattedValue, sizeof(formattedValue), x1_systemFloatFormat, (double)registerValue);
        }
        ++text;
        remaining = end - text;
        if (text < end) {
            continue;
        }
        return;
    }
}

/*
 * Suspends the calling thread on `wait_target`. Menu and Window targets wait
 * on the component state: the target is the component's record itself. For Chr
 * and Stage targets, wait_kind 0 waits for the target's thread to finish, and
 * JTHREAD_WAIT_SIGNAL waits for a signal.
 */
static void System_waitFor(JThread *vmThread, SceneObject wait_target, int wait_kind, int wait_parameter) {
    JThread *thread = vmThread;
    JavaClass *waitClass;
    struct JThread *targetThread;

    if (x1_JNI_isInstanceOf(wait_target, x1_classJava_xeno_Chr) == 1) {
        waitClass = x1_classJava_xeno_Chr;
    } else if (x1_JNI_isInstanceOf(wait_target, x1_classJava_xeno_Stage) == 1) {
        waitClass = x1_classJava_xeno_Stage;
    } else if (x1_JNI_isInstanceOf(wait_target, x1_classJava_xeno_util_Menu) == 1) {
        int suspendedKind = JTHREAD_WAIT_COMPONENT;
        unsigned int suspendedFlags = thread->flags | JTHREAD_FLAG_CALL_RUNNING;
        unsigned short resumeFrames = thread->frame_depth;
        SYSTEM_COMMIT_WAIT_STATE(thread, wait_target, suspendedKind, resumeFrames, suspendedFlags);
        return;
    } else if (x1_JNI_isInstanceOf(wait_target, x1_classJava_xeno_util_Window) == 1) {
        int suspendedKind = JTHREAD_WAIT_COMPONENT;
        unsigned int suspendedFlags = thread->flags | JTHREAD_FLAG_CALL_RUNNING;
        unsigned short resumeFrames = thread->frame_depth;
        SYSTEM_COMMIT_WAIT_STATE(thread, wait_target, suspendedKind, resumeFrames, suspendedFlags);
        return;
    } else {
        waitClass = 0;
    }

    if (waitClass != 0) {
        targetThread = x1_JTHREAD_get(wait_target);
        /* The original went on with a null thread when the object had none, and the wait
         * then read the thread's flags at address 0x24. Here the call does not suspend. */
        if (targetThread == 0) {
            x1_script_fault("System.waitFor: the object has no script thread");
            return;
        }

        switch (wait_kind) {
        case 0: {
            unsigned int suspendedFlags;
            unsigned short resumeFrames;
            if (targetThread == thread) {
                break;
            }
            suspendedFlags = thread->flags | JTHREAD_FLAG_CALL_RUNNING;
            resumeFrames = thread->frame_depth;
            thread->wait_target.thread = targetThread;
            thread->wait_kind = JTHREAD_WAIT_THREAD;
            thread->resume_frames = resumeFrames;
            SYSTEM_MARK_SUSPENDED(thread, suspendedFlags);
            break;
        }
        case JTHREAD_WAIT_SIGNAL: {
            unsigned int suspendedFlags = thread->flags | JTHREAD_FLAG_CALL_RUNNING;
            thread->wait_parameter = wait_parameter;
            thread->wait_kind = wait_kind;
            thread->resume_frames = thread->frame_depth;
            SYSTEM_MARK_SUSPENDED(thread, suspendedFlags);
            thread->wait_target.thread = targetThread;
            break;
        }
        }
    }
}

/* System.waitFor(Object). A null object and a reference that names no object do nothing:
 * the original read the class word of a null object. */
void x1_Java_xeno_vm_System_waitFor__Ljava_lang_Object_(JThread *thread, VMSlot *arguments, VMSlot *result) {
    SceneObject object = x1_JNI_objectFromRef(x1_slotRef(&arguments[0]), sizeof(ObjectHeader));

    if (object == 0) {
        return;
    }
    System_waitFor(thread, object, 0, 0);
}

void x1_Java_xeno_vm_System_methodSignal__I(JThread *thread, VMSlot *arguments, VMSlot *result) {
    if (arguments[0].i != 0) {
        x1_SCRIPT_methodClearSet();
    }
}
