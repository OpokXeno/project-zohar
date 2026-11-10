#ifndef INCLUDE_MAIN_JNT_H
#define INCLUDE_MAIN_JNT_H

#include "shared.h"
#include "main/fcv2.h"

typedef struct JntMatrix JntMatrix;

/*
 * One joint matrix, 0x40 bytes. The joint tables are read as 4x4 floats by the
 * motion code and as a flat float[16] by JC_face and the hair code. The record
 * has the 16-byte alignment of the vector library's matrices, which receive
 * its address.
 */
struct JntMatrix {
    union {
        Matrix4 elements;
        float flat[16];
    };
} __attribute__((aligned(16)));

typedef JntMatrix *JntMatrixBuffer;

typedef unsigned int JntMatrixSelect;

typedef struct JntHairIdSource {
    unsigned char unmodeled_00[4];
    unsigned short version;
    unsigned short channel_limit;
    unsigned short primary_id;                 /* 0x08 */
    unsigned short secondary_id;               /* 0x0A */
    unsigned short additional_primary_count;   /* 0x0C */
    unsigned short additional_secondary_count; /* 0x0E */
    /* +0x10: in version 2 and later, the byte size of the attribute block
     * that starts here (the channels follow it); version 1 files start their
     * channels at this offset. */
    int attribute_size;
} JntHairIdSource;

/* One link of the chain that is being collected between a chain root and its chain end. */
typedef struct JntChainSlot {
    struct FcvPackAttribute *attribute;
    Vector4 translation;
    Vector4 scale;
    Vector4 rotation;
} JntChainSlot;

typedef struct JntTransformRecord {
    Vector4 translation;
    Vector4 rotation;
} JntTransformRecord;

typedef struct JntProducer JntProducer;

typedef struct JntInterruptElement JntInterruptElement;

/*
 * The sampled values of one joint, kept between the sampling pass and the matrix pass.
 * interrupt_channel is the index, in the producer, of the consumer that runs before this
 * joint's matrix is built, or 0. attribute_data is the channel record of the curve set that
 * gave the values.
 */
struct JntInterruptElement {
    Vector4 scale;
    float rotation[3];
    unsigned char unmodeled_1c[4];
    Vector4 translation;
    unsigned short key;
    unsigned short interrupt_channel;
    void *attribute_data;
};

/* The number of joint elements the work area holds. The original kept the work area at the
 * start of a 16 KiB block and let the elements run to the block's end, which gave room for
 * 223 of them. The largest skeleton on the disc has 208 joints. */
#define JNT_ELEMENT_LIMIT 223

/*
 * The work area of the skeleton code. One skeleton is evaluated at a time, so there is one
 * work area. It is a runtime structure with real pointers: JNT_getWork returns it, and no
 * code may assume an offset inside it.
 *
 *   pack                 the cursor that walks the curve set, and the key of the skeleton
 *                        name the curve set was made for (pack.attribute_hash).
 *   current_index        the joint being sampled or built.
 *   flags                JNT_setFlags writes it and JNT_getFlags reads it. The motion step
 *                        sets it before a production and reads it afterwards.
 *   chain_slots          the links collected since the last chain root.
 *   chain_base_index     the joint of the last chain root. The hair code keeps its own
 *                        group base in the same variable (saved_index) and reads it as the
 *                        hair type code.
 *   transform_basis      the basis and origin of the chain. The hair code calls it
 *                        saved_matrix.
 *   matrix_buffer        the joint matrices being written, one per joint.
 *   interp_matrix        the previous pose and interpolation its weight (JNT_setInterpMatrix).
 *   static_value_records, value_records
 *                        the two record tables of JNT_setCurve, one record per joint.
 *   attribute_key        the key of the skeleton's own name.
 *   current_value        the hair tag of the skeleton.
 *   attribute_name       the skeleton's name. The hair code calls it hair_joint_name.
 *   animation_flags      the clock flags (JNT_animSetFlags).
 *   elements             the sampled values, one per joint. It points at element_storage.
 *   channel_start_index  the inherit channel (flag 0x8000), -1 until it is reached.
 */
struct JntWork {
    JntProducer *producer;
    FCV2Pack pack;
    struct JntHairIdSource *hair_id_source;
    int current_index;
    struct JntStaticChannel *channels;
    void *model;
    unsigned int flags;
    unsigned short channel_index;
    Vector4 root_translation;
    Vector4 root_rotation;
    Vector4 root_scale;
    Vector4 channel_translation;
    Vector4 channel_rotation;
    Vector4 channel_scale;
    JntChainSlot chain_slots[16];
    JntMatrixSelect matrix_select;
    unsigned short matrix_index;
    union {
        short chain_base_index;
        short saved_index;
        short hair_type_code;
    };
    union {
        Matrix4 transform_basis;
        JntMatrix saved_matrix;
    };
    JntMatrix root_matrix;
    JntMatrix interpolation_root;
    JntMatrix *matrix_buffer;
    JntMatrixBuffer interp_matrix;
    JntTransformRecord *static_value_records;
    JntTransformRecord *value_records;
    Matrix4 root_correction;
    unsigned int attribute_key;
    unsigned int attribute_difference;
    float current_frame;
    float interpolation;
    float chain_length;
    struct JntChannelTag *current_value;
    union {
        char *attribute_name;
        signed char *hair_joint_name;
    };
    unsigned int animation_flags;
    float clip_radius;
    JntInterruptElement *elements;
    int channel_start_index;
    struct Actor *owner;
    JntInterruptElement element_storage[JNT_ELEMENT_LIMIT];
};

