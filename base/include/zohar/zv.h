/* Video: decodes the games' movies and replacement movies into pictures.
 *
 * A movie is read from a file of the virtual file system. Pictures come out as RGBA with
 * the alpha byte at 128, the original scale's 1.0. Calls on one movie are for one thread. */
#ifndef ZOHAR_ZV_H
#define ZOHAR_ZV_H

#include "zohar/zbase.h"
#include "zohar/zfs.h"

ZOHAR_EXTERN_C_BEGIN

typedef struct ZvMovie ZvMovie;

enum { ZV_KIND_AUTO = 0, ZV_KIND_PSS = 1, ZV_KIND_IPU = 2 };

typedef struct ZvPicture {
    int width, height;
    const uint8_t *rgba; /* valid until the next call on the movie */
    int64_t index;       /* 0 for the first picture */
} ZvPicture;

typedef struct ZvOpenParams {
    int kind; /* ZV_KIND_ */
    int loop; /* start over at the end instead of reporting it */
} ZvOpenParams;

/* True when the program was built with the movie decoding library. */
bool zv_available(void);
/* Takes the file: zv_close closes it. Returns null when the file is not a movie this build reads. */
ZvMovie *zv_open(ZfsFile *file, const ZvOpenParams *params);
/* pictures is the count the container states, or -1 when it does not say. */
int zv_info(ZvMovie *m, int *width, int *height, int *rate_num, int *rate_den, int64_t *pictures);
/* 1: a picture was decoded. -1: the movie ended. A negative ZError below -1 on damage. */
int zv_next_picture(ZvMovie *m, ZvPicture *out);
void zv_close(ZvMovie *m);

ZOHAR_EXTERN_C_END

#endif
