#include "common.h"
#include "ov02/batNativesMapLook.h"
#include "ov02/battleFogLight.h"
#include "shared.h"
#include "main/sefSystemReset.h"

#include "main/xenoActor.h"
#include "ov02/battleMapRecord.h"
#include "ov02/unit_tbl.h"

struct XenoLight;
/* The fog set by the setFog native: gFogParams holds four floats (the fog parameters, written to the actor color) and
 * gFogColor the fog colour (written to colorBlock); unit_cmd.c copies them whole into every battle actor's color and
 * colorBlock. They are not a position and a direction. */
static DoublewordVector4 gFogParams;
static DoublewordVector4 gFogColor;
static XenoLight lightBlock;
void x3_xglLightSetDefaults(XenoLight *light);
void x3_pxyModelRenderStateLoadLight(XenoLight *light);

struct BattleUnit;

struct SbThread;
int x3_vmArgGet(struct SbThread *call, int index);
float x3_vmArgFloatGet(struct SbThread *call, int index);
/* batSetFog target flags: bit 0 fogs the monster actor, bit 1 fogs the side-two units. */
#define FOG_TARGET_MONS_ACTOR 1
#define FOG_TARGET_SIDE_TWO 2

/* Script native setFog: fills the fog parameters (arguments 2 to 5) and the fog colour (6 to 8), then fogs the units
 * that the flags select. */
int x3_batSetFog(struct SbThread *call) {
    int fogTargetFlags;

    fogTargetFlags = x3_vmArgGet(call, 1);
    gFogParams.vector.x = x3_vmArgFloatGet(call, 2);
    gFogParams.vector.y = x3_vmArgFloatGet(call, 3);
    gFogParams.vector.z = x3_vmArgFloatGet(call, 4);
    gFogParams.vector.w = x3_vmArgFloatGet(call, 5);
    gFogColor.vector.x = x3_vmArgGet(call, 6);
    gFogColor.vector.y = x3_vmArgGet(call, 7);
    gFogColor.vector.z = x3_vmArgGet(call, 8);
    if (fogTargetFlags & FOG_TARGET_MONS_ACTOR) {
        x3_monsActorSetFog(&gFogParams, &gFogColor);
    }
    if (fogTargetFlags & FOG_TARGET_SIDE_TWO) {
        x3_unitTblBodySetFog(&gFogParams, &gFogColor);
    }
    return 1;
}

/* Fogs the first active monster actor: sets its draw flag, copies the fog parameters into its colour and the fog colour
 * into its colour block, then sets the fog override. */
void x3_monsActorSetFog(DoublewordVector4 *pos, DoublewordVector4 *dir) {
    struct BattleMapRecord **activeSlots;
    struct XenoActor *actor;

    x3_battleMapActiveGet(&activeSlots);
    actor = activeSlots[0]->actor;
    actor->drawFlags |= 1;
    actor->fogDistances[0] = pos->vector.x;
    actor->fogDistances[1] = pos->vector.y;
    actor->fogDistances[2] = pos->vector.z;
    actor->fogDistances[3] = pos->vector.w;
    actor->colorBlock[0] = dir->vector.x;
    actor->colorBlock[1] = dir->vector.y;
    actor->colorBlock[2] = dir->vector.z;
    x3_sefSetFogOverride(&pos->vector, &dir->vector);
}

/* Fogs every unit of side 2: each non-null unit's actor gets the flag bit and the fog parameters and colour. */
void x3_unitTblBodySetFog(DoublewordVector4 *pos, DoublewordVector4 *dir) {
    BattleUnit **units;
    BattleUnit *battleUnit;
    struct XenoActor *actor;
    int sideTwoUnitCount;
    int i;

    sideTwoUnitCount = x3_unitTblGet(2, &units);
    for (i = 0; i < sideTwoUnitCount; i++) {
        battleUnit = units[i];
        if (battleUnit != 0) {
            actor = battleUnit->motionActor;
            actor->drawFlags |= 1;
            actor->fogDistances[0] = pos->vector.x;
            actor->fogDistances[1] = pos->vector.y;
            actor->fogDistances[2] = pos->vector.z;
            actor->fogDistances[3] = pos->vector.w;
            actor->colorBlock[0] = dir->vector.x;
            actor->colorBlock[1] = dir->vector.y;
            actor->colorBlock[2] = dir->vector.z;
        }
    }
}

/* Hands out the addresses of the fog parameter and fog colour vectors through its out-pointers. */
void x3_batFogGet(DoublewordVector4 **pos, DoublewordVector4 **dir) {
    *pos = &gFogParams;
    *dir = &gFogColor;
}

