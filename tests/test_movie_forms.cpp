/* The editable form of the games' movies on the user's converted packs (skipped without them): the
 * export of a program stream movie of Episode I, a story movie of Episode II and a picture stream of
 * each, and a movie of Episode III through the games' modding hooks, which check the file they write
 * against what it was made from (the video packets byte for byte, the pictures, the sound sample for
 * sample) and give the same file each time, the import's check of a form, and mods made of those
 * exports for the step runs of check_movie_forms.cmake, with a movie of 1920 x 1080 pictures at 60 a
 * second in place of a cutscene. With --all every movie of the present games is exported and checked.
 *
 * Arguments: the work folder, then --all for every movie. The game folders are ZOHAR_TEST_X1_DIR,
 * ZOHAR_TEST_X2_DIR and ZOHAR_TEST_X3_DIR when they are set, else those the build names
 * (ZOHAR_X1_DATA_DIR, ZOHAR_X2_DATA_DIR, ZOHAR_X3_DATA_DIR). */
#include "x1_convert.h"
#include "x2_convert.h"
#include "x3_convert.h"
#include "zohar/zfs.h"
#include "zohar/zgame.h"
#include "zohar/zmod.h"
#include "zohar/zv.h"
#include "ztest.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#ifndef ZOHAR_X1_DATA_DIR
#define ZOHAR_X1_DATA_DIR "out/x1"
#endif
#ifndef ZOHAR_X2_DATA_DIR
#define ZOHAR_X2_DATA_DIR "out/x2"
#endif
#ifndef ZOHAR_X3_DATA_DIR
#define ZOHAR_X3_DATA_DIR "out/x3"
#endif

extern "C" const ZGameModding x3_game_modding;

namespace fs = std::filesystem;

namespace {

struct Forms {
    std::vector<std::string> names;
    std::vector<uint8_t> movie;
};

void take_form(void *user, const char *name, const void *data, size_t size) {
    Forms &f = *static_cast<Forms *>(user);
    f.names.push_back(name);
    if (std::strcmp(name, ZV_MOVIE_FORM) == 0)
        f.movie.assign(static_cast<const uint8_t *>(data), static_cast<const uint8_t *>(data) + size);
}

bool read_file(ZfsSystem *files, const std::string &path, std::vector<uint8_t> &out) {
    ZfsFile *f = zfs_open(files, path.c_str());
    if (!f)
        return false;
    out.resize(static_cast<size_t>(zfs_size(f)));
    const bool ok = zfs_read(f, 0, out.data(), static_cast<int64_t>(out.size())) == Z_OK;
    zfs_close(f);
    return ok;
}

/* Exports the form of a movie and checks that it is the one file movie.mkv. */
bool export_movie(const ZGameModding &modding, ZfsSystem *files, const std::string &path, Forms &forms) {
    std::vector<uint8_t> bytes;
    if (!read_file(files, path, bytes)) {
        std::printf("%s cannot be read\n", path.c_str());
        return false;
    }
    char error[1024] = "";
    const int count =
        modding.export_forms(files, path.c_str(), bytes.data(), bytes.size(), take_form, &forms, error, sizeof(error));
    if (count != 1 || forms.names.size() != 1 || forms.movie.empty()) {
        std::printf("%s: %d forms, %s\n", path.c_str(), count, error);
        return false;
    }
    return true;
}

void write_bytes(const fs::path &path, const std::vector<uint8_t> &data) {
    fs::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char *>(data.data()), static_cast<std::streamsize>(data.size()));
}

void write_manifest(const fs::path &mod, const char *id, const char *game) {
    fs::create_directories(mod);
    std::ofstream(mod / "mod.toml") << "id = \"" << id << "\"\nname = \"" << id << "\"\nversion = \"1\"\ngame = \""
                                    << game << "\"\n";
}

/* The movie form of a game path in a mod folder (zmod.h): movies/<path>/movie.mkv. */
fs::path mod_path(const fs::path &mod, const std::string &path) {
    char place[1024];
    zmod_path_of_key((path + ZMOD_FORMS_SUFFIX "\\" ZV_MOVIE_FORM).c_str(), 0, place, sizeof(place));
    return mod / place;
}

