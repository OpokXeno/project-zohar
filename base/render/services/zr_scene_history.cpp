/* What moved the vertices of the scene's items in the frame before. See zr_scene_history.h. */
#include "zr_scene_history.h"

#include <cstring>
#include <mutex>
#include <unordered_map>
#include <vector>

namespace zr_history {

namespace {

const uint32_t kNoBones = 0xFFFFFFFFu;

/* An item's name in a frame: its key, its camera, its pass and how many items of the frame had
 * the same three before it. */
struct Name {
    uint64_t key = 0;
    uint32_t camera = 0;
    uint16_t pass = 0;
    uint16_t occurrence = 0;
    bool operator==(const Name &o) const {
        return key == o.key && camera == o.camera && pass == o.pass && occurrence == o.occurrence;
    }
};

uint64_t mix(uint64_t h, uint64_t v) {
    h ^= v + 0x9E3779B97F4A7C15ull + (h << 6) + (h >> 2);
    h *= 0xBF58476D1CE4E5B9ull;
    return h ^ (h >> 31);
}

uint64_t hash_of(uint64_t key, uint32_t camera, uint16_t pass) {
    return mix(mix(mix(0x51ED270B27C3A5F1ull, key), camera), pass);
}

/* The notes of an item. */
struct Entry {
    Name name;
    float clip[16];
    Screen screen;
    uint32_t bones = kNoBones; /* where its matrices start in the frame's table, in floats */
    uint32_t bone_count = 0;
    float shape_weight = 0;
    bool mirror = false;
};

/* The clip matrix and screen of a camera. */
struct Camera {
    uint32_t id = 0;
    float clip[16];
    Screen screen;
};

/* The notes of one frame. */
struct Notes {
    std::vector<Entry> entries;
    std::unordered_map<uint64_t, uint32_t> index;        /* by the hash of the name: the entry */
    std::unordered_map<uint64_t, uint16_t> seen;         /* by the hash of key, camera and pass: items so far */
    std::vector<float> bones;                            /* the joint matrices, 16 floats each */
    std::unordered_map<uint64_t, uint32_t> bone_index;   /* by the hash of a list of matrices: its place */
    uint32_t last_bones = kNoBones, last_bone_count = 0; /* the list of the last skinned item */
    std::vector<Camera> cameras;
    void clear() {
        entries.clear();
        index.clear();
        seen.clear();
        bones.clear();
        bone_index.clear();
        last_bones = kNoBones;
        last_bone_count = 0;
        cameras.clear();
    }
    uint64_t bytes() const {
        return entries.capacity() * sizeof(Entry) + bones.capacity() * sizeof(float) +
               cameras.capacity() * sizeof(Camera) +
               (index.size() + seen.size() + bone_index.size()) * (sizeof(uint64_t) + 4 * sizeof(void *)) +
               (index.bucket_count() + seen.bucket_count() + bone_index.bucket_count()) * sizeof(void *);
    }
};

struct History {
    std::mutex mutex;
    ZrContext *context = nullptr;
    uint64_t frame = 0;
    Notes notes[2];
    int now = 0; /* the notes of the frame being built: notes[now], those of the frame before: the other */
};
History history;

uint64_t hash_words(const float *values, size_t count) {
    uint64_t h = 0xcbf29ce484222325ull;
    for (size_t i = 0; i < count; i++) {
        uint32_t w;
        std::memcpy(&w, &values[i], 4);
        h ^= w;
        h *= 0x100000001b3ull;
    }
    return h;
}

/* The place of a list of joint matrices in the frame's table: the place of the same list the
 * frame already has, or a new one. */
uint32_t keep_bones(Notes &n, const float *bones, uint32_t count) {
    const size_t floats = static_cast<size_t>(count) * 16;
    if (n.last_bones != kNoBones && n.last_bone_count == count &&
        std::memcmp(&n.bones[n.last_bones], bones, floats * sizeof(float)) == 0)
        return n.last_bones;
    const uint64_t h = mix(hash_words(bones, floats), count);
    auto it = n.bone_index.find(h);
    uint32_t at;
    if (it != n.bone_index.end() && std::memcmp(&n.bones[it->second], bones, floats * sizeof(float)) == 0) {
        at = it->second;
    } else {
        at = static_cast<uint32_t>(n.bones.size());
        n.bones.insert(n.bones.end(), bones, bones + floats);
        if (it == n.bone_index.end())
            n.bone_index.emplace(h, at);
    }
    n.last_bones = at;
    n.last_bone_count = count;
    return at;
}

/* a * b for row vectors, in the order of the scene service's own product. */
void multiply(float out[16], const float a[16], const float b[16]) {
    for (int i = 0; i < 4; i++)
        for (int j = 0; j < 4; j++)
            out[i * 4 + j] = a[i * 4 + 0] * b[0 * 4 + j] + a[i * 4 + 1] * b[1 * 4 + j] + a[i * 4 + 2] * b[2 * 4 + j] +
                             a[i * 4 + 3] * b[3 * 4 + j];
}

bool same_screen(const Screen &a, const Screen &b) {
    return std::memcmp(&a, &b, sizeof(Screen)) == 0;
}

} // namespace

Screen screen_of(const ZrViewParams &view) {
    Screen s;
    s.scale[0] = view.screen_scale[0];
    s.scale[1] = view.screen_scale[1];
    s.offset[0] = view.screen_offset[0];
    s.offset[1] = view.screen_offset[1];
    s.origin[0] = static_cast<int32_t>(view.draw_origin[0] * 16.0f);
    s.origin[1] = static_cast<int32_t>(view.draw_origin[1] * 16.0f);
    return s;
}

void begin_view(ZrContext *context, uint64_t frame, const ZrViewParams &view) {
    std::lock_guard<std::mutex> lock(history.mutex);
    History &h = history;
    if (h.context != context || h.frame != frame) {
        /* A new frame: the notes of the frame before are those to look up, unless frames came
         * between or the context changed. */
        h.now ^= 1;
        if (h.context != context || h.frame + 1 != frame)
            h.notes[h.now ^ 1].clear();
        h.notes[h.now].clear();
        h.context = context;
        h.frame = frame;
    }
    if (view.camera.id == 0)
        return;
    Notes &n = h.notes[h.now];
    for (const Camera &c : n.cameras)
        if (c.id == view.camera.id)
            return;
    Camera &c = n.cameras.emplace_back();
    c.id = view.camera.id;
    std::memcpy(c.clip, view.clip_matrix, sizeof(c.clip));
    c.screen = screen_of(view);
}

Previous note_item(const ZrViewParams &view, bool continues, uint64_t key, uint16_t pass, const Inputs &now) {
    std::lock_guard<std::mutex> lock(history.mutex);
    History &h = history;
    Notes &n = h.notes[h.now];
    const Notes &before = h.notes[h.now ^ 1];
    Previous out;

    /* The item's name in this frame and its notes. */
    Name name;
    name.key = key;
    name.camera = view.camera.id;
    name.pass = pass;
    const uint64_t base = hash_of(key, name.camera, pass);
    uint16_t &seen = n.seen[base];
    name.occurrence = seen;
    if (seen < 0xFFFF)
        seen++;
    const uint64_t named = mix(base, name.occurrence);
    const uint32_t at = static_cast<uint32_t>(n.entries.size());
    Entry &e = n.entries.emplace_back();
    e.name = name;
    std::memcpy(e.clip, now.clip, sizeof(e.clip));
    e.screen = now.screen;
    if (now.bones && now.bone_count) {
        e.bones = keep_bones(n, now.bones, now.bone_count);
        e.bone_count = now.bone_count;
    }
    e.shape_weight = now.shape_weight;
    e.mirror = now.mirror;
    n.index.emplace(named, at);

    /* Without a camera that follows on there is no position of the frame before. */
    if (!continues || name.camera == 0)
        return out;
    const Entry *was = nullptr;
    auto it = before.index.find(named);
    if (it != before.index.end() && before.entries[it->second].name == name)
        was = &before.entries[it->second];
    /* Joints that changed in number name other matrices: the item is taken as new. */
    if (was && was->bone_count != (now.bones ? now.bone_count : 0))
        was = nullptr;
    if (was) {
        std::memcpy(out.clip, was->clip, sizeof(out.clip));
        out.screen = was->screen;
        out.bones = was->bone_count ? &before.bones[was->bones] : nullptr;
        out.bone_count = was->bone_count;
        out.shape_weight = was->shape_weight;
        out.mirror = was->mirror;
    } else {
        /* A new item: its own inputs, seen from where the camera was. */
        const Camera *camera = nullptr;
        for (const Camera &c : before.cameras)
            if (c.id == name.camera) {
                camera = &c;
                break;
            }
        if (!camera)
            return out;
        out.camera_only = true;
        if (now.part)
            multiply(out.clip, now.part, camera->clip);
        else
            std::memcpy(out.clip, camera->clip, sizeof(out.clip));
        out.screen = camera->screen;
        out.bones = now.bones;
        out.bone_count = now.bones ? now.bone_count : 0;
        out.shape_weight = now.shape_weight;
        out.mirror = now.mirror;
    }
    const bool still = std::memcmp(out.clip, now.clip, sizeof(out.clip)) == 0 && same_screen(out.screen, now.screen) &&
                       out.shape_weight == now.shape_weight && out.mirror == now.mirror &&
                       (out.bone_count == 0 || out.bones == now.bones ||
                        std::memcmp(out.bones, now.bones, out.bone_count * 16ull * sizeof(float)) == 0);
    out.kind = still ? kStill : kMoved;
    return out;
}

void sizes(uint32_t *items, uint32_t *bones, uint64_t *bytes) {
    std::lock_guard<std::mutex> lock(history.mutex);
    const Notes &a = history.notes[0], &b = history.notes[1];
    *items = static_cast<uint32_t>(a.entries.size() + b.entries.size());
    *bones = static_cast<uint32_t>((a.bones.size() + b.bones.size()) / 16);
    *bytes = a.bytes() + b.bytes();
}

} // namespace zr_history
