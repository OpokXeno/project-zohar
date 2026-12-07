/*
 * Battle TU 84: 0x00aad1c8..0x00aad248 (3 functions). Light and facing offset helpers of the E.S. battle
 * (RoboBattleState, BattleActor).
 */
#include "common.h"
#include "main/xgl_matrix_stack.h"
#include "shared.h"
#include "ov02/robo.h"
#include "ov02/robo_map.h"
#include "ov02/battleFogLight.h"

typedef int s32;
typedef unsigned char u8;
void x3_pxyModelRenderStateLoadLight(const void *lightSet);

/* Loads the current battle light set into the model render state. */
void x3_pxyLoadCurrentLight(void) {
    XenoLight *currentLight;
    currentLight = x3_lightBlockGet();
    x3_pxyModelRenderStateLoadLight(currentLight);
}

/* Clears applyFacingOffset (the word at +0x1B4) of the E.S. battle state. */
void x3_roboFacingOffsetClear(RoboBattleState *monsterRecord) {
    monsterRecord->applyFacingOffset.value = 0;
}

/* Stores the facing offset of the source E.S. actor toward the target actor's home position and sets the flag that
 * applies it. */
void x3_roboFacingOffsetSet(RoboBattleState *monsterRecord, BattleActor *sourceActor, BattleActor *targetActor) {
    Vector4 rotation;

    x3_xglVectorLookRotation(&rotation, &sourceActor->homePosition, &targetActor->homePosition);
    monsterRecord->facingOffset = rotation.y - sourceActor->homeRotation.vector.y;
    monsterRecord->applyFacingOffset.value = 1;
}
