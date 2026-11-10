#include "common.h"
#include "effect.h"
#include "main/jni.h"
#include "main/unit.h"

#define EFFECT_PI 3.1415927f

/* Runtime Java fields occupy one EE VM value word. The descriptor
 * supplies its byte offset; its declared Java/native kind selects
 * the integer, floating or reference representation below. No fixed
 * Java-object field positions are assumed. */
typedef union EffectFieldValue {
    SchedulerState *effect;
    MapUnitRecord *unit;
    EffectCallArgs *arguments;
    float floating;
    int integer;
} EffectFieldValue;

char x1_effectIdName[8] = "id";

char x1_effectArgsName[8] = "args";

char x1_effectPeerName[8] = "peer";

char x1_effectPositionXName[8] = "px";

char x1_effectPositionYName[8] = "py";

char x1_effectPositionZName[8] = "pz";

char x1_effectRotationXName[8] = "rx";

char x1_effectRotationYName[8] = "ry";

char x1_effectRotationZName[8] = "rz";

/* Native Effect.call(int): passes the command to FX_call with the object's id and argument buffer. */
void x1_Java_xeno_Effect_call__I(JThread *thread, EffectCommandCall *arguments) {
    unsigned char *object;
    JavaField *field;
    int id;
    EffectFieldValue *field_value;
    EffectCallArgs *args;

    object = arguments->object;
    if (object != 0) {
        field = x1_lookupClassField(x1_classJava_xeno_Effect, x1_loadConstString(x1_effectIdName, -1), 0);
        id = *(int *)(object + field->offset);
        field = x1_lookupClassField(x1_classJava_xeno_Effect, x1_loadConstString(x1_effectArgsName, -1), 0);
        field_value = (void *)(object + field->offset);
        args = field_value->arguments;
        x1_FX_call(arguments->command, id, args->data, args->length);
    }
}

/* Native Effect.disp(boolean): rewinds the peer effect and shows it when true, hides it otherwise. */
void x1_Java_xeno_Effect_disp__Z(JThread *thread, EffectBooleanCall *arguments) {
    EffectFieldValue *field_value;
    unsigned char *object;
    JavaField *field;
    SchedulerState *peer;

    object = arguments->object;
    if (object != 0) {
        field = x1_lookupClassField(x1_classJava_xeno_Effect, x1_loadConstString(x1_effectPeerName, -1), 0);
        field_value = (void *)(object + field->offset);
        peer = field_value->effect;
        if (peer != 0) {
            if (arguments->value != 0) {
                x1_sefRewindEffectCf(peer);
                peer->display = 1;
            } else {
                peer->display = 0;
            }
        }
    }
}

void x1_Java_xeno_Effect_setScale__FFF(JThread *thread, EffectVectorCall *arguments) {
    EffectFieldValue *field_value;
    unsigned char *object;
    JavaField *field;
    SchedulerState *peer;

    object = arguments->object;
    if (object != 0) {
        field = x1_lookupClassField(x1_classJava_xeno_Effect, x1_loadConstString(x1_effectPeerName, -1), 0);
        field_value = (void *)(object + field->offset);
        peer = field_value->effect;
        if (peer != 0) {
            peer->scale.x = arguments->x;
            peer->scale.y = arguments->y;
            peer->scale.z = arguments->z;
        }
    }
}

/* Native Effect.getScale(): copies the peer's scale into a static Vector4f object and returns it through the result
 * word. */
void x1_Java_xeno_Effect_getScale__(JThread *thread, EffectCall *arguments, unsigned int *result) {
    EffectFieldValue *field_value;
    /* This native returns a Vector4f object reference through the VM result
     * word. The static object retains its normal Java class-reference header. */
    static struct UnitScaleVector scale;
    unsigned char *object;
    JavaField *field;
    SchedulerState *peer;
    SceneObject object_result;

    object = arguments->object;
    if (object != 0) {
        field = x1_lookupClassField(x1_classJava_xeno_Effect, x1_loadConstString(x1_effectPeerName, -1), 0);
        field_value = (void *)(object + field->offset);
        peer = field_value->effect;
        scale.class_ref = x1_classJava_xeno_util_Vector4f->classPointer;
        scale.x = peer->scale.x;
        scale.y = peer->scale.y;
        scale.z = peer->scale.z;
        scale.w = peer->scale.w;
        object_result = &scale;
        /* Store the object-pointer representation in the raw VM result slot. */
        __builtin_memcpy(result, &object_result, sizeof(object_result));
    }
}

