/* The program stream movies against the user's converted game data: picture counts, picture
 * size, the sound header and the sound byte count, which is compared with a plain walk of
 * the packs written here. Without the data or without the decoding library the test is
 * skipped with exit code 77: no movie can be part of the repository.
 *
 * The pack comes from ZOHAR_TEST_PACK, or is out/x1/main.zpk of the source tree. When
 * ZOHAR_TEST_PSS_DUMP names a folder, three pictures of the first movie are written there as
 * PPM files. */
#include "zohar/zfs.h"
#include "zohar/zv.h"
#include "ztest.h"

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <set>
#include <string>
#include <vector>
#include "x1_test_data.h"

#define DEFAULT_PACK X1_TEST_MAIN_PACK

namespace {

struct Walk {
    int64_t packs = 0, audio_packets = 0, audio_bytes = 0, pictures = 0;
    uint32_t format = 0, sample_rate = 0, channels = 0, interleave = 0, body_size = 0;
    int64_t first_audio_offset = -1;
};

uint32_t le32(const uint8_t *p) {
    return static_cast<uint32_t>(p[0]) | static_cast<uint32_t>(p[1]) << 8 | static_cast<uint32_t>(p[2]) << 16 |
           static_cast<uint32_t>(p[3]) << 24;
}

/* An independent reading of the file: packs of 16,384 bytes, a 14-byte pack header, then
 * packets with a 16-bit length. Counts the sound body bytes and the picture start codes. */
bool walk_file(ZfsFile *file, Walk *w) {
    const int pack_size = 16384;
    uint8_t pack[16384];
    int64_t size = zfs_size(file);
    uint32_t window = 0xffffffffu; /* the last four bytes of the video stream */
    for (int64_t at = 0; at + pack_size <= size; at += pack_size) {
        if (zfs_read(file, at, pack, pack_size) != Z_OK)
            return false;
        if (pack[0] != 0 || pack[1] != 0 || pack[2] != 1 || pack[3] != 0xBA)
            return false;
        w->packs++;
        int i = 14 + (pack[13] & 7);
        while (i + 6 <= pack_size && pack[i] == 0 && pack[i + 1] == 0 && pack[i + 2] == 1 && pack[i + 3] >= 0xBB) {
            int id = pack[i + 3];
            int length = pack[i + 4] << 8 | pack[i + 5];
            if (id == 0xBD || id == 0xE0) {
                int start = i + 9 + pack[i + 8];
                int end = i + 6 + length;
                if (id == 0xE0) {
                    for (int k = start; k < end; k++) {
                        window = window << 8 | pack[k];
                        if (window == 0x00000100u)
                            w->pictures++;
                    }
                } else {
                    start += 4; /* the stream tag */
                    if (w->audio_packets == 0) {
                        w->first_audio_offset = at + i;
                        w->format = le32(&pack[start + 8]);
                        w->sample_rate = le32(&pack[start + 12]);
                        w->channels = le32(&pack[start + 16]);
                        w->interleave = le32(&pack[start + 20]);
                        w->body_size = le32(&pack[start + 36]);
                        start += 40;
                    }
                    w->audio_packets++;
                    w->audio_bytes += end - start;
                }
            }
            i += 6 + length;
        }
    }
    return true;
}

uint64_t hash_picture(const ZvPicture &p) {
    uint64_t h = 1469598103934665603ull;
    size_t n = static_cast<size_t>(p.width) * static_cast<size_t>(p.height) * 4;
    for (size_t i = 0; i < n; i++)
        h = (h ^ p.rgba[i]) * 1099511628211ull;
    return h;
}

void write_ppm(const std::string &path, const ZvPicture &p) {
    FILE *f = fopen(path.c_str(), "wb");
    if (!f)
        return;
    fprintf(f, "P6\n%d %d\n255\n", p.width, p.height);
    for (int i = 0; i < p.width * p.height; i++)
        fwrite(p.rgba + i * 4, 1, 3, f);
    fclose(f);
}

/* Decodes one movie to its end. documented_pictures is the count of the format notes, or 0. */
void check_movie(ZfsSystem *fs, const char *key, int64_t documented_pictures, bool full, const char *dump) {
    ZfsFile *file = zfs_open(fs, key);
    ZTEST_CHECK(file != nullptr);
    if (!file)
        return;
    Walk walk;
    ZTEST_CHECK(walk_file(file, &walk));
    ZTEST_CHECK(zv_pss_probe(file));

    ZvOpenParams params = {ZV_KIND_PSS, 0};
    ZvPss *movie = zv_pss_open(file, &params);
    ZTEST_CHECK(movie != nullptr);
    if (!movie)
        return;
    int width = 0, height = 0, rate_num = 0, rate_den = 0;
    int64_t stated = 0;
    ZTEST_CHECK_EQ(zv_pss_info(movie, &width, &height, &rate_num, &rate_den, &stated), Z_OK);
    ZTEST_CHECK_EQ(width, 512);
    ZTEST_CHECK_EQ(height, 448);
    ZTEST_CHECK_EQ(rate_num, 30000);
    ZTEST_CHECK_EQ(rate_den, 1001);
    ZTEST_CHECK_EQ(stated, -1);

    /* The sound header against the format notes and against the walk. */
    ZvPssAudioInfo audio = {};
    ZTEST_CHECK_EQ(zv_pss_audio_info(movie, &audio), Z_OK);
    ZTEST_CHECK_EQ(audio.format, ZV_PSS_AUDIO_FORMAT_ADPCM);
    ZTEST_CHECK_EQ(audio.sample_rate, 48000);
    ZTEST_CHECK_EQ(audio.channels, 2);
    ZTEST_CHECK_EQ(audio.interleave, 0x400);
    ZTEST_CHECK_EQ(audio.loop_start, -1);
    ZTEST_CHECK_EQ(audio.loop_end, -1);
    ZTEST_CHECK_EQ(audio.format, walk.format);
    ZTEST_CHECK_EQ(audio.sample_rate, walk.sample_rate);
    ZTEST_CHECK_EQ(audio.channels, walk.channels);
    ZTEST_CHECK_EQ(audio.interleave, walk.interleave);
    ZTEST_CHECK_EQ(audio.body_size, walk.body_size);
    ZTEST_CHECK_EQ(audio.body_size % 2048, 0);

    /* The first audio block comes before any picture was asked for. */
    ZvPssAudioBlock block = {};
    ZTEST_CHECK_EQ(zv_pss_next_audio_block(movie, &block), 1);
    ZTEST_CHECK_EQ(block.position, 0);
    ZTEST_CHECK(block.bytes > 0 && block.data != nullptr);
    ZTEST_CHECK(block.pts >= 0 && block.pts == block.first_pts);
    int64_t pulled = block.bytes, blocks = 1, next_position = block.bytes;
    /* The sound driver's frames are 16 bytes with a shift and filter byte and a flag byte.
     * The first frame of a stream is silence with both at 0 in the usual encoders, so only the
     * flag byte's range is checked. */
    ZTEST_CHECK(block.bytes >= 16 && block.data[1] <= 7);

    /* Half of the rest through the copying call in odd pieces, then the blocks again. */
    int64_t total = zv_pss_audio_total(movie);
    ZTEST_CHECK_EQ(total, walk.audio_bytes);
    std::vector<uint8_t> piece(5000);
    while (pulled < total / 2) {
        int64_t position = -1;
        int got = zv_pss_read_audio(movie, piece.data(), static_cast<int>(piece.size()), &position);
        ZTEST_CHECK_EQ(position, next_position);
        if (got <= 0)
            break;
        pulled += got;
        next_position += got;
    }
    for (;;) {
        int result = zv_pss_next_audio_block(movie, &block);
        if (result != 1) {
            ZTEST_CHECK_EQ(result, -1);
            break;
        }
        ZTEST_CHECK_EQ(block.position, next_position);
        pulled += block.bytes;
        next_position += block.bytes;
        blocks++;
    }
    ZTEST_CHECK_EQ(pulled, walk.audio_bytes);
    ZTEST_CHECK_EQ(zv_pss_read_audio(movie, piece.data(), 16, nullptr), 0);
    ZTEST_CHECK_EQ(zv_pss_audio_total(movie), walk.audio_bytes);

    /* Every picture, with the whole audio already read. */
    std::set<uint64_t> hashes;
    int64_t count = 0, sampled = 0;
    long long sum = 0;
    auto start = std::chrono::steady_clock::now();
    ZvPicture picture = {};
    for (;;) {
        int result = zv_pss_next_picture(movie, &picture);
        if (result != 1) {
            ZTEST_CHECK_EQ(result, -1);
            break;
        }
        if (picture.index != count || picture.width != width || picture.height != height) {
            ZTEST_CHECK(!"picture index or size");
            break;
        }
        bool dump_this = full && dump && (count == 60 || count == walk.pictures / 2 || count == walk.pictures - 600);
        if (count % 100 == 50 || dump_this) {
            hashes.insert(hash_picture(picture));
            sampled++;
            for (int i = 0; i < width * height * 4; i += 4099)
                sum += picture.rgba[i];
            ZTEST_CHECK_EQ(picture.rgba[3], 128);
        }
        if (dump_this)
            write_ppm(std::string(dump) + "/picture_" + std::to_string(count) + ".ppm", picture);
        count++;
    }
    double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    ZTEST_CHECK_EQ(zv_pss_next_picture(movie, &picture), -1);
    printf("%s: %lld packs, %lld pictures decoded (%lld picture headers in the stream, %lld documented), "
           "%.0f pictures per second\n",
           key, static_cast<long long>(walk.packs), static_cast<long long>(count),
           static_cast<long long>(walk.pictures), static_cast<long long>(documented_pictures),
           seconds > 0 ? static_cast<double>(count) / seconds : 0.0);
    printf("  audio: %lld bytes in %lld blocks (walk: %lld bytes in %lld packets, announced %u), first packet at "
           "file offset %lld\n",
           static_cast<long long>(pulled), static_cast<long long>(blocks), static_cast<long long>(walk.audio_bytes),
           static_cast<long long>(walk.audio_packets), audio.body_size,
           static_cast<long long>(walk.first_audio_offset));
    ZTEST_CHECK_EQ(count, walk.pictures);
    if (documented_pictures)
        ZTEST_CHECK_EQ(count, documented_pictures);
    /* Not one repeated picture and not black. */
    ZTEST_CHECK(sampled > 0 && sum > 0);
    if (sampled >= 4)
        ZTEST_CHECK(hashes.size() >= 3);
    zv_pss_close(movie);
}

/* A looping movie starts over, and closing in the middle of decoding does not hang. */
void check_loop(ZfsSystem *fs, const char *key, int64_t pictures) {
    ZfsFile *file = zfs_open(fs, key);
    if (!file)
        return;
    ZvOpenParams params = {ZV_KIND_PSS, 1};
    ZvPss *movie = zv_pss_open(file, &params);
    ZTEST_CHECK(movie != nullptr);
    if (!movie)
        return;
    uint64_t first = 0;
    ZvPicture picture = {};
    for (int64_t i = 0; i < pictures + 5; i++) {
        if (zv_pss_next_picture(movie, &picture) != 1 || picture.index != i) {
            ZTEST_CHECK(!"looping movie ended");
            break;
        }
        if (i == 0)
            first = hash_picture(picture);
        if (i == pictures)
            ZTEST_CHECK(hash_picture(picture) == first);
    }
    int64_t total = zv_pss_audio_total(movie), pulled = 0;
    ZvPssAudioBlock block = {};
    while (pulled < total && zv_pss_next_audio_block(movie, &block) == 1)
        pulled += block.bytes;
    ZTEST_CHECK_EQ(pulled, total);
    ZTEST_CHECK_EQ(zv_pss_next_audio_block(movie, &block), 1);
    ZTEST_CHECK_EQ(block.position, 0);
    zv_pss_close(movie);
}

} // namespace

