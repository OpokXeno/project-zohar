#ifndef INCLUDE_MAIN_XGL_PACKET_UNPACK_H
#define INCLUDE_MAIN_XGL_PACKET_UNPACK_H

#include "main/xgl_camera.h"
#include "shared.h"

/* Functions of src/main/xgl_packet_unpack.c that other files call: the values and the strips of a water draw. */

/* Takes the values of one water draw for the camera: the view matrix times data, the matrices, the screen values and
 * the bend pair. */
void x2_tiWaterSendFrame(XglCamera *camera, Matrix4 data);
/* Takes the camera position and the direction from it to the translation row (row 3) of transform. */
void x2_tiWaterSendDirection(XglCamera *camera, Matrix4 transform);
/* Takes the program that draws the grid sent next: 1 for the second pass that takes the direction from the camera to
 * each point, 0 for the passes that take one direction for the sheet. */
void x2_tiWaterSendProgram(int perPointDirection);
/* Takes the reflection brightness pair (x, y). */
void x2_tiWaterSendBrightnessPair(float x, float y);
/* Hands on the item's grid as strips for the pass of header. */
struct TiWatSimItem;
void x2_tiWaterSendGrid(struct TiWatSimItem *item, void *header);

#endif /* INCLUDE_MAIN_XGL_PACKET_UNPACK_H */
