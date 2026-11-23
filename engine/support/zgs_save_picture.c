/* The sharper picture of a save on the side of a game's save screens (engine/zgs_save_picture.h). */
#include "engine/zgs_save_picture.h"

#include <stdlib.h>
#include <string.h>

/* Pictures loaded at once: one for each thumbnail a save screen keeps decoded. */
#define SHELF_SIZE 32

typedef struct Shelf {
    const void *pixels; /* the decoded thumbnail the picture stands for, or null */
    unsigned char *rgba;
    int width, height;
    ZrImage *uploaded; /* the image the pixels were last sent to */
} Shelf;

static ZsvPicture *sWaiting;
static Shelf sShelf[SHELF_SIZE];

void zgs_save_picture_take(const ZgsSavePictureGame *game, const void *thumbnail) {
    ZsvPictureShot shot;

    zsv_picture_free(sWaiting);
    sWaiting = 0;
    if (game == 0 || thumbnail == 0)
        return;
    memset(&shot, 0, sizeof(shot));
    game->shot(&shot);
    sWaiting = zsv_picture_take(game->context(), &shot, thumbnail, game->thumbnail_size);
}

int zgs_save_picture_sections(const ZgsSavePictureGame *game, const void *block, uint32_t size, ZsvSection *out,
                              int max) {
    if (game == 0 || block == 0 || max < 1 || sWaiting == 0 || game->thumbnail_offset + game->thumbnail_size > size)
        return 0;
    return zsv_picture_section(sWaiting, (const unsigned char *)block + game->thumbnail_offset, game->thumbnail_size,
                               out)
               ? 1
               : 0;
}

static void shelf_clear(const ZgsSavePictureGame *game, Shelf *entry) {
    if (entry->rgba != 0 && game != 0 && game->release != 0)
        game->release(entry->rgba);
    free(entry->rgba);
    memset(entry, 0, sizeof(*entry));
}

static Shelf *shelf_find(const void *pixels) {
    int i;

    for (i = 0; i < SHELF_SIZE; i++)
        if (sShelf[i].pixels == pixels)
            return &sShelf[i];
    return 0;
}

/* The size the screens draw the thumbnail at now, or false at the original resolution. */
static int shown_size(const ZgsSavePictureGame *game, int *width, int *height) {
    ZsvPictureShot shot;

    memset(&shot, 0, sizeof(shot));
    game->shot(&shot);
    return zsv_picture_size(game->context(), &shot, width, height);
}

void zgs_save_picture_load(const ZgsSavePictureGame *game, const void *pixels, int slot, const void *thumbnail) {
    Shelf *entry;
    ZsvPicture *picture;
    const unsigned char *source;
    int width = 0, height = 0;
    int i;

    if (game == 0 || pixels == 0)
        return;
    entry = shelf_find(pixels);
    if (entry != 0)
        shelf_clear(game, entry);
    if (slot < ZSV_SLOT_AUTOSAVE || thumbnail == 0 || !shown_size(game, &width, &height))
        return;
    picture = zsv_picture_load(game->store(), slot, thumbnail, game->thumbnail_size, width, height);
    if (picture == 0)
        return;
    entry = shelf_find(0);
    source = zsv_picture_pixels(picture, &width, &height);
    if (entry != 0 && source != 0) {
        entry->rgba = malloc((size_t)width * height * 4);
        if (entry->rgba != 0) {
            const unsigned char alpha = ((const unsigned char *)pixels)[3];

            memcpy(entry->rgba, source, (size_t)width * height * 4);
            for (i = 0; i < width * height; i++)
                entry->rgba[i * 4 + 3] = alpha;
            entry->pixels = pixels;
            entry->width = width;
            entry->height = height;
        }
    }
    zsv_picture_free(picture);
}

ZrImage *zgs_save_picture_image(const ZgsSavePictureGame *game, const void *pixels, int *width, int *height) {
    Shelf *entry;
    ZrImage *image;
    int shown_width, shown_height;

    if (game == 0 || pixels == 0 || (entry = shelf_find(pixels)) == 0 || !shown_size(game, &shown_width, &shown_height))
        return 0;
    image = game->image(entry->rgba, entry->width, entry->height);
    if (image == 0)
        return 0;
    if (image != entry->uploaded) {
        zr_image_update(image, entry->rgba);
        entry->uploaded = image;
    }
    if (width)
        *width = entry->width;
    if (height)
        *height = entry->height;
    return image;
}

void zgs_save_picture_release(const ZgsSavePictureGame *game) {
    int i;

    for (i = 0; i < SHELF_SIZE; i++)
        if (sShelf[i].pixels != 0)
            shelf_clear(game, &sShelf[i]);
    zsv_picture_free(sWaiting);
    sWaiting = 0;
}
