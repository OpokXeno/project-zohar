#ifndef INCLUDE_MAIN_SEF_H
#define INCLUDE_MAIN_SEF_H

#include <stddef.h>

#include "shared.h"

/* Effects per scheduler, and line-data slots per effect. */
#define SEF_EFFECT_COUNT 32

/* SchedulerState.flags bits set from Effect.setClip/setForceLoop/setMotion/noAttach. */
#define SEF_SCHED_CLIP 0x10
#define SEF_SCHED_FORCE_LOOP 0x20
#define SEF_SCHED_MOTION 0x80
#define SEF_SCHED_NO_ATTACH 0x400
#define SEF_EFFECT_LINE_COUNT 32

/* The effect request block sefCreateEffect hands to the script creator. A runtime record
 * with real pointers. ScriptTaskParameters (main/sc_get.h) is the same record member for
 * member. */
typedef struct SefEffectRequest {
    struct Actor *source;
    struct Actor *target;
    struct MapUnitRecord *parent;
    short size;
    short size_copy;
    short character_id;
    unsigned short character_id_copy;
    short effect_no;
    short special;
    unsigned char reaction_mask;
    unsigned char reaction_mask_high;
    unsigned short flags;
    unsigned short reactionGate; /* bit 0 gates sefCreateReactionEffect's reaction effects */
    unsigned short initFlags;
    int param;
} SefEffectRequest;

/*
 * The binding of a scheduler to the effect script that started it. state is the
 * scheduler's frame counter, script_id and task_id name the script record and its task
 * (-1 for a scheduler without a script), link_id is the frame the scheduler restarts at
 * when all its slots have ended (-1 for none).
 */
typedef struct ScriptBinding {
    short state;
    short script_id;
    short task_id;
    short link_id;
} ScriptBinding;

/* ---- Records of the effect script table. Disc layout: 16-bit words, never written. ---- */

/* A key of a scalar track. The track reaches value at frame. A frame of 1024 ends the list. */
typedef struct SefKey3 {
    short frame;
    short value;
    short jump; /* 0 or more: the track goes back to the key with this index */
} SefKey3;

/* A key of a vector track. */
typedef struct SefKey5 {
    short end_frame;
    short vector[3];
    short jump;
} SefKey5;

/* A vector track behind four words: a point code or mode and three random ranges
 * (tracks G0, G2, G4, G6 and L3), or three random ranges and a flag (L2). */
typedef struct SefTrack5 {
    short head[4];
    SefKey5 keys[1];
} SefTrack5;

/* A vector track behind two words: the shape of a volume and an unused word (G1, G3). */
typedef struct SefVolumeTrack {
    short shape;
    short unused;
    SefKey5 keys[1];
} SefVolumeTrack;

/* A scalar track behind two words: a random range (G5) or a blend mode (L5), and an
 * unused word. */
typedef struct SefTrack3 {
    short head[2];
    SefKey3 keys[1];
} SefTrack3;

/* A record of the image list of a line (G9). An image_id of 0 or less ends the list. */
typedef struct SefAnimRecord {
    short time; /* frames the image is shown, 1024 holds it */
    short image_id;
    short alt_image_id; /* the colour table of an image, the texture set of a model */
    signed char jump;   /* -1 next record, 0 or more that record, -2 stop */
    signed char flag;
} SefAnimRecord;

/* A command of an effect slot: starts one line. A start_time of 1024 ends the list. */
typedef struct SefEffectCommand {
    short start_time;
    short frame;                /* end frame of the line */
    unsigned short data_offset; /* the line header, a word index into the script table */
    short link_index;           /* the parent line's command, or -1 */
    short count;
    short flags;
} SefEffectCommand;

/* A descriptor of a scheduler record: fills one effect slot. A negative category ends
 * the list. */
typedef struct SefEffectDescriptor {
    short category;
    unsigned short script_offset; /* the command list, a word index into the script table */
    short setting;
} SefEffectDescriptor;

/* The header of a line: the word indexes of its global and local track tables, then the
 * gravity, collision and height inputs. A sixth word follows in the files, always 0. */
typedef struct SefLineScriptHeader {
    unsigned short table_indices[2];
    short gravity;
    short collision;
    short height;
} SefLineScriptHeader;

