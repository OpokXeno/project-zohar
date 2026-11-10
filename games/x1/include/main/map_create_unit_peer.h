#ifndef INCLUDE_MAIN_MAP_CREATE_UNIT_PEER_H
#define INCLUDE_MAIN_MAP_CREATE_UNIT_PEER_H

#include "shared.h"

/* Functions and data used by other translation units. */
void x1_MAP_updateUnitPartsSequence(MapUnitRecord *unit);
void x1_MAP_updateUnitSequence(MapUnitRecord *unit);
extern void x1_SEQ_motionUnit(MapUnitMotionRecord *unit);
void x1_MAP_updateUnitDefault(MapUnitRecord *unit);

#endif /* INCLUDE_MAIN_MAP_CREATE_UNIT_PEER_H */
