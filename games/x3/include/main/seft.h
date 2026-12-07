/* Types of the effect records, slots, lines and points of src/main/seft.c, shared with the other files of the
 * effect system.
 *
 * The original kept these objects in byte pools with fixed strides (0x6C for a slot, 0x8B0 for a line, 0x270 for a
 * point) and read them through many partial views. The port gives each object one real type with its pointers as
 * real pointers, so the objects grow on a 64-bit host and the pools are arrays of these types. The offsets in the
 * comments are the original's. Views of a point that the code keeps beside SefPoint carry the two packet pointers at
 * +0x158 as pointers and are checked against SefPoint with _Static_assert. */
#ifndef INCLUDE_MAIN_SEFT_H
#define INCLUDE_MAIN_SEFT_H

#include <stddef.h>

#include "shared.h"

/* Counts of the pools (sefResetEffectSystem writes them again at every reset). */
#define SEF_EFFECT_RECORD_POOL_COUNT 40
#define SEF_EFFECT_SLOT_POOL_COUNT 250
#define SEF_LINE_DATA_POOL_COUNT 170
#define SEF_PT_POOL_COUNT 1100
/* Point handles of one line. */
#define SEF_LINE_PARTICLE_COUNT 0x100
/* Image packets of a line and the second-image packets after them. */
#define SEF_IMAGE_PACKET_COUNT 30
#define SEF_ALT_PACKET_COUNT 8

/* One 8-byte record of a keyed track: the key is compared with the integer
 * time, 0x1000 ends the track, nextKeyIndex is the index of the next key (-1 when the
 * track stops there), sampleValue is the sample the key holds. */
typedef struct SefTrackKey {
    short key;
    unsigned short nextKeyIndex;
    float sampleValue;
} SefTrackKey;

/* One 16-byte key of a vector track: three floats, the key time, the link and a flag byte. */
typedef struct SefTrackKey16 {
    float value[3];           /* +0x00 */
    short key;                /* +0x0C */
    signed char nextKeyIndex; /* +0x0E */
    unsigned char curveFlags; /* +0x0F */
} SefTrackKey16;

/* A track cursor: the key index it is on, the running time and the
 * interpolated samples the track readers store. */
typedef struct SefTrackCursor {
    short keyIndex;
    short sampled_s16;
    float time;
    float sampled;
} SefTrackCursor;

/* A key of a whole-number track (the count of a line). */
typedef struct SefKeyframe {
    short frame;                /* +0x00 */
    short nextKeyIndex;         /* +0x02 */
    unsigned short sampleValue; /* +0x04 */
    unsigned char unmodeled_006[2];
} SefKeyframe;

/* A key of a track with a float value and a 16-bit time (the interval of a line). */
typedef struct SefKeyframeEntry {
    unsigned short time; /* +0x00 */
    short nextKeyIndex;  /* +0x02 */
    float sampleValue;   /* +0x04 */
} SefKeyframeEntry;

/* A track's cursor of whole-number samples: the current key index, the sampled value and the playback frame. */
typedef struct SefKeyCursor {
    short keyIndex;             /* +0x00 */
    unsigned short sampleValue; /* +0x02 */
    float frame;                /* +0x04 */
} SefKeyCursor;

/* A vector track cursor and the vector it samples into. */
typedef struct SefVectorTrackCursor {
    SefTrackCursor track; /* +0x00 */
    unsigned char unmodeled_00C[0x10 - 0x0C];
    Vector4 value; /* +0x10 */
} SefVectorTrackCursor;

/* A colour track's cursor: the track cursor, then the four integer colour lanes at +0x10. */
typedef struct SefColorTrackCursor {
    SefTrackCursor track; /* +0x00 */
    unsigned char unmodeled_00c[0x10 - 0x0c];
    int color[4]; /* +0x10 */
} SefColorTrackCursor;

/* One 12-byte entry of a line's image animation list: time is the key, 0x1000 ends the list; the flags byte is read
 * from the list head only. */
typedef struct SefAnalyzeRecord {
    short time; /* +0x00 */
    unsigned char unmodeled_02[1];
    unsigned char flags;      /* +0x03 */
    short imageId;            /* +0x04 */
    short paletteId;          /* +0x06 */
    short secondaryImageId;   /* +0x08 */
    short secondaryPaletteId; /* +0x0A */
    unsigned char unmodeled_0C[2];
} SefAnalyzeRecord;