_Static_assert(sizeof(SefKey3) == 6 && sizeof(SefKey5) == 10, "disc layout of effect keys");
_Static_assert(sizeof(SefTrack5) == 18 && sizeof(SefVolumeTrack) == 14 && sizeof(SefTrack3) == 10,
               "disc layout of effect tracks");
_Static_assert(sizeof(SefAnimRecord) == 8 && sizeof(SefEffectCommand) == 12 && sizeof(SefEffectDescriptor) == 6 &&
                   sizeof(SefLineScriptHeader) == 10,
               "disc layout of effect script records");

/* ---- Runtime records. They hold real pointers and no code may rely on their offsets. ---- */

/*
 * An item of the image mapper's lists, as svGetImageListItem returns it. A runtime record
 * of sv_get_image_item.c, repeated here member for member (as in sc_wait_parse_script.h)
 * until that file exports its type. data is the address of the chunk's data inside the
 * loaded effect file.
 */
typedef struct SefImageItem {
    const void *data;
    unsigned char unmodeled_04[4];
    int used;
    short resource_kind;
    unsigned short type_flags;
    unsigned char unmodeled_10[2];
    unsigned short base_pointer;
    unsigned short format; /* bits per pixel */
    unsigned short buffer_width;
    unsigned short width;
    unsigned short height;
    unsigned short width_log2;
    unsigned short height_log2;
    const char *name;
} SefImageItem;

/* The place of a track: the index of its current key and the frame counter. */
typedef struct SefProgressCursor {
    int key_index;
    int frame;
} SefProgressCursor;

typedef union SefIntFloatVector {
    int ints[4];
    Vector4 floats;
} SefIntFloatVector;

/* The state of a vector track: the place, then the value it has on this frame. */
typedef struct SefProgressState {
    SefProgressCursor x1_cursor;
    int value;
    int unused;
    SefIntFloatVector vector;
} SefProgressState;

typedef struct SefFloatProgressState {
    SefProgressCursor x1_cursor;
    float value;
} SefFloatProgressState;

typedef struct SefIntegerProgressState {
    SefProgressCursor x1_cursor;
    int value;
} SefIntegerProgressState;

/*
 * One image of a line's image list, ready for drawing. The original kept the addresses of
 * the image and colour table data and the value of the graphics chip's texture selection
 * register that names them in video memory. The port keeps the two mapper items, from
 * which the drawing code selects its resident texture.
 */
typedef struct SefAnimBlock {
    const SefImageItem *image;   /* an image or a model */
    const SefImageItem *palette; /* the colour table of an image, the texture set of a model */
    float halfWidth;             /* width of the image times 0.005 */
    float halfHeight;
    short renderType; /* the resource kind of the image: 4 a sprite, 6 a model */
    short totalTime;  /* the frame at which this image ends, 1024 for never */
    int firstFlag;
} SefAnimBlock;

#define SEF_LINE_IMAGE_COUNT 32
#define SEF_LINE_PARTICLE_COUNT 0x100

/* The ten global tracks of a line (G0 to G9 of formats/effects.md) as places in the script
 * table. Only light may be null in the shipped data. */
typedef struct SefLineGlobalKeys {
    const SefTrack5 *position;          /* G0: point code, random origin ranges, offset in tenths */
    const SefVolumeTrack *startVolume;  /* G1 */
    const SefTrack5 *target;            /* G2: where the particles move to, same form as G0 */
    const SefVolumeTrack *targetVolume; /* G3 */
    const SefTrack5 *direction;         /* G4: mode, then the particle direction */
    const SefTrack3 *speed;             /* G5: random range, then the speed in hundredths */
    const SefKey3 *emitCount;           /* G7: particles per emission */
    const SefKey3 *emitInterval;        /* G8: frames between emissions */
    const SefAnimRecord *images;        /* G9 */
    const SefTrack5 *light;             /* G6: position of the line's light */
} SefLineGlobalKeys;

/*
 * A line: an emitter of particles. sefGetLineAdr returns one. Bit 1 of line_flags marks a
 * line in use, bit 0x400 a line whose particles keep their own placement matrix.
 */
