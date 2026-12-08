/* The sharper picture of a save for Episode III's save screens (engine/zgs_save_picture.h).
 *
 * The save screens' thumbnail (main/saveScreen.c) is the 4:3 picture reduced to 128 x 112 pixels and drawn
 * whole on 80 x 70 pixels of a slot's window. The sharper picture shows the same part of the frame, the
 * middle 4:3 of a wide one, at the size that rectangle has at the internal resolution. */
#ifndef X3_SAVE_PICTURE_H
#define X3_SAVE_PICTURE_H

#include "engine/zgs_save_picture.h"

const ZgsSavePictureGame *x3_save_picture_game(void);

#endif
