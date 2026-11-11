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
    zsv_store_close(s);
    std::filesystem::remove_all(dir);
    ZTEST_END();
}