typedef struct SefLineData {
    /* The local tracks, which every particle of the line runs on its own (L2 to L8). */
    const SefTrack5 *scaleKeys;    /* L2: random ranges and the uniform flag, scale in 1/64 */
    const SefTrack5 *rotationKeys; /* L3: mode, random ranges, rotation in degrees */
    const SefKey5 *colorKeys;      /* L4 */
    const SefTrack3 *alphaKeys;    /* L5: blend mode, then alpha */
    const SefKey3 *moveKeys;       /* L7: the value passed to sefMoveParticle */
    const SefKey5 *sizeKeys;       /* L6 */
    const SefKey5 *lightKeys;      /* L8: colour of the point light, the negative range in jump */
    unsigned short particleLife;       /* L0 */
    unsigned short particleLifeSpread; /* L1 */
    AlignedVector4 position;       /* where the emitter is on this frame */
    AlignedVector4 targetPosition; /* where its particles move to */
    AlignedVector4 originOffset;   /* the random spread of the origin, chosen at creation */
    AlignedVector4 lightPosition;
    AlignedVector4 positionDelta; /* how far the emitter moved on this frame */
    SefProgressState positionTrack; /* G0: vector.floats is the offset from the point */
    SefProgressState targetTrack;   /* G2 */
    SefProgressState lightTrack;    /* G6 */
    SefProgressState startVolume;   /* G1: vector.ints are the sizes of the shape */
    SefProgressState targetVolume;  /* G3 */
    SefIntegerProgressState emitCount;    /* G7 */
    SefIntegerProgressState emitInterval; /* G8 */
    SefLineGlobalKeys global;
    SefAnimBlock images[SEF_LINE_IMAGE_COUNT];
    float gravity;
    float height;
    short particles[SEF_LINE_PARTICLE_COUNT]; /* handles of the particle pool, -1 for a free slot */
    short global_result;
    short timer; /* frames until the end frame of the command */
    unsigned short frame;
    short start_time;
    unsigned short loop_mode; /* the end frame of the command: 0 for a line without an end */
    unsigned short global_data_count;
    short allocCursor; /* where the search for a free particle slot starts */
    short link_index;  /* the slot of the parent line, or -1 */
    unsigned short line_flags;
    unsigned short local_result; /* live particles after the last frame */
    short collision_progress;
    short global_data_state;
} SefLineData;

/*
 * A particle: one sprite or one small model. sevGetPtAllocator returns one. The drawing
 * code reads position, scale, color, blend, parentScale, the matrices and anim.
 */
typedef struct SefParticle {
    Matrix4 localMatrix;  /* the orientation of this frame */
    Matrix4 parentMatrix; /* the parent's transform, taken when the particle was made */
    Matrix4 baseMatrix;   /* the rotation of the rotation track */
    AlignedVector4 position;
    AlignedVector4 targetPosition;
    AlignedVector4 randomRotation; /* radians */
    AlignedVector4 rotationSum;    /* randomRotation plus the rotation track */
    AlignedVector4 scale;
    AlignedVector4 drift; /* added to the position every frame, gravity pulls its y down */
    AlignedVector4 direction;
    AlignedVector4 randomScale;
    int color[4];      /* red, green, blue (128 is full) and alpha */
    float randomSpeed; /* added to the speed track */
    float parentScale;
    int parentHandle; /* the particle of the parent line this one was emitted for, or -1 */
    short life;       /* frames the particle lives */
    short age;
    short animTimer;
    unsigned char blend;
    signed char collided;
    int animIndex; /* the record of the image list that is shown */
    SefAnimBlock anim;
    SefProgressState scaleTrack;     /* L2: vector.ints in 1/64 */
    SefProgressState rotationTrack;  /* L3: vector.floats, degrees in the data and radians after the step */
    SefProgressState colorTrack;     /* L4: vector.ints */
    SefProgressState directionTrack; /* G4: vector.floats, normalised after the step */
    SefProgressState lightTrack;     /* L8: vector.ints are the colour and the range */
    SefProgressState sizeTrack;      /* L6: vector.floats */
    SefIntegerProgressState alphaTrack;
    SefIntegerProgressState moveTrack;
    SefFloatProgressState speedTrack;
} SefParticle;

#define SEF_PARTICLE_COUNT 0x400
#define SEF_LINE_COUNT 0x80
#define SEF_SCHEDULER_COUNT 0x80

