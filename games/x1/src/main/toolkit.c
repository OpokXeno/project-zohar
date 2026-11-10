#include "common.h"
#include "shared.h"
#include "main/jni.h"
#include "main/toolkit.h"
#include "toolkit.h"
#include "main/init_vm.h"
#include "main/near_dir.h"

/*
 * The natives of xeno/util/Toolkit. Every native receives the calling script thread, the
 * argument slots and the result slot (include/main/jni.h). These are static methods, so the
 * parameters start at arguments[0].
 *
 * Toolkit.getPeer makes the engine record behind a script object, the object's peer. The
 * records are the engine's own: an actor, a map unit, an effect, the stage record. The
 * "peer" field of the object gets the record's reference when the record lies in the game's
 * range and a peer handle when it does not (x1_script_mem.h), and the natives of the classes
 * turn the field back into the record with x1_script_peer.
 *
 * The original used a null peer, a null object and a null script thread without a test.
 * Each place where the port does not is marked.
 */

/*
 * The "algorithm" field of xeno.Unit/xeno.Chr: its 0xF00 nibble selects
 * how the peer is positioned (0: the position fields of the object. Chr: nonzero is an
 * NPC that follows its own motion).
 */
#define TOOLKIT_ALGORITHM_MASK 0xF00
#define TOOLKIT_ALGORITHM_PART_POSITION 0x100  /* position of the map model part */
#define TOOLKIT_ALGORITHM_PART_TRANSFORM 0x300 /* full part transform and pivot */

/* JNI_createThread sizes of the peers' script threads: call frames and stack slots. */
#define TOOLKIT_PEER_THREAD_FRAMES 4
#define TOOLKIT_STAGE_THREAD_FRAMES 8
#define TOOLKIT_PEER_THREAD_STACK_WORDS 48

/* Bytes of a file name that Toolkit.loadResource(String) hands to the volume. */
#define TOOLKIT_FILE_NAME_SIZE 256

/* Offset of the group halfword in a unit's sequence entry, whose shared record
 * (UnitSequenceEntry, main/exm_2.h) keeps it in an unnamed span. */
#define TOOLKIT_SEQUENCE_GROUP_SPAN unmodeled_10

/* Partial view of the map model's data, which is a file: the offset of its table of part
 * transforms. */
typedef struct ToolkitMapModel {
    unsigned char unmodeled_00[0x50];
    unsigned int part_transform_offset;
} ToolkitMapModel;

/* The map display record that the game loop state refers to (+0x54 of the original) and the
 * address of the map's model in it (+0x04). */
typedef struct ToolkitMapDisplay {
    unsigned char unmodeled_00[4];
    ToolkitMapModel *model;
} ToolkitMapDisplay;

/*
 * The game loop state as far as getPeer_Unit reads it. The record holds pointers, so its
 * members do not lie at the offsets of the original. The view places them the way the
 * script host's view does (ScriptGameLoopState, src/main/script.h, and StageGameLoopState,
 * src/main/stage_2.h): the members of the original in their order, each pointer with the
 * size of a pointer.
 */
typedef struct ToolkitGameLoopState {
    unsigned char unmodeled_00[4];
    void *main_actor;     /* +0x04 */
    void *task_scheduler; /* +0x08 */
    unsigned char unmodeled_0c[0x54 - 0x0c];
    ToolkitMapDisplay *map_display; /* +0x54 */
} ToolkitGameLoopState;

extern ToolkitGameLoopState x1_GameLoopState;

static void *getPeer_Unit(SceneObject java_unit);
static void *getPeer_Effect(SceneObject java_effect);
static void *getPeer_Stage(SceneObject java_stage);

/* Field names of the script classes that the peer functions look up. */
const char x1_unit_field_algorithm[16] = "algorithm";

const char x1_unit_field_id[8] = "id";

const char x1_unit_field_px[8] = "px";

const char x1_unit_field_py[8] = "py";

const char x1_unit_field_pz[8] = "pz";

