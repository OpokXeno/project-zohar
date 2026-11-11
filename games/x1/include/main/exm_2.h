#ifndef INCLUDE_MAIN_EXM_2_H
#define INCLUDE_MAIN_EXM_2_H

#include "shared.h"
#include "main/mdl.h"

typedef struct UnitTrack {
    void *source;   /* +0x00 */
    short frame;    /* +0x04 */
    u16 last_frame; /* +0x06 */
    u16 flags;      /* +0x08 */
} UnitTrack;

typedef struct UnitTransSequence {
    UnitTrack track; /* +0x00 */
    unsigned char unmodeled_0c[0x10 - 0x0c];
    float x; /* +0x10 */
    float y; /* +0x14 */
    float z; /* +0x18 */
    unsigned char unmodeled_1c[0x40 - 0x1c];
    int param; /* +0x40 */
} UnitTransSequence;

typedef struct UnitRotChannel {
    UnitTrack track; /* +0x00 */
    unsigned char unmodeled_0c[0x10 - 0x0c];
    int frames[3]; /* +0x10 */
    u32 flags;     /* +0x1c */
    unsigned char unmodeled_20[0x30 - 0x20];
    float target[3]; /* +0x30 */
    unsigned char unmodeled_3c[0x40 - 0x3c];
    float step[3]; /* +0x40 */
} UnitRotChannel;

typedef struct UnitScaleChannel {
    UnitTrack track; /* +0x00 */
    unsigned char unmodeled_0c[0x10 - 0x0c];
    int frames[3]; /* +0x10 */
    unsigned char unmodeled_1c[0x30 - 0x1c];
    float target[3]; /* +0x30 */
    unsigned char unmodeled_3c[0x40 - 0x3c];
    float step[3]; /* +0x40 */
} UnitScaleChannel;

typedef struct UnitMotionChannel {
    unsigned char unmodeled_00[0x08];
    int motion; /* +0x08 */
    unsigned char unmodeled_0c[0x10 - 0x0c];
    short first_frame; /* +0x10 */
    short last_frame;  /* +0x12 */
    u8 option;         /* +0x14 */
    unsigned char unmodeled_15[0x18 - 0x15];
    int blend;   /* +0x18 */
    float speed; /* +0x1c */
} UnitMotionChannel;

/*
 * The per-unit table getState__/getPivot__/setPivot__/setAxis__ index with
 * MapUnitRecord.slot (lui %hi(unitSequence)/addiu %lo(unitSequence) at
 * 0x0030452c, size 0x9800 in config/symbols/main.txt, exactly 64 entries of
 * 0x260 bytes).
 *
 *   +0x04 state   the word getState__ returns (lw at 0x003044b4).
 *   +0x240 pivot_x/y/z
 *                 the three floats getPivot__/setPivot__ read and write.
 *   +0x250 axis_x/y/z/w
 *                 the four floats setAxis__FFFF writes; the class field
 *                 name pool this TU's lookups read from names the first
 *                 three "rx"/"ry"/"rz".
 */
struct MapUnitRecord;

