#include "common.h"
#include "check.h"
#include "main/check.h"
#include "main/act_1.h"
#include "main/game_loop_state.h"

/* True when actor `number` has an enemy work record that lets it start battles. */
static int startsBattles(short number) {
    return number >= 0 && number < ENEMY_COUNT && (x1_enepc[number].state_flags & ENEMY_STATE_FLAG_ENCOUNTER);
}

/*
 * Returns the index of the first actor within reach of `position` (the sum of
 * its body radius and actor `number`'s radius), or -1 if there is none.
 * Enemies that start battles do not collide with the player.
 *
 * The original read enepc[i] for every actor slot, past the 16 records for
 * slots 16 to 63. Those slots have no record here and count as actors that do
 * not start battles.
 */
int x1_Check_Actor(const Vector4 *position, short number) {
    short i;

    for (i = 0; i < ACTOR_COUNT; ++i) {
        float distance;

        if (x1_actor[i].inUseId <= 0)
            continue;
        if (x1_actor[i].kind == 1)
            continue;
        if (startsBattles(number) && &x1_actor[i] == x1_GameLoopState.controlled_actor)
            continue;
        if (startsBattles(i) && &x1_actor[number] == x1_GameLoopState.controlled_actor)
            continue;
        if (x1_actor[i].body_radius == 0.0f)
            continue;
        if (x1_actor[i].flags & ACTOR_FLAG_HIDDEN)
            continue;
        if (number == i)
            continue;
        if (__builtin_fabsf(x1_actor[i].position.y - position->y) >= 1.0f)
            continue;
        distance = x1_Get_Distance(position, &x1_actor[i].position);
        if (distance <= x1_actor[number].body_radius + x1_actor[i].body_radius)
            break;
    }

    return i != ACTOR_COUNT ? i : -1;
}