const char x1_unit_field_rx[8] = "rx";

const char x1_unit_field_ry[8] = "ry";

const char x1_unit_field_rz[8] = "rz";

const char x1_unit_field_peer[8] = "peer";

const char x1_lightPeerClassName[8] = "light";

#define FIELD(object, clazz, name) x1_XTK_field((object), (clazz), (name))

/* Reports a native that found no peer or no engine record where the original used a null
 * pointer. */
static void reportMissing(const char *what) {
    x1_script_fault("Toolkit: %s", what);
}

/* Writes the peer's position back into the unit object's px, py and pz fields. */
static inline void writeUnitPosition(SceneObject java_unit, JavaClass *unit_class, MapUnitRecord *peer) {
    FIELD(java_unit, unit_class, x1_unit_field_px)->f = peer->position.x;
    FIELD(java_unit, unit_class, x1_unit_field_py)->f = peer->position.y;
    FIELD(java_unit, unit_class, x1_unit_field_pz)->f = peer->position.z;
}

/* The table of part transforms of the current map's model, or null when no map is shown. */
static const Matrix4 *mapPartTransforms(void) {
    ToolkitMapDisplay *display = x1_GameLoopState.map_display;
    ToolkitMapModel *model;

    if (display == 0) {
        return 0;
    }
    model = display->model;
    if (model == 0) {
        return 0;
    }
    return (const Matrix4 *)((unsigned char *)model + model->part_transform_offset);
}

/*
 * Toolkit.getPeer(Object): makes the peer of a script object, chosen by its class (Chr,
 * Unit, Effect or Stage, the more specific Enepc and Uwamono first), and returns it. Returns
 * null for other classes.
 */
void x1_Java_xeno_util_Toolkit_getPeer__Ljava_lang_Object_(JThread *thread, VMSlot *arguments, VMSlot *result) {
    SceneObject object = x1_XTK_argObject(&arguments[0]);
    void *peer;

    /* The class tests of the original read the class word of a null object. */
    if (object == 0) {
        result[0].i = 0;
        return;
    }
    if (x1_JNI_isInstanceOf(object, x1_classJava_xeno_Chr) == 1) {
        if (x1_JNI_isInstanceOf(object, x1_classJava_xeno_Enepc) == 1)
            peer = x1_getPeer_Enepc(object);
        else
            peer = x1_getPeer_Chr(object);
    } else if (x1_JNI_isInstanceOf(object, x1_classJava_xeno_Unit) == 1) {
        if (x1_JNI_isInstanceOf(object, x1_classJava_xeno_Uwamono) == 1)
            peer = x1_getPeer_Uwamono(object);
        else
            peer = getPeer_Unit(object);
    } else if (x1_JNI_isInstanceOf(object, x1_classJava_xeno_Effect) == 1) {
        peer = getPeer_Effect(object);
    } else if (x1_JNI_isInstanceOf(object, x1_classJava_xeno_Stage) == 1) {
        peer = getPeer_Stage(object);
    } else {
        peer = 0;
    }
    x1_slotSetRef(&result[0], x1_script_peer_ref(peer));
}

/* Gives a peer its script thread: a thread of the kind whose object is the script object. */
static void createPeerThread(int kind, int frames, SceneObject java_object) {
    JThread *thread = x1_JNI_createThread(kind, frames, TOOLKIT_PEER_THREAD_STACK_WORDS);

    /* The original stored the object in a null thread when the script heap was full. */
    if (thread != 0) {
        thread->object = java_object;
    }
}

/*
 * Creates the map-unit peer for a xeno.Unit object and links the two. Rotations
 * are converted from degrees to radians.
 */
