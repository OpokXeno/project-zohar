/* The sharper picture of a save for Episode III (x3_save_picture.h). */
#include "x3_save_picture.h"

#include "main/mcSaveImage.h"
#include "x3_frame.h"
#include "x3_picture.h"
#include "x3_saves.h"

#include <stddef.h>

/* The size the save screen draws the thumbnail at (saveScreenDrawIcon: 128 x 112 texels on 80 x 70 pixels). */
#define SHOWN_WIDTH 80
#define SHOWN_HEIGHT 70

static void shot(ZsvPictureShot *out) {
    const int extend = x3_frame_picture_extend();

    out->space_width = ZR_GAME_WIDTH + 2 * extend;
    out->space_height = ZR_GAME_HEIGHT;
    out->x0 = (float)extend;
    out->y0 = 0.0f;
    out->x1 = (float)(extend + ZR_GAME_WIDTH);
    out->y1 = (float)ZR_GAME_HEIGHT;
    out->shown_width = (float)SHOWN_WIDTH;
    out->shown_height = (float)SHOWN_HEIGHT;
}

static ZrContext *context(void) {
    const ZGameRunArgs *session = x3_frame_session();

    return session ? session->render : 0;
}

static const ZgsSavePictureGame game = {offsetof(SaveImage, thumbnail),
                                        sizeof(((SaveImage *)0)->thumbnail),
                                        shot,
                                        context,
                                        x3_saves_store,
                                        x3_picture_image,
                                        x3_picture_release};

const ZgsSavePictureGame *x3_save_picture_game(void) {
    return &game;
}