typedef struct UnitSequenceEntry {
    u32 flags; /* +0x00 */
    int state; /* +0x04 */
    unsigned char unmodeled_08[0x0c - 0x08];
    int mode; /* +0x0c */
    unsigned char unmodeled_10[0x14 - 0x10];
    JavaMethod *method; /* +0x14 */
    unsigned char unmodeled_18[0x24 - 0x18];
    /* The x1_SEQ_* steps of the unit, called with the unit record. */
    void (*transSequence)(struct MapUnitRecord *unit);  /* +0x24 */
    void (*rotateSequence)(struct MapUnitRecord *unit); /* +0x28 */
    void (*motionSequence)(struct MapUnitRecord *unit); /* +0x2c */
    void (*scaleSequence)(struct MapUnitRecord *unit);  /* +0x30 */
    unsigned char unmodeled_34[0x38 - 0x34];
    UnitTransSequence trans; /* +0x38 */
    unsigned char unmodeled_7c[0xb8 - 0x7c];
    UnitRotChannel rotation; /* +0xb8 */
    unsigned char unmodeled_104[0x138 - 0x104];
    UnitMotionChannel motion; /* +0x138 */
    unsigned char unmodeled_158[0x1b8 - 0x158];
    UnitScaleChannel scale; /* +0x1b8 */
    unsigned char unmodeled_204[0x240 - 0x204];
    float pivot_x; /* +0x240 */
    float pivot_y; /* +0x244 */
    float pivot_z; /* +0x248 */
    unsigned char unmodeled_24c[0x250 - 0x24c];
    float axis_x; /* +0x250 */
    float axis_y; /* +0x254 */
    float axis_z; /* +0x258 */
    float axis_w; /* +0x25c */
} UnitSequenceEntry;

/*
 * Work areas of the per-kind units, all at MapUnitRecord +0x1a0 (see the union
 * there). Each struct's own offsets are relative to +0x1a0.
 */
typedef struct DrillContainerInfo {
    unsigned char unmodeled_00[4];
    signed char hit;
    u8 spawnedItemKind;
    unsigned char unmodeled_06[0x27];
    signed char containerType;
    u8 active;
    unsigned char unmodeled_2f;
    s16 containerSerial;
    u8 hitMode;
    unsigned char unmodeled_33[0x0d];
    int modelId;
    int extraId;
    unsigned char unmodeled_48[0x118];
} DrillContainerInfo;

/*
 * The work area of the map objects (uwamono) at MapUnitRecord +0x1a0: every kind that
 * Unit_CreateUwamono creates (init_uwamono_sys.c) keeps its state here, the breakables,
 * traps (init_map_trap.c), item boxes and item symbols (create_evt_item_get_task.c) and
 * the save, shop, event and return symbols. The scripts write the members with
 * Unit.setArgs at these byte offsets of the work area, so the record keeps the
 * original's layout: fixed-width members only, asserted below. Unit_CreateUwamono sets
 * the members that a script may leave out to -1.
 */
typedef struct UwamonoWork {
    short type; /* +0x00: UWAMONO_TYPE_*, the kind a symbol is (game.c reads it as symbol_kind) */
    union {
        short kind;           /* +0x02: entry of KowareKind_t for a breakable */
        unsigned short itemNo; /* +0x02: row of ItemBoxTbl for an item box or item symbol */
    };
    signed char signal;   /* +0x04: the trigger. 1 shot or opened, 2 broken by an enemy, 1 opens an event door */
    signed char linkUnit; /* +0x05: a hidden unit linked to this one, the unit an item box opens, a door's partner */
    signed char doorMotion; /* +0x06: how a door moves (init_map_door.c DOOR_MOTION_*) */
    signed char doorType;   /* +0x07: when a door opens (DOOR_TYPE_*) */
    short doorOpenFrames;   /* +0x08: frames a door takes to open */
    signed char boundsShown; /* +0x0a: the debug page draws a sound emitter's line (DispCollUwamono) */
    unsigned char unmodeled_0b;
    float size[3];         /* +0x0c: the collision size, the kind's size when not positive */
    float sizeOffset[3];   /* +0x18: added to the collision size */
    union {
        float damageRadius;    /* +0x24: the reach of a trap's damage */
        float triggerDistance; /* +0x24: the distance at which a door reacts to the player */
    };
    union {
        struct {
            unsigned char unmodeled_28[2];
            signed char projectSound; /* +0x2a: the loop sound sits at the point of the direction line nearest the player */
            unsigned char unmodeled_2b;
        };
        float travelDistance; /* +0x28: how far a sliding door moves */
    };
    signed char hideActor;      /* +0x2c: an enemy actor hidden in this object, -1 for none */
    signed char shape;          /* +0x2d: UWAMONO_SHAPE_* of the collision, 0 for none */
    signed char fall;           /* +0x2e: the object falls to the ground (CheckUwamonoHeight) */
    signed char useHeightTable; /* +0x2f: the ground query takes the floor heights of the height table */
    short methodArg;            /* +0x30: argument of the script method broken or itemget, -1 for none */
    signed char material;       /* +0x32: the material of the break sound, 0 to 2 */
    unsigned char unmodeled_33;
    int soundId;    /* +0x34: the break or open sound (-1 for the material's sound), a door's moving sound */
    int closeSound; /* +0x38: a door's closing sound, -1 for none */
    int frameLimit; /* +0x3c: frames a broken object or a firing trap lasts */
    int effectNo;   /* +0x40: the effect played when the object breaks */
    int aimMask;    /* +0x44: bit 0 the player can aim at it, bit 1 an enemy breaks it, -1 for neither */
    int loopSound;  /* +0x48: the sound the object plays in a loop, negative for none */
    unsigned char unmodeled_4c[0x80 - 0x4c];
} UwamonoWork;