typedef struct JntWork JntWork;

typedef struct JntStaticChannel JntStaticChannel;

/*
 * A consumer of a joint production. The argument is the one given to JNT_addConsumer: an
 * actor for the look-at consumers, an attachment for the attach consumers.
 */
typedef void *(*JntProductionConsumer)(JntWork *work, JntStaticChannel *channels, void *argument);

/*
 * The consumers a producer may name. A producer does not hold function addresses: it holds
 * indices into this table. The original stored the addresses and, before each call, checked
 * that the address was word aligned and inside the program's code. The check is now that
 * the index names a registered entry. Index 0 is "no consumer".
 */
#define JNT_CONSUMER_NONE 0
#define JNT_CONSUMER_TABLE_SIZE 32

/* Returns the index of a consumer, registering it when it is new. A null consumer, or a new
 * one when the table is full, gives JNT_CONSUMER_NONE. */
int x1_JNT_registerConsumer(JntProductionConsumer consumer);

/* Returns the consumer registered under an index, or null when the index names none. */
JntProductionConsumer x1_JNT_consumerAt(int index);

/*
 * The joint producer embedded in Actor (Actor.jointProducer, the only producer
 * JNT_initProducer is given). Its tail members are the actor's per-model caches that
 * JNT_initProducer resets: ACT_getAccessories caches JNT_getAccessories in
 * accessory_joints, ACT_getMoveElement caches JNT_getMoveElement in
 * move_element_id (-1 = not looked up yet).
 */
struct JntProducer {
    int count;
    int consumer_ids[8];
    int consumers[8];            /* indices of the consumer table, called by JNT_startProduction */
    void *consumer_arguments[8];
    int pending_output;          /* work->flags after a production; ACT_updateMotionSub tests 0x10/0x40 */
    struct ActorAccessoryJointTable *accessory_joints;
    int move_element_id;
    /* Entries in deferred_limits; JNT_startProduction clears it and the matrix
     * builders append the shape binding descriptors that follow a channel's
     * rotation-limit header, which ACT_modelDrawSub walks. */
    int deferred_count;
    struct ActorShapeBinding *deferred_limits[8];
};

typedef struct JntMoveResource {
    unsigned char unmodeled_00[0x10];
    int accessory_size;
} JntMoveResource;

typedef union JntRotationPayload {
    float values[3];
    int bits[3];
} JntRotationPayload;

struct JntStaticChannel {
    unsigned short type;                /* 0x00 */
    unsigned short interpolation_flags; /* 0x02 */
    int rotation_limits_offset;
    unsigned char unmodeled_08[6];
    unsigned short matrix_index; /* 0x0E */
    Vector4 translation;         /* 0x10 */
    JntRotationPayload rotate;   /* 0x20 */
    unsigned char unmodeled_2C[0x0C];
    float translation_direction; /* 0x38: sign selects the chain direction */
    unsigned char unmodeled_3c[4];
};

_Static_assert(sizeof(JntHairIdSource) == 0x14, "disc layout");
_Static_assert(sizeof(struct JntStaticChannel) == 0x40, "disc layout");

/* The hair tag of a skeleton (the payload of its type 5 attribute record). */
typedef struct JntChannelTag {
    int word_count; /* 0x00: the record's length in words, never 0 on the disc */
    int tag;        /* 0x04 */
} JntChannelTag;

/* Returns the work area. */
JntWork *x1_JNT_getWork(void);

int x1_JNT_addConsumer(JntProducer *producer, int consumer_id, JntProductionConsumer consumer, void *argument);

JntStaticChannel *x1_JNT_resetMatrix(JntWork *work, JntStaticChannel *channel);

/* Functions and data used by other translation units. */
void x1_JNT_animSetFlags(int anim_flags);
void x1_JNT_initProducer(JntProducer *producer);
void *x1_JNT_getRootElement(void *joint);
void x1_JNT_setFlags(int flags);
void x1_JNT_setClipR(float clip_radius);
void x1_JNT_setCurve(void *static_value_records, void *value_records);
void *x1_JNT_getElement(void *elements, int index);
void *x1_JNT_nextElement(void *element);

#endif /* INCLUDE_MAIN_JNT_H */
