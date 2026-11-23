/* The sharper picture of a save for Episode II's save screens (engine/zgs_save_picture.h).
 *
 * The save screens' thumbnail (main/save_screen.c) is the 4:3 picture reduced to 88 x 77 pixels and drawn
 * whole on 88 x 77 pixels of a slot's window. The sharper picture shows the same part of the frame, the
 * middle 4:3 of a wide one, at the size that rectangle has at the internal resolution. */
#ifndef X2_SAVE_PICTURE_H
#define X2_SAVE_PICTURE_H

#include "engine/zgs_save_picture.h"

const ZgsSavePictureGame *x2_save_picture_game(void);

#endif
