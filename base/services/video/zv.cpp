/* Movie decoding on the FFmpeg libraries, which are loaded as shared libraries. */
#include "zohar/zv.h"

#include "zohar/zlog.h"

#ifdef ZOHAR_HAVE_FFMPEG

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/imgutils.h>
}

#include <algorithm>
#include <cstring>
#include <vector>

struct ZvMovie {
    ZfsFile *file = nullptr;
    /* A movie opened from memory reads these bytes instead of a file. */
    const uint8_t *memory = nullptr;
    int64_t memory_size = 0;
    int64_t position = 0;
    AVIOContext *io = nullptr;
    AVFormatContext *format = nullptr;
    AVCodecContext *codec = nullptr;
    AVFrame *frame = nullptr;
    AVPacket *packet = nullptr;
    int video_stream = -1;
    bool loop = false;
    bool draining = false;
    int64_t index = 0;
    std::vector<uint8_t> rgba;
};

namespace {

int log_channel() {
    static const int channel = zlog_channel("video");
    return channel;
}

int64_t source_size(const ZvMovie *m) {
    return m->memory ? m->memory_size : zfs_size(m->file);
}

int read_callback(void *user, uint8_t *buffer, int size) {
    ZvMovie *m = static_cast<ZvMovie *>(user);
    int64_t left = source_size(m) - m->position;
    if (left <= 0)
        return AVERROR_EOF;
    int n = static_cast<int>(std::min<int64_t>(size, left));
    if (m->memory)
        std::memcpy(buffer, m->memory + m->position, static_cast<size_t>(n));
    else if (zfs_read(m->file, m->position, buffer, n) != Z_OK)
        return AVERROR(EIO);
    m->position += n;
    return n;
}

int64_t seek_callback(void *user, int64_t offset, int whence) {
    ZvMovie *m = static_cast<ZvMovie *>(user);
    if (whence == AVSEEK_SIZE)
        return source_size(m);
    int64_t target = offset;
    if ((whence & 3) == SEEK_CUR)
        target = m->position + offset;
    else if ((whence & 3) == SEEK_END)
        target = source_size(m) + offset;
    if (target < 0 || target > source_size(m))
        return AVERROR(EINVAL);
    m->position = target;
    return target;
}

uint8_t clamp8(int v) {
    return static_cast<uint8_t>(v < 0 ? 0 : v > 255 ? 255 : v);
}

/* Planar 4:2:0 or 4:2:2 or 4:4:4 video with the studio range of standard-definition video
 * (the matrix of the games' movies) into RGBA. */
void convert(const AVFrame *f, int shift_x, int shift_y, bool full_range, std::vector<uint8_t> &out) {
    out.resize(static_cast<size_t>(f->width) * static_cast<size_t>(f->height) * 4);
    for (int y = 0; y < f->height; y++) {
        const uint8_t *row_y = f->data[0] + static_cast<ptrdiff_t>(y) * f->linesize[0];
        const uint8_t *row_u = f->data[1] + static_cast<ptrdiff_t>(y >> shift_y) * f->linesize[1];
        const uint8_t *row_v = f->data[2] + static_cast<ptrdiff_t>(y >> shift_y) * f->linesize[2];
        uint8_t *dst = &out[static_cast<size_t>(y) * static_cast<size_t>(f->width) * 4];
        for (int x = 0; x < f->width; x++) {
            int luma = row_y[x], cb = row_u[x >> shift_x] - 128, cr = row_v[x >> shift_x] - 128;
            int r, g, b;
            if (full_range) {
                r = luma + ((91881 * cr + 32768) >> 16);
                g = luma - ((22554 * cb + 46802 * cr + 32768) >> 16);
                b = luma + ((116130 * cb + 32768) >> 16);
            } else {
                int c = 76309 * (luma - 16);
                r = (c + 104597 * cr + 32768) >> 16;
                g = (c - 25675 * cb - 53279 * cr + 32768) >> 16;
                b = (c + 132201 * cb + 32768) >> 16;
            }
            dst[0] = clamp8(r);
            dst[1] = clamp8(g);
            dst[2] = clamp8(b);
            dst[3] = 128;
            dst += 4;
        }
    }
}

void release(ZvMovie *m) {
    if (m->packet)
        av_packet_free(&m->packet);
    if (m->frame)
        av_frame_free(&m->frame);
    if (m->codec)
        avcodec_free_context(&m->codec);
    if (m->format)
        avformat_close_input(&m->format);
    if (m->io) {
        av_freep(&m->io->buffer);
        avio_context_free(&m->io);
    }
    if (m->file)
        zfs_close(m->file);
    delete m;
}

} // namespace

bool zv_available(void) {
    return true;
}

