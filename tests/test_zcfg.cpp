#include "zohar/zcfg.h"
#include "zohar/zlog.h"
#include "ztest.h"

#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

static int changes = 0;
static void on_change(void *) {
    changes++;
}

static std::string read_file(const char *path) {
    std::ifstream in(path, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

/* The lines of the channel that user points to (the cfg channel): information in notes, and the lines of every other
 * level, warnings and errors, in warnings. */
static std::string warnings, notes;
static void cfg_sink(void *user, int channel, int level, const char *text) {
    if (channel == *static_cast<const int *>(user))
        (level == ZLOG_INFO ? notes : warnings) += std::string(text) + "\n";
}

static const char *const kModes[] = {"windowed", "borderless", "exclusive"};

static ZcfgRegistry *make_registry() {
    ZcfgRegistry *r = zcfg_registry_create();
    ZcfgMeta restart = {"opt.scale", ZCFG_APPLY_RESTART};
    zcfg_register_bool(r, "video.vsync", true, nullptr);
    zcfg_register_int(r, "video.scale", 2, 1, 8, &restart);
    zcfg_register_enum(r, "video.mode", 0, kModes, 3, nullptr);
    zcfg_register_string(r, "paths.pack", "", nullptr);
    zcfg_register_float(r, "audio.volume", 1.0f, 0.0f, 1.0f, nullptr);
    return r;
}

int main(int argc, char **argv) {
    std::string path = std::string(argc > 1 ? argv[1] : ".") + "/test_zcfg.toml";
    ZcfgRegistry *r = make_registry();
    ZcfgOption *vsync = zcfg_find(r, "video.vsync");
    ZcfgOption *scale = zcfg_find(r, "video.scale");
    ZcfgOption *mode = zcfg_find(r, "video.mode");
    ZcfgOption *pack = zcfg_find(r, "paths.pack");
    ZcfgOption *volume = zcfg_find(r, "audio.volume");
    ZTEST_CHECK(vsync && scale && mode && pack && volume);
    ZTEST_CHECK(zcfg_find(r, "nope") == nullptr);
    ZTEST_CHECK_EQ(zcfg_count(r), 5);
    ZTEST_CHECK(zcfg_register_int(r, "video.scale", 2, 1, 8, nullptr) == scale);
    ZTEST_CHECK_EQ(zcfg_apply(scale), ZCFG_APPLY_RESTART);
    ZTEST_CHECK_STR(zcfg_description_key(scale), "opt.scale");

    /* Range checks leave the value alone. */
    zcfg_on_change(scale, on_change, nullptr);
    ZTEST_CHECK_EQ(zcfg_set_int(scale, 9), Z_ERROR_RANGE);
    ZTEST_CHECK_EQ(zcfg_get_int(scale), 2);
    ZTEST_CHECK_EQ(changes, 0);
    ZTEST_CHECK_EQ(zcfg_set_int(scale, 4), Z_OK);
    ZTEST_CHECK_EQ(zcfg_set_int(scale, 4), Z_OK); /* same value, no callback */
    ZTEST_CHECK_EQ(changes, 1);
    ZTEST_CHECK_EQ(zcfg_set_float(volume, 1.5f), Z_ERROR_RANGE);
    ZTEST_CHECK_EQ(zcfg_set_int(mode, 3), Z_ERROR_RANGE);
    ZTEST_CHECK_EQ(zcfg_set_from_text(mode, "exclusive"), Z_OK);
    ZTEST_CHECK_EQ(zcfg_get_int(mode), 2);
    ZTEST_CHECK_EQ(zcfg_set_from_text(mode, "bogus"), Z_ERROR_FORMAT);
    ZTEST_CHECK_EQ(zcfg_set_string(pack, "C:\\games\\\"x\"\n"), Z_OK);
    ZTEST_CHECK_EQ(zcfg_set_float(volume, 0.25f), Z_OK);

    /* Defaults are never written: vsync is absent from the file. */
    ZTEST_CHECK_EQ(zcfg_save(r, path.c_str()), Z_OK);
    std::string text = read_file(path.c_str());
    ZTEST_CHECK(text.find("video.vsync") == std::string::npos);
    ZTEST_CHECK(text.find("video.scale = 4") != std::string::npos);
    ZTEST_CHECK(text.find("video.mode = \"exclusive\"") != std::string::npos);

    /* Round trip into a fresh registry. */
    ZcfgRegistry *r2 = make_registry();
    ZTEST_CHECK_EQ(zcfg_load(r2, path.c_str()), Z_OK);
    ZTEST_CHECK_EQ(zcfg_get_int(zcfg_find(r2, "video.scale")), 4);
    ZTEST_CHECK_EQ(zcfg_get_int(zcfg_find(r2, "video.mode")), 2);
    ZTEST_CHECK(zcfg_get_bool(zcfg_find(r2, "video.vsync")));
    ZTEST_CHECK_STR(zcfg_get_string(zcfg_find(r2, "paths.pack")), "C:\\games\\\"x\"\n");
    ZTEST_CHECK(zcfg_get_float(zcfg_find(r2, "audio.volume")) == 0.25f);

    /* Everything back at default gives an empty file. */
    for (int i = 0; i < zcfg_count(r2); i++)
        zcfg_reset(zcfg_at(r2, i));
    ZTEST_CHECK_EQ(zcfg_save(r2, path.c_str()), Z_OK);
    ZTEST_CHECK_EQ(read_file(path.c_str()).size(), 0);

    /* Table form, unknown keys, wrong types and out-of-range values. */
    {
        std::ofstream out(path, std::ios::binary);
        out << "[video]\nscale = 99\nvsync = false\nunknown = 1\nmode = 5\n[audio]\nvolume = 0\n";
    }
    ZcfgRegistry *r3 = make_registry();
    ZTEST_CHECK_EQ(zcfg_load(r3, path.c_str()), Z_OK);
    ZTEST_CHECK_EQ(zcfg_get_int(zcfg_find(r3, "video.scale")), 2);
    ZTEST_CHECK(!zcfg_get_bool(zcfg_find(r3, "video.vsync")));
    ZTEST_CHECK_EQ(zcfg_get_int(zcfg_find(r3, "video.mode")), 0);
    ZTEST_CHECK(zcfg_get_float(zcfg_find(r3, "audio.volume")) == 0.0f);

    {
        std::ofstream out(path, std::ios::binary);
        out << "this is = = not toml\n";
    }
    ZTEST_CHECK_EQ(zcfg_load(r3, path.c_str()), Z_ERROR_FORMAT);
    std::remove(path.c_str());
    ZTEST_CHECK_EQ(zcfg_load(r3, path.c_str()), Z_ERROR_NOT_FOUND);

    /* Two programs with one file: each writes its own changes alone, and takes over the other's. */
    {
        std::ofstream out(path, std::ios::binary);
        out << "video.scale = 3\ngame.b.name = \"\"\ngame.b.level = 7\ngame.b.on = false\ngame.b.part = 0.5\nold.key = 1\n";
    }
    const char *const kept[] = {"game.", nullptr};
    ZcfgRegistry *a = make_registry(), *b = make_registry();
    ZTEST_CHECK_EQ(zcfg_load(a, path.c_str()), Z_OK);
    ZTEST_CHECK_EQ(zcfg_load(b, path.c_str()), Z_OK);
    zcfg_set_bool(zcfg_find(a, "video.vsync"), false);
    zcfg_reset(zcfg_find(a, "video.scale"));
    ZTEST_CHECK_EQ(zcfg_save_shared(a, path.c_str(), kept), Z_OK);
    zcfg_set_string(zcfg_find(b, "paths.pack"), "p");
    ZTEST_CHECK_EQ(zcfg_save_shared(b, path.c_str(), kept), Z_OK);
    text = read_file(path.c_str());
    for (const char *line : {"video.vsync = false\n", "paths.pack = \"p\"\n", "game.b.name = \"\"\n", "game.b.level = 7\n",
                             "game.b.on = false\n", "game.b.part = 0.5\n"})
        ZTEST_CHECK(text.find(line) != std::string::npos);
    ZTEST_CHECK(text.find("video.scale") == std::string::npos && text.find("old.key") == std::string::npos);
    ZTEST_CHECK_EQ(zcfg_get_int(zcfg_find(b, "video.scale")), 3); /* a running program is left alone */
    zcfg_set_string(zcfg_find(b, "paths.pack"), "q");
    ZTEST_CHECK_EQ(zcfg_refresh(b, path.c_str()), Z_OK);
    ZTEST_CHECK_EQ(zcfg_get_int(zcfg_find(b, "video.scale")), 2);
    ZTEST_CHECK(!zcfg_get_bool(zcfg_find(b, "video.vsync")));
    ZTEST_CHECK_STR(zcfg_get_string(zcfg_find(b, "paths.pack")), "q"); /* its own unsaved change */
    std::remove(path.c_str());
    ZTEST_CHECK_EQ(zcfg_refresh(b, path.c_str()), Z_ERROR_NOT_FOUND);
    ZTEST_CHECK_EQ(zcfg_save_shared(b, path.c_str(), kept), Z_OK);
    ZTEST_CHECK(read_file(path.c_str()).find("video.vsync = false") != std::string::npos);
    std::remove(path.c_str());
    zcfg_registry_destroy(a);
    zcfg_registry_destroy(b);

    /* Keys without an option that are no mistake. A retired key, even one that holds a table, draws a line of
     * information instead of a warning and is dropped by the next save even under kept, and a key owned elsewhere
     * draws no line and stays; any other unknown key is reported at each load and kept. */
    {
        std::ofstream out(path, std::ios::binary);
        out << "video.scale = 3\ngame.b.level = 7\ngame.bx.level = 1\n[game.a]\nold = 4\npos = { x = 3, y = -2 }\n"
               "typo = true\n";
    }
    int cfg_channel = zlog_channel("cfg"); /* looked up here: a sink runs under the log's lock */
    const int sink = zlog_add_sink(cfg_sink, &cfg_channel);
    for (int round = 0; round < 2; round++) {
        ZcfgRegistry *c = make_registry();
        zcfg_retire(c, "game.a.old");
        zcfg_retire(c, "game.a.pos");
        zcfg_owned_elsewhere(c, "game.b.");
        warnings.clear();
        notes.clear();
        ZTEST_CHECK_EQ(zcfg_load(c, path.c_str()), Z_OK);
        ZTEST_CHECK_EQ(zcfg_get_int(zcfg_find(c, "video.scale")), 3);
        ZTEST_CHECK(warnings.find("'game.a.typo'") != std::string::npos);
        ZTEST_CHECK(warnings.find("'game.bx.level'") != std::string::npos);        /* not under the prefix "game.b." */
        ZTEST_CHECK((warnings + notes).find("game.b.level") == std::string::npos); /* owned elsewhere: not a word */
        for (const char *retired : {"game.a.old", "game.a.pos"}) {
            ZTEST_CHECK(warnings.find(retired) == std::string::npos); /* nor about game.a.pos.x */
            /* gone after the first save */
            ZTEST_CHECK_EQ(notes.find(std::string("'") + retired + "'") != std::string::npos, round == 0);
        }
        zcfg_set_bool(zcfg_find(c, "video.vsync"), round == 1); /* a change, as the autosave writes after one */
        ZTEST_CHECK_EQ(zcfg_save_shared(c, path.c_str(), kept), Z_OK);
        text = read_file(path.c_str());
        for (const char *line :
             {"video.scale = 3\n", "game.b.level = 7\n", "game.bx.level = 1\n", "game.a.typo = true\n"})
            ZTEST_CHECK(text.find(line) != std::string::npos);
        for (const char *retired : {"game.a.old", "game.a.pos"})
            ZTEST_CHECK(text.find(retired) == std::string::npos);
        zcfg_registry_destroy(c);
    }
    zlog_remove_sink(sink);
    std::remove(path.c_str());

    zcfg_registry_destroy(r);
    zcfg_registry_destroy(r2);
    zcfg_registry_destroy(r3);
    ZTEST_END();
}
