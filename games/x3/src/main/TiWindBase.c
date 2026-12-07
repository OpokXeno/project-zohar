#include "common.h"
#include "shared.h"

#include "main/TiDynamicsColl.h"
#include "main/TiMRPackage.h"

void x3_tiWindApplyAll(TiHrcDynamics *dynamicsNode, TiSolverState *solverState);
void x3_tiWindClearTables(void);
void x3_tiWindAdvanceAll(void);
void x3_tiWindDisableAll(void);
void x3_assertFailed(const char *message, const char *file, int line);

unsigned short x3_xglSRand(void);
void x3_xglVectorNormal(Vector4 *destination, const Vector4 *source);

#define DIR_WIND_MAX 4U
#define POINT_WIND_MAX 4U
#define WIND_FLAG_ENABLED 0x1
#define WIND_FLAG_GLOBAL 0x2

/* Gust redraw: xglSRand() % WIND_GUST_STEPS, gust = step * 0.01 + 0.5. */
#define WIND_GUST_STEPS 50U

/*
 * Directional wind table entry, 0x60 bytes.
 * flags: 0x1 enabled, 0x2 global (no falloff with distance).
 * 0x10: unit direction (w = 1 at 0x1C). 0x20: velocity, direction * phase * 0.1.
 * 0x30: position (w = 1 at 0x3C). 0x40: phase, oscillates between phaseMin and phaseMax.
 * oscillationDirection: +1 or -1, the direction of the phase; speed scales each step.
 * 0x4C: smaller phase bound (phaseMin), 0x50: larger phase bound (phaseMax), 0x54: radius of the falloff.
 */
typedef struct DirWind {
    int windFlags;
    unsigned char unk_04[0xC];
    /* The vectors stay float[4]: Vector4 members change the code. */
    union {
        Vector4 vector;
        float direction[4];
    };
    float velocity[4];
    float position[4];
    float oscillation;
    float oscillationDirection;
    float speed;
    float phaseMin;
    float phaseMax;
    float radius;
    unsigned char unk_58[0x8];
} DirWind;

/*
 * Point wind table entry, 0x40 bytes.
 * flags as DirWind. 0x10: position (w = 1 at 0x1C). 0x24: scalar wave, phase * 0.1.
 * 0x28: phase. oscillationDirection: +1 or -1. speedRange[0]: speed, [1]: smaller phase bound, [2]: larger phase bound.
 * 0x3C: radius of the falloff.
 */
typedef struct PointWind {
    int windFlags;
    unsigned char unk_04[0xC];
    float position[4];
    unsigned char unk_20[0x4];
    float wave;
    float oscillation;
    float oscillationDirection;
    float speedRange[3];
    float radius;
} PointWind;

/* The speed setter addresses the directional table through its own symbol at 0x8E5AD0 (0x40 into the DirWind table,
 * stride 0x60): the partial type names only the phase step and speed it stores. */
typedef struct DirWindOscillationSpeed {
    unsigned char unk_00[4];
    float oscillationDirection;
    float speed;
    unsigned char unk_0C[0x54];
} DirWindOscillationSpeed;

static DirWind tiWindDirTable[DIR_WIND_MAX];
extern DirWindOscillationSpeed tiWindDirOscillationSpeedTable[DIR_WIND_MAX];
static PointWind tiWindPointTable[POINT_WIND_MAX];

/* The range setter addresses the point table through its own symbol at 0x8E5C40 (0x30 into the PointWind table,
 * stride 0x40): the partial type names the speed range triple it stores. */
typedef struct PointWindSpeedRange {
    float speedRange[3];
    unsigned char unk_0C[0x34];
} PointWindSpeedRange;

extern PointWindSpeedRange tiWindPointSpeedRangeTable[POINT_WIND_MAX];
extern const char tiWindBaseSourceFile[];
extern const char tiWindWindAssertText[];

void x3_tiWindDirApply(DirWind *dirWind, TiHrcDynamics *dynamicsNode, TiSolverState *solverState);
void x3_tiWindPointApply(PointWind *pointWind, TiHrcDynamics *dynamicsNode, TiSolverState *solverState);
void x3_tiWindDirAdvance(DirWind *dirWind);
void x3_tiWindPointAdvance(PointWind *pointWind);

extern const char tiWindBaseSourceFile[24];
extern const char tiWindWindAssertText[8];

