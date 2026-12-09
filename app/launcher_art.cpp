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
    {"x1", "ev2540", 646, "pos=0.0114,0.9785,17.0880 yaw=0.7303 pitch=21.1305 fov=67.5 roll=0", 0.20f, 1.15f,
     true, false},
    {"x1", "ev1990", 354, "pos=0.0629,1.2584,0.0624 yaw=45.2348 pitch=-3.2733 fov=32.5 roll=0", 0.20f, 1.15f,
     true, false},
    {"x1", "ev2110", 520, "pos=0.5491,1.7504,-0.2186 yaw=133.3884 pitch=-21.8262 fov=31.2 roll=0", 0.20f, 1.45f,
     true, false},
    {"x1", "ev2490", 129, "pos=-4.78,-0.7856,-6.2667 yaw=-144.92 pitch=6.8724 fov=42.8 roll=4.48", 0.20f, 1.45f,
     true, false},
    {"x1", "ev2490", 210, "pos=-29.9346,6.2313,-0.2489 yaw=-90.0763 pitch=-1.1843 fov=60.2 roll=0", 0.20f, 1.15f,
     true, false},
    {"x1", "ev2620", 118, "pos=-10.59,-4.41,1.41 yaw=-36.5 pitch=6.5 fov=55 roll=12", 0.20f, 1.30f, true, false},
    /* Episode II: places whose cut scene starts when they are entered (scene= of x2_boot.h). The
     * first: a ship before a ring in space (8051). Then a cathedral's altar (8031), a blue sphere in
     * a round room (8034), KOS-MOS in her pod (8047), a pilot's seat under screens (8048), three
     * mechs in a hangar (8049). */
    {"x2", "8051", 80, "pos=-7.5420,6.1433,4.0483 yaw=336.5857 pitch=-18.3522 fov=47.4481 roll=4.0286", 0.20f,
     1.35f, true, false},
    {"x2", "8031", 2403, "pos=-0.0129,1.2841,2.0758 yaw=0.2807 pitch=12.2830 fov=45.2100 roll=0", 0.20f, 1.20f,
     true, false},
    {"x2", "8034", 805, "pos=1.8943,2.2782,18.8019 yaw=34.1610 pitch=-17.7075 fov=39.8385 roll=0", 0.20f, 1.45f,
     true, false},
    {"x2", "8047", 641, "pos=9.0931,1.0401,0.7257 yaw=-0.5673 pitch=-2.8791 fov=37.3385 roll=0", 0.20f, 1.20f,
     true, false},
    {"x2", "8048", 425, "pos=6.7096,-0.3329,-1.3872 yaw=106.5946 pitch=1.4664 fov=25.9195 roll=0", 0.20f, 1.15f,
     true, false},
    {"x2", "8049", 255, "pos=-32.9209,1.8677,-12.6723 yaw=-117.6675 pitch=12.6384 fov=47.7480 roll=11.6783",
     0.20f, 1.45f, true, false},
    /* Episode III: the places of cut scenes (R), drawn without their bars. The first: a station above
     * the clouds (7085). Then KOS-MOS before a white mech (7055), a mech over a jungle (7036), a dark
     * mech under a flying figure (7405), a man with a sword (7435), a face before screens (7270). */
    {"x3", "7085", 230, "pos=-0.1727,1.4671,7.0654 yaw=1.4020 pitch=-18.6619 fov=61.9806 roll=-0.8519", 0.20f,
     1.20f, true, true},
    {"x3", "7055", 1788, "pos=38.2677,-43.5637,-380.2609 yaw=-157.6574 pitch=15.5809 fov=37.8903 roll=5.0071",
     0.20f, 1.50f, true, true},
    {"x3", "7036", 766, "pos=-0.3836,1.6087,16.0710 yaw=-14.2305 pitch=26.4624 fov=67.4344 roll=0.0748", 0.20f,
     1.20f, true, true},
    {"x3", "7405", 473, "pos=42.9545,2.4483,-148.8668 yaw=-161.5939 pitch=20.3971 fov=24.6451 roll=0.0021", 0.20f,
     1.45f, true, true},
    {"x3", "7435", 2344, "pos=4.2251,7.1596,-16.1215 yaw=-2.6053 pitch=2.6379 fov=51.3313 roll=-0.5837", 0.20f,
     1.20f, true, true},
    {"x3", "7270", 964, "pos=-0.9261,1.4357,0.2758 yaw=77.5786 pitch=6.9939 fov=27.0229 roll=-1.0407", 0.20f,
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

/* The best picture the program draws, whatever the player chose: per-pixel light, real shadows,
 * the light effects and supersampling, 1440 pixels high and 32:9 wide. The game widens the view
 * for a wider picture and keeps its height, so the middle 16:9 part is the shot as chosen, and the
 * sides fill a wider window. */
const char *const kBest[] = {
    "video.resolution=1440p", "video.aspect=32:9",       "video.vertex_stage=precise", "video.lighting=pixel",
    "video.mipmaps=scenery",  "video.anisotropy=16x",    "video.shadows=dynamic",      "video.shadow_quality=high",
    "video.dither=true",      "video.occlusion=true",    "video.glow=true",            "video.bounce_light=true",
    "video.reflections=true", "video.antialiasing=ssaa", "video.antialiasing_level=4x", "audio.volume.master=0",
};
/* For a graphics card the best settings were too much for. */
const char *const kLighter[] = {
    "video.resolution=1440p", "video.aspect=32:9",       "video.vertex_stage=fast", "video.lighting=pixel",
    "video.anisotropy=8x",    "video.antialiasing=smaa", "audio.volume.master=0",
};

/* How long a run may take before it is given up. A run takes about five seconds on a recent
 * graphics card. */
const uint64_t kTimeLimitNs = 240ull * 1000000000ull;
const double kExpectedSeconds = 8.0;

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

/* One hidden run of the program. */
ArtOutcome run_once(const ArtRecipe &r, const std::string &folder, const std::string &pack,
                    const char *const *settings, size_t setting_count, const std::function<bool()> &stop,
                    const std::function<void(float)> &progress, const std::string &picture, bool quick,
                    bool background, int log) {
    std::vector<std::string> strings = {"--game",       r.game,         "--data-dir", work_folder(folder),
                                        "--pack",       pack,           "--hidden",   "--step",
                                        "--no-input",   "--frames",     std::to_string(r.frame + 1),
                                        "--game-arg",   std::string("scene=") + r.scene};
    /* The frames before the picture are played at the smallest size with nothing added (each setting
     * named: the work folder keeps those of the last run): the game
     * gets there in about a second instead of ten. The settings of the picture are set a few frames
     * before it, so that what the picture keeps of earlier frames is drawn with them. The run is as
     * reproducible as before; the picture differs from one drawn with them all along only by a
     * step or two of brightness in a few pixels. */
    const char *const kQuick[] = {
        "video.resolution=240p", "video.aspect=32:9",      "audio.volume.master=0", "video.vertex_stage=fast",
        "video.lighting=vertex", "video.mipmaps=original", "video.anisotropy=off",  "video.shadows=original",
        "video.dither=false",    "video.occlusion=false",  "video.glow=false",      "video.bounce_light=false",
        "video.reflections=false", "video.antialiasing=off",
    };
    for (size_t i = 0; i < (quick ? sizeof(kQuick) / sizeof(kQuick[0]) : setting_count); i++) {
        strings.push_back("--set");
        strings.push_back(quick ? kQuick[i] : settings[i]);
    }
    if (const char *off = subtitles_off(r.game)) {
        strings.push_back("--set");
        strings.push_back(off);
    }
    for (size_t i = 0; quick && i < setting_count; i++) {
        const std::string setting = settings[i];
        const size_t equals = setting.find('=');
        strings.push_back("--debug-action");
        strings.push_back("@" + std::to_string(r.frame - 6) + " settings.set option=" + setting.substr(0, equals) +
                          " value=" + setting.substr(equals + 1));
    }
    /* The free camera is placed well before the frame: the picture then shows it everywhere. */
    strings.push_back("--debug-action");
    strings.push_back("@" + std::to_string(r.frame - 46) + " freecam.on");
    strings.push_back("--debug-action");
    strings.push_back("@" + std::to_string(r.frame - 45) + " freecam.set " + r.camera);
    if (r.no_bars) {
        strings.push_back("--debug-action");
        strings.push_back("@" + std::to_string(r.frame - 44) + " freecam.no_bars on=1");
    }
    strings.push_back("--capture");
    strings.push_back(picture);
    strings.push_back("--capture-frame");
    strings.push_back(std::to_string(r.frame));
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
            std::error_code ec;
            outcome = exit_code == 0 && fs::file_size(to_path(picture), ec) > 0 && !ec ? ArtOutcome::Done
                                                                                      : ArtOutcome::Failed;
            if (outcome == ArtOutcome::Failed)
                zlog_write(log, ZLOG_WARN, "artwork: the hidden run ended with %d and no picture", exit_code);
            break;
        }
        const uint64_t now = zp_time_ns();
        if ((stop && stop()) || now - start > kTimeLimitNs) {
            const bool stopped = stop && stop();
            if (!stopped)
                zlog_write(log, ZLOG_WARN, "artwork: the hidden run took too long and was ended");
            zp_process_kill(process);
            zp_process_finished(process, &exit_code);
            outcome = stopped ? ArtOutcome::Stopped : ArtOutcome::Failed;
            break;
        }
        if (progress)
            progress(static_cast<float>(std::min(0.95, static_cast<double>(now - start) / 1e9 / kExpectedSeconds)));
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

ArtOutcome art_draw(const ZGameModule *game, const std::string &folder, const std::string &pack, int index,
                    bool background, const std::function<bool()> &stop, const std::function<void(float)> &progress,
                    int log, std::string *error) {
    const ArtRecipe *r = art_recipe(game, index);
    if (!r)
        return ArtOutcome::Failed;
    std::error_code ec;
    fs::remove(to_path(art_picture_path(folder, index)), ec);
    fs::remove(to_path(note_path(folder, index)), ec);
    fs::remove_all(to_path(work_folder(folder)), ec);
    fs::create_directories(to_path(work_folder(folder)), ec);
    const std::string picture = from_path(to_path(work_folder(folder)) / "picture.png");
    const uint64_t start = zp_time_ns();
    zlog_write(log, ZLOG_INFO, "artwork: drawing %s picture %d at frame %d of %s", game->id, index + 1, r->frame,
               r->scene);
    const size_t best = sizeof(kBest) / sizeof(kBest[0]), lighter = sizeof(kLighter) / sizeof(kLighter[0]);
    ArtOutcome outcome = run_once(*r, folder, pack, kBest, best, stop, progress, picture, r->quick, background, log);
    if (outcome == ArtOutcome::Failed && r->quick) {
        zlog_write(log, ZLOG_INFO, "artwork: trying again with the whole scene played at the best settings");
        outcome = run_once(*r, folder, pack, kBest, best, stop, progress, picture, false, background, log);
    }
    if (outcome == ArtOutcome::Failed) {
        zlog_write(log, ZLOG_INFO, "artwork: trying again with lighter settings");
        outcome = run_once(*r, folder, pack, kLighter, lighter, stop, progress, picture, false, background, log);
    }
    if (outcome == ArtOutcome::Done) {
        fs::rename(to_path(picture), to_path(art_picture_path(folder, index)), ec);
        std::ofstream note(to_path(note_path(folder, index)), std::ios::binary);
        note << recipe_note(*r) << "\n";
        note.close();
        if (ec || !note) {
            outcome = ArtOutcome::Failed;
            if (error)
                *error = "the picture could not be written";
        } else if (!ui_art_compress(art_picture_path(folder, index))) {
            zlog_write(log, ZLOG_WARN, "artwork: the compressed copy could not be written");
        }
    }
    fs::remove_all(to_path(work_folder(folder)), ec);
    if (outcome != ArtOutcome::Done) {
        fs::remove(to_path(art_picture_path(folder, index)), ec);
        fs::remove(to_path(note_path(folder, index)), ec);
    }
    zlog_write(log, outcome == ArtOutcome::Done ? ZLOG_INFO : ZLOG_WARN, "artwork: %s after %.1f s",
               outcome == ArtOutcome::Done ? "drawn" : outcome == ArtOutcome::Stopped ? "stopped" : "not drawn",
               static_cast<double>(zp_time_ns() - start) / 1e9);
    return outcome;
}
