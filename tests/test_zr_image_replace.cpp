/* Image replacement (zr_image_update_twin, docs/base/texture-replacement.md): the pictures' names,
 * the alpha scales and the check for mods with pictures, then without a window a small atlas made from "twin" pixels
 * drawn with 2x and 4x replacements of the same picture at the original size and at 1080 lines, which must give the
 * picture of the image itself pixel for pixel, a 2x replacement with more detail whose detail shows
 * inside each texel and never across one, an image with levels replaced, replacements of the wrong
 * size or kind refused, the dump of a run and the export of a twin loaded back as replacements. The
 * first argument is the folder for the files, the second the backend: default or vulkan. */
#include "engine/zgc_texture_twin.h"
#include "zr_replace.h"
#include "zohar/zfs.h"
#include "zohar/zlog.h"
#include "zohar/zmod.h"
#include "zohar/zr.h"
#include "zohar/zr_scene.h"
#include "ztest.h"

#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

static ZrContext *ctx;
static std::string root;

const int kWidth = 32, kHeight = 8;
/* The game path the atlas's twin belongs to, and the mod's file of its image 0. */
const char kAtlasPath[] = "data\\test\\atlas.xtx";
const char kAtlasFile[] = "textures/data/test/atlas.xtx/00.png";

static uint32_t rgba(int r, int g, int b, int a) {
    return static_cast<uint32_t>(r) | (static_cast<uint32_t>(g) << 8) | (static_cast<uint32_t>(b) << 16) |
           (static_cast<uint32_t>(a) << 24);
}

/* The atlas: each texel of its own color (red from the column, green from the row), blue 200. A
 * picture scale times larger repeats each texel scale x scale times; with detail the right half of
 * every block has blue 100. */
static std::vector<uint8_t> atlas_pixels(int scale = 1, bool detail = false) {
    const int w = kWidth * scale, h = kHeight * scale;
    std::vector<uint8_t> texels(static_cast<size_t>(w) * h * 4);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            uint8_t *p = &texels[(static_cast<size_t>(y) * w + x) * 4];
            p[0] = static_cast<uint8_t>(8 + x / scale * 7);
            p[1] = static_cast<uint8_t>(16 + y / scale * 29);
            p[2] = detail && x % scale >= scale / 2 ? 100 : 200;
            p[3] = 128;
        }
    return texels;
}

struct Picture {
    int width = 0, height = 0;
    std::vector<uint8_t> rgba;
    const uint8_t *at(int x, int y) const { return &rgba[(static_cast<size_t>(y) * width + x) * 4]; }
};

static Picture read_frame() {
    Picture p;
    ZTEST_CHECK_EQ(zr_target_size(ctx, ZR_SOURCE_FRAME, 0, &p.width, &p.height), Z_OK);
    p.rgba.resize(static_cast<size_t>(p.width) * p.height * 4);
    ZTEST_CHECK_EQ(zr_target_read_from(ctx, ZR_SOURCE_FRAME, 0, 0, 0, p.width, p.height, p.rgba.data()), Z_OK);
    return p;
}

static void sprite(ZrFrame *f, int x0, int y0, int x1, int y1, float s0, float t0, float s1, float t1) {
    const uint32_t c = rgba(128, 128, 128, 128);
    Zr2dVertex corners[2] = {Zr2dVertex{x0, y0, 0, c, s0, t0, 1.0f, 255}, Zr2dVertex{x1, y1, 0, c, s1, t1, 1.0f, 255}};
    zr_2d_sprite(f, corners);
}

/* Pieces of the atlas one texel per picture pixel, one mirrored, one half a pixel off the pixels, and
 * the whole atlas enlarged five times. */
static Picture draw(ZrImage *image) {
    ZrFrame *f = zr_frame_begin(ctx);
    zr_clear(f, 1, 1, rgba(0, 0, 0, 0));
    ZrState state;
    zr_state_default(&state);
    state.texture.kind = ZR_TEXTURE_IMAGE;
    state.texture.image = image;
    state.texture_alpha = 0;
    state.texture_function = ZR_TFX_DECAL;
    zr_2d_set_state(f, &state);
    sprite(f, 100 * 16, 50 * 16, 108 * 16, 56 * 16, 4 / 32.0f, 1 / 8.0f, 12 / 32.0f, 7 / 8.0f);
    sprite(f, 108 * 16, 50 * 16, 116 * 16, 56 * 16, 12 / 32.0f, 1 / 8.0f, 21 / 32.0f, 8 / 8.0f);
    sprite(f, 130 * 16, 50 * 16, 138 * 16, 56 * 16, 12 / 32.0f, 1 / 8.0f, 4 / 32.0f, 7 / 8.0f);
    sprite(f, 150 * 16 + 8, 50 * 16, 158 * 16 + 8, 56 * 16, 4 / 32.0f, 1 / 8.0f, 12 / 32.0f, 7 / 8.0f);
    sprite(f, 100 * 16, 100 * 16, (100 + 5 * kWidth) * 16, (100 + 5 * kHeight) * 16, 0, 0, 1, 1);
    zr_frame_submit(f);
    return read_frame();
}

/* The texel column and row a pixel shows, or false when it shows none of the atlas. */
static bool texel_of(const uint8_t *p, int *x, int *y) {
    if ((p[2] != 200 && p[2] != 100) || (p[0] - 8) % 7 != 0 || (p[1] - 16) % 29 != 0)
        return false;
    *x = (p[0] - 8) / 7;
    *y = (p[1] - 16) / 29;
    return true;
}

