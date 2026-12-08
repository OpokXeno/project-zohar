/* header_harvest: hand-maintained (the interaction targets of the player, main/interactTargets.c). */
#ifndef INCLUDE_MAIN_INTERACTTARGETS_H
#define INCLUDE_MAIN_INTERACTTARGETS_H

#include "shared.h"

struct RgDispModel;

/* One pending event: the key of the unit with the flag bits 0x40000000 (not yet sorted) and 0x20000000 (a person to
 * talk to), and the distance in thousandths. */
typedef struct InteractCandidate {
    s32 slotEventKind;
    s32 distanceMilli;
} InteractCandidate;

#define INTERACT_CANDIDATE_COUNT 20

void x3_interactTargetsRebuild(void);
s32 x3_interactTargetTest(struct RgDispModel *owner, struct RgDispModel *model);
s32 x3_interactTargetOcclusionClear(struct RgDispModel *owner, struct RgDispModel *model);
s32 x3_interactTargetPush(struct RgDispModel *owner, struct RgDispModel *model);
s32 x3_interactCandidatePush(s32 eventKind, f32 scale);
void x3_interactCandidatesSort(void);
s32 x3_eventCountGet(void);
/* Finds a pending event by key: mode 0 exact, 1 previous, 2 next, 3 the first entry. 0 when none. */
InteractCandidate *x3_interactTargetFind(s32 key, u32 selectionMode);
s32 x3_eventKeyApplyToRecord(s32 key);
void x3_interactTargetFrameDriver(void);
void x3_gameEnter(void);

#endif /* INCLUDE_MAIN_INTERACTTARGETS_H */
