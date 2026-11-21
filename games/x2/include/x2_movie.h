/* The picture stream movies of the game ("ipum" files) on the video and render services.
 *
 * The game's picture stream player (src/main/xgl_1.c) keeps one work record per movie: the
 * monitors of the event scenes and the movie test of the debug menu. This module holds what the
 * port adds to such a record: the open decoder and the runtime image with the current picture.
 * They live in a table keyed by the address of the work record, so the records themselves carry
 * no host objects.
 *
 * The original fed the stream to the console's picture decoder and took the decoded pictures out
 * of it into memory or into the picture memory. Here the video services decode the file and the
 * picture goes into a runtime image, and into the caller's memory when it asks for that. */
#ifndef X2_MOVIE_H
#define X2_MOVIE_H

#include "zohar/zr.h"

#include <stdint.h>

typedef struct X2MovieInfo {
    int width, height;
    int pictures; /* the count the file states, or -1 when it does not say */
} X2MovieInfo;

/* Opens the movie file at path (a name of the game's file layer) for the work record and
 * creates its image. A movie the record still had open is closed first. Returns 0, or -1 when
 * the file does not exist or is not a movie this build decodes. */
int x2_movie_open(const void *work, const char *path, X2MovieInfo *info);
/* The same for a movie whose bytes are in memory, which the decoder reads in place: they must
 * stay valid and unchanged until the movie is closed or opened again. */
int x2_movie_open_memory(const void *work, const void *data, int64_t size, X2MovieInfo *info);
/* Decodes the next picture into the record's image. threshold0 and threshold1 are the
 * transparency thresholds of the original's decoder: a pixel whose red, green and blue are all
 * below threshold0 becomes transparent black, one whose components are all below threshold1
 * gets alpha 0x40, every other pixel keeps alpha 0x80. When copy is not null the picture's RGBA
 * pixels are also copied there, rows of the width the open reported (a picture of another size
 * is not copied). index receives the number of the picture, 0 for the first. Returns 1 for a
 * picture, -1 at the end of the movie and a lower value when the file is damaged or the record
 * has no open movie. */
int x2_movie_next(const void *work, int threshold0, int threshold1, void *copy, int *index);
/* Starts the movie over. The image keeps its picture. Returns 0 or -1. */
int x2_movie_rewind(const void *work);
/* Closes the decoder and destroys the image. Does nothing for a record without a movie. */
void x2_movie_close(const void *work);
/* The image with the record's current picture, or null before the first picture. It has the
 * movie's size and stays valid until the movie is closed. */
ZrImage *x2_movie_image(const void *work, int *width, int *height);

#endif