_Static_assert(sizeof(UwamonoWork) == 0x80, "the uwamono work area spans +0x1a0 to +0x220");
_Static_assert(offsetof(UwamonoWork, doorOpenFrames) == 0x08 && offsetof(UwamonoWork, travelDistance) == 0x28 &&
                   offsetof(UwamonoWork, damageRadius) == 0x24 && offsetof(UwamonoWork, shape) == 0x2d &&
                   offsetof(UwamonoWork, methodArg) == 0x30 && offsetof(UwamonoWork, aimMask) == 0x44 &&
                   offsetof(UwamonoWork, loopSound) == 0x48,
               "the byte offsets that Unit.setArgs writes");

/*
 * The work area of the drill of the Driller Game (init_drill.c) at MapUnitRecord +0x1a0.
 * The map script sets up, starts, reads and stops the drill by writing and reading these
 * members with Unit.setArgs and Unit.getArgs at their byte offsets, so the record keeps the
 * original's layout. The original kept the address of the head effect at +0x4c: that word
 * is not used here and the effect is MapUnitRecord.drill_head_effect.
 */
typedef struct DrillWork {
    short type; /* +0x00: UWAMONO_TYPE_DRILL */
    unsigned char unmodeled_02[2];
    signed char hit;            /* +0x04: 1 starts a run from power off */
    signed char startState;     /* +0x05: cleared at power off */
    signed char containerCount; /* +0x06: containers placed by a set-up */
    signed char containerSetup; /* +0x07: non-zero places the containers when the drill starts */
    short cameraPreset;         /* +0x08: camera preset 0, 1 or 2 */
    signed char clearRequest;   /* +0x0a: removes the containers */
    signed char resetRequest;   /* +0x0b: a new set-up of the containers */
    float xSpeed;               /* +0x0c */
    float fallSpeed;            /* +0x10 */
    float zSpeed;               /* +0x14 */
    float xReturnSpeed;         /* +0x18 */
    float riseSpeed;            /* +0x1c */
    float zReturnSpeed;         /* +0x20 */
    float hitRadius;            /* +0x24: radius of the drill's tip in the hit checks */
    float initialCameraAngle;   /* +0x28: the camera's field of view when the drill started */
    signed char returnLimit;    /* +0x2c: drops of a run, -1 for no limit */
    unsigned char runState;     /* +0x2d */
    signed char kind;           /* +0x2e: 0 limits the camera's pitch */
    unsigned char unmodeled_2f[3];
    signed char command;   /* +0x32: DRILL_COMMAND_END or DRILL_COMMAND_STOP */
    signed char hitCount;  /* +0x33: containers hit in the run */
    int partIndexA;        /* +0x34: map part that follows the drill along Z */
    int partIndexB;        /* +0x38: map part that follows the drill along X and Z */
    int returnCount;       /* +0x3c: drops made in the run */
    int frameCount;        /* +0x40: frames of the run */
    unsigned char unmodeled_44[8];
    unsigned char unmodeled_4c[4]; /* +0x4c: the original's head effect address */
    int partIndexC; /* +0x50: map part that copies the drill's matrix, -1 for none */
    int partIndexD; /* +0x54: map part that copies the drill's matrix, -1 for none */
    int flags;      /* +0x58: DRILL_FLAG_* */
    int frameLimit; /* +0x5c: the time limit in frames */
    unsigned char unmodeled_60[0x80 - 0x60];
} DrillWork;

