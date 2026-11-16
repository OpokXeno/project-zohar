/* The owners of model entries given by their address in the actor and map unit arrays
 * (x1_item_key.h). */
#include "x1_item_key.h"

#include "main/act_1.h"
#include "main/exm_2.h"

#include <stddef.h>

extern Actor x1_actor[ACTOR_COUNT];
extern MapUnitRecord x1_MapUnit[MAP_UNIT_COUNT];

void x1_key_owner_actor(const void *actor) {
    const Actor *a = actor;
    if (a != NULL && a >= x1_actor && a < x1_actor + ACTOR_COUNT)
        x1_key_owner(X1_KEY_ACTOR, (int)(a - x1_actor));
    else
        x1_key_owner(X1_KEY_NONE, 0);
}

void x1_key_owner_unit(const void *unit) {
    const MapUnitRecord *u = unit;
    if (u != NULL && u >= x1_MapUnit && u < x1_MapUnit + MAP_UNIT_COUNT)
        x1_key_owner(X1_KEY_MAP_UNIT, (int)(u - x1_MapUnit));
    else
        x1_key_owner(X1_KEY_NONE, 0);
}

void x1_key_group_actor(const void *actor) {
    const Actor *a = actor;
    int depth;
    for (depth = 0; depth < 8 && a != NULL && a->parent != NULL; depth++)
        a = a->parent;
    if (a != NULL && a >= x1_actor && a < x1_actor + ACTOR_COUNT)
        x1_key_group_of_actor((int)(a - x1_actor));
}
