/* Movies of the game on the video and render services.
 *
 * The game's two movie players (src/main/xgl_1.c) keep one work record per movie. This
 * module holds what the port adds to such a record: the open decoder and the runtime image
 * with the current picture. Both live in a table keyed by the address of the work record,
 * so the records themselves carry no host objects.
 *
 * The original players wrote each decoded picture into the flip buffer of the video memory
 * and the code that showed the movie drew a sprite textured with that buffer. Here the
 * picture is a runtime image, and x1_movie_draw draws that sprite. */
#ifndef X1_MOVIE_H
#define X1_MOVIE_H

#include "zohar/zr.h"

/* The drawing offset of the original: a packet coordinate less this value is a coordinate of
 * the drawing space, with 4 fraction bits. */
#define X1_MOVIE_ORIGIN_X 0x7000
#define X1_MOVIE_ORIGIN_Y 0x7200

typedef struct X1MovieInfo {
    int width, height;
    int pictures;  /* the count the file states, or -1 when it does not say */
    int is_stream; /* the file is one of the game's picture streams ("ipum") */
} X1MovieInfo;

/* Opens the movie file at path for the work record and creates its image. A movie that the
 * record still had open is closed first. path follows the rules of the game's file layer:
 * every '/' counts as '\', and a name that begins with '\' is looked up without it. Returns
 * 0, or -1 when the file does not exist or is not a movie this build decodes. */
int x1_movie_open(const void *work, const char *path, X1MovieInfo *info);
/* Decodes the next picture into the record's image. threshold0 and threshold1 are the
 * transparency thresholds of the original's decoder: a pixel whose red, green and blue are
 * all below threshold0 becomes transparent black, one whose components are all below
 * threshold1 gets alpha 0x40, every other pixel keeps alpha 0x80. When copy is not null the
 * picture's RGBA pixels are also copied there. index receives the number of the picture, 0
 * for the first. Returns 1 for a picture, -1 at the end of the movie and a lower value when
 * the file is damaged or the record has no open movie. */
int x1_movie_next(const void *work, int threshold0, int threshold1, void *copy, int *index);
/* Starts the movie over. Returns 0 or -1. */
int x1_movie_rewind(const void *work);
/* Closes the decoder and destroys the image. Does nothing for a record without a movie. */
void x1_movie_close(const void *work);

/* The image with the record's current picture, or null. It has the movie's size and stays
 * valid until the movie is closed. A caller that used the movie picture as a texture (the
 * original built a texture-set header for it with xglMovieMakeXtxHeader) binds this image. */
ZrImage *x1_movie_image(const void *work);
/* Movies open at the moment. */
int x1_movie_open_count(void);

/* The sprite that shows a movie picture. The fields are those of the original's packets.
 *
 *   Logo screen (ipuplay): corners (0x6FF8, 0x71F7) and (0x8FF8, 0x8DF7) less the origin,
 *   texels 0x2000 by 0x1C00, color 0x80808080, depth 0xFFFFFF, no blend, no tests, nearest.
 *   Field movie (GameMovieMain): the same corners and texels, depth 0xF00000,
 *   blend ZR_BLEND_FIXED with fixed_alpha = GameMovieAlpha, alpha_greater, depth_greater, linear.
 *   Battle movie (MMvExec): corners from the frame rectangle, texels = the movie's size << 4.
 *   Program stream movie: drawn by the player itself, see xglMpeg2Play. */
typedef struct X1MovieSprite {
    int x0, y0, x1, y1;    /* corners in the drawing space, 4 fraction bits */
    int texel_u, texel_v;  /* extent of the buffer shown between the corners, 4 fraction bits */
    uint32_t z;            /* 24 bits, larger is nearer */
    uint32_t rgba;         /* vertex color, 0x80 per channel leaves the picture as it is */
    uint8_t blend;         /* ZR_BLEND_ */
    uint8_t fixed_alpha;   /* FIX of the fixed blends */
    uint8_t alpha_greater; /* draw only pixels whose alpha is above 0 */
    uint8_t depth_greater; /* depth test "greater" instead of "always" */
    uint8_t linear;        /* linear filter */
} X1MovieSprite;

/* Draws the record's current picture into the frame being built. The original sprite showed
 * a region of the 512 pixel wide flip buffer, where the picture lay at the top left. A
 * picture smaller than that region covers its share of the sprite and the rest of the
 * sprite, which showed older contents of the buffer, is not drawn. No depth is written.
 * Does nothing while the record has no picture. */
void x1_movie_draw(const void *work, const X1MovieSprite *sprite);

#endif