_Static_assert(sizeof(DrillWork) == 0x80, "the drill work area spans +0x1a0 to +0x220");
_Static_assert(offsetof(DrillWork, cameraPreset) == 0x08 && offsetof(DrillWork, initialCameraAngle) == 0x28 &&
                   offsetof(DrillWork, command) == 0x32 && offsetof(DrillWork, partIndexA) == 0x34 &&
                   offsetof(DrillWork, frameCount) == 0x40 && offsetof(DrillWork, partIndexC) == 0x50 &&
                   offsetof(DrillWork, frameLimit) == 0x5c,
               "the byte offsets that Unit.setArgs writes");

struct SchedulerState;

/*
 * One entry of the game-wide MapUnit[] array (0x300 bytes apart;
 * MAP_initUnitSequance stores MAP_updateUnitDefault as each entry's +0x04
 * update callback). The EXM view (exm_2.c, which defines the array), the MAP
 * view (map_create_unit_peer.c) and the native peer record of the Java
 * xeno.Unit class (src/main/unit.h's UnitPeer, merged here) describe the same
 * bytes. The type is not named MapUnit because that is the array's own symbol.
 *
 * The members MAP_updateUnitDefault (0x00320a80) reads or writes are
 * named: `position` is loaded/stored a field at a time (+0x10/+0x14/+0x18)
 * and also handed whole to xglMatrixStackTrans; `rotation` supplies the
 * three xglMatrixStackRot{X,Y,Z} angles (+0x20/+0x24/+0x28); `scale` and
 * `matrix` are passed whole to xglMatrixStackScale/xglMatrixStackSave.
 *
 * slot (+0xa0) is this unit's own slot number: unitSequence[] is indexed by
 * it. serial (+0xa4) is the 16-bit unit id the game compares against (-1 marks
 * a free slot), and partIndex reads the same halfword as the parts-matrix
 * slot MAP_updateUnitPartsSequence saves into. elevator_task (+0x0c) is what
 * the native peer's initElevatorFunc__ installs, typeUpdate what
 * MAP_updateUnit calls; each TU reads the word through its own member.
 * modelState/modelBlock (+0x240) are the in-place model state MDL_create
 * writes and the block MDL_setVisible receives the address of.
 * args (+0x1a0) is the native peer's byte buffer; drillResetValue reads its
 * halfword at +0x1a2.
 */
/* Kind 6003's coordinates are screen pixels or world units, chosen by
 * use_screen_coordinates. */
typedef union Unit6003Coordinate {
    int screen;
    float world;
} Unit6003Coordinate;

/* Kind 6003 shows frame type 0 from the raw XTX resource and frame type 1
 * from the movie work (src/main/unit6003.c). */
typedef union Unit6003MovieSource {
    struct Unit6003ResourceHeader *resource;
    struct Unit6003Movie *movie;
} Unit6003MovieSource;

