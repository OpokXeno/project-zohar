#ifndef INCLUDE_MAIN_FIELD_STEP_H
#define INCLUDE_MAIN_FIELD_STEP_H

#include "main/act_1.h"

/*
 * Movement on the pieces of a frame. A mover runs its whole logic frame step on the piece that
 * starts the logic frame, and the picture advances along that step on every piece.
 *   x1_ActStepBegin    before an actor's movers run, in the logic frame's tick code
 *   x1_ActStepMotion   the actor's motion update, posed where the picture has reached
 *   x1_ActStepShownPosition
 *                      where the picture shows the actor while the tick code holds its logical
 *                      position, for code that follows the actor on the picture (a camera)
 *   x1_UnitStepBegin, x1_UnitStepMark
 *                      before and after a map unit's update hooks
 *   x1_FieldStepTick   when a logic frame starts: every transform takes its logical value again
 *   x1_FieldStepShow   when the tick code of the piece ends: the transforms show their fraction
 *   x1_FieldStepPiece  on a piece that starts no logic frame
 */
struct MapUnitRecord;
void x1_ActStepBegin(Actor *x1_actor);
void x1_ActStepMotion(Actor *x1_actor);
/* 1 when this logic frame put the actor elsewhere: no step leads there (a placement). */
int x1_ActStepPlaced(const Actor *x1_actor);
/* Begins every actor in use, for a loop whose movers do not begin their actors themselves (the
 * battle). A move longer than jump in one logic frame is a placement and shows at once. */
void x1_ActStepBeginAll(float jump);
/* Drops the actor's record of this logic frame: its mover advances it on every piece itself. */
void x1_ActStepCancel(Actor *x1_actor);
void x1_ActStepShownPosition(Actor *x1_actor, Vector4 *out);
void x1_UnitStepBegin(struct MapUnitRecord *unit);
void x1_UnitStepMark(struct MapUnitRecord *unit);
void x1_FieldStepTick(void);
void x1_FieldStepShow(void);
void x1_FieldStepPiece(void);

/* Called before a script writes count floats at value (a camera's translation, a light's colour):
 * with the pieces of a frame running, a value that scripts write on two logic frames in a row by
 * a step of at most limit is shown along the logic frame, any other write is a cut. angles is
 * nonzero when the components are angles. The logical value is given back when the next logic
 * frame starts. */
void x1_FieldStepScript(float *value, int count, int angles, float limit);

/* The same rule for a single integer that a script writes (an alpha). The shown value is rounded to
 * the nearest integer. limit is the longest step. */
/* Whether the show of this logic frame moved the actor after its motion update: it is posed again. */
int x1_ActStepPoseAgain(const Actor *x1_actor, float *reached);
/* After the write, for a value that another owner may write later in the logic frame. */
void x1_FieldStepScriptWrote(const float *value);
void x1_FieldStepScriptInt(int *value, float limit);
void x1_FieldStepScriptShort(short *value, float limit);

/* The same rule for a value that lives where the caller cannot name its address (the renderer's
 * global lights, the clear colour). shadow holds the logical value: the caller loads it with the
 * value the draw has now, calls this, then stores the script's value into it and into the draw.
 * apply is called with the shadow whenever the shown value changes and when the logical value is
 * given back, and pushes it to the draw. */
void x1_FieldStepScriptApply(float *shadow, int count, int angles, float limit, void (*apply)(float *value, int count));

/* Names the movie layer's alpha as a value that scripts set and the picture shows along the
 * logic frame. */
void x1_FieldStepMovieAlpha(char *alpha);

#endif /* INCLUDE_MAIN_FIELD_STEP_H */
