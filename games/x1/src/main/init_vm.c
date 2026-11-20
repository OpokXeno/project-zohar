#include "common.h"
#include "main/init_vm.h"
#include "init_vm.h"
#include "find_native_method.h"
#include "main/get_method_signature_class.h"
#include "main/jni.h"
#include "engine/zgs_console_float.h"
#include "x1_detectors.h"
#include "x1_script_mem.h"
#include "x1_original_defect.h"
#include "zohar/zlog.h"

/* newarray element types (JVM specification, newarray atype). */
enum {
    JVM_T_BOOLEAN = 4,
    JVM_T_CHAR = 5,
    JVM_T_FLOAT = 6,
    JVM_T_DOUBLE = 7,
    JVM_T_BYTE = 8,
    JVM_T_SHORT = 9,
    JVM_T_INT = 10,
    JVM_T_LONG = 11,
    VM_ATYPE_COUNT = 16
};

/* initVMThread: call frames and operand stack words. */
#define VM_INIT_THREAD_FRAMES 8
#define VM_INIT_THREAD_STACK_WORDS 0x40

/* The operand stack slot `n` places above (n > 0) or below (n < 0) the top. */
#define STACK(n) (stack->base[stack->top + (n)])

/* The big-endian 16-bit operand at code[pc + n]. */
#define CODE_U16(n) ((code[frame->pc + (n)] << 8) | code[frame->pc + (n) + 1])

/* The big-endian 32-bit operand at p[0..3] (tableswitch/lookupswitch). */
#define CODE_S32(p) (((p)[0] << 24) | ((p)[1] << 16) | ((p)[2] << 8) | (p)[3])

/* Branch to the 16-bit offset that follows the opcode. */
#define BRANCH() (frame->nextPc = frame->pc + CODE_U16(0) - 1)

/* JVM opcodes the interpreter implements (JVM specification numbering). */
enum {
    OP_NOP = 0x00,
    OP_ACONST_NULL = 0x01,
    OP_ICONST_M1 = 0x02,
    OP_ICONST_0 = 0x03,
    OP_ICONST_1 = 0x04,
    OP_ICONST_2 = 0x05,
    OP_ICONST_3 = 0x06,
    OP_ICONST_4 = 0x07,
    OP_ICONST_5 = 0x08,
    OP_FCONST_0 = 0x0B,
    OP_FCONST_1 = 0x0C,
    OP_FCONST_2 = 0x0D,
    OP_BIPUSH = 0x10,
    OP_SIPUSH = 0x11,
    OP_LDC = 0x12,
    OP_LDC_W = 0x13,
    OP_ILOAD = 0x15,
    OP_FLOAD = 0x17,
    OP_ALOAD = 0x19,
    OP_ILOAD_0 = 0x1A,
    OP_ILOAD_1 = 0x1B,
    OP_ILOAD_2 = 0x1C,
    OP_ILOAD_3 = 0x1D,
    OP_FLOAD_0 = 0x22,
    OP_FLOAD_1 = 0x23,
    OP_FLOAD_2 = 0x24,
    OP_FLOAD_3 = 0x25,
    OP_ALOAD_0 = 0x2A,
    OP_ALOAD_1 = 0x2B,
    OP_ALOAD_2 = 0x2C,
    OP_ALOAD_3 = 0x2D,
    OP_IALOAD = 0x2E,
    OP_FALOAD = 0x30,
    OP_AALOAD = 0x32,
    OP_BALOAD = 0x33,
    OP_CALOAD = 0x34,
    OP_SALOAD = 0x35,
    OP_ISTORE = 0x36,
    OP_FSTORE = 0x38,
    OP_ASTORE = 0x3A,
    OP_ISTORE_0 = 0x3B,
    OP_ISTORE_1 = 0x3C,
    OP_ISTORE_2 = 0x3D,
    OP_ISTORE_3 = 0x3E,
    OP_FSTORE_0 = 0x43,
    OP_FSTORE_1 = 0x44,
    OP_FSTORE_2 = 0x45,
    OP_FSTORE_3 = 0x46,
    OP_ASTORE_0 = 0x4B,
    OP_ASTORE_1 = 0x4C,
    OP_ASTORE_2 = 0x4D,
    OP_ASTORE_3 = 0x4E,
    OP_IASTORE = 0x4F,
    OP_FASTORE = 0x51,
    OP_AASTORE = 0x53,
    OP_BASTORE = 0x54,
    OP_CASTORE = 0x55,
    OP_SASTORE = 0x56,
    OP_POP = 0x57,
    OP_POP2 = 0x58,
    OP_DUP = 0x59,
    OP_DUP_X1 = 0x5A,
    OP_DUP_X2 = 0x5B,
    OP_DUP2 = 0x5C,
    OP_DUP2_X1 = 0x5D,
    OP_DUP2_X2 = 0x5E,
    OP_SWAP = 0x5F,
    OP_IADD = 0x60,
    OP_FADD = 0x62,
    OP_ISUB = 0x64,
    OP_FSUB = 0x66,
    OP_IMUL = 0x68,
    OP_FMUL = 0x6A,
    OP_IDIV = 0x6C,
    OP_FDIV = 0x6E,
    OP_IREM = 0x70,
    OP_FREM = 0x72,
    OP_INEG = 0x74,
    OP_FNEG = 0x76,
    OP_ISHL = 0x78,
    OP_ISHR = 0x7A,
    OP_IUSHR = 0x7C,
    OP_IAND = 0x7E,
    OP_IOR = 0x80,
    OP_IXOR = 0x82,
    OP_IINC = 0x84,
    OP_I2F = 0x86,
    OP_F2I = 0x8B,
    OP_I2C = 0x92,
    OP_I2S = 0x93,
    OP_FCMPL = 0x95,
    OP_FCMPG = 0x96,
    OP_IFEQ = 0x99,
    OP_IFNE = 0x9A,
    OP_IFLT = 0x9B,
    OP_IFGE = 0x9C,
    OP_IFGT = 0x9D,
    OP_IFLE = 0x9E,
    OP_IF_ICMPEQ = 0x9F,
    OP_IF_ICMPNE = 0xA0,
    OP_IF_ICMPLT = 0xA1,
    OP_IF_ICMPGE = 0xA2,
    OP_IF_ICMPGT = 0xA3,
    OP_IF_ICMPLE = 0xA4,
    OP_IF_ACMPEQ = 0xA5,
    OP_IF_ACMPNE = 0xA6,
    OP_GOTO = 0xA7,
    OP_JSR = 0xA8,
    OP_RET = 0xA9,
    OP_TABLESWITCH = 0xAA,
    OP_LOOKUPSWITCH = 0xAB,
    OP_IRETURN = 0xAC,
    OP_FRETURN = 0xAE,
    OP_ARETURN = 0xB0,
    OP_RETURN = 0xB1,
    OP_GETSTATIC = 0xB2,
    OP_PUTSTATIC = 0xB3,
    OP_GETFIELD = 0xB4,
    OP_PUTFIELD = 0xB5,
    OP_INVOKEVIRTUAL = 0xB6,
    OP_INVOKESPECIAL = 0xB7,
    OP_INVOKESTATIC = 0xB8,
    OP_INVOKEINTERFACE = 0xB9,
    OP_NEW = 0xBB,
    OP_NEWARRAY = 0xBC,
    OP_ANEWARRAY = 0xBD,
    OP_ARRAYLENGTH = 0xBE,
    OP_CHECKCAST = 0xC0,
    OP_INSTANCEOF = 0xC1,
    OP_WIDE = 0xC4,
    OP_IFNULL = 0xC6,
    OP_IFNONNULL = 0xC7,
    OP_GOTO_W = 0xC8,
    OP_JSR_W = 0xC9
};

