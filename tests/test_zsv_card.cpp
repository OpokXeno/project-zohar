/* The console's save formats (zsv_card.h) on synthetic saves that the test builds itself:
 * the error correction code, .psu and card image round trips, images with and without spare
 * areas, a page the code repairs and one it cannot, folder cards, a full card, and truncated
 * and bit-flipped sources that must give errors and never crash, and .max files made with the
 * test's own LZARI encoder: round trips, truncated, oversized and damaged files. */
#include "zohar/zsv_card.h"
#include "lzari_encode.h"
#include "zsv_lzari.h"
#include "ztest.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

uint32_t seed = 12345;
uint32_t next_random() {
    seed = seed * 1103515245u + 12345u;
    return seed >> 8;
}

std::vector<uint8_t> random_bytes(size_t size, uint8_t marker) {
    std::vector<uint8_t> out(size);
    for (size_t i = 0; i < size; i++)
        out[i] = static_cast<uint8_t>(next_random());
    /* A marker that lets the test find the file's first page in an image. */
    for (size_t i = 0; i < 16 && i < size; i++)
        out[i] = static_cast<uint8_t>(marker + i * 3);
    return out;
}

std::vector<uint8_t> read_all(const fs::path &path) {
    std::ifstream f(path, std::ios::binary);
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

void write_all(const fs::path &path, const std::vector<uint8_t> &data) {
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    f.write(reinterpret_cast<const char *>(data.data()), static_cast<std::streamsize>(data.size()));
}

/* A save folder of three files of the sizes a save of the first game has, and its storage. */
struct Save {
    std::vector<std::vector<uint8_t>> data;
    std::vector<ZsvCardFile> files;
    ZsvCardFolder folder = {};

    Save(const char *name, std::vector<std::pair<const char *, size_t>> spec, uint8_t marker) {
        ZsvCardTime when = zsv_card_time_from_unix(1700000000ull + marker);
        for (auto &[file_name, size] : spec) {
            data.push_back(random_bytes(size, static_cast<uint8_t>(marker + data.size() * 64)));
            ZsvCardFile f = {};
            std::snprintf(f.name, sizeof(f.name), "%s", file_name);
            f.mode = ZSV_CARD_MODE_SAVE_FILE;
            f.created = f.modified = when;
            f.size = static_cast<uint32_t>(size);
            files.push_back(f);
        }
        for (size_t i = 0; i < files.size(); i++)
            files[i].data = data[i].data();
        std::snprintf(folder.name, sizeof(folder.name), "%s", name);
        folder.mode = ZSV_CARD_MODE_SAVE_FOLDER;
        folder.created = folder.modified = when;
        folder.file_count = static_cast<int>(files.size());
        folder.files = files.data();
    }
};

bool same_time(const ZsvCardTime &a, const ZsvCardTime &b) {
    return a.second == b.second && a.minute == b.minute && a.hour == b.hour && a.day == b.day && a.month == b.month &&
           a.year == b.year;
}

/* The folder of the card equals the save: names, sizes, bytes and times. */
bool folder_equals(const ZsvCardFolder *got, const Save &want) {
    if (!got || std::strcmp(got->name, want.folder.name) || got->file_count != want.folder.file_count)
        return false;
    for (int i = 0; i < got->file_count; i++) {
        const ZsvCardFile *f = zsv_card_folder_file(got, want.files[i].name);
        if (!f || f->size != want.files[i].size || f->damaged ||
            (f->size && std::memcmp(f->data, want.data[i].data(), f->size) != 0) ||
            !same_time(f->modified, want.files[i].modified))
            return false;
    }
    return true;
}

const ZsvCardFolder *find_folder(const ZsvCard *card, const char *name) {
    for (int i = 0; i < zsv_card_folder_count(card); i++)
        if (!std::strcmp(zsv_card_folder(card, i)->name, name))
            return zsv_card_folder(card, i);
    return nullptr;
}

/* The image without its spare areas. */
std::vector<uint8_t> strip_spare(const std::vector<uint8_t> &image) {
    std::vector<uint8_t> out;
    for (size_t at = 0; at + 528 <= image.size(); at += 528)
        out.insert(out.end(), image.begin() + static_cast<ptrdiff_t>(at),
                   image.begin() + static_cast<ptrdiff_t>(at + 512));
    return out;
}

/* The page of an image with spare areas that starts with the marker of a file. */
size_t find_page(const std::vector<uint8_t> &image, const std::vector<uint8_t> &file) {
    for (size_t at = 0; at + 528 <= image.size(); at += 528)
        if (std::memcmp(image.data() + at, file.data(), 16) == 0)
            return at / 528;
    return SIZE_MAX;
}

/* Recomputes the codes of every page that is not erased, as if a tool had written the bytes. */
void recode(std::vector<uint8_t> &image) {
    for (size_t at = 0; at + 528 <= image.size(); at += 528) {
        bool erased = true;
        for (size_t i = 0; i < 528 && erased; i++)
            erased = image[at + i] == 0xFF;
        if (erased)
            continue;
        for (int c = 0; c < 4; c++)
            zsv_card_ecc_compute(image.data() + at + 128 * c, image.data() + at + 512 + 3 * c);
    }
}

void test_ecc() {
    uint8_t chunk[128], code[3], good[128], good_code[3];
    for (int i = 0; i < 128; i++)
        good[i] = static_cast<uint8_t>(next_random());
    zsv_card_ecc_compute(good, good_code);
    /* The code of 128 zero bytes, as an empty page of a formatted card carries it. */
    uint8_t zeros[128] = {}, zero_code[3];
    zsv_card_ecc_compute(zeros, zero_code);
    ZTEST_CHECK(zero_code[0] == 0x77 && zero_code[1] == 0x7F && zero_code[2] == 0x7F);
    std::memcpy(chunk, good, 128);
    std::memcpy(code, good_code, 3);
    ZTEST_CHECK_EQ(zsv_card_ecc_repair(chunk, code), 0);
    /* Every single flipped bit of the data and of the code is repaired. */
    int repaired = 0;
    for (int bit = 0; bit < 128 * 8; bit++) {
        std::memcpy(chunk, good, 128);
        std::memcpy(code, good_code, 3);
        chunk[bit / 8] ^= static_cast<uint8_t>(1u << (bit % 8));
        repaired += zsv_card_ecc_repair(chunk, code) == 1 && std::memcmp(chunk, good, 128) == 0;
    }
    ZTEST_CHECK_EQ(repaired, 1024);
    repaired = 0;
    for (int bit = 0; bit < 24; bit++) {
        std::memcpy(chunk, good, 128);
        std::memcpy(code, good_code, 3);
        code[bit / 8] ^= static_cast<uint8_t>(1u << (bit % 8));
        repaired += zsv_card_ecc_repair(chunk, code) == 1 && std::memcmp(code, good_code, 3) == 0 &&
                    std::memcmp(chunk, good, 128) == 0;
    }
    ZTEST_CHECK_EQ(repaired, 24);
    /* Two flipped data bits are found and not "repaired" into a third error. */
    int refused = 0;
    for (int trial = 0; trial < 500; trial++) {
        int a = static_cast<int>(next_random() % 1024), b = static_cast<int>(next_random() % 1024);
        if (a == b)
            b = (b + 1) % 1024;
        std::memcpy(chunk, good, 128);
        std::memcpy(code, good_code, 3);
        chunk[a / 8] ^= static_cast<uint8_t>(1u << (a % 8));
        chunk[b / 8] ^= static_cast<uint8_t>(1u << (b % 8));
        refused += zsv_card_ecc_repair(chunk, code) == -1;
    }
    ZTEST_CHECK_EQ(refused, 500);
}

void test_times() {
    ZsvCardTime t = zsv_card_time_from_unix(0);
    ZTEST_CHECK(t.year == 1970 && t.month == 1 && t.day == 1 && t.hour == 9 && t.minute == 0);
    /* 2024-02-29 23:30:00 UTC is 2024-03-01 08:30:00 on the card's clock. */
    t = zsv_card_time_from_unix(1709249400ull);
    ZTEST_CHECK(t.year == 2024 && t.month == 3 && t.day == 1 && t.hour == 8 && t.minute == 30 && t.second == 0);
    ZTEST_CHECK_EQ(zsv_card_time_to_unix(&t), 1709249400ll);
    ZsvCardTime bad = {};
    ZTEST_CHECK_EQ(zsv_card_time_to_unix(&bad), 0);
}

void test_psu(const fs::path &dir) {
    Save save("BXSAVE-0001", {{"icon.sys", 964}, {"game.ico", 71320}, {"BXSAVE-0001", 91056}}, 10);
    fs::path psu = dir / "one.psu";
    ZTEST_CHECK_EQ(zsv_card_write_psu(psu.string().c_str(), &save.folder), Z_OK);
    std::vector<uint8_t> bytes = read_all(psu);
    /* Three headers, then each file with its header, padded to 1024 bytes. */
    ZTEST_CHECK_EQ(bytes.size(), 3 * 512 + (512 + 1024) + (512 + 70 * 1024) + (512 + 89 * 1024));
    ZsvCardReadInfo info;
    int error = 0;
    ZsvCard *card = zsv_card_read(psu.string().c_str(), &info, &error);
    ZTEST_CHECK(card != nullptr);
    ZTEST_CHECK_EQ(info.format, ZSV_CARD_PSU);
    ZTEST_CHECK_EQ(zsv_card_folder_count(card), 1);
    ZTEST_CHECK(folder_equals(zsv_card_folder(card, 0), save));
    zsv_card_free(card);

    /* Names that do not belong on a card are refused. */
    Save bad("a/b", {{"x", 1}}, 1);
    ZTEST_CHECK_EQ(zsv_card_write_psu((dir / "bad.psu").string().c_str(), &bad.folder), Z_ERROR_INVALID_ARGUMENT);
    Save twice("TWICE", {{"x", 1}, {"x", 2}}, 1);
    ZTEST_CHECK_EQ(zsv_card_write_psu((dir / "bad.psu").string().c_str(), &twice.folder), Z_ERROR_INVALID_ARGUMENT);
}

void test_card(const fs::path &dir) {
    Save first("BXSAVE-0001", {{"icon.sys", 964}, {"game.ico", 71320}, {"BXSAVE-0001", 91056}}, 20);
    Save second("BXSAVE-0002", {{"icon.sys", 964}, {"BXSAVE-0002", 5000}, {"empty", 0}}, 40);
    Save replaced("BXSAVE-0001", {{"icon.sys", 964}, {"game.ico", 71320}, {"BXSAVE-0001", 91056}}, 60);
    fs::path image = dir / "card.ps2";

    /* A new card, then a second folder, then the first replaced. */
    ZTEST_CHECK_EQ(zsv_card_write_image(image.string().c_str(), &first.folder), Z_OK);
    std::vector<uint8_t> bytes = read_all(image);
    ZTEST_CHECK_EQ(bytes.size(), 8650752u);
    ZsvCardCheckReport report;
    ZTEST_CHECK_EQ(zsv_card_check_image(image.string().c_str(), &report), Z_OK);
    /* The root directory (2 clusters for its 3 entries), the folder's listing (3) and 1 + 70 + 89 clusters of files. */
    ZTEST_CHECK_EQ(report.clusters_used, 2 + 3 + 1 + 70 + 89);
    ZTEST_CHECK_EQ(report.clusters_reached, report.clusters_used);
    ZTEST_CHECK_EQ(report.pages_bad_code, 0);
    ZTEST_CHECK_EQ(report.folders, 1);
    ZTEST_CHECK_EQ(report.files, 3);

    ZsvCardReadInfo info;
    int error = 0;
    ZsvCard *card = zsv_card_read(image.string().c_str(), &info, &error);
    ZTEST_CHECK(card && info.format == ZSV_CARD_IMAGE_ECC && zsv_card_folder_count(card) == 1);
    ZTEST_CHECK(card && folder_equals(zsv_card_folder(card, 0), first));
    ZTEST_CHECK_EQ(info.pages_corrected + info.pages_unreadable, 0);
    zsv_card_free(card);

    ZTEST_CHECK_EQ(zsv_card_write_image(image.string().c_str(), &second.folder), Z_OK);
    ZTEST_CHECK_EQ(zsv_card_write_image(image.string().c_str(), &replaced.folder), Z_OK);
    ZTEST_CHECK_EQ(zsv_card_check_image(image.string().c_str(), &report), Z_OK);
    ZTEST_CHECK_EQ(report.clusters_lost, 0);
    ZTEST_CHECK_EQ(report.folders, 2);
    card = zsv_card_read(image.string().c_str(), &info, &error);
    ZTEST_CHECK(card && zsv_card_folder_count(card) == 2);
    ZTEST_CHECK(folder_equals(find_folder(card, "BXSAVE-0001"), replaced));
    ZTEST_CHECK(folder_equals(find_folder(card, "BXSAVE-0002"), second));
    zsv_card_free(card);

    /* The same card without spare areas. */
    bytes = read_all(image);
    std::vector<uint8_t> raw = strip_spare(bytes);
    ZTEST_CHECK_EQ(raw.size(), 8388608u);
    card = zsv_card_read_memory(raw.data(), raw.size(), &info, &error);
    ZTEST_CHECK(card && info.format == ZSV_CARD_IMAGE_RAW && zsv_card_folder_count(card) == 2);
    ZTEST_CHECK(card && folder_equals(find_folder(card, "BXSAVE-0001"), replaced));
    zsv_card_free(card);
    ZTEST_CHECK_EQ(zsv_card_check_image_memory(raw.data(), raw.size(), &report), Z_OK);
    /* And a folder written into it keeps it without spare areas. */
    fs::path raw_image = dir / "raw.bin";
    write_all(raw_image, raw);
    Save third("BXSAVE-0003", {{"data", 3000}}, 80);
    ZTEST_CHECK_EQ(zsv_card_write_image(raw_image.string().c_str(), &third.folder), Z_OK);
    ZTEST_CHECK_EQ(fs::file_size(raw_image), 8388608u);
    card = zsv_card_read(raw_image.string().c_str(), &info, &error);
    ZTEST_CHECK(card && zsv_card_folder_count(card) == 3 && folder_equals(find_folder(card, "BXSAVE-0003"), third));
    zsv_card_free(card);

    /* One flipped bit in a page of the save block: the code repairs it. */
    size_t page = find_page(bytes, replaced.data[2]);
    ZTEST_CHECK(page != SIZE_MAX);
    std::vector<uint8_t> damaged = bytes;
    damaged[page * 528 + 300] ^= 0x10;
    card = zsv_card_read_memory(damaged.data(), damaged.size(), &info, &error);
    ZTEST_CHECK(card && info.pages_corrected == 1 && info.pages_unreadable == 0);
    ZTEST_CHECK(card && folder_equals(find_folder(card, "BXSAVE-0001"), replaced));
    zsv_card_free(card);
    ZTEST_CHECK_EQ(zsv_card_check_image_memory(damaged.data(), damaged.size(), &report), Z_ERROR_CORRUPT);
    ZTEST_CHECK_EQ(report.pages_bad_code, 1);

    /* Two flipped bits in the same 128 bytes: found, not repaired, and the file is marked. */
    damaged = bytes;
    damaged[page * 528 + 300] ^= 0x10;
    damaged[page * 528 + 301] ^= 0x01;
    card = zsv_card_read_memory(damaged.data(), damaged.size(), &info, &error);
    ZTEST_CHECK(card && info.pages_unreadable == 1);
    if (card) {
        const ZsvCardFile *block = zsv_card_folder_file(find_folder(card, "BXSAVE-0001"), "BXSAVE-0001");
        ZTEST_CHECK(block && block->damaged);
        ZTEST_CHECK(folder_equals(find_folder(card, "BXSAVE-0002"), second));
    }
    zsv_card_free(card);

    /* A full card refuses a folder and stays as it was. */
    std::vector<uint8_t> before = read_all(image);
    Save huge("HUGE", {{"a", 32u << 20}}, 90);
    ZTEST_CHECK_EQ(zsv_card_write_image(image.string().c_str(), &huge.folder), Z_ERROR_RANGE);
    ZTEST_CHECK(read_all(image) == before);
}

/* ---- .max files, made by the test's own LZARI encoder (lzari_encode.h) ---- */

/* Bytes that compress: runs, repeats at every distance and some noise. */
std::vector<uint8_t> patterned_bytes(size_t size, uint32_t salt) {
    std::vector<uint8_t> out(size);
    for (size_t i = 0; i < size; i++) {
        uint32_t r = next_random();
        switch ((i / 700 + salt) % 4) {
        case 0: out[i] = static_cast<uint8_t>(i / 50); break;
        case 1: out[i] = i >= 3000 && r % 8 ? out[i - 3000 + r % 3] : static_cast<uint8_t>(r); break;
        case 2: out[i] = ' '; break;
        default: out[i] = i >= 7 && r % 4 ? out[i - 7] : static_cast<uint8_t>(r >> 3); break;
        }
    }
    return out;
}

std::vector<uint8_t> build_max(const Save &save, const char *title = "Test save") {
    std::vector<const char *> names;
    std::vector<const uint8_t *> data;
    std::vector<uint32_t> sizes;
    for (const ZsvCardFile &f : save.files) {
        names.push_back(f.name);
        data.push_back(f.data);
        sizes.push_back(f.size);
    }
    size_t size = 0;
    uint8_t *bytes = tlz_build_max(save.folder.name, title, static_cast<int>(names.size()), names.data(), data.data(),
                                   sizes.data(), &size);
    std::vector<uint8_t> out(bytes, bytes + size);
    std::free(bytes);
    return out;
}

/* The folder read from a .max file holds the save's files, byte for byte, in their order. */
bool max_folder_equals(const ZsvCardFolder *got, const Save &want) {
    if (!got || std::strcmp(got->name, want.folder.name) || got->file_count != want.folder.file_count ||
        got->mode != ZSV_CARD_MODE_SAVE_FOLDER)
        return false;
    for (int i = 0; i < got->file_count; i++) {
        const ZsvCardFile &f = got->files[i];
        if (std::strcmp(f.name, want.files[i].name) || f.size != want.files[i].size || f.damaged ||
            f.mode != ZSV_CARD_MODE_SAVE_FILE || (f.size && std::memcmp(f.data, want.data[i].data(), f.size) != 0))
            return false;
    }
    return true;
}

void put32(std::vector<uint8_t> &bytes, size_t at, uint32_t v) {
    for (int i = 0; i < 4; i++)
        bytes[at + i] = static_cast<uint8_t>(v >> (8 * i));
}

uint32_t get32(const std::vector<uint8_t> &bytes, size_t at) {
    return static_cast<uint32_t>(bytes[at]) | static_cast<uint32_t>(bytes[at + 1]) << 8 |
           static_cast<uint32_t>(bytes[at + 2]) << 16 | static_cast<uint32_t>(bytes[at + 3]) << 24;
}

/* A .max file that the reader refuses with this error and a message. */
bool max_refused(const std::vector<uint8_t> &bytes, int want_error) {
    ZsvCardReadInfo info;
    int error = 0;
    ZsvCard *card = zsv_card_read_memory(bytes.data(), bytes.size(), &info, &error);
    bool ok = !card && error == want_error && info.message[0] != 0 && info.format == ZSV_CARD_MAX;
    if (!ok)
        std::printf("not refused as expected: error %d, message '%s'\n", error, info.message);
    zsv_card_free(card);
    return ok;
}

void test_max_codec() {
    /* The encoder and the decoder agree on streams of every kind. */
    for (size_t size : {size_t(0), size_t(1), size_t(2), size_t(3), size_t(61), size_t(5000), size_t(200000)}) {
        std::vector<uint8_t> plain = size > 4000 ? patterned_bytes(size, static_cast<uint32_t>(size))
                                                 : random_bytes(size, static_cast<uint8_t>(size));
        size_t packed_size = 0;
        uint8_t *packed = tlz_encode(plain.data(), plain.size(), &packed_size);
        std::vector<uint8_t> back(size + 1, 0xAA);
        ZTEST_CHECK_EQ(zsv_lzari::decode(packed, packed_size, back.data(), size), 0);
        ZTEST_CHECK((size == 0 || std::memcmp(back.data(), plain.data(), size) == 0) && back[size] == 0xAA);
        if (size == 200000)
            ZTEST_CHECK(packed_size < size / 2);
        /* The same stream cut short by more than its last bytes cannot give the whole output. */
        if (packed_size > 16)
            ZTEST_CHECK_EQ(zsv_lzari::decode(packed, packed_size - 16, back.data(), size), -1);
        std::free(packed);
    }
}

void test_max(const fs::path &dir) {
    test_max_codec();
    /* A save of three files: an icon description, a block and an empty file. */
    Save save("BXSAVE-0007", {{"icon.sys", 964}, {"BXSAVE-0007", 91056}, {"empty", 0}}, 40);
    save.data[1] = patterned_bytes(91056, 3);
    save.files[1].data = save.data[1].data();
    std::vector<uint8_t> max = build_max(save);
    ZTEST_CHECK(max.size() < 0x5C + 964 + 91056 / 2 + 2000);
    ZsvCardReadInfo info;
    int error = 0;
    ZsvCard *card = zsv_card_read_memory(max.data(), max.size(), &info, &error);
    ZTEST_CHECK(card && error == Z_OK && info.format == ZSV_CARD_MAX && info.checksum == 1);
    ZTEST_CHECK(card && zsv_card_folder_count(card) == 1 && max_folder_equals(zsv_card_folder(card, 0), save));
    ZTEST_CHECK(info.message[0] == 0);
    zsv_card_free(card);
    /* From a file the folder takes the file's time. */
    fs::path path = dir / "one.max";
    write_all(path, max);
    card = zsv_card_read(path.string().c_str(), &info, &error);
    ZTEST_CHECK(card && info.format == ZSV_CARD_MAX && max_folder_equals(zsv_card_folder(card, 0), save));
    ZTEST_CHECK(card && zsv_card_folder(card, 0)->modified.year >= 2020);
    zsv_card_free(card);

    /* Files that hold the decoded size in the compressed size field: the stream runs to the end. */
    std::vector<uint8_t> quirk = max;
    put32(quirk, 0x50, get32(quirk, 0x58));
    card = zsv_card_read_memory(quirk.data(), quirk.size(), &info, &error);
    ZTEST_CHECK(card && max_folder_equals(zsv_card_folder(card, 0), save));
    ZTEST_CHECK(info.checksum == -1 && info.message[0] != 0);
    zsv_card_free(card);

    /* A wrong checksum: the files are read, the mismatch is reported. */
    std::vector<uint8_t> bad_crc = max;
    bad_crc[0x0C] ^= 1;
    card = zsv_card_read_memory(bad_crc.data(), bad_crc.size(), &info, &error);
    ZTEST_CHECK(card && info.checksum == -1 && std::strstr(info.message, "checksum") != nullptr);
    zsv_card_free(card);

    /* Truncated: in the header, in the stream, by one byte. */
    for (size_t cut :
         {size_t(12), size_t(40), size_t(0x5B), size_t(0x5C), size_t(0x5D), max.size() / 2, max.size() - 1})
        ZTEST_CHECK(
            max_refused(std::vector<uint8_t>(max.begin(), max.begin() + static_cast<ptrdiff_t>(cut)), Z_ERROR_FORMAT));
    /* A stream cut short with a header that agrees with it. */
    for (size_t cut : {size_t(16), size_t(64), max.size() / 3, max.size() - 0x5C - 16}) {
        std::vector<uint8_t> shorter(max.begin(), max.begin() + static_cast<ptrdiff_t>(max.size() - cut));
        put32(shorter, 0x50, static_cast<uint32_t>(shorter.size() - 0x5C + 4));
        ZTEST_CHECK(max_refused(shorter, Z_ERROR_CORRUPT));
    }
    /* Oversized and inconsistent fields. */
    struct Field {
        size_t at;
        uint32_t value;
        int error;
    };
    for (const Field &f :
         {Field{0x58, 65u << 20, Z_ERROR_FORMAT}, Field{0x58, 0xFFFFFFFFu, Z_ERROR_FORMAT},
          Field{0x58, 10, Z_ERROR_FORMAT}, Field{0x54, 5000, Z_ERROR_FORMAT}, Field{0x54, 0, Z_ERROR_FORMAT},
          Field{0x54, 4, Z_ERROR_FORMAT}, Field{0x50, 0xFFFFFFF0u, Z_ERROR_FORMAT}, Field{0x50, 3, Z_ERROR_FORMAT},
          /* a decoded size the stream does not hold: it runs out */
          Field{0x58, (64u << 20) - 16, Z_ERROR_CORRUPT}}) {
        std::vector<uint8_t> v = max;
        put32(v, f.at, f.value);
        ZTEST_CHECK(max_refused(v, f.error));
    }
    {
        std::vector<uint8_t> v = max;
        std::memset(v.data() + 0x10, 0, 32); /* no folder name */
        ZTEST_CHECK(max_refused(v, Z_ERROR_FORMAT));
    }
    /* A body whose file claims more bytes than the body has. */
    {
        std::vector<uint8_t> body(48 + 100, 0);
        put32(body, 0, 5000);
        body[4] = 'a';
        size_t packed_size = 0;
        uint8_t *packed = tlz_encode(body.data(), body.size(), &packed_size);
        std::vector<uint8_t> lying(max.begin(), max.begin() + 0x5C);
        lying.insert(lying.end(), packed, packed + packed_size);
        std::free(packed);
        put32(lying, 0x50, static_cast<uint32_t>(packed_size + 4));
        put32(lying, 0x54, 1);
        put32(lying, 0x58, static_cast<uint32_t>(body.size()));
        ZTEST_CHECK(max_refused(lying, Z_ERROR_FORMAT));
    }

    /* Random damage of every kind: a card or an error, never a crash or an over-read. */
    Save small("BXSAVE-0003", {{"icon.sys", 964}, {"BXSAVE-0003", 6000}}, 77);
    small.data[1] = patterned_bytes(6000, 1);
    small.files[1].data = small.data[1].data();
    const std::vector<uint8_t> clean = build_max(small);
    int read = 0, failed = 0, unflagged = 0;
    for (int trial = 0; trial < 4000; trial++) {
        std::vector<uint8_t> mutated = clean;
        int kind = static_cast<int>(next_random() % 4);
        int flips = 1 + static_cast<int>(next_random() % 6);
        for (int i = 0; i < flips; i++) {
            size_t at = kind == 0 ? next_random() % 0x5C : next_random() % mutated.size();
            if (next_random() % 2)
                mutated[at] ^= static_cast<uint8_t>(1u << (next_random() % 8));
            else
                mutated[at] = static_cast<uint8_t>(next_random());
        }
        if (kind == 3)
            mutated.resize(0x5C + next_random() % (mutated.size() - 0x5C));
        /* Exactly sized, so that the sanitizer sees any read past the end. */
        std::unique_ptr<uint8_t[]> exact(new uint8_t[mutated.size()]);
        std::memcpy(exact.get(), mutated.data(), mutated.size());
        ZsvCardReadInfo i;
        int e = 0;
        ZsvCard *c = zsv_card_read_memory(exact.get(), mutated.size(), &i, &e);
        if (c) {
            read++;
            if (mutated != clean && i.checksum != -1)
                unflagged++;
            const ZsvCardFolder *folder = zsv_card_folder(c, 0);
            for (int f = 0; f < folder->file_count; f++)
                ZTEST_CHECK(folder->files[f].size == 0 || folder->files[f].data != nullptr);
        } else {
            failed++;
            ZTEST_CHECK(e != Z_OK && i.message[0] != 0);
        }
        zsv_card_free(c);
    }
    std::printf(".max damage: %d read with the checksum mismatch noted, %d refused\n", read, failed);
    ZTEST_CHECK(failed > 0);
    ZTEST_CHECK_EQ(unflagged, 0);
}

void test_folder_card(const fs::path &dir) {
    fs::path root = dir / "folders";
    fs::create_directories(root / "BXSAVE-0001");
    fs::create_directories(root / "BXSAVE-0002");
    std::vector<uint8_t> a = random_bytes(91056, 1), b = random_bytes(964, 2), c = random_bytes(10, 3);
    write_all(root / "BXSAVE-0001" / "BXSAVE-0001", a);
    write_all(root / "BXSAVE-0001" / "icon.sys", b);
    write_all(root / "BXSAVE-0002" / "data", c);
    /* An emulator's note files are not save files. */
    write_all(root / "_pcsx2_superblock", c);
    write_all(root / "BXSAVE-0001" / "_pcsx2_index", c);
    ZsvCardReadInfo info;
    int error = 0;
    ZsvCard *card = zsv_card_read(root.string().c_str(), &info, &error);
    ZTEST_CHECK(card && info.format == ZSV_CARD_FOLDER && zsv_card_folder_count(card) == 2);
    if (card) {
        const ZsvCardFolder *one = find_folder(card, "BXSAVE-0001");
        ZTEST_CHECK(one && one->file_count == 2);
        const ZsvCardFile *f = zsv_card_folder_file(one, "BXSAVE-0001");
        ZTEST_CHECK(f && f->size == a.size() && std::memcmp(f->data, a.data(), a.size()) == 0);
        ZTEST_CHECK(f && f->modified.year >= 2020);
        ZTEST_CHECK(zsv_card_folder_file(one, "_pcsx2_index") == nullptr);
    }
    zsv_card_free(card);
    /* One save folder by itself. */
    card = zsv_card_read((root / "BXSAVE-0002").string().c_str(), &info, &error);
    ZTEST_CHECK(card && zsv_card_folder_count(card) == 1 &&
                !std::strcmp(zsv_card_folder(card, 0)->name, "BXSAVE-0002"));
    zsv_card_free(card);
}

/* Truncated, bit-flipped and re-coded sources: an error or a card, never a crash. */
void test_hostile(const fs::path &dir) {
    std::vector<uint8_t> image = read_all(dir / "card.ps2");
    std::vector<uint8_t> psu = read_all(dir / "one.psu");
    ZTEST_CHECK(!image.empty() && !psu.empty());
    int read = 0, refused = 0;
    auto feed = [&](const std::vector<uint8_t> &bytes) {
        ZsvCardReadInfo info;
        int error = 0;
        ZsvCard *card = zsv_card_read_memory(bytes.data(), bytes.size(), &info, &error);
        if (card) {
            read++;
            for (int i = 0; i < zsv_card_folder_count(card); i++) {
                const ZsvCardFolder *f = zsv_card_folder(card, i);
                for (int j = 0; j < f->file_count; j++)
                    ZTEST_CHECK(f->files[j].size == 0 || f->files[j].data != nullptr);
            }
        } else {
            refused++;
            ZTEST_CHECK(error != Z_OK);
        }
        zsv_card_free(card);
        ZsvCardCheckReport report;
        zsv_card_check_image_memory(bytes.data(), bytes.size(), &report);
    };
    for (size_t cut : {size_t(0), size_t(1), size_t(27), size_t(511), size_t(512), size_t(528 * 41), image.size() / 2,
                       image.size() - 528, image.size() - 1})
        feed(std::vector<uint8_t>(image.begin(), image.begin() + static_cast<ptrdiff_t>(cut)));
    for (size_t cut = 0; cut < psu.size(); cut += 257)
        feed(std::vector<uint8_t>(psu.begin(), psu.begin() + static_cast<ptrdiff_t>(cut)));
    /* Flips in the parts the file system lives in: the superblock, the tables, the root and
     * the listings, with the codes recomputed so that the flips reach the parser. */
    std::vector<uint8_t> raw = strip_spare(image);
    for (int trial = 0; trial < 120; trial++) {
        std::vector<uint8_t> mutated = image;
        int flips = 1 + static_cast<int>(next_random() % 8);
        for (int i = 0; i < flips; i++) {
            size_t page = next_random() % 100; /* clusters 0 to 49: the structures and the first data */
            size_t byte = next_random() % 512;
            mutated[page * 528 + byte] ^= static_cast<uint8_t>(1u << (next_random() % 8));
            if (next_random() % 4 == 0)
                mutated[page * 528 + byte] = static_cast<uint8_t>(next_random());
        }
        recode(mutated);
        feed(mutated);
        if (trial % 3 == 0)
            feed(strip_spare(mutated));
        if (trial % 30 == 0) {
            /* Writing into a damaged card must fail cleanly or give a consistent card. */
            fs::path path = dir / "hostile.ps2";
            write_all(path, mutated);
            Save s("BXSAVE-0009", {{"data", 2000}}, 100);
            if (zsv_card_write_image(path.string().c_str(), &s.folder) == Z_OK) {
                ZsvCardReadInfo info;
                int error = 0;
                ZsvCard *card = zsv_card_read(path.string().c_str(), &info, &error);
                ZTEST_CHECK(card && find_folder(card, "BXSAVE-0009") != nullptr);
                zsv_card_free(card);
            }
        }
    }
    for (int trial = 0; trial < 300; trial++) {
        std::vector<uint8_t> mutated = psu;
        for (int i = 0; i < 4; i++)
            mutated[next_random() % (3 * 512 + 600)] = static_cast<uint8_t>(next_random());
        feed(mutated);
    }
    /* Random bytes behind a card superblock. */
    std::vector<uint8_t> noise(image.size());
    std::copy(image.begin(), image.begin() + 528, noise.begin());
    for (size_t i = 528; i < noise.size(); i++)
        noise[i] = static_cast<uint8_t>(next_random());
    feed(noise);
    std::printf("hostile sources: %d read, %d refused\n", read, refused);
    ZTEST_CHECK(refused > 0);
}

} // namespace

int main(int argc, char **argv) {
    fs::path dir = fs::path(argc > 1 ? argv[1] : ".") / "test_zsv_card_work";
    fs::remove_all(dir);
    fs::create_directories(dir);
    test_ecc();
    test_times();
    test_psu(dir);
    test_card(dir);
    test_folder_card(dir);
    test_hostile(dir);
    test_max(dir);
    fs::remove_all(dir);
    ZTEST_END();
}