/* One image packet of a line (sefAnalyzeAnim fills it): the scaled size, the image and palette data, the texture word
 * of the pair, the key time, the flags and the resource kind. */
typedef struct SefImagePacket {
    float scaledWidth;           /* +0x00 */
    float scaledHeight;          /* +0x04 */
    const void *image;           /* +0x08 */
    const void *palette;         /* +0x0C */
    unsigned long long tex0;     /* +0x10 */
    float time;                  /* +0x18 */
    unsigned short flags;        /* +0x1C */
    unsigned short resourceKind; /* +0x1E */
} SefImagePacket;

/* The image packets a point is on: the cursor of its image animation and the packet of each of the two tables of
 * its line (+0x150 of a point). */
typedef struct SefPointPacketCursor {
    int index;                    /* +0x00 */
    int segment;                  /* +0x04 */
    SefImagePacket *packet;       /* +0x08 */
    SefImagePacket *altPacket;    /* +0x0C */
} SefPointPacketCursor;

/*
 * One line (an emitter), 0x8B0 bytes in the original. The track key pointers point into the loaded effect file. The
 * cursors of the line's own tracks sit in the record, each followed by the value the track samples. The words a track
 * does not use hold other values of the line.
 */
typedef struct SefLineData {
    union {
        float matrix[4][4]; /* +0x000: row 0 the base orientation of the points as a quaternion */
        struct {
            AlignedVector4 baseRotation;    /* +0x000 */
            AlignedVector4 emitPoint;       /* +0x010: emission point of the current sub-step */
            AlignedVector4 emitPointRow2;   /* +0x020 */
            AlignedVector4 secondEmitPoint; /* +0x030: second emission point */
        };
    };
    AlignedVector4 row40;    /* +0x040 */
    AlignedVector4 direction; /* +0x050: constant direction of the points, normalized */
    AlignedVector4 row60;    /* +0x060 */
    AlignedVector4 noise;    /* +0x070: random offset, the noise vector times the spread of the position track */
    AlignedVector4 position; /* +0x080: position of the anchor of the line */
    AlignedVector4 drift;    /* +0x090: motion of the anchor in this frame */
    union {
        SefVectorTrackCursor positionCursor; /* +0x0A0: cursor of keys[0] */
        struct {
            unsigned char unmodeled_0A0[8];
            float scaleTime; /* +0x0A8: random spread of the speed of the points */
            unsigned char unmodeled_0AC[4];
            AlignedVector4 positionValue; /* +0x0B0: first position */
        };
    };
    union {
        SefVectorTrackCursor secondCursor; /* +0x0C0: cursor of keys[2] */
        struct {
            unsigned char unmodeled_0C0[8];
            short directionMode; /* +0x0C8: tag of the direction track */
            unsigned char unmodeled_0CA[6];
            AlignedVector4 secondPosition; /* +0x0D0: second position, the aim point */
        };
    };
    union {
        AlignedVector4 rowE0; /* +0x0E0 */
        struct {
            unsigned char unmodeled_0E0[8];
            int constantKeys; /* +0x0E8: bits of the tracks that hold one constant value */
            unsigned char unmodeled_0EC[4];
        };
    };
    AlignedVector4 rowF0; /* +0x0F0 */
    union {
        SefVectorTrackCursor firstVolumeCursor; /* +0x100: cursor of keys[1] */
        struct {
            unsigned char unmodeled_100[0x10];
            AlignedVector4 firstVolume; /* +0x110: size of the emission shape around the first position */
        };
    };
    union {
        SefVectorTrackCursor secondVolumeCursor; /* +0x120: cursor of keys[3] */
        struct {
            unsigned char unmodeled_120[0x10];
            AlignedVector4 secondVolume; /* +0x130: size of the emission shape around the second position */
        };
    };
    SefKeyCursor countCursor;      /* +0x140: cursor of keys[5], the points of each emission at +0x142 */
    SefTrackCursor intervalCursor; /* +0x148: cursor of keys[6], the emission interval at +0x150 */
    unsigned char unmodeled_154[0x160 - 0x154];
    union {
        SefTrackKey16 *keys[7]; /* +0x160: first position, first volume, second position, second volume, direction, count,
                                   interval */
        struct {
            SefTrackKey16 *vectorKeys[5];
            struct SefKeyframe *countKeys;         /* +0x174: whole-number keys */
            struct SefKeyframeEntry *intervalKeys; /* +0x178 */
        };
    };
    union {
        SefAnalyzeRecord *images;           /* +0x17C: image animation records */
        struct SefImageAnimKey *animKeys;   /* the same list as the image animation reads it */
    };
    union {
        AlignedVector4 driftVector; /* +0x180: constant drift vector stored in front of the image records */
        DoublewordVector4 driftWords;
    };
    union {
        SefTrackKey16 *extraKeys;   /* +0x190: track 12 of the line table */
        const struct SqEv *events;  /* the same list read as the events a point queues (sefQueueEffectEvents) */
    };
    unsigned char unmodeled_194[0x1A0 - 0x194];
    SefImagePacket packets[SEF_IMAGE_PACKET_COUNT];  /* +0x1A0 */
    SefImagePacket altPackets[SEF_ALT_PACKET_COUNT]; /* +0x560: second-image packets */
    SefTrackKey16 *scaleKeys; /* +0x660 */
    SefTrackKey16 *angleKeys; /* +0x664 */
    SefTrackKey16 *colorKeys; /* +0x668 */
    SefTrackKey *alphaKeys;   /* +0x66C */
    SefTrackKey *spinKeys;    /* +0x670 */
    SefTrackKey16 *partKeys;  /* +0x674 */
    SefTrackKey *speedKeys;   /* +0x678 */
    short pointLife;          /* +0x67C: life of each point in frames, 0x2000 or more for no end */
    short speedVariation;     /* +0x67E: random speed variation in percent; 0 makes the allocator try one place */
    float gravityPercent;     /* +0x680 */
    float floorHeight;        /* +0x684 */
    float lifeLeft;           /* +0x688: remaining life of the line, decremented every frame */
    int frame;                /* +0x68C: elapsed time in thousandths of a frame */
    int emitFrame;            /* +0x690: time of the last emission */
    int inUse;                /* +0x694: line flags, 0 for a free record */
    short startTime;          /* +0x698 */
    short startFrameShort;    /* +0x69A */
    short pointHandles[SEF_LINE_PARTICLE_COUNT]; /* +0x69C: -1 for none */
    short cursor;            /* +0x89C: the next place the allocator tries */
    unsigned short pointCount; /* +0x89E: live point handles */
    unsigned short count;    /* +0x8A0: points alive after the last tick */
    short bouncePercent;     /* +0x8A2 */
    unsigned short reserved8A4; /* +0x8A4 */
    signed char link;        /* +0x8A6: place of the parent line in the slot, -1 for none */
    unsigned char mode;      /* +0x8A7 */
    signed char kind;        /* +0x8A8 */
    unsigned char imageMode; /* +0x8A9 */
    unsigned char unmodeled_8AA[0x8B0 - 0x8AA];
} SefLineData;