namespace {

/* Opens the decoder on the source that m names, a file or bytes in memory. Frees m and
 * returns null when the source is not a movie this build reads. */
ZvMovie *open_source(ZvMovie *m, const ZvOpenParams *params) {
    av_log_set_level(AV_LOG_ERROR);
    m->loop = params && params->loop;
    int kind = params ? params->kind : ZV_KIND_AUTO;
    if (kind == ZV_KIND_AUTO) {
        uint8_t head[4] = {};
        if (source_size(m) >= 4) {
            if (m->memory)
                std::memcpy(head, m->memory, 4);
            else
                zfs_read(m->file, 0, head, 4);
        }
        if (!std::memcmp(head, "ipum", 4))
            kind = ZV_KIND_IPU;
        else if (head[0] == 0 && head[1] == 0 && head[2] == 1 && head[3] == 0xBA)
            kind = ZV_KIND_PSS;
    }
    const AVInputFormat *input = nullptr;
    if (kind == ZV_KIND_IPU)
        input = av_find_input_format("ipu");
    else if (kind == ZV_KIND_PSS)
        input = av_find_input_format("mpeg");

    const int buffer_size = 64 * 1024;
    uint8_t *buffer = static_cast<uint8_t *>(av_malloc(buffer_size));
    m->io = avio_alloc_context(buffer, buffer_size, 0, m, read_callback, nullptr, seek_callback);
    m->format = avformat_alloc_context();
    m->format->pb = m->io;
    if (avformat_open_input(&m->format, nullptr, input, nullptr) < 0) {
        /* A failed open frees the format context itself. */
        m->format = nullptr;
        release(m);
        return nullptr;
    }
    if (avformat_find_stream_info(m->format, nullptr) < 0) {
        release(m);
        return nullptr;
    }
    const AVCodec *decoder = nullptr;
    m->video_stream = av_find_best_stream(m->format, AVMEDIA_TYPE_VIDEO, -1, -1, &decoder, 0);
    if (m->video_stream < 0 || !decoder) {
        zlog_write(log_channel(), ZLOG_WARN, "the movie has no video stream this build decodes");
        release(m);
        return nullptr;
    }
    m->codec = avcodec_alloc_context3(decoder);
    avcodec_parameters_to_context(m->codec, m->format->streams[m->video_stream]->codecpar);
    if (avcodec_open2(m->codec, decoder, nullptr) < 0) {
        release(m);
        return nullptr;
    }
    m->frame = av_frame_alloc();
    m->packet = av_packet_alloc();
    return m;
}

} // namespace

ZvMovie *zv_open(ZfsFile *file, const ZvOpenParams *params) {
    if (!file)
        return nullptr;
    ZvMovie *m = new ZvMovie();
    m->file = file;
    return open_source(m, params);
}

ZvMovie *zv_open_memory(const void *data, int64_t size, const ZvOpenParams *params) {
    if (!data || size <= 0)
        return nullptr;
    ZvMovie *m = new ZvMovie();
    m->memory = static_cast<const uint8_t *>(data);
    m->memory_size = size;
    return open_source(m, params);
}

int zv_info(ZvMovie *m, int *width, int *height, int *rate_num, int *rate_den, int64_t *pictures) {
    const AVStream *stream = m->format->streams[m->video_stream];
    if (width)
        *width = m->codec->width;
    if (height)
        *height = m->codec->height;
    AVRational rate = stream->avg_frame_rate.num ? stream->avg_frame_rate : stream->r_frame_rate;
    if (rate_num)
        *rate_num = rate.num;
    if (rate_den)
        *rate_den = rate.den;
    if (pictures)
        *pictures = stream->nb_frames > 0 ? stream->nb_frames : -1;
    return Z_OK;
}

int zv_next_picture(ZvMovie *m, ZvPicture *out) {
    for (;;) {
        int got = avcodec_receive_frame(m->codec, m->frame);
        if (got == 0) {
            int shift_x = 1, shift_y = 1;
            bool full_range = m->frame->color_range == AVCOL_RANGE_JPEG;
            switch (m->frame->format) {
            case AV_PIX_FMT_YUVJ420P: full_range = true; break;
            case AV_PIX_FMT_YUV420P: break;
            case AV_PIX_FMT_YUV422P: shift_y = 0; break;
            case AV_PIX_FMT_YUV444P: shift_x = shift_y = 0; break;
            default:
                zlog_write(log_channel(), ZLOG_ERROR, "picture format %d is not handled", m->frame->format);
                return Z_ERROR_UNSUPPORTED;
            }
            convert(m->frame, shift_x, shift_y, full_range, m->rgba);
            out->width = m->frame->width;
            out->height = m->frame->height;
            out->rgba = m->rgba.data();
            out->index = m->index++;
            return 1;
        }
        if (got == AVERROR_EOF) {
            if (!m->loop)
                return -1;
            /* Start over. */
            avcodec_flush_buffers(m->codec);
            if (av_seek_frame(m->format, m->video_stream, 0, AVSEEK_FLAG_BACKWARD | AVSEEK_FLAG_BYTE) < 0 &&
                avformat_seek_file(m->format, -1, INT64_MIN, 0, INT64_MAX, AVSEEK_FLAG_BYTE) < 0)
                return -1;
            m->draining = false;
            continue;
        }
        if (got != AVERROR(EAGAIN))
            return Z_ERROR_CORRUPT;
        if (m->draining)
            return -1;
        /* The decoder wants more data. */
        int read = av_read_frame(m->format, m->packet);
        if (read < 0) {
            avcodec_send_packet(m->codec, nullptr);
            m->draining = true;
            continue;
        }
        if (m->packet->stream_index == m->video_stream)
            avcodec_send_packet(m->codec, m->packet);
        av_packet_unref(m->packet);
    }
}

void zv_close(ZvMovie *m) {
    if (m)
        release(m);
}

#else /* a build without the movie decoding library */

bool zv_available(void) {
    return false;
}

ZvMovie *zv_open(ZfsFile *file, const ZvOpenParams *) {
    if (file)
        zfs_close(file);
    return nullptr;
}

ZvMovie *zv_open_memory(const void *, int64_t, const ZvOpenParams *) {
    return nullptr;
}

int zv_info(ZvMovie *, int *, int *, int *, int *, int64_t *) {
    return Z_ERROR_UNSUPPORTED;
}

int zv_next_picture(ZvMovie *, ZvPicture *) {
    return -1;
}

void zv_close(ZvMovie *) {}

#endif
