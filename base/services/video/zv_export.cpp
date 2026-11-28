/* Writing a movie as Matroska: the editable form of the games' movies. */
#include "zohar/zv.h"

#include "zohar/zlog.h"

#include <cstdio>
#include <cstring>

#ifdef ZOHAR_HAVE_FFMPEG

#include "zv_source.h"

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/channel_layout.h>
#include <libavutil/imgutils.h>
#include <libavutil/pixdesc.h>
}

#include <algorithm>
#include <vector>

namespace {

/* The file being written, in memory, with the seeks the muxer makes to fill in sizes. */
struct Output {
    std::vector<uint8_t> bytes;
    int64_t position = 0;
};

int write_callback(void *user, const uint8_t *data, int size) {
    Output *o = static_cast<Output *>(user);
    const size_t end = static_cast<size_t>(o->position) + static_cast<size_t>(size);
    if (o->bytes.size() < end)
        o->bytes.resize(end);
    std::memcpy(&o->bytes[static_cast<size_t>(o->position)], data, static_cast<size_t>(size));
    o->position += size;
    return size;
}

int64_t output_seek(void *user, int64_t offset, int whence) {
    Output *o = static_cast<Output *>(user);
    if (whence == AVSEEK_SIZE)
        return static_cast<int64_t>(o->bytes.size());
    int64_t target = offset;
    if ((whence & 3) == SEEK_CUR)
        target = o->position + offset;
    else if ((whence & 3) == SEEK_END)
        target = static_cast<int64_t>(o->bytes.size()) + offset;
    if (target < 0)
        return AVERROR(EINVAL);
    o->position = target;
    return target;
}

struct Export {
    ZvExportJob *job = nullptr;
    /* The source movie. */
    zv::Source source;
    AVIOContext *in_io = nullptr;
    AVFormatContext *in = nullptr;
    int in_stream = -1;
    AVCodecContext *decoder = nullptr;
    /* The file written. */
    Output output;
    AVIOContext *out_io = nullptr;
    AVFormatContext *out = nullptr;
    AVStream *video = nullptr;
    AVCodecContext *video_encoder = nullptr;
    AVStream *sound = nullptr;
    AVCodecContext *sound_encoder = nullptr;
    AVFrame *frame = nullptr;
    AVFrame *sound_frame = nullptr;
    AVPacket *packet = nullptr;
    int64_t sound_written = 0; /* frames of the sound handed to its encoder */
    bool sound_done = false;

