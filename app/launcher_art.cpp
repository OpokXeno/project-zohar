#include "launcher_art.h"

#include "ui_art.h"

#include "zohar/zlog.h"
#include "zohar/zp.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <map>
#include <mutex>
#include <fstream>
#include <sstream>
#include <string>
#include <system_error>
#include <vector>

namespace fs = std::filesystem;

namespace {

/* Episode I. The frame counts from the start of a run that opens the scene; at it no one speaks, so
 * no text box shows. The first: the Zohar in the giant Gnosis (ev2540), the party on the walkway
 * below it. Then a man at a desk of screens (ev1990), KOS-MOS asleep in her pod (ev2110), a bridge
 * under a green ring and a hall of capsules (ev2490), a red ship with a gold cross (ev2620). */
const ArtRecipe kRecipes[] = {
    {"x1", 1, "ev2540", 646, "pos=0.0114,0.9785,17.0880 yaw=0.7303 pitch=21.1305 fov=67.5 roll=0", 0.20f, 1.15f,
     true, false},
    {"x1", 1, "ev1990", 354, "pos=0.0629,1.2584,0.0624 yaw=45.2348 pitch=-3.2733 fov=32.5 roll=0", 0.20f, 1.15f,
     true, false},
    {"x1", 1, "ev2110", 520, "pos=0.5491,1.7504,-0.2186 yaw=133.3884 pitch=-21.8262 fov=31.2 roll=0", 0.20f, 1.45f,
     true, false},
    {"x1", 1, "ev2490", 129, "pos=-4.78,-0.7856,-6.2667 yaw=-144.92 pitch=6.8724 fov=42.8 roll=4.48", 0.20f, 1.45f,
     true, false},
    {"x1", 1, "ev2490", 210, "pos=-29.9346,6.2313,-0.2489 yaw=-90.0763 pitch=-1.1843 fov=60.2 roll=0", 0.20f, 1.15f,
     true, false},
    {"x1", 1, "ev2620", 118, "pos=-10.59,-4.41,1.41 yaw=-36.5 pitch=6.5 fov=55 roll=12", 0.20f, 1.30f, true, false},
    /* Episode II: places whose cut scene starts when they are entered (scene= of x2_boot.h). The
     * first: a ship before a ring in space (8051). Then a cathedral's altar (8031), a blue sphere in
     * a round room (8034), KOS-MOS in her pod (8047), a pilot's seat under screens (8048), three
     * mechs in a hangar (8049). */
    {"x2", 2, "8051", 80, "pos=-7.5420,6.1433,4.0483 yaw=336.5857 pitch=-18.3522 fov=47.4481 roll=4.0286", 0.20f,
     1.35f, true, false},
    {"x2", 1, "8031", 2403, "pos=-0.0129,1.2841,2.0758 yaw=0.2807 pitch=12.2830 fov=45.2100 roll=0", 0.20f, 1.20f,
     true, false},
    {"x2", 1, "8034", 805, "pos=1.8943,2.2782,18.8019 yaw=34.1610 pitch=-17.7075 fov=39.8385 roll=0", 0.20f, 1.45f,
     true, false},
    {"x2", 2, "8047", 641, "pos=9.0931,1.0401,0.7257 yaw=-0.5673 pitch=-2.8791 fov=37.3385 roll=0", 0.20f, 1.20f,
     true, false},
    {"x2", 2, "8048", 425, "pos=6.7096,-0.3329,-1.3872 yaw=106.5946 pitch=1.4664 fov=25.9195 roll=0", 0.20f, 1.15f,
     true, false},
    {"x2", 2, "8049", 255, "pos=-32.9209,1.8677,-12.6723 yaw=-117.6675 pitch=12.6384 fov=47.7480 roll=11.6783",
     0.20f, 1.45f, true, false},
    /* Episode III: the places of cut scenes (R), drawn without their bars. The first: a station above
     * the clouds (7085). Then KOS-MOS before a white mech (7055), a mech over a jungle (7036), a dark
     * mech under a flying figure (7405), a man with a sword (7435), a face before screens (7270). */
    {"x3", 1, "7085", 230, "pos=-0.1727,1.4671,7.0654 yaw=1.4020 pitch=-18.6619 fov=61.9806 roll=-0.8519", 0.20f,
     1.20f, true, true},
    {"x3", 1, "7055", 1788, "pos=38.2677,-43.5637,-380.2609 yaw=-157.6574 pitch=15.5809 fov=37.8903 roll=5.0071",
     0.20f, 1.50f, true, true},
    {"x3", 1, "7036", 766, "pos=-0.3836,1.6087,16.0710 yaw=-14.2305 pitch=26.4624 fov=67.4344 roll=0.0748", 0.20f,
     1.20f, true, true},
    {"x3", 2, "7405", 473, "pos=42.9545,2.4483,-148.8668 yaw=-161.5939 pitch=20.3971 fov=24.6451 roll=0.0021", 0.20f,
     1.45f, true, true},
    {"x3", 2, "7435", 2344, "pos=4.2251,7.1596,-16.1215 yaw=-2.6053 pitch=2.6379 fov=51.3313 roll=-0.5837", 0.20f,
     1.20f, true, true},
    {"x3", 1, "7270", 964, "pos=-0.9261,1.4357,0.2758 yaw=77.5786 pitch=6.9939 fov=27.0229 roll=-1.0407", 0.20f,
     1.15f, true, true},
};

/* The games whose event text the picture must not show: the subtitles of their cut scenes are off. */
const char *subtitles_off(const char *game) {
    if (!std::strcmp(game, "x2"))
        return "game.x2.system.subtitles=false";
    if (!std::strcmp(game, "x3"))
        return "game.x3.system.subtitles=false";
    return nullptr;
}

/* Full-quality picture preset safe for every GPU (including integrated graphics): per-pixel light,
 * dynamic shadows, AO, glow, bounce light, reflections and SMAA at 1080p 32:9 (3840x1080, well under
 * every GPU's texture limit and VRAM budget). The middle 16:9 part is the shot as chosen and the sides
 * fill wider windows. */
const char *const kBest[] = {
    "video.resolution=1080p", "video.aspect=32:9",       "video.vertex_stage=fast", "video.lighting=pixel",
    "video.mipmaps=scenery",  "video.anisotropy=16x",    "video.shadows=dynamic",   "video.shadow_quality=high",
    "video.dither=true",      "video.occlusion=true",    "video.glow=true",         "video.bounce_light=true",
    "video.reflections=true", "video.antialiasing=smaa", "video.antialiasing_level=8x", "audio.volume.master=0",
};
/* Fallback if a graphics driver cannot run all post-processing passes together. */
const char *const kLighter[] = {
    "video.resolution=1080p", "video.aspect=32:9",       "video.vertex_stage=fast", "video.lighting=pixel",
    "video.anisotropy=8x",    "video.antialiasing=smaa", "audio.volume.master=0",
};

/* How long a run may take before it is given up. */
const uint64_t kTimeLimitNs = 240ull * 1000000000ull;
const double kExpectedSeconds = 3.0;

fs::path to_path(const std::string &text) {
    return fs::path(std::u8string(text.begin(), text.end()));
}

std::string from_path(const fs::path &path) {
    const std::u8string text = path.u8string();
    return std::string(text.begin(), text.end());
}

/* What the picture is drawn from: the recipe and the settings of the first try. A picture with
 * another note is drawn again. */
std::string recipe_note(const ArtRecipe &r) {
    std::string text = std::string("recipe 2 ") + r.game + " " + r.scene + " " + std::to_string(r.frame) + " " +
                       r.camera;
    for (const char *setting : kBest)
        text += std::string(" ") + setting;
    if (r.no_bars)
        text += " no_bars";
    if (const char *off = subtitles_off(r.game))
        text += std::string(" ") + off;
    uint64_t hash = 1469598103934665603ull;
    for (const char c : text)
        hash = (hash ^ static_cast<unsigned char>(c)) * 1099511628211ull;
    char line[32];
    std::snprintf(line, sizeof(line), "%016llx", static_cast<unsigned long long>(hash));
    return line;
}

std::string file_name(int index, const char *extension) {
    return index == 0 ? std::string("launcher-art.") + extension
                      : "launcher-art-" + std::to_string(index + 1) + "." + extension;
}

std::string note_path(const std::string &folder, int index) {
    return from_path(to_path(folder) / file_name(index, "txt"));
}

std::string work_folder(const std::string &folder) {
    return from_path(to_path(folder) / "launcher-art-work");
}

struct Shot {
    int index = 0;
    const ArtRecipe *recipe = nullptr;
    std::string temp_picture;
};

/* One hidden run of the program capturing one or more frames of the same scene. */
ArtOutcome run_batch(const std::vector<Shot> &shots, const std::string &folder, const std::string &pack,
                     const char *const *settings, size_t setting_count, const std::function<bool()> &stop,
                     const std::function<void(float)> &progress, bool skip_early_render, bool background, int log) {
    const ArtRecipe &first = *shots.front().recipe;
    const ArtRecipe &last = *shots.back().recipe;
    std::vector<std::string> strings = {"--game",       first.game,   "--data-dir", work_folder(folder),
                                        "--pack",       pack,         "--hidden",   "--step",
                                        "--no-input",   "--frames",   std::to_string(last.frame + 1),
                                        "--game-arg",   std::string("scene=") + first.scene};
    /* Skip GPU drawing until 6 frames before the first captured frame so simulation advances at pure
     * CPU speed while still uploading textures and warming up all buffers for the capture frames. */
    if (skip_early_render && first.frame > 6) {
        strings.push_back("--skip-render-until");
        strings.push_back(std::to_string(first.frame - 6));
    }
    for (size_t i = 0; i < setting_count; i++) {
        strings.push_back("--set");
        strings.push_back(settings[i]);
    }
    if (const char *off = subtitles_off(first.game)) {
        strings.push_back("--set");
        strings.push_back(off);
    }
    /* Turn freecam on well before the first frame and place the camera for each shot in order. */
    strings.push_back("--debug-action");
    strings.push_back("@" + std::to_string(std::max(0, first.frame - 46)) + " freecam.on");
    if (first.no_bars) {
        strings.push_back("--debug-action");
        strings.push_back("@" + std::to_string(std::max(0, first.frame - 44)) + " freecam.no_bars on=1");
    }
    for (size_t i = 0; i < shots.size(); i++) {
        const int target = shots[i].recipe->frame;
        const int earliest = i == 0 ? 0 : shots[i - 1].recipe->frame + 1;
        const int at = std::max(earliest, target - 45);
        strings.push_back("--debug-action");
        strings.push_back("@" + std::to_string(at) + " freecam.set " + shots[i].recipe->camera);
    }
    if (shots.size() == 1) {
        strings.push_back("--capture");
        strings.push_back(shots[0].temp_picture);
        strings.push_back("--capture-frame");
        strings.push_back(std::to_string(first.frame));
    } else {
        strings.push_back("--capture");
        strings.push_back(from_path(to_path(work_folder(folder)) / "picture-%d.png"));
        std::string list;
        for (size_t i = 0; i < shots.size(); i++)
            list += (i ? "," : "") + std::to_string(shots[i].recipe->frame);
        strings.push_back("--capture-frames");
        strings.push_back(list);
    }
    std::vector<const char *> argv;
    for (const std::string &s : strings)
        argv.push_back(s.c_str());
    argv.push_back(nullptr);

    ZpProcess *process = zp_spawn_self_start(argv.data());
    if (!process) {
        zlog_write(log, ZLOG_WARN, "artwork: the program could not be started again");
        return ArtOutcome::Failed;
    }
    if (background)
        zp_process_lower(process);
    const uint64_t start = zp_time_ns();
    int exit_code = -1;
    ArtOutcome outcome = ArtOutcome::Failed;
    for (;;) {
        if (zp_process_finished(process, &exit_code)) {
            bool all_ok = exit_code == 0;
            for (const Shot &shot : shots) {
                std::error_code ec;
                if (fs::file_size(to_path(shot.temp_picture), ec) == 0 || ec)
                    all_ok = false;
            }
            outcome = all_ok ? ArtOutcome::Done : ArtOutcome::Failed;
            if (outcome == ArtOutcome::Failed)
                zlog_write(log, ZLOG_WARN, "artwork: the hidden run ended with %d and missing picture", exit_code);
            break;
        }
        const uint64_t now = zp_time_ns();
        if ((stop && stop()) || now - start > kTimeLimitNs) {
            const bool stopped = stop && stop();
            if (!stopped)
                zlog_write(log, ZLOG_WARN, "artwork: the hidden run took too long and was ended");
            zp_process_kill(process);
            /* Reap the killed child so POSIX does not leak a zombie and Windows releases open file
             * handles before we delete the temporary work folder or game packs. */
            const uint64_t kill_start = zp_time_ns();
            while (!zp_process_finished(process, &exit_code) && zp_time_ns() - kill_start < 2000000000ull)
                zp_sleep_until_ns(zp_time_ns() + 10000000ull);
            outcome = stopped ? ArtOutcome::Stopped : ArtOutcome::Failed;
            break;
        }
        if (progress)
            progress(static_cast<float>(
                std::min(0.95, static_cast<double>(now - start) / 1e9 / (kExpectedSeconds * shots.size()))));
        zp_sleep_until_ns(zp_time_ns() + 100000000ull);
    }
    zp_process_free(process);
    return outcome;
}

} // namespace

