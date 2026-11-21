/* The reader of the sound of Sofdec movies (zv_sfd_audio_*): an MPEG-1 system stream made here, with
 * packs of 2 KiB, a system header, padding, another audio stream, video packets, packet headers
 * with and without time stamps and an MPEG-2 style header, and one packet that is longer than a
 * pack. The bytes of the wanted stream must come out in file order whatever the size of the reads.
 * With the user's converted disc 1 of Episode II the reader is also checked on a real movie, which
 * is skipped without the data. */
#include "zohar/zfs.h"
#include "zohar/zv.h"
#include "ztest.h"

#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

using Bytes = std::vector<uint8_t>;

static void write_file(const std::filesystem::path &path, const Bytes &data) {
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char *>(data.data()), static_cast<std::streamsize>(data.size()));
}

static void append(Bytes &to, const Bytes &from) {
    to.insert(to.end(), from.begin(), from.end());
}

static void pack_header(Bytes &out) {
    const uint8_t header[12] = {0, 0, 1, 0xBA, 0x21, 0x00, 0x01, 0x00, 0x01, 0x89, 0xC3, 0xF8};
    out.insert(out.end(), header, header + 12);
}

static Bytes time_stamp(int marker, int64_t pts) {
    return {static_cast<uint8_t>(marker << 4 | (pts >> 30 & 7) << 1 | 1), static_cast<uint8_t>(pts >> 22),
            static_cast<uint8_t>((pts >> 15 & 0x7F) << 1 | 1), static_cast<uint8_t>(pts >> 7),
            static_cast<uint8_t>((pts & 0x7F) << 1 | 1)};
}

/* A packet of stream id with the given header bytes after the length and the payload. */
static void packet(Bytes &out, int id, const Bytes &header, const Bytes &payload) {
    size_t length = header.size() + payload.size();
    out.push_back(0);
    out.push_back(0);
    out.push_back(1);
    out.push_back(static_cast<uint8_t>(id));
    out.push_back(static_cast<uint8_t>(length >> 8));
    out.push_back(static_cast<uint8_t>(length));
    append(out, header);
    append(out, payload);
}

static Bytes noise(size_t count, uint32_t seed) {
    Bytes out(count);
    for (uint8_t &b : out) {
        seed = seed * 1664525u + 1013904223u;
        b = static_cast<uint8_t>(seed >> 24) | 0x80; /* never a start code */
    }
    return out;
}

static void pad_to_pack(Bytes &out) {
    size_t rest = (2048 - out.size() % 2048) % 2048;
    if (rest == 0)
        return;
    /* Padding packet: six bytes of header and the filler. */
    if (rest < 7) {
        out.insert(out.end(), rest, 0xFF);
        return;
    }
    Bytes filler(rest - 6, 0xFF);
    packet(out, 0xBE, {}, filler);
}

