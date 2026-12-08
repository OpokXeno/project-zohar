/* header_harvest: hand-maintained (its types and prototypes are written by hand; the harvest would drop them). */
#ifndef INCLUDE_OV04_ACTOR_H
#define INCLUDE_OV04_ACTOR_H

#include "ov04/screen_mode_control.h"
#include "main/xgl_2.h"
#include "ov04/board.h"

/* Functions of ov04/actor.c that other OV04 files call. */
void x3_actorTableReset(void);
void x3_actorTableQueryPosition(s16 actorIndex, EntryCoord *cell, f32 deltaX, f32 deltaY, f32 deltaZ);
void x3_actorTableRemoveRange(s16 first, s16 last);
int x3_actorTableSpawn(s16 character, signed char playSound);
void x3_actorTablePushOut(s16 actorIndex);
void x3_actorTableHurryLongestSpawn(void);
s16 x3_actorTableCountActive(void);
void x3_boardProjectToScreen(const Vector4 *query, ScreenVector4 *position);

void x3_actorTableStartAppear(s16 actorIndex);

void x3_actorTableEnterGoal(s16 actorIndex, EntryCoord *cell);

s32 x3_actorTableStepSpawn(s16 actorIndex);
f32 x3_liftBottomAtPoint(Vector4 *point, s16 liftIndex);
s32 x3_actorTableStepMotion(s16 actorIndex);
void x3_actorTableStartCharacterSwap(s16 actorIndex);
void x3_actorTablePushOutAll(void);
void x3_boardCellAtPosition(TransformPosition *position, EntryCoord *cell);
/* Empty debug-drawing hooks (lines, points, markers); the retail build draws nothing. */
void x3_debugDrawPoints(TransformPosition *points, TransformPosition *end, s32 count);
void x3_debugDrawMarker(TransformPosition *point, s32 kind, f32 scale);
void x3_debugDrawLine(TransformPosition *startPosition, TransformPosition *endPosition, s32 tickInterval);

f32 x3_actorTableStandHeight(s16 actorIndex, s16 standIndex);
void x3_debugDrawReset(void);
s32 x3_stageCheckGameOver(void);
void x3_boardCameraUpdate(void);

/* The header of the first file of an actor (0x20 bytes; not sure of its fields). */
typedef struct ActorFileHeaderA {
    int words[8];
} ActorFileHeaderA;

/* The header of the second file of an actor (0x18 bytes; not sure of its fields). */
typedef struct ActorFileHeaderB {
    int words[6];
} ActorFileHeaderB;

/* The two resource files of an actor: their file numbers, loaded data and payload headers (with a copy of each). */
typedef struct ActorFileSet {
    int fileNumberA;              /* 0x00 */
    int fileNumberB;              /* 0x04 */
    void *dataA;                  /* 0x08 */
    void *dataB;                  /* 0x0C */
    ActorFileHeaderA *headerA;    /* 0x10 */
    ActorFileHeaderA headerACopy; /* 0x14 */
    ActorFileHeaderB *headerB;    /* 0x34 */
    ActorFileHeaderB headerBCopy; /* 0x38 */
} ActorFileSet;

extern ActorFileSet *x3_gActorFiles;
void x3_actorFilesLoad(s16 index, int fileA, int fileB, signed char preloaded);

void x3_actorTableRemoveEntry(s16 actorIndex);
void x3_actorTableCreateEntry(s16 actorIndex, s16 character);

#endif