/* +0x1a0: the work area of kind 6003 (unit6003_update/unit6003_draw). */
typedef struct Unit6003WorkArea {
    Unit6003Coordinate left;             /* +0x1a0 */
    Unit6003Coordinate top;              /* +0x1a4 */
    Unit6003Coordinate width;            /* +0x1a8 */
    Unit6003Coordinate height;           /* +0x1ac */
    unsigned int resource_id;            /* +0x1b0 */
    int use_screen_coordinates;          /* +0x1b4 */
    unsigned int texture_width : 16;     /* +0x1b8 */
    unsigned int frames_per_row : 16;    /* +0x1ba */
    unsigned int texture_height : 16;    /* +0x1bc */
    unsigned int frames_per_column : 16; /* +0x1be */
    unsigned char alpha;                 /* +0x1c0 */
    unsigned char unmodeled_1c1[3];
    unsigned int movie_advance_count; /* +0x1c4 */
    unsigned int frame_count;         /* +0x1c8 */
    int playback_direction;           /* +0x1cc */
    float top_depth;                  /* +0x1d0 */
    float bottom_depth;               /* +0x1d4 */
    unsigned char frame_index;        /* +0x1d8 */
    unsigned char frame_timer;        /* +0x1d9 */
    unsigned char frame_delay;        /* +0x1da */
    unsigned char frame_type;         /* +0x1db */
    unsigned char unmodeled_1dc[4];
    Unit6003MovieSource movie_work; /* +0x1e0 */
    unsigned char unmodeled_1e4[0x220 - 0x1e4];
} Unit6003WorkArea;

