#ifndef INCLUDE_MAIN_SEFLINKEDOBJECT_H
#define INCLUDE_MAIN_SEFLINKEDOBJECT_H

#include "shared.h"

#include "main/sefEffectRuntime.h"
#include "main/sefEffectTable.h"

struct XenoActor;

/* The setters of an effect handle (an effect record or a group, see SefEffectObject). A record keeps the value and
 * tells its keyed group, a group keeps it itself. */
void x3_sefHandleApplyFlags(SefEffectObject *effectObject, s32 flagMask, s32 linkedValue);
void x3_sefHandleSetSource(SefEffectObject *effectObject, struct XenoActor *sourceActor);
void x3_sefHandleSetTarget(SefEffectObject *effectObject, struct XenoActor *targetActor);
void x3_sefHandleSetSpeed(SefEffectObject *effectObject, f32 speed);
void x3_sefHandleSetPosition(SefEffectObject *effectObject, const void *position);
void x3_sefHandleSetRotation(SefEffectObject *effectObject, const void *rotationVector);
void x3_sefHandleSetScale(SefEffectObject *effectObject, const void *vector);
void x3_sefHandleSetColour(SefEffectObject *effectObject, const void *vector);
void x3_sefHandleSetAlpha(SefEffectObject *effectObject, f32 alpha);
void x3_sefHandleSetVisible(SefEffectObject *effectObject, s32 linkedValue);
void x3_sefHandleSetFrozen(SefEffectObject *effectObject, s32 linkEnabled);

/* The wrappers that apply the linked value or the link flag to the effects of an effect key or of a source actor. */
void x3_sefApplyLinkedFlagsByKey(s32 effectKey, s32 flagMask, s32 linkedValue);
void x3_sefApplyLinkedFlagsByGroup(struct XenoActor *sourceActor, s32 effectKey, s32 flagMask, s32 linkedValue);
void x3_objectApplyLinkedValue(s32 effectKey, s32 linkedValue);
void x3_objectApplyLinkedValueIndexed(struct XenoActor *sourceActor, s32 effectKey, s32 linkedValue);
void x3_objectApplyLinkedFlag(s32 effectKey, s32 linkEnabled);
void x3_objectApplyLinkedFlagIndexed(struct XenoActor *sourceActor, s32 effectKey, s32 linkEnabled);
s32 x3_sefGroupHasMatch(struct XenoActor *sourceActor, s32 effectKey);
void x3_sefReleaseGroupMatches(struct XenoActor *sourceActor, s32 effectKey);

/* The debris burst request: sefBurstRequestInit fills it with its defaults, sefSpawnDebris spawns it. */
void *x3_sefBurstRequestInit(SefBurstRequest *request);
void x3_sefSpawnDebris(SefBurstRequest *request, s32 spawnTotal);

void x3_sefResetWorldAndFiles(void);
void x3_sefEffectBufferClear(void);
void x3_sefBufferOwnedEffects(void);

/* Replays the buffered effects: each one with an effect key is respawned from its vectors and actors and runs for its
 * frames (20 frames at speed 10 when the fixed timing flag is set). Then sefRunCompactedEffects runs. */
void x3_sefReplayBufferedEffects(void);

/* The screen rectangle effect (ce100_042): spawn it for a rectangle of left, top, width and height, move a record to
 * another rectangle, release it. */
s32 x3_sefSpawnLinkedEffect(const s32 *rect, f32 scale);
void x3_sefSetRecordRect(const s32 *rect, s32 effectRecordIndex, f32 scale);
void x3_sefRectEffectRelease(s32 errorCode);

/* The screen-break transition. */
s32 x3_shatterTransitionDone(void);
void x3_shatterTransitionStart(void);

#endif /* INCLUDE_MAIN_SEFLINKEDOBJECT_H */
