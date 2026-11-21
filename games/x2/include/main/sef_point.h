#ifndef INCLUDE_MAIN_SEF_POINT_H
#define INCLUDE_MAIN_SEF_POINT_H

/*
 * The records of the effect library that sef.c owns and sv_get_image_item.c draws: the line-data record
 * (SefLocalData, one per line of an effect) and the point record (SefPoint, one particle of a line), with
 * the track cursors and image packets they hold. The offsets in the comments are the original's.
 *
 * These definitions are the same as the ones in src/main/sef.c, which still keeps its own copy: sef.c is to
 * include this header and drop that copy, so that one definition remains.
 */

#include "shared.h"

/* Particles per line-data record. */
#define SEF_LINE_PARTICLE_COUNT 0x100
/* Image packets of a line, and the alternative ones. */
#define SEF_IMAGE_PACKET_COUNT 30
#define SEF_ALT_PACKET_COUNT 8

/* A track's cursor: the current key index, the sampled value and the
 * playback frame (float). */
typedef struct SefKeyCursor {
    short index;          /* +0x00 */
    unsigned short value; /* +0x02 */
    float frame;          /* +0x04 */
} SefKeyCursor;

/* One 8-byte record of a keyed track: the key is compared with the integer
 * time, 0x400 ends the track, link is the index of the next key (-1 when the
 * track stops there), value is the sample the key holds. */
typedef struct SefTrackKey {
    short key;
    unsigned short link;
    float value;
} SefTrackKey;

/* A track cursor: the key index it is on, the running time and the
 * interpolated samples the track readers store. */
typedef struct SefTrackCursor {
    short index;
    short sampled_s16;
    float time;
    float sampled;
} SefTrackCursor;

typedef struct SefTrackKey16 {
    float value[3]; /* +0x00 */
    short key;
    signed char link;
    unsigned char unmodeled_00f[1];
} SefTrackKey16;

/* A vector track's cursor: the track cursor, a word the track does not use (the records that hold a cursor keep a
 * value of their own there), then the sampled vector the track writes at +0x10. */
typedef struct SefVectorTrackCursor {
    SefTrackCursor track; /* +0x00 */
    unsigned char unmodeled_00c[0x10 - 0x0c];
    Vector4 value; /* +0x10 */
} SefVectorTrackCursor;

/* A colour track's cursor: the track cursor, then the four integer colour
 * lanes sefSampleColorTrack writes at +0x10. */
typedef struct SefColorTrackCursor {
    SefTrackCursor track; /* +0x00 */
    unsigned char unmodeled_00c[0x10 - 0x0c];
    int color[4]; /* +0x10 */
} SefColorTrackCursor;

/* One image packet of a line (sefAnalyzeAnim fills it): the scaled size, the image and palette data, the texture of
 * the pair, the key time, the flags and the resource kind. sefStepCurveTrack walks the packets as the segments of the
 * line's curve (time is the segment's end), and a point's motion state is the packet its cursor is on (resourceKind 4
 * keeps the rotation fixed). */
typedef struct SefImagePacket {
    float scaledWidth;           /* +0x00 */
    float scaledHeight;          /* +0x04 */
    const void *image;           /* +0x08 */
    const void *palette;         /* +0x0c */
    unsigned long long tex0;     /* +0x10: the texture word of the pair; see sefSetImageTexture */
    float time;                  /* +0x18 */
    unsigned short flags;        /* +0x1c */
    unsigned short resourceKind; /* +0x1e */
} SefImagePacket;

/* One 12-byte key of a curve: key is its time (0x400 ends the curve), link
 * the index the cursor jumps to (negative values mean the cursor steps to the
 * next key, or holds). */
typedef struct SefCurveKey {
    short key;        /* +0x00 */
    signed char link; /* +0x02 */
    unsigned char unmodeled_003[9];
} SefCurveKey;

/* One 12-byte entry of an object's animation list (SefAnalyzeRecord): time is the
 * key, 1024 ends the list; the flags byte is read from the list head only. */
typedef struct SefAnalyzeRecord {
    short time; /* +0x00 */
    unsigned char unmodeled_002[1];
    unsigned char flags; /* +0x03 */
    short imageId;       /* +0x04 */
    short altImageId;    /* +0x06 */
    short imageId2;      /* +0x08 */
    short altImageId2;   /* +0x0a */
} SefAnalyzeRecord;

/*
 * One line-data record (0x8B0 bytes in the original; the offsets in the comments are the original's). The key tables
 * point into the loaded effect data; the cursors of the line's own tracks sit in the record.
 */
