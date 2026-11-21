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
/* The same for a movie whose bytes are in memory. The bytes are not copied: they must stay
 * valid and unchanged until zv_close. */
ZvMovie *zv_open_memory(const void *data, int64_t size, const ZvOpenParams *params);
/* pictures is the count the container states, or -1 when it does not say. */
int zv_info(ZvMovie *m, int *width, int *height, int *rate_num, int *rate_den, int64_t *pictures);
/* 1: a picture was decoded. -1: the movie ended. A negative ZError below -1 on damage. */
int zv_next_picture(ZvMovie *m, ZvPicture *out);
void zv_close(ZvMovie *m);

/* ---- The games' program stream movies (PSS) ----
 *
 * A PSS movie is an MPEG-2 program stream in packs of 16 KiB with one video stream and one
 * audio stream in private stream 1. The pictures are decoded on a worker thread that stays one
 * picture ahead of the caller. The audio is not decoded: its bytes are handed out as they are
 * in the file, in the sound driver's ADPCM layout, for the game's own stream voices.
 *
 * Pictures and audio are read independently of each other, so the caller may pull the audio
 * as far ahead of the pictures as it likes. A looping movie starts both over at their end, each
 * on its own, and the audio positions start again at 0. Calls on one movie are for one thread. */
typedef struct ZvPss ZvPss;

enum { ZV_PSS_PACK_SIZE = 16384, ZV_PSS_AUDIO_FORMAT_ADPCM = 0x10 };

/* The sound header of the audio stream's first packet. */
typedef struct ZvPssAudioInfo {
    uint32_t format;      /* ZV_PSS_AUDIO_FORMAT_ADPCM in the games' movies */
    uint32_t sample_rate; /* samples per second */
    uint32_t channels;
    uint32_t interleave;  /* bytes of one channel before the next channel's bytes */
    int32_t loop_start, loop_end; /* -1: none */
    uint32_t body_size;   /* the size the stream announces, which a file may fall short of */
} ZvPssAudioInfo;

/* One audio packet's part of the sound body. */
typedef struct ZvPssAudioBlock {
    const uint8_t *data; /* valid until the next audio call on the movie */
    int bytes;
    int64_t position;    /* offset of the first byte in the sound body */
    int64_t pts;         /* the packet's time stamp in 90 kHz ticks, or -1 */
    int64_t first_pts;   /* the time stamp of the movie's first audio packet, or -1 */
} ZvPssAudioBlock;

/* True when the file starts like a program stream. Reads the file's first bytes and leaves it
 * open, so a path that a mod overrides with another container can go to zv_open instead. */
bool zv_pss_probe(ZfsFile *file);
/* Takes the file: zv_pss_close closes it, and so does a failed open. Returns once the first
 * picture is decoded, or null when the file is not a movie of this kind. Of the parameters
 * only loop is used. */
ZvPss *zv_pss_open(ZfsFile *file, const ZvOpenParams *params);
/* pictures is always -1: a program stream does not state its picture count. */
int zv_pss_info(ZvPss *m, int *width, int *height, int *rate_num, int *rate_den, int64_t *pictures);
/* Z_ERROR_NOT_FOUND when the movie has no audio stream. */
int zv_pss_audio_info(ZvPss *m, ZvPssAudioInfo *out);
/* The next picture in display order, waiting for the worker when it is not ready yet.
 * 1: a picture. -1: the movie ended. A negative ZError below -1 on damage. */
int zv_pss_next_picture(ZvPss *m, ZvPicture *out);
/* The next audio packet's bytes in file order, or what zv_pss_read_audio left of it.
 * 1: a block. -1: the audio ended. A negative ZError below -1 on damage. */
int zv_pss_next_audio_block(ZvPss *m, ZvPssAudioBlock *out);
/* Copies up to bytes bytes of the sound body in file order and returns the count, which is
 * smaller than asked only at the end and 0 after it. position receives the offset of the first
 * copied byte in the sound body and may be null. A negative ZError on damage. */
int zv_pss_read_audio(ZvPss *m, void *out, int bytes, int64_t *position);
/* The number of sound body bytes the file really holds. The first call walks every pack of
 * the file, later calls return the remembered value. A negative ZError on damage. */
int64_t zv_pss_audio_total(ZvPss *m);
void zv_pss_close(ZvPss *m);

/* ---- The sound of the games' Sofdec movies (SFD) ----
 *
 * A Sofdec movie is an MPEG-1 system stream in packs of 2 KiB. Its video is decoded by zv_open
 * (ZV_KIND_AUTO takes it for a program stream and reads the pictures). The sound is not decoded
 * here: the reader hands out the bytes of one audio stream as the file holds them. The games'
 * movies carry two, ADX in stream 0xC0 and AC-3 in 0xC1, and the bytes of the first are an ADX
 * file. The reader runs on its own place in the file, so the pictures and the sound may be read
 * at different speeds. Calls on one reader are for one thread. */
typedef struct ZvSfdAudio ZvSfdAudio;

/* Takes the file: zv_sfd_audio_close closes it, and so does a failed open. stream_id is the
 * stream's code, 0xC0 to 0xDF. Returns null when the file is not an MPEG-1 system stream or has
 * no such stream. */
ZvSfdAudio *zv_sfd_audio_open(ZfsFile *file, int stream_id);
/* Copies up to bytes bytes of the stream in file order and returns the count, which is smaller
 * than asked only at the end and 0 after it. A negative ZError when the file cannot be read. */
int zv_sfd_audio_read(ZvSfdAudio *a, void *out, int bytes);
/* The time stamp of the stream's first packet in 90 kHz ticks, or -1 when it has none. */
int64_t zv_sfd_audio_first_pts(ZvSfdAudio *a);
void zv_sfd_audio_close(ZvSfdAudio *a);

ZOHAR_EXTERN_C_END

#endif
