/* The sound and the pacing of replacement movies and the writing of a movie's editable form: a movie
 * made here (pictures given to the export at 60 a second and a stereo sound) is written as Matroska
 * with FFV1 and FLAC and read back. The pictures come by their time, as a game asks for them at its
 * own rate, the movie ends when its last picture's time is over, the sound comes back sample for
 * sample at 48 kHz, and a sound of another rate and one channel is converted. Also the encoder of
 * the voices' ADPCM blocks, the fit of a picture by its display aspect and which file a movie plays
 * when a mod holds its form, the whole file or both. Skipped without the movie decoding library. */
#include "zohar/za.h"
#include "zohar/zfs.h"
#include "zohar/zv.h"
#include "ztest.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {

const int kWidth = 64, kHeight = 48, kPictures = 180, kRate = 60;

/* The brightness of picture index: every picture differs from the ones beside it. */
int luma_of(int64_t index) {
    return 16 + static_cast<int>(index * 7 % 200);
}

int picture(void *, int64_t index, uint8_t *y, uint8_t *u, uint8_t *v, int stride_y, int stride_uv) {
    if (index >= kPictures)
        return 0;
    for (int row = 0; row < kHeight; row++)
        std::memset(y + row * stride_y, luma_of(index), kWidth);
    for (int row = 0; row < kHeight / 2; row++) {
        std::memset(u + row * stride_uv, 128, kWidth / 2);
        std::memset(v + row * stride_uv, 128, kWidth / 2);
    }
    return 1;
}

void take(void *user, const void *data, size_t size) {
    std::vector<uint8_t> &out = *static_cast<std::vector<uint8_t> *>(user);
    const uint8_t *p = static_cast<const uint8_t *>(data);
    out.assign(p, p + size);
}

/* The red of a grey studio-range brightness, as the decoder converts it. */
int grey_of(int luma) {
    const int value = (76309 * (luma - 16) + 32768) >> 16;
    return value < 0 ? 0 : value > 255 ? 255 : value;
}

std::vector<int16_t> tone(int frames, int rate, int channels) {
    std::vector<int16_t> out(static_cast<size_t>(frames) * static_cast<size_t>(channels));
    for (int i = 0; i < frames; i++)
        for (int c = 0; c < channels; c++)
            out[static_cast<size_t>(i) * static_cast<size_t>(channels) + static_cast<size_t>(c)] =
                static_cast<int16_t>(9000.0 * std::sin(2.0 * 3.14159265358979 * (440.0 + 220.0 * c) * i / rate));
    return out;
}

std::vector<uint8_t> make_movie(const std::vector<int16_t> &samples, int rate, int channels) {
    ZvExportSound sound = {samples.data(), static_cast<int64_t>(samples.size() / static_cast<size_t>(channels)), rate,
                           channels};
    std::vector<uint8_t> out;
    ZvExportJob job = {};
    job.width = kWidth;
    job.height = kHeight;
    job.rate_num = kRate;
    job.rate_den = 1;
    job.picture = picture;
    job.aspect_num = 16;
    job.aspect_den = 9;
    job.sound = &sound;
    job.check = true;
    job.out = take;
    job.user = &out;
    const int result = zv_export_matroska(&job);
    if (result != Z_OK)
        std::printf("export: %d %s\n", result, job.error);
    ZTEST_CHECK_EQ(result, Z_OK);
    return out;
}

void write_file(const std::filesystem::path &path, const std::string &text) {
    std::filesystem::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << text;
}

} // namespace