/* The older name of the line record in the files of the effect system. */
typedef SefLineData SefLocalData;

/*
 * One point (a particle), 0x270 bytes in the original. The cursors of the point's tracks sit in the record, each
 * followed by the value the track samples. The words a track does not use hold other values of the point.
 */
typedef struct SefPoint {
    union {
        Matrix4 matrix; /* +0x000: orientation matrix, rebuilt from the quaternion */
        AlignedVector4 matrixRows[4];
    };
    AlignedVector4 startRotation; /* +0x040: random start rotation as a quaternion */
    AlignedVector4 angles;        /* +0x050: random angles in radians */
    AlignedVector4 row60;         /* +0x060 */
    AlignedVector4 origin;        /* +0x070: start point, a copy of +0x0A0 */
    AlignedVector4 quaternion;    /* +0x080: base orientation */
    AlignedVector4 row90;         /* +0x090 */
    AlignedVector4 position;      /* +0x0A0 */
    AlignedVector4 target;        /* +0x0B0: second point, a target of the direction code */
    AlignedVector4 scale;         /* +0x0C0: scale used for drawing */
    AlignedVector4 velocity;      /* +0x0D0: velocity, gravity is taken off its y once per whole frame */
    AlignedVector4 delta;         /* +0x0E0: motion of the last step */
    AlignedVector4 offset;        /* +0x0F0: offset from the part position of this frame */
    AlignedVector4 baseScale;     /* +0x100: random scale factor */
    AlignedVector4 colorScale;    /* +0x110: random colour factor */
    AlignedVector4 parentPosition; /* +0x120: position of the parent or attachment point at birth */
    int color[4];                 /* +0x130: colour drawn */
    short birthFrame;             /* +0x140: elapsed time of the line in whole frames */
    short lineIndex;              /* +0x142 */
    unsigned char eventCursor[4]; /* +0x144: the cursor of the line's event queue (sefQueueEffectEvents) */
    unsigned char unmodeled_148[0x150 - 0x148];
    SefPointPacketCursor packets; /* +0x150 */
    AlignedVector4 drift;         /* +0x160: accumulated drift */
    union {
        SefVectorTrackCursor scaleCursor; /* +0x170 */
        struct {
            unsigned char unmodeled_170[8];
            float extraSpeed; /* +0x178: random extra speed */
            float speed;      /* +0x17C: speed factor */
            AlignedVector4 scaleValue; /* +0x180 */
        };
    };
    SefVectorTrackCursor angleCursor; /* +0x190, value +0x1A0 */
    union {
        SefVectorTrackCursor directionCursor; /* +0x1B0: cursor of the direction track, its value is direction */
        struct {
            unsigned char unmodeled_1B0[8];
            float age;                /* +0x1B8: also the time of the image animation */
            float life;               /* +0x1BC: life left in frames, 8192 or more for no end */
            AlignedVector4 direction; /* +0x1C0: direction of motion */
        };
    };
    union {
        SefColorTrackCursor colorCursor; /* +0x1D0 */
        struct {
            unsigned char unmodeled_1D0[8];
            short frame;      /* +0x1D8 */
            short parentPoint; /* +0x1DA: -1 for none */
            float motionTime; /* +0x1DC */
            int colorValue[4]; /* +0x1E0 */
        };
    };
    union {
        SefVectorTrackCursor partCursor; /* +0x1F0 */
        struct {
            unsigned char unmodeled_1F0[8];
            int flags;   /* +0x1F8 */
            int word1FC; /* +0x1FC */
            AlignedVector4 partValue; /* +0x200 */
        };
    };
    union {
        SefTrackCursor spinCursor; /* +0x210, the spin at +0x218 */
        struct {
            unsigned char unmodeled_210[8];
            float spin; /* +0x218 */
        };
    };
    union {
        SefTrackCursor speedCursor; /* +0x21C, the base speed at +0x224 */
        struct {
            unsigned char unmodeled_21C[8];
            float baseSpeed; /* +0x224 */
        };
    };
    SefKeyCursor alphaCursor; /* +0x228, the alpha at +0x22A */
    short emitStamps[32];     /* +0x230: emission stamps of the child lines of each slot place, -1 at birth */
} SefPoint;

