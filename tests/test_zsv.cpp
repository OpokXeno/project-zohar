#include "zohar/zsv.h"
#include "zohar/zsv_picture.h"
#include "ztest.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

static void damage(const std::filesystem::path &path) {
    std::fstream f(path, std::ios::in | std::ios::out | std::ios::binary);
    f.seekp(100);
    f.put(static_cast<char>(0xEE));
    f.put(static_cast<char>(0xEE));
}

static std::vector<uint8_t> section_of(ZsvStore *s, int slot, uint32_t tag, int *result) {
    uint32_t size = 0;
    *result = zsv_slot_section(s, slot, tag, nullptr, 0, &size);
    std::vector<uint8_t> out(size);
    if (*result == Z_OK)
        *result = zsv_slot_section(s, slot, tag, out.data(), size, &size);
    return out;
}

static void write_bytes(const std::filesystem::path &path, uint32_t offset, const void *bytes, size_t count) {
    std::fstream f(path, std::ios::in | std::ios::out | std::ios::binary);
    f.seekp(offset);
    f.write(static_cast<const char *>(bytes), static_cast<std::streamsize>(count));
}

/* The sections after the block: written and read back, the rule of which ones a write keeps, damage to
 * a section, version 1 files and cut writes. */
static void sections(ZsvStore *s, const std::filesystem::path &folder, const std::vector<uint8_t> &a,
                     const std::vector<uint8_t> &b) {
    const uint32_t kSize = static_cast<uint32_t>(a.size());
    const uint32_t picture = ZSV_SECTION_PICTURE, note = ZSV_TAG('n', 'o', 't', 'e'),
                   later = ZSV_TAG('L', 'A', 'T', 'R');
    const std::string pixels(3000, 'p'), words = "a note of the slot";
    const ZsvSection both[2] = {{picture, pixels.data(), static_cast<uint32_t>(pixels.size())},
                                {note, words.data(), static_cast<uint32_t>(words.size())}};
    std::vector<uint8_t> got(kSize);
    ZsvSlotInfo info;
    int result = 0;

    /* Arguments a write refuses: a tag of 0, two sections of one tag. */
    const ZsvSection zero = {0, words.data(), 1};
    const ZsvSection twice[2] = {both[1], both[1]};
    ZTEST_CHECK_EQ(zsv_slot_write_sections(s, 5, a.data(), kSize, &zero, 1), Z_ERROR_RANGE);
    ZTEST_CHECK_EQ(zsv_slot_write_sections(s, 5, a.data(), kSize, twice, 2), Z_ERROR_RANGE);
    ZTEST_CHECK_EQ(zsv_slot_section(s, 5, picture, nullptr, 0, nullptr), Z_ERROR_NOT_FOUND);

    /* Written and read back; the block reads as without sections. */
    ZTEST_CHECK_EQ(zsv_slot_write_sections(s, 5, a.data(), kSize, both, 2), Z_OK);
    zsv_slot_info(s, 5, &info);
    ZTEST_CHECK(info.state == ZSV_SLOT_VALID && info.size == kSize);
    ZTEST_CHECK_EQ(zsv_slot_read(s, 5, got.data(), kSize), Z_OK);
    ZTEST_CHECK(got == a);
    ZTEST_CHECK(section_of(s, 5, picture, &result) == std::vector<uint8_t>(pixels.begin(), pixels.end()));
    ZTEST_CHECK_EQ(result, Z_OK);
    ZTEST_CHECK(section_of(s, 5, note, &result) == std::vector<uint8_t>(words.begin(), words.end()));
    uint32_t size = 0;
    char small[4];
    ZTEST_CHECK_EQ(zsv_slot_section(s, 5, note, small, sizeof(small), &size), Z_ERROR_RANGE);
    ZTEST_CHECK_EQ(size, static_cast<uint32_t>(words.size()));
    ZTEST_CHECK_EQ(zsv_slot_section(s, 5, later, nullptr, 0, &size), Z_ERROR_NOT_FOUND);

    /* A new block without sections: the picture belonged to the old save and goes, the slot's note is
     * kept although the write does not know it. The backup keeps the old file whole. */
    ZTEST_CHECK_EQ(zsv_slot_write(s, 5, b.data(), kSize), Z_OK);
    ZTEST_CHECK_EQ(zsv_slot_read(s, 5, got.data(), kSize), Z_OK);
    ZTEST_CHECK(got == b);
    ZTEST_CHECK_EQ(zsv_slot_section(s, 5, picture, nullptr, 0, nullptr), Z_ERROR_NOT_FOUND);
    ZTEST_CHECK(section_of(s, 5, note, &result) == std::vector<uint8_t>(words.begin(), words.end()));
    ZTEST_CHECK_EQ(result, Z_OK);
    /* A write that gives the note replaces it; one with a section of an unknown tag of the save writes it. */
    const std::string other = "another note";
    const ZsvSection replaced[2] = {{note, other.data(), static_cast<uint32_t>(other.size())},
                                    {later, pixels.data(), 10}};
    ZTEST_CHECK_EQ(zsv_slot_write_sections(s, 5, a.data(), kSize, replaced, 2), Z_OK);
    ZTEST_CHECK(section_of(s, 5, note, &result) == std::vector<uint8_t>(other.begin(), other.end()));
    ZTEST_CHECK_EQ(section_of(s, 5, later, &result).size(), 10u);
    /* The slot file damaged: its backup is read, sections included. */
    ZTEST_CHECK_EQ(zsv_slot_write_sections(s, 5, b.data(), kSize, both, 2), Z_OK);
    ZTEST_CHECK_EQ(zsv_slot_write_sections(s, 5, a.data(), kSize, both, 1), Z_OK);
    damage(folder / "slot005.zsav");
    zsv_slot_info(s, 5, &info);
    ZTEST_CHECK(info.state == ZSV_SLOT_VALID && info.from_backup);
    ZTEST_CHECK_EQ(zsv_slot_read(s, 5, got.data(), kSize), Z_OK);
    ZTEST_CHECK(got == b);
    ZTEST_CHECK_EQ(section_of(s, 5, picture, &result).size(), pixels.size());
    ZTEST_CHECK_EQ(result, Z_OK);

    /* A damaged section does not make the slot unloadable: the block's hash alone decides. The first
     * section damaged: it and the ones after it are left out. */
    ZTEST_CHECK_EQ(zsv_slot_write_sections(s, 5, a.data(), kSize, both, 2), Z_OK);
    const uint8_t bad[2] = {0xEE, 0xEE};
    write_bytes(folder / "slot005.zsav", 64 + kSize + 24 + 100, bad, 2);
    zsv_slot_info(s, 5, &info);
    ZTEST_CHECK(info.state == ZSV_SLOT_VALID && !info.from_backup);
    ZTEST_CHECK_EQ(zsv_slot_read(s, 5, got.data(), kSize), Z_OK);
    ZTEST_CHECK(got == a);
    ZTEST_CHECK_EQ(zsv_slot_section(s, 5, picture, nullptr, 0, nullptr), Z_ERROR_NOT_FOUND);
    ZTEST_CHECK_EQ(zsv_slot_section(s, 5, note, nullptr, 0, nullptr), Z_ERROR_NOT_FOUND);
    /* The last one damaged (its size field): the one before it still reads. */
    ZTEST_CHECK_EQ(zsv_slot_write_sections(s, 5, a.data(), kSize, both, 2), Z_OK);
    const uint8_t huge[4] = {0xFF, 0xFF, 0xFF, 0x7F};
    write_bytes(folder / "slot005.zsav", static_cast<uint32_t>(64 + kSize + 24 + pixels.size() + 4), huge, 4);
    ZTEST_CHECK_EQ(section_of(s, 5, picture, &result).size(), pixels.size());
    ZTEST_CHECK_EQ(zsv_slot_section(s, 5, note, nullptr, 0, nullptr), Z_ERROR_NOT_FOUND);
    /* A file cut in its sections: the block still reads. */
    ZTEST_CHECK_EQ(zsv_slot_write_sections(s, 5, a.data(), kSize, both, 2), Z_OK);
    std::filesystem::resize_file(folder / "slot005.zsav", 64 + kSize + 24 + 50);
    zsv_slot_info(s, 5, &info);
    ZTEST_CHECK(info.state == ZSV_SLOT_VALID && !info.from_backup);
    ZTEST_CHECK_EQ(zsv_slot_read(s, 5, got.data(), kSize), Z_OK);
    ZTEST_CHECK(got == a);
    ZTEST_CHECK_EQ(zsv_slot_section(s, 5, picture, nullptr, 0, nullptr), Z_ERROR_NOT_FOUND);

    /* A version 1 file, as the program wrote before the sections (the same header with version 1 and
     * no section count), is read and has none; a write over it keeps it as the backup. */
    ZTEST_CHECK_EQ(zsv_slot_write(s, 7, b.data(), kSize), Z_OK);
    const uint8_t one[4] = {1, 0, 0, 0};
    write_bytes(folder / "slot007.zsav", 4, one, 4);
    zsv_slot_info(s, 7, &info);
    ZTEST_CHECK(info.state == ZSV_SLOT_VALID && !info.from_backup);
    ZTEST_CHECK_EQ(zsv_slot_read(s, 7, got.data(), kSize), Z_OK);
    ZTEST_CHECK(got == b);
    ZTEST_CHECK_EQ(zsv_slot_section(s, 7, picture, nullptr, 0, nullptr), Z_ERROR_NOT_FOUND);
    ZTEST_CHECK_EQ(zsv_slot_write_sections(s, 7, a.data(), kSize, both, 2), Z_OK);
    ZTEST_CHECK_EQ(section_of(s, 7, picture, &result).size(), pixels.size());
    damage(folder / "slot007.zsav");
    ZTEST_CHECK_EQ(zsv_slot_read(s, 7, got.data(), kSize), Z_OK);
    ZTEST_CHECK(got == b);
    ZTEST_CHECK_EQ(zsv_slot_section(s, 7, picture, nullptr, 0, nullptr), Z_ERROR_NOT_FOUND);

    /* A write with sections cut while its new file was written leaves the slot and its sections whole. */
    ZTEST_CHECK_EQ(zsv_slot_write_sections(s, 7, a.data(), kSize, both, 2), Z_OK);
    {
        std::ofstream part(folder / "slot007.zsav.tmp", std::ios::binary);
        part.write(reinterpret_cast<const char *>(b.data()), 7000);
    }
    ZTEST_CHECK_EQ(zsv_slot_read(s, 7, got.data(), kSize), Z_OK);
    ZTEST_CHECK(got == a);
    ZTEST_CHECK_EQ(section_of(s, 7, picture, &result).size(), pixels.size());
    ZTEST_CHECK_EQ(zsv_slot_write(s, 7, b.data(), kSize), Z_OK);
    ZTEST_CHECK(!std::filesystem::exists(folder / "slot007.zsav.tmp"));
    ZTEST_CHECK(section_of(s, 7, note, &result) == std::vector<uint8_t>(words.begin(), words.end()));
    zsv_slot_delete(s, 5);
    zsv_slot_delete(s, 7);
}

