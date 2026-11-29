/* Episode I's editable form of a movie (zgame.h, ZGameModding.export_forms): "<path>.edit/movie.mkv".
 *
 * A program stream movie (a cutscene, data\movie\mpeg2\*.pss) becomes Matroska with its MPEG-2 video
 * stream copied as it is, with its time stamps from 0, and its sound decoded from the driver's
 * blocks to 16-bit stereo and written as FLAC. A picture stream (the signature "ipum": the logos,
 * the scene and battle movies, the monitors' movies) has no form Matroska can carry: its pictures
 * are decoded and written again without loss in FFV1, at the rate the players show them, one a
 * logic frame. Both state the 4:3 shape the pictures fill on the screen. The movie module plays
 * the form in place of the movie (x1_movie.c), and the export checks that the file it wrote gives
 * back the packets, the pictures and the sound it was made from. */
#include "x1_convert.h"

#include "zohar/za.h"
#include "zohar/zv.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace x1 {

namespace {

/* The rate of the players: one picture a logic frame. */
const int kLogicRateNum = 30000, kLogicRateDen = 1001;
/* Bytes of one channel before the other's in the sound of every movie. */
const int kInterleave = 1024;

void append(void *user, const void *data, size_t size) {
    std::vector<uint8_t> &out = *static_cast<std::vector<uint8_t> *>(user);
    const uint8_t *p = static_cast<const uint8_t *>(data);
    out.insert(out.end(), p, p + size);
}

/* The sound of a program stream movie as 16-bit stereo. False with the reason when it has none
 * that the players play. */
bool decode_sound(ZfsSystem *files, const char *path, std::vector<int16_t> &samples, int &rate, std::string &why) {
    ZfsFile *file = files ? zfs_open(files, path) : nullptr;
    ZvOpenParams params = {};
    params.kind = ZV_KIND_PSS;
    ZvPss *movie = file ? zv_pss_open(file, &params) : nullptr;
    if (!movie) {
        why = "the movie cannot be read";
        return false;
    }
    ZvPssAudioInfo info = {};
    if (zv_pss_audio_info(movie, &info) != Z_OK || info.format != ZV_PSS_AUDIO_FORMAT_ADPCM || info.channels != 2 ||
        info.interleave != static_cast<uint32_t>(kInterleave)) {
        zv_pss_close(movie);
        why = "the movie has no sound the players play";
        return false;
    }
    rate = static_cast<int>(info.sample_rate);
    std::vector<uint8_t> body;
    uint8_t piece[2 * 1024];
    for (;;) {
        const int count = zv_pss_read_audio(movie, piece, static_cast<int>(sizeof(piece)), nullptr);
        if (count < 0) {
            zv_pss_close(movie);
            why = "the sound is damaged";
            return false;
        }
        body.insert(body.end(), piece, piece + count);
        if (count < static_cast<int>(sizeof(piece)))
            break;
    }
    zv_pss_close(movie);
    /* Pieces of 1024 bytes of the left channel, then of the right; a last pair cut short gives
     * the whole blocks that both of its halves hold. Its right half starts a whole piece after the
     * left one, so its blocks are those that lie inside the stream there: past the stream's end
     * there is nothing to read. */
    int32_t history[2][2] = {};
    int16_t block[ZA_BLOCK_SAMPLES];
    for (size_t pair = 0; pair + 2 * ZA_BLOCK_BYTES <= body.size(); pair += 2 * kInterleave) {
        const size_t left = std::min<size_t>(kInterleave, body.size() - pair);
        const size_t right = body.size() > pair + kInterleave ? std::min<size_t>(kInterleave, body.size() - pair - kInterleave) : 0;
        const size_t half = std::min(left, right) / ZA_BLOCK_BYTES * ZA_BLOCK_BYTES;
        if (half == 0)
            break;
        const size_t first = samples.size();
        samples.resize(first + half / ZA_BLOCK_BYTES * ZA_BLOCK_SAMPLES * 2);
        for (int channel = 0; channel < 2; channel++) {
            const uint8_t *side = &body[pair + static_cast<size_t>(channel) * kInterleave];
            for (size_t b = 0; b < half / ZA_BLOCK_BYTES; b++) {
                za_adpcm_decode_block(side + b * ZA_BLOCK_BYTES, block, &history[channel][0], &history[channel][1]);
                for (int i = 0; i < ZA_BLOCK_SAMPLES; i++)
                    samples[first + (b * ZA_BLOCK_SAMPLES + static_cast<size_t>(i)) * 2 + static_cast<size_t>(channel)] =
                        block[i];
            }
        }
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
    const bool program = head[0] == 0 && head[1] == 0 && head[2] == 1 && head[3] == 0xBA;
    if (!stream && !program)
        return 0;
    ZvExportJob job = {};
    job.movie = data;
    job.size = static_cast<int64_t>(size);
    job.kind = stream ? ZV_KIND_IPU : ZV_KIND_PSS;
    job.video = stream ? ZV_EXPORT_LOSSLESS : ZV_EXPORT_COPY;
    job.rate_num = kLogicRateNum;
    job.rate_den = kLogicRateDen;
    job.aspect_num = 4;
    job.aspect_den = 3;
    job.check = true;
    std::vector<int16_t> samples;
    ZvExportSound sound = {};
    if (program) {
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

} // namespace x1