/* Every path of the packs whose bytes start like a movie. */
std::vector<std::string> movie_paths(const std::vector<std::string> &packs) {
    std::vector<std::string> out;
    for (const std::string &pack : packs) {
        int error = 0;
        ZpkPack *p = zpk_open(pack.c_str(), &error);
        if (!p)
            continue;
        for (uint64_t i = 0; i < zpk_entry_count(p); i++) {
            ZpkEntryInfo info = {};
            uint8_t head[4] = {};
            if (zpk_entry_info(p, i, &info) != Z_OK || std::strchr(info.key, ':') || info.size < 4 ||
                zpk_read(p, i, 0, head, 4) != Z_OK)
                continue;
            if (std::memcmp(head, "ipum", 4) == 0 || (head[0] == 0 && head[1] == 0 && head[2] == 1 && head[3] == 0xBA))
                out.push_back(info.key);
        }
        zpk_close(p);
    }
    return out;
}

/* Pictures of 1920 x 1080 at 60 a second for 3 seconds: a bar that moves across a gradient. */
const int kBigWidth = 1920, kBigHeight = 1080, kBigPictures = 180;

int big_picture(void *, int64_t index, uint8_t *y, uint8_t *u, uint8_t *v, int stride_y, int stride_uv) {
    if (index >= kBigPictures)
        return 0;
    const int bar = static_cast<int>(index * (kBigWidth - 64) / kBigPictures);
    for (int row = 0; row < kBigHeight; row++)
        for (int x = 0; x < kBigWidth; x++)
            y[row * stride_y + x] = static_cast<uint8_t>(x >= bar && x < bar + 64 ? 235 : 16 + row * 200 / kBigHeight);
    for (int row = 0; row < kBigHeight / 2; row++) {
        std::memset(u + row * stride_uv, 100, kBigWidth / 2);
        std::memset(v + row * stride_uv, 160, kBigWidth / 2);
    }
    return 1;
}

void append(void *user, const void *data, size_t size) {
    std::vector<uint8_t> &out = *static_cast<std::vector<uint8_t> *>(user);
    out.insert(out.end(), static_cast<const uint8_t *>(data), static_cast<const uint8_t *>(data) + size);
}

std::vector<uint8_t> big_movie() {
    std::vector<int16_t> samples(static_cast<size_t>(3 * 48000) * 2);
    for (size_t i = 0; i < samples.size() / 2; i++)
        samples[i * 2] = samples[i * 2 + 1] =
            static_cast<int16_t>(8000.0 * std::sin(6.283185307 * 330.0 * static_cast<double>(i) / 48000.0));
    ZvExportSound sound = {samples.data(), static_cast<int64_t>(samples.size() / 2), 48000, 2};
    std::vector<uint8_t> out;
    ZvExportJob job = {};
    job.width = kBigWidth;
    job.height = kBigHeight;
    job.rate_num = 60;
    job.rate_den = 1;
    job.picture = big_picture;
    job.sound = &sound;
    job.check = true;
    job.out = append;
    job.user = &out;
    ZTEST_CHECK_EQ(zv_export_matroska(&job), Z_OK);
    return out;
}

ZfsSystem *mount(const std::vector<std::string> &packs) {
    ZfsSystem *files = zfs_create(0);
    for (const std::string &pack : packs)
        if (fs::exists(pack))
            zfs_mount_pack(files, pack.c_str(), 0, nullptr);
    zfs_set_disc(files, ZFS_DISC_ALL);
    return files;
}

/* Exports every movie of a game and reports the count and the time. */
void export_all(const char *game, const ZGameModding &modding, const std::vector<std::string> &packs) {
    ZfsSystem *files = mount(packs);
    const std::vector<std::string> paths = movie_paths(packs);
    const auto start = std::chrono::steady_clock::now();
    int done = 0;
    uint64_t in_bytes = 0, out_bytes = 0;
    for (const std::string &path : paths) {
        Forms forms;
        const bool ok = export_movie(modding, files, path, forms);
        ZTEST_CHECK(ok);
        if (!ok)
            continue;
        done++;
        out_bytes += forms.movie.size();
        ZfsFile *f = zfs_open(files, path.c_str());
        in_bytes += f ? static_cast<uint64_t>(zfs_size(f)) : 0;
        if (f)
            zfs_close(f);
    }
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    std::printf("%s: %d of %zu movies exported and checked, %.1f MB into %.1f MB, %.1f s\n", game, done, paths.size(),
                static_cast<double>(in_bytes) / 1e6, static_cast<double>(out_bytes) / 1e6, seconds);
    zfs_destroy(files);
}

} // namespace

