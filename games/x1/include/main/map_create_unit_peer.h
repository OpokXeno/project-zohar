#ifndef INCLUDE_MAIN_MAP_CREATE_UNIT_PEER_H
#define INCLUDE_MAIN_MAP_CREATE_UNIT_PEER_H

#include "shared.h"
#include "main/exm_2.h"

/* Functions and data used by other translation units. */
MapUnitRecord *x1_MAP_createUnitPeer(int slot, int serial);
void x1_MAP_initUnitSequance(void);
void x1_MAP_setUnitMotion(MapUnitRecord *unit, int motionId);
int x1_MAP_callUnitGroup(int group, void (*callback)(int *flags));
void x1_MAP_updateUnitMPack(MapUnitRecord *unit);
void x1_MAP_updateUnitPartsSequence(MapUnitRecord *unit);
void x1_MAP_updateUnitPartsSequence2(MapUnitRecord *unit);
void x1_MAP_updateUnitSequence(MapUnitRecord *unit);
void x1_MAP_updateUnitDefault(MapUnitRecord *unit);

/* The sequence functions that the Unit natives install in a unit's sequence entry. */
void x1_SEQ_rotYCNSUnitChr(MapUnitRecord *unit);
void x1_SEQ_transCNSUnitChr(MapUnitRecord *unit);
void x1_SEQ_rotateUnit(MapUnitRecord *unit);
void x1_SEQ_scaleUnit(MapUnitRecord *unit);
void x1_SEQ_rotateUnitSPL(MapUnitRecord *unit);
void x1_SEQ_scaleUnitSPL(MapUnitRecord *unit);
void x1_SEQ_moveUnitSPL(MapUnitRecord *unit);
void x1_SEQ_moveUnitChr(MapUnitRecord *unit);
void x1_SEQ_moveUnitXZ(MapUnitRecord *unit);
void x1_SEQ_motionUnit(MapUnitRecord *unit);

#endif /* INCLUDE_MAIN_MAP_CREATE_UNIT_PEER_H */