/* A mod folder that holds one picture as the replacement of the atlas's image 0. */
static std::string mod_with(const std::string &name, int width, int height, const std::vector<uint8_t> &pixels) {
    const fs::path folder = fs::path(root) / name;
    const fs::path file = folder / kAtlasFile;
    fs::create_directories(file.parent_path());
    ZTEST_CHECK_EQ(zr_image_write_png(file.string().c_str(), width, height, pixels.data()), Z_OK);
    return folder.string();
}

/* The atlas made as a twin's image with the replacements of folder (none for an empty name), its
 * files mounted by their keys in the layout of a mod folder (zmod.h) as a mod's are. */
static ZfsSystem *files;
static void use_mod(const std::string &folder) {
    zr_context_set_image_files(ctx, nullptr);
    if (files)
        zfs_destroy(files);
    files = zfs_create(1);
    if (!folder.empty()) {
        std::vector<std::string> keys, paths;
        for (const auto &entry : fs::recursive_directory_iterator(folder)) {
            char key[1024];
            const std::string place = entry.path().lexically_relative(folder).generic_string();
            if (entry.is_regular_file() && zmod_key_of_path(place.c_str(), key, sizeof(key)) != ZMOD_KIND_NONE) {
                keys.push_back(key);
                paths.push_back(entry.path().string());
            }
        }
        std::vector<const char *> k, p;
        for (size_t i = 0; i < keys.size(); i++) {
            k.push_back(keys[i].c_str());
            p.push_back(paths[i].c_str());
        }
        ZTEST_CHECK(!keys.empty());
        ZTEST_CHECK_EQ(zfs_mount_files(files, k.data(), p.data(), k.size(), ZFS_OVERRIDE_PRIORITY), Z_OK);
    }
    zr_context_set_image_files(ctx, files);
}

static Picture draw_twin(const std::vector<uint8_t> &pixels, const char *path = kAtlasPath) {
    ZrImage *image = zr_image_create(ctx, kWidth, kHeight);
    const ZrTwinImage twin = {path, 0, "test window"};
    zr_image_update_twin(image, pixels.data(), &twin);
    int w = 0, h = 0;
    zr_image_size(image, &w, &h);
    ZTEST_CHECK(w == kWidth && h == kHeight);
    Picture p = draw(image);
    zr_image_destroy(image);
    return p;
}

static void pure_functions() {
    /* The names of the pictures: the index with at least two digits. */
    char name[ZR_TWIN_IMAGE_NAME_CHARS];
    zr_twin_image_name(3, name);
    ZTEST_CHECK(std::string(name) == "03.png");
    zr_twin_image_name(41, name);
    ZTEST_CHECK(std::string(name) == "41.png");
    zr_twin_image_name(120, name);
    ZTEST_CHECK(std::string(name) == "120.png");
    /* Only a mount above the game's packs counts as a mod with pictures. */
    {
        const fs::path folder = fs::path(root) / "has_png";
        fs::create_directories(folder / "data" / "a.xtx.edit");
        std::ofstream(folder / "data" / "a.xtx.edit" / "00.PNG") << "x";
        ZfsSystem *probe = zfs_create(1);
        zfs_mount_folder(probe, folder.string().c_str(), 0, ZFS_FOLDER_SLASHES);
        ZTEST_CHECK(!zfs_has_extension(probe, ".png", ZFS_OVERRIDE_PRIORITY));
        zfs_mount_folder(probe, folder.string().c_str(), ZFS_OVERRIDE_PRIORITY, ZFS_FOLDER_SLASHES);
        ZTEST_CHECK(zfs_has_extension(probe, ".png", ZFS_OVERRIDE_PRIORITY));
        ZTEST_CHECK(!zfs_has_extension(probe, ".wav", ZFS_OVERRIDE_PRIORITY));
        zfs_destroy(probe);
    }
    /* Alpha: 128 opaque on the original's scale, 255 in a PNG; every original value comes back. */
    ZTEST_CHECK_EQ(zr_image_alpha_to_png(128, false), 255);
    ZTEST_CHECK_EQ(zr_image_alpha_from_png(255, false), 128);
    ZTEST_CHECK_EQ(zr_image_alpha_to_png(0, false), 0);
    ZTEST_CHECK_EQ(zr_image_alpha_from_png(0, false), 0);
    ZTEST_CHECK_EQ(zr_image_alpha_to_png(64, false), 128);
    int back = 0;
    for (int a = 0; a <= 128; a++)
        back += zr_image_alpha_from_png(zr_image_alpha_to_png(static_cast<uint8_t>(a), false), false) == a ? 1 : 0;
    ZTEST_CHECK_EQ(back, 129);
    /* A picture with an alpha above opaque keeps the original's values in its PNG, every one of them. */
    {
        const uint8_t beyond[8] = {1, 2, 3, 200, 4, 5, 6, 128};
        const uint8_t within[8] = {1, 2, 3, 128, 4, 5, 6, 0};
        ZTEST_CHECK(zr_image_png_keeps_alpha(beyond, 2, 1));
        ZTEST_CHECK(!zr_image_png_keeps_alpha(within, 2, 1));
        int kept = 0;
        for (int a = 0; a <= 255; a++)
            kept += zr_image_alpha_from_png(zr_image_alpha_to_png(static_cast<uint8_t>(a), true), true) == a ? 1 : 0;
        ZTEST_CHECK_EQ(kept, 256);
    }
}

