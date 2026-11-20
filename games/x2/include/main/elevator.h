#ifndef INCLUDE_MAIN_ELEVATOR_H
#define INCLUDE_MAIN_ELEVATOR_H

#include "shared.h"

struct UwamonoRecord;

/* Functions of src/main/elevator.c that other files call. */

void x2_elvReset(void);
void x2_elvGetPosition(int elevator_index, Vector4 *position_out, Vector4 *delta_out);
void x2_elvUpdateMotion(struct UwamonoRecord *holder);
int x2_unitPlayVoiceCueId(void);
int x2_unitActionVoiceCueId(void);

#endif /* INCLUDE_MAIN_ELEVATOR_H */