/* Native Effect.getTranslate(): copies the peer's position into the Java fields px, py and pz. */
void x1_Java_xeno_Effect_getTranslate__(JThread *thread, EffectCall *arguments) {
    unsigned char *object;
    JavaField *field;
    EffectFieldValue *field_value;
    Vector4 *translate;

    object = arguments->object;
    if (object != 0) {
        field = x1_lookupClassField(x1_classJava_xeno_Effect, x1_loadConstString(x1_effectPeerName, -1), 0);
        field_value = (void *)(object + field->offset);
        translate = &field_value->effect->position;

        field = x1_lookupClassField(x1_classJava_xeno_Effect, x1_loadConstString(x1_effectPositionXName, -1), 0);
        *(float *)(object + field->offset) = translate->x;
        field = x1_lookupClassField(x1_classJava_xeno_Effect, x1_loadConstString(x1_effectPositionYName, -1), 0);
        *(float *)(object + field->offset) = translate->y;
        field = x1_lookupClassField(x1_classJava_xeno_Effect, x1_loadConstString(x1_effectPositionZName, -1), 0);
        *(float *)(object + field->offset) = translate->z;
    }
}

/* Native Effect.setTranslate(): copies the Java fields px, py and pz into the peer's position. */
void x1_Java_xeno_Effect_setTranslate__(JThread *thread, EffectCall *arguments) {
    unsigned char *object;
    JavaField *field;
    EffectFieldValue *field_value;
    Vector4 *translate;

    object = arguments->object;
    if (object != 0) {
        field = x1_lookupClassField(x1_classJava_xeno_Effect, x1_loadConstString(x1_effectPeerName, -1), 0);
        field_value = (void *)(object + field->offset);
        translate = &field_value->effect->position;

        field = x1_lookupClassField(x1_classJava_xeno_Effect, x1_loadConstString(x1_effectPositionXName, -1), 0);
        translate->x = *(float *)(object + field->offset);
        field = x1_lookupClassField(x1_classJava_xeno_Effect, x1_loadConstString(x1_effectPositionYName, -1), 0);
        translate->y = *(float *)(object + field->offset);
        field = x1_lookupClassField(x1_classJava_xeno_Effect, x1_loadConstString(x1_effectPositionZName, -1), 0);
        translate->z = *(float *)(object + field->offset);
    }
}

/* Native Effect.getRotate(): writes the peer's rotation to the Java fields rx, ry and rz in degrees. */
void x1_Java_xeno_Effect_getRotate__(JThread *thread, EffectCall *arguments) {
    unsigned char *object;
    JavaField *field;
    EffectFieldValue *field_value;
    Vector4 *rotate;
    float pi;

    object = arguments->object;
    if (object != 0) {
        pi = EFFECT_PI;
        field = x1_lookupClassField(x1_classJava_xeno_Effect, x1_loadConstString(x1_effectPeerName, -1), 0);
        field_value = (void *)(object + field->offset);
        rotate = &field_value->effect->rotation;

        field = x1_lookupClassField(x1_classJava_xeno_Effect, x1_loadConstString(x1_effectRotationXName, -1), 0);
        *(float *)(object + field->offset) = (rotate->x / pi) * 180.0f;
        field = x1_lookupClassField(x1_classJava_xeno_Effect, x1_loadConstString(x1_effectRotationYName, -1), 0);
        *(float *)(object + field->offset) = (rotate->y / pi) * 180.0f;
        field = x1_lookupClassField(x1_classJava_xeno_Effect, x1_loadConstString(x1_effectRotationZName, -1), 0);
        *(float *)(object + field->offset) = (rotate->z / pi) * 180.0f;
    }
}

/* Native Effect.setRotate(): reads the Java fields rx, ry and rz in degrees and stores radians in the peer's rotation.
 */
void x1_Java_xeno_Effect_setRotate__(JThread *thread, EffectCall *arguments) {
    unsigned char *object;
    JavaField *field;
    EffectFieldValue *field_value;
    SchedulerState *peer;
    Vector4 *rotate;

    object = arguments->object;
    if (object != 0) {
        field = x1_lookupClassField(x1_classJava_xeno_Effect, x1_loadConstString(x1_effectPeerName, -1), 0);
        field_value = (void *)(object + field->offset);
        peer = field_value->effect;
        rotate = &peer->rotation;

        field = x1_lookupClassField(x1_classJava_xeno_Effect, x1_loadConstString(x1_effectRotationXName, -1), 0);
        rotate->x = (*(float *)(object + field->offset) / 180.0f) * EFFECT_PI;
        field = x1_lookupClassField(x1_classJava_xeno_Effect, x1_loadConstString(x1_effectRotationYName, -1), 0);
        rotate->y = (*(float *)(object + field->offset) / 180.0f) * EFFECT_PI;
        field = x1_lookupClassField(x1_classJava_xeno_Effect, x1_loadConstString(x1_effectRotationZName, -1), 0);
        rotate->z = (*(float *)(object + field->offset) / 180.0f) * EFFECT_PI;
    }
}

