/* The sharper picture of a save (zohar/zsv_picture.h) on the side of a game's save screens.
 *
 * A game describes its thumbnail once: where it lies in the save block, what of the frame it shows and
 * at what size the save screens draw it. Then:
 *   - when the game encodes its own thumbnail for a save, zgs_save_picture_take takes the sharper
 *     picture of the same frame beside it, and keeps it as the picture waiting to be written;
 *   - a write of a save block hands zgs_save_picture_sections to the store (zsv_slot_write_sections,
 *     or the card's ZgsCardConfig.sections), which writes the waiting picture when the block holds the
 *     thumbnail it was taken with;
 *   - when the screen decodes a slot's thumbnail, zgs_save_picture_load loads the slot's picture for
 *     the same pixels, and the draw of those pixels asks zgs_save_picture_image for the picture to draw
 *     in their place.
 * The picture is drawn only while the internal resolution is above the original's; at the original
 * resolution nothing of it is read or drawn and the screen is the original's.
 *
 * For one thread at a time: the game's threads, or the main thread while they wait. */
#ifndef ENGINE_ZGS_SAVE_PICTURE_H
#define ENGINE_ZGS_SAVE_PICTURE_H

#include "zohar/zsv_picture.h"

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ZgsSavePictureGame {
    uint32_t thumbnail_offset; /* the game's thumbnail in its save block */
    uint32_t thumbnail_size;
    /* The shot of the frame as it is now (ZsvPictureShot: the frame's size in the game's units, the
     * part the thumbnail shows, the size it is drawn at). */
    void (*shot)(ZsvPictureShot *out);
    ZrContext *(*context)(void);
    ZsvStore *(*store)(void);
    /* The game's runtime images by an owner key (x1_picture_image and x1_picture_release). */
    ZrImage *(*image)(const void *owner, int width, int height);
    void (*release)(const void *owner);
} ZgsSavePictureGame;

/* Takes the picture beside the thumbnail bytes (thumbnail_size of them) that the game just encoded. */
void zgs_save_picture_take(const ZgsSavePictureGame *game, const void *thumbnail);
/* The sections for a save block: the waiting picture when the block holds its thumbnail. Returns the
 * count written to out (0 or 1). */
int zgs_save_picture_sections(const ZgsSavePictureGame *game, const void *block, uint32_t size, ZsvSection *out,
                              int max);
/* Loads the picture of a slot of the store (ZSV_SLOT_AUTOSAVE included) for the thumbnail decoded into
 * pixels from the thumbnail bytes, or forgets the one held for pixels when slot is below -1 or the slot
 * has none for those bytes. pixels is the decoded thumbnail (RGBA): its alpha is the picture's. */
void zgs_save_picture_load(const ZgsSavePictureGame *game, const void *pixels, int slot, const void *thumbnail);
/* The picture to draw in place of the thumbnail pixels, with its size, or null: none loaded for them,
 * or the internal resolution is the original's. */
ZrImage *zgs_save_picture_image(const ZgsSavePictureGame *game, const void *pixels, int *width, int *height);
/* Forgets every loaded picture and the waiting one: when the save screen closes. */
void zgs_save_picture_release(const ZgsSavePictureGame *game);

#ifdef __cplusplus
}
#endif

#endif