int art_count(const ZGameModule *game) {
    int count = 0;
    for (const ArtRecipe &r : kRecipes)
        count += game && std::strcmp(game->id, r.game) == 0;
    return count;
}

const ArtRecipe *art_recipe(const ZGameModule *game, int index) {
    for (const ArtRecipe &r : kRecipes)
        if (game && std::strcmp(game->id, r.game) == 0 && index-- == 0)
            return &r;
    return nullptr;
}

std::string art_picture_path(const std::string &folder, int index) {
    return from_path(to_path(folder) / file_name(index, "png"));
}

bool art_current(const ZGameModule *game, const std::string &folder, int index) {
    const ArtRecipe *r = art_recipe(game, index);
    std::error_code ec;
    if (!r || !fs::exists(to_path(art_picture_path(folder, index)), ec))
        return false;
    std::ifstream file(to_path(note_path(folder, index)));
    std::string line;
    std::getline(file, line);
    return line == recipe_note(*r);
}

int art_shown(const ZGameModule *game, const std::string &folder) {
    static std::mutex mutex;
    static std::map<std::string, int> chosen;
    std::lock_guard<std::mutex> lock(mutex);
    auto it = chosen.find(folder);
    if (it != chosen.end() && it->second >= 0 && art_current(game, folder, it->second))
        return it->second;
    const fs::path last_path = to_path(folder) / "launcher-art-last.txt";
    int last = -1;
    {
        std::ifstream file(last_path);
        file >> last;
    }
    std::vector<int> drawn;
    for (int i = 0; i < art_count(game); i++)
        if (art_current(game, folder, i))
            drawn.push_back(i);
    int pick = -1;
    if (drawn.size() == 1) {
        pick = drawn[0];
    } else if (drawn.size() > 1) {
        drawn.erase(std::remove(drawn.begin(), drawn.end(), last), drawn.end());
        pick = drawn[static_cast<size_t>(zp_time_ns() / 1000ull % drawn.size())];
    }
    chosen[folder] = pick;
    if (pick >= 0 && pick != last) {
        std::ofstream file(last_path, std::ios::binary);
        file << pick << "\n";
    }
    return pick;
}