int main(int argc, char **argv) {
    if (!zv_available()) {
        std::printf("built without the movie decoding library: skipped\n");
        return 77;
    }

    /* The encoder of the voices' blocks: a tone comes back from the voices' decoder close to what
     * went in, and the history the encoder leaves is the decoder's. */
    {
        const std::vector<int16_t> in = tone(ZA_BLOCK_SAMPLES * 400, 48000, 1);
        int32_t e1 = 0, e2 = 0, d1 = 0, d2 = 0;
        double signal = 0, noise = 0;
        for (size_t b = 0; b < in.size() / ZA_BLOCK_SAMPLES; b++) {
            uint8_t block[ZA_BLOCK_BYTES];
            int16_t out[ZA_BLOCK_SAMPLES];
            za_adpcm_encode_block(&in[b * ZA_BLOCK_SAMPLES], 0, block, &e1, &e2);
            za_adpcm_decode_block(block, out, &d1, &d2);
            ZTEST_CHECK_EQ(block[1], 0);
            for (int i = 0; i < ZA_BLOCK_SAMPLES; i++) {
                const double x = in[b * ZA_BLOCK_SAMPLES + static_cast<size_t>(i)], d = out[i] - x;
                signal += x * x;
                noise += d * d;
            }
        }
        ZTEST_CHECK_EQ(e1, d1);
        ZTEST_CHECK_EQ(e2, d2);
        const double snr = 10.0 * std::log10(signal / (noise > 0 ? noise : 1));
        std::printf("ADPCM blocks of a tone: %.1f dB of signal over the difference\n", snr);
        ZTEST_CHECK(snr > 30.0);
    }

    /* A movie of 180 pictures at 60 a second with 3 seconds of stereo sound at 48 kHz. */
    const std::vector<int16_t> stereo = tone(3 * 48000, 48000, 2);
    const std::vector<uint8_t> movie = make_movie(stereo, 48000, 2);
    ZTEST_CHECK(movie.size() > 1000);
    {
        ZvOpenParams params = {};
        ZvMovie *m = zv_open_memory(movie.data(), static_cast<int64_t>(movie.size()), &params);
        ZTEST_CHECK(m != nullptr);
        if (m) {
            int width = 0, height = 0, num = 0, den = 0;
            ZTEST_CHECK_EQ(zv_info(m, &width, &height, &num, &den, nullptr), Z_OK);
            ZTEST_CHECK_EQ(width, kWidth);
            ZTEST_CHECK_EQ(height, kHeight);
            ZTEST_CHECK_EQ(num * 1, kRate * den);
            ZTEST_CHECK_EQ(zv_display_aspect(m, &num, &den), Z_OK);
            ZTEST_CHECK_EQ(num, 16);
            ZTEST_CHECK_EQ(den, 9);
            /* Asked at 30000 / 1001 a second, as Episode I's players ask: each call shows the
             * picture of its time, the ones between are passed over. */
            int calls = 0, last = -1;
            for (;; calls++) {
                const int64_t time = calls * 1001000000LL / 30000;
                ZvPicture p = {};
                const int result = zv_picture_at(m, time, &p);
                if (result == -1)
                    break;
                ZTEST_CHECK(result == 1 || result == 0);
                if (result == 1) {
                    /* Matroska keeps the times in milliseconds: picture k starts at k / 60 s rounded,
                     * and counts within a millisecond. */
                    int64_t due = 0;
                    while (due + 1 < kPictures && ((due + 1) * 1000 * 2 + kRate) / (2 * kRate) * 1000 <= time + 1000)
                        due++;
                    ZTEST_CHECK_EQ(p.rgba[0], grey_of(luma_of(due)));
                    ZTEST_CHECK(p.rgba[0] != last);
                    last = p.rgba[0];
                }
                if (calls > 200)
                    break;
            }
            /* The last picture starts at 2.983 s, so the call at 3.003 s shows it, and the movie is over at
             * the next call, 3.036 s, the first after its end at 3 s. */
            ZTEST_CHECK_EQ(calls, 91);
            zv_close(m);
        }
        /* Asked at 120 a second, every second call keeps the picture before. */
        m = zv_open_memory(movie.data(), static_cast<int64_t>(movie.size()), &params);
        if (m) {
            int news = 0, keeps = 0;
            for (int k = 0;; k++) {
                ZvPicture p = {};
                const int result = zv_picture_at(m, k * 1000000LL / 120, &p);
                if (result == -1)
                    break;
                news += result == 1;
                keeps += result == 0;
            }
            ZTEST_CHECK_EQ(news, kPictures);
            ZTEST_CHECK_EQ(keeps, kPictures);
            zv_close(m);
        }
    }

    /* The sound comes back as it went in, then ends. */
    {
        ZvSound *s = zv_sound_open_memory(movie.data(), static_cast<int64_t>(movie.size()));
        ZTEST_CHECK(s != nullptr);
        if (s) {
            std::vector<int16_t> got;
            std::vector<int16_t> piece(2 * 1000);
            for (;;) {
                const int n = zv_sound_read(s, piece.data(), 1000);
                ZTEST_CHECK(n >= 0);
                got.insert(got.end(), piece.begin(), piece.begin() + 2 * (n > 0 ? n : 0));
                if (n < 1000)
                    break;
            }
            ZTEST_CHECK_EQ(got.size(), stereo.size());
            ZTEST_CHECK(got == stereo);
            ZTEST_CHECK_EQ(zv_sound_read(s, piece.data(), 1000), 0);
            zv_sound_close(s);
        }
    }

    /* A sound of one channel at 44.1 kHz comes as 48 kHz stereo, both sides alike, as long. */
    {
        const std::vector<int16_t> mono = tone(3 * 44100, 44100, 1);
        const std::vector<uint8_t> other = make_movie(mono, 44100, 1);
        ZvSound *s = zv_sound_open_memory(other.data(), static_cast<int64_t>(other.size()));
        ZTEST_CHECK(s != nullptr);
        if (s) {
            std::vector<int16_t> all(2 * 200000);
            const int n = zv_sound_read(s, all.data(), 200000);
            ZTEST_CHECK(n > 144000 - 100 && n < 144000 + 100);
            bool alike = true;
            for (int i = 0; i < n; i++)
                alike = alike && all[static_cast<size_t>(i) * 2] == all[static_cast<size_t>(i) * 2 + 1];
            ZTEST_CHECK(alike);
            zv_sound_close(s);
        }
    }

    /* The fit by the display aspect: in a 4:3 area of 512 x 448, 16:9 keeps the width, 4:3 fills it,
     * 1:1 keeps the height; in an area one third wider, 4:3 keeps the height in the middle. */
    {
        int r[4];
        zv_fit_picture(16, 9, 0, 0, 512, 448, 4 * 512, 3 * 512, r);
        ZTEST_CHECK(r[0] == 0 && r[2] == 512 && r[1] == 56 && r[3] == 392);
        zv_fit_picture(4, 3, 0, 0, 512, 448, 4 * 512, 3 * 512, r);
        ZTEST_CHECK(r[0] == 0 && r[1] == 0 && r[2] == 512 && r[3] == 448);
        zv_fit_picture(1, 1, 0, 0, 512, 448, 4 * 512, 3 * 512, r);
        ZTEST_CHECK(r[0] == 64 && r[2] == 448 && r[1] == 0 && r[3] == 448);
        zv_fit_picture(4, 3, -85, 0, 597, 448, 4 * 682, 3 * 512, r);
        ZTEST_CHECK(r[1] == 0 && r[3] == 448 && r[0] == -85 + (682 - 512) / 2 && r[2] - r[0] == 512);
    }

    /* Which file a movie plays: the game's file, a mod's form above it, a whole file of a higher mod
     * above that form, and a form beside the whole file in one mod. */
    {
        const std::filesystem::path dir = std::filesystem::path(argc > 1 ? argv[1] : ".") / "test_zv_movie_sound_work";
        std::filesystem::remove_all(dir);
        write_file(dir / "game/movie/a.sfd", "game");
        write_file(dir / "form/movie/a.sfd.edit/movie.mkv", "form");
        write_file(dir / "whole/movie/a.sfd", "whole");
        write_file(dir / "both/movie/a.sfd", "both");
        write_file(dir / "both/movie/a.sfd.edit/movie.mkv", "both form");
        const auto played = [](ZfsSystem *fs) {
            bool form = false;
            ZfsFile *f = zv_open_movie_file(fs, "movie\\a.sfd", &form);
            std::string text;
            if (f) {
                text.resize(static_cast<size_t>(zfs_size(f)));
                zfs_read(f, 0, text.data(), zfs_size(f));
                zfs_close(f);
            }
            return text + (form ? " (form)" : "");
        };
        const uint32_t flags = ZFS_FOLDER_SLASHES | ZFS_FOLDER_COLON_FOLDERS;
        ZfsSystem *fs = zfs_create(0);
        zfs_mount_folder(fs, (dir / "game").string().c_str(), 0, flags);
        ZTEST_CHECK(played(fs) == std::string("game"));
        zfs_mount_folder(fs, (dir / "form").string().c_str(), ZFS_OVERRIDE_PRIORITY, flags);
        ZTEST_CHECK(played(fs) == std::string("form (form)"));
        zfs_mount_folder(fs, (dir / "whole").string().c_str(), ZFS_OVERRIDE_PRIORITY + 1, flags);
        ZTEST_CHECK(played(fs) == std::string("whole"));
        zfs_mount_folder(fs, (dir / "both").string().c_str(), ZFS_OVERRIDE_PRIORITY + 2, flags);
        ZTEST_CHECK(played(fs) == std::string("both form (form)"));
        char form[256];
        ZTEST_CHECK(zv_movie_form(fs, "movie\\a.sfd", form, sizeof(form)));
        ZTEST_CHECK(std::string(form) == "movie\\a.sfd.edit\\movie.mkv");
        ZTEST_CHECK(!zv_movie_form(fs, "movie\\b.sfd", form, sizeof(form)));
        zfs_destroy(fs);
        std::filesystem::remove_all(dir);
    }
    ZTEST_END();
}