int main() {
    const char *pack = std::getenv("ZOHAR_TEST_PACK");
    std::string path = pack && *pack ? pack : DEFAULT_PACK;
    const char *dump = std::getenv("ZOHAR_TEST_PSS_DUMP");
    ZfsSystem *fs = zfs_create(1);
    if (!zv_available() || zfs_mount_pack(fs, path.c_str(), 0, nullptr) != Z_OK) {
        printf("no decoding library or no game data at %s (set ZOHAR_TEST_PACK to a main pack), skipped\n",
               path.c_str());
        zfs_destroy(fs);
        return 77;
    }
    /* Something that is not a program stream is refused and left to the other opener. */
    ZfsFile *other = zfs_open(fs, "data\\namco.ipu");
    if (other) {
        ZTEST_CHECK(!zv_pss_probe(other));
        ZTEST_CHECK(zv_pss_open(other, nullptr) == nullptr);
    }
    /* The two opening movies and two short field movies. The second one's sound is 34 bytes
     * shorter than its header announces. */
    check_movie(fs, "data\\movie\\mpeg2\\prologue.pss", 8121, true, dump);
    check_movie(fs, "data\\movie\\mpeg2\\10OP.pss", 8239, false, nullptr);
    check_movie(fs, "data\\movie\\mpeg2\\1004_1.pss", 140, false, nullptr);
    check_movie(fs, "data\\movie\\mpeg2\\10B01_1.pss", 168, false, nullptr);
    check_loop(fs, "data\\movie\\mpeg2\\1004_1.pss", 140);
    zfs_destroy(fs);
    ZTEST_END();
}