typedef struct SefLocalData {
    Matrix4 matrix;       /* +0x000 */
    Vector4 emitPosition; /* +0x040: where the next point starts; sefGetStartPos adds it */
    unsigned char unmodeled_050[0x10];
    Vector4 emitVelocity; /* +0x060: sefGetTargetPos adds it */
    unsigned char unmodeled_070[0x10];
    Vector4 direction; /* +0x080: the constant direction; a point copies it when the line's flags have bit 0x2 */
    unsigned char unmodeled_090[0x10];
    Vector4 noise;    /* +0x0a0: noise offset scaled by the position keys' header */
    Vector4 position; /* +0x0b0 */
    union {
        Vector4 drift;      /* +0x0c0: added to the attached points' positions */
        Vector4 velocity;   /* +0x0c0: the motion of a line placed on a point */
        Vector4 emitOffset; /* +0x0c0 */
    };
    union {
        SefVectorTrackCursor positionCursor; /* +0x0d0: the cursor of keys[0] */
        struct {
            unsigned char unmodeled_0d0[8];
            float scaleTime; /* +0x0d8: the header value of the size keys; also the spin range of the points */
            unsigned char unmodeled_0dc[4];
            Vector4 positionValue; /* +0x0e0: constant value of the position keys */
        };
    };
    union {
        SefVectorTrackCursor velocityCursor; /* +0x0f0: the cursor of keys[2] */
        struct {
            unsigned char unmodeled_0f0[8];
            short directionMode; /* +0x0f8 */
            unsigned char unmodeled_0fa[6];
            Vector4 velocityValue; /* +0x100: constant value of keys[2] */
        };
    };
    unsigned char unmodeled_110[0x118 - 0x110];
    int constantKeys; /* +0x118: one bit per constant local key table; the line's flags for its points */
    unsigned char unmodeled_11c[0x130 - 0x11c];
    union {
        SefVectorTrackCursor rotationCursor; /* +0x130: the cursor of keys[1] */
        struct {
            unsigned char unmodeled_130[0x10];
            Vector4 rotationValue; /* +0x140: constant value of keys[1]; the size of the start shape */
        };
    };
    union {
        SefVectorTrackCursor scaleCursor; /* +0x150: the cursor of keys[3] */
        struct {
            unsigned char unmodeled_150[0x10];
            Vector4 scaleValue; /* +0x160: constant value of keys[3]; the size of the target shape */
        };
    };
    union {
        SefKeyCursor emitCountCursor; /* +0x170: the cursor of keys[5] */
        struct {
            unsigned char unmodeled_170[2];
            short pointsPerEmit; /* +0x172 */
        };
    };
    union {
        SefKeyCursor emitIntervalCursor; /* +0x178: the cursor of keys[6] */
        struct {
            unsigned char unmodeled_178[2];
            short emitInterval; /* +0x17a */
        };
    };
    SefTrackKey16 *keys[7]; /* +0x180: position, rotation, velocity, scale, direction, emit count, emit interval */
    union {
        SefTrackKey16 *images;        /* +0x19c: image list, its header vector precedes it */
        SefCurveKey *curveKeys;       /* the same list as the keys of the line's curve */
        SefAnalyzeRecord *animRecords; /* the same list as sefAnalyzeAnim reads it */
    };
    DoublewordVector4 imageOffset;                    /* +0x1a0 */
    SefImagePacket packets[SEF_IMAGE_PACKET_COUNT];  /* +0x1b0: packets[0].flags and resourceKind are the line's image
                                                        flags and image kind */
    SefImagePacket altPackets[SEF_ALT_PACKET_COUNT]; /* +0x570 */
    SefTrackKey16 *scaleKeys;                         /* +0x670 */
    SefTrackKey16 *angleKeys;                         /* +0x674: its header shorts sit before the first key */
    SefTrackKey16 *colorKeys;                         /* +0x678 */
    SefTrackKey *alphaKeys;                           /* +0x67c */
    SefTrackKey *spinKeys;                            /* +0x680 */
    SefTrackKey16 *partKeys;                          /* +0x684 */
    SefTrackKey *sizeKeys;                            /* +0x688 */
    short pointLife;                                  /* +0x68c: point life in frames */
    short speedVariation;                             /* +0x68e: speed variation of the points */
    float gravity;                                    /* +0x690 */
    float height;                                     /* +0x694 */
    float startFrame;                                 /* +0x698 */
    float frame;                                      /* +0x69c */
    short pointHandles[SEF_LINE_PARTICLE_COUNT];      /* +0x6a0 */
    short emitFrame;                                  /* +0x8a0: frame of the last emission */
    short cursor;                                     /* +0x8a2 */
    short in_use;                                     /* +0x8a4 */
    short pointCount;                                 /* +0x8a6: live point count, returned by sefExecLineLocalData */
    short collision;                                  /* +0x8a8 */
    short count;                                      /* +0x8aa */
    unsigned char link;                               /* +0x8ac */
    unsigned char mode;                               /* +0x8ad */
    unsigned char unmodeled_8ae[2];
} SefLocalData;