/* The point pool: the head and tail of the free ring of sefPtFreeSlots, then the points. */
typedef struct SefPointPool {
    int freeHead;
    int freeTail;
    unsigned char unmodeled_08[0x10 - 0x08];
    SefPoint points[SEF_PT_POOL_COUNT];
} SefPointPool;

/* One timed event of a slot script (14 bytes in the effect file). */
typedef struct SefScriptEvent {
    short unk_00;
    short startTime;      /* +0x02: the time the event becomes due */
    short frame;          /* +0x04 */
    short link;           /* +0x06: index in the slot's lineHandles, -1 for none */
    short tag;            /* +0x08 */
    signed char count;    /* +0x0A */
    signed char flags;    /* +0x0B */
    signed char linkFlag; /* +0x0C */
    signed char kind;     /* +0x0D */
} SefScriptEvent;

/* A slot started without a script holds one of these markers in place of its events (the original stored 1 or 2). */
extern const SefScriptEvent x3_sefSlotScriptMarkers[3];
#define SEF_SLOT_SCRIPT_MARKER(n) (&x3_sefSlotScriptMarkers[(n)])

/* True when the events of a slot are a script and not null or a marker. */
static inline int SefSlotHasScript(const SefScriptEvent *events) {
    return events != 0 && events != SEF_SLOT_SCRIPT_MARKER(1) && events != SEF_SLOT_SCRIPT_MARKER(2);
}

/* One effect slot, 0x6C bytes in the original: a timed script of an effect with up to 32 line handles. A slot is
 * free while its events pointer is null. */
