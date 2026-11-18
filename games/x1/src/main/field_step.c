#include "common.h"
#include "main/field_step.h"
#include "main/act_1.h"
#include "main/act_2.h"
#include "main/exm_2.h"
#include "main/game.h"
#include "main/game_loop_state.h"
#include "main/xgl_thread.h"

extern Actor x1_actor[ACTOR_COUNT];
extern MapUnitRecord x1_MapUnit[MAP_UNIT_COUNT];

/*
 * Movement on the pieces of a frame.
 *
 * A rendered frame shorter than a logic frame is advanced in pieces (zstep.h). The movers of the
 * field (the player, the sequence handlers, the non-player characters, the enemies and the map
 * units) keep their original arithmetic and run on the piece that starts a logic frame: they
 * compute the whole step of the logic frame, with its collisions, decisions and random rolls, as
 * the original does. The transform the step leads to is the logical one: the rest of the logic
 * frame's tick code reads it, so every test sees what the original saw.
 *
 * What the picture shows advances along that step by the length of each piece. The motion update
 * of the actor's hook builds the pose at the fraction reached by the piece that starts the logic
 * frame. When the tick code of that piece ends, the transform is set to the same fraction. Every
 * further piece of the logic frame advances it by the piece's length. The next logic frame
 * starts from the exact logical transform. A component that something else wrote in the
 * meantime (a script placing the actor, a reset) is left as written: the step does not cover it.
 *
 * With pieces of a whole logic frame nothing is recorded and every transform is the original's.
 */
#define STEP_COMPONENTS 9 /* position, rotation, scale: x, y, z each */
#define STEP_ANGLE_FIRST 3
#define STEP_ANGLE_LAST 5

typedef enum { STEP_IDLE, STEP_BEGUN, STEP_SHOWN } StepState;

typedef struct {
    unsigned int serial; /* the logic frame the record was begun in */
    int owner;           /* the identity of the actor or unit it was begun for */
    StepState state;
    int marked;           /* the motion update has posed the actor */
    float jump;           /* a move longer than this in one logic frame is shown at once, 0 for none */
    unsigned int live;    /* one bit per component that advances on the pieces */
    float theta;          /* the fraction of the logic frame reached */
    float start[STEP_COMPONENTS];
    float end[STEP_COMPONENTS];
    float shown[STEP_COMPONENTS];
    float mark[STEP_COMPONENTS];
} StepRecord;

static StepRecord sActorStep[ACTOR_COUNT];
static StepRecord sUnitStep[MAP_UNIT_COUNT];
static unsigned int sStepSerial;

static void stepRead(float out[STEP_COMPONENTS], const Vector4 *position, const Vector4 *rotation,
                     const Vector4 *scale) {
    out[0] = position->x;
    out[1] = position->y;
    out[2] = position->z;
    out[3] = rotation->x;
    out[4] = rotation->y;
    out[5] = rotation->z;
    out[6] = scale->x;
    out[7] = scale->y;
    out[8] = scale->z;
}

static float *stepComponent(Vector4 *position, Vector4 *rotation, Vector4 *scale, int index) {
    Vector4 *vector = index < 3 ? position : index < 6 ? rotation : scale;

    switch (index % 3) {
    case 0: return &vector->x;
    case 1: return &vector->y;
    default: return &vector->z;
    }
}

/* Bitwise equality: a component counts as untouched only when it holds the very value written. */
static int stepSame(float a, float b) {
    u32 bits_a;
    u32 bits_b;

    __builtin_memcpy(&bits_a, &a, sizeof(bits_a));
    __builtin_memcpy(&bits_b, &b, sizeof(bits_b));
    return bits_a == bits_b;
}

/* The value a fraction theta along the step of a component. Angles take the short way. */
static float stepAt(const StepRecord *record, int index, float end, float theta) {
    float difference = end - record->start[index];

    if (index >= STEP_ANGLE_FIRST && index <= STEP_ANGLE_LAST) {
        if (difference > 3.1415927f)
            difference -= 6.2831855f;
        else if (difference < -3.1415927f)
            difference += 6.2831855f;
    }
    return record->start[index] + difference * theta;
}