typedef struct MapUnitRecord {
    unsigned int flags;                         /* +0x00, see MAP_UNIT_FOLLOW_GROUND */
    void (*update)(struct MapUnitRecord *unit); /* +0x04 */
    void (*draw)(struct MapUnitRecord *unit);   /* +0x08 */
    union {
        void (*typeUpdate)(struct MapUnitRecord *unit);      /* +0x0c */
        void (*elevator_task)(struct MapUnitRecord *unit);   /* +0x0c */
    };
    Vector4 position; /* +0x10 */
    Vector4 rotation; /* +0x20 */
    Vector4 scale;    /* +0x30 */
    Matrix4 matrix;   /* +0x40 */
    /* +0x80: the unit's world matrix: its own matrix (map symbols) or its
     * entry of the map-parts matrix table (GetPartsPos). */
    float (*basis)[4];
    unsigned char unmodeled_84[0x0c];
    Vector4 globalPosition; /* +0x90: nmlModelGetGblPosition writes it */
    unsigned char slot;     /* +0xa0: selects this unit's sequence entry */
    union {
        unsigned char signal; /* +0xa1 */
        signed char actionNo; /* +0xa1: Uwamono kinds' action number */
    };
    unsigned char actionSub; /* +0xa2: kind state; unit6003_update switches on it (lbu) */
    unsigned char hide_link; /* +0xa3: the unit a hidden map object follows (SetHideObject) */
    union {
        short serial;    /* +0xa4: unit id, -1 for a free slot */
        short partIndex; /* +0xa4: matrix slot MAP_updateUnitPartsSequence saves into */
    };
    short monitor_priority; /* +0xa6 */
    short sequenceNo;       /* +0xa8 */
    short sequenceSub;      /* +0xaa */
    unsigned char unmodeled_ac[4];
    /* +0xb0: the collision size of a map object: the radius of a circle or the half width
     * of a box, the height, and the half depth of a box. */
    union {
        Vector4 dimensions;
        struct {
            float radius; /* +0xb0 */
            float height; /* +0xb4 */
            float depth;  /* +0xb8 */
            float unmodeled_bc;
        };
    };
    union {
        Vector4 doorPosition;  /* +0xc0: position of the door view */
        Vector4 savedPosition; /* +0xc0: the item box's lid translation, a special symbol's resting place */
    };
    void *sequence;       /* +0xd0: the unit's UnitSequenceEntry, when it has one */
    union {
        void *resourceModel;       /* +0xd4: parts-matrix update runs only while NULL */
        unsigned int update_stamp; /* +0xd4: frame stamp MAP_updateUnitPartsSequence writes */
    };
    int cleared_d8[2]; /* +0xd8: zeroed by MAP_initUnit */
    union {
        struct {
            void *model;                /* +0xe0 */
            const char *resourceStatus; /* +0xe4: texture address MAP_drawUnitAt passes to nmlModelSetTexture */
        };
        void *modelResourceWords[2]; /* MAP_initUnit clears both words in one loop */
    };
    /* +0xe8: effects that belong to the unit, zeroed by MAP_createUnit. A map object keeps
     * its glow or trap effect in the first and its aim cursors in the second and third. */
    struct SchedulerState *effectCf[3];
    int item_owner; /* +0xf4: the unit whose parts an item unit blinks (MAP_updateUnitItem) */
    union {
        unsigned int parent_flags; /* +0xf8 */
        int parentMatrixIndex;     /* +0xf8: parts-matrix slot read by MAP_drawUnitAt */
    };
    union {
        struct MapUnitParent *parent; /* +0xfc */
        void *parent_peer;            /* +0xfc */
    };
    unsigned char unmodeled_100[0x118 - 0x100];
    short motion_mask; /* +0x118 */
    unsigned char unmodeled_11a[0x170 - 0x11a];
    Vector4 motion_root[3]; /* +0x170: root motion of the native peer */
    /* +0x1a0..+0x220: the work area of the unit's kind. Unit.setArgs writes the args
     * bytes at the original's offsets. The map objects (init_uwamono_sys.c) use
     * UwamonoWork, which keeps those offsets, kind 6003 (unit6003.c) uses
     * Unit6003WorkArea. The elevator fields share the area's tail in both views. */
    union {
        struct {
            union {
                unsigned char args[0x18]; /* +0x1a0 */
                struct {
                    short symbol_kind; /* +0x1a0: map symbol kind */
                    short shop_id;     /* +0x1a2: shop the symbol opens (DrillResetFlag tests the same halfword) */
                };
                /* The elevator (tya_elevator_task.c). The scripts write the entry, the speed
                 * and the target through Unit.setArgs at these offsets of args. */
                struct {
                    unsigned char elevator_map_index; /* +0x1a0: entry of the map's elevator table */
                    unsigned char elevator_slot;      /* +0x1a1: slot of the floor height table */
                    unsigned char unmodeled_1a2[2];
                    float elevator_speed;  /* +0x1a4: height change per frame */
                    float elevator_height; /* +0x1a8 */
                    float elevator_target; /* +0x1ac */
                    float elevator_step;   /* +0x1b0: signed speed while moving */
                    /* +0x1b4 held the address of the map entry: elevator_map_entry below. */
                };
            };
            void *elevator_field; /* +0x1b8: the script object's float height field */
            unsigned char unmodeled_1bc[4];
            int elevator_state; /* +0x1c0: read as a byte by the elevator task */
            /* The elevator's entry of the map's elevator table. The original kept its 32-bit
             * address at +0x1b4, inside args. */
            struct ElevatorMapEntry *elevator_map_entry;
            unsigned char unmodeled_1c4[0x220 - 0x1c4];
        };
        /* +0x1a0: the area as the bytes that Unit.setArgs and Unit.getArgs address. The
         * scripts reach past the first 0x18 bytes, into the fields of the views below. */
        unsigned char work_area[0x220 - 0x1a0];
        Unit6003WorkArea unit6003; /* +0x1a0: kind 6003's work area */
        UwamonoWork uwamono;       /* +0x1a0: the map objects' work area (init_uwamono_sys.c) */
        DrillWork drill;           /* +0x1a0: the drill's work area (init_drill.c) */
    };
    /* +0x220: MAP_initUnit resets it to (0, 0, 0, 1). A falling map object keeps its
     * vertical speed in the second word (CheckUwamonoHeight). */
    union {
        float modelPosition[4];
        struct {
            float unmodeled_220;
            float fall_velocity; /* +0x224 */
            float unmodeled_228[2];
        };
        /* The drill keeps the camera angles of the view before a drop here. */
        struct {
            float drill_camera_yaw;   /* +0x220 */
            float drill_camera_pitch; /* +0x224 */
            float unmodeled_drill_228[2];
        };
    };
    union {
        /* +0x230: the matrix of the item box model's lid part, inside the loaded model. */
        Matrix4 *part_matrix;
        /* +0x230: the drill's effects. The effect of the Z move is the original's word at
         * +0x230, the head effect was kept at +0x1ec inside the work area. */
        struct {
            struct SchedulerState *drill_z_effect;
            struct SchedulerState *drill_head_effect;
        };
    };
    /* The same word is the shadow's X (shadow views) or the texture-map mode
     * (MAP_drawUnitAt's nmlModelSetTexMap switch). */
    union {
        int shadow_x;   /* +0x234 */
        int texMapMode; /* +0x234 */
    };
    union {
        int shadow_y;   /* +0x238 */
        int texMapSize; /* +0x238 */
    };
    union {
        float shadow_clip_scale; /* +0x23c */
        float texMapWeight;      /* +0x23c */
    };
    union {
        void *modelState;                        /* +0x240 */
        unsigned char modelBlock[sizeof(MdlHandle)]; /* +0x240: the unit's model handle, in place */
    };
    unsigned short shadow_map_ids[8]; /* +0x2d0 */
    int shadow_map_count;             /* +0x2e0 */
    int render_command;               /* +0x2e4 */
    int filter_mode;                  /* +0x2e8 */
    int sort_offset;                  /* +0x2ec */
    union {
        float filter_params[1]; /* +0x2f0 */
        float transparency;     /* +0x2f0: nmlModelSetTransparency's argument */
    };
    float filterStart;      /* +0x2f4: nmlModelSetFilter's start */
    float filterEnd;        /* +0x2f8: nmlModelSetFilter's end */
    float reflTransparency; /* +0x2fc: nmlModelSetReflTransparency's argument */
} MapUnitRecord;