/* Mounts all layout files in folder into a new ZfsSystem at ZFS_OVERRIDE_PRIORITY. */
static ZfsSystem *mount_mod_folder(const fs::path &folder) {
    ZfsSystem *fs_sys = zfs_create(1);
    if (!folder.empty() && fs::exists(folder)) {
        std::vector<std::string> keys, paths;
        for (const auto &entry : fs::recursive_directory_iterator(folder)) {
            char key[1024];
            const std::string place = entry.path().lexically_relative(folder).generic_string();
            if (entry.is_regular_file() && zmod_key_of_path(place.c_str(), key, sizeof(key)) != ZMOD_KIND_NONE) {
                keys.push_back(key);
                paths.push_back(entry.path().string());
            }
        }
        std::vector<const char *> k, p;
        for (size_t i = 0; i < keys.size(); i++) {
            k.push_back(keys[i].c_str());
            p.push_back(paths[i].c_str());
        }
        if (!keys.empty())
            ZTEST_CHECK_EQ(zfs_mount_files(fs_sys, k.data(), p.data(), k.size(), ZFS_OVERRIDE_PRIORITY), Z_OK);
    }
    return fs_sys;
}

static void write_png_channels(const fs::path &file, int w, int h, int channels, const std::vector<uint8_t> &data) {
    fs::create_directories(file.parent_path());
    ZTEST_CHECK(stbi_write_png(file.string().c_str(), w, h, channels, data.data(), w * channels) != 0);
}

