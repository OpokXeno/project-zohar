/* The float trap of the program (--float-trap): the places that zrt_float_trap_sites gives, in the
 * run report and as problems. */
#ifndef ZOHAR_APP_FLOAT_TRAP_H
#define ZOHAR_APP_FLOAT_TRAP_H

/* Before the game starts. False where the trap does not exist, which the log says. */
bool float_trap_start();
/* Adds the trap's section to the run report, when the trap runs. After zreport_start. */
void float_trap_report();
/* Once per main turn: reports the places met since the last turn. */
void float_trap_turn();

#endif
