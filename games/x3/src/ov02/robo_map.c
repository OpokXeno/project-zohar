/*
 * Battle TU 83: 0x00aace98..0x00aad1c8 (9 functions). The battle map record: its model, light directions, field type
 * and transform.
 */
#include "common.h"
#include "main/sv_get_image_item.h"
void x3_xglLightSetDefaults(XglLightSet *lightSet);
#include "ov02/robo.h"
#include "ov02/robo_param.h"
#include "ov02/robo_motion.h"
#include "ov02/robo_order.h"
#include "ov02/robo_cmd.h"
#include "ov02/robo_deadseq.h"
#include "ov02/robo_history.h"
#include "ov02/robo_kaogura.h"
#include "ov02/robo_menu.h"
#include "ov02/robo_pos.h"
#include "ov02/robo_script.h"
#include "ov02/robo_state.h"
#include "ov02/robo_think.h"
#include "ov02/robo_attackseq.h"
#include "ov02/robo_attackseq_state.h"
#include "ov02/robo_unit_natives.h"
#include "ov02/roboFacing.h"
#include <stdint.h>
#include "quadword.h"
#include "main/xgl_camera.h"
#include "main/xc_decode.h"
#include "main/assert_fail.h"
#include "ov02/robo_map.h"
#include "ov02/robo_battle.h"
#include "ov02/battle_sound_slots.h"
#include "ov02/battleMapRecord.h"
#include "ov02/robo_res.h"
#include "ov02/sound_effect.h"
#include "main/xeno_actor_motion.h"
#include "main/runtime.h"

typedef int s32;
typedef float f32;
typedef unsigned int u32;
typedef unsigned char u8;


/* Clears the battle map record, stores the map model name, sets position and rotation to the zero vector (default
 * spring offset) and spawns the map model. */
void x3_roboMapInit(RoboBattleState *mapRecord, s32 modelKey) {

    memset(mapRecord, 0, sizeof(RoboBattleState));
    mapRecord->modelKey = modelKey;
    QuadwordCopy(&mapRecord->position, &x3_gDefaultSpringOffset);
    QuadwordCopy(&mapRecord->rotation, &x3_gDefaultSpringOffset);
    x3_roboMapSpawnModel(mapRecord);
}

/* Stores the field type of the map record (the value of the native mapFieldType). */
void x3_roboMapSetFieldType(RoboBattleState *actor, s32 battleMode) {
    actor->battleMode = battleMode;
}

/* Copies a 16-byte position into the map record (+0x10). */
void x3_roboMapSetPosition(RoboBattleState *actor, const Vector4 *srcVector) {
    QuadwordCopy(&actor->position, srcVector);
}

/* Sets the yaw of the map record. */
void x3_roboMapSetYaw(RoboBattleState *actor, f32 rotationY) {
    actor->rotation.y = rotationY;
}

/* Sets the pitch and the yaw of the map record (the native mapAngle). */
void x3_roboMapSetAngles(RoboBattleState *actor, f32 rotationX, f32 rotationY) {
    actor->rotation.x = rotationX;
    actor->rotation.y = rotationY;
}

/* True when the field type (1 or 2) of the battle's own map record makes every unit fly. It reads the current state
 * block itself, not the one passed in (every call site passes one). Tried: the plain
 * `return (u32)(mapRecord->battleMode - 1) < 2;` is 4 words, the original is 10 (it calls roboBattleStateBlockGet). */
s32 x3_roboMapIsAirField(RoboBattleState *unused) {
    return (x3_roboBattleStateBlockGet()->battleMode - 1) < 2U;
}

/* Not declared in main/xc_decode.h: the definition's envelope parameter type (XcBlockEnvelope) is private to
 * xc_decode.c, and each caller reads the payload through its own view (XcPayloadLinks here; PayloadBlock,
 * XcPayloadSections and others elsewhere), so the pointee types differ between TUs. */
void x3_cfeDirectionFromAngles(float *direction, const float *angles);

/* Spawns the map's model (the engine calls it a monster), attaches the sections of its model payload to the actor and
 * sets up the four light directions of the record's light set (angles in radians). */