/* Clears every directional and point wind entry. */
void x3_tiWindClearTables(void) {
    u32 windIndex;

    for (windIndex = 0; windIndex < DIR_WIND_MAX; windIndex++) {
        memset(&tiWindDirTable[windIndex], 0, sizeof(DirWind));
    }
    for (windIndex = 0; windIndex < POINT_WIND_MAX; windIndex++) {
        memset(&tiWindPointTable[windIndex], 0, sizeof(PointWind));
    }
}

/* Enables or disables directional wind `index`. */
void x3_tiWindDirSetEnabled(u32 windIndex, int enabled) {
    if (windIndex >= DIR_WIND_MAX) {
        x3_assertFailed("num < DIR_WIND_MAX", "TiWindBase.euc.c", 30);
    }
    if (enabled != 0) {
        tiWindDirTable[windIndex].windFlags |= WIND_FLAG_ENABLED;
        return;
    }
    tiWindDirTable[windIndex].windFlags &= ~WIND_FLAG_ENABLED;
}

/* Sets the direction of directional wind `index`: normalized, with the velocity reset to rest. */
void x3_tiWindDirSetDirection(u32 windIndex, float x, float y, float z) {
    if (windIndex >= DIR_WIND_MAX) {
        x3_assertFailed("num < DIR_WIND_MAX", "TiWindBase.euc.c", 43);
    }
    tiWindDirTable[windIndex].direction[0] = x;
    tiWindDirTable[windIndex].direction[1] = y;
    tiWindDirTable[windIndex].direction[2] = z;
    tiWindDirTable[windIndex].direction[3] = 1.0f;
    x3_xglVectorNormal(&tiWindDirTable[windIndex].vector, &tiWindDirTable[windIndex].vector);
    tiWindDirTable[windIndex].velocity[0] = 0.0f;
    tiWindDirTable[windIndex].velocity[1] = 0.0f;
    tiWindDirTable[windIndex].velocity[2] = 0.0f;
    tiWindDirTable[windIndex].velocity[3] = 1.0f;
}

/* Sets the position of directional wind `index`; the fourth component is the homogeneous 1. */
void x3_tiWindDirSetPosition(u32 windIndex, const float *position) {
    if (windIndex >= DIR_WIND_MAX) {
        x3_assertFailed("num < DIR_WIND_MAX", "TiWindBase.euc.c", 61);
    }
    tiWindDirTable[windIndex].position[0] = position[0];
    tiWindDirTable[windIndex].position[1] = position[1];
    tiWindDirTable[windIndex].position[2] = position[2];
    tiWindDirTable[windIndex].position[3] = 1.0f;
}

/* Sets the speed of directional wind `index`; a changed speed resets the phase direction to +1. */
void x3_tiWindDirSetSpeed(u32 windIndex, float speed) {
    DirWindOscillationSpeed *dirSpeedEntry;

    if (windIndex >= DIR_WIND_MAX) {
        x3_assertFailed("num < DIR_WIND_MAX", "TiWindBase.euc.c", 74);
    }
    dirSpeedEntry = &tiWindDirOscillationSpeedTable[windIndex];
    if (dirSpeedEntry->speed != speed) {
        dirSpeedEntry->speed = speed;
        dirSpeedEntry->oscillationDirection = 1.0f;
    }
}

/* Sets the smaller and larger phase bounds (phaseMin, phaseMax) of directional wind `index`. */
void x3_tiWindDirSetRange(u32 windIndex, float phaseMin, float phaseMax) {
    DirWind *dirWind;

    if (windIndex >= DIR_WIND_MAX) {
        x3_assertFailed("num < DIR_WIND_MAX", "TiWindBase.euc.c", 88);
    }
    dirWind = &tiWindDirTable[windIndex];
    dirWind->phaseMin = phaseMin;
    tiWindDirTable[windIndex].phaseMax = phaseMax;
}

/* Sets the falloff radius of directional wind `index`; a non-zero `global` sets the global flag (no falloff with
 * distance). */
void x3_tiWindDirSetRadius(u32 windIndex, float radius, int isGlobalWind) {
    if (windIndex >= DIR_WIND_MAX) {
        x3_assertFailed("num < DIR_WIND_MAX", "TiWindBase.euc.c", 99);
    }
    tiWindDirTable[windIndex].radius = radius;
    if (isGlobalWind != 0) {
        tiWindDirTable[windIndex].windFlags |= WIND_FLAG_GLOBAL;
    } else {
        tiWindDirTable[windIndex].windFlags &= ~WIND_FLAG_GLOBAL;
    }
}

