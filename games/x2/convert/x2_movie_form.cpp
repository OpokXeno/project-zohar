/* Episode II's editable form of a movie (zgame.h, ZGameModding.export_forms): "<path>.edit/movie.mkv".
 *
 * A story movie (movie\*.sfd, an MPEG-1 system stream) becomes Matroska with its MPEG-1 video stream
 * copied as it is, with its time stamps from 0, and its ADX sound (stream 0xC0) decoded to 16-bit
 * stereo as the stream player decodes it and written as FLAC. The Dolby Digital copy of the sound
 * (stream 0xC1), which the movie player never plays, is left out. An event movie (an IPU picture
 * stream of a monitor, the signature "ipum") has no form Matroska can carry: its pictures are
 * decoded and written again without loss in FFV1, one for each of the game's frames of two fields.
 * Both state the 4:3 shape the pictures fill on the screen. The movie player plays the form in
 * place of the movie (movie_player.c, x2_movie.c), and the export checks that the file it wrote
 * gives back the packets, the pictures and the sound it was made from. */
#include "x2_convert.h"

#include "x2_sound_forms.h"
#include "zohar/zv.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace x2 {

namespace {

/* The rate of the event movies: one picture for each frame of two fields. */
const int kEventRateNum = 30000, kEventRateDen = 1001;
/* The audio stream of the story movies that holds ADX. */
const int kAdxStream = 0xC0;

void append(void *user, const void *data, size_t size) {
    std::vector<uint8_t> &out = *static_cast<std::vector<uint8_t> *>(user);
    const uint8_t *p = static_cast<const uint8_t *>(data);
    out.insert(out.end(), p, p + size);
}

/* The ADX sound of a story movie as 16-bit stereo, decoded as the stream player decodes it: to the
 * sample count of its header or its end mark. False with the reason when the movie has none. */
bool decode_sound(ZfsSystem *files, const char *path, std::vector<int16_t> &samples, int &rate, std::string &why) {
    ZfsFile *file = files ? zfs_open(files, path) : nullptr;
    ZvSfdAudio *audio = file ? zv_sfd_audio_open(file, kAdxStream) : nullptr;
    if (!audio) {
        why = "the movie has no ADX sound stream";
        return false;
    }
    std::vector<uint8_t> adx;
    uint8_t piece[16384];
    for (;;) {
        const int count = zv_sfd_audio_read(audio, piece, static_cast<int>(sizeof(piece)));
        if (count < 0) {
            zv_sfd_audio_close(audio);
            why = "the sound cannot be read";
            return false;
        }
        adx.insert(adx.end(), piece, piece + count);
        if (count < static_cast<int>(sizeof(piece)))
            break;
    }
    zv_sfd_audio_close(audio);
    int channels = 0;
    uint32_t stated = 0;
    std::vector<int16_t> decoded;
    if (!adx_decode_stream(adx.data(), adx.size(), decoded, channels, stated, why))
        return false;
    rate = static_cast<int>(stated);
    for (size_t i = 0; i < decoded.size() / static_cast<size_t>(channels); i++) {
        samples.push_back(decoded[i * static_cast<size_t>(channels)]);
        samples.push_back(decoded[i * static_cast<size_t>(channels) + static_cast<size_t>(channels - 1)]);
    }
    return true;
}

} // namespace

int export_movie_form(ZfsSystem *files, const char *path, const void *data, size_t size,
                      void (*form)(void *user, const char *name, const void *data, size_t size), void *user,
                      std::string &why) {
    const uint8_t *head = static_cast<const uint8_t *>(data);
    if (!data || size < 4)
        return 0;
    const bool stream = std::memcmp(head, "ipum", 4) == 0;
    const bool system = head[0] == 0 && head[1] == 0 && head[2] == 1 && head[3] == 0xBA;
    if (!stream && !system)
        return 0;
    ZvExportJob job = {};
    job.movie = data;
    job.size = static_cast<int64_t>(size);
    job.kind = stream ? ZV_KIND_IPU : ZV_KIND_PSS;
    job.video = stream ? ZV_EXPORT_LOSSLESS : ZV_EXPORT_COPY;
    job.rate_num = kEventRateNum;
    job.rate_den = kEventRateDen;
    job.aspect_num = 4;
    job.aspect_den = 3;
    job.check = true;
    std::vector<int16_t> samples;
    ZvExportSound sound = {};
    if (system) {
        int rate = 0;
        if (!decode_sound(files, path, samples, rate, why))
            return Z_ERROR_FORMAT;
        sound.samples = samples.data();
        sound.frames = static_cast<int64_t>(samples.size() / 2);
        sound.rate = rate;
        sound.channels = 2;
        job.sound = &sound;
    }
    std::vector<uint8_t> out;
    job.out = append;
    job.user = &out;
    const int result = zv_export_matroska(&job);
    if (result != Z_OK) {
        why = job.error;
        return result;
    }
    form(user, ZV_MOVIE_FORM, out.data(), out.size());
    return 1;
}

int import_movie_form(const char *path, const void *data, size_t size, const ZGameFormFile *forms, int count,
                      std::string &why) {
    (void)path;
    const uint8_t *head = static_cast<const uint8_t *>(data);
    const bool movie = data && size >= 4 &&
                       (std::memcmp(head, "ipum", 4) == 0 || (head[0] == 0 && head[1] == 0 && head[2] == 1 && head[3] == 0xBA));
    for (int i = 0; movie && i < count; i++) {
        if (!forms[i].name || std::strcmp(forms[i].name, ZV_MOVIE_FORM) != 0)
            continue;
        char error[256] = "";
        const int result = zv_check_movie(forms[i].data, static_cast<int64_t>(forms[i].size), error, sizeof(error));
        if (result != Z_OK)
            why = std::string(ZV_MOVIE_FORM) + ": " + error;
        return result;
    }
    return Z_ERROR_UNSUPPORTED;
}

} // namespace x2
