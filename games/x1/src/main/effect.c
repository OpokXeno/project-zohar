#include "common.h"
#include "effect.h"
#include "main/jni.h"

/*
 * The natives of xeno/Effect. Every native receives the calling script thread, the argument
 * slots and the result slot (include/main/jni.h). arguments[0] is the Effect object and the
 * declared parameters follow.
 *
 * The peer of an Effect object is an effect scheduler record of the effect library
 * (SchedulerState, main/sef.h), which Toolkit.getPeer stores in the object's "peer" field.
 * The field holds the record's reference or its peer handle (x1_script_mem.h).
 *
 * Every native of the original does nothing for a null Effect object. Several of them then
 * followed the object's peer without a test. Here a native does nothing for an object
 * without a peer.
 */

#define EFFECT_PI 3.1415927f

char x1_effectIdName[8] = "id";

char x1_effectArgsName[8] = "args";

char x1_effectPeerName[8] = "peer";

char x1_effectPositionXName[8] = "px";

char x1_effectPositionYName[8] = "py";

char x1_effectPositionZName[8] = "pz";

char x1_effectRotationXName[8] = "rx";

char x1_effectRotationYName[8] = "ry";

char x1_effectRotationZName[8] = "rz";

#define FIELD(object, name) x1_XTK_field((object), x1_classJava_xeno_Effect, (name))

/* The Effect object of a call and its peer. Returns the peer, null when the object or its
 * peer is null. */
static SchedulerState *effectPeer(const VMSlot *arguments, SceneObject *object) {
    *object = x1_XTK_argObject(&arguments[0]);
    if (*object == 0) {
        return 0;
    }
    return x1_XTK_peer(*object, x1_classJava_xeno_Effect, x1_effectPeerName);
}

/* Sets or clears a bit of the peer's flags from a boolean argument, which sets it when it is 1. */
static void setPeerFlag(const VMSlot *arguments, int flag) {
    SceneObject object;
    SchedulerState *peer = effectPeer(arguments, &object);

    if (peer != 0) {
        if (arguments[1].b == 1) {
            peer->flags |= flag;
        } else {
            peer->flags &= ~flag;
        }
    }
}

/*
 * Native Effect.call(int): passes the command to FX_call with the object's id and the
 * elements of its "args" array. An object without the array, which the original followed,
 * makes no call.
 */
void x1_Java_xeno_Effect_call__I(JThread *thread, VMSlot *arguments, VMSlot *result) {
    SceneObject object = x1_XTK_argObject(&arguments[0]);
    int command = arguments[1].i;
    int id;
    VMArrayHeader *args;
    const void *data;

    if (object != 0) {
        id = FIELD(object, x1_effectIdName)->i;
        args = x1_JNI_objectFromRef(x1_slotRef(FIELD(object, x1_effectArgsName)), sizeof(VMArrayHeader));
        if (args == 0) {
            return;
        }
        data = args->length > 0 ? x1_script_ref(args->data, 1) : 0;
        x1_FX_call(command, id, data, args->length);
    }
}

/* Native Effect.disp(boolean): rewinds the peer effect and shows it when true, hides it otherwise. */
void x1_Java_xeno_Effect_disp__Z(JThread *thread, VMSlot *arguments, VMSlot *result) {
    SceneObject object;
    SchedulerState *peer = effectPeer(arguments, &object);

    if (peer != 0) {
        if (arguments[1].b != 0) {
            x1_sefRewindEffectCf(peer);
            peer->display = 1;
        } else {
            peer->display = 0;
        }
    }
}

void x1_Java_xeno_Effect_setScale__FFF(JThread *thread, VMSlot *arguments, VMSlot *result) {
    SceneObject object;
    SchedulerState *peer = effectPeer(arguments, &object);

    if (peer != 0) {
        peer->scale.x = arguments[1].f;
        peer->scale.y = arguments[2].f;
        peer->scale.z = arguments[3].f;
    }
}

/*
 * Native Effect.getScale(): copies the peer's scale into a shared Vector4f object and
 * returns it. A null object leaves the result slot alone.
 *
 * The vector was a static record of the original. Scripts read its fields, so the port
 * keeps it in the game's range: it is made on the first call and again after the script
 * memory was closed. Every call overwrites it.
 */