/* The pieces of the field loop or of the battle loop are running and the current one is shorter
 * than a logic frame. */
static int stepActive(void) {
    return x1_Step.dt < 1.0f && (x1_GameLoopState.kind == GAME_MODE_CF_MAIN ||
                                 x1_GameLoopState.kind == GAME_MODE_CF_EVENT || x1_GameLoopState.kind == GAME_MODE_BATTLE);
}

static void stepBegin(StepRecord *record, int owner, Vector4 *position, Vector4 *rotation, Vector4 *scale) {
    if (record->state == STEP_BEGUN && record->serial == sStepSerial)
        return;
    record->state = STEP_IDLE;
    if (!stepActive())
        return;
    record->state = STEP_BEGUN;
    record->serial = sStepSerial;
    record->owner = owner;
    record->marked = 0;
    record->jump = 0.0f;
    record->theta = x1_Step.dt;
    stepRead(record->start, position, rotation, scale);
}

static int stepBegun(const StepRecord *record) {
    return record->state == STEP_BEGUN && record->serial == sStepSerial && stepActive();
}

static void stepMark(StepRecord *record, Vector4 *position, Vector4 *rotation, Vector4 *scale) {
    if (!stepBegun(record))
        return;
    stepRead(record->mark, position, rotation, scale);
    record->marked = 1;
}

static void stepShow(StepRecord *record, int owner, Vector4 *position, Vector4 *rotation, Vector4 *scale) {
    int i;

    if (!stepBegun(record) || record->owner != owner) {
        record->state = STEP_IDLE;
        return;
    }
    /* A placement far from where the actor stood is not a step: it shows at once. */
    if (record->jump > 0.0f) {
        float dx = position->x - record->start[0];
        float dy = position->y - record->start[1];
        float dz = position->z - record->start[2];

        if (dx * dx + dy * dy + dz * dz > record->jump * record->jump) {
            record->state = STEP_IDLE;
            return;
        }
    }
    record->live = 0;
    for (i = 0; i < STEP_COMPONENTS; i++) {
        float *component = stepComponent(position, rotation, scale, i);
        float end = *component;

        if (stepSame(end, record->start[i]))
            continue;
        if (record->marked && !stepSame(end, record->mark[i]))
            continue;
        record->end[i] = end;
        record->shown[i] = stepAt(record, i, end, record->theta);
        *component = record->shown[i];
        record->live |= 1u << i;
    }
    record->state = record->live != 0 ? STEP_SHOWN : STEP_IDLE;
}

static void stepPiece(StepRecord *record, Vector4 *position, Vector4 *rotation, Vector4 *scale) {
    int i;

    if (record->state != STEP_SHOWN)
        return;
    record->theta += x1_Step.dt;
    if (record->theta > 1.0f)
        record->theta = 1.0f;
    for (i = 0; i < STEP_COMPONENTS; i++) {
        float *component;

        if (!(record->live & (1u << i)))
            continue;
        component = stepComponent(position, rotation, scale, i);
        if (!stepSame(*component, record->shown[i])) {
            record->live &= ~(1u << i);
            continue;
        }
        record->shown[i] = stepAt(record, i, record->end[i], record->theta);
        *component = record->shown[i];
    }
}

static void stepFinish(StepRecord *record, Vector4 *position, Vector4 *rotation, Vector4 *scale) {
    int i;

    if (record->state == STEP_SHOWN) {
        for (i = 0; i < STEP_COMPONENTS; i++) {
            float *component = stepComponent(position, rotation, scale, i);

            if ((record->live & (1u << i)) && stepSame(*component, record->shown[i]))
                *component = record->end[i];
        }
    }
    record->state = STEP_IDLE;
}

void x1_ActStepBegin(Actor *x1_actor) {
    stepBegin(&sActorStep[x1_actor->number], x1_actor->inUseId, &x1_actor->position, &x1_actor->rotation, &x1_actor->scale);
}