static void pbr_companion_maps() {
    /* Enum values and direct pack_pbr_rmh helper behavior. */
    ZTEST_CHECK_EQ(static_cast<int>(ZR_PBR_NORMAL), 0);
    ZTEST_CHECK_EQ(static_cast<int>(ZR_PBR_ROUGHNESS), 1);
    ZTEST_CHECK_EQ(static_cast<int>(ZR_PBR_METALLIC), 2);
    ZTEST_CHECK_EQ(static_cast<int>(ZR_PBR_HEIGHT), 3);
    ZTEST_CHECK_EQ(static_cast<int>(ZR_PBR_MAPS), 4);
    ZTEST_CHECK(!zr_replace::pack_pbr_rmh(nullptr, nullptr, nullptr, nullptr));

    {
        /* pack_pbr_rmh: separate maps vs ORM shorthand vs mixed scale. */
        zr_replace::Picture r_pic, m_pic, orm_pic, h_pic;
        r_pic.width = 4;
        r_pic.height = 2;
        r_pic.scale = 2;
        r_pic.rgba.assign(4 * 2 * 4, 0);
        for (size_t i = 0; i < 4 * 2; i++)
            r_pic.rgba[i * 4 + 0] = static_cast<uint8_t>(100 + i);

        m_pic.width = 2;
        m_pic.height = 1;
        m_pic.scale = 1;
        m_pic.rgba = {50, 50, 50, 255, 220, 220, 220, 255};

        orm_pic.width = 4;
        orm_pic.height = 2;
        orm_pic.scale = 2;
        orm_pic.rgba.assign(4 * 2 * 4, 0);
        for (size_t i = 0; i < 4 * 2; i++) {
            orm_pic.rgba[i * 4 + 0] = 250; /* O (ignored by RMH pack) */
            orm_pic.rgba[i * 4 + 1] = 175; /* G = roughness */
            orm_pic.rgba[i * 4 + 2] = 65;  /* B = metallic */
            orm_pic.rgba[i * 4 + 3] = 255;
        }

        h_pic.width = 4;
        h_pic.height = 2;
        h_pic.scale = 2;
        h_pic.rgba.assign(4 * 2 * 4, 0);
        for (size_t i = 0; i < 4 * 2; i++)
            h_pic.rgba[i * 4 + 0] = 90;

        /* Mixed-scale separate _r (2x) + _m (1x) + _h (2x). */
        auto packed = zr_replace::pack_pbr_rmh(&r_pic, &m_pic, nullptr, &h_pic);
        ZTEST_CHECK(packed != nullptr);
        ZTEST_CHECK_EQ(packed->width, 4);
        ZTEST_CHECK_EQ(packed->height, 2);
        ZTEST_CHECK_EQ(packed->scale, 2);
        const uint8_t all_flags =
            ZR_PBR_RMH_HAS_ROUGHNESS | ZR_PBR_RMH_HAS_METALLIC | ZR_PBR_RMH_HAS_HEIGHT;
        for (int y = 0; y < 2; y++)
            for (int x = 0; x < 4; x++) {
                const size_t idx = static_cast<size_t>(y) * 4 + static_cast<size_t>(x);
                const uint8_t *px = &packed->rgba[idx * 4];
                ZTEST_CHECK_EQ(px[0], static_cast<uint8_t>(100 + idx));
                ZTEST_CHECK_EQ(px[1], x < 2 ? 50 : 220);
                ZTEST_CHECK_EQ(px[2], 90);
                ZTEST_CHECK_EQ(px[3], all_flags);
            }

        /* ORM shorthand only: G -> R (roughness), B -> G (metallic), height default 255. */
        auto orm_only = zr_replace::pack_pbr_rmh(nullptr, nullptr, &orm_pic, nullptr);
        ZTEST_CHECK(orm_only != nullptr);
        ZTEST_CHECK_EQ(orm_only->rgba[0], 175);
        ZTEST_CHECK_EQ(orm_only->rgba[1], 65);
        ZTEST_CHECK_EQ(orm_only->rgba[2], 255);
        ZTEST_CHECK_EQ(orm_only->rgba[3],
                       static_cast<uint8_t>(ZR_PBR_RMH_HAS_ROUGHNESS | ZR_PBR_RMH_HAS_METALLIC));

        /* Separate roughness overrides ORM roughness while ORM still provides metallic. */
        auto r_plus_orm = zr_replace::pack_pbr_rmh(&r_pic, nullptr, &orm_pic, nullptr);
        ZTEST_CHECK(r_plus_orm != nullptr);
        ZTEST_CHECK_EQ(r_plus_orm->rgba[0], 100);
        ZTEST_CHECK_EQ(r_plus_orm->rgba[1], 65);
        ZTEST_CHECK_EQ(r_plus_orm->rgba[3],
                       static_cast<uint8_t>(ZR_PBR_RMH_HAS_ROUGHNESS | ZR_PBR_RMH_HAS_METALLIC));

        /* Height only. */
        auto h_only = zr_replace::pack_pbr_rmh(nullptr, nullptr, nullptr, &h_pic);
        ZTEST_CHECK(h_only != nullptr);
        ZTEST_CHECK_EQ(h_only->rgba[0], 255);
        ZTEST_CHECK_EQ(h_only->rgba[1], 0);
        ZTEST_CHECK_EQ(h_only->rgba[2], 90);
        ZTEST_CHECK_EQ(h_only->rgba[3], static_cast<uint8_t>(ZR_PBR_RMH_HAS_HEIGHT));
    }

    const std::vector<uint8_t> orig = atlas_pixels(1); /* alpha == 128 -> keeps == false */
    const ZrTwinImage twin = {kAtlasPath, 0, "pbr test"};
    const fs::path base_rel = fs::path(kAtlasFile).parent_path();
    zr_replace::State *state = zr_replace::create();

    /* 1. Zero probe overhead / null maps when no mod mounts exist. */
    {
        ZfsSystem *empty_fs = zfs_create(1);
        zr_replace::set_files(state, empty_fs);
        ZTEST_CHECK(!zr_replace::active(state));
        ZTEST_CHECK(!zr_replace::has_pbr_maps(state));
        ZTEST_CHECK(!zr_replace::find(state, kWidth, kHeight, orig.data(), &twin));
        zr_replace::set_files(state, nullptr);
        zfs_destroy(empty_fs);
    }

    /* 2. Diffuse-only mod (no companion PNGs): has_pbr_maps is false and companion pointers are null. */
    {
        const fs::path folder = fs::path(root) / "pbr_diffuse_only";
        fs::remove_all(folder);
        const std::vector<uint8_t> diff2 = atlas_pixels(2);
        fs::create_directories(folder / base_rel);
        ZTEST_CHECK_EQ(zr_image_write_png((folder / kAtlasFile).string().c_str(), kWidth * 2, kHeight * 2, diff2.data()),
                       Z_OK);
        ZfsSystem *fs_sys = mount_mod_folder(folder);
        zr_replace::set_files(state, fs_sys);
        ZTEST_CHECK(zr_replace::active(state));
        ZTEST_CHECK(!zr_replace::has_pbr_maps(state));
        auto pic = zr_replace::find(state, kWidth, kHeight, orig.data(), &twin);
        ZTEST_CHECK(pic != nullptr);
        ZTEST_CHECK_EQ(pic->width, kWidth * 2);
        ZTEST_CHECK_EQ(pic->height, kHeight * 2);
        ZTEST_CHECK(!pic->normal);
        ZTEST_CHECK(!pic->pbr_rmh);
        zr_replace::set_files(state, nullptr);
        zfs_destroy(fs_sys);
    }

    /* 3. Full companion set: NN.png + NN_n.png (3-ch RGB) + NN_r.png (1-ch) + NN_m.png (1-ch) + NN_h.png (1-ch). */
    {
        const fs::path folder = fs::path(root) / "pbr_full";
        fs::remove_all(folder);
        const int w2 = kWidth * 2, h2 = kHeight * 2;
        const size_t n2 = static_cast<size_t>(w2) * static_cast<size_t>(h2);
        const std::vector<uint8_t> diff2 = atlas_pixels(2);
        fs::create_directories(folder / base_rel);
        ZTEST_CHECK_EQ(zr_image_write_png((folder / kAtlasFile).string().c_str(), w2, h2, diff2.data()), Z_OK);

        std::vector<uint8_t> normal_rgb(n2 * 3);
        for (size_t i = 0; i < n2; i++) {
            normal_rgb[i * 3 + 0] = 190;
            normal_rgb[i * 3 + 1] = 110;
            normal_rgb[i * 3 + 2] = 240;
        }
        write_png_channels(folder / base_rel / "00_n.png", w2, h2, 3, normal_rgb);
        write_png_channels(folder / base_rel / "00_r.png", w2, h2, 1, std::vector<uint8_t>(n2, 180));
        write_png_channels(folder / base_rel / "00_m.png", w2, h2, 1, std::vector<uint8_t>(n2, 240));
        write_png_channels(folder / base_rel / "00_h.png", w2, h2, 1, std::vector<uint8_t>(n2, 95));

        ZfsSystem *fs_sys = mount_mod_folder(folder);
        zr_replace::set_files(state, fs_sys);
        ZTEST_CHECK(zr_replace::has_pbr_maps(state));
        auto pic = zr_replace::find(state, kWidth, kHeight, orig.data(), &twin);
        ZTEST_CHECK(pic != nullptr);
        ZTEST_CHECK_EQ(pic->width, w2);
        ZTEST_CHECK_EQ(pic->height, h2);
        ZTEST_CHECK_EQ(pic->scale, 2);
        /* Diffuse PNG underwent PS2 0..128 alpha remapping (255 -> 128). */
        ZTEST_CHECK_EQ(pic->rgba[3], 128);

        /* Normal map loaded as linear RGBA8 with alpha 255 (NOT remapped to 128). */
        ZTEST_CHECK(pic->normal != nullptr);
        ZTEST_CHECK_EQ(pic->normal->width, w2);
        ZTEST_CHECK_EQ(pic->normal->height, h2);
        ZTEST_CHECK_EQ(pic->normal->scale, 2);
        ZTEST_CHECK_EQ(pic->normal->rgba[0], 190);
        ZTEST_CHECK_EQ(pic->normal->rgba[1], 110);
        ZTEST_CHECK_EQ(pic->normal->rgba[2], 240);
        ZTEST_CHECK_EQ(pic->normal->rgba[3], 255);

        /* Packed RMH map has R=roughness, G=metallic, B=height, A=0x07. */
        ZTEST_CHECK(pic->pbr_rmh != nullptr);
        ZTEST_CHECK_EQ(pic->pbr_rmh->width, w2);
        ZTEST_CHECK_EQ(pic->pbr_rmh->height, h2);
        ZTEST_CHECK_EQ(pic->pbr_rmh->scale, 2);
        ZTEST_CHECK_EQ(pic->pbr_rmh->rgba[0], 180);
        ZTEST_CHECK_EQ(pic->pbr_rmh->rgba[1], 240);
        ZTEST_CHECK_EQ(pic->pbr_rmh->rgba[2], 95);
        ZTEST_CHECK_EQ(pic->pbr_rmh->rgba[3],
                       static_cast<uint8_t>(ZR_PBR_RMH_HAS_ROUGHNESS | ZR_PBR_RMH_HAS_METALLIC |
                                            ZR_PBR_RMH_HAS_HEIGHT));

        /* Unreplaced twin index misses cleanly on first and repeated probes. */
        const ZrTwinImage missing_twin = {kAtlasPath, 1, "missing"};
        ZTEST_CHECK(!zr_replace::find(state, kWidth, kHeight, orig.data(), &missing_twin));
        ZTEST_CHECK(!zr_replace::find(state, kWidth, kHeight, orig.data(), &missing_twin));

        zr_replace::set_files(state, nullptr);
        zfs_destroy(fs_sys);
    }

    /* 4. NN_orm.png shorthand: G -> roughness, B -> metallic, flags = bit0 | bit1. */
    {
        const fs::path folder = fs::path(root) / "pbr_orm";
        fs::remove_all(folder);
        const int w2 = kWidth * 2, h2 = kHeight * 2;
        const size_t n2 = static_cast<size_t>(w2) * static_cast<size_t>(h2);
        const std::vector<uint8_t> diff2 = atlas_pixels(2);
        fs::create_directories(folder / base_rel);
        ZTEST_CHECK_EQ(zr_image_write_png((folder / kAtlasFile).string().c_str(), w2, h2, diff2.data()), Z_OK);

        std::vector<uint8_t> orm_rgb(n2 * 3);
        for (size_t i = 0; i < n2; i++) {
            orm_rgb[i * 3 + 0] = 210; /* occlusion */
            orm_rgb[i * 3 + 1] = 160; /* roughness (G) */
            orm_rgb[i * 3 + 2] = 45;  /* metallic (B) */
        }
        write_png_channels(folder / base_rel / "00_orm.png", w2, h2, 3, orm_rgb);

        ZfsSystem *fs_sys = mount_mod_folder(folder);
        zr_replace::set_files(state, fs_sys);
        ZTEST_CHECK(zr_replace::has_pbr_maps(state));
        auto pic = zr_replace::find(state, kWidth, kHeight, orig.data(), &twin);
        ZTEST_CHECK(pic != nullptr);
        ZTEST_CHECK(!pic->normal);
        ZTEST_CHECK(pic->pbr_rmh != nullptr);
        ZTEST_CHECK_EQ(pic->pbr_rmh->width, w2);
        ZTEST_CHECK_EQ(pic->pbr_rmh->height, h2);
        ZTEST_CHECK_EQ(pic->pbr_rmh->rgba[0], 160);
        ZTEST_CHECK_EQ(pic->pbr_rmh->rgba[1], 45);
        ZTEST_CHECK_EQ(pic->pbr_rmh->rgba[2], 255);
        ZTEST_CHECK_EQ(pic->pbr_rmh->rgba[3],
                       static_cast<uint8_t>(ZR_PBR_RMH_HAS_ROUGHNESS | ZR_PBR_RMH_HAS_METALLIC));

        zr_replace::set_files(state, nullptr);
        zfs_destroy(fs_sys);
    }

    /* 5. Data maps do NOT undergo PS2 0..128 alpha remapping (4-ch RGBA normal map keeps exact alpha). */
    {
        const fs::path folder = fs::path(root) / "pbr_no_alpha_remap";
        fs::remove_all(folder);
        const int w1 = kWidth, h1 = kHeight;
        const size_t n1 = static_cast<size_t>(w1) * static_cast<size_t>(h1);
        std::vector<uint8_t> diff_rgba(n1 * 4, 255);
        write_png_channels(folder / kAtlasFile, w1, h1, 4, diff_rgba);

        std::vector<uint8_t> normal_rgba(n1 * 4, 0);
        const uint8_t test_alphas[4] = {255, 200, 64, 0};
        for (size_t i = 0; i < n1; i++) {
            normal_rgba[i * 4 + 0] = 128;
            normal_rgba[i * 4 + 1] = 128;
            normal_rgba[i * 4 + 2] = 255;
            normal_rgba[i * 4 + 3] = test_alphas[i % 4];
        }
        write_png_channels(folder / base_rel / "00_n.png", w1, h1, 4, normal_rgba);

        ZfsSystem *fs_sys = mount_mod_folder(folder);
        zr_replace::set_files(state, fs_sys);
        auto pic = zr_replace::find(state, kWidth, kHeight, orig.data(), &twin);
        ZTEST_CHECK(pic != nullptr);
        /* Diffuse alpha 255 IS remapped to 128 (because original has keeps == false). */
        ZTEST_CHECK_EQ(pic->rgba[3], 128);
        /* Companion normal map keeps exact raw alpha bytes untouched. */
        ZTEST_CHECK(pic->normal != nullptr);
        for (size_t i = 0; i < 4; i++)
            ZTEST_CHECK_EQ(pic->normal->rgba[i * 4 + 3], test_alphas[i]);

        zr_replace::set_files(state, nullptr);
        zfs_destroy(fs_sys);
    }

    /* 6. Companion-only mod (NO NN.png, only NN_n.png + NN_orm.png) over an original texture,
     *    plus refusal of invalid companion maps (wrong channel count / wrong aspect ratio). */
    {
        const fs::path folder = fs::path(root) / "pbr_companion_only";
        fs::remove_all(folder);
        const size_t n1 = static_cast<size_t>(kWidth) * static_cast<size_t>(kHeight);
        std::vector<uint8_t> flat_n(n1 * 3);
        for (size_t i = 0; i < n1; i++) {
            flat_n[i * 3 + 0] = 128;
            flat_n[i * 3 + 1] = 128;
            flat_n[i * 3 + 2] = 255;
        }
        write_png_channels(folder / base_rel / "00_n.png", kWidth, kHeight, 3, flat_n);
        std::vector<uint8_t> orm_rgb(n1 * 3);
        for (size_t i = 0; i < n1; i++) {
            orm_rgb[i * 3 + 0] = 255;
            orm_rgb[i * 3 + 1] = 120;
            orm_rgb[i * 3 + 2] = 20;
        }
        write_png_channels(folder / base_rel / "00_orm.png", kWidth, kHeight, 3, orm_rgb);
        /* 2-channel Grayscale+Alpha _r.png is accepted and overrides _orm roughness; wrong aspect ratio
         * _h.png (2x width, 3x height) must be refused cleanly without blocking _n, _r, or _orm. */
        write_png_channels(folder / base_rel / "00_r.png", kWidth, kHeight, 2, std::vector<uint8_t>(n1 * 2, 77));
        write_png_channels(folder / base_rel / "00_h.png", kWidth * 2, kHeight * 3, 1,
                           std::vector<uint8_t>(static_cast<size_t>(kWidth * 2) * static_cast<size_t>(kHeight * 3), 80));

        ZfsSystem *fs_sys = mount_mod_folder(folder);
        zr_replace::set_files(state, fs_sys);
        ZTEST_CHECK(zr_replace::has_pbr_maps(state));
        {
            auto pic = zr_replace::find(state, kWidth, kHeight, orig.data(), &twin);
            ZTEST_CHECK(pic != nullptr);
            ZTEST_CHECK(pic->rgba.empty());
            ZTEST_CHECK_EQ(pic->width, 0);
            ZTEST_CHECK_EQ(pic->height, 0);
            ZTEST_CHECK(pic->normal != nullptr);
            ZTEST_CHECK_EQ(pic->normal->width, kWidth);
            ZTEST_CHECK_EQ(pic->normal->height, kHeight);
            ZTEST_CHECK(pic->pbr_rmh != nullptr);
            ZTEST_CHECK_EQ(pic->pbr_rmh->rgba[0], 77);
            ZTEST_CHECK_EQ(pic->pbr_rmh->rgba[1], 20);
            /* Invalid _h.png was refused, so HAS_HEIGHT bit is clear. */
            ZTEST_CHECK_EQ(pic->pbr_rmh->rgba[3],
                           static_cast<uint8_t>(ZR_PBR_RMH_HAS_ROUGHNESS | ZR_PBR_RMH_HAS_METALLIC));
        }
        /* After weak_ptr expiry, reloading companion-only entry still succeeds. */
        auto reloaded = zr_replace::find(state, kWidth, kHeight, orig.data(), &twin);
        ZTEST_CHECK(reloaded != nullptr);
        ZTEST_CHECK(reloaded->rgba.empty());
        ZTEST_CHECK(reloaded->normal != nullptr);
        ZTEST_CHECK(reloaded->pbr_rmh != nullptr);

        zr_replace::set_files(state, nullptr);
        zfs_destroy(fs_sys);
    }

    zr_replace::destroy(state);
}

