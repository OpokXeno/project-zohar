/* The conversion of any game's disc through its converter (zgame.h, app/conversion.h), as the
 * launcher and zconv run it: which game and which disc a disc is, a disc of another game or of no
 * game, an unknown data set, a stop in the middle and a run that continues it, a second disc
 * converted beside the first, a conversion done again, and what of a game's data is in its
 * folder. The discs are small folders written by the test in the layouts of the two games. */
#include "conversion.h"
#include "synthetic_iso.h"
#include "x1_convert.h"
#include "x2_convert.h"
#include "zohar/zfs.h"
#include "ztest.h"

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {

void write_file(const std::filesystem::path &path, const std::vector<uint8_t> &data) {
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char *>(data.data()), static_cast<std::streamsize>(data.size()));
}

/* An archive group: its directory piece and one data piece. Episode I stores each name whole,
 * Episode II as a change of the name before it, here always the form that carries the whole
 * name (a count byte of zero, the name, a zero byte). */
struct Group {
    bool whole_names;
    std::vector<uint8_t> directory, data;
    uint32_t next_sector = 1;
    explicit Group(bool whole) : whole_names(whole) { directory.push_back(1); }
    void name(const char *text) {
        if (!whole_names)
            directory.push_back(0);
        directory.insert(directory.end(), text, text + std::strlen(text));
        if (!whole_names)
            directory.push_back(0);
    }
    size_t name_size(const char *text) const { return std::strlen(text) + (whole_names ? 0 : 2); }
    void folder(int up, const char *text) {
        directory.push_back(static_cast<uint8_t>(0x80 | (2 + name_size(text))));
        directory.push_back(static_cast<uint8_t>(up));
        name(text);
    }
    void add(const char *text, const std::vector<uint8_t> &stored) {
        directory.push_back(static_cast<uint8_t>(1 + name_size(text)));
        name(text);
        for (int i = 0; i < 3; i++)
            directory.push_back(static_cast<uint8_t>(next_sector >> (8 * i)));
        for (int i = 0; i < 4; i++)
            directory.push_back(static_cast<uint8_t>(stored.size() >> (8 * i)));
        size_t at = data.size();
        data.resize(at + (stored.size() + 2047) / 2048 * 2048, 0);
        std::memcpy(&data[at], stored.data(), stored.size());
        next_sector += static_cast<uint32_t>((stored.size() + 2047) / 2048);
    }
    void write(const std::filesystem::path &dir, int group) {
        directory.push_back(0);
        directory.resize(2048, 0);
        write_file(dir / ("ARCHIVE." + std::to_string(group) + "0"), directory);
        write_file(dir / ("ARCHIVE." + std::to_string(group) + "1"), data);
    }
};

void boot(const std::filesystem::path &dir, const char *boot_file) {
    std::filesystem::create_directories(dir);
    std::string cnf = std::string("BOOT2 = cdrom0:\\") + boot_file + ";1\r\n";
    write_file(dir / "SYSTEM.CNF", std::vector<uint8_t>(cnf.begin(), cnf.end()));
    write_file(dir / boot_file, synthetic_iso::pattern(4000, 9));
}

/* A disc of Episode I's layout: three groups. */
void episode1_disc(const std::filesystem::path &dir, const char *boot_file) {
    boot(dir, boot_file);
    Group g0(true), g1(true), g2(true);
    g0.add("font1.tex", synthetic_iso::pattern(9000, 1));
    g0.folder(0, "chr");
    g0.add("pc01.chr", synthetic_iso::pattern(7000, 2));
    g0.write(dir, 0);
    g1.folder(0, "sce");
    g1.add("ev01.evt", synthetic_iso::pattern(3000, 3));
    g1.write(dir, 1);
    g2.folder(0, "snd");
    g2.add("v.vds", synthetic_iso::pattern(5000, 4));
    g2.write(dir, 2);
}

/* A disc of Episode II's layout: the common group and one story group. */
void episode2_disc(const std::filesystem::path &dir, const char *boot_file, int story_group) {
    boot(dir, boot_file);
    Group common(false), story(false);
    common.add("font0.us", synthetic_iso::pattern(6000, 5));
    common.folder(0, "yajima");
    common.add("diskchg.jpg", synthetic_iso::pattern(8000, 6));
    common.add("synopsis.bin", synthetic_iso::pattern(12000, 7));
    common.write(dir, 0);
    story.folder(0, "map");
    story.add(story_group == 1 ? "cf7001.bin" : "cf8001.bin", synthetic_iso::pattern(20000, 8 + story_group));
    story.add("story.adx", synthetic_iso::pattern(30000, 10 + story_group));
    story.write(dir, story_group);
}