static void *getPeer_Unit(SceneObject java_unit) {
    JavaClass *unit_class;
    MapUnitRecord *peer;
    UnitSequenceEntry *sequence;
    const Matrix4 *table;
    unsigned short group;
    int unit_id;
    int algorithm;

    unit_class = x1_classJava_xeno_Unit;
    unit_id = FIELD(java_unit, unit_class, x1_unit_field_id)->i;
    algorithm = FIELD(java_unit, unit_class, x1_unit_field_algorithm)->i;

    peer = x1_MAP_createUnitPeer(-1, unit_id);
    if (peer == 0) {
        reportMissing("no map unit for a Unit object");
        FIELD(java_unit, unit_class, x1_unit_field_peer)->i = 0;
        return 0;
    }
    sequence = &x1_unitSequence[peer->slot];
    group = x1_XTK_peerGroup[1];
    memcpy(sequence->TOOLKIT_SEQUENCE_GROUP_SPAN, &group, sizeof(group));
    createPeerThread(JTHREAD_KIND_UNIT, TOOLKIT_PEER_THREAD_FRAMES, java_unit);
    /* The word at +0xd0 of the unit, which the shared record calls its sequence. */
    peer->sequence = java_unit;

    /* Part transform and part position read the map part table. Other algorithms use the px, py and pz fields. */
    switch (algorithm & TOOLKIT_ALGORITHM_MASK) {
    case TOOLKIT_ALGORITHM_PART_TRANSFORM:
        table = mapPartTransforms();
        if (table != 0) {
            memcpy(peer->matrix, table[peer->serial], sizeof(Matrix4));
            sequence->pivot_x = peer->matrix[3][0];
            sequence->pivot_y = peer->matrix[3][1];
            sequence->pivot_z = peer->matrix[3][2];
        }
        writeUnitPosition(java_unit, unit_class, peer);
        break;
    case TOOLKIT_ALGORITHM_PART_POSITION:
        table = mapPartTransforms();
        if (table != 0) {
            peer->position.x = table[peer->serial][3][0];
            peer->position.y = table[peer->serial][3][1];
            peer->position.z = table[peer->serial][3][2];
        }
        writeUnitPosition(java_unit, unit_class, peer);
        break;
    case 0:
    default:
        peer->position.x = FIELD(java_unit, unit_class, x1_unit_field_px)->f;
        peer->position.y = FIELD(java_unit, unit_class, x1_unit_field_py)->f;
        peer->position.z = FIELD(java_unit, unit_class, x1_unit_field_pz)->f;
        break;
    }

    peer->rotation.x = FIELD(java_unit, unit_class, x1_unit_field_rx)->f;
    peer->rotation.y = FIELD(java_unit, unit_class, x1_unit_field_ry)->f;
    peer->rotation.z = FIELD(java_unit, unit_class, x1_unit_field_rz)->f;
    x1_XTK_setPeer(java_unit, unit_class, x1_unit_field_peer, peer);

    peer->rotation.x = peer->rotation.x / 180.0f * 3.1415927f;
    peer->rotation.y = peer->rotation.y / 180.0f * 3.1415927f;
    peer->rotation.z = peer->rotation.z / 180.0f * 3.1415927f;
    return peer;
}

/* Copies the position and Euler rotation fields of a Chr object into its actor. */
static void importActorTransform(SceneObject java_character, Actor *peer) {
    JavaClass *character_class = x1_classJava_xeno_Chr;

    peer->position.x = FIELD(java_character, character_class, x1_unit_field_px)->f;
    peer->position.y = FIELD(java_character, character_class, x1_unit_field_py)->f;
    peer->position.z = FIELD(java_character, character_class, x1_unit_field_pz)->f;
    peer->rotation.x = FIELD(java_character, character_class, x1_unit_field_rx)->f;
    peer->rotation.y = FIELD(java_character, character_class, x1_unit_field_ry)->f;
    peer->rotation.z = FIELD(java_character, character_class, x1_unit_field_rz)->f;
}

/*
 * Makes the xeno.Light object of a character, stores it in the character's "light" field
 * and points its peer at the actor's own light record. The light record is part of the
 * actor, so the field gets a peer handle.
 */