/* Native Effect.setCaster(Chr): sets the peer's caster to the Chr's peer pointer. */
void x1_Java_xeno_Effect_setCaster__Lxeno_Chr_(JThread *thread, EffectChrCall *arguments) {
    unsigned char *object;
    JavaField *field;
    EffectFieldValue *field_value;
    SchedulerState *peer;

    object = arguments->object;
    if (object != 0) {
        field = x1_lookupClassField(x1_classJava_xeno_Effect, x1_loadConstString(x1_effectPeerName, -1), 0);
        field_value = (void *)(object + field->offset);
        peer = field_value->effect;
        object = arguments->chr;
        field = x1_lookupClassField(x1_classJava_xeno_Chr, x1_loadConstString(x1_effectPeerName, -1), 0);
        peer->caster = *(void **)(object + field->offset);
    }
}

/* Native Effect.setTarget(Chr): sets the peer's target to the Chr's peer pointer. */
void x1_Java_xeno_Effect_setTarget__Lxeno_Chr_(JThread *thread, EffectChrCall *arguments) {
    unsigned char *object;
    JavaField *field;
    EffectFieldValue *field_value;
    SchedulerState *peer;

    object = arguments->object;
    if (object != 0) {
        field = x1_lookupClassField(x1_classJava_xeno_Effect, x1_loadConstString(x1_effectPeerName, -1), 0);
        field_value = (void *)(object + field->offset);
        peer = field_value->effect;
        object = arguments->chr;
        field = x1_lookupClassField(x1_classJava_xeno_Chr, x1_loadConstString(x1_effectPeerName, -1), 0);
        peer->target = *(void **)(object + field->offset);
    }
}

/* Native Effect.setCaster(Unit): sets the peer's casterUnit and records the effect in the unit's effectCf[0]. */
void x1_Java_xeno_Effect_setCaster__Lxeno_Unit_(JThread *thread, EffectUnitCall *arguments) {
    unsigned char *object;
    JavaField *field;
    SchedulerState *peer;
    EffectFieldValue *field_value;
    EffectFieldValue *unit_value;
    MapUnitRecord *unit_peer;

    object = arguments->object;
    if (object != 0) {
        field = x1_lookupClassField(x1_classJava_xeno_Effect, x1_loadConstString(x1_effectPeerName, -1), 0);
        field_value = (void *)(object + field->offset);
        peer = field_value->effect;
        if (peer != 0) {
            object = arguments->unit;
            field = x1_lookupClassField(x1_classJava_xeno_Unit, x1_loadConstString(x1_effectPeerName, -1), 0);
            unit_value = (void *)(object + field->offset);
            unit_peer = unit_value->unit;
            if (unit_peer != 0) {
                peer->casterUnit = unit_peer;
                unit_peer->effectCf[0] = (int)peer;
            }
        }
    }
}

/* Native Effect.setTarget(Unit): sets the peer's targetUnit to the Unit's peer pointer. */
void x1_Java_xeno_Effect_setTarget__Lxeno_Unit_(JThread *thread, EffectUnitCall *arguments) {
    unsigned char *object;
    JavaField *field;
    SchedulerState *peer;
    EffectFieldValue *field_value;
    EffectFieldValue *unit_value;
    MapUnitRecord *unit_peer;

    object = arguments->object;
    if (object != 0) {
        field = x1_lookupClassField(x1_classJava_xeno_Effect, x1_loadConstString(x1_effectPeerName, -1), 0);
        field_value = (void *)(object + field->offset);
        peer = field_value->effect;
        if (peer != 0) {
            object = arguments->unit;
            field = x1_lookupClassField(x1_classJava_xeno_Unit, x1_loadConstString(x1_effectPeerName, -1), 0);
            unit_value = (void *)(object + field->offset);
            unit_peer = unit_value->unit;
            if (unit_peer != 0) {
                peer->targetUnit = unit_peer;
            }
        }
    }
}

/* Native Effect.setTransOffset(float, float, float): adds the three values to the peer's position. */
void x1_Java_xeno_Effect_setTransOffset__FFF(JThread *thread, EffectVectorCall *arguments) {
    EffectFieldValue *field_value;
    unsigned char *object;
    JavaField *field;
    SchedulerState *peer;

    object = arguments->object;
    if (object != 0) {
        field = x1_lookupClassField(x1_classJava_xeno_Effect, x1_loadConstString(x1_effectPeerName, -1), 0);
        field_value = (void *)(object + field->offset);
        peer = field_value->effect;
        if (peer != 0) {
            peer->position.x = peer->position.x + arguments->x;
            peer->position.y = peer->position.y + arguments->y;
            peer->position.z = peer->position.z + arguments->z;
        }
    }
}