typedef struct SefEffectSlot {
    short lineHandles[32];        /* +0x00 */
    unsigned char lineTags[32];   /* +0x40 */
    const SefScriptEvent *events; /* +0x60: the events of the slot script, null for a free slot */
    unsigned int flags;           /* +0x64 */
    short effectKind;             /* +0x68 */
    signed char lineCount;        /* +0x6A: also the event cursor of the script */
    signed char timeScalePercent; /* +0x6B */
} SefEffectSlot;

/* The step of one update (sefKeyframeStepBlock): the step in thousandths of a frame (1000 is one frame), the step in
 * frames times the time scale of the studio camera, that times the speed of the current record (sdv's gSdvFrameDelta)
 * and that times the speed of the current point (the step of the track cursors). */
typedef struct SefKeyframeStepBlock {
    int stepThousandths; /* +0x00 */
    float frameStep;     /* +0x04 */
    float recordStep;    /* +0x08 */
    float trackStep;     /* +0x0C */
} SefKeyframeStepBlock;

extern SefKeyframeStepBlock x3_sefKeyframeStepBlock;

/* The pools (seft.c). */
extern SefLineData x3_sefLineDataPool[SEF_LINE_DATA_POOL_COUNT];
extern SefEffectSlot x3_sefEffectSlots[SEF_EFFECT_SLOT_POOL_COUNT];
extern SefPointPool x3_sefPointPool;
extern SefLineData *x3_sefLineDataRecords;
extern SefPointPool *x3_sefPtAllocatorState;

/* The point of a point handle, null for a handle out of the pool (sevGetPtAllocator2). */
SefPoint *x3_sevGetPtAllocator2(int allocatorIndex);
SefLineData *x3_sefGetLineAdr(int lineIndex);
SefEffectSlot *x3_sefGetEffectSlot(int effectIndex);

/*
 * PORT: values of the effects that a picture between two logic frames shows on their way (seft.c). A record keeps,
 * once per logic frame, the values as the logic frame left them, and the values of the logic frame before as its
 * start when it kept them then too. A picture at the part r below 1 puts in the value at r of the way from the
 * start to the logic frame's value and gives the logic frame's value back after its draw.
 */
#define SEF_SHOW_VALUES_MAX 12
#define SEF_SHOW_NONE (~0ull)
typedef struct SefShowKept {
    unsigned long long logic; /* the logic frame whose values end holds, SEF_SHOW_NONE for none */
    unsigned char paired;     /* start holds the values of the logic frame before */
    unsigned short put;       /* one bit per value that holds the picture's value now */
    float start[SEF_SHOW_VALUES_MAX];
    float end[SEF_SHOW_VALUES_MAX];
    float shown[SEF_SHOW_VALUES_MAX];
} SefShowKept;
/* Keeps the values as logic frame logic left them. */
void x3_sefShowKeep(SefShowKept *kept, float *const *values, int count, unsigned long long logic);
/* Puts in the values at r of their way; a value that something wrote after the keep is left as it is. */
void x3_sefShowPut(SefShowKept *kept, float *const *values, int count, float r);
/* Gives back the logic frame's values that the put changed and nothing wrote since. */
void x3_sefShowTake(SefShowKept *kept, float *const *values, int count);
/* A record that is taken anew: it has no values of the logic frame before. */
void x3_sefShowForget(SefShowKept *kept);
/* 1 when the values shown at r are not the logic frame's own; place is how far apart the places (values 0 to 2)
 * are. For the pose check. */
int x3_sefShowDiffers(const SefShowKept *kept, int count, float r, float *place);
/* The pose check of the effects (X3_STEP_POSE): at the start of logic frame logic, the values shown at the part
 * reached of the logic frame before must be that logic frame's. */
void x3_sefStepAudit(unsigned long long logic, float reached);
/* The parts of sefEffectTable.c: the emissions and the transform records of effect groups. */
void x3_sefGroupShowKeep(unsigned long long logic);
void x3_sefGroupShowPut(float r);
void x3_sefGroupShowTake(void);
void x3_sefGroupShowAudit(unsigned long long logic, float reached);
/* The parts of sdv.c: the alter trails. */
void x3_sdvShowKeep(unsigned long long logic);
void x3_sdvShowPut(float r);
void x3_sdvShowTake(void);
void x3_sdvShowAudit(unsigned long long logic, float reached);

typedef struct XglPacket XglPacket;
void x3_sceneShatterTransitionUpdate(XglPacket *packet);

#endif /* INCLUDE_MAIN_SEFT_H */
