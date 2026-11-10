#ifndef OV01_M_EF_CREATE_BP_00_H
#define OV01_M_EF_CREATE_BP_00_H

#include "m_ef_create.h"

#define BP00_STRANDS 5
#define BP00_POINTS 7

/*
 * The work area of a BP00 object. The request names the actor and point the strands start
 * from (spawn_context2, command_flag), the offset from that point (position) and the actor
 * the strands spread around (spawn_context1).
 *
 * The original kept the packet of the drawing pass in the work area. The drawing pass
 * empties it first and draws it last, so the port keeps it on the stack of that pass, which
 * leaves the work inside the effect object's area.
 */
typedef struct BP00Visibility {
    short flag[BP00_POINTS];
} BP00Visibility;

typedef struct BP00Trail {
    Vector4 point[BP00_POINTS];
} BP00Trail;

typedef struct BP00Work {
    MEfCreateParam request;
    int frame;
    int counter;
    Vector4 position;
    Vector4 actorCoordinates;
    BP00Visibility visibility[BP00_STRANDS];
    BP00Trail trail[BP00_STRANDS];
    Vector4 vectorOrigin[BP00_STRANDS];
} BP00Work;

_Static_assert(sizeof(BP00Work) <= MEF_OBJ_WORK_BYTES, "the BP00 work fits an effect object");

#endif