/* Enables or disables point wind `index`. */
void x3_tiWindPointSetEnabled(u32 windIndex, int enabled) {
    if (windIndex >= POINT_WIND_MAX) {
        x3_assertFailed("num < POINT_WIND_MAX", "TiWindBase.euc.c", 113);
    }
    if (enabled != 0) {
        tiWindPointTable[windIndex].windFlags |= WIND_FLAG_ENABLED;
        return;
    }
    tiWindPointTable[windIndex].windFlags &= ~WIND_FLAG_ENABLED;
}

/* Sets the position of point wind `index`; the fourth component is the homogeneous 1. */
void x3_tiWindPointSetPosition(u32 windIndex, const float *position) {
    if (windIndex >= POINT_WIND_MAX) {
        x3_assertFailed("num < POINT_WIND_MAX", "TiWindBase.euc.c", 126);
    }
    tiWindPointTable[windIndex].position[0] = position[0];
    tiWindPointTable[windIndex].position[1] = position[1];
    tiWindPointTable[windIndex].position[2] = position[2];
    tiWindPointTable[windIndex].position[3] = 1.0f;
}

/* Sets speedRange[0], the phase step, of point wind `index`; a changed speed resets the phase direction to +1. */
void x3_tiWindPointSetSpeed(u32 windIndex, float speed) {
    if (windIndex >= POINT_WIND_MAX) {
        x3_assertFailed("num < POINT_WIND_MAX", "TiWindBase.euc.c", 139);
    }
    if (tiWindPointTable[windIndex].speedRange[0] != speed) {
        tiWindPointTable[windIndex].speedRange[0] = speed;
        tiWindPointTable[windIndex].oscillationDirection = 1.0f;
    }
}

/* Sets the smaller and larger phase bounds (phaseMin, phaseMax) of point wind `index`. */
void x3_tiWindPointSetRange(u32 windIndex, float phaseMin, float phaseMax) {
    PointWindSpeedRange *pointRangeEntry;

    if (windIndex >= POINT_WIND_MAX) {
        x3_assertFailed("num < POINT_WIND_MAX", "TiWindBase.euc.c", 153);
    }
    pointRangeEntry = &tiWindPointSpeedRangeTable[windIndex];
    pointRangeEntry->speedRange[1] = phaseMin;
    pointRangeEntry->speedRange[2] = phaseMax;
}

/* Sets the falloff radius of point wind `index`; a non-zero `global` sets the global flag (no falloff with distance).
 */
void x3_tiWindPointSetRadius(u32 windIndex, float radius, int isGlobalWind) {
    if (windIndex >= POINT_WIND_MAX) {
        x3_assertFailed("num < POINT_WIND_MAX", "TiWindBase.euc.c", 164);
    }
    tiWindPointTable[windIndex].radius = radius;
    if (isGlobalWind != 0) {
        tiWindPointTable[windIndex].windFlags |= WIND_FLAG_GLOBAL;
    } else {
        tiWindPointTable[windIndex].windFlags &= ~WIND_FLAG_GLOBAL;
    }
}

/* Pushes the state with a directional wind: a global wind moves it by velocity * time step * gust; otherwise the push
 * falls off with distance over the radius. The gust is redrawn when the phase reaches its smaller bound (phaseMin). */