int main(int argc, char **argv) {
    std::filesystem::path dir = std::filesystem::path(argc > 1 ? argv[1] : ".") / "test_zv_sfd_work";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);

    Bytes file;
    Bytes expected;
    int64_t first_pts = 90000 * 3 + 17;

    /* Pack 0: system header and padding. Pack 1: the video header packet and padding. */
    pack_header(file);
    append(file, {0, 0, 1, 0xBB, 0, 6, 0x88, 0x2F, 0xE7, 0x0A, 0x20, 0xFF});
    pad_to_pack(file);
    pack_header(file);
    packet(file, 0xBF, {}, noise(100, 1)); /* a private stream, of no interest */
    pad_to_pack(file);

    /* Packs that carry a packet each: video, the other audio stream, the wanted one in its forms. */
    for (int n = 0; n < 40; n++) {
        pack_header(file);
        Bytes payload = noise(300 + n * 13, 100 + n);
        switch (n % 8) {
        case 0:
            packet(file, 0xE0, {0x0F}, noise(900, n));
            break;
        case 1:
            packet(file, 0xC1, {0x40, 0x04, 0x0F}, noise(500, n));
            break;
        case 2: { /* buffer size field and a time stamp */
            Bytes header = {0x40, 0x04};
            append(header, time_stamp(2, n == 2 ? first_pts : 1000 + n));
            packet(file, 0xC0, header, payload);
            append(expected, payload);
            break;
        }
        case 3: { /* stuffing bytes and no time stamp */
            packet(file, 0xC0, {0xFF, 0xFF, 0xFF, 0x0F}, payload);
            append(expected, payload);
            break;
        }
        case 4: { /* time stamp and decoding time stamp */
            Bytes header = time_stamp(3, 5000 + n);
            append(header, time_stamp(1, 4000 + n));
            packet(file, 0xC0, header, payload);
            append(expected, payload);
            break;
        }
        case 5: { /* the MPEG-2 form: flags, a header length and a time stamp */
            Bytes header = {0x80, 0x80, 5};
            append(header, time_stamp(2, 6000 + n));
            packet(file, 0xC0, header, payload);
            append(expected, payload);
            break;
        }
        case 6: { /* a packet longer than a pack and than a read, which the file lays across packs */
            Bytes big = noise(60000, 7000 + n);
            packet(file, 0xC0, {0x0F}, big);
            append(expected, big);
            break;
        }
        default:
            packet(file, 0xE0, {0x0F}, noise(1200, n));
            break;
        }
        pad_to_pack(file);
    }
    /* A packet whose payload is empty adds nothing, and the program end code closes the file. */
    pack_header(file);
    packet(file, 0xC0, {0x0F}, {});
    pad_to_pack(file);
    file.insert(file.end(), {0, 0, 1, 0xB9});
    write_file(dir / "sound.sfd", file);

    ZfsSystem *fs = zfs_create(0);
    ZTEST_CHECK(fs != nullptr);
    ZTEST_CHECK_EQ(zfs_mount_folder(fs, dir.string().c_str(), 10, 0), Z_OK);

    /* The whole stream with reads of every size. */
    const int sizes[] = {1, 7, 100, 4096, 65536, 1000000};
    for (int size : sizes) {
        ZvSfdAudio *a = zv_sfd_audio_open(zfs_open(fs, "sound.sfd"), 0xC0);
        ZTEST_CHECK(a != nullptr);
        if (!a)
            continue;
        ZTEST_CHECK_EQ(zv_sfd_audio_first_pts(a), first_pts);
        Bytes got;
        Bytes piece(static_cast<size_t>(size));
        int count;
        /* Reading one byte at a time is slow: only the first part is read that way. */
        while ((count = zv_sfd_audio_read(a, piece.data(), size)) > 0) {
            got.insert(got.end(), piece.begin(), piece.begin() + count);
            if (size == 1 && got.size() >= 5000)
                break;
        }
        if (size == 1) {
            ZTEST_CHECK(got.size() == 5000 || got.size() >= 5000);
            ZTEST_CHECK(std::equal(got.begin(), got.begin() + 5000, expected.begin()));
        } else {
            ZTEST_CHECK_EQ(count, 0);
            ZTEST_CHECK_EQ(got.size(), expected.size());
            ZTEST_CHECK(got == expected);
            ZTEST_CHECK_EQ(zv_sfd_audio_read(a, piece.data(), size), 0); /* and it stays at the end */
        }
        zv_sfd_audio_close(a);
    }

    /* The other audio stream has its own bytes, and a stream the file lacks gives null. */
    {
        ZvSfdAudio *a = zv_sfd_audio_open(zfs_open(fs, "sound.sfd"), 0xC1);
        ZTEST_CHECK(a != nullptr);
        Bytes got(100000);
        int count = a ? zv_sfd_audio_read(a, got.data(), static_cast<int>(got.size())) : -1;
        ZTEST_CHECK_EQ(count, 5 * 500);
        zv_sfd_audio_close(a);
        ZTEST_CHECK(zv_sfd_audio_open(zfs_open(fs, "sound.sfd"), 0xC2) == nullptr);
    }
    /* A file that is not an MPEG-1 system stream. */
    write_file(dir / "other.bin", noise(5000, 9));
    ZTEST_CHECK(zv_sfd_audio_open(zfs_open(fs, "other.bin"), 0xC0) == nullptr);
    ZTEST_CHECK(zv_sfd_audio_open(nullptr, 0xC0) == nullptr);
    /* A file cut in the middle of a packet gives the bytes that are there. */
    Bytes cut(file.begin(), file.begin() + 2048 * 5 + 700);
    write_file(dir / "cut.sfd", cut);
    {
        ZvSfdAudio *a = zv_sfd_audio_open(zfs_open(fs, "cut.sfd"), 0xC0);
        ZTEST_CHECK(a != nullptr);
        Bytes got(100000);
        int count = a ? zv_sfd_audio_read(a, got.data(), static_cast<int>(got.size())) : -1;
        ZTEST_CHECK(count > 0 && count < static_cast<int>(expected.size()));
        zv_sfd_audio_close(a);
    }
    zfs_destroy(fs);

    /* A real movie of the user's converted game. Its first audio packet holds an ADX header, and
     * the stream is as long as the header says: 36 bytes for every 32 samples and a closing frame. */
    {
        const char *env = std::getenv("ZOHAR_TEST_X2_DISC1");
        std::string pack = env ? env : std::string(ZOHAR_X1_DATA_DIR) + "/../x2/disc1.zpk";
        if (!std::filesystem::exists(pack)) {
            printf("no converted disc 1 of Episode II at %s: the real movie is skipped\n", pack.c_str());
        } else {
            ZfsSystem *real = zfs_create(0);
            ZpkPack *mounted = nullptr;
            ZTEST_CHECK_EQ(zfs_mount_pack(real, pack.c_str(), 10, &mounted), Z_OK);
            zfs_set_disc(real, ZFS_DISC_ALL);
            ZvSfdAudio *a = zv_sfd_audio_open(zfs_open(real, "movie\\s020100.sfd"), 0xC0);
            ZTEST_CHECK(a != nullptr);
            if (a) {
                Bytes all(2 * 1024 * 1024);
                int count = zv_sfd_audio_read(a, all.data(), static_cast<int>(all.size()));
                ZTEST_CHECK(count > 0x120);
                ZTEST_CHECK(all[0] == 0x80 && all[1] == 0x00 && all[7] == 2);
                uint32_t samples = static_cast<uint32_t>(all[0x0C]) << 24 | all[0x0D] << 16 | all[0x0E] << 8 | all[0x0F];
                uint32_t frames = (samples + 31) / 32;
                ZTEST_CHECK_EQ(count, 0x11C + 4 + frames * 36 + 18);
                ZTEST_CHECK_EQ(zv_sfd_audio_first_pts(a), 0);
                zv_sfd_audio_close(a);
            }
            zfs_destroy(real);
        }
    }
    std::filesystem::remove_all(dir);
    ZTEST_END();
}