/* The class of a static or instance field once it is resolved, see SceneField. */
#define FIELD_IS_REFERENCE(field)                                                                                      \
    (((field)->flags & VM_FIELD_FLAG_UNRESOLVED_TYPE) || !((field)->type.resolved->flags & VM_CLASS_FLAG_PRIMITIVE))

extern JavaClass *x1_primitiveClassTable[VM_ATYPE_COUNT];
extern JavaClass *x1_classByte;
extern const char x1_booleanTypeName[];
extern const char x1_byteTypeName[];
extern const char x1_charTypeName[];
extern const char x1_shortTypeName[];
extern const char x1_intTypeName[];
extern const char x1_longTypeName[];
extern const char x1_floatTypeName[];
extern const char x1_doubleTypeName[];

/* initBaseClasses and initPrimitiveTypes are local to this file. */
static void initBaseClasses(void);
static void initPrimitiveTypes(void);
extern void x1_JNI_threadException();
static void initWrapperClass(JavaClass **class_slot, const char *name, signed char type_code, int element_size);

/* The class record that stands for java.lang.Class: classClass points at it. Nothing fills
 * it in, so its dispatch table stays null. */
static JavaClass _dummyClass;

const char x1_clinitName[16] = "<clinit>";

const char x1_sourceFileAttrName[16] = "SourceFile";

const char x1_innerClassesAttrName[16] = "InnerClasses";

const char x1_exceptionsAttrName[16] = "Exceotions";

const char x1_lineNumberTableAttrName[16] = "LineNumberTable";

const char x1_constantValueAttrName[16] = "ConstantValue";

const char x1_localVariableTableAttrName[32] = "LocalVariableTable";

const char x1_initVmConstructorName[8] = "<init>";

const char x1_voidMethodDescriptor[8] = "()V";

const char x1_intVoidMethodDescriptor[8] = "(I)V";

const char x1_codeAttrName[8] = "Code";

/* Keep these small-data definitions after their original external uses. */
const char x1_booleanTypeName[8] = "boolean";

const char x1_byteTypeName[8] = "byte";

const char x1_charTypeName[8] = "char";

const char x1_shortTypeName[8] = "short";

const char x1_intTypeName[8] = "int";

const char x1_longTypeName[8] = "long";

const char x1_floatTypeName[8] = "float";

const char x1_doubleTypeName[8] = "double";

/* Keep the pointer's original zero-initialized storage after its extern uses. */
JavaClass *x1_classBoolean = 0;

JavaClass *x1_classClass = &_dummyClass;

/* Zero-initialized VM handles stored and initialized by this translation unit. */
SceneString *x1_ATTR_InnerClasses;

SceneString *x1_ATTR_LocalVariableTable;

SceneString *x1_ATTR_ConstantValue;

SceneString *x1_ATTR_LineNumberTable;

unsigned short x1_XTK_peerGroup[XTK_PEER_GROUP_COUNT];

JavaClass *x1_classStringBuffer;

SceneString *x1_TYPE_Chr_talk;

SceneString *x1_ATTR_SourceFile;

SceneString *x1_ATTR_Code;

SceneString *x1_TYPE_Void;

SceneString *x1_NAME_Constructor;

SceneString *x1_ATTR_Exceptions;

SceneString *x1_NAME_Init;

SceneString *x1_TYPE_Stage_entered;

void *x1_jthreadTop;

JavaClass *x1_classByte;

JavaClass *x1_classChar;

JavaClass *x1_classVoid;

JavaClass *x1_classShort;

void (*x1_jthreadResetFunc)(void);

void *x1_initVMThread;

JavaClass *x1_classObject;

JavaClass *x1_classFloat;

JavaClass *x1_classDouble;

JavaClass *x1_classLong;

JavaClass *x1_classString;

JavaClass *x1_classInt;

JavaClass *x1_primitiveClassTable[VM_ATYPE_COUNT];

/* Not read by any code in src/. */
float x1_key_value[256];

/*
 * Sets up the VM: interns the constant names and attribute strings, creates
 * the system thread and initializes the base classes.
 */
void x1_initVM(void) {
    int i;

    x1_xheap_init(1, 0, 0);
    x1_classEntryPool = 0;
    x1_constStringTable = 0;
    x1_NAME_Init = x1_loadConstString(x1_clinitName, -1);
    x1_NAME_Constructor = x1_loadConstString(x1_initVmConstructorName, -1);
    x1_TYPE_Chr_talk = x1_loadConstString(x1_voidMethodDescriptor, -1);
    x1_TYPE_Stage_entered = x1_loadConstString(x1_intVoidMethodDescriptor, -1);
    x1_TYPE_Void = x1_loadConstString(x1_voidMethodDescriptor, -1);
    x1_ATTR_SourceFile = x1_loadConstString(x1_sourceFileAttrName, -1);
    x1_ATTR_InnerClasses = x1_loadConstString(x1_innerClassesAttrName, -1);
    x1_ATTR_Code = x1_loadConstString(x1_codeAttrName, -1);
    x1_ATTR_Exceptions = x1_loadConstString(x1_exceptionsAttrName, -1);
    x1_ATTR_LineNumberTable = x1_loadConstString(x1_lineNumberTableAttrName, -1);
    x1_ATTR_ConstantValue = x1_loadConstString(x1_constantValueAttrName, -1);
    x1_ATTR_LocalVariableTable = x1_loadConstString(x1_localVariableTableAttrName, -1);
    x1_jthreadResetFunc = 0;
    x1_jthreadTop = 0;
    x1_initVMThread = x1_JNI_createThread(JTHREAD_KIND_SYSTEM, VM_INIT_THREAD_FRAMES, VM_INIT_THREAD_STACK_WORDS);
    initBaseClasses();
    for (i = XTK_PEER_GROUP_COUNT - 1; i >= 0; i--) {
        x1_XTK_peerGroup[i] = 0;
    }
}

/* The address of the operand stack's top slot, for relative access. */
static inline VMSlot *_StackTop(VMSlots *stack) {
    return &stack->base[stack->top];
}

/*
 * Guards. The original interpreter trusted its scripts: it had no null checks, no bounds
 * checks and no handling of a full stack, so a bad script wrote into whatever memory its
 * values named. The port checks every reference before it follows it. A failed check is
 * reported with the class, the method and the bytecode offset, and the script thread is
 * stopped for good the way the jump natives stop theirs: DONE and WAITING together make
 * every level of the interpreter return at once. FAULTED keeps the thread stopped when a
 * thread hook wakes it, until JNI_initThread starts a new call on it.
 */
static void vmStop(JThread *thread) {
    thread->flags |= JTHREAD_FLAG_FAULTED | JTHREAD_FLAG_DONE | JTHREAD_FLAG_WAITING;
    thread->flags &=
        ~(JTHREAD_FLAG_WOKEN | JTHREAD_FLAG_CALL_RUNNING | JTHREAD_FLAG_RUNNABLE | JTHREAD_FLAG_FRAME_RETURNED);
}

static void vmFault(JThread *thread, JavaMethod *method, VMFrame *frame, const char *format, ...)
    __attribute__((format(printf, 4, 5)));

static void vmFault(JThread *thread, JavaMethod *method, VMFrame *frame, const char *format, ...) {
    char text[160];
    const char *className = "?";
    const char *methodName = "?";
    va_list arguments;

    va_start(arguments, format);
    vsnprintf(text, sizeof(text), format, arguments);
    va_end(arguments);
    if (method != 0) {
        if (method->owner != 0 && method->owner->name != 0) {
            className = method->owner->name->bytes;
        }
        if (method->name != 0) {
            methodName = method->name->bytes;
        }
    }
    /* frame->pc already points behind the opcode that failed. */
    x1_script_stopped("script %s.%s at %d: %s", className, methodName, frame != 0 ? frame->pc - 1 : -1, text);
    vmStop(thread);
}

