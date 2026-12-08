#include "common.h"

#include "shared.h"
#include "quadword.h"
#include "vu0_macro.h"
#include "x3_original_defect.h"
#include "main/rg_dispmodel.h"

struct SefEffectObject;

void x3_sefHandleSetPosition(struct SefEffectObject *effect, const void *position);
void x3_sefHandleSetRotation(struct SefEffectObject *effect, const void *rotation);
void x3_sefHandleSetScale(struct SefEffectObject *effect, const void *scale);
void x3_locatorRecordSetPoints(LocatorRecord *locator, const Vector4 *firstPoint, const Vector4 *secondPoint);

/* The actor of a unit of a kind that has one. The original read the vectors of the actor through a null pointer when a
 * creator left the unit without one. */
static XenoActor *slotActor(RgDispModel *slot) {
    if (slot->actor == 0) {
        /* B8: a map unit setter reached a unit of a kind with an actor that has none, the original wrote through
         * a null pointer */
        X3_ORIGINAL_DEFECT(B8, "a map unit setter reached a unit that has no actor");
    }
    return slot->actor;
}

/* Writes the unit position (also into prevPosition, so it does not look as if it had moved) and forwards it by kind:
 * actor position, door or map flag part matrix row +0x30, locator line ends, or the linked effect (kind 0x4000). */
void x3_mapUnitSetPosition(RgDispModel *slot, AlignedVector4 *newPosition) {
    XenoActor *actor;
    AlignedVector4 shiftedPosition;

    QuadwordCopyT0(&slot->position, newPosition);
    QuadwordCopyT0(&slot->prevPosition, newPosition);
    switch (slot->spawnKind) {
    case 1:
    case 2:
    case 4:
        actor = slot->actor;
        if (actor != 0) {
            /* the head of the ground probe (the record and the previous record) is cleared when the unit is moved so
             * that the probe searches again from the new place */
            actor->collision->record = 0;
            actor->collision->previousRecord = 0;
        }
        actor = slotActor(slot);
        if (actor == 0) {
            return;
        }
        break;
    case 64:
    case 128:
    case 512:
    case 1024:
    case 0x8000:
    case 0x10000:
    case 16:
    case 0x20000:
        actor = slotActor(slot);
        if (actor == 0) {
            return;
        }
        break;
    case 256:
        actor = slotActor(slot);
        if (actor == 0) {
            return;
        }
        QuadwordCopyT0(&actor->position, newPosition);
        /* the translation row of the part matrix is (x, y, z, 1) of the new position */
        Vu0MMathSetTranslation(slot->block.door.matrix, newPosition);
        return;
    case 8192:
        actor = slotActor(slot);
        if (actor == 0) {
            return;
        }
        QuadwordCopyT0(&actor->position, newPosition);
        Vu0MMathSetTranslation(slot->block.mapPart.matrix, newPosition);
        return;
    case 4096:
        Vu0AddVectorXYZ(&shiftedPosition, newPosition, &slot->effectOffset);
        x3_locatorRecordSetPoints(&slot->block.locator, newPosition, &shiftedPosition);
        return;
    case 16384: x3_sefHandleSetPosition(slot->block.scriptEffect.effectObject, newPosition); return;
    default: return;
    }
    QuadwordCopyT0(&actor->position, newPosition);
}

/* Writes the unit rotation and forwards it to the effect (kind 0x4000) or to the actor (rotation at +0x50) of the other
 * kinds that have one. */
void x3_mapUnitSetRotation(RgDispModel *slot, AlignedVector4 *newRotation) {
    QuadwordCopyT0(&slot->rotation, newRotation);
    switch (slot->spawnKind) {
    case 16384: x3_sefHandleSetRotation(slot->block.scriptEffect.effectObject, newRotation); break;
    case 1:
    case 2:
    case 4:
    case 16:
    case 64:
    case 128:
    case 512:
    case 1024:
    case 32768:
    case 65536:
    case 131072:
        if (slotActor(slot) != 0) {
            QuadwordCopyT0(&slot->actor->rotation, newRotation);
        }
        break;
    }
}

/* Writes the unit scale and forwards it to the effect (kind 0x4000) or to the actor (scale at +0x80) of the kinds that
 * have one. */
void x3_mapUnitSetScale(RgDispModel *slot, AlignedVector4 *newScale) {
    QuadwordCopyT0(&slot->scale, newScale);
    switch (slot->spawnKind) {
    case 16384: x3_sefHandleSetScale(slot->block.scriptEffect.effectObject, newScale); break;
    case 1:
    case 2:
    case 4:
    case 16:
    case 64:
    case 128:
    case 512:
    case 1024:
    case 32768:
    case 65536:
    case 131072:
        if (slotActor(slot) != 0) {
            QuadwordCopyT0(&slot->actor->scale, newScale);
        }
        break;
    }
}
