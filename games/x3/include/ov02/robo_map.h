/* header_harvest: hand-maintained (X3 express integration; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_OV02_ROBO_MAP_H
#define INCLUDE_OV02_ROBO_MAP_H

/* The battle map record of ov02/robo_map (the engine's monster record reused for the map), also written by
 * ov02/monster_facing. */

#include "main/xenoActor.h"
#include "ov02/battleMapRecord.h"

typedef struct RoboBattleState {
    BattleMapRecord *monster; /* +0x00: the spawned map model record (the engine calls it a monster) */
    int modelKey;             /* the tag word of the map model's pool block (the original typed it as a name string) */
    unsigned char unk_08[0x8];
    Vector4 position; /* +0x10: copied to the monster actor's position */
    Vector4 rotation; /* +0x20: x and y are copied to the actor's rotation */
    XenoLight light;  /* +0x30 */
    int battleMode;   /* +0x1B0: the field type (native mapFieldType); 1 and 2 make every unit fly */
    /* +0x1B4: non-zero while facingOffset is applied. The union is a codegen device: with a plain int,
       roboMapApplyTransform (ov02/robo_map) differs by 14 words (21 words instead of 22: the read moves ahead of the
       store to rotation.y). */
    union {
        int value;
        unsigned char bytes[4];
    } applyFacingOffset;
    float facingOffset; /* +0x1B8: subtracted from rotation.y for the actor */
    unsigned char unk_1BC[0x4];
} RoboBattleState;

/* True while the field type of roboBattleStateBlockGet() is 1 or 2 (every unit flies). The parameter is not read. */
int x3_roboMapIsAirField(RoboBattleState *state);

/* Functions of ov02/robo_map. */
void x3_roboMapInit(RoboBattleState *mapRecord, s32 modelKey);
void x3_roboMapSetFieldType(RoboBattleState *actor, s32 battleMode);
void x3_roboMapSetPosition(RoboBattleState *actor, const Vector4 *srcVector);
void x3_roboMapSetYaw(RoboBattleState *actor, f32 rotationY);
void x3_roboMapSetAngles(RoboBattleState *actor, f32 rotationX, f32 rotationY);
void x3_roboMapSpawnModel(RoboBattleState *mapRecord);
void x3_roboMapDestroy(RoboBattleState *mapRecord);
void x3_roboMapApplyTransform(RoboBattleState *mapRecord);

#endif /* INCLUDE_OV02_ROBO_MAP_H */
