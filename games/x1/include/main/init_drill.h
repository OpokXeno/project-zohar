#ifndef INCLUDE_MAIN_INIT_DRILL_H
#define INCLUDE_MAIN_INIT_DRILL_H

#include "shared.h"

/*
 * One kind of the containers of the Driller Game (the "U-kun balls", unit ids 0x7014 to
 * 0x7027), by id - 0x7014. A table of the game's data with the layout of a breakable kind
 * (UwamonoKowareKind): the collision shape, the size, the material of the break sound, the
 * break effect, and the first of the two rows of ItemBoxTbl that fill the container.
 */
typedef struct DrillContainerDef {
    signed char shape; /* UWAMONO_SHAPE_* */
    unsigned char unmodeled_01[0x0f];
    DoublewordAlignedVector4 dimensions; /* +0x10 */
    signed char material;                /* +0x20 */
    unsigned char unmodeled_21[3];
    int effectNo; /* +0x24 */
    int itemBase; /* +0x28 */
    int unmodeled_2c;
} DrillContainerDef;

extern DrillContainerDef x1_container[31];
extern short x1_Times;

struct MapUnitRecord;

/* Functions and data used by other translation units. */
extern short x1_NowTester;
void x1_InitDrill(struct MapUnitRecord *drill);
void x1_MAP_updateUnitDrill(struct MapUnitRecord *drill);

#endif /* INCLUDE_MAIN_INIT_DRILL_H */
