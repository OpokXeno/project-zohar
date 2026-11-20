#ifndef INCLUDE_MAIN_UWAMONO_RECORD_H
#define INCLUDE_MAIN_UWAMONO_RECORD_H

#include "shared.h"

struct XenoActor;

/* Functions of src/main/uwamono_record.c: the selection, pairing and pickup logic of the uwamono records. */

int x2_uwamonoCountLeadingInUse(void);
void x2_uwamonoReleaseRecord(int index);
int x2_uwamonoFindRecord(int kind, int key);
int x2_uwamonoStateCountLeading(void);
int x2_uwamonoCountInReach(void);
int x2_uwamonoFindNearest(void);
short x2_uwamonoFindSelected(void);
void x2_UnlockMapUnit(void);
void x2_uwamonoUpdateInReach(struct XenoActor *actor, int index);
void x2_uwamonoMoveSelection(int step);
int x2_uwamonoIsActorInCells(int index);
int x2_uwamonoFindEntry(int key);
float x2_uwamonoGetEntryPose(int key, float *out);
void x2_uwamonoSetPairMode(int index, int mode);
void x2_uwamonoStartPairMove(int index, int mode, int duration);
int x2_uwamonoFindTalkTarget(struct XenoActor *subject, float range);
void x2_uwamonoStartItemFlight(int index);
void x2_uwamonoUpdateItemPickups(void);
void x2_uwamonoTriggerRecord(int index);
void x2_uwamonoResetPoints(void);
void x2_uwamonoAddPoint(Vector4 *position, int key, float value);
void x2_uwamonoUpdatePoints(void);
int x2_uwamonoGetNearbyUnitType(void);

#endif /* INCLUDE_MAIN_UWAMONO_RECORD_H */