void x1_ActStepBeginAll(float jump) {
    int i;

    for (i = 0; i < ACTOR_COUNT; i++) {
        if (x1_actor[i].inUseId == 0)
            continue;
        x1_ActStepBegin(&x1_actor[i]);
        if (sActorStep[i].state == STEP_BEGUN && sActorStep[i].serial == sStepSerial)
            sActorStep[i].jump = jump;
    }
}

void x1_ActStepCancel(Actor *x1_actor) {
    sActorStep[x1_actor->number].state = STEP_IDLE;
}

void x1_ActStepMotion(Actor *x1_actor) {
    StepRecord *record = &sActorStep[x1_actor->number];
    Vector4 position;
    Vector4 rotation;
    Vector4 scale;
    int i;

    if (!stepBegun(record)) {
        x1_ACT_updateMotion(x1_actor);
        return;
    }
    position = x1_actor->position;
    rotation = x1_actor->rotation;
    scale = x1_actor->scale;
    for (i = 0; i < STEP_COMPONENTS; i++) {
        float *component = stepComponent(&x1_actor->position, &x1_actor->rotation, &x1_actor->scale, i);

        if (!stepSame(*component, record->start[i]))
            *component = stepAt(record, i, *component, record->theta);
    }
    x1_ACT_updateMotion(x1_actor);
    x1_actor->position = position;
    x1_actor->rotation = rotation;
    x1_actor->scale = scale;
    stepMark(record, &x1_actor->position, &x1_actor->rotation, &x1_actor->scale);
}

void x1_ActStepShownPosition(Actor *x1_actor, Vector4 *out) {
    StepRecord *record = &sActorStep[x1_actor->number];

    *out = x1_actor->position;
    if (!stepBegun(record))
        return;
    if (!stepSame(out->x, record->start[0]))
        out->x = stepAt(record, 0, out->x, record->theta);
    if (!stepSame(out->y, record->start[1]))
        out->y = stepAt(record, 1, out->y, record->theta);
    if (!stepSame(out->z, record->start[2]))
        out->z = stepAt(record, 2, out->z, record->theta);
}

void x1_UnitStepBegin(MapUnitRecord *unit) {
    stepBegin(&sUnitStep[unit - x1_MapUnit], unit->serial, &unit->position, &unit->rotation, &unit->scale);
}

void x1_UnitStepMark(MapUnitRecord *unit) {
    stepMark(&sUnitStep[unit - x1_MapUnit], &unit->position, &unit->rotation, &unit->scale);
}

void x1_FieldStepShow(void) {
    int i;

    for (i = 0; i < ACTOR_COUNT; i++)
        stepShow(&sActorStep[i], x1_actor[i].inUseId, &x1_actor[i].position, &x1_actor[i].rotation, &x1_actor[i].scale);
    for (i = 0; i < MAP_UNIT_COUNT; i++)
        stepShow(&sUnitStep[i], x1_MapUnit[i].serial, &x1_MapUnit[i].position, &x1_MapUnit[i].rotation, &x1_MapUnit[i].scale);
}

void x1_FieldStepPiece(void) {
    int i;

    for (i = 0; i < ACTOR_COUNT; i++)
        stepPiece(&sActorStep[i], &x1_actor[i].position, &x1_actor[i].rotation, &x1_actor[i].scale);
    for (i = 0; i < MAP_UNIT_COUNT; i++)
        stepPiece(&sUnitStep[i], &x1_MapUnit[i].position, &x1_MapUnit[i].rotation, &x1_MapUnit[i].scale);
}

void x1_FieldStepTick(void) {
    int i;

    for (i = 0; i < ACTOR_COUNT; i++)
        stepFinish(&sActorStep[i], &x1_actor[i].position, &x1_actor[i].rotation, &x1_actor[i].scale);
    for (i = 0; i < MAP_UNIT_COUNT; i++)
        stepFinish(&sUnitStep[i], &x1_MapUnit[i].position, &x1_MapUnit[i].rotation, &x1_MapUnit[i].scale);
    sStepSerial++;
}