/*
 * The 0x30-byte wind state of exm_2.c (EXM_SetWindPara/EXM_GetWindPara copy the
 * whole block; EXM_SetDirectionalWind/EXM_SetPointWind load direction).
 * src/main/script.c's debug wind view (the same 0x30 bytes, direction as
 * Vector4) is merged here.
 *
 * +0x00 is the mode EXM_StopWind and EXM_ResetWind clear to 0,
 * EXM_SetDirectionalWind sets to 1 and EXM_SetPointWind sets to 2; +0x10 is a
 * direction/point vector (four floats: EXM_ResetWind zeroes +0x10/+0x14/+0x18/
 * +0x1c individually). None of those bytes are written by a function claimed
 * here, so they stay modeled only for their evidenced size and 8-byte alignment
 * (`u64`): EXM_SetWindPara/EXM_GetWindPara move the whole 0x30-byte block in six
 * ld/sd pairs, which needs that alignment.
 */
typedef struct EXM_WindState {
    char mode; /* +0x00, read signed (lb) by EXM_GetWindPower */
    unsigned char unmodeled_01[7];
    unsigned long long unmodeled_08;
    DoublewordAlignedVector4 direction; /* +0x10, four-component direction/position */
    float shake_power;                  /* +0x20, EXM_SetShakePower */
    float shake_time;                   /* +0x24, EXM_SetShakeTime */
    float shake_rad;                    /* +0x28, EXM_SetShakeWind/EXM_GetShakeRad */
    unsigned char unmodeled_2c[4];
} EXM_WindState;

/* Functions and data used by other translation units. */
void x1_EXM_StepShakeWind(void);
void x1_EXM_InitWind(void);
void x1_EXM_ResetWind(void);
void x1_EXM_ClearWindStruct(void);
void x1_EXM_SetShakePower(float power);
void x1_EXM_SetShakeTime(float time);
void x1_EXM_SetDirectionalWind(Vector4 *direction);
void x1_EXM_SetPointWind(Vector4 *point);

#endif /* INCLUDE_MAIN_EXM_2_H */