/* Script native batInitLight: resets the light block to the defaults and loads it into the render state, then
 * returns 1. */
int x3_batInitLight(void) {
    XenoLight *light;

    light = x3_lightBlockGet();
    x3_xglLightSetDefaults(light);
    x3_pxyModelRenderStateLoadLight(light);
    return 1;
}

/* Returns the light block that batInitLight and runtime.setLight start from. */
XenoLight *x3_lightBlockGet(void) {
    return &lightBlock;
}

#include "quadword.h"
#include "vu0_macro.h"
#include "main/sv_get_image_item.h"

int x3_vmArgTagIsZero(struct SbThread *call, int index);

/* bat.setLight kinds: 0-2 the directional lights (sDir/sCol 0-2), 3 the view light (sDir 6, sCol 6), 4 the lower
 * ambient colour (sCol 7), 5-7 the shadow directions (sSha 0-2). */
#define LIGHT_KIND_VIEW 3
#define LIGHT_KIND_AMBIENT_LOWER 4
#define LIGHT_KIND_SHADOW 5

/* One quadword copy. An inline function, not the macro directly: its asm keeps one source line for every caller, so
 * the compiler merges the three identical bodies of kinds 0-2 after register allocation. */
static inline void lightCopy(Vector4 *lightVector, AlignedVector4 *valueVector) {
    QuadwordCopyT0(lightVector, valueVector);
}

/* Script native setLight: writes one light (kind 0-7, see above) from the call's colour and direction arguments
 * into the light block, then loads the block into the render state and the side-two units. */
int x3_batSetLight(struct SbThread *call) {
    XglLightSet *light;
    AlignedVector4 color;
    AlignedVector4 direction;
    AlignedVector4 *directionSource;
    int lightKind;
    int shadowIndex;

    light = (XglLightSet *)x3_lightBlockGet();
    Vu0SetOrigin(&color);
    Vu0SetOrigin(&direction);
    lightKind = x3_vmArgGet(call, 1);
    color.x = x3_vmArgGet(call, 2) * (1.0f / 255.0f);
    color.y = x3_vmArgGet(call, 3) * (1.0f / 255.0f);
    color.z = x3_vmArgGet(call, 4) * (1.0f / 255.0f);
    direction.x = x3_vmArgFloatGet(call, 5);
    direction.y = x3_vmArgFloatGet(call, 6);
    direction.z = x3_vmArgFloatGet(call, 7);
    /* The copies below go through this pointer: the &direction above then stays a block-local pseudo in $16. */
    directionSource = &direction;
    if (x3_vmArgTagIsZero(call, 2)) {
        color.x = 0.5f;
        color.y = 0.5f;
        color.z = 0.5f;
    }
    if (x3_vmArgTagIsZero(call, 5)) {
        direction.x = 0.0f;
        direction.y = 0.0f;
        direction.z = 1.0f;
    }
    /* Kinds 0-2 as three identical bodies (merged by the compiler): their extra uses raise the priority of dir. */
    switch (lightKind) {
    case 0:
        lightCopy((Vector4 *)light->directions[lightKind], directionSource);
        lightCopy((Vector4 *)light->colors[lightKind], &color);
        break;
    case 1:
        lightCopy((Vector4 *)light->directions[lightKind], directionSource);
        lightCopy((Vector4 *)light->colors[lightKind], &color);
        break;
    case 2:
        lightCopy((Vector4 *)light->directions[lightKind], directionSource);
        lightCopy((Vector4 *)light->colors[lightKind], &color);
        break;
    case LIGHT_KIND_VIEW:
        lightCopy(&light->viewDirection, directionSource);
        lightCopy(&light->ambientColor, &color);
        break;
    case LIGHT_KIND_AMBIENT_LOWER: lightCopy(&light->ambientColorLower, &color); break;
    case LIGHT_KIND_SHADOW:
    case LIGHT_KIND_SHADOW + 1:
    case LIGHT_KIND_SHADOW + 2:
        shadowIndex = lightKind - LIGHT_KIND_SHADOW;
        lightCopy(&light->shadows[shadowIndex], directionSource);
        if (x3_vmArgTagIsZero(call, 2) || x3_vmArgTagIsZero(call, 5)) {
            light->shadows[shadowIndex].w = 0.0f;
        }
        break;
    }
    x3_pxyModelRenderStateLoadLight((XenoLight *)light);
    x3_unitTblBodySetLight((XenoLight *)light);
    return 1;
}

/* .bss: the uninitialized data of this file, in address order. */
static XenoLight lightBlock;
static DoublewordVector4 gFogParams;
static DoublewordVector4 gFogColor;