int main(int argc, char **argv) {
    if (!zv_available()) {
        std::printf("built without the movie decoding library: skipped\n");
        return 77;
    }
    const fs::path work = fs::path(argc > 1 ? argv[1] : ".") / "movie_forms";
    const bool all = argc > 2 && std::strcmp(argv[2], "--all") == 0;
    const char *x1_env = std::getenv("ZOHAR_TEST_X1_DIR");
    const char *x2_env = std::getenv("ZOHAR_TEST_X2_DIR");
    const char *x3_env = std::getenv("ZOHAR_TEST_X3_DIR");
    const std::string x1_dir = x1_env ? x1_env : ZOHAR_X1_DATA_DIR, x2_dir = x2_env ? x2_env : ZOHAR_X2_DATA_DIR,
                      x3_dir = x3_env ? x3_env : ZOHAR_X3_DATA_DIR;
    const std::vector<std::string> x1_packs = {x1_dir + "/main.zpk"};
    const std::vector<std::string> x2_packs = {x2_dir + "/main.zpk", x2_dir + "/disc1.zpk", x2_dir + "/disc2.zpk"};
    const std::vector<std::string> x3_packs = {x3_dir + "/main.zpk", x3_dir + "/disc1.zpk", x3_dir + "/disc2.zpk"};
    const bool have_x1 = fs::exists(x1_packs[0]);
    const bool have_x2 = fs::exists(x2_packs[0]) && fs::exists(x2_packs[1]);
    const bool have_x3 = fs::exists(x3_packs[0]);
    if (!have_x1 && !have_x2 && !have_x3) {
        std::printf("no converted packs of any game: skipped\n");
        return 77;
    }
    fs::remove_all(work);

    /* Episode I: a cutscene and a picture stream. */
    if (have_x1) {
        ZfsSystem *files = mount(x1_packs);
        Forms cutscene;
        ZTEST_CHECK(export_movie(x1_game_modding, files, "data\\movie\\mpeg2\\1004_1.pss", cutscene));
        /* The same movie gives the same file, and the import takes it as a movie the program plays. */
        Forms again;
        ZTEST_CHECK(export_movie(x1_game_modding, files, "data\\movie\\mpeg2\\1004_1.pss", again));
        ZTEST_CHECK(again.movie == cutscene.movie);
        {
            std::vector<uint8_t> original;
            read_file(files, "data\\movie\\mpeg2\\1004_1.pss", original);
            const ZGameFormFile form = {ZV_MOVIE_FORM, cutscene.movie.data(), cutscene.movie.size()};
            /* The start of the file only: its header without a picture. */
            const ZGameFormFile broken = {ZV_MOVIE_FORM, cutscene.movie.data(), 300};
            char error[256] = "";
            const auto no_replace = [](void *, const void *, size_t) {};
            ZTEST_CHECK_EQ(x1_game_modding.import_forms(files, "data\\movie\\mpeg2\\1004_1.pss", original.data(),
                                                        original.size(), &form, 1, no_replace, nullptr, nullptr, error,
                                                        sizeof(error)),
                           Z_OK);
            ZTEST_CHECK(x1_game_modding.import_forms(files, "data\\movie\\mpeg2\\1004_1.pss", original.data(),
                                                     original.size(), &broken, 1, no_replace, nullptr, nullptr, error,
                                                     sizeof(error)) < 0);
        }
        write_manifest(work / "x1_mod", "movie-x1", "x1");
        write_bytes(mod_path(work / "x1_mod", "data\\movie\\mpeg2\\1004_1.pss"), cutscene.movie);
        const std::vector<std::string> paths = movie_paths(x1_packs);
        for (const std::string &path : paths) {
            std::vector<uint8_t> head;
            if (read_file(files, path, head) && head.size() > 4 && std::memcmp(head.data(), "ipum", 4) == 0) {
                Forms stream;
                ZTEST_CHECK(export_movie(x1_game_modding, files, path, stream));
                std::printf("x1: %s and %s exported\n", "data\\movie\\mpeg2\\1004_1.pss", path.c_str());
                break;
            }
        }
        /* 1920 x 1080 at 60 a second in place of the cutscene. */
        write_manifest(work / "x1_mod60", "movie-x1-60", "x1");
        write_bytes(mod_path(work / "x1_mod60", "data\\movie\\mpeg2\\1004_1.pss"), big_movie());
        zfs_destroy(files);
    }

    /* Episode II: a story movie and an event movie. */
    if (have_x2) {
        ZfsSystem *files = mount(x2_packs);
        Forms story;
        ZTEST_CHECK(export_movie(x2_game_modding, files, "movie\\s020100.sfd", story));
        write_manifest(work / "x2_mod", "movie-x2", "x2");
        write_bytes(mod_path(work / "x2_mod", "movie\\s020100.sfd"), story.movie);
        for (const std::string &path : movie_paths(x2_packs)) {
            std::vector<uint8_t> head;
            if (read_file(files, path, head) && head.size() > 4 && std::memcmp(head.data(), "ipum", 4) == 0) {
                Forms event;
                ZTEST_CHECK(export_movie(x2_game_modding, files, path, event));
                std::printf("x2: %s and %s exported\n", "movie\\s020100.sfd", path.c_str());
                break;
            }
        }
        write_manifest(work / "x2_mod60", "movie-x2-60", "x2");
        write_bytes(mod_path(work / "x2_mod60", "movie\\s020100.sfd"), big_movie());
        zfs_destroy(files);
    }

    /* Episode III: a title background movie and, when disc 1 is there, a story movie. */
    if (have_x3) {
        ZfsSystem *files = mount(x3_packs);
        Forms titlebg;
        ZTEST_CHECK(export_movie(x3_game_modding, files, "mov\\titlebg1.sfd", titlebg));
        Forms again;
        ZTEST_CHECK(export_movie(x3_game_modding, files, "mov\\titlebg1.sfd", again));
        ZTEST_CHECK(again.movie == titlebg.movie);
        {
            std::vector<uint8_t> original;
            read_file(files, "mov\\titlebg1.sfd", original);
            const ZGameFormFile form = {ZV_MOVIE_FORM, titlebg.movie.data(), titlebg.movie.size()};
            const ZGameFormFile broken = {ZV_MOVIE_FORM, titlebg.movie.data(), 300};
            char error[256] = "";
            const auto no_replace = [](void *, const void *, size_t) {};
            ZTEST_CHECK_EQ(x3_game_modding.import_forms(files, "mov\\titlebg1.sfd", original.data(), original.size(),
                                                        &form, 1, no_replace, nullptr, nullptr, error, sizeof(error)),
                           Z_OK);
            ZTEST_CHECK(x3_game_modding.import_forms(files, "mov\\titlebg1.sfd", original.data(), original.size(),
                                                     &broken, 1, no_replace, nullptr, nullptr, error,
                                                     sizeof(error)) < 0);
        }
        write_manifest(work / "x3_mod", "movie-x3", "x3");
        write_bytes(mod_path(work / "x3_mod", "mov\\titlebg1.sfd"), titlebg.movie);
        write_manifest(work / "x3_mod60", "movie-x3-60", "x3");
        write_bytes(mod_path(work / "x3_mod60", "mov\\titlebg1.sfd"), big_movie());
        if (fs::exists(x3_packs[1])) {
            Forms story;
            ZTEST_CHECK(export_movie(x3_game_modding, files, "mov\\s110200.sfd", story));
            std::printf("x3: %s and %s exported\n", "mov\\titlebg1.sfd", "mov\\s110200.sfd");
        } else {
            std::printf("x3: %s exported\n", "mov\\titlebg1.sfd");
        }
        zfs_destroy(files);
    }

    if (all) {
        if (have_x1)
            export_all("x1", x1_game_modding, x1_packs);
        if (have_x2)
            export_all("x2", x2_game_modding, x2_packs);
        if (have_x3)
            export_all("x3", x3_game_modding, x3_packs);
    }
    ZTEST_END();
}