/*
 * One of a scheduler's 32 effect slots. lineHandles are indexes of the line table, -1 for
 * a free entry. owner is 0 for an empty slot, 1 for a slot that only fires its signals and
 * 2 for a slot that starts lines from commands. The original kept the address of the
 * command list in owner and used the values below 3 for the first two cases.
 */
typedef struct EffectData {
    signed char lineHandles[SEF_EFFECT_LINE_COUNT];
    int owner;
    const SefEffectCommand *commands;
    short category;
    short effect_no;
    short flags; /* the next command to start */
    short active;
    short frame;
} EffectData;

#define SEF_SLOT_EMPTY 0
#define SEF_SLOT_SIGNALS 1
#define SEF_SLOT_COMMANDS 2

/*
 * The head of a timeline that sdv.c steps: a place in the script table and the script
 * table itself, then the counters of the timeline. sefCreateScheduler2 clears it and sets
 * events and stride (and table for the special timeline). The original kept the two
 * addresses as integers.
 */
typedef struct SefTimeline {
    const unsigned short *events; /* null for a scheduler without this timeline */
    short *table;
    int elapsed;
    int position;
    int stride; /* words per row: 4 sound, 2 special, 18 alter */
    int lastSound;
} SefTimeline;

/* Work areas that belong to sdv.c: the camera choice and the slots of the special
 * timeline. sef.c only clears them. sdv.c lays its records over the bytes and has to
 * assert that they fit. */
#define SEF_CAMERA_WORK_BYTES 0x80
#define SEF_SPECIAL_WORK_BYTES 0x400
typedef union SefCameraWork {
    void *alignment;
    unsigned char bytes[SEF_CAMERA_WORK_BYTES];
} SefCameraWork;
typedef union SefSpecialWork {
    AlignedVector4 alignment;
    unsigned char bytes[SEF_SPECIAL_WORK_BYTES];
} SefSpecialWork;

/*
 * A scheduler: one running instance of an effect (sef.c's _scheduler[128]). The Java
 * xeno.Effect peer is one of these. position, rotation and scale are the Effect's
 * translate, rotate and scale. caster and target are the actors of setCaster(Chr) and
 * setTarget(Chr), casterUnit and targetUnit the map units of setCaster(Unit) and
 * setTarget(Unit).
 */
struct SchedulerState {
    Matrix4 worldMatrix;                  /* the parent matrix, used when flag 0x2 is set */
    Matrix4 localMatrix;                  /* built each frame from rotation, position and scale */
    AlignedVector4 position;
    AlignedVector4 rotation; /* radians */
    AlignedVector4 scale;
    EffectData effects[SEF_EFFECT_COUNT];
    int inUse;                              /* 0 for a free scheduler */
    const SefEffectDescriptor *descriptors; /* the descriptor list the slots are filled from */
    short *scriptAddress;                   /* the effect script table */
    SceneObject savedActive;                /* the Java xeno.Effect object of a field effect */
    struct Actor *caster;
    struct Actor *target;
    struct MapUnitRecord *casterUnit;
    struct MapUnitRecord *targetUnit;
    union {
        SefTimeline sound;
        struct {
            const unsigned short *soundEvents;
            short *soundTable;
            int soundElapsed;
            int soundPosition;
            int soundMode;
            int soundId; /* the playing sound, stopped when a field effect is freed */
        };
    };
    SefCameraWork cameraChoice; /* filled by sdvSelectCamera */
    SefTimeline special;        /* the screen filter timeline */
    SefSpecialWork specialWork;
    SefTimeline alter; /* the trail timeline */
    union {
        SefEffectRequest request; /* copy of the request the scheduler was made from */
        struct {
            struct Actor *requestSource;
            struct Actor *requestTarget;
            struct MapUnitRecord *requestParent;
            short requestSize;
            short requestSizeCopy;
            unsigned short targetLightCount; /* request.character_id */
            unsigned short sourceLightCount; /* request.character_id_copy */
            short effectNo;                  /* request.effect_no */
            short nusumeResult;              /* request.special */
            unsigned char requestReactionMask[2];
            unsigned short requestFlags;
            unsigned short requestReactionGate;
            unsigned short initFlags;
            int requestParam;
        };
    };
    float effectSpeed; /* 3.0 when created. The drawing code multiplies the sprite size by it */
    /* Bit 0x1 is set by sefRewindEffectCf, 0x202 marks a field or detached scheduler,
     * 0x20 and 0x10 are the force loop and clip bits of the Effect natives. Signed: the
     * drawing code shifts it arithmetically. */
    int flags;
    ScriptBinding scriptBinding;
    short category;       /* resource category of the effect number */
    signed char display;  /* 1 = stepped and drawn, 0 = hidden. 1 when created */
    unsigned char signalByte; /* frames on which the scheduler saw a hit: it makes its reaction effects on the first */
    short delayFrames; /* frames before the first step */
    short schedulerIndex;
    short effectNumber; /* the character number that owns the effect (srsAnalyzeEftNo) */
    short mapperIndex;  /* the image mapper list that holds the effect's data */
};