/* The checks at one size: lines 0 for the original. */
static void check_size(int lines) {
    int want_w = ZR_GAME_WIDTH, want_h = ZR_GAME_HEIGHT;
    if (lines > 0)
        zr_resolution_for_lines(lines, &want_w, &want_h);
    zr_context_set_resolution(ctx, lines > 0 ? want_w : 0, lines > 0 ? want_h : 0);
    std::printf("size %d x %d\n", want_w, want_h);
    const std::vector<uint8_t> pixels = atlas_pixels();

    use_mod("");
    const Picture own = draw_twin(pixels);
    int shown = 0;
    for (size_t i = 0; i < own.rgba.size(); i += 4)
        shown += own.rgba[i + 2] == 200 ? 1 : 0;
    ZTEST_CHECK(shown > 0);

    /* The same picture at 2 and 4 times the size draws every pixel as the image itself. */
    for (int scale : {2, 4}) {
        use_mod(mod_with("same" + std::to_string(scale), kWidth * scale, kHeight * scale, atlas_pixels(scale)));
        const Picture p = draw_twin(pixels);
        if (p.rgba != own.rgba)
            std::fprintf(stderr, "  the %dx replacement changed the picture\n", scale);
        ZTEST_CHECK(p.rgba == own.rgba);
    }

    /* More detail: each pixel still shows its own texel, the detail inside it. */
    use_mod(mod_with("detail", kWidth * 2, kHeight * 2, atlas_pixels(2, true)));
    const Picture detail = draw_twin(pixels);
    int wrong = 0, left = 0, right = 0;
    for (int y = 0; y < own.height; y++)
        for (int x = 0; x < own.width; x++) {
            int ox, oy, dx, dy;
            const bool a = texel_of(own.at(x, y), &ox, &oy), b = texel_of(detail.at(x, y), &dx, &dy);
            if (a != b || (a && (ox != dx || oy != dy))) {
                if (wrong++ < 4)
                    std::fprintf(stderr, "  target (%d,%d) shows another texel with the detailed replacement\n", x, y);
            } else if (b) {
                left += detail.at(x, y)[2] == 200 ? 1 : 0;
                right += detail.at(x, y)[2] == 100 ? 1 : 0;
            }
        }
    ZTEST_CHECK_EQ(wrong, 0);
    /* The enlarged atlas shows both halves of every texel. */
    ZTEST_CHECK(left > 0 && right > 0);
    /* An image of a twin without a path, or of another file, takes no replacement. */
    ZTEST_CHECK(draw_twin(pixels, nullptr).rgba == own.rgba);
    ZTEST_CHECK(draw_twin(pixels, "data\\test\\other.xtx").rgba == own.rgba);

    /* An image with levels of its own, replaced: levels are made from the replacement. */
    {
        use_mod(mod_with("levels", kWidth * 2, kHeight * 2, atlas_pixels(2)));
        std::vector<uint8_t> chain(zr_texture_levels_bytes(kWidth, kHeight, zr_texture_levels_count(kWidth, kHeight)));
        zr_texture_levels_generate(pixels.data(), kWidth, kHeight, 0, chain.data());
        ZrImage *image = zr_image_create_levels(ctx, kWidth, kHeight, 3);
        const ZrTwinImage twin = {kAtlasPath, 0, "test window"};
        zr_image_update_twin(image, chain.data(), &twin);
        const Picture p = draw(image);
        ZTEST_CHECK(p.rgba == own.rgba);
        zr_image_destroy(image);
    }

    /* Refused: not a whole factor, not the same factor both ways, not RGBA. The image keeps its own. */
    {
        use_mod(mod_with("odd", kWidth + 1, kHeight, atlas_pixels(1)));
        ZTEST_CHECK(draw_twin(pixels).rgba == own.rgba);
        std::vector<uint8_t> uneven(static_cast<size_t>(kWidth * 2) * kHeight * 3 * 4, 255);
        use_mod(mod_with("uneven", kWidth * 2, kHeight * 3, uneven));
        ZTEST_CHECK(draw_twin(pixels).rgba == own.rgba);
        const fs::path rgb = fs::path(root) / "rgb";
        fs::create_directories((rgb / kAtlasFile).parent_path());
        std::vector<uint8_t> three(static_cast<size_t>(kWidth * 2) * kHeight * 2 * 3, 255);
        ZTEST_CHECK(stbi_write_png((rgb / kAtlasFile).string().c_str(), kWidth * 2, kHeight * 2, 3, three.data(),
                                   kWidth * 2 * 3) != 0);
        use_mod(rgb.string());
        ZTEST_CHECK(draw_twin(pixels).rgba == own.rgba);
    }

    /* Companion-only mod (only 00_n.png, no 00.png): draws the original pixels unchanged. */
    {
        const fs::path folder = fs::path(root) / ("companion_only_gpu" + std::to_string(lines));
        fs::remove_all(folder);
        std::vector<uint8_t> flat_n(static_cast<size_t>(kWidth) * static_cast<size_t>(kHeight) * 3);
        for (size_t i = 0; i < static_cast<size_t>(kWidth) * static_cast<size_t>(kHeight); i++) {
            flat_n[i * 3 + 0] = 128;
            flat_n[i * 3 + 1] = 128;
            flat_n[i * 3 + 2] = 255;
        }
        write_png_channels(folder / fs::path(kAtlasFile).parent_path() / "00_n.png", kWidth, kHeight, 3, flat_n);
        use_mod(folder.string());
        ZTEST_CHECK(draw_twin(pixels).rgba == own.rgba);
    }

    /* The dump of a run, mounted as a mod, gives the image itself. */
    {
        const fs::path dump = fs::path(root) / ("dump" + std::to_string(lines));
        fs::remove_all(dump);
        use_mod("");
        zr_context_set_image_dump(ctx, dump.string().c_str());
        draw_twin(pixels);
        draw_twin(pixels);          /* once per picture */
        draw_twin(pixels, nullptr); /* not dumped without a path */
        zr_context_set_image_dump(ctx, nullptr);
        ZTEST_CHECK(fs::exists(dump / kAtlasFile));
        std::ifstream index((dump / kAtlasFile).parent_path() / "index.txt");
        std::stringstream text;
        text << index.rdbuf();
        ZTEST_CHECK(text.str() == "00.png 32 x 8 test window\n");
        int files_written = 0;
        for (const auto &entry : fs::recursive_directory_iterator(dump))
            files_written += entry.is_regular_file() ? 1 : 0;
        ZTEST_CHECK_EQ(files_written, 2);
        use_mod(dump.string());
        ZTEST_CHECK(draw_twin(pixels).rgba == own.rgba);
    }
    use_mod("");
}

