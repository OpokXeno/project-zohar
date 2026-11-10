#include "common.h"
#include "check.h"
#include "main/check.h"
#include "main/act_1.h"
#include "main/game_loop_state.h"

/*
 * Returns the index of the first actor within reach of `position` (the sum of
 * its body radius and actor `number`'s radius), or -1 if there is none.
 */
int x1_Check_Actor(const Vector4 *position, short number) {
    short i;

    for (i = 0; i < ACTOR_COUNT; ++i) {
        float distance;

        if (x1_actor[i].sound_effect_id <= 0)
            continue;
        if (x1_actor[i].kind == 1)
            continue;
        if ((x1_enepc[number].state_flags & 1) && (void *)&x1_actor[i] == (void *)x1_GameLoopState.controlled_actor)
            continue;
        if ((x1_enepc[i].state_flags & 1) && (void *)&x1_actor[number] == (void *)x1_GameLoopState.controlled_actor)
            continue;
        if (x1_actor[i].body.radius == 0.0f)
            continue;
        if (x1_actor[i].flags & 8)
            continue;
        if (number == i)
            continue;
        if (__builtin_fabsf(x1_actor[i].position.y - position->y) >= 1.0f)
            continue;
        distance = x1_Get_Distance(position, &x1_actor[i].position);
        if (distance <= x1_actor[number].body.radius + x1_actor[i].body.radius)
            break;
    }

    return i != ACTOR_COUNT ? i : -1;
}