_Static_assert(offsetof(SchedulerState, effectNo) == offsetof(SchedulerState, request.effect_no) &&
                   offsetof(SchedulerState, nusumeResult) == offsetof(SchedulerState, request.special) &&
                   offsetof(SchedulerState, initFlags) == offsetof(SchedulerState, request.initFlags) &&
                   offsetof(SchedulerState, requestParam) == offsetof(SchedulerState, request.param) &&
                   offsetof(SchedulerState, targetLightCount) == offsetof(SchedulerState, request.character_id),
               "the short names of the request members");
_Static_assert(offsetof(SchedulerState, soundId) == offsetof(SchedulerState, sound.lastSound),
               "the short names of the sound timeline members");

/*
 * The context of the scheduler that is being stepped, which the line and particle code
 * and the drawing code read (sefGetBattleData). The original was a block of 0x230 bytes
 * that began with the request and was read at fixed offsets.
 *
 * request is the scheduler's request: source is the caster, target the target, parent the
 * weapon actor of the weapon point codes, and size picks the damage null (point code 529).
 */
typedef struct SefBattleData {
    SefEffectRequest request;
    AlignedVector4 startPosition; /* cleared by sefCreateEffect */
    struct MapUnitRecord *casterUnit;
    struct MapUnitRecord *targetUnit;
    Matrix4 casterMatrix; /* the caster's transform. For an attached scheduler the inverse of its parent matrix */
    Matrix4 targetMatrix;
    Matrix4 parentMatrix;       /* the parent matrix of an attached scheduler */
    AlignedVector4 pointVector; /* the point that the particles of the current line turn to */
    int rotated;                /* the scheduler's rotation is not zero */
    float effectSpeed;
    float parentScale; /* the length of the first row of parentMatrix */
    int flags;         /* the scheduler's flags */
    int attached;      /* flag 0x2 of the scheduler */
} SefBattleData;

int x1_sefIsDeadSchduler(unsigned int scheduler_index);
void x1_sefKillEffect(int effect_no);
int x1_sefSearchMapperIndex(int effect_id);
void x1_sefInitEffectCf(void);
void x1_sefExecEffect(void);
int x1_sefLoadEffectCf(int cf_id, int effect_no);

/* The effect API reads complete 16-byte position/orientation vectors and
 * returns the allocated scheduler, or null when allocation fails. */
SchedulerState *x1_sefCreateEffectCf(int effectNo, const Vector4 *position, const Vector4 *orientation);

int x1_sefIsFinishEffect2(int effect_no);
void x1_sefSetLoadQue(int effect_no);
int *x1_sefGetLoadQue(void);
void *x1_sevGetPtAllocator2(int allocator_index);

/* Functions and data used by other translation units. */
extern int x1__nowEftNo;
extern Vector4 x1__defLight[15];
void x1_sefRewindEffectCf(SchedulerState *scheduler);
void x1_sefClearEffectCf(SchedulerState *scheduler);
/* The context of the scheduler that is being stepped: a SefBattleData. */
unsigned char *x1_sefGetBattleData(void);
SchedulerState *x1_sefGetNowScheduler(void);
SchedulerState *x1_sefGetScheduler(void);
void x1_sefDestroyEffect(void);
void x1_sefDestroyEffectCf(void);
void x1_sefSetupEffect(void);
void x1_sefSetupPlayer(int character_id, int setup_value_1, int setup_value_2, int setup_value_3);
void x1_sefSetupEnemy(int character_id);

#endif /* INCLUDE_MAIN_SEF_H */