static void attachActorLight(SceneObject java_character, Actor *peer) {
    SceneObject light_object = x1_newObject(x1_classJava_xeno_Light);

    x1_slotSetPtr(FIELD(java_character, x1_classJava_xeno_Chr, x1_lightPeerClassName), light_object);
    /* The original wrote the peer of a null object when the script heap was full. */
    if (light_object != 0) {
        x1_XTK_setPeer(light_object, x1_classJava_xeno_Light, x1_unit_field_peer, &peer->light);
    }
}

/*
 * Creates the enemy actor peer for a xeno.Chr object, copies its position and
 * rotation (converted from degrees to radians), and attaches a Light peer.
 */
void *x1_getPeer_Enepc(SceneObject java_character) {
    JavaClass *character_class;
    Actor *peer;
    int enemy_id;

    character_class = x1_classJava_xeno_Chr;
    enemy_id = FIELD(java_character, character_class, x1_unit_field_id)->i;

    peer = x1_ACT_createEnemy(-1, enemy_id);
    if (peer == 0) {
        reportMissing("no actor for an Enepc object");
        FIELD(java_character, character_class, x1_unit_field_peer)->i = 0;
        return 0;
    }
    x1_ACT_initMotion(peer);
    createPeerThread(JTHREAD_KIND_CHR, TOOLKIT_PEER_THREAD_FRAMES, java_character);
    peer->java_object = java_character;

    importActorTransform(java_character, peer);
    x1_XTK_setPeer(java_character, character_class, x1_unit_field_peer, peer);

    peer->rotation.x = peer->rotation.x / 180.0f * 3.1415927f;
    peer->rotation.y = peer->rotation.y / 180.0f * 3.1415927f;
    peer->rotation.z = peer->rotation.z / 180.0f * 3.1415927f;

    attachActorLight(java_character, peer);
    return peer;
}

/*
 * Creates the Uwamono peer for a xeno.Unit object: reads its id, creates a script
 * thread for it, copies its position and rotation fields (rotations converted
 * from degrees to radians) and stores the peer in the object's peer field.
 */
void *x1_getPeer_Uwamono(SceneObject java_unit) {
    MapUnitRecord *peer;
    JavaClass *unit_class = x1_classJava_xeno_Unit;
    int unit_id;

    unit_id = FIELD(java_unit, unit_class, x1_unit_field_id)->i;
    peer = x1_Unit_CreateUwamono(-1, unit_id);
    if (peer == 0) {
        reportMissing("no map unit for an Uwamono object");
        FIELD(java_unit, unit_class, x1_unit_field_peer)->i = 0;
        return 0;
    }
    createPeerThread(JTHREAD_KIND_UNIT, TOOLKIT_PEER_THREAD_FRAMES, java_unit);
    /* The word at +0xd0 of the unit, which the shared record calls its sequence. */
    peer->sequence = java_unit;

    peer->position.x = FIELD(java_unit, unit_class, x1_unit_field_px)->f;
    peer->position.y = FIELD(java_unit, unit_class, x1_unit_field_py)->f;
    peer->position.z = FIELD(java_unit, unit_class, x1_unit_field_pz)->f;
    peer->rotation.x = FIELD(java_unit, unit_class, x1_unit_field_rx)->f;
    peer->rotation.y = FIELD(java_unit, unit_class, x1_unit_field_ry)->f;
    peer->rotation.z = FIELD(java_unit, unit_class, x1_unit_field_rz)->f;
    peer->rotation.x = peer->rotation.x / 180.0f * 3.141592741f;
    peer->rotation.y = peer->rotation.y / 180.0f * 3.141592741f;
    peer->rotation.z = peer->rotation.z / 180.0f * 3.141592741f;
    x1_XTK_setPeer(java_unit, unit_class, x1_unit_field_peer, peer);
    return peer;
}

/*
 * Creates the actor peer for a xeno.Chr object and copies its transform fields
 * (rotations converted from degrees to radians). A nonzero algorithm field makes
 * the peer an NPC updated by ACT_updateNPC. Also attaches a Light peer.
 */
