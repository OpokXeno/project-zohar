#include "zohar/zsv.h"
#include "ztest.h"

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
    zsv_store_close(s);
    std::filesystem::remove_all(dir);
    ZTEST_END();
}