void x3_tiWindDirApply(DirWind *dirWind, TiHrcDynamics *dynamicsNode, TiSolverState *solverState) {
    float delta[3];
    float dist;
    float falloff;
    float gust;
    int gustRoll;

    if (dirWind == 0) {
        x3_assertFailed("wind", "TiWindBase.euc.c", 178);
    }
    if (dirWind->oscillation == dirWind->phaseMin) {
        gustRoll = x3_xglSRand() % WIND_GUST_STEPS;
        gust = gustRoll * 0.01f + 0.1f;
        solverState->gust = gust * gust;
    }
    if (dirWind->windFlags & WIND_FLAG_GLOBAL) {
        solverState->accumulator.vector.x += dirWind->velocity[0] * dynamicsNode->timeStep * solverState->gust;
        solverState->accumulator.vector.y += dirWind->velocity[1] * dynamicsNode->timeStep * solverState->gust;
        solverState->accumulator.vector.z += dirWind->velocity[2] * dynamicsNode->timeStep * solverState->gust;
        return;
    }
    delta[0] = solverState->position.vector.x - dirWind->position[0];
    delta[1] = solverState->position.vector.y - dirWind->position[1];
    delta[2] = solverState->position.vector.z - dirWind->position[2];
    dist = __builtin_sqrtf(delta[0] * delta[0] + delta[1] * delta[1] + delta[2] * delta[2]);
    if (dirWind->radius == 0.0f || !(dist <= dirWind->radius)) {
        return;
    }
    falloff = dist / dirWind->radius;
    solverState->accumulator.vector.x += dirWind->velocity[0] * dynamicsNode->timeStep * falloff * solverState->gust;
    solverState->accumulator.vector.y += dirWind->velocity[1] * dynamicsNode->timeStep * falloff * solverState->gust;
    solverState->accumulator.vector.z += dirWind->velocity[2] * dynamicsNode->timeStep * falloff * solverState->gust;
}

/* Pushes the state from a point wind along the unit direction to the state: a global wind adds the push on all three
 * axes; otherwise the push falls off with distance over the radius and only x and z change. The gust is redrawn when
 * the phase reaches its smaller bound (speedRange[1]). */
void x3_tiWindPointApply(PointWind *pointWind, TiHrcDynamics *dynamicsNode, TiSolverState *solverState) {
    float delta[4];
    float dist;
    float scale;
    float gust;
    int gustRoll;

    if (pointWind == 0) {
        x3_assertFailed("wind", "TiWindBase.euc.c", 228);
    }
    delta[0] = solverState->position.vector.x - pointWind->position[0];
    delta[1] = solverState->position.vector.y - pointWind->position[1];
    delta[2] = solverState->position.vector.z - pointWind->position[2];
    delta[3] = 1.0f;
    if (pointWind->oscillation == pointWind->speedRange[1]) {
        gustRoll = x3_xglSRand() % WIND_GUST_STEPS;
        gust = gustRoll * 0.01f + 0.1f;
        solverState->gust = gust * gust;
    }
    dist = __builtin_sqrtf(delta[0] * delta[0] + delta[1] * delta[1] + delta[2] * delta[2]);
    if (dist == 0.0f) {
        dist = 1e-7f;
    }
    scale = 1.0f / dist;
    delta[0] *= scale;
    delta[1] *= scale;
    delta[2] *= scale;
    if (pointWind->windFlags & WIND_FLAG_GLOBAL) {
        solverState->accumulator.vector.x += delta[0] * pointWind->wave * dynamicsNode->timeStep * solverState->gust;
        solverState->accumulator.vector.y += delta[1] * pointWind->wave * dynamicsNode->timeStep * solverState->gust;
        solverState->accumulator.vector.z += delta[2] * pointWind->wave * dynamicsNode->timeStep * solverState->gust;
        return;
    }
    if (pointWind->radius == 0.0f || !(dist <= pointWind->radius)) {
        return;
    }
    scale = dist / pointWind->radius;
    solverState->accumulator.vector.x +=
        delta[0] * pointWind->wave * dynamicsNode->timeStep * scale * solverState->gust;
    solverState->accumulator.vector.z +=
        delta[2] * pointWind->wave * dynamicsNode->timeStep * scale * solverState->gust;
}

/* Applies every enabled directional and point wind to the solver state, using the time step of dynamicsNode. */
void x3_tiWindApplyAll(TiHrcDynamics *dynamicsNode, TiSolverState *solverState) {
    u32 windIndex;

    for (windIndex = 0; windIndex < DIR_WIND_MAX; windIndex++) {
        if (tiWindDirTable[windIndex].windFlags & WIND_FLAG_ENABLED) {
            x3_tiWindDirApply(&tiWindDirTable[windIndex], dynamicsNode, solverState);
        }
    }
    for (windIndex = 0; windIndex < POINT_WIND_MAX; windIndex++) {
        if (tiWindPointTable[windIndex].windFlags & WIND_FLAG_ENABLED) {
            x3_tiWindPointApply(&tiWindPointTable[windIndex], dynamicsNode, solverState);
        }
    }
}

/* Advances the phase of directional wind `entry`: equal bounds or zero speed hold the phase at the larger bound
 * (phaseMax). The velocity is direction * phase * 0.1. */
