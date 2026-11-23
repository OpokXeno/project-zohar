/* The sharper picture of a save for Episode I (x1_save_picture.h). */
#include "x1_save_picture.h"

#include "main/save_block.h"
#include "x1_frame.h"
#include "x1_picture.h"
#include "x1_saves.h"

/* The part of the 512 x 448 picture the slot panels show, and the size they draw it at. */
#define SHOWN_ROWS 408
#define SHOWN_WIDTH 128
#define SHOWN_HEIGHT 94

static void shot(ZsvPictureShot *out) {
    const int extend = x1_frame_picture_extend();

    out->space_width = ZR_GAME_WIDTH + 2 * extend;
    out->space_height = ZR_GAME_HEIGHT;
    out->x0 = (float)extend;
    out->y0 = 0.0f;
    out->x1 = (float)(extend + ZR_GAME_WIDTH);
    out->y1 = (float)SHOWN_ROWS;
    out->shown_width = (float)SHOWN_WIDTH;
    out->shown_height = (float)SHOWN_HEIGHT;
}

static ZrContext *context(void) {
    const ZGameRunArgs *session = x1_frame_session();

    return session ? session->render : 0;
}

static const ZgsSavePictureGame game = {X1_SAVE_THUMBNAIL, X1_SAVE_THUMBNAIL_SIZE, shot, context, x1_saves_store,
                                        x1_picture_image,  x1_picture_release};

const ZgsSavePictureGame *x1_save_picture_game(void) {
    return &game;
}
