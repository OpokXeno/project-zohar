#ifndef INCLUDE_MAIN_PICKUPHANDLERS_H
#define INCLUDE_MAIN_PICKUPHANDLERS_H

typedef int s32;

typedef float f32;

/* The pickup block at +0x150 of a map unit slot of kind 0x400 (rg_dispmodel.c, 0x230 bytes per slot); the field names
 * say nothing of what the fields hold, see the comments. */
typedef struct RgDispModelState {
    unsigned char unk_00[0x08];
    s32 itemKey; /* +0x08: the item key, the bit of the pickup bitmap */
    unsigned char unk_0C[0x10 - 0x0C];
    s32 category;   /* +0x10: the item category, 10 is money */
    s32 itemNumber; /* +0x14: the item number within the category */
    s32 quantity;   /* +0x18: the quantity added (for money the amount) */
    s32 nameText;   /* +0x1C: the name text of the item */
    unsigned char unk_20[0x24 - 0x20];
    s32 labelText; /* +0x24: the label text of the item */
    unsigned char unk_28[0x2C - 0x28];
    f32 scale;             /* +0x2C: the scale of the pickup (1 or 5) */
    s32 proximityCooldown; /* +0x30: the frame counter of the float and bounce handlers */
    f32 scaledThreshold;   /* +0x34: the lift per frame of the floating item, scale * 0.08 */
} RgDispModelState;

typedef struct RgDispActor {
    unsigned char unk_00[0x24];
    union { /* +0x24: kept as a union: alias set 0 decides the emitted reloads */
        f32 offsetY;
        s32 offsetYBits;
    };
    unsigned char unk_28[0x54 - 0x28];
    f32 sceneValue; /* +0x54, copied from the scene block */
} RgDispActor;

/* One map unit slot as pickupHandlers.c reads it. */
struct RgDispModel {
    s32 modelBits; /* +0x00: unit flags, bit 0x40 is the wake flag of a dormant pickup */
    unsigned char unk_04[0x18];
    s32 updateFnAddr; /* +0x1C, address of the per-frame update function, kept as an integer word */
    unsigned char unk_20[0x4];
    union { /* +0x24: an actor id, or the actor pointer (same word) */
        s32 actorId;
        RgDispActor *actor;
    };
    s32 argAt28; /* +0x28, passed to sbEventMessagePost */
    unsigned char unk_2C[0x40 - 0x2C];
    f32 position[3]; /* +0x40 */
    unsigned char unk_4C[0x12C - 0x4C];
    f32 effectScale; /* +0x12C: the vertical velocity of a falling or bouncing unit */
    f32 effectAlpha; /* +0x130: the damping of the bounce */
    f32 range;       /* +0x134: the reach of the unit */
    unsigned char unk_138[0x150 - 0x138];
    RgDispModelState block; /* +0x150 */
};

#endif /* INCLUDE_MAIN_PICKUPHANDLERS_H */