/* The picture of a save: coded, tied to its companion, written as a section, decoded and brought down. */
static void pictures(ZsvStore *s) {
    const int w = 240, h = 180;
    std::vector<uint8_t> rgba(static_cast<size_t>(w) * h * 4);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            uint8_t *p = &rgba[(static_cast<size_t>(y) * w + x) * 4];
            p[0] = static_cast<uint8_t>(x);
            p[1] = static_cast<uint8_t>(y);
            p[2] = static_cast<uint8_t>((x / 30 + y / 30) % 2 ? 200 : 40);
            p[3] = 128;
        }
    const char thumbnail[] = "the bytes of the game's own thumbnail";
    const char other[] = "the bytes of another thumbnail";
    ZsvPicture *p = zsv_picture_from_pixels(rgba.data(), w, h, thumbnail, sizeof(thumbnail));
    ZTEST_CHECK(p != nullptr);
    ZsvSection section = {};
    ZTEST_CHECK(!zsv_picture_section(p, other, sizeof(other), &section));
    ZTEST_CHECK(zsv_picture_section(p, thumbnail, sizeof(thumbnail), &section));
    ZTEST_CHECK_EQ(section.tag, ZSV_SECTION_PICTURE);
    ZTEST_CHECK(section.size > 24 && section.size < 40000);
    const std::vector<uint8_t> block(1000, 9);
    ZTEST_CHECK_EQ(zsv_slot_write_sections(s, ZSV_SLOT_AUTOSAVE, block.data(), 1000, &section, 1), Z_OK);
    zsv_picture_free(p);

    ZTEST_CHECK(zsv_picture_load(s, ZSV_SLOT_AUTOSAVE, other, sizeof(other), 0, 0) == nullptr);
    ZTEST_CHECK(zsv_picture_load(s, 4, thumbnail, sizeof(thumbnail), 0, 0) == nullptr);
    ZsvPicture *whole = zsv_picture_load(s, ZSV_SLOT_AUTOSAVE, thumbnail, sizeof(thumbnail), 0, 0);
    ZTEST_CHECK(whole != nullptr);
    int lw = 0, lh = 0;
    const uint8_t *pixels = zsv_picture_pixels(whole, &lw, &lh);
    ZTEST_CHECK(pixels != nullptr && lw == w && lh == h);
    /* Near the pixels it was made from (the coder's error is largest on the sharp squares of blue), alpha
     * set whole. */
    long total = 0;
    int worst = 0;
    for (size_t i = 0; pixels && i < rgba.size(); i++) {
        const int error = std::abs(static_cast<int>(pixels[i]) - static_cast<int>(rgba[i]));
        if (i % 4 != 3)
            total += error;
        if (i % 4 < 2)
            worst = std::max(worst, error);
    }
    ZTEST_CHECK(total < static_cast<long>(w) * h * 3 * 4);
    ZTEST_CHECK(worst < 24);
    ZTEST_CHECK(pixels && pixels[3] == 255);
    zsv_picture_free(whole);
    /* Brought down to a size that fits, by the area filter: a pixel of 3 x 3 squares of one colour keeps it. */
    ZsvPicture *fitted = zsv_picture_load(s, ZSV_SLOT_AUTOSAVE, thumbnail, sizeof(thumbnail), 80, 60);
    pixels = zsv_picture_pixels(fitted, &lw, &lh);
    ZTEST_CHECK(pixels != nullptr && lw == 80 && lh == 60);
    if (pixels) {
        const uint8_t *middle = pixels + (static_cast<size_t>(5) * 80 + 5) * 4; /* source pixels 15 to 18 */
        ZTEST_CHECK(std::abs(middle[0] - 16) < 8 && std::abs(middle[1] - 16) < 8 && std::abs(middle[2] - 40) < 12);
    }
    zsv_picture_free(fitted);
    /* A damaged section is no picture. */
    std::vector<uint8_t> bytes(section.size, 0);
    ZTEST_CHECK(zsv_picture_from_section(bytes.data(), static_cast<uint32_t>(bytes.size()), thumbnail,
                                         sizeof(thumbnail), 0, 0) == nullptr);
    zsv_slot_delete(s, ZSV_SLOT_AUTOSAVE);
}

