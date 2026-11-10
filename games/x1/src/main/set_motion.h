/*
 * Declarations of src/main/set_motion.c.
 */

#ifndef SRC_MAIN_SET_MOTION_H
#define SRC_MAIN_SET_MOTION_H

#include "shared.h"
#include "main/set_motion.h"

/* The spline walk parameter of an enemy work entry (EnemyWorkEntry.spline_parameter)
 * counts this many units per spline point: Enemy_Route wraps it at the point
 * count times this. */
#define ENEMY_SPLINE_UNITS_PER_POINT 0x80

#endif /* SRC_MAIN_SET_MOTION_H */