void *x1_getPeer_Chr(SceneObject java_character) {
    JavaClass *character_class;
    Actor *peer;
    int character_id;
    int algorithm;
    ActSequenceEntry *sequence;
    float half_turn;
    float rotation_x;

    character_class = x1_classJava_xeno_Chr;
    character_id = FIELD(java_character, character_class, x1_unit_field_id)->i;
    algorithm = FIELD(java_character, character_class, x1_unit_field_algorithm)->i;

    peer = x1_ACT_createChr(-1, character_id);
    if (peer == 0) {
        reportMissing("no actor for a Chr object");
        FIELD(java_character, character_class, x1_unit_field_peer)->i = 0;
        return 0;
    }
    x1_ACT_initMotion(peer);
    createPeerThread(JTHREAD_KIND_CHR, TOOLKIT_PEER_THREAD_FRAMES, java_character);
    peer->java_object = java_character;

    importActorTransform(java_character, peer);
    x1_XTK_setPeer(java_character, character_class, x1_unit_field_peer, peer);

    rotation_x = peer->rotation.x;
    half_turn = 180.0f;
    peer->rotation.x = rotation_x / half_turn * 3.1415927f;
    peer->rotation.y = peer->rotation.y / half_turn * 3.1415927f;
    peer->rotation.z = peer->rotation.z / half_turn * 3.1415927f;

    if ((algorithm & TOOLKIT_ALGORITHM_MASK) != 0) {
        peer->update = x1_ACT_updateNPC;
        sequence = &x1_actSequence[peer->number];
        sequence->anchor.x = peer->position.x;
        sequence->anchor.y = peer->position.y;
        sequence->anchor.z = peer->position.z;
    }

    attachActorLight(java_character, peer);
    return peer;
}

/*
 * Creates the effect peer for a xeno.Effect object at its position and Y
 * orientation. Loads the effect data for its id first. Clears the object's peer
 * field and returns 0 when creation fails.
 */
static void *getPeer_Effect(SceneObject java_effect) {
    JavaClass *effect_class;
    SchedulerState *peer;
    _Alignas(16) Vector4 position;
    _Alignas(16) Vector4 orientation;
    int effect_id;

    effect_class = x1_classJava_xeno_Effect;
    effect_id = FIELD(java_effect, effect_class, x1_unit_field_id)->i;
    x1_sefLoadEffectCf(0, effect_id);
    position.x = FIELD(java_effect, effect_class, x1_unit_field_px)->f;
    position.y = FIELD(java_effect, effect_class, x1_unit_field_py)->f;
    position.z = FIELD(java_effect, effect_class, x1_unit_field_pz)->f;

    orientation.x = 0.0f;
    orientation.z = 0.0f;
    orientation.y = FIELD(java_effect, effect_class, x1_unit_field_ry)->f;
    peer = x1_sefCreateEffectCf(effect_id, &position, &orientation);

    if (peer == 0) {
        FIELD(java_effect, effect_class, x1_unit_field_peer)->i = 0;
        return 0;
    }

    peer->savedActive = java_effect;
    x1_XTK_setPeer(java_effect, effect_class, x1_unit_field_peer, peer);
    return peer;
}

/*
 * Creates the stage peer for a xeno.Stage object, using its short id field. Returns 0 when
 * the object is not a Stage. The stage's script thread gets the Stage object as its object,
 * and the peer record refers to the object too (the two stores at 0x002f9ba8 and 0x002f9bb0
 * of the original write the same object).
 */