void x1_Java_xeno_Effect_getScale__(JThread *thread, VMSlot *arguments, VMSlot *result) {
    static SplineValueVector4f *scale;
    SceneObject object;
    SchedulerState *peer = effectPeer(arguments, &object);

    if (object != 0) {
        if (peer == 0) {
            result[0].i = 0;
            return;
        }
        if (scale == 0 || !x1_script_ptr_ok(scale, sizeof(SplineValueVector4f))) {
            scale = x1_script_record_alloc(sizeof(SplineValueVector4f), "x1 Effect.getScale vector");
            if (scale == 0) {
                result[0].i = 0;
                return;
            }
        }
        scale->class_ref = zref_from_ptr(x1_classJava_xeno_util_Vector4f->classPointer);
        scale->x = peer->scale.x;
        scale->y = peer->scale.y;
        scale->z = peer->scale.z;
        scale->w = peer->scale.w;
        x1_slotSetPtr(&result[0], scale);
    }
}

/* Native Effect.getTranslate(): copies the peer's position into the object's fields px, py and pz. */
void x1_Java_xeno_Effect_getTranslate__(JThread *thread, VMSlot *arguments, VMSlot *result) {
    SceneObject object;
    SchedulerState *peer = effectPeer(arguments, &object);

    if (peer != 0) {
        FIELD(object, x1_effectPositionXName)->f = peer->position.x;
        FIELD(object, x1_effectPositionYName)->f = peer->position.y;
        FIELD(object, x1_effectPositionZName)->f = peer->position.z;
    }
}

/* Native Effect.setTranslate(): copies the object's fields px, py and pz into the peer's position. */
void x1_Java_xeno_Effect_setTranslate__(JThread *thread, VMSlot *arguments, VMSlot *result) {
    SceneObject object;
    SchedulerState *peer = effectPeer(arguments, &object);

    if (peer != 0) {
        peer->position.x = FIELD(object, x1_effectPositionXName)->f;
        peer->position.y = FIELD(object, x1_effectPositionYName)->f;
        peer->position.z = FIELD(object, x1_effectPositionZName)->f;
    }
}

/* Native Effect.getRotate(): writes the peer's rotation to the object's fields rx, ry and rz in degrees. */
void x1_Java_xeno_Effect_getRotate__(JThread *thread, VMSlot *arguments, VMSlot *result) {
    SceneObject object;
    SchedulerState *peer = effectPeer(arguments, &object);
    float pi;

    if (peer != 0) {
        pi = EFFECT_PI;
        FIELD(object, x1_effectRotationXName)->f = (peer->rotation.x / pi) * 180.0f;
        FIELD(object, x1_effectRotationYName)->f = (peer->rotation.y / pi) * 180.0f;
        FIELD(object, x1_effectRotationZName)->f = (peer->rotation.z / pi) * 180.0f;
    }
}

/* Native Effect.setRotate(): reads the object's fields rx, ry and rz in degrees and stores radians in the peer's
 * rotation. */
void x1_Java_xeno_Effect_setRotate__(JThread *thread, VMSlot *arguments, VMSlot *result) {
    SceneObject object;
    SchedulerState *peer = effectPeer(arguments, &object);

    if (peer != 0) {
        peer->rotation.x = (FIELD(object, x1_effectRotationXName)->f / 180.0f) * EFFECT_PI;
        peer->rotation.y = (FIELD(object, x1_effectRotationYName)->f / 180.0f) * EFFECT_PI;
        peer->rotation.z = (FIELD(object, x1_effectRotationZName)->f / 180.0f) * EFFECT_PI;
    }
}

/* The actor that is the peer of the Chr object in a slot, null for a null object. */
static Actor *chrPeer(const VMSlot *slot) {
    SceneObject chr = x1_XTK_argObject(slot);

    return chr != 0 ? x1_XTK_peer(chr, x1_classJava_xeno_Chr, x1_effectPeerName) : 0;
}

/* The map unit that is the peer of the Unit object in a slot, null for a null object. */
static MapUnitRecord *unitPeer(const VMSlot *slot) {
    SceneObject unit = x1_XTK_argObject(slot);

    return unit != 0 ? x1_XTK_peer(unit, x1_classJava_xeno_Unit, x1_effectPeerName) : 0;
}

/* Native Effect.setCaster(Chr): sets the peer's caster to the Chr's actor. */
void x1_Java_xeno_Effect_setCaster__Lxeno_Chr_(JThread *thread, VMSlot *arguments, VMSlot *result) {
    SceneObject object;
    SchedulerState *peer = effectPeer(arguments, &object);

    if (peer != 0) {
        peer->caster = chrPeer(&arguments[1]);
    }
}