/* The pointer of a reference that the bytecode uses for size bytes, or 0 after a fault. */
static void *vmRef(JThread *thread, JavaMethod *method, VMFrame *frame, zref reference, unsigned int size,
                   const char *what) {
    void *pointer;
    int status = x1_script_ref_check(reference, size, &pointer);

    if (status != X1_SCRIPT_REF_OK) {
        vmFault(thread, method, frame, "%s reference 0x%08x %s", what, (unsigned int)reference,
                x1_script_ref_text(status));
        return 0;
    }
    return pointer;
}

/* The address of element index of an array, or 0 after a fault. */
static void *vmElement(JThread *thread, JavaMethod *method, VMFrame *frame, zref reference, int index,
                       unsigned int elementSize) {
    VMArrayHeader *array = vmRef(thread, method, frame, reference, sizeof(VMArrayHeader), "array");

    if (array == 0) {
        return 0;
    }
    if (index < 0 || index >= array->length) {
        vmFault(thread, method, frame, "array index %d outside an array of %d", index, array->length);
        return 0;
    }
    return vmRef(thread, method, frame, array->data + (zref)index * elementSize, elementSize, "array data");
}

/* The address of a field of the object that a slot refers to, or 0 after a fault. */
static void *vmField(JThread *thread, JavaMethod *method, VMFrame *frame, zref reference, SceneField *field) {
    unsigned char *object;

    if (field->location.offset < 0) {
        vmFault(thread, method, frame, "field offset %d", field->location.offset);
        return 0;
    }
    object = vmRef(thread, method, frame, reference, field->location.offset + 4, "object");
    return object != 0 ? object + field->location.offset : 0;
}

/*
 * Conversion of a float to an integer as the console's processor did it: toward zero, and a
 * value outside the integer range gives the largest or the smallest integer by its sign.
 */
static int vmFloatToInt(float value) {
    if (value >= 2147483648.0f) {
        return 0x7FFFFFFF;
    }
    if (value > -2147483648.0f) {
        return (int)value;
    }
    if (value <= -2147483648.0f) {
        return -0x7FFFFFFF - 1;
    }
    /* Not a number: the console knew no such value and went by the sign bit. */
    return signbit(value) ? -0x7FFFFFFF - 1 : 0x7FFFFFFF;
}

/*
 * Integer division and remainder. The console's processor did not trap: a division by zero
 * left -1 or 1 as the quotient (by the sign of the dividend) and the dividend as the
 * remainder, and the smallest integer divided by -1 gave itself with remainder 0. The host
 * processor would stop the process on both, so they are computed here. A division by zero
 * is reported.
 */
static int vmDivide(int left, int right, int *remainder) {
    if (right == 0) {
        X1_ORIGINAL_DEFECT(B5, "script: integer division by zero");
        *remainder = left;
        return left < 0 ? 1 : -1;
    }
    if (right == -1) {
        *remainder = 0;
        return (int)(0u - (unsigned int)left);
    }
    *remainder = left % right;
    return left / right;
}

/* Bail out of virtualMachine after a fault: the thread is stopped already. */
#define VM_CHECK(pointer)                                                                                              \
    if ((pointer) == 0) {                                                                                              \
        return;                                                                                                        \
    }

/* A local variable index of the bytecode, checked against the frame's count of locals. */
#define VM_LOCAL(index, slot)                                                                                          \
    if ((unsigned int)(index) >= locals->size) {                                                                       \
        vmFault(thread, method, frame, "local variable %u of %u", (unsigned int)(index), locals->size);                \
        return;                                                                                                        \
    }                                                                                                                  \
    slot = &locals->base[index];

/* The slots an invoke passes: the callee's arguments on the operand stack, which also receive its result. */
#define VM_INVOKE(first) x1_JNI_callMethod(thread, callee, &STACK(first), &STACK(first))

/*
 * Runs one Java method on the thread. Native methods are called directly.
 * Otherwise a frame is pushed (its locals take the arguments) or a suspended
 * native call is resumed, and bytecode runs until the frame returns or the
 * thread stops. A returned value is written to result.
 */
