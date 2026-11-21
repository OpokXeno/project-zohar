#ifndef INCLUDE_MAIN_TI_DYNAMICS_NODE_H
#define INCLUDE_MAIN_TI_DYNAMICS_NODE_H

/* Functions of src/main/ti_dynamics_node.c that other files call. */

#include "shared.h"
#include "main/TiMRPackage.h"

/* Unit quaternion (x, y, z, w) to a row-major rotation matrix. */
void x2_XrgQuaternionToMatrix(Matrix4 matrix, const Vector4 *quaternion);
/* Quaternion (x, y, z, w) from the rotation part of a row-major 4x4 matrix. */
void x2_XrgMatrixToQuaternion(float quat[4], Matrix4 matrix);
/* Rotation that takes `left` onto `right`; returns 0 when they are opposite. */
int x2_XrgQuaternionFromVectors(Vector4 *destination, const Vector4 *left, const Vector4 *right);

/* PORT: the part of a logic frame that a step of the dynamics nodes covers, 1 in the logic. The
 * poses of the pictures between two logic frames (xenoActor.c) step the nodes by the part of the
 * logic frame that the picture shows: the move along the velocity, gravity, the wind's push and
 * the pull in that proportion, and the damping of the velocity by its power. */
extern float x2_tiDynamicsStep;

/* Moves a node's point along its velocity after gravity, keeps the point before and damps the
 * velocity: one step of x2_tiDynamicsStep of a logic frame. */
void x2_tiDynamicsNodeIntegrate(TiHrcDynamics *node, TiSolverState *state);

/* Steps one dynamics node and returns the node that follows it. The first argument is not read. */
TiHrcDynamics *x2_tiDynamicsNodeSolveNext(Matrix4 unused_localMat, TiMRPackage *object, TiHrcDynamics *node,
                                       TiSolverState *state);

#endif /* INCLUDE_MAIN_TI_DYNAMICS_NODE_H */