void x3_tiWindDirAdvance(DirWind *dirWind) {
    float nextOscillation;

    if (dirWind == 0) {
        x3_assertFailed("wind", "TiWindBase.euc.c", 300);
    }
    if (dirWind->phaseMax == dirWind->phaseMin || dirWind->speed == 0.0f) {
        dirWind->oscillation = dirWind->phaseMax;
    } else {
        nextOscillation = dirWind->oscillation +
                          dirWind->speed * (dirWind->phaseMax - dirWind->phaseMin) * dirWind->oscillationDirection;
        dirWind->oscillation = nextOscillation;
        if (nextOscillation <= dirWind->phaseMin) {
            dirWind->oscillation = dirWind->phaseMin;
            dirWind->oscillationDirection = 1.0f;
        } else if (dirWind->phaseMax <= nextOscillation) {
            dirWind->oscillation = dirWind->phaseMax;
            dirWind->oscillationDirection = -1.0f;
        }
    }
    dirWind->velocity[0] = dirWind->direction[0] * dirWind->oscillation * 0.1f;
    dirWind->velocity[1] = dirWind->direction[1] * dirWind->oscillation * 0.1f;
    dirWind->velocity[2] = dirWind->direction[2] * dirWind->oscillation * 0.1f;
}

/* Advances the phase of point wind `entry`; equal bounds or zero speed hold the phase at the larger bound (phaseMax).
 */
void x3_tiWindPointAdvance(PointWind *pointWind) {
    float nextOscillation;

    if (pointWind == 0) {
        x3_assertFailed("wind", "TiWindBase.euc.c", 331);
    }
    if (pointWind->speedRange[2] == pointWind->speedRange[1] || pointWind->speedRange[0] == 0.0f) {
        pointWind->oscillation = pointWind->speedRange[2];
    } else {
        nextOscillation = pointWind->oscillation + pointWind->speedRange[0] *
                                                       (pointWind->speedRange[2] - pointWind->speedRange[1]) *
                                                       pointWind->oscillationDirection;
        pointWind->oscillation = nextOscillation;
        if (nextOscillation <= pointWind->speedRange[1]) {
            pointWind->oscillation = pointWind->speedRange[1];
            pointWind->oscillationDirection = 1.0f;
        } else if (pointWind->speedRange[2] <= nextOscillation) {
            pointWind->oscillation = pointWind->speedRange[2];
            pointWind->oscillationDirection = -1.0f;
        }
    }
    pointWind->wave = pointWind->oscillation * 0.1f;
}

/* Advances the phase of every enabled wind. */
void x3_tiWindAdvanceAll(void) {
    u32 windIndex;

    for (windIndex = 0; windIndex < DIR_WIND_MAX; windIndex++) {
        if (tiWindDirTable[windIndex].windFlags & WIND_FLAG_ENABLED) {
            x3_tiWindDirAdvance(&tiWindDirTable[windIndex]);
        }
    }
    for (windIndex = 0; windIndex < POINT_WIND_MAX; windIndex++) {
        if (tiWindPointTable[windIndex].windFlags & WIND_FLAG_ENABLED) {
            x3_tiWindPointAdvance(&tiWindPointTable[windIndex]);
        }
    }
}

/* Disables every wind; the entries keep their data. */
void x3_tiWindDisableAll(void) {
    u32 windIndex;

    for (windIndex = 0; windIndex < DIR_WIND_MAX; windIndex++) {
        tiWindDirTable[windIndex].windFlags &= ~WIND_FLAG_ENABLED;
    }
    for (windIndex = 0; windIndex < POINT_WIND_MAX; windIndex++) {
        tiWindPointTable[windIndex].windFlags &= ~WIND_FLAG_ENABLED;
    }
}

/* Returns directional wind `index`. */
DirWind *x3_tiWindDirGet(u32 windIndex) {
    if (windIndex >= DIR_WIND_MAX) {
        x3_assertFailed("num < DIR_WIND_MAX", "TiWindBase.euc.c", 391);
    }
    return &tiWindDirTable[windIndex];
}

/* Returns point wind `index`. */
PointWind *x3_tiWindPointGet(u32 windIndex) {
    if (windIndex >= POINT_WIND_MAX) {
        x3_assertFailed("num < POINT_WIND_MAX", "TiWindBase.euc.c", 401);
    }
    return &tiWindPointTable[windIndex];
}