void x1_virtualMachine(SceneVm *vm, JavaMethod *method, VMSlot *arguments, VMSlot *result) {
    JThread *thread = vm;
    unsigned short access;
    VMFrame *frame;
    VMSlots *locals;
    VMSlots *stack;
    unsigned char *code;
    unsigned int codeLength;
    unsigned int flags;
    JavaMethod *callee;
    VMSlot *args;
    VMSlot *local;

    /* A thread that a guard stopped stays stopped, whoever wakes it. */
    if (thread->flags & JTHREAD_FLAG_FAULTED) {
        vmStop(thread);
        return;
    }
    /* The original called through a null method when a lookup by name had failed. */
    if (method == 0) {
        vmFault(thread, 0, 0, "call of a method that was not found");
        return;
    }
    access = method->accessFlags;

    /* Native methods run their C implementation directly. */
    if (access & JVM_ACC_NATIVE) {
        if (!(thread->flags & JTHREAD_FLAG_WOKEN)) {
            x1_callNativeMethod(thread, method, arguments, result);
            return;
        }
        thread->flags &= ~JTHREAD_FLAG_WOKEN;
        return;
    }

    /* Push a new frame whose locals take the arguments. */
    if (!(thread->flags & JTHREAD_FLAG_WOKEN)) {
        int count;
        int needed;
        int i;

        /*
         * The original never compared the depth with the thread's frame count. One frame more
         * than the count still fits, in the gap that JNI_createThread leaves in front of the
         * slots. The port reports a depth at the count and stops the thread when the frame
         * would not lie in front of the slots.
         */
        if (thread->frame_depth < 0 || (thread->frame_depth >= thread->frame_limit &&
                                        (void *)&thread->frames[thread->frame_depth + 1] > (void *)thread->stack)) {
            vmFault(thread, method, 0, "call depth %d passes the thread's %d frames", thread->frame_depth,
                    thread->frame_limit);
            return;
        }
        if (thread->frame_depth >= thread->frame_limit) {
            X1_ORIGINAL_LIMIT(B4, "script call depth at the thread's frame count");
        }
        frame = &thread->frames[thread->frame_depth];
        code = method->code;
        codeLength = method->codeLength;
        locals = &frame->locals;
        stack = &frame->stack;
        /* The original went on with a stack that was full (JNI_threadException is empty) and
         * wrote behind the thread's slots. */
        needed = method->maxLocals + method->maxStack + 1;
        if ((short)thread->stack_offset < 0 || (short)thread->stack_offset + needed > thread->stack_limit) {
            frame->pc = 0;
            vmFault(thread, method, 0, "the thread's stack is full (%d of %d slots used, %d more needed)",
                    (short)thread->stack_offset, thread->stack_limit, needed);
            return;
        }
        args = &thread->stack[(short)thread->stack_offset];
        thread->stack_offset += method->maxLocals + method->maxStack + 1;
        if ((short)thread->stack_offset >= thread->stack_limit) {
            x1_JNI_threadException(thread, method);
        }
        locals->top = 0;
        locals->base = args;
        locals->size = method->maxLocals;
        stack->base = args + method->maxLocals;
        stack->top = 0;
        stack->size = method->maxStack;
        frame->pc = 0;
        if (arguments != 0) {
            count = method->parameterSize;
            if (!(access & JVM_ACC_STATIC)) {
                count++;
            }
            if (count > method->maxLocals) {
                vmFault(thread, method, 0, "%d argument slots for %d locals", count, method->maxLocals);
                return;
            }
            for (i = 0; i < count; i++) {
                locals->base[i] = arguments[i];
            }
        }
    } else {
        /* Resume an invoke whose native call suspended, then fix the stack for its arguments and result. */
        if (thread->frame_depth < thread->resume_frames || thread->resume_frames < 0) {
            vmFault(thread, method, 0, "resume of %d frames at depth %d", thread->resume_frames, thread->frame_depth);
            return;
        }
        frame = &thread->frames[thread->frame_depth - thread->resume_frames];
        thread->resume_frames--;
        code = method->code;
        codeLength = method->codeLength;
        locals = &frame->locals;
        stack = &frame->stack;
        callee = frame->callee;
        if (callee == 0 || code == 0 || frame->pc == 0 || frame->pc > codeLength) {
            vmFault(thread, method, 0, "resume of a frame that has no call to continue");
            return;
        }
        switch (code[frame->pc - 1]) {
        case OP_INVOKESTATIC:
            VM_INVOKE(1 - callee->parameterSize);
            if (!(thread->flags & 5)) {
                thread->frame_depth--;
                stack->top = stack->top - callee->parameterSize;
                stack->top = stack->top + callee->returnSize;
                frame->nextPc = frame->pc + 2;
            }
            break;
        case OP_INVOKEVIRTUAL:
            VM_INVOKE(-callee->parameterSize);
            if (!(thread->flags & 5)) {
                thread->frame_depth--;
                stack->top = stack->top - callee->parameterSize - 1;
                stack->top = stack->top + callee->returnSize;
                frame->nextPc = frame->pc + 2;
            }
            break;
        case OP_INVOKESPECIAL:
            VM_INVOKE(-callee->parameterSize);
            if (!(thread->flags & 5)) {
                thread->frame_depth--;
                stack->top = stack->top - callee->parameterSize - 1;
                frame->nextPc = frame->pc + 2;
            }
            break;
        case OP_INVOKEINTERFACE:
            VM_INVOKE(-callee->parameterSize);
            if (!(thread->flags & 5)) {
                thread->frame_depth--;
                stack->top = stack->top - callee->parameterSize - 1;
                stack->top = stack->top + callee->returnSize;
                frame->nextPc = frame->pc + 4;
            }
            break;
        }
        if (thread->flags & 7) {
            return;
        }
        frame->pc = frame->nextPc;
    }

    /* Interpret one opcode at a time until the frame returns or the thread stops. An opcode
     * without a case does nothing and is stepped over as one byte. */
    while (frame->pc < codeLength) {
        unsigned short pc;

        frame->nextPc = frame->pc + 1;
        pc = frame->pc++;
        switch (code[pc]) {
        case OP_NOP: break;
        case OP_ACONST_NULL:
            stack->top++;
            STACK(0).i = 0;
            break;
        case OP_ICONST_M1:
        case OP_ICONST_0:
        case OP_ICONST_1:
        case OP_ICONST_2:
        case OP_ICONST_3:
        case OP_ICONST_4:
        case OP_ICONST_5:
            stack->top++;
            STACK(0).i = code[frame->pc - 1] - OP_ICONST_0;
            break;
        case OP_FCONST_0:
        case OP_FCONST_1:
        case OP_FCONST_2:
            stack->top++;
            STACK(0).f = code[frame->pc - 1] - OP_FCONST_0;
            break;
        case OP_BIPUSH:
            stack->top++;
            STACK(0).i = (signed char)code[frame->pc];
            frame->nextPc = frame->pc + 1;
            break;
        case OP_SIPUSH:
            stack->top++;
            STACK(0).i = CODE_U16(0);
            frame->nextPc = frame->pc + 2;
            break;
        case OP_LDC: {
            unsigned char index = code[frame->pc];
            ConstantPoolEntry *constants = method->owner->constants;

            /* A resolved string is pushed as the reference of its String instance. For a
             * constant of another kind the new slot keeps the value it held. */
            stack->top++;
            if (index < method->owner->constantCount) {
                switch (constants[0].tags[index]) {
                case VM_CONSTANT_RESOLVED_STRING: x1_slotSetPtr(&STACK(0), constants[index].object); break;
                case JVM_CONSTANT_FLOAT: STACK(0).f = constants[index].floatValue; break;
                case JVM_CONSTANT_INTEGER: STACK(0).i = constants[index].intValue; break;
                }
            }
            frame->nextPc = frame->pc + 1;
            break;
        }
        case OP_LDC_W: {
            unsigned int index = CODE_U16(0);
            ConstantPoolEntry *constants = method->owner->constants;

            stack->top++;
            if (index < method->owner->constantCount) {
                switch (constants[0].tags[index]) {
                case VM_CONSTANT_RESOLVED_STRING: x1_slotSetPtr(&STACK(0), constants[index].object); break;
                case JVM_CONSTANT_INTEGER: STACK(0).f = constants[index].floatValue; break;
                case JVM_CONSTANT_FLOAT: STACK(0).f = constants[index].floatValue; break;
                }
            }
            frame->nextPc = frame->pc + 2;
            break;
        }
        case OP_ILOAD:
        case OP_FLOAD:
        case OP_ALOAD: {
            unsigned char index = code[frame->pc];

            VM_LOCAL(index, local);
            stack->top++;
            STACK(0) = *local;
            frame->nextPc = frame->pc + 1;
            break;
        }
        case OP_ILOAD_0:
        case OP_ILOAD_1:
        case OP_ILOAD_2:
        case OP_ILOAD_3:
            VM_LOCAL(code[frame->pc - 1] - OP_ILOAD_0, local);
            stack->top++;
            STACK(0) = *local;
            break;
        case OP_FLOAD_0:
        case OP_FLOAD_1:
        case OP_FLOAD_2:
        case OP_FLOAD_3:
            VM_LOCAL(code[frame->pc - 1] - OP_FLOAD_0, local);
            stack->top++;
            STACK(0) = *local;
            break;
        case OP_ALOAD_0:
        case OP_ALOAD_1:
        case OP_ALOAD_2:
        case OP_ALOAD_3:
            VM_LOCAL(code[frame->pc - 1] - OP_ALOAD_0, local);
            stack->top++;
            STACK(0) = *local;
            break;
        case OP_IALOAD:
        case OP_AALOAD: {
            /* An element of a reference array is a 4-byte reference, like an int. */
            VMSlot *sp = &stack->base[stack->top];
            int *element = vmElement(thread, method, frame, x1_slotRef(&sp[-1]), sp[0].i, 4);

            VM_CHECK(element);
            stack->top--;
            STACK(0).i = *element;
            break;
        }
        case OP_FALOAD: {
            VMSlot *sp = &stack->base[stack->top];
            float *element = vmElement(thread, method, frame, x1_slotRef(&sp[-1]), sp[0].i, 4);

            VM_CHECK(element);
            stack->top--;
            STACK(0).f = *element;
            break;
        }
        case OP_BALOAD: {
            VMSlot *sp = &stack->base[stack->top];
            signed char *element = vmElement(thread, method, frame, x1_slotRef(&sp[-1]), sp[0].i, 1);

            VM_CHECK(element);
            stack->top--;
            STACK(0).i = *element;
            break;
        }
        case OP_CALOAD: {
            unsigned short *element = vmElement(thread, method, frame, x1_slotRef(&STACK(-1)), STACK(0).i, 2);

            VM_CHECK(element);
            stack->top--;
            STACK(0).i = *element;
            break;
        }
        case OP_SALOAD: {
            VMSlot *sp = &stack->base[stack->top];
            short *element = vmElement(thread, method, frame, x1_slotRef(&sp[-1]), sp[0].i, 2);

            VM_CHECK(element);
            stack->top--;
            STACK(0).i = *element;
            break;
        }
        case OP_ISTORE:
        case OP_FSTORE:
        case OP_ASTORE:
            VM_LOCAL(code[frame->pc], local);
            *local = STACK(0);
            stack->top--;
            frame->nextPc = frame->pc + 1;
            break;
        case OP_ISTORE_0:
        case OP_ISTORE_1:
        case OP_ISTORE_2:
        case OP_ISTORE_3:
            VM_LOCAL(code[frame->pc - 1] - OP_ISTORE_0, local);
            *local = STACK(0);
            stack->top--;
            break;
        case OP_FSTORE_0:
        case OP_FSTORE_1:
        case OP_FSTORE_2:
        case OP_FSTORE_3:
            VM_LOCAL(code[frame->pc - 1] - OP_FSTORE_0, local);
            *local = STACK(0);
            stack->top--;
            break;
        case OP_ASTORE_0:
        case OP_ASTORE_1:
        case OP_ASTORE_2:
        case OP_ASTORE_3:
            VM_LOCAL(code[frame->pc - 1] - OP_ASTORE_0, local);
            *local = STACK(0);
            stack->top--;
            break;
        case OP_IASTORE:
        case OP_AASTORE: {
            VMSlot *sp = &stack->base[stack->top];
            int *element = vmElement(thread, method, frame, x1_slotRef(&sp[-2]), sp[-1].i, 4);

            VM_CHECK(element);
            *element = sp[0].i;
            stack->top -= 3;
            break;
        }
        case OP_FASTORE: {
            VMSlot *sp = &stack->base[stack->top];
            float *element = vmElement(thread, method, frame, x1_slotRef(&sp[-2]), sp[-1].i, 4);

            VM_CHECK(element);
            *element = sp[0].f;
            stack->top -= 3;
            break;
        }
        case OP_BASTORE: {
            VMSlot *sp = &stack->base[stack->top];
            unsigned char *element = vmElement(thread, method, frame, x1_slotRef(&sp[-2]), sp[-1].i, 1);

            VM_CHECK(element);
            *element = sp[0].b;
            stack->top -= 3;
            break;
        }
        case OP_CASTORE:
        case OP_SASTORE: {
            VMSlot *sp = &stack->base[stack->top];
            unsigned short *element = vmElement(thread, method, frame, x1_slotRef(&sp[-2]), sp[-1].i, 2);

            VM_CHECK(element);
            *element = sp[0].s;
            stack->top -= 3;
            break;
        }
        case OP_POP: stack->top--; break;
        case OP_POP2: stack->top -= 2; break;
        case OP_DUP:
            stack->top++;
            STACK(0) = STACK(-1);
            break;
        case OP_DUP_X1:
            stack->top++;
            STACK(0) = STACK(-1);
            _StackTop(stack)[-1] = _StackTop(stack)[-2];
            _StackTop(stack)[-2] = _StackTop(stack)[0];
            break;
        case OP_DUP_X2:
            stack->top++;
            STACK(0) = STACK(-1);
            _StackTop(stack)[-1] = _StackTop(stack)[-2];
            _StackTop(stack)[-2] = _StackTop(stack)[-3];
            _StackTop(stack)[-3] = _StackTop(stack)[0];
            break;
        case OP_DUP2:
            stack->top += 2;
            STACK(0) = STACK(-2);
            _StackTop(stack)[-1] = _StackTop(stack)[-3];
            break;
        case OP_DUP2_X1:
            stack->top += 2;
            STACK(0) = STACK(-2);
            _StackTop(stack)[-1] = _StackTop(stack)[-3];
            _StackTop(stack)[-2] = _StackTop(stack)[-4];
            _StackTop(stack)[-3] = _StackTop(stack)[0];
            _StackTop(stack)[-4] = _StackTop(stack)[-1];
            break;
        case OP_DUP2_X2:
            stack->top += 2;
            STACK(0) = STACK(-2);
            _StackTop(stack)[-1] = _StackTop(stack)[-3];
            _StackTop(stack)[-2] = _StackTop(stack)[-4];
            _StackTop(stack)[-3] = _StackTop(stack)[-5];
            _StackTop(stack)[-4] = _StackTop(stack)[0];
            _StackTop(stack)[-5] = _StackTop(stack)[-1];
            break;
        case OP_SWAP: {
            VMSlot top = STACK(0);

            STACK(0) = STACK(-1);
            _StackTop(stack)[-1] = top;
            break;
        }
        case OP_IADD: {
            VMSlot *right = &stack->base[stack->top];
            VMSlot *left = right - 1;

            left->i = left->i + right->i;
            stack->top--;
            break;
        }
        case OP_FADD: {
            VMSlot *right = &stack->base[stack->top];
            VMSlot *left = right - 1;

            left->f = zgs_console_add(left->f, right->f);
            stack->top--;
            break;
        }
        case OP_ISUB: {
            VMSlot *right = &stack->base[stack->top];
            VMSlot *left = right - 1;

            left->i = left->i - right->i;
            stack->top--;
            break;
        }
        case OP_FSUB: {
            VMSlot *right = &stack->base[stack->top];
            VMSlot *left = right - 1;

            left->f = zgs_console_sub(left->f, right->f);
            stack->top--;
            break;
        }
        case OP_IMUL: {
            VMSlot *right = &stack->base[stack->top];
            VMSlot *left = right - 1;

            left->i = left->i * right->i;
            stack->top--;
            break;
        }
        case OP_FMUL: {
            VMSlot *right = &stack->base[stack->top];
            VMSlot *left = right - 1;

            left->f = zgs_console_mul(left->f, right->f);
            stack->top--;
            break;
        }
        case OP_IDIV: {
            VMSlot *right = &stack->base[stack->top];
            VMSlot *left = right - 1;
            int remainder;

            left->i = vmDivide(left->i, right->i, &remainder);
            stack->top--;
            break;
        }
        case OP_FDIV: {
            /* The original's machine divided with the console's float unit, as it added,
             * subtracted, multiplied and compared: x / 0 is the largest float with the sign of
             * the quotient (zgs_console_float.h), never an infinity or a NaN that a later
             * comparison or conversion of the script would read differently. */
            VMSlot *right = &stack->base[stack->top];
            VMSlot *left = right - 1;

            left->f = zgs_console_div(left->f, right->f);
            stack->top--;
            break;
        }
        case OP_IREM: {
            VMSlot *right = &stack->base[stack->top];
            VMSlot *left = right - 1;
            int remainder;

            vmDivide(left->i, right->i, &remainder);
            left->i = remainder;
            stack->top--;
            break;
        }
        case OP_FREM: {
            /* Not the float remainder: both values become integers and the integer remainder is taken. */
            VMSlot *right = &stack->base[stack->top];
            VMSlot *left = right - 1;
            int remainder;

            vmDivide(vmFloatToInt(left->f), vmFloatToInt(right->f), &remainder);
            left->f = remainder;
            stack->top--;
            break;
        }
        case OP_INEG: STACK(0).i = -STACK(0).i; break;
        case OP_FNEG: STACK(0).f = -STACK(0).f; break;
        case OP_ISHL: {
            VMSlot *right = &stack->base[stack->top];
            VMSlot *left = right - 1;

            left->i = left->i << (right->i & 0x1F);
            stack->top--;
            break;
        }
        case OP_ISHR: {
            VMSlot *right = &stack->base[stack->top];
            VMSlot *left = right - 1;

            left->i = left->i >> (right->i & 0x1F);
            stack->top--;
            break;
        }
        case OP_IUSHR: {
            VMSlot *right = &stack->base[stack->top];
            VMSlot *left = right - 1;

            left->i = (unsigned int)left->i >> (right->i & 0x1F);
            stack->top--;
            break;
        }
        case OP_IAND: {
            VMSlot *right = &stack->base[stack->top];
            VMSlot *left = right - 1;

            left->i = left->i & right->i;
            stack->top--;
            break;
        }
        case OP_IOR: {
            VMSlot *right = &stack->base[stack->top];
            VMSlot *left = right - 1;

            left->i = left->i | right->i;
            stack->top--;
            break;
        }
        case OP_IXOR: {
            VMSlot *right = &stack->base[stack->top];
            VMSlot *left = right - 1;

            left->i = left->i ^ right->i;
            stack->top--;
            break;
        }
        case OP_IINC:
            VM_LOCAL(code[frame->pc], local);
            local->i += (signed char)code[frame->pc + 1];
            frame->nextPc = frame->pc + 2;
            break;
        case OP_I2F: STACK(0).f = STACK(0).i; break;
        case OP_F2I: STACK(0).i = vmFloatToInt(STACK(0).f); break;
        case OP_I2C: STACK(0).i = STACK(0).c; break;
        case OP_I2S: STACK(0).i = STACK(0).s; break;
        case OP_FCMPL: {
            VMSlot *right = &stack->base[stack->top];
            VMSlot *left = right - 1;

            if (zgs_console_lt(right->f, left->f)) {
                left->i = 1;
            } else if (zgs_console_eq(left->f, right->f)) {
                left->i = 0;
            } else {
                left->i = -1;
            }
            stack->top--;
            break;
        }
        case OP_FCMPG: {
            VMSlot *right = &stack->base[stack->top];
            VMSlot *left = right - 1;

            if (zgs_console_lt(right->f, left->f)) {
                left->i = 1;
            } else if (zgs_console_eq(left->f, right->f)) {
                left->i = 0;
            } else {
                left->i = -1;
            }
            stack->top--;
            break;
        }
        case OP_IFEQ:
            if (STACK(0).i == 0) {
                BRANCH();
            } else {
                frame->nextPc = frame->pc + 2;
            }
            stack->top--;
            break;
        case OP_IFNE:
            if (STACK(0).i != 0) {
                BRANCH();
            } else {
                frame->nextPc = frame->pc + 2;
            }
            stack->top--;
            break;
        case OP_IFLT:
            if (STACK(0).i < 0) {
                BRANCH();
            } else {
                frame->nextPc = frame->pc + 2;
            }
            stack->top--;
            break;
        case OP_IFGE:
            if (STACK(0).i >= 0) {
                BRANCH();
            } else {
                frame->nextPc = frame->pc + 2;
            }
            stack->top--;
            break;
        case OP_IFGT:
            if (STACK(0).i > 0) {
                BRANCH();
            } else {
                frame->nextPc = frame->pc + 2;
            }
            stack->top--;
            break;
        case OP_IFLE:
            if (STACK(0).i <= 0) {
                BRANCH();
            } else {
                frame->nextPc = frame->pc + 2;
            }
            stack->top--;
            break;
        case OP_IF_ICMPEQ: {
            VMSlot *sp = &stack->base[stack->top];

            if (sp[-1].i == sp[0].i) {
                BRANCH();
            } else {
                frame->nextPc = frame->pc + 2;
            }
            stack->top -= 2;
            break;
        }
        case OP_IF_ICMPNE: {
            VMSlot *sp = &stack->base[stack->top];

            if (sp[-1].i != sp[0].i) {
                BRANCH();
            } else {
                frame->nextPc = frame->pc + 2;
            }
            stack->top -= 2;
            break;
        }
        case OP_IF_ICMPLT: {
            VMSlot *sp = &stack->base[stack->top];

            if (sp[-1].i < sp[0].i) {
                BRANCH();
            } else {
                frame->nextPc = frame->pc + 2;
            }
            stack->top -= 2;
            break;
        }
        case OP_IF_ICMPGT: {
            VMSlot *sp = &stack->base[stack->top];

            if (sp[-1].i > sp[0].i) {
                BRANCH();
            } else {
                frame->nextPc = frame->pc + 2;
            }
            stack->top -= 2;
            break;
        }
        case OP_IF_ICMPGE: {
            VMSlot *sp = &stack->base[stack->top];

            if (sp[-1].i >= sp[0].i) {
                BRANCH();
            } else {
                frame->nextPc = frame->pc + 2;
            }
            stack->top -= 2;
            break;
        }
        case OP_IF_ICMPLE: {
            VMSlot *sp = &stack->base[stack->top];

            if (sp[-1].i <= sp[0].i) {
                BRANCH();
            } else {
                frame->nextPc = frame->pc + 2;
            }
            stack->top -= 2;
            break;
        }
        case OP_IF_ACMPEQ: {
            VMSlot *sp = &stack->base[stack->top];

            if (sp[-1].i == sp[0].i) {
                BRANCH();
            } else {
                frame->nextPc = frame->pc + 2;
            }
            stack->top -= 2;
            break;
        }
        case OP_IF_ACMPNE: {
            VMSlot *sp = &stack->base[stack->top];

            if (sp[-1].i != sp[0].i) {
                BRANCH();
            } else {
                frame->nextPc = frame->pc + 2;
            }
            stack->top -= 2;
            break;
        }
        case OP_GOTO: BRANCH(); break;
        case OP_JSR:
            stack->top++;
            STACK(0).i = frame->pc + 2;
            BRANCH();
            break;
        case OP_RET:
            VM_LOCAL(code[frame->pc], local);
            frame->nextPc = local->i;
            break;
        case OP_TABLESWITCH: {
            unsigned char *table;
            int defaultOffset;
            int low;
            int high;
            int key;

            /* Only the low 16 bits of a jump offset of the table are used. */
            frame->pc = (frame->pc + 3) & ~3;
            if (frame->pc + 12u > codeLength) {
                vmFault(thread, method, frame, "a tableswitch passes the end of the code");
                return;
            }
            table = &code[frame->pc];
            defaultOffset = CODE_S32(&table[0]);
            low = CODE_S32(&table[4]);
            high = CODE_S32(&table[8]);
            frame->pc += 12;
            key = STACK(0).i;
            stack->top--;
            if (key < low || key > high) {
                frame->nextPc = frame->nextPc + defaultOffset - 1;
            } else {
                if (frame->pc + ((unsigned int)key - (unsigned int)low) * 4u + 4u > codeLength) {
                    vmFault(thread, method, frame, "a tableswitch passes the end of the code");
                    return;
                }
                frame->pc += (key - low) * 4;
                frame->nextPc = frame->nextPc + CODE_U16(2) - 1;
            }
            break;
        }
        case OP_LOOKUPSWITCH: {
            unsigned char *table;
            int defaultOffset;
            int pairs;
            int key;
            int i = 0;

            frame->pc = (frame->pc + 3) & ~3;
            if (frame->pc + 8u > codeLength) {
                vmFault(thread, method, frame, "a lookupswitch passes the end of the code");
                return;
            }
            table = &code[frame->pc];
            defaultOffset = CODE_S32(&table[0]);
            pairs = CODE_S32(&table[4]);
            frame->pc += 8;
            key = STACK(0).i;
            stack->top--;
            if (pairs > 0) {
                do {
                    unsigned char *pair = &code[frame->pc];
                    int match;

                    if (frame->pc + 8u > codeLength) {
                        vmFault(thread, method, frame, "a lookupswitch passes the end of the code");
                        return;
                    }
                    match = CODE_S32(pair);
                    if (key == match) {
                        frame->nextPc = frame->nextPc + ((pair[6] << 8) | pair[7]) - 1;
                        break;
                    }
                    if (key < match) {
                        frame->nextPc = frame->nextPc + defaultOffset - 1;
                        break;
                    }
                    i++;
                    frame->pc += 8;
                } while (i < pairs);
            }
            if (i == pairs) {
                frame->nextPc = frame->nextPc + defaultOffset - 1;
            }
            break;
        }
        case OP_IRETURN:
        case OP_FRETURN:
        case OP_ARETURN:
            if (thread->frame_depth == 0) {
                thread->flags |= JTHREAD_FLAG_DONE;
            } else {
                thread->flags |= JTHREAD_FLAG_FRAME_RETURNED;
            }
            /* The original wrote through a null result when the caller asked for none. */
            if (result != 0) {
                *result = STACK(0);
            }
            break;
        case OP_RETURN:
            if (thread->frame_depth == 0) {
                thread->flags |= JTHREAD_FLAG_DONE;
            } else {
                thread->flags |= JTHREAD_FLAG_FRAME_RETURNED;
            }
            break;
        case OP_GETSTATIC: {
            /* A static field is a cell of the class's static block. A reference field holds a
             * 4-byte reference and is read like an int. When the field cannot be resolved
             * nothing is pushed. */
            VMResolvedFieldRef ref;

            if (x1_getField(CODE_U16(0), method->owner, 1, &ref) == 1) {
                void *address = ref.field->location.address;

                if (FIELD_IS_REFERENCE(ref.field)) {
                    stack->top++;
                    STACK(0).i = *(int *)address;
                } else {
                    switch (ref.field->type.resolved->typeCode) {
                    case 'I':
                        stack->top++;
                        STACK(0).i = *(int *)address;
                        break;
                    case 'F':
                        stack->top++;
                        STACK(0).f = *(float *)address;
                        break;
                    case 'B':
                    case 'Z':
                        stack->top++;
                        STACK(0).i = *(unsigned char *)address;
                        break;
                    case 'C':
                    case 'S':
                        stack->top++;
                        STACK(0).i = *(short *)address;
                        break;
                    }
                }
            }
            frame->nextPc = frame->pc + 2;
            break;
        }
        case OP_PUTSTATIC: {
            VMResolvedFieldRef ref;

            if (x1_getField(CODE_U16(0), method->owner, 1, &ref) == 1) {
                void *address = ref.field->location.address;

                if (FIELD_IS_REFERENCE(ref.field)) {
                    *(int *)address = STACK(0).i;
                    stack->top--;
                } else {
                    switch (ref.field->type.resolved->typeCode) {
                    case 'I':
                        *(int *)address = STACK(0).i;
                        stack->top--;
                        break;
                    case 'F':
                        *(float *)address = STACK(0).f;
                        stack->top--;
                        break;
                    case 'B':
                    case 'Z':
                        *(unsigned char *)address = STACK(0).b;
                        stack->top--;
                        break;
                    case 'C':
                    case 'S':
                        *(short *)address = STACK(0).s;
                        stack->top--;
                        break;
                    }
                }
            }
            frame->nextPc = frame->pc + 2;
            break;
        }
        case OP_GETFIELD: {
            /* The field is searched in the class that the reference names only, not in its
             * super classes. The object is the reference on top of the stack. */
            VMResolvedFieldRef ref;

            if (x1_getField(CODE_U16(0), method->owner, 0, &ref) == 1) {
                void *address = vmField(thread, method, frame, x1_slotRef(&STACK(0)), ref.field);

                VM_CHECK(address);
                if (FIELD_IS_REFERENCE(ref.field)) {
                    STACK(0).i = *(int *)address;
                } else {
                    switch (ref.field->type.resolved->typeCode) {
                    case 'I': STACK(0).i = *(int *)address; break;
                    case 'F': STACK(0).f = *(float *)address; break;
                    case 'B':
                    case 'Z': STACK(0).i = *(unsigned char *)address; break;
                    case 'C':
                    case 'S': STACK(0).i = *(short *)address; break;
                    }
                }
            }
            frame->nextPc = frame->pc + 2;
            break;
        }
        case OP_PUTFIELD: {
            /* Every field has a 4-byte cell, and a store writes the whole cell whatever the type. */
            VMResolvedFieldRef ref;

            if (x1_getField(CODE_U16(0), method->owner, 0, &ref) == 1) {
                if (FIELD_IS_REFERENCE(ref.field)) {
                    void *address = vmField(thread, method, frame, x1_slotRef(&_StackTop(stack)[-1]), ref.field);

                    VM_CHECK(address);
                    *(int *)address = _StackTop(stack)[0].i;
                    stack->top -= 2;
                } else {
                    switch (ref.field->type.resolved->typeCode) {
                    case 'B':
                    case 'C':
                    case 'F':
                    case 'I':
                    case 'S':
                    case 'Z': {
                        void *address = vmField(thread, method, frame, x1_slotRef(&_StackTop(stack)[-1]), ref.field);

                        VM_CHECK(address);
                        *(int *)address = _StackTop(stack)[0].i;
                        stack->top -= 2;
                        break;
                    }
                    case 'D':
                    case 'J': stack->top -= 3; break;
                    }
                }
            }
            frame->nextPc = frame->pc + 2;
            break;
        }
        /*
         * The four invokes. The callee is resolved from the class that the constant names and
         * its super classes on every execution, never from the class of the receiver. The
         * arguments already lie on the operand stack in order (the receiver first), so their
         * address is the callee's argument array, and the same address takes the result.
         * When the callee suspended the thread the interpreter returns with the depth raised,
         * and the resume path above repeats the invoke later.
         */
        case OP_INVOKEVIRTUAL:
            callee = x1_getMethodSignatureClass(CODE_U16(0), method->owner);
            if (callee == 0) {
                vmFault(thread, method, frame, "call of a method that cannot be resolved (constant %d)", CODE_U16(0));
                return;
            }
            frame->callee = callee;
            thread->frame_depth++;
            VM_INVOKE(-callee->parameterSize);
            if (thread->flags & 5) {
                return;
            }
            thread->frame_depth--;
            stack->top = stack->top - callee->parameterSize - 1;
            stack->top = stack->top + callee->returnSize;
            frame->nextPc = frame->pc + 2;
            break;
        case OP_INVOKESPECIAL:
            /* The result slots are not added back: a result of a call made this way is lost. */
            callee = x1_getMethodSignatureClass(CODE_U16(0), method->owner);
            if (callee == 0) {
                vmFault(thread, method, frame, "call of a method that cannot be resolved (constant %d)", CODE_U16(0));
                return;
            }
            frame->callee = callee;
            thread->frame_depth++;
            VM_INVOKE(-callee->parameterSize);
            if (thread->flags & 5) {
                return;
            }
            thread->frame_depth--;
            stack->top = stack->top - callee->parameterSize - 1;
            frame->nextPc = frame->pc + 2;
            break;
        case OP_INVOKESTATIC:
            callee = x1_getMethodSignatureClass(CODE_U16(0), method->owner);
            if (callee == 0) {
                vmFault(thread, method, frame, "call of a method that cannot be resolved (constant %d)", CODE_U16(0));
                return;
            }
            frame->callee = callee;
            thread->frame_depth++;
            VM_INVOKE(1 - callee->parameterSize);
            if (thread->flags & 5) {
                return;
            }
            thread->frame_depth--;
            stack->top = stack->top - callee->parameterSize;
            stack->top = stack->top + callee->returnSize;
            frame->nextPc = frame->pc + 2;
            break;
        case OP_INVOKEINTERFACE:
            callee = x1_getMethodSignatureClass(CODE_U16(0), method->owner);
            if (callee == 0) {
                vmFault(thread, method, frame, "call of a method that cannot be resolved (constant %d)", CODE_U16(0));
                return;
            }
            frame->callee = callee;
            thread->frame_depth++;
            VM_INVOKE(-callee->parameterSize);
            if (thread->flags & 5) {
                return;
            }
            thread->frame_depth--;
            stack->top = stack->top - callee->parameterSize - 1;
            stack->top = stack->top + callee->returnSize;
            frame->nextPc = frame->pc + 4;
            break;
        case OP_NEW: {
            JavaClass *clazz = x1_getClass(CODE_U16(0), method->owner);

            if (clazz == 0) {
                vmFault(thread, method, frame, "new of a class that cannot be loaded (constant %d)", CODE_U16(0));
                return;
            }
            stack->top++;
            x1_slotSetPtr(&STACK(0), x1_newObject(clazz));
            frame->nextPc = frame->pc + 2;
            break;
        }
        case OP_NEWARRAY: {
            void *array = 0;

            if (code[frame->pc] < VM_ATYPE_COUNT) {
                array = x1_newArray(x1_primitiveClassTable[code[frame->pc]], STACK(0).i);
            }
            if (array == 0) {
                vmFault(thread, method, frame, "newarray of type %d with length %d", code[frame->pc], STACK(0).i);
                return;
            }
            x1_slotSetPtr(&STACK(0), array);
            frame->nextPc = frame->pc + 1;
            break;
        }
        case OP_ANEWARRAY: {
            void *array = x1_newArray(x1_getClass(CODE_U16(0), method->owner), STACK(0).i);

            if (array == 0) {
                vmFault(thread, method, frame, "anewarray of constant %d with length %d", CODE_U16(0), STACK(0).i);
                return;
            }
            x1_slotSetPtr(&STACK(0), array);
            frame->nextPc = frame->pc + 2;
            break;
        }
        case OP_ARRAYLENGTH: {
            VMArrayHeader *array = vmRef(thread, method, frame, x1_slotRef(&STACK(0)), sizeof(VMArrayHeader), "array");

            VM_CHECK(array);
            STACK(0).i = array->length;
            break;
        }
        /* No check is made. */
        case OP_CHECKCAST: frame->nextPc = frame->pc + 2; break;
        case OP_INSTANCEOF: {
            /* As in the original, the two operand bytes are not stepped over here: they run as
             * the next two opcodes. A null reference is an instance of nothing. */
            JavaClass *target = x1_getClass(CODE_U16(0), method->owner);
            int isInstance = 0;

            if (x1_slotRef(&STACK(0)) != 0) {
                VMObjectHeader *object =
                    vmRef(thread, method, frame, x1_slotRef(&STACK(0)), sizeof(VMObjectHeader), "object");
                JavaClass *clazz;

                VM_CHECK(object);
                clazz = x1_objectClass(object);
                if (clazz == 0) {
                    vmFault(thread, method, frame, "instanceof on reference 0x%08x, which has no class",
                            (unsigned int)x1_slotRef(&STACK(0)));
                    return;
                }
                if (target != 0) {
                    isInstance = x1_instanceOf(clazz, target);
                }
            }
            STACK(0).i = isInstance;
            break;
        }
        case OP_WIDE: {
            unsigned int index;

            /* Dispatches on code[pc - 1], the wide opcode itself, not the widened one. */
            switch (code[frame->pc - 1]) {
            case OP_ILOAD:
            case OP_FLOAD:
            case OP_ALOAD:
                index = CODE_U16(0);
                VM_LOCAL(index, local);
                stack->top++;
                STACK(0) = *local;
                frame->nextPc = frame->pc + 2;
                break;
            case OP_ISTORE:
            case OP_FSTORE:
            case OP_ASTORE:
                index = CODE_U16(0);
                VM_LOCAL(index, local);
                *local = STACK(0);
                stack->top--;
                frame->nextPc = frame->pc + 2;
                break;
            case OP_RET:
                VM_LOCAL(CODE_U16(0), local);
                frame->nextPc = local->i;
                break;
            case OP_IINC:
                index = CODE_U16(0);
                VM_LOCAL(index, local);
                local->i += (short)CODE_U16(2);
                frame->nextPc = frame->pc + 4;
                break;
            }
            break;
        }
        case OP_IFNULL:
            if (x1_slotRef(&STACK(0)) == 0) {
                BRANCH();
            } else {
                frame->nextPc = frame->pc + 2;
            }
            stack->top--;
            break;
        case OP_IFNONNULL:
            if (x1_slotRef(&STACK(0)) != 0) {
                BRANCH();
            } else {
                frame->nextPc = frame->pc + 2;
            }
            stack->top--;
            break;
        case OP_GOTO_W: frame->nextPc = frame->pc + CODE_U16(2) - 1; break;
        case OP_JSR_W:
            stack->top++;
            STACK(0).i = frame->pc + 4;
            frame->nextPc = frame->pc + CODE_U16(2) - 1;
            break;
        }
        /* Stop when the thread is busy, or when this frame must be left. */
        flags = thread->flags;
        if (flags & JTHREAD_FLAGS_BUSY) {
            return;
        }
        if (flags & JTHREAD_FLAGS_LEAVE_FRAME) {
            thread->flags = flags & ~JTHREAD_FLAG_FRAME_RETURNED;
            break;
        }
        /* A jump back closes a loop. The detectors count them between two frames of the
         * program to find a thread that never lets the game go on (x1_detectors.h). */
        if (frame->nextPc <= pc && ++x1_scriptLoopJumps >= X1_SCRIPT_LOOP_JUMPS_LIMIT)
            x1_detect_script_no_yield(thread, method);
        frame->pc = frame->nextPc;
    }

    thread->stack_offset = thread->stack_offset - (method->maxLocals + method->maxStack) - 1;
    if ((short)thread->stack_offset < 0) {
        x1_JNI_threadException(thread, method);
    }
    frame->pc = 0;
    frame->nextPc = 0;
}