static void *getPeer_Stage(SceneObject java_stage) {
    JavaClass *stage_class;
    StagePeerRecord *peer;

    stage_class = x1_classJava_xeno_Stage;
    if (!x1_JNI_isInstanceOf(java_stage, stage_class))
        return 0;

    peer = x1_STAGE_create(FIELD(java_stage, stage_class, x1_unit_field_id)->c);
    if (peer == 0) {
        reportMissing("no stage record for a Stage object");
        FIELD(java_stage, stage_class, x1_unit_field_peer)->i = 0;
        return 0;
    }
    createPeerThread(JTHREAD_KIND_STAGE, TOOLKIT_STAGE_THREAD_FRAMES, java_stage);
    peer->stage = zref_from_ptr(java_stage);

    x1_XTK_setPeer(java_stage, stage_class, x1_unit_field_peer, peer);
    return peer;
}

/* Empty native. */
void x1_Java_xeno_util_Toolkit_call__Ljava_lang_Object_Ljava_lang_String_(JThread *thread, VMSlot *arguments,
                                                                          VMSlot *result) {}

/*
 * Toolkit.loadResource(Object, int): loads resource id for a Chr or a Unit. A Chr gets its
 * model resource and its motions, with the toolkit's current resource id as the motion
 * bank. A Unit without algorithm bits gets its map unit resource. The original returned the
 * engine's result in a register that the machine does not read: the method has no result.
 */
void x1_Java_xeno_util_Toolkit_loadResource__Ljava_lang_Object_I(JThread *thread, VMSlot *arguments,
                                                                 VMSlot *result) {
    Actor *chr_peer;
    MapUnitRecord *unit_peer;
    SceneObject object = x1_XTK_argObject(&arguments[0]);
    int id = arguments[1].i;
    int resource_id;

    resource_id = x1_XTK_getResourceID();
    if (object == 0) {
        return;
    }

    if (x1_JNI_isInstanceOf(object, x1_classJava_xeno_Chr)) {
        chr_peer = x1_XTK_peer(object, x1_classJava_xeno_Chr, x1_unit_field_peer);
        if (chr_peer == 0) {
            reportMissing("loadResource for a Chr object without a peer");
            return;
        }
        x1_ACT_loadResource(chr_peer, id);
        x1_ACT_loadMotion(chr_peer, id, resource_id);
        return;
    }

    if (x1_JNI_isInstanceOf(object, x1_classJava_xeno_Unit) != 0) {
        unit_peer = x1_XTK_peer(object, x1_classJava_xeno_Unit, x1_unit_field_peer);
        if ((FIELD(object, x1_classJava_xeno_Unit, x1_unit_field_algorithm)->i & TOOLKIT_ALGORITHM_MASK) == 0) {
            if (unit_peer == 0) {
                reportMissing("loadResource for a Unit object without a peer");
                return;
            }
            x1_MAP_loadUnitResource(unit_peer, id);
        }
    }
}

/*
 * Toolkit.loadResource(String): returns the data of the named file of the current script
 * volume as an object, null when the volume has no such file. The volume takes the name as
 * a C string, so it gets a copy that ends with a NUL.
 */
void x1_Java_xeno_util_Toolkit_loadResource__Ljava_lang_String_(JThread *thread, VMSlot *arguments,
                                                                VMSlot *result) {
    char name[TOOLKIT_FILE_NAME_SIZE];

    /* The original read the text of a null string. */
    if (x1_JNI_getStringUTF(x1_slotRef(&arguments[0]), name, sizeof(name)) < 0) {
        result[0].i = 0;
        return;
    }
    result[0].i = x1_XTK_findFile(name);
}

/*
 * Toolkit.loadResource(Object, Object, int): stores a resource (the object that
 * loadResource(String) returned) in the peer of a Chr or a Unit, at the slot given by the
 * int.
 *
 * An actor keeps addresses in its resource slots. A map unit keeps the address of its first
 * resource (+0xd4) and, in the two words behind it (+0xd8, +0xdc), which the shared record
 * declares as integers, the references of the other two.
 *
 * A negative slot made the original write in front of the slots. Here it is ignored.
 */