void x1_Java_xeno_Effect_getForceLoop__(JThread *thread, EffectCall *arguments, signed char *result) {
    EffectFieldValue *field_value;
    unsigned char *object;
    JavaField *field;
    SchedulerState *peer;

    object = arguments->object;
    if (object != 0) {
        field = x1_lookupClassField(x1_classJava_xeno_Effect, x1_loadConstString(x1_effectPeerName, -1), 0);
        field_value = (void *)(object + field->offset);
        peer = field_value->effect;
        if (peer != 0) {
            *result = peer->flags & SEF_SCHED_FORCE_LOOP;
        }
    }
}

void x1_Java_xeno_Effect_setForceLoop__Z(JThread *thread, EffectBooleanCall *arguments) {
    EffectFieldValue *field_value;
    unsigned char *object;
    JavaField *field;
    SchedulerState *peer;

    object = arguments->object;
    if (object != 0) {
        field = x1_lookupClassField(x1_classJava_xeno_Effect, x1_loadConstString(x1_effectPeerName, -1), 0);
        field_value = (void *)(object + field->offset);
        peer = field_value->effect;
        if (peer != 0) {
            if (arguments->value == 1) {
                peer->flags |= SEF_SCHED_FORCE_LOOP;
            } else {
                peer->flags &= ~SEF_SCHED_FORCE_LOOP;
            }
        }
    }
}

void x1_Java_xeno_Effect_getClip__(JThread *thread, EffectCall *arguments, signed char *result) {
    EffectFieldValue *field_value;
    unsigned char *object;
    JavaField *field;
    SchedulerState *peer;

    object = arguments->object;
    if (object != 0) {
        field = x1_lookupClassField(x1_classJava_xeno_Effect, x1_loadConstString(x1_effectPeerName, -1), 0);
        field_value = (void *)(object + field->offset);
        peer = field_value->effect;
        if (peer != 0) {
            *result = peer->flags & SEF_SCHED_CLIP;
        }
    }
}

void x1_Java_xeno_Effect_setClip__Z(JThread *thread, EffectBooleanCall *arguments) {
    EffectFieldValue *field_value;
    unsigned char *object;
    JavaField *field;
    SchedulerState *peer;

    object = arguments->object;
    if (object != 0) {
        field = x1_lookupClassField(x1_classJava_xeno_Effect, x1_loadConstString(x1_effectPeerName, -1), 0);
        field_value = (void *)(object + field->offset);
        peer = field_value->effect;
        if (peer != 0) {
            if (arguments->value == 1) {
                peer->flags |= SEF_SCHED_CLIP;
            } else {
                peer->flags &= ~SEF_SCHED_CLIP;
            }
        }
    }
}

void x1_Java_xeno_Effect_clearEffect__(JThread *thread, EffectCall *arguments) {
    EffectFieldValue *field_value;
    unsigned char *object;
    JavaField *field;
    SchedulerState *peer;

    object = arguments->object;
    if (object != 0) {
        field = x1_lookupClassField(x1_classJava_xeno_Effect, x1_loadConstString(x1_effectPeerName, -1), 0);
        field_value = (void *)(object + field->offset);
        peer = field_value->effect;
        if (peer != 0) {
            x1_sefClearEffectCf(peer);
        }
    }
}

void x1_Java_xeno_Effect_setMotion__Z(JThread *thread, EffectBooleanCall *arguments) {
    EffectFieldValue *field_value;
    unsigned char *object;
    JavaField *field;
    SchedulerState *peer;

    object = arguments->object;
    if (object != 0) {
        field = x1_lookupClassField(x1_classJava_xeno_Effect, x1_loadConstString(x1_effectPeerName, -1), 0);
        field_value = (void *)(object + field->offset);
        peer = field_value->effect;
        if (peer != 0) {
            if (arguments->value == 1) {
                peer->flags |= SEF_SCHED_MOTION;
            } else {
                peer->flags &= ~SEF_SCHED_MOTION;
            }
        }
    }
}

void x1_Java_xeno_Effect_noAttach__Z(JThread *thread, EffectBooleanCall *arguments) {
    EffectFieldValue *field_value;
    unsigned char *object;
    JavaField *field;
    SchedulerState *peer;

    object = arguments->object;
    if (object != 0) {
        field = x1_lookupClassField(x1_classJava_xeno_Effect, x1_loadConstString(x1_effectPeerName, -1), 0);
        field_value = (void *)(object + field->offset);
        peer = field_value->effect;
        if (peer != 0) {
            if (arguments->value == 1) {
                peer->flags |= SEF_SCHED_NO_ATTACH;
            } else {
                peer->flags &= ~SEF_SCHED_NO_ATTACH;
            }
        }
    }
}