void art_remove(const std::string &folder) {
    std::error_code ec;
    for (int i = 0; i < 16; i++) {
        fs::remove(to_path(art_picture_path(folder, i)), ec);
        fs::remove(to_path(note_path(folder, i)), ec);
        fs::remove(to_path(folder) / file_name(i, "bc7"), ec);
    }
    fs::remove(to_path(folder) / "launcher-art-last.txt", ec);
    fs::remove_all(to_path(work_folder(folder)), ec);
}

ArtOutcome art_draw_batch(const ZGameModule *game, const std::string &folder, const std::string &pack,
                          const std::vector<int> &indices, bool background, const std::function<bool()> &stop,
                          const std::function<void(float)> &progress, int log, std::string *error) {
    std::vector<Shot> shots;
    for (int index : indices) {
        const ArtRecipe *r = art_recipe(game, index);
        if (!r)
            return ArtOutcome::Failed;
        shots.push_back({index, r, ""});
    }
    if (shots.empty())
        return ArtOutcome::Failed;
    std::sort(shots.begin(), shots.end(), [](const Shot &a, const Shot &b) { return a.recipe->frame < b.recipe->frame; });
    std::error_code ec;
    fs::remove_all(to_path(work_folder(folder)), ec);
    fs::create_directories(to_path(work_folder(folder)), ec);
    for (Shot &shot : shots) {
        fs::remove(to_path(art_picture_path(folder, shot.index)), ec);
        fs::remove(to_path(note_path(folder, shot.index)), ec);
        shot.temp_picture =
            from_path(to_path(work_folder(folder)) /
                      (shots.size() == 1 ? std::string("picture.png")
                                         : "picture-" + std::to_string(shot.recipe->frame) + ".png"));
    }
    const uint64_t start = zp_time_ns();
    if (shots.size() == 1)
        zlog_write(log, ZLOG_INFO, "artwork: drawing %s picture %d at frame %d of %s", game->id, shots[0].index + 1,
                   shots[0].recipe->frame, shots[0].recipe->scene);
    else
        zlog_write(log, ZLOG_INFO, "artwork: drawing %zu pictures of %s in scene %s", shots.size(), game->id,
                   shots[0].recipe->scene);
    const size_t best = sizeof(kBest) / sizeof(kBest[0]), lighter = sizeof(kLighter) / sizeof(kLighter[0]);
    const bool skip_early = shots[0].recipe->quick;
    ArtOutcome outcome = run_batch(shots, folder, pack, kBest, best, stop, progress, skip_early, background, log);
    if (outcome == ArtOutcome::Failed) {
        zlog_write(log, ZLOG_INFO, "artwork: trying again with lighter settings");
        outcome = run_batch(shots, folder, pack, kLighter, lighter, stop, progress, skip_early, background, log);
    }
    if (outcome == ArtOutcome::Done) {
        for (const Shot &shot : shots) {
            ec.clear();
            const std::string target = art_picture_path(folder, shot.index);
            fs::rename(to_path(shot.temp_picture), to_path(target), ec);
            if (ec) {
                outcome = ArtOutcome::Failed;
                if (error)
                    *error = "the picture could not be written";
                break;
            }
            if (!ui_art_compress(target))
                zlog_write(log, ZLOG_WARN, "artwork: the compressed copy could not be written");
        }
        if (outcome == ArtOutcome::Done) {
            for (const Shot &shot : shots) {
                std::ofstream note(to_path(note_path(folder, shot.index)), std::ios::binary);
                note << recipe_note(*shot.recipe) << "\n";
                note.close();
                if (!note) {
                    outcome = ArtOutcome::Failed;
                    if (error)
                        *error = "the picture could not be written";
                }
            }
        }
    }
    fs::remove_all(to_path(work_folder(folder)), ec);
    if (outcome != ArtOutcome::Done) {
        for (const Shot &shot : shots) {
            const std::string png = art_picture_path(folder, shot.index);
            fs::remove(to_path(png), ec);
            fs::remove(to_path(note_path(folder, shot.index)), ec);
            const size_t dot = png.rfind('.');
            const std::string bc7 = (dot == std::string::npos ? png : png.substr(0, dot)) + ".bc7";
            fs::remove(to_path(bc7), ec);
            fs::remove(to_path(bc7 + ".part"), ec);
        }
    }
    zlog_write(log, outcome == ArtOutcome::Done ? ZLOG_INFO : ZLOG_WARN, "artwork: %s after %.1f s",
               outcome == ArtOutcome::Done ? "drawn" : outcome == ArtOutcome::Stopped ? "stopped" : "not drawn",
               static_cast<double>(zp_time_ns() - start) / 1e9);
    return outcome;
}

ArtOutcome art_draw(const ZGameModule *game, const std::string &folder, const std::string &pack, int index,
                    bool background, const std::function<bool()> &stop, const std::function<void(float)> &progress,
                    int log, std::string *error) {
    return art_draw_batch(game, folder, pack, {index}, background, stop, progress, log, error);
}
