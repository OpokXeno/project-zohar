#ifndef INCLUDE_MAIN_TYA_ELEVATOR_TASK_H
#define INCLUDE_MAIN_TYA_ELEVATOR_TASK_H

#include "shared.h"

/* Functions and data used by other translation units. */
struct MapUnitRecord;

/*
 * The unit's type update: MAP_updateUnit calls it through MapUnitRecord.typeUpdate with the
 * unit record alone. The original was written with a second parameter (field_offset) that it
 * never read, so the port leaves it out and every call has the slot's type.
 */
void x1_tyaElevatorTask(struct MapUnitRecord *peer);

#endif /* INCLUDE_MAIN_TYA_ELEVATOR_TASK_H */
