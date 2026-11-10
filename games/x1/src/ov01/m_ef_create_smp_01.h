/*
 * The work area of the SMP01 effect (src/ov01/m_ef_create_smp_01.c).
 */

#ifndef SRC_OV01_M_EF_CREATE_SMP_01_H
#define SRC_OV01_M_EF_CREATE_SMP_01_H

#include "m_ef_create.h"

enum { SMP01_SMOKE_TRAILS = 10, SMP01_SMOKE_POINTS = 3 };

/*
 * The request names the actor and point the missile starts from (spawn_context2,
 * command_flag), the offset from that point (position), the target actor (spawn_context1)
 * and the model and its texture set (primary_image_data, secondary_image_data). The post
 * callback counts frame and fires sefHitEffect at SMP01_HIT_FRAME and MEfObjDestroy at
 * SMP01_LIFETIME.
 *
 * The original kept the packet of the drawing pass here. That pass empties it first and
 * draws it last, so the port keeps it on the pass's stack, which leaves the work inside
 * the effect object's area.
 */
typedef struct Smp01Work {
    MEfCreateParam request;
    int frame;
    int phase;
    int phaseCount;
    Vector4 spawnPoint;
    Vector4 phaseStart;
    Vector4 targetPosition;
    Vector4 position;
    Vector4 previousPosition;
    Vector4 angles;
    float phaseAngle;
    ZrImage *smokeTexture0First;
    ZrImage *smokeTexture0Second;
    short smokeActive[SMP01_SMOKE_TRAILS];
    Vector4 smokePoints[SMP01_SMOKE_TRAILS][SMP01_SMOKE_POINTS];
    float smokeAngles[SMP01_SMOKE_TRAILS][SMP01_SMOKE_POINTS];
} Smp01Work;

_Static_assert(sizeof(Smp01Work) <= MEF_OBJ_WORK_BYTES, "the SMP01 work fits an effect object");

#endif
