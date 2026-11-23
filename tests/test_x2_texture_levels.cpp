/* The texture files of Episode II with mipmapped textures: the smaller levels of a base picture go
 * into the twin after its pixels, read through the base's palette, from the records that follow it
 * or from the windows the model's MIPTBP registers name, and come back whole from the twin. */
#include "engine/zgc_texture_twin.h"
#include "x2_txy.h"
#include "ztest.h"

#include <cstring>
#include <string>
#include <vector>

namespace {

void put_u32(std::vector<uint8_t> &b, size_t at, uint32_t v) {
    for (int i = 0; i < 4; i++)
        b[at + i] = static_cast<uint8_t>(v >> (8 * i));
}

struct Record {
    uint32_t block, width, height;
    int32_t level;
};

/* A texture file of one set: one upload of 64 x 32 32-bit pixels at block 0 of the area, every pixel
 * a value of its own, and the records given, each a 32-bit texture with the area's sheet width. */
std::vector<uint8_t> texture_file(const std::vector<Record> &records) {
    const size_t set_at = 0x90, upload_data = set_at + 0x120 + records.size() * 0x60;
    const uint32_t width = 64, height = 32;
    std::vector<uint8_t> b(upload_data + 0x20 + width * height * 4, 0);
    std::memcpy(b.data(), "txy", 4);
    put_u32(b, 4, 1);
    put_u32(b, 8, static_cast<uint32_t>(b.size()));
    put_u32(b, 0x10, static_cast<uint32_t>(set_at));
    put_u32(b, set_at + 0x14, 1);
    put_u32(b, set_at + 0x18, static_cast<uint32_t>(records.size()));
    put_u32(b, set_at + 0x20, static_cast<uint32_t>(upload_data));
    put_u32(b, set_at + 0x24, 0);
    put_u32(b, set_at + 0x28, width);
    put_u32(b, set_at + 0x2c, height);
    for (size_t i = 0; i < records.size(); i++) {
        const size_t r = set_at + 0x120 + i * 0x60;
        put_u32(b, r, records[i].block);
        put_u32(b, r + 4, zgc::kPixelFormatCt32);
        put_u32(b, r + 8, records[i].width);
        put_u32(b, r + 12, records[i].height);
        put_u32(b, r + 0x2c, 512);
        put_u32(b, r + 0x30, 0);
        put_u32(b, r + 0x34, static_cast<uint32_t>(records[i].level));
    }
    for (uint32_t p = 0; p < width * height; p++)
        put_u32(b, upload_data + 0x20 + p * 4, 0x40000000u | p * 2654435761u >> 8);
    return b;
}

zgc::TextureWindow window(uint32_t block, uint32_t width, uint32_t height) {
    return {block, 8, zgc::kPixelFormatCt32, zgc::kTextureTwinNoPalette, 0, 0, width, height};
}

/* The pixels of a window as the converter's model of the texture memory reads them. */
std::vector<uint8_t> decoded(const x2::TxySetSource &source, const zgc::TextureWindow &w) {
    std::vector<uint8_t> rgba(static_cast<size_t>(w.width) * w.height * 4);
    ZTEST_CHECK(source.decode(w, rgba.data()));
    return rgba;
}

void test_levels_round_trip() {
    /* A base picture of 8 x 8 at block 0 with its levels of 4 x 4 at block 1 and 2 x 2 at block 4,
     * and a plain picture at block 5. */
    std::vector<uint8_t> file =
        texture_file({{0, 8, 8, -1}, {1, 4, 4, 1}, {4, 2, 2, 2}, {5, 8, 8, 0}});
    x2::TxyFile txy;
    ZTEST_CHECK(txy.parse(file.data(), file.size()));
    x2::TxySetSource source;
    std::string error;
    ZTEST_CHECK(source.load(txy, file.data(), file.size(), 0, error));
    std::vector<zgc::TextureWindow> windows;
    std::vector<std::vector<zgc::TextureWindow>> levels;
    x2::txy_windows(txy, source, 0, windows, &levels);
    ZTEST_CHECK_EQ(windows.size(), 2u);
    ZTEST_CHECK_EQ(levels.size(), 2u);
    int64_t base = zgc::find_texture_window(windows, window(0, 8, 8));
    int64_t plain = zgc::find_texture_window(windows, window(5, 8, 8));
    ZTEST_CHECK(base >= 0 && plain >= 0);
    if (base < 0 || plain < 0)
        return;
    ZTEST_CHECK_EQ(levels[base].size(), 2u);
    ZTEST_CHECK(levels[plain].empty());

    std::vector<uint8_t> twin;
    ZTEST_CHECK(zgc::build_texture_twin_levels(source, windows.data(), nullptr, levels.data(), windows.size(), twin,
                                               error));
    zgc::TextureTwinView view;
    ZTEST_CHECK(zgc::parse_texture_twin(twin.data(), twin.size(), view, error));
    ZTEST_CHECK_EQ(view.version, zgc::kTextureTwinVersionLevels);
    ZTEST_CHECK_EQ(view.images.size(), 2u);
    const zgc::TextureTwinImage &image = view.images[base];
    ZTEST_CHECK_EQ(image.levels, 2u);
    ZTEST_CHECK_EQ(view.images[plain].levels, 0u);
    /* Level 0, then each level as the texture memory holds it. */
    const std::vector<uint8_t> want[3] = {decoded(source, window(0, 8, 8)), decoded(source, window(1, 4, 4)),
                                          decoded(source, window(4, 2, 2))};
    const uint8_t *at = image.rgba;
    for (const std::vector<uint8_t> &level : want) {
        ZTEST_CHECK(std::memcmp(at, level.data(), level.size()) == 0);
        at += level.size();
    }
    ZTEST_CHECK(std::memcmp(want[1].data(), want[0].data(), want[1].size()) != 0);

    /* A twin without levels stays in version 1. */
    ZTEST_CHECK(zgc::build_texture_twin(source, windows.data(), nullptr, windows.size(), twin, error));
    ZTEST_CHECK(zgc::parse_texture_twin(twin.data(), twin.size(), view, error));
    ZTEST_CHECK_EQ(view.version, zgc::kTextureTwinVersion);
    ZTEST_CHECK_EQ(view.images[base].levels, 0u);

    /* The levels the model asks through MIPTBP take the place of the records that follow: here
     * level 1 at block 16 and a level 2 of the wrong size, where the levels stop. */
    std::vector<x2::TxyLevelRequest> requests(1);
    requests[0].base = window(0, 8, 8);
    requests[0].levels = {window(16, 4, 4), window(20, 4, 4)};
    x2::txy_windows(txy, source, 0, windows, &levels, &requests);
    ZTEST_CHECK_EQ(levels[base].size(), 1u);
    ZTEST_CHECK(zgc::texture_window_equal(levels[base][0], window(16, 4, 4)));
    /* A request also gives levels to a picture the records do not mark as mipmapped. */
    requests[0].base = window(5, 8, 8);
    x2::txy_windows(txy, source, 0, windows, &levels, &requests);
    ZTEST_CHECK_EQ(levels[plain].size(), 1u);
    ZTEST_CHECK_EQ(levels[base].size(), 2u);

    /* The writer refuses a level of the wrong size, the reader a level count past six. */
    std::vector<std::vector<zgc::TextureWindow>> bad = levels;
    bad[base][0] = window(1, 2, 2);
    ZTEST_CHECK(!zgc::build_texture_twin_levels(source, windows.data(), nullptr, bad.data(), windows.size(), twin,
                                                error));
    ZTEST_CHECK(zgc::build_texture_twin_levels(source, windows.data(), nullptr, levels.data(), windows.size(), twin,
                                               error));
    put_u32(twin, zgc::kTextureTwinHeaderSize + base * zgc::kTextureTwinRecordSize + 8, 7);
    ZTEST_CHECK(!zgc::parse_texture_twin(twin.data(), twin.size(), view, error));
}

} // namespace

int main() {
    test_levels_round_trip();
    ZTEST_END();
}
