/* header_harvest: hand-maintained (no TU of the harvest generates it; the sources include it directly). */
#ifndef INCLUDE_OV04_PLACED_RECORD_H
#define INCLUDE_OV04_PLACED_RECORD_H

#include "ov04/screen_mode_control.h"

/* One 0x80-byte record of the table at gPlacedRecordTable. */
typedef struct PlacedRecord {
    s16 kind;
    unsigned char unmodeled_02[0x2];
    f32 currentX;
    f32 currentY;
    unsigned char unmodeled_0C[0x4];
    f32 targetX; /* 0x10: currentX and currentY approach the target by the speed */
    f32 targetY;
    f32 speedX; /* 0x18 */
    f32 speedY;
    s16 alpha; /* 0x20: approaches targetAlpha by alphaSpeed, or 0 by 4 while fading out */
    unsigned char unmodeled_22[0x2];
    f32 targetAlpha; /* 0x24 */
    f32 alphaSpeed;
    f32 pulseScale; /* 0x2C: approaches targetPulseScale by pulseScaleSpeed */
    f32 targetPulseScale;
    f32 pulseScaleSpeed;
    unsigned char unmodeled_38[8];
    TransformPosition color;       /* 0x40 */
    TransformPosition targetColor; /* 0x50 */
    TransformPosition colorSpeed;  /* 0x60 */
    s16 fadeFrames;
    s16 lifetime;
    int depth; /* 0x74: z of the sprite */
    unsigned char unmodeled_78[0x8];
} PlacedRecord;

/* Where the image of a record kind is in the font texture. */
typedef struct RecordImage {
    int u;
    int v;
    int width;
    int height;
    int clut;
} RecordImage;

extern PlacedRecord *x3_gPlacedRecordTable;
extern RecordImage x3_gRecordImages[];

/* Constants of ov04/transform_pool.c. */
#define PLACED_RECORD_COUNT 126
#define PLACED_RECORD_FADE_FRAMES 8
#define TRANSFORM_PARTICLE_LIFETIME 30

#endif