void x1_Java_xeno_util_Toolkit_loadResource__Ljava_lang_Object_Ljava_lang_Object_I(JThread *thread,
                                                                                   VMSlot *arguments,
                                                                                   VMSlot *result) {
    Actor *character_peer;
    MapUnitRecord *unit_peer;
    SceneObject java_object = x1_XTK_argObject(&arguments[0]);
    zref resource_value = x1_slotRef(&arguments[1]);
    int resource_index = arguments[2].i;

    if (java_object == 0 || resource_index < 0) {
        return;
    }
    if (x1_JNI_isInstanceOf(java_object, x1_classJava_xeno_Chr) != 0) {
        character_peer = x1_XTK_peer(java_object, x1_classJava_xeno_Chr, x1_unit_field_peer);
        if (character_peer == 0) {
            reportMissing("loadResource for a Chr object without a peer");
            return;
        }
        if (resource_index < ACTOR_RESOURCE_COUNT)
            ACTOR_RESOURCES(character_peer)[resource_index] = x1_script_peer(resource_value);
    } else if (x1_JNI_isInstanceOf(java_object, x1_classJava_xeno_Unit) != 0) {
        unit_peer = x1_XTK_peer(java_object, x1_classJava_xeno_Unit, x1_unit_field_peer);
        if (unit_peer == 0) {
            reportMissing("loadResource for a Unit object without a peer");
            return;
        }

        if (resource_index == 0) {
            unit_peer->resourceModel = x1_script_peer(resource_value);
            return;
        }
        --resource_index;
        if (resource_index < 2)
            unit_peer->cleared_d8[resource_index] = (int)resource_value;
    }
}

/*
 * Toolkit.loadResource(Object, int, int): loads resources for a Chr or a Unit. A Chr gets
 * its model resource from the first id and its motions from the second, with motion bank 3.
 * For a Unit without algorithm bits the map unit resource is loaded, then the file of
 * resource type 2 whose id is the second int plus 0x03000000, whose reference is kept in
 * the word at +0xdc of the unit.
 */
void x1_Java_xeno_util_Toolkit_loadResource__Ljava_lang_Object_II(JThread *thread, VMSlot *arguments,
                                                                  VMSlot *result) {
    Actor *chr_peer;
    MapUnitRecord *unit_peer;
    SceneObject object = x1_XTK_argObject(&arguments[0]);
    int id = arguments[1].i;
    int resource_id = arguments[2].i;

    x1_XTK_getResourceID();
    if (object == 0) {
        return;
    }

    if (x1_JNI_isInstanceOf(object, x1_classJava_xeno_Chr)) {
        chr_peer = x1_XTK_peer(object, x1_classJava_xeno_Chr, x1_unit_field_peer);
        if (chr_peer == 0) {
            reportMissing("loadResource for a Chr object without a peer");
            return;
        }
        x1_ACT_loadResource(chr_peer, id);
        x1_ACT_loadMotion(chr_peer, resource_id, 3);
        return;
    }

    if (x1_JNI_isInstanceOf(object, x1_classJava_xeno_Unit) != 0) {
        unit_peer = x1_XTK_peer(object, x1_classJava_xeno_Unit, x1_unit_field_peer);
        if ((FIELD(object, x1_classJava_xeno_Unit, x1_unit_field_algorithm)->i & TOOLKIT_ALGORITHM_MASK) == 0) {
            if (unit_peer == 0) {
                reportMissing("loadResource for a Unit object without a peer");
                return;
            }
            x1_MAP_loadUnitResource(unit_peer, id);
            unit_peer->cleared_d8[1] = (int)x1_script_peer_ref(x1_RES_loadFile(-1, 2, resource_id + 0x03000000, 0));
        }
    }
}

/* Toolkit.peerSetGroup(int, int): stores the low halfword of the value in the peer group
 * table at the index, which wraps at the table's four entries. */
void x1_Java_xeno_util_Toolkit_peerSetGroup__II(JThread *thread, VMSlot *arguments, VMSlot *result) {
    x1_XTK_peerGroup[arguments[0].i & (XTK_PEER_GROUP_COUNT - 1)] = (unsigned short)arguments[1].i;
}