void x3_roboMapSpawnModel(RoboBattleState *mapRecord) {
    XenoLight *light = &mapRecord->light;
    XenoActor *actor;
    XcPayloadLinks *modelPayload;
    XcPayloadLinks *links;
    void *fourthSection;

    mapRecord->monster = x3_battleMapRecordCreate(mapRecord->modelKey);
    actor = mapRecord->monster->actor;
    x3_xglLightSetDefaults((XglLightSet *)light); /* XenoLight is the partial view of the same 0x180-byte light set */
    /* The model key is the 32-bit tag word of the model's pool block, which holds the payload. */
    if (x3_xcLocatePayload(&modelPayload, (u8 *)x3_RgDispModelFindByName(mapRecord->modelKey)) == 0) {
        x3_assertFailed("bSuccess", "robo_map.euc.c", 127);
    }
    /* The local copy: reading `payload` directly was compiled and is 112 words instead of 114. */
    links = modelPayload;
    actor->rsrc[XAct_Rsrc_MDL] = links->firstPresent != 0 ? (u8 *)links + links->firstOffset : 0;
    actor->rsrc[XAct_Rsrc_TEX] = links->secondPresent != 0 ? (u8 *)links + links->secondOffset : 0;
    fourthSection = links->fourthPresent != 0 ? (u8 *)links + links->fourthOffset : 0;
    if (fourthSection != 0) {
        x3_seLoadEventBank(fourthSection);
    }
    actor->shadowKind = 0;
    actor->unmodeled_0a0 = 0.4f;
    x3_XenoActorRebuildBuffers(actor);

    light->directions[0][1] = 1.57079637f;
    light->directions[0][0] = -1.30899692f;
    light->directions[0][3] = 1.0f;
    x3_cfeDirectionFromAngles(light->directions[0], light->directions[0]);

    light->directions[1][0] = -0.785398185f;
    light->directions[1][1] = 4.71238899f;
    light->directions[1][3] = 1.0f;
    x3_cfeDirectionFromAngles(light->directions[1], light->directions[1]);

    light->directions[2][0] = -0.785398185f;
    light->directions[2][1] = 0.0f;
    light->directions[2][3] = 1.0f;
    x3_cfeDirectionFromAngles(light->directions[2], light->directions[2]);

    light->fourthDirection[0] = -1.30899692f;
    light->fourthDirection[1] = 0.34906587f;
    light->fourthDirection[3] = 1.0f;
    x3_cfeDirectionFromAngles(light->fourthDirection, light->fourthDirection);

    x3_battleMapShowActor(mapRecord->monster);
}

/* Stops the battle sound, releases the record's monster and clears the record. */
void x3_roboMapDestroy(RoboBattleState *mapRecord) {
    BattleMapRecord *releasedMonster;

    x3_soundSlotStopEvent();
    releasedMonster = mapRecord->monster;
    if (releasedMonster != 0) {
        x3_battleMapRelease(releasedMonster);
    }
    memset(mapRecord, 0, sizeof(RoboBattleState));
}

/* Copies x, y and z, leaving the destination w. With the three assignments written out in roboMapApplyTransform it
 * differs by 14 words (21 words instead of 22). */
static inline void vectorSetXYZ(DoublewordAlignedVector4 *dstVector, const Vector4 *srcVector) {
    dstVector->x = srcVector->x;
    dstVector->y = srcVector->y;
    dstVector->z = srcVector->z;
}

/* Copies the record's position and rotation to its monster actor; the y rotation drops the facing offset when it is
 * set. */
void x3_roboMapApplyTransform(RoboBattleState *mapRecord) {
    XenoActor *actor;

    if (mapRecord->monster != 0) {
        actor = mapRecord->monster->actor;
        vectorSetXYZ(&actor->position, &mapRecord->position);
        actor->rotation.x = mapRecord->rotation.x;
        actor->rotation.y = mapRecord->rotation.y;
        if (mapRecord->applyFacingOffset.value != 0) {
            actor->rotation.y -= mapRecord->facingOffset;
        }
    }
}
