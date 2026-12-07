#ifndef INCLUDE_MAIN_GAME_CAMERA_H
#define INCLUDE_MAIN_GAME_CAMERA_H

/* End of the frame: hands camera 0 of the studio to xglCameraMove, which builds the view matrix, the frustum and the
 * clip planes. */
void x3_cameraSyncMove(void);

#endif /* INCLUDE_MAIN_GAME_CAMERA_H */