/* Defined here, not with the data above: in the original object it follows data that the functions above emit into the
 * same section. */
const char x1_objectClassName[24] = "java/lang/Object";

const char x1_stringBufferClassName[24] = "java/lang/StringBuffer";

const char x1_stringClassName[24] = "java/lang/String";

/* Creates the primitive classes, then the Object, StringBuffer and String classes. */
static void initBaseClasses(void) {
    initPrimitiveTypes();
    x1_loadStaticClass(&x1_classObject, x1_objectClassName);
    x1_loadStaticClass(&x1_classStringBuffer, x1_stringBufferClassName);
    x1_loadStaticClass(&x1_classString, x1_stringClassName);
}

/* Creates the primitive wrapper classes and indexes them by JVM newarray type. */
static void initPrimitiveTypes(void) {
    initWrapperClass(&x1_classBoolean, x1_booleanTypeName, 'Z', 1);
    initWrapperClass(&x1_classByte, x1_byteTypeName, 'B', 1);
    initWrapperClass(&x1_classChar, x1_charTypeName, 'C', 2);
    initWrapperClass(&x1_classShort, x1_shortTypeName, 'S', 2);
    initWrapperClass(&x1_classInt, x1_intTypeName, 'I', 4);
    initWrapperClass(&x1_classLong, x1_longTypeName, 'J', 8);
    initWrapperClass(&x1_classFloat, x1_floatTypeName, 'F', 4);
    initWrapperClass(&x1_classDouble, x1_doubleTypeName, 'D', 8);

    x1_primitiveClassTable[JVM_T_BOOLEAN] = x1_classBoolean;
    x1_primitiveClassTable[JVM_T_BYTE] = x1_classByte;
    x1_primitiveClassTable[JVM_T_CHAR] = x1_classChar;
    x1_primitiveClassTable[JVM_T_SHORT] = x1_classShort;
    x1_primitiveClassTable[JVM_T_INT] = x1_classInt;
    x1_primitiveClassTable[JVM_T_LONG] = x1_classLong;
    x1_primitiveClassTable[JVM_T_FLOAT] = x1_classFloat;
    x1_primitiveClassTable[JVM_T_DOUBLE] = x1_classDouble;
}

/* Creates a primitive class with the given type code and element size, stores it in *class_slot. */
static void initWrapperClass(JavaClass **class_slot, const char *name, signed char type_code, int element_size) {
    JavaClass *new_class = x1_newClass();
    SceneString *interned_name;
    JavaClass *stored_class;

    *class_slot = new_class;
    new_class->flags = VM_CLASS_FLAG_PRIMITIVE;

    interned_name = x1_loadConstString(name, -1);
    stored_class = *class_slot;
    stored_class->typeCode = type_code;
    stored_class->name = interned_name;
    (*class_slot)->elementSize = element_size;
}
