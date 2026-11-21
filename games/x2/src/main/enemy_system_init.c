#include "common.h"
#include "shared.h"
#include "main/game_camera.h"
#include "main/game_data.h"
#include "main/uwamono_record.h"
#include "main/get.h"
#include "main/enemy_system_init.h"


void x2_uwamonoClampToStopRange(int index) {
    UwamonoRecord *record;
    struct XenoActor *actor;
    UwamonoState *state;
    float limit;
    float angle;
    float x;
    float z;

    record = &x2_uwamonoRecords[index];
    actor = record->body.actor;
    state = record->body.motions;
    limit = state->areaSize - actor->radius - 0.1f;
    if (x2_Get_Distance(&state->area, &actor->position) < limit) {
        return;
    }
    angle = x2_Get_Angle(&state->area, &actor->position);
    x = state->area.x + sinf(angle) * limit;
    actor->position.x = x;
    record->position.x = x;
    z = state->area.z + cosf(angle) * limit;
    actor->position.z = z;
    record->position.z = z;
    actor->direction.y = x2_Get_Decimal_Surplus_for_Radius(angle + 3.1415927f);
}

void x2_TM_Script_Spline_Add(int index, float x, float y, float z) {
    UwamonoState *state;

    state = x2_uwamonoRecords[index].body.motions;
    state->trailPoints[state->trailCount].x = x;
    state->trailPoints[state->trailCount].y = y;
    state->trailPoints[state->trailCount].z = z;
    state->trailPoints[state->trailCount++].w = 1.0f;
}

void x2_uwamonoReleaseChildren(int index) {
    UwamonoState *state;
    int children[4];
    int i;

    if (index == -1) {
        return;
    }
    state = x2_uwamonoRecords[index].body.motions;
    for (i = 0; i < 4; i++) {
        children[i] = state->together[i];
    }
    /* The flag set is gameWork.rowFlags[1] while control bit 11 is set, rowFlags[0] while it is clear. */
    if (children[0] == -1 && children[1] == -1 && children[2] == -1 && children[3] == -1) {
        UwamonoState *childState;

        childState = x2_uwamonoRecords[index].body.motions;
        x2_gameWork.rowFlags[(x2_gameWork.control & 0x800) ? 1 : 0][childState->row] = 1;
        x2_uwamonoReleaseRecord(index);
        return;
    }
    for (i = 0; i < 4; i++) {
        int child = children[i];

        if (child != -1) {
            UwamonoState *childState;

            childState = x2_uwamonoRecords[child].body.motions;
            x2_gameWork.rowFlags[(x2_gameWork.control & 0x800) ? 1 : 0][childState->row] = 1;
            x2_uwamonoReleaseRecord(child);
        }
    }
}
