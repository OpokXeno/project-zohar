#ifndef INCLUDE_MAIN_ELEVATOR_H
#define INCLUDE_MAIN_ELEVATOR_H

/* The requests of the elevator natives (main/elevator.c), filled by the script natives of main/idModule.c. */

#include "shared.h"

/* The arguments of the native elvMove: each axis has a flag and a value in hundredths, then the frame count. */
typedef struct ElevatorMoveRequest {
    s32 hasX;
    s32 x;
    s32 hasY;
    s32 y;
    s32 hasZ;
    s32 z;
    unsigned short count;
} ElevatorMoveRequest;

/* The arguments of the native elvSetBox: the edge mask bit and the bit of the edges after the move. */
typedef struct ElevatorBoxBits {
    s32 firstBit;
    s32 secondBit;
} ElevatorBoxBits;

void x3_elevatorStartMove(s32 elevatorIndex, ElevatorMoveRequest *initEntry);
void x3_elevatorSetBox(s32 elevatorIndex, ElevatorBoxBits *flagBits);

/* Clears the eight elevator records: flag bytes to 0, model pointers to 0 and elevator ids to -1. */
void x3_elevatorTableReset(void);

/* PORT: the elevators' positions between two logic frames (main/elevator.c). x3_elevatorStepShow puts the interpolated
 * position into each moving elevator's output row and registers its actor's per-picture place via
 * x3_XenoActorStepPlace before XenoActorDisp; x3_elevatorStepRestore gives back the logic frame's output rows after
 * the render step. */
void x3_elevatorStepShow(float r);
void x3_elevatorStepRestore(void);
void x3_elevatorStepAudit(unsigned long long logic, float reached);

#endif /* INCLUDE_MAIN_ELEVATOR_H */