/* A twin of one image (the layout of zgc_texture_twin.h), exported, gives the dump's file. */
static void export_twin() {
    const std::vector<uint8_t> pixels = atlas_pixels();
    std::vector<uint8_t> twin(32 + 48 + pixels.size(), 0);
    auto put32 = [&](size_t at, uint32_t v) {
        for (int i = 0; i < 4; i++)
            twin[at + i] = static_cast<uint8_t>(v >> (8 * i));
    };
    put32(0, zgc::kTextureTwinMagic);
    put32(4, zgc::kTextureTwinVersion);
    put32(24, static_cast<uint32_t>(twin.size()));
    put32(28, 1);
    twin[32] = kWidth;
    twin[34] = kHeight;
    put32(36, zgc::kTextureTwinFormatRgba);
    put32(48, 80);
    put32(64, 0x40);
    put32(76, zgc::kTextureTwinNoPalette);
    std::memcpy(twin.data() + 80, pixels.data(), pixels.size());
    const fs::path mod = fs::path(root) / "export";
    const fs::path folder = (mod / kAtlasFile).parent_path();
    fs::remove_all(mod);
    std::vector<zgc::ExportedTextureImage> images;
    std::string error;
    ZTEST_CHECK(zgc::export_texture_twin_images(twin.data(), twin.size(), folder.string(), images, error));
    ZTEST_CHECK_EQ(images.size(), 1u);
    if (images.size() == 1) {
        ZTEST_CHECK(images[0].name == "00.png");
        ZTEST_CHECK_EQ(images[0].window.base_block, 0x40u);
        ZTEST_CHECK(fs::exists(mod / kAtlasFile));
        std::ifstream index(folder / "index.txt");
        std::stringstream text;
        text << index.rdbuf();
        ZTEST_CHECK(text.str() == "00.png 32 x 8 base 0x40 width 0 format 0x00 x 0 y 0 palette 0xFFFFFFFF\n");
        const fs::path dump = fs::path(root) / "dump0" / kAtlasFile;
        if (fs::exists(dump))
            ZTEST_CHECK(fs::file_size(dump) == fs::file_size(mod / kAtlasFile));
    }
    /* The export mounted as a mod gives the image itself. */
    use_mod("");
    const Picture own = draw_twin(pixels);
    use_mod(mod.string());
    ZTEST_CHECK(draw_twin(pixels).rgba == own.rgba);
    use_mod("");
}

static bool run_backend(const std::string &backend) {
    ZrContextDesc desc = {};
    desc.backend = backend == "vulkan" ? ZR_GPU_BACKEND_VULKAN : ZR_GPU_BACKEND_DEFAULT;
    desc.window_width = 1920;
    desc.window_height = 1080;
    ctx = zr_context_create(&desc);
    if (!ctx)
        return false;
    for (int lines : {0, 1080})
        check_size(lines);
    export_twin();
    zr_context_destroy(ctx);
    if (files)
        zfs_destroy(files);
    return true;
}

int main(int argc, char **argv) {
    zlog_add_console_sink();
    root = (fs::path(argc > 1 ? argv[1] : ".") / "image_replace").string();
    fs::remove_all(root);
    fs::create_directories(root);
    pure_functions();
    pbr_companion_maps();
    std::string backend = argc > 2 ? argv[2] : "default";
    if (!run_backend(backend)) {
        std::printf("no device for backend '%s', skipped\n", backend.c_str());
        return 77;
    }
    ZTEST_END();
}
