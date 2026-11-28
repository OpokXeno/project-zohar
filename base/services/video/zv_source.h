/* The bytes a movie is read from, a file of the virtual file system or memory, as the movie
 * decoding library reads them: through callbacks of an I/O context. Internal to the video module. */
#ifndef ZOHAR_ZV_SOURCE_H
#define ZOHAR_ZV_SOURCE_H

#include "zohar/zfs.h"

#ifdef ZOHAR_HAVE_FFMPEG

extern "C" {
#include <libavformat/avformat.h>
}

namespace zv {

struct Source {
    ZfsFile *file = nullptr;
    /* Bytes in memory, read instead of a file. */
    const uint8_t *memory = nullptr;
    int64_t memory_size = 0;
    int64_t position = 0;
};

int log_channel();
int64_t source_size(const Source *s);
/* Reads the first bytes of the source, zeros past its end. */
void source_head(const Source *s, uint8_t *out, int size);
/* An I/O context that reads the source, for avformat. Free it with free_io. */
AVIOContext *open_io(Source *s);
void free_io(AVIOContext **io);
/* The reader of a movie's kind: ZV_KIND_AUTO looks at the first bytes. Null leaves the choice to
 * the library's probing. */
const AVInputFormat *input_format(const Source *s, int kind);

} // namespace zv

#endif

#endif