const ZGameDiscSpec kX1Discs[] = {{"disc 1", "SLUS_204.69", "SLUS-20469", 59940, nullptr}};
const ZGameDiscSpec kX2Discs[] = {{"disc 1", "SLUS_208.92", "SLUS-20892", 59940, "disc1.zpk"},
                                  {"disc 2", "SLUS_211.33", "SLUS-21133", 59940, "disc2.zpk"}};

ZGameModule module(const char *id, const ZGameDiscSpec *discs, int count, const ZGameConverter *converter) {
    ZGameModule m = {};
    m.id = id;
    m.label = id;
    m.discs = discs;
    m.disc_count = count;
    m.main_pack = "main.zpk";
    m.converter = converter;
    return m;
}

} // namespace

int main(int argc, char **argv) {
    std::filesystem::path dir = std::filesystem::path(argc > 1 ? argv[1] : ".") / "test_game_convert_work";
    std::filesystem::remove_all(dir);
    const std::vector<const ZGameConverter *> games = {&x1_game_converter, &x2_game_converter};
    const ZGameModule x1 = module("x1", kX1Discs, 1, &x1_game_converter);
    const ZGameModule x2 = module("x2", kX2Discs, 2, &x2_game_converter);

    episode1_disc(dir / "x1", "SLUS_204.69");
    episode2_disc(dir / "x2_disc1", "SLUS_208.92", 1);
    episode2_disc(dir / "x2_disc2", "SLUS_211.33", 2);
    episode2_disc(dir / "x2_mixed", "SLUS_208.92", 2); /* disc 1's boot program with disc 2's story */
    episode2_disc(dir / "other_game", "SLUS_999.99", 1);
    write_file(dir / "not_a_disc.iso", synthetic_iso::pattern(5000, 12));

    /* ---- Which game and which disc ---- */
    {
        DiscMatch m;
        match_disc((dir / "x1").string(), games, m);
        ZTEST_CHECK(m.disc != nullptr);
        ZTEST_CHECK_EQ(m.game, 0);
        ZTEST_CHECK_EQ(m.identity.disc, 0);
        ZTEST_CHECK_STR(m.identity.data_set, "SLUS-20469");
        ZTEST_CHECK(!m.identity.known && m.identity.difference[0] != 0); /* the test's hashes are not the disc's */
    }
    {
        DiscMatch m;
        match_disc((dir / "x2_disc2").string(), games, m);
        ZTEST_CHECK_EQ(m.game, 1);
        ZTEST_CHECK_EQ(m.identity.disc, 1);
        ZTEST_CHECK_STR(m.identity.data_set, "SLUS-21133");
        ZTEST_CHECK(!m.identity.known);
    }
    {
        /* The wrong story on a disc names the difference. */
        DiscMatch m;
        match_disc((dir / "x2_mixed").string(), games, m);
        ZTEST_CHECK_EQ(m.game, 1);
        ZTEST_CHECK_EQ(m.identity.disc, 0);
        ZTEST_CHECK(std::string(m.identity.difference).find("archive group 20") != std::string::npos);
    }
    {
        /* A disc of a game the program does not have, and a file that is not a disc. */
        DiscMatch m;
        match_disc((dir / "other_game").string(), games, m);
        ZTEST_CHECK(m.disc != nullptr);
        ZTEST_CHECK_EQ(m.game, -1);
        DiscMatch none;
        match_disc((dir / "not_a_disc.iso").string(), games, none);
        ZTEST_CHECK(none.disc == nullptr);
        ZTEST_CHECK_EQ(none.game, -1);
    }
    {
        /* Each converter refuses the other game's disc, whatever the caller allows. */
        DiscMatch m;
        match_disc((dir / "x1").string(), games, m);
        ZGameConvertJob job = {};
        std::string folder = (dir / "refused").string();
        job.folder = folder.c_str();
        job.allow_unknown_disc = true;
        ZTEST_CHECK_EQ(x2_game_converter.convert_disc(m.disc, &job), Z_ERROR_NOT_FOUND);
        DiscMatch other;
        match_disc((dir / "x2_disc1").string(), games, other);
        job = {};
        job.folder = folder.c_str();
        job.allow_unknown_disc = true;
        ZTEST_CHECK_EQ(x1_game_converter.convert_disc(other.disc, &job), Z_ERROR_NOT_FOUND);
        ZTEST_CHECK(!std::filesystem::exists(dir / "refused" / "main.zpk"));
    }

    /* ---- Episode II: an unknown data set, disc 2 first with a stop, then disc 1 ---- */
    const std::filesystem::path x2_folder = dir / "data" / "x2";
    std::filesystem::create_directories(x2_folder);
    {
        GameDataState state = game_data_state(&x2, x2_folder.string());
        ZTEST_CHECK(!state.main && !state.render && !state.any_disc() && !state.can_start());
        ZTEST_CHECK_EQ(state.discs.size(), 2);
    }
    {
        DiscMatch m;
        match_disc((dir / "x2_disc2").string(), games, m);
        ConvertControl control;
        ConvertResult result = convert_game_disc(m, &x2_game_converter, x2_folder.string(), control);
        ZTEST_CHECK(result.outcome == ConvertOutcome::UnknownDataSet);
        ZTEST_CHECK(!result.detail.empty());
        ZTEST_CHECK(!std::filesystem::exists(x2_folder / "main.zpk"));

        /* Stopped after a few files: nothing opens, and the next run continues. */
        control.allow_unknown_disc = true;
        int files = 0;
        control.progress = [&](const ZGameConvertProgress &p) { files += std::strcmp(p.stage, "convert") == 0; };
        control.stop_requested = [&]() { return files >= 2; };
        result = convert_game_disc(m, &x2_game_converter, x2_folder.string(), control);
        ZTEST_CHECK(result.outcome == ConvertOutcome::Stopped);
        ZTEST_CHECK(!std::filesystem::exists(x2_folder / "main.zpk") && !std::filesystem::exists(x2_folder / "disc2.zpk"));
        ZTEST_CHECK(!game_data_state(&x2, x2_folder.string()).main);

        control.stop_requested = nullptr;
        std::vector<std::string> stages;
        control.progress = [&](const ZGameConvertProgress &p) {
            if (stages.empty() || stages.back() != p.stage)
                stages.push_back(p.stage);
        };
        result = convert_game_disc(m, &x2_game_converter, x2_folder.string(), control);
        ZTEST_CHECK(result.outcome == ConvertOutcome::Ready);
        ZTEST_CHECK_EQ(result.files_resumed, 2);
        ZTEST_CHECK_EQ(result.packs.size(), 2); /* the common pack and disc 2's */
        ZTEST_CHECK(result.render_built);
        ZTEST_CHECK((stages == std::vector<std::string>{"convert", "verify", "render"}));

        GameDataState state = game_data_state(&x2, x2_folder.string());
        ZTEST_CHECK(state.main && state.render && state.render_current);
        ZTEST_CHECK(!state.discs[0] && state.discs[1]);
        ZTEST_CHECK(state.can_start() && state.any_disc() && !state.every_disc());
    }
    {
        /* Disc 1 beside it: the common pack is kept, and the render pack, built from it, stays. */
        DiscMatch m;
        match_disc((dir / "x2_disc1").string(), games, m);
        ZTEST_CHECK_EQ(m.identity.disc, 0);
        ConvertControl control;
        control.allow_unknown_disc = true;
        auto render_written = std::filesystem::last_write_time(x2_folder / "render.zpk");
        ConvertResult result = convert_game_disc(m, &x2_game_converter, x2_folder.string(), control);
        ZTEST_CHECK(result.outcome == ConvertOutcome::Ready);
        ZTEST_CHECK_EQ(result.packs.size(), 1);
        ZTEST_CHECK(result.packs.size() == 1 && result.packs[0] == (x2_folder / "disc1.zpk").string());
        ZTEST_CHECK(!result.render_built);
        ZTEST_CHECK(std::filesystem::last_write_time(x2_folder / "render.zpk") == render_written);
        GameDataState state = game_data_state(&x2, x2_folder.string());
        ZTEST_CHECK(state.every_disc() && state.can_start());

        /* The same disc again: its pack is written again, the rest stays. */
        result = convert_game_disc(m, &x2_game_converter, x2_folder.string(), control);
        ZTEST_CHECK(result.outcome == ConvertOutcome::Ready);
        ZTEST_CHECK_EQ(result.packs.size(), 1);
        ZTEST_CHECK(!result.render_built);
        ZTEST_CHECK(game_data_state(&x2, x2_folder.string()).can_start());

        /* The files of the two halves of the story are in the packs of their discs. */
        ZfsSystem *fs = zfs_create(1);
        ZTEST_CHECK_EQ(zfs_mount_pack(fs, (x2_folder / "disc1.zpk").string().c_str(), 0, nullptr), Z_OK);
        ZTEST_CHECK_EQ(zfs_mount_pack(fs, (x2_folder / "disc2.zpk").string().c_str(), 0, nullptr), Z_OK);
        zfs_set_disc(fs, 1);
        ZfsFile *f = zfs_open(fs, "map\\cf7001.bin");
        ZTEST_CHECK(f != nullptr);
        zfs_close(f);
        zfs_set_disc(fs, 2);
        f = zfs_open(fs, "map\\cf8001.bin");
        ZTEST_CHECK(f != nullptr);
        zfs_close(f);
        zfs_destroy(fs);
    }
    {
        /* A render pack stopped in its build leaves none, and the game cannot start until it is
         * built again. A render pack of other data is not current. */
        ConvertControl control;
        control.stop_requested = []() { return true; };
        ConvertResult result = build_game_render_pack(&x2_game_converter, x2_folder.string(), control);
        ZTEST_CHECK(result.outcome == ConvertOutcome::RenderStopped);
        ZTEST_CHECK(!std::filesystem::exists(x2_folder / "render.zpk"));
        GameDataState state = game_data_state(&x2, x2_folder.string());
        ZTEST_CHECK(state.main && state.every_disc() && !state.render && !state.can_start());
        control.stop_requested = nullptr;
        result = build_game_render_pack(&x2_game_converter, x2_folder.string(), control);
        ZTEST_CHECK(result.outcome == ConvertOutcome::Ready && result.render_built);
        ZTEST_CHECK(game_data_state(&x2, x2_folder.string()).can_start());
    }

    /* ---- Episode I: one disc, stopped and continued ---- */
    const std::filesystem::path x1_folder = dir / "data" / "x1";
    std::filesystem::create_directories(x1_folder);
    {
        DiscMatch m;
        match_disc((dir / "x1").string(), games, m);
        ConvertControl control;
        control.allow_unknown_disc = true;
        int files = 0;
        control.progress = [&](const ZGameConvertProgress &p) { files += std::strcmp(p.stage, "convert") == 0; };
        control.stop_requested = [&]() { return files >= 3; };
        ConvertResult result = convert_game_disc(m, &x1_game_converter, x1_folder.string(), control);
        ZTEST_CHECK(result.outcome == ConvertOutcome::Stopped);
        ZTEST_CHECK(!game_data_state(&x1, x1_folder.string()).main);
        control.stop_requested = nullptr;
        result = convert_game_disc(m, &x1_game_converter, x1_folder.string(), control);
        ZTEST_CHECK(result.outcome == ConvertOutcome::Ready);
        ZTEST_CHECK_EQ(result.files_resumed, 3);
        ZTEST_CHECK_EQ(result.packs.size(), 1);
        ZTEST_CHECK(result.render_built);
        GameDataState state = game_data_state(&x1, x1_folder.string());
        ZTEST_CHECK(state.main && state.render_current && state.every_disc() && state.can_start());
        ZTEST_CHECK_EQ(state.entries, 5); /* four files and the manifest */

        /* Converted again: the main pack is written anew with the same identity, so the render
         * pack stays current. */
        result = convert_game_disc(m, &x1_game_converter, x1_folder.string(), control);
        ZTEST_CHECK(result.outcome == ConvertOutcome::Ready);
        ZTEST_CHECK(!result.render_built);
    }
    {
        /* Episode I's render pack in Episode II's folder was built from other data. */
        std::filesystem::copy_file(x1_folder / "render.zpk", x2_folder / "render.zpk",
                                   std::filesystem::copy_options::overwrite_existing);
        GameDataState state = game_data_state(&x2, x2_folder.string());
        ZTEST_CHECK(state.render && !state.render_current && !state.can_start());
    }

    /* ---- The check of a written pack ---- */
    {
        ConvertControl control;
        std::string error;
        ZTEST_CHECK_EQ(verify_pack((x2_folder / "disc1.zpk").string(), control, error), Z_OK);
        std::ifstream in(x2_folder / "disc1.zpk", std::ios::binary);
        std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        in.close();
        for (size_t i = 300; i < 340 && i < bytes.size(); i++)
            bytes[i] ^= 0xFF;
        write_file(dir / "damaged.zpk", bytes);
        ZTEST_CHECK(verify_pack((dir / "damaged.zpk").string(), control, error) != Z_OK);
        ZTEST_CHECK(!error.empty());
    }

    ZTEST_END();
}