/* Native Effect.setTarget(Chr): sets the peer's target to the Chr's actor. */
void x1_Java_xeno_Effect_setTarget__Lxeno_Chr_(JThread *thread, VMSlot *arguments, VMSlot *result) {
    SceneObject object;
    SchedulerState *peer = effectPeer(arguments, &object);

    if (peer != 0) {
        peer->target = chrPeer(&arguments[1]);
    }
}

/*
 * Native Effect.setCaster(Unit): sets the peer's casterUnit and records the effect in the
 * unit's first effect word. The shared record of the unit declares that word as an integer,
 * so it gets the effect's reference (x1_script_peer_ref), which x1_script_peer turns back
 * into the effect.
 */
void x1_Java_xeno_Effect_setCaster__Lxeno_Unit_(JThread *thread, VMSlot *arguments, VMSlot *result) {
    SceneObject object;
    SchedulerState *peer = effectPeer(arguments, &object);
    MapUnitRecord *unit_peer;

    if (peer != 0) {
        unit_peer = unitPeer(&arguments[1]);
        if (unit_peer != 0) {
            peer->casterUnit = unit_peer;
            unit_peer->effectCf[0] = (int)x1_script_peer_ref(peer);
        }
    }
}

/* Native Effect.setTarget(Unit): sets the peer's targetUnit to the Unit's map unit. */
void x1_Java_xeno_Effect_setTarget__Lxeno_Unit_(JThread *thread, VMSlot *arguments, VMSlot *result) {
    SceneObject object;
    SchedulerState *peer = effectPeer(arguments, &object);
    MapUnitRecord *unit_peer;

    if (peer != 0) {
        unit_peer = unitPeer(&arguments[1]);
        if (unit_peer != 0) {
            peer->targetUnit = unit_peer;
        }
    }
}

/* Native Effect.setTransOffset(float, float, float): adds the three values to the peer's position. */
void x1_Java_xeno_Effect_setTransOffset__FFF(JThread *thread, VMSlot *arguments, VMSlot *result) {
    SceneObject object;
    SchedulerState *peer = effectPeer(arguments, &object);

    if (peer != 0) {
        peer->position.x = peer->position.x + arguments[1].f;
        peer->position.y = peer->position.y + arguments[2].f;
        peer->position.z = peer->position.z + arguments[3].f;
    }
}

/*
 * Native Effect.getForceLoop(): the force-loop bit of the peer's flags. As in the original
 * only the first byte of the result slot is written, and the other three keep what the slot
 * held as the first argument: the bytes of the object's reference.
 */
void x1_Java_xeno_Effect_getForceLoop__(JThread *thread, VMSlot *arguments, VMSlot *result) {
    SceneObject object;
    SchedulerState *peer = effectPeer(arguments, &object);

    if (peer != 0) {
        result[0].b = peer->flags & SEF_SCHED_FORCE_LOOP;
    }
}

void x1_Java_xeno_Effect_setForceLoop__Z(JThread *thread, VMSlot *arguments, VMSlot *result) {
    setPeerFlag(arguments, SEF_SCHED_FORCE_LOOP);
}

/* Native Effect.getClip(): the clip bit of the peer's flags, written like getForceLoop's result. */
void x1_Java_xeno_Effect_getClip__(JThread *thread, VMSlot *arguments, VMSlot *result) {
    SceneObject object;
    SchedulerState *peer = effectPeer(arguments, &object);

    if (peer != 0) {
        result[0].b = peer->flags & SEF_SCHED_CLIP;
    }
}

void x1_Java_xeno_Effect_setClip__Z(JThread *thread, VMSlot *arguments, VMSlot *result) {
    setPeerFlag(arguments, SEF_SCHED_CLIP);
}

void x1_Java_xeno_Effect_clearEffect__(JThread *thread, VMSlot *arguments, VMSlot *result) {
    SceneObject object;
    SchedulerState *peer = effectPeer(arguments, &object);

    if (peer != 0) {
        x1_sefClearEffectCf(peer);
    }
}

void x1_Java_xeno_Effect_setMotion__Z(JThread *thread, VMSlot *arguments, VMSlot *result) {
    setPeerFlag(arguments, SEF_SCHED_MOTION);
}

void x1_Java_xeno_Effect_noAttach__Z(JThread *thread, VMSlot *arguments, VMSlot *result) {
    setPeerFlag(arguments, SEF_SCHED_NO_ATTACH);
}
