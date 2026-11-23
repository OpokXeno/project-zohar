/* The sharper picture of a save for Episode II (x2_save_picture.h). */
#include "x2_save_picture.h"

#include "main/xgl_mc_request.h"
#include "x2_frame.h"
#include "x2_picture.h"
#include "x2_saves.h"

#include <stddef.h>

/* The size the slot windows draw the thumbnail at. */
#define SHOWN_WIDTH 88
#define SHOWN_HEIGHT 77

static void shot(ZsvPictureShot *out) {
    const int extend = x2_frame_picture_extend();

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
    const ZGameRunArgs *session = x2_frame_session();

    return session ? session->render : 0;
}

static const ZgsSavePictureGame game = {offsetof(struct x2_SaveData, thumbnail),
                                        sizeof(SaveThumbnail),
                                        shot,
                                        context,
                                        x2_saves_store,
                                        x2_picture_image,
                                        x2_picture_release};

const ZgsSavePictureGame *x2_save_picture_game(void) {
    return &game;
}
