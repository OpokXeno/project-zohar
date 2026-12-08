/* The developer's check of the picture between two logic frames. See zr_step_scan.h. */
#include "zr_step_scan.h"

#include "zohar/zstep.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

namespace zr_step_scan {
namespace {

enum Channel { kPart, kBones, kShape, kScroll, kColour, kCamera, kChannels };
const char *const channel_names[kChannels] = {"part matrix", "joints", "shape weight", "texture scroll", "colour", "camera"};

/* A value is found after this many logic frames in a row of moving at the logic rate. */
const int kRun = 4;

struct Entry {
    uint64_t frame = 0; /* the frame it was seen in last */
    uint64_t hash = 0;
    float sample[16] = {}; /* the value, or its first matrix */
    int still = 0; /* pictures in a row with the value of the picture before */
    int run = 0;   /* moves in a row that each came after the still pictures of one logic frame */
};

struct Found {
    uint64_t logic_frames = 0;
    float largest = 0;
    uint64_t first_tick = 0, last_tick = 0;
};

struct State {
    bool known = false, enabled = false, blocks = false;
    uint64_t frame = ~0ull, ticks = 0;
    int still_least = 1, still_most = 1; /* the still pictures of one logic frame, 0 and 0 at the logic rate */
    std::unordered_map<uint64_t, Entry> entries;
    std::map<std::string, Found> found;
} state;

uint64_t hash_bytes(uint64_t h, const void *data, size_t size) {
    const unsigned char *p = static_cast<const unsigned char *>(data);
    for (size_t i = 0; i < size; i++)
        h = (h ^ p[i]) * 1099511628211ull;
    return h;
}

void report() {
    std::vector<std::pair<std::string, Found>> lines(state.found.begin(), state.found.end());
    std::sort(lines.begin(), lines.end(),
              [](const auto &a, const auto &b) { return a.second.logic_frames > b.second.logic_frames; });
    std::fprintf(stderr, "[step scan] %zu values moved at the logic rate\n", lines.size());
    for (const auto &line : lines)
        std::fprintf(stderr, "[step scan] %s: %llu logic frames, largest change %.4f, logic frames %llu to %llu\n",
                     line.first.c_str(), static_cast<unsigned long long>(line.second.logic_frames),
                     static_cast<double>(line.second.largest), static_cast<unsigned long long>(line.second.first_tick),
                     static_cast<unsigned long long>(line.second.last_tick));
}

/* A value that moves at the logic rate changes once per logic frame: on one picture, then stands for the other
 * pictures of the logic frame. The pictures are not told apart by which of them starts a logic frame: the scene of
 * a picture is built at another moment than the step clock counts. */
void see(uint64_t name, int channel, const char *model, uint64_t hash, const float *sample, int count) {
    Entry &e = state.entries[hash_bytes(name, &channel, sizeof(channel))];
    if (e.frame == state.frame)
        return;
    if (e.frame + 1 != state.frame) {
        e = Entry();
    } else if (hash == e.hash) {
        if (++e.still > state.still_most)
            e.run = 0;
    } else {
        /* The largest change of one number of the value. */
        float move = 0.0f;
        for (int i = 0; i < count; i++)
            move = std::max(move, std::fabs(sample[i] - e.sample[i]));
        if (e.still >= state.still_least && e.still <= state.still_most) {
            if (++e.run >= kRun) {
                Found &f = state.found[std::string(model && model[0] ? model : "(no name)") + ", " + channel_names[channel]];
                if (f.logic_frames++ == 0)
                    f.first_tick = state.ticks;
                f.last_tick = state.ticks;
                f.largest = std::max(f.largest, move);
            }
        } else {
            e.run = 0;
        }
        e.still = 0;
    }
    e.frame = state.frame;
    e.hash = hash;
    std::memcpy(e.sample, sample, static_cast<size_t>(count) * sizeof(float));
}

} // namespace

bool on() {
    if (!state.known) {
        const char *value = std::getenv("ZOHAR_STEP_SCAN");
        state.known = true;
        state.enabled = value && (value[0] == '1' || value[0] == '2');
        state.blocks = value && value[0] == '2';
        if (state.enabled)
            std::atexit(report);
    }
    return state.enabled;
}

void frame(uint64_t frame) {
    if (frame == state.frame)
        return;
    const uint32_t millionths = zstep_frame_millionths();
    state.ticks = zstep_ticks();
    state.frame = frame;
    /* A logic frame of 4.8 pictures has 3 or 4 still ones. Nothing is found at the logic rate itself. */
    state.still_least = millionths > 0 && millionths < 1000000u ? static_cast<int>(1000000u / millionths) - 1 : 1 << 30;
    state.still_most =
        millionths > 0 && millionths < 1000000u ? static_cast<int>((1000000u + millionths - 1u) / millionths) - 1 : 0;
    if (state.still_least < 1)
        state.still_least = 1;
    /* What was not drawn for a while is forgotten. */
    if ((frame & 1023) == 0) {
        for (auto it = state.entries.begin(); it != state.entries.end();)
            it = it->second.frame + 2 < frame ? state.entries.erase(it) : std::next(it);
    }
}

void camera(uint32_t id, const float view[16], const float position[4], float tan_half_fov) {
    uint64_t h = hash_bytes(1469598103934665603ull, view, 16 * sizeof(float));
    h = hash_bytes(h, &tan_half_fov, sizeof(tan_half_fov));
    char name[32];
    std::snprintf(name, sizeof(name), "camera %u", id);
    (void)position;
    see(hash_bytes(77, &id, sizeof(id)), kCamera, name, h, view, 16);
}

void item(uint64_t key, uint16_t pass, uint32_t camera_id, const char *model_name, const char *block_name,
          const float *part, const float *bones,
          uint32_t bone_count, float shape_weight, const float uv_scroll[2], float transparency,
          const float multiply_color[4]) {
    char both[80];
    const char *model = model_name;
    if (state.blocks) {
        std::snprintf(both, sizeof(both), "%.33s / %.33s", model_name ? model_name : "", block_name ? block_name : "");
        model = both;
    }
    uint64_t name = hash_bytes(1469598103934665603ull, &key, sizeof(key));
    name = hash_bytes(name, &pass, sizeof(pass));
    name = hash_bytes(name, &camera_id, sizeof(camera_id));
    if (part)
        see(name, kPart, model, hash_bytes(1, part, 16 * sizeof(float)), part, 16);
    if (bones && bone_count > 0) {
        /* The first three lanes of each row are what the vertex stage reads. */
        uint64_t h = 2;
        for (uint32_t i = 0; i < bone_count * 4; i++)
            h = hash_bytes(h, bones + i * 4, 3 * sizeof(float));
        see(name, kBones, model, h, bones, 16);
    }
    {
        const float weight[3] = {shape_weight, 0, 0};
        see(name, kShape, model, hash_bytes(3, &shape_weight, sizeof(shape_weight)), weight, 1);
        const float scroll[3] = {uv_scroll[0], uv_scroll[1], 0};
        see(name, kScroll, model, hash_bytes(4, uv_scroll, 2 * sizeof(float)), scroll, 2);
        const float colour[5] = {transparency, multiply_color[0], multiply_color[1], multiply_color[2], multiply_color[3]};
        uint64_t h = hash_bytes(5, &transparency, sizeof(transparency));
        see(name, kColour, model, hash_bytes(h, multiply_color, 4 * sizeof(float)), colour, 5);
    }
}

} // namespace zr_step_scan