    ~Export() {
        if (packet)
            av_packet_free(&packet);
        if (frame)
            av_frame_free(&frame);
        if (sound_frame)
            av_frame_free(&sound_frame);
        if (video_encoder)
            avcodec_free_context(&video_encoder);
        if (sound_encoder)
            avcodec_free_context(&sound_encoder);
        if (decoder)
            avcodec_free_context(&decoder);
        if (out)
            avformat_free_context(out);
        if (out_io) {
            av_freep(&out_io->buffer);
            avio_context_free(&out_io);
        }
        if (in)
            avformat_close_input(&in);
        zv::free_io(&in_io);
    }
};

int fail(Export &e, int error, const char *text) {
    std::snprintf(e.job->error, sizeof(e.job->error), "%s", text);
    return error;
}

/* Writes the packets an encoder has ready into the file, on stream. */
int drain(Export &e, AVCodecContext *encoder, AVStream *stream) {
    for (;;) {
        const int got = avcodec_receive_packet(encoder, e.packet);
        if (got == AVERROR(EAGAIN) || got == AVERROR_EOF)
            return Z_OK;
        if (got < 0)
            return fail(e, Z_ERROR_UNSUPPORTED, "an encoder failed");
        av_packet_rescale_ts(e.packet, encoder->time_base, stream->time_base);
        e.packet->stream_index = stream->index;
        if (av_interleaved_write_frame(e.out, e.packet) < 0)
            return fail(e, Z_ERROR_IO, "the file cannot be written");
    }
}

int open_sound(Export &e) {
    const ZvExportSound *s = e.job->sound;
    const AVCodec *flac = avcodec_find_encoder(AV_CODEC_ID_FLAC);
    if (!flac)
        return fail(e, Z_ERROR_UNSUPPORTED, "this build has no FLAC encoder");
    e.sound_encoder = avcodec_alloc_context3(flac);
    e.sound_encoder->sample_fmt = AV_SAMPLE_FMT_S16;
    e.sound_encoder->sample_rate = s->rate;
    av_channel_layout_default(&e.sound_encoder->ch_layout, s->channels);
    e.sound_encoder->time_base = AVRational{1, s->rate};
    e.sound_encoder->flags |= AV_CODEC_FLAG_BITEXACT;
    if (e.out->oformat->flags & AVFMT_GLOBALHEADER)
        e.sound_encoder->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
    if (avcodec_open2(e.sound_encoder, flac, nullptr) < 0)
        return fail(e, Z_ERROR_UNSUPPORTED, "the FLAC encoder does not take the sound");
    e.sound = avformat_new_stream(e.out, nullptr);
    avcodec_parameters_from_context(e.sound->codecpar, e.sound_encoder);
    e.sound->time_base = e.sound_encoder->time_base;
    e.sound_frame = av_frame_alloc();
    return Z_OK;
}

/* Hands the sound to its encoder up to time (in microseconds), all of it at the end. */
int write_sound(Export &e, int64_t time, bool end) {
    const ZvExportSound *s = e.job->sound;
    if (!e.sound_encoder || e.sound_done)
        return Z_OK;
    const int64_t until = end ? s->frames : std::min<int64_t>(s->frames, av_rescale(time, s->rate, 1000000));
    const int piece = e.sound_encoder->frame_size > 0 ? e.sound_encoder->frame_size : 4608;
    while (e.sound_written < until && (end || until - e.sound_written >= piece)) {
        const int n = static_cast<int>(std::min<int64_t>(piece, s->frames - e.sound_written));
        av_frame_unref(e.sound_frame);
        e.sound_frame->format = AV_SAMPLE_FMT_S16;
        e.sound_frame->sample_rate = s->rate;
        e.sound_frame->nb_samples = n;
        av_channel_layout_copy(&e.sound_frame->ch_layout, &e.sound_encoder->ch_layout);
        if (av_frame_get_buffer(e.sound_frame, 0) < 0)
            return fail(e, Z_ERROR_OUT_OF_MEMORY, "no memory for the sound");
        std::memcpy(e.sound_frame->data[0], s->samples + e.sound_written * s->channels,
                    static_cast<size_t>(n) * static_cast<size_t>(s->channels) * sizeof(int16_t));
        e.sound_frame->pts = e.sound_written;
        if (avcodec_send_frame(e.sound_encoder, e.sound_frame) < 0)
            return fail(e, Z_ERROR_UNSUPPORTED, "the FLAC encoder refused the sound");
        e.sound_written += n;
        const int result = drain(e, e.sound_encoder, e.sound);
        if (result != Z_OK)
            return result;
    }
    if (end) {
        avcodec_send_frame(e.sound_encoder, nullptr);
        e.sound_done = true;
        return drain(e, e.sound_encoder, e.sound);
    }
    return Z_OK;
}

void set_aspect(Export &e, int width, int height, AVRational source) {
    AVRational pixel = source;
    if (e.job->aspect_num > 0 && e.job->aspect_den > 0)
        av_reduce(&pixel.num, &pixel.den, static_cast<int64_t>(e.job->aspect_num) * height,
                  static_cast<int64_t>(e.job->aspect_den) * width, INT32_MAX);
    if (pixel.num > 0 && pixel.den > 0) {
        e.video->sample_aspect_ratio = pixel;
        e.video->codecpar->sample_aspect_ratio = pixel;
        if (e.video_encoder)
            e.video_encoder->sample_aspect_ratio = pixel;
    }
}

int open_input(Export &e) {
    e.source.memory = static_cast<const uint8_t *>(e.job->movie);
    e.source.memory_size = e.job->size;
    e.in_io = zv::open_io(&e.source);
    e.in = avformat_alloc_context();
    e.in->pb = e.in_io;
    if (avformat_open_input(&e.in, nullptr, zv::input_format(&e.source, e.job->kind), nullptr) < 0) {
        e.in = nullptr;
        return fail(e, Z_ERROR_FORMAT, "the movie cannot be read");
    }
    if (avformat_find_stream_info(e.in, nullptr) < 0)
        return fail(e, Z_ERROR_FORMAT, "the movie's streams cannot be read");
    e.in_stream = av_find_best_stream(e.in, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
    if (e.in_stream < 0)
        return fail(e, Z_ERROR_FORMAT, "the movie has no video stream");
    return Z_OK;
}

/* The display place of each picture of an MPEG-1 or MPEG-2 video stream, from the temporal
 * reference of its picture header counted from its group's first picture. False when a packet
 * holds no picture header. */
bool display_places(const std::vector<AVPacket *> &packets, std::vector<int64_t> &places) {
    int64_t group = 0, pictures = 0;
    places.clear();
    for (const AVPacket *p : packets) {
        int64_t place = -1;
        for (int i = 0; i + 5 < p->size; i++) {
            const uint8_t *b = p->data + i;
            if (b[0] != 0 || b[1] != 0 || b[2] != 1)
                continue;
            if (b[3] == 0xB8)
                group = pictures;
            else if (b[3] == 0x00 && place < 0)
                place = group + ((b[4] << 2) | (b[5] >> 6));
        }
        if (place < 0)
            return false;
        places.push_back(place);
        pictures++;
    }
    return true;
}

/* The video stream's packets as they are, with time stamps from 0. */
int copy_video(Export &e) {
    AVStream *in = e.in->streams[e.in_stream];
    e.video = avformat_new_stream(e.out, nullptr);
    avcodec_parameters_copy(e.video->codecpar, in->codecpar);
    e.video->codecpar->codec_tag = 0;
    e.video->time_base = in->time_base;
    e.video->avg_frame_rate = in->avg_frame_rate;
    e.video->r_frame_rate = in->r_frame_rate;
    set_aspect(e, in->codecpar->width, in->codecpar->height, av_guess_sample_aspect_ratio(e.in, in, nullptr));
    if (e.job->sound && open_sound(e) != Z_OK)
        return Z_ERROR_UNSUPPORTED;
    if (avformat_write_header(e.out, nullptr) < 0)
        return fail(e, Z_ERROR_UNSUPPORTED, "the file's header cannot be written");
    std::vector<AVPacket *> packets;
    bool unstamped = false;
    while (av_read_frame(e.in, e.packet) >= 0) {
        if (e.packet->stream_index == e.in_stream) {
            unstamped = unstamped || e.packet->pts == AV_NOPTS_VALUE;
            packets.push_back(av_packet_clone(e.packet));
        }
        av_packet_unref(e.packet);
    }
    struct Free {
        std::vector<AVPacket *> &list;
        ~Free() {
            for (AVPacket *p : list)
                av_packet_free(&p);
        }
    } free_packets{packets};
    int64_t start = in->start_time;
    /* The games show the pictures of their movies one after the other at the stated rate, whatever
     * the stamps of the file say, and some of their files stamp only some pictures: every picture of
     * an MPEG-1 or MPEG-2 stream is stamped from its display place at the stated rate, and decoded
     * one picture before the latest it may be shown at, so that the form plays as the game plays
     * the movie. */
    const bool mpeg = in->codecpar->codec_id == AV_CODEC_ID_MPEG1VIDEO || in->codecpar->codec_id == AV_CODEC_ID_MPEG2VIDEO;
    if (unstamped || mpeg) {
        std::vector<int64_t> places;
        const AVRational rate = in->avg_frame_rate.num ? in->avg_frame_rate : in->r_frame_rate;
        if (!mpeg || rate.num <= 0 || !display_places(packets, places))
            return fail(e, Z_ERROR_UNSUPPORTED, "the pictures of the movie have no time stamps");
        const AVRational period = {rate.den, rate.num};
        for (size_t i = 0; i < packets.size(); i++) {
            packets[i]->pts = av_rescale_q(places[i], period, in->time_base);
            packets[i]->dts = av_rescale_q(static_cast<int64_t>(i) - 1, period, in->time_base);
        }
        start = 0;
    }
    for (AVPacket *p : packets) {
        if (start == AV_NOPTS_VALUE)
            start = p->dts != AV_NOPTS_VALUE ? p->dts : p->pts;
        if (p->pts != AV_NOPTS_VALUE)
            p->pts -= start;
        if (p->dts != AV_NOPTS_VALUE)
            p->dts -= start;
        const int64_t time = p->dts != AV_NOPTS_VALUE ? av_rescale_q(p->dts, in->time_base, AVRational{1, 1000000}) : 0;
        av_packet_rescale_ts(p, in->time_base, e.video->time_base);
        p->stream_index = e.video->index;
        p->pos = -1;
        if (av_interleaved_write_frame(e.out, p) < 0)
            return fail(e, Z_ERROR_IO, "a picture cannot be written");
        const int result = write_sound(e, time, false);
        if (result != Z_OK)
            return result;
    }
    return Z_OK;
}

int open_ffv1(Export &e, int width, int height, AVRational rate, int format) {
    const AVCodec *ffv1 = avcodec_find_encoder(AV_CODEC_ID_FFV1);
    if (!ffv1)
        return fail(e, Z_ERROR_UNSUPPORTED, "this build has no FFV1 encoder");
    e.video_encoder = avcodec_alloc_context3(ffv1);
    e.video_encoder->width = width;
    e.video_encoder->height = height;
    e.video_encoder->pix_fmt = static_cast<AVPixelFormat>(format);
    e.video_encoder->time_base = AVRational{rate.den, rate.num};
    e.video_encoder->framerate = rate;
    e.video_encoder->level = 3;
    e.video_encoder->flags |= AV_CODEC_FLAG_BITEXACT;
    e.video_encoder->thread_count = 0;
    if (e.out->oformat->flags & AVFMT_GLOBALHEADER)
        e.video_encoder->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
    if (avcodec_open2(e.video_encoder, ffv1, nullptr) < 0)
        return fail(e, Z_ERROR_UNSUPPORTED, "the FFV1 encoder does not take the pictures");
    e.video = avformat_new_stream(e.out, nullptr);
    avcodec_parameters_from_context(e.video->codecpar, e.video_encoder);
    e.video->time_base = e.video_encoder->time_base;
    e.video->avg_frame_rate = rate;
    return Z_OK;
}

int encode_picture(Export &e, AVFrame *picture, int64_t index) {
    picture->pts = index;
    if (avcodec_send_frame(e.video_encoder, picture) < 0)
        return fail(e, Z_ERROR_UNSUPPORTED, "the FFV1 encoder refused a picture");
    int result = drain(e, e.video_encoder, e.video);
    if (result != Z_OK)
        return result;
    return write_sound(e, av_rescale(index, 1000000LL * e.video_encoder->time_base.num, e.video_encoder->time_base.den), false);
}

/* The pictures of the movie decoded and written again without loss. */
int lossless_video(Export &e) {
    AVStream *in = e.in->streams[e.in_stream];
    const AVCodec *codec = avcodec_find_decoder(in->codecpar->codec_id);
    if (!codec)
        return fail(e, Z_ERROR_UNSUPPORTED, "the movie's pictures cannot be decoded");
    e.decoder = avcodec_alloc_context3(codec);
    avcodec_parameters_to_context(e.decoder, in->codecpar);
    if (avcodec_open2(e.decoder, codec, nullptr) < 0)
        return fail(e, Z_ERROR_UNSUPPORTED, "the movie's pictures cannot be decoded");
    AVRational rate = e.job->rate_num > 0 && e.job->rate_den > 0 ? AVRational{e.job->rate_num, e.job->rate_den}
                      : in->avg_frame_rate.num ? in->avg_frame_rate
                                               : in->r_frame_rate;
    if (rate.num <= 0 || rate.den <= 0)
        rate = AVRational{30000, 1001};
    int64_t index = 0;
    bool draining = false;
    for (;;) {
        const int got = avcodec_receive_frame(e.decoder, e.frame);
        if (got == 0) {
            if (!e.video_encoder) {
                if (open_ffv1(e, e.frame->width, e.frame->height, rate, e.frame->format) != Z_OK)
                    return Z_ERROR_UNSUPPORTED;
                set_aspect(e, e.frame->width, e.frame->height, av_guess_sample_aspect_ratio(e.in, in, e.frame));
                if (e.job->sound && open_sound(e) != Z_OK)
                    return Z_ERROR_UNSUPPORTED;
                if (avformat_write_header(e.out, nullptr) < 0)
                    return fail(e, Z_ERROR_UNSUPPORTED, "the file's header cannot be written");
            }
            const int result = encode_picture(e, e.frame, index++);
            av_frame_unref(e.frame);
            if (result != Z_OK)
                return result;
            continue;
        }
        if (got == AVERROR_EOF)
            break;
        if (got != AVERROR(EAGAIN))
            return fail(e, Z_ERROR_CORRUPT, "a picture of the movie is damaged");
        if (draining)
            break;
        if (av_read_frame(e.in, e.packet) < 0) {
            avcodec_send_packet(e.decoder, nullptr);
            draining = true;
            continue;
        }
        if (e.packet->stream_index == e.in_stream)
            avcodec_send_packet(e.decoder, e.packet);
        av_packet_unref(e.packet);
    }
    if (!e.video_encoder)
        return fail(e, Z_ERROR_FORMAT, "the movie has no picture");
    avcodec_send_frame(e.video_encoder, nullptr);
    return drain(e, e.video_encoder, e.video);
}

/* The caller's pictures, written without loss. */
int given_video(Export &e) {
    ZvExportJob *job = e.job;
    if (job->width <= 0 || job->height <= 0 || job->rate_num <= 0 || job->rate_den <= 0)
        return fail(e, Z_ERROR_INVALID_ARGUMENT, "the pictures have no size or rate");
    if (open_ffv1(e, job->width, job->height, AVRational{job->rate_num, job->rate_den}, AV_PIX_FMT_YUV420P) != Z_OK)
        return Z_ERROR_UNSUPPORTED;
    set_aspect(e, job->width, job->height, AVRational{1, 1});
    if (job->sound && open_sound(e) != Z_OK)
        return Z_ERROR_UNSUPPORTED;
    if (avformat_write_header(e.out, nullptr) < 0)
        return fail(e, Z_ERROR_UNSUPPORTED, "the file's header cannot be written");
    for (int64_t index = 0;; index++) {
        av_frame_unref(e.frame);
        e.frame->format = AV_PIX_FMT_YUV420P;
        e.frame->width = job->width;
        e.frame->height = job->height;
        if (av_frame_get_buffer(e.frame, 0) < 0)
            return fail(e, Z_ERROR_OUT_OF_MEMORY, "no memory for a picture");
        if (job->picture(job->user, index, e.frame->data[0], e.frame->data[1], e.frame->data[2], e.frame->linesize[0],
                         e.frame->linesize[1]) != 1)
            break;
        const int result = encode_picture(e, e.frame, index);
        if (result != Z_OK)
            return result;
    }
    avcodec_send_frame(e.video_encoder, nullptr);
    return drain(e, e.video_encoder, e.video);
}


/* ---- The check of a written file ---- */

/* Reads a movie in memory: the format and a decoder for one stream of it. */
struct Reader {
    zv::Source source;
    AVIOContext *io = nullptr;
    AVFormatContext *format = nullptr;
    AVCodecContext *codec = nullptr;
    AVPacket *packet = nullptr;
    AVFrame *frame = nullptr;
    int stream = -1;
    bool draining = false;

    ~Reader() {
        if (packet)
            av_packet_free(&packet);
        if (frame)
            av_frame_free(&frame);
        if (codec)
            avcodec_free_context(&codec);
        if (format)
            avformat_close_input(&format);
        zv::free_io(&io);
    }

    bool open(const void *data, int64_t size, int kind, AVMediaType type) {
        source.memory = static_cast<const uint8_t *>(data);
        source.memory_size = size;
        io = zv::open_io(&source);
        format = avformat_alloc_context();
        format->pb = io;
        if (avformat_open_input(&format, nullptr, zv::input_format(&source, kind), nullptr) < 0) {
            format = nullptr;
            return false;
        }
        if (avformat_find_stream_info(format, nullptr) < 0)
            return false;
        stream = av_find_best_stream(format, type, -1, -1, nullptr, 0);
        packet = av_packet_alloc();
        frame = av_frame_alloc();
        return stream >= 0;
    }

    bool open_decoder() {
        const AVCodec *c = avcodec_find_decoder(format->streams[stream]->codecpar->codec_id);
        if (!c)
            return false;
        codec = avcodec_alloc_context3(c);
        avcodec_parameters_to_context(codec, format->streams[stream]->codecpar);
        return avcodec_open2(codec, c, nullptr) >= 0;
    }

    /* The next packet of the stream: 1, or 0 at the end. */
    int next_packet() {
        for (;;) {
            av_packet_unref(packet);
            if (av_read_frame(format, packet) < 0)
                return 0;
            if (packet->stream_index == stream)
                return 1;
        }
    }

    /* The next decoded frame: 1, 0 at the end, -1 on damage. */
    int next_frame() {
        for (;;) {
            const int got = avcodec_receive_frame(codec, frame);
            if (got == 0)
                return 1;
            if (got == AVERROR_EOF)
                return 0;
            if (got != AVERROR(EAGAIN))
                return -1;
            if (draining)
                return 0;
            if (!next_packet()) {
                avcodec_send_packet(codec, nullptr);
                draining = true;
                continue;
            }
            avcodec_send_packet(codec, packet);
        }
    }
};

bool same_planes(const AVFrame *a, const AVFrame *b) {
    if (a->width != b->width || a->height != b->height || a->format != b->format)
        return false;
    const AVPixFmtDescriptor *d = av_pix_fmt_desc_get(static_cast<AVPixelFormat>(a->format));
    if (!d)
        return false;
    const int bytes = (d->comp[0].depth + 7) / 8;
    for (int p = 0; p < 3; p++) {
        const int shift_x = p == 0 ? 0 : d->log2_chroma_w, shift_y = p == 0 ? 0 : d->log2_chroma_h;
        const int width = AV_CEIL_RSHIFT(a->width, shift_x) * bytes, height = AV_CEIL_RSHIFT(a->height, shift_y);
        for (int y = 0; y < height; y++)
            if (std::memcmp(a->data[p] + static_cast<ptrdiff_t>(y) * a->linesize[p],
                            b->data[p] + static_cast<ptrdiff_t>(y) * b->linesize[p], static_cast<size_t>(width)))
                return false;
    }
    return true;
}

/* The written file against what went in: the video packets byte for byte (a copy) or the decoded
 * pictures (written without loss), and the decoded sound sample for sample. */
int check_file(ZvExportJob *job, const std::vector<uint8_t> &bytes) {
    const int64_t size = static_cast<int64_t>(bytes.size());
    Reader written;
    if (!written.open(bytes.data(), size, ZV_KIND_AUTO, AVMEDIA_TYPE_VIDEO)) {
        std::snprintf(job->error, sizeof(job->error), "the written file cannot be read");
        return Z_ERROR_CORRUPT;
    }
    if (job->movie) {
        Reader source;
        if (!source.open(job->movie, job->size, job->kind, AVMEDIA_TYPE_VIDEO)) {
            std::snprintf(job->error, sizeof(job->error), "the movie cannot be read again");
            return Z_ERROR_CORRUPT;
        }
        int64_t pictures = 0;
        if (job->video == ZV_EXPORT_COPY) {
            for (;; pictures++) {
                const int a = source.next_packet(), b = written.next_packet();
                if (a != b || (a && (source.packet->size != written.packet->size ||
                                     std::memcmp(source.packet->data, written.packet->data,
                                                 static_cast<size_t>(source.packet->size))))) {
                    std::snprintf(job->error, sizeof(job->error), "packet %lld of the video differs", (long long)pictures);
                    return Z_ERROR_CORRUPT;
                }
                if (!a)
                    break;
            }
        } else {
            if (!source.open_decoder() || !written.open_decoder()) {
                std::snprintf(job->error, sizeof(job->error), "the pictures cannot be decoded again");
                return Z_ERROR_CORRUPT;
            }
            for (;; pictures++) {
                const int a = source.next_frame(), b = written.next_frame();
                if (a < 0 || b < 0 || a != b || (a && !same_planes(source.frame, written.frame))) {
                    std::snprintf(job->error, sizeof(job->error), "picture %lld differs", (long long)pictures);
                    return Z_ERROR_CORRUPT;
                }
                if (!a)
                    break;
                av_frame_unref(source.frame);
                av_frame_unref(written.frame);
            }
        }
    }
    if (job->sound) {
        Reader sound;
        if (!sound.open(bytes.data(), size, ZV_KIND_AUTO, AVMEDIA_TYPE_AUDIO) || !sound.open_decoder()) {
            std::snprintf(job->error, sizeof(job->error), "the written sound cannot be decoded");
            return Z_ERROR_CORRUPT;
        }
        const ZvExportSound *s = job->sound;
        const size_t total = static_cast<size_t>(s->frames) * static_cast<size_t>(s->channels);
        size_t at = 0;
        for (;;) {
            const int got = sound.next_frame();
            if (got < 0) {
                std::snprintf(job->error, sizeof(job->error), "the written sound is damaged");
                return Z_ERROR_CORRUPT;
            }
            if (!got)
                break;
            const AVFrame *f = sound.frame;
            const bool planar = av_sample_fmt_is_planar(static_cast<AVSampleFormat>(f->format));
            const AVSampleFormat packed = av_get_packed_sample_fmt(static_cast<AVSampleFormat>(f->format));
            for (int i = 0; i < f->nb_samples; i++) {
                for (int c = 0; c < s->channels; c++) {
                    int32_t v = 0;
                    const uint8_t *plane = f->extended_data[planar ? c : 0];
                    const int k = planar ? i : i * s->channels + c;
                    if (packed == AV_SAMPLE_FMT_S16)
                        v = reinterpret_cast<const int16_t *>(plane)[k];
                    else if (packed == AV_SAMPLE_FMT_S32)
                        v = reinterpret_cast<const int32_t *>(plane)[k] >> 16;
                    if (at >= total || v != s->samples[at]) {
                        std::snprintf(job->error, sizeof(job->error), "sample %llu of the sound differs",
                                      (unsigned long long)(at / static_cast<size_t>(s->channels)));
                        return Z_ERROR_CORRUPT;
                    }
                    at++;
                }
            }
            av_frame_unref(sound.frame);
        }
        if (at != total) {
            std::snprintf(job->error, sizeof(job->error), "the written sound has %llu of %llu samples",
                          (unsigned long long)at, (unsigned long long)total);
            return Z_ERROR_CORRUPT;
        }
    }
    return Z_OK;
}

} // namespace

int zv_export_matroska(ZvExportJob *job) {
    if (!job || !job->out || (!job->movie && !job->picture))
        return Z_ERROR_INVALID_ARGUMENT;
    job->error[0] = 0;
    av_log_set_level(AV_LOG_ERROR);
    Export e;
    e.job = job;
    if (job->sound && (job->sound->rate <= 0 || job->sound->channels <= 0 || job->sound->frames < 0 ||
                       (job->sound->frames > 0 && !job->sound->samples)))
        return fail(e, Z_ERROR_INVALID_ARGUMENT, "the sound has no rate or channels");
    if (job->movie) {
        const int result = open_input(e);
        if (result != Z_OK)
            return result;
    }
    if (avformat_alloc_output_context2(&e.out, nullptr, "matroska", nullptr) < 0 || !e.out)
        return fail(e, Z_ERROR_UNSUPPORTED, "this build cannot write Matroska");
    /* The same movie gives the same file: no random identifier, no version strings. */
    e.out->flags |= AVFMT_FLAG_BITEXACT;
    const int buffer_size = 64 * 1024;
    e.out_io = avio_alloc_context(static_cast<uint8_t *>(av_malloc(buffer_size)), buffer_size, 1, &e.output, nullptr,
                                  write_callback, output_seek);
    e.out->pb = e.out_io;
    e.frame = av_frame_alloc();
    e.packet = av_packet_alloc();
    int result = !job->movie                       ? given_video(e)
                 : job->video == ZV_EXPORT_COPY ? copy_video(e)
                                                  : lossless_video(e);
    if (result == Z_OK)
        result = write_sound(e, 0, true);
    if (result != Z_OK)
        return result;
    if (av_write_trailer(e.out) < 0)
        return fail(e, Z_ERROR_IO, "the end of the file cannot be written");
    avio_flush(e.out_io);
    if (job->check) {
        const int checked = check_file(job, e.output.bytes);
        if (checked != Z_OK)
            return checked;
    }
    job->out(job->user, e.output.bytes.data(), e.output.bytes.size());
    return Z_OK;
}

#else /* a build without the movie decoding library */

int zv_export_matroska(ZvExportJob *job) {
    if (job)
        std::snprintf(job->error, sizeof(job->error), "this build has no movie library");
    return Z_ERROR_UNSUPPORTED;
}

#endif