int main(int argc, char **argv) {
    std::filesystem::path dir = std::filesystem::path(argc > 1 ? argv[1] : ".") / "test_zsv_work";
    std::filesystem::remove_all(dir);
    const uint32_t kSize = 0x163B0; /* the size of the first game's save block */
    std::vector<uint8_t> a(kSize), b(kSize), got(kSize);
    for (uint32_t i = 0; i < kSize; i++) {
        a[i] = static_cast<uint8_t>(i * 7);
        b[i] = static_cast<uint8_t>(i * 13 + 1);
    }
    ZsvStore *s = zsv_store_open((dir / "saves").string().c_str(), "x1", "SLUS-20469", 99);
    ZTEST_CHECK(s != nullptr);
    ZTEST_CHECK_EQ(zsv_slot_count(s), 99);
    ZsvSlotInfo info;
    ZTEST_CHECK_EQ(zsv_slot_info(s, 0, &info), Z_OK);
    ZTEST_CHECK_EQ(info.state, ZSV_SLOT_ABSENT);
    ZTEST_CHECK_EQ(zsv_slot_read(s, 0, got.data(), kSize), Z_ERROR_NOT_FOUND);
    ZTEST_CHECK_EQ(zsv_slot_info(s, 99, &info), Z_ERROR_RANGE);

    /* Write and read back. */
    ZTEST_CHECK_EQ(zsv_slot_write(s, 3, a.data(), kSize), Z_OK);
    zsv_slot_info(s, 3, &info);
    ZTEST_CHECK(info.state == ZSV_SLOT_VALID && info.size == kSize && info.write_time > 1700000000ull &&
                !info.from_backup);
    ZTEST_CHECK_EQ(zsv_slot_read(s, 3, got.data(), kSize), Z_OK);
    ZTEST_CHECK(got == a);
    ZTEST_CHECK_EQ(zsv_slot_read(s, 3, got.data(), kSize - 1), Z_ERROR_FORMAT);

    /* A second write keeps the first as the backup. Damage to the slot file falls back to it. */
    ZTEST_CHECK_EQ(zsv_slot_write(s, 3, b.data(), kSize), Z_OK);
    ZTEST_CHECK_EQ(zsv_slot_read(s, 3, got.data(), kSize), Z_OK);
    ZTEST_CHECK(got == b);
    damage(dir / "saves" / "slot003.zsav");
    zsv_slot_info(s, 3, &info);
    ZTEST_CHECK(info.state == ZSV_SLOT_VALID && info.from_backup);
    ZTEST_CHECK_EQ(zsv_slot_read(s, 3, got.data(), kSize), Z_OK);
    ZTEST_CHECK(got == a);
    /* A new write over a damaged slot file does not throw the good backup away. */
    ZTEST_CHECK_EQ(zsv_slot_write(s, 3, b.data(), kSize), Z_OK);
    damage(dir / "saves" / "slot003.zsav");
    ZTEST_CHECK_EQ(zsv_slot_read(s, 3, got.data(), kSize), Z_OK);
    ZTEST_CHECK(got == a);
    /* Both damaged: the slot is corrupt. */
    damage(dir / "saves" / "slot003.zsav.bak");
    zsv_slot_info(s, 3, &info);
    ZTEST_CHECK_EQ(info.state, ZSV_SLOT_CORRUPT);
    ZTEST_CHECK_EQ(zsv_slot_read(s, 3, got.data(), kSize), Z_ERROR_CORRUPT);

    /* Slots are independent. A save of another game is not accepted. */
    ZTEST_CHECK_EQ(zsv_slot_write(s, 98, b.data(), kSize), Z_OK);
    ZsvStore *other = zsv_store_open((dir / "saves").string().c_str(), "x2", "other", 99);
    zsv_slot_info(other, 98, &info);
    ZTEST_CHECK_EQ(info.state, ZSV_SLOT_CORRUPT);
    zsv_store_close(other);
    /* A save of the same game for another data set (another release) is seen but not read, and
     * a write to its slot keeps it as the backup. */
    ZsvStore *release = zsv_store_open((dir / "saves").string().c_str(), "x1", "SLES-51040", 99);
    zsv_slot_info(release, 98, &info);
    ZTEST_CHECK_EQ(info.state, ZSV_SLOT_OTHER_DATA_SET);
    ZTEST_CHECK_EQ(zsv_slot_read(release, 98, got.data(), kSize), Z_ERROR_UNSUPPORTED);
    ZTEST_CHECK_EQ(zsv_slot_write(release, 98, a.data(), kSize), Z_OK);
    ZTEST_CHECK_EQ(zsv_slot_read(release, 98, got.data(), kSize), Z_OK);
    ZTEST_CHECK(got == a);
    zsv_store_close(release);
    zsv_slot_info(s, 98, &info);
    ZTEST_CHECK_EQ(info.state, ZSV_SLOT_OTHER_DATA_SET);
    std::filesystem::remove(dir / "saves" / "slot098.zsav");
    zsv_slot_info(s, 98, &info);
    ZTEST_CHECK_EQ(info.state, ZSV_SLOT_ABSENT); /* a missing file with a backup stays absent */
    ZTEST_CHECK_EQ(zsv_slot_read(s, 98, got.data(), kSize), Z_ERROR_NOT_FOUND);
    ZTEST_CHECK_EQ(zsv_slot_delete(s, 98), Z_OK);
    ZTEST_CHECK_EQ(zsv_slot_write(s, 98, b.data(), kSize), Z_OK);
    ZTEST_CHECK_EQ(zsv_slot_delete(s, 98), Z_OK);
    ZTEST_CHECK_EQ(zsv_slot_delete(s, 98), Z_ERROR_NOT_FOUND);
    zsv_slot_info(s, 98, &info);
    ZTEST_CHECK_EQ(info.state, ZSV_SLOT_ABSENT);

    /* The autosave slot: a file of its own beside the numbered slots, not counted among them. */
    const std::filesystem::path autosave = dir / "saves" / "autosave.zsav";
    ZTEST_CHECK_EQ(zsv_slot_info(s, ZSV_SLOT_AUTOSAVE, &info), Z_OK);
    ZTEST_CHECK_EQ(info.state, ZSV_SLOT_ABSENT);
    ZTEST_CHECK_EQ(zsv_slot_write(s, ZSV_SLOT_AUTOSAVE, a.data(), kSize), Z_OK);
    ZTEST_CHECK(std::filesystem::exists(autosave));
    ZTEST_CHECK_EQ(zsv_slot_count(s), 99);
    ZTEST_CHECK_EQ(zsv_slot_read(s, ZSV_SLOT_AUTOSAVE, got.data(), kSize), Z_OK);
    ZTEST_CHECK(got == a);
    ZTEST_CHECK_EQ(zsv_slot_write(s, ZSV_SLOT_AUTOSAVE, b.data(), kSize), Z_OK);
    ZTEST_CHECK_EQ(zsv_slot_read(s, ZSV_SLOT_AUTOSAVE, got.data(), kSize), Z_OK);
    ZTEST_CHECK(got == b);
    ZTEST_CHECK(std::filesystem::exists(dir / "saves" / "autosave.zsav.bak"));
    ZTEST_CHECK(!std::filesystem::exists(dir / "saves" / "autosave.zsav.tmp"));
    ZTEST_CHECK(!std::filesystem::exists(dir / "saves" / "autosave.zsav.bak.tmp"));
    ZTEST_CHECK_EQ(zsv_slot_info(s, -2, &info), Z_ERROR_RANGE);

    /* A write cut off at any of its steps leaves a slot that reads: the slot file is whole at every
     * moment. Cut while the new file is written: a part of it lies in the temporary file. */
    {
        std::ofstream part(dir / "saves" / "autosave.zsav.tmp", std::ios::binary);
        part.write(reinterpret_cast<const char *>(a.data()), 5000);
    }
    ZTEST_CHECK_EQ(zsv_slot_read(s, ZSV_SLOT_AUTOSAVE, got.data(), kSize), Z_OK);
    ZTEST_CHECK(got == b);
    /* Cut after the backup was made and before the new file took the slot file's name: both hold the
     * last save, and a stale second name of the backup is left. */
    std::filesystem::copy_file(autosave, dir / "saves" / "autosave.zsav.bak",
                               std::filesystem::copy_options::overwrite_existing);
    std::filesystem::copy_file(autosave, dir / "saves" / "autosave.zsav.bak.tmp");
    zsv_slot_info(s, ZSV_SLOT_AUTOSAVE, &info);
    ZTEST_CHECK(info.state == ZSV_SLOT_VALID && !info.from_backup);
    ZTEST_CHECK_EQ(zsv_slot_read(s, ZSV_SLOT_AUTOSAVE, got.data(), kSize), Z_OK);
    ZTEST_CHECK(got == b);
    /* The next write goes on over what the cut writes left. */
    ZTEST_CHECK_EQ(zsv_slot_write(s, ZSV_SLOT_AUTOSAVE, a.data(), kSize), Z_OK);
    ZTEST_CHECK_EQ(zsv_slot_read(s, ZSV_SLOT_AUTOSAVE, got.data(), kSize), Z_OK);
    ZTEST_CHECK(got == a);
    damage(autosave);
    ZTEST_CHECK_EQ(zsv_slot_read(s, ZSV_SLOT_AUTOSAVE, got.data(), kSize), Z_OK);
    ZTEST_CHECK(got == b);
    ZTEST_CHECK_EQ(zsv_slot_delete(s, ZSV_SLOT_AUTOSAVE), Z_OK);
    zsv_slot_info(s, ZSV_SLOT_AUTOSAVE, &info);
    ZTEST_CHECK_EQ(info.state, ZSV_SLOT_ABSENT);

    sections(s, dir / "saves", a, b);
    pictures(s);
    zsv_store_close(s);
    std::filesystem::remove_all(dir);
    ZTEST_END();
}
