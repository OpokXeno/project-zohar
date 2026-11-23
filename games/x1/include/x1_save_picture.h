/* The sharper picture of a save for Episode I's save screen (engine/zgs_save_picture.h).
 *
 * The save screen's thumbnail (main/file.c) is 128 x 112 pixels of the 4:3 picture; the slot panels draw
 * its upper 102 rows, the picture's rows 0 to 408, on 128 x 94 pixels. The sharper picture shows the same
 * part of the frame, the middle 4:3 of a wide one, at the size that rectangle has at the internal
 * resolution. */
#ifndef X1_SAVE_PICTURE_H
#define X1_SAVE_PICTURE_H

#include "engine/zgs_save_picture.h"

const ZgsSavePictureGame *x1_save_picture_game(void);

#endif