/* A word the original reads either as a float or as an int. */
typedef union SefWord {
    float f;
    int i;
} SefWord;

/* A point's integer colour, copied whole from its colour cursor. */
typedef union SefPointColor {
    int lane[4];
} SefPointColor;

/* The segment cursor of a point's curve track: the key index and the image packets it points at in each table of the
 * line. segment_a is also the point's motion state. */
typedef struct SefCurveCursor {
    int index; /* +0x00 */
    unsigned char unmodeled_004[4];
    SefImagePacket *segment_a; /* +0x08 */
    SefImagePacket *segment_b; /* +0x0c */
} SefCurveCursor;

/*
 * One point (particle) of a line, a record of the point pool. 0x2C0 bytes in the original; the offsets in the
 * comments are the original's. The cursors of the point's tracks sit in the record, each followed by the value the
 * track samples; the words a track does not use hold other values of the point.
 */
typedef struct SefPoint {
    Matrix4 matrix; /* +0x000: the point's transform; its rows are the axes the part placement uses */
    union {
        Matrix4 local_matrix; /* +0x040: MMathRotateMatrixYXZ fills all four rows */
        struct {
            Vector4 local_rows[3]; /* +0x040 */
            Vector4 velocity;      /* +0x070: row 3 of local_matrix */
        };
    };
    Vector4 rotated_rows[3];  /* +0x080 */
    Vector4 origin;           /* +0x0b0: the start position at creation */
    Matrix4 cached_matrix;    /* +0x0c0 */
    Matrix4 part_matrix;      /* +0x100 */
    Vector4 position;         /* +0x140 */
    Vector4 targetPosition;   /* +0x150 */
    Vector4 scale;            /* +0x160 */
    Vector4 pointVelocity;    /* +0x170 */
    Vector4 lastDisplacement; /* +0x180 */
    Vector4 offset;           /* +0x190: position relative to the line point */
    union {
        Vector4 sizeScale; /* +0x1a0 */
        Vector4 baseScale;
    };
    Vector4 colorScale;   /* +0x1b0 */
    Vector4 colorBase;    /* +0x1c0 */
    SefPointColor color;  /* +0x1d0 */
    SefCurveCursor curve; /* +0x1e0 */
    Vector4 drift;        /* +0x1f0 */
    union {
        SefVectorTrackCursor scaleCursor; /* +0x200 */
        struct {
            unsigned char unmodeled_200[8];
            float spin; /* +0x208: the random spin added to the spin speed */
        };
        struct {
            SefTrackCursor scaleTrack;
            float speed; /* +0x20c */
            union {
                Vector4 scaleValue; /* +0x210 */
                Vector4 scaleKeyValue;
            };
        };
    };
    union {
        SefVectorTrackCursor angleCursor; /* +0x220 */
        struct {
            unsigned char unmodeled_220[8];
            float angle_base; /* +0x228 */
            unsigned char unmodeled_22c[4];
            Vector4 angles; /* +0x230 */
        };
    };
    union {
        SefVectorTrackCursor directionCursor; /* +0x240 */
        struct {
            short directionIndex; /* +0x240 */
            short unmodeled_242;
            float directionTime; /* +0x244 */
            float age;           /* +0x248: also the time of the point's curve track */
            union {
                float life;  /* +0x24c */
                SefWord frame;
            };
            Vector4 direction; /* +0x250: the direction vector */
        };
    };
    union {
        SefColorTrackCursor colorCursor; /* +0x260 */
        struct {
            short colorIndex; /* +0x260 */
            short unmodeled_262;
            float colorTime; /* +0x264 */
            short keyFrame;  /* +0x268 */
            union {
                short kind; /* +0x26a: the linked point's handle */
                short link;
            };
            float time; /* +0x26c */
            union {
                SefPointColor colorValue; /* +0x270 */
                int colorLanes[4];
            };
        };
    };
    union {
        SefVectorTrackCursor partCursor; /* +0x280 */
        struct {
            unsigned char unmodeled_280[8];
            int flags;              /* +0x288 */
            SefWord textureIndex;   /* +0x28c */
            Vector4 point;          /* +0x290 */
        };
    };
    SefTrackCursor spinTrack; /* +0x2a0 */
    union {
        SefTrackCursor sizeTrack; /* +0x2ac */
        struct {
            unsigned char unmodeled_2ac[8];
            float spinSpeed; /* +0x2b4 */
        };
    };
    union {
        SefTrackCursor alphaTrack; /* +0x2b8 */
        struct {
            unsigned char unmodeled_2b8[2];
            short textureFrame; /* +0x2ba */
        };
    };
} SefPoint;

#endif /* INCLUDE_MAIN_SEF_POINT_H */
