#include "ui_art.h"

#include "bc7.h"
#include "zohar/zui.h"

#include <RmlUi/Core.h>

#ifdef _WIN32
#include <windows.h>
#endif

#define STB_IMAGE_STATIC
#define STBI_ONLY_PNG
#define STB_IMAGE_IMPLEMENTATION
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"
#endif
#include <stb_image.h>
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <memory>
#include <atomic>
#include <mutex>
#include <thread>
#include <vector>

namespace {

/* The demo's treatment of the art layer (game-art-ep1 in its styles.css). */
const float kFadeFrom = 0.16f, kFadeTo = 0.50f; /* of the window's width */
const float kBottomClear = 4.0f;                /* rem from the bottom with nothing */
const float kBottomWhole = 0.30f;               /* of the height from the bottom, whole above */
const float kBrightness = 0.8f;
const float kEdgeFade = 0.12f; /* of the width: a picture edge right of where the fade starts fades in */

/* Four reusable decorator slots (zohar-art(0..3)) so RmlUi's StyleSheet::decorator_cache stays
 * bounded forever even across thousands of episode switches and artwork cycles. */
const int kArtSlots = 4;
struct ArtSlot {
    std::string path;
    float shift = 0.0f, keep = 0.0f;
    uint64_t version = 0;
};
ArtSlot g_slots[kArtSlots];
int g_next_slot = 0;
class ArtDecorator;
ArtDecorator *g_slot_decorators[kArtSlots] = {};
bool g_hold = false; /* the window's size changes: no picture is read */

/* The pixels of the texture last made, kept for a moment: RmlUi asks for a texture again after it let
 * go of every texture (zui_trim), and they are not read again from the file then. */
struct Pixels {
    std::vector<unsigned char> rgba;
    std::vector<uint8_t> blocks; /* or the picture compressed (ui_art_compress) */
    int w = 0, h = 0;
};
std::shared_ptr<Pixels> g_kept;

float clamp01(float v) {
    return std::min(1.0f, std::max(0.0f, v));
}

/* A part of the picture in its pixels, read at 1/step of its size. */
struct Crop {
    int x = 0, y = 0, w = 0, h = 0, step = 1;
    bool holds(const Crop &c) const {
        return step == c.step && c.x >= x && c.y >= y && c.x + c.w <= x + w && c.y + c.h <= y + h;
    }
};

/* Reads the part of the picture, each step x step block one pixel, with its colours premultiplied as
 * RmlUi takes them. */
struct Decoded {
    unsigned char *pixels = nullptr;
    int w = 0, h = 0;
};

std::FILE *open_file(const std::string &path, const char *mode) {
#ifdef _WIN32
    std::wstring wide(path.size() + 1, L'\0');
    std::wstring wide_mode(mode, mode + std::strlen(mode));
    const int n = MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, wide.data(), static_cast<int>(wide.size()));
    return n > 0 ? _wfopen(wide.c_str(), wide_mode.c_str()) : nullptr;
#else
    return std::fopen(path.c_str(), mode);
#endif
}

Decoded decode(const std::string &path) {
    Decoded d;
    std::FILE *file = open_file(path, "rb");
    if (!file)
        return d;
    int channels = 0;
    d.pixels = stbi_load_from_file(file, &d.w, &d.h, &channels, 4);
    std::fclose(file);
    return d;
}

/* The compressed copy of a picture (ui_art_compress): launcher-art.png gets launcher-art.bc7, which
 * starts with a header that names the size and time of the picture it was made from. */
struct Bc7Header {
    char magic[4];
    uint32_t width, height;
    uint32_t reserved;
    uint64_t source_size;
    int64_t source_time;
};

std::filesystem::path fs_path(const std::string &text) {
    return std::filesystem::path(std::u8string(text.begin(), text.end()));
}

std::string bc7_path(const std::string &png) {
    const size_t dot = png.rfind('.');
    return (dot == std::string::npos ? png : png.substr(0, dot)) + ".bc7";
}

bool source_stamp(const std::string &png, uint64_t &size, int64_t &time) {
    std::error_code ec;
    size = std::filesystem::file_size(fs_path(png), ec);
    if (ec)
        return false;
    time = static_cast<int64_t>(std::filesystem::last_write_time(fs_path(png), ec).time_since_epoch().count());
    return !ec;
}

/* Reads the compressed copy of the picture when it is there and made from the picture as it is. */
bool read_bc7(const std::string &png, std::vector<uint8_t> &blocks, int &w, int &h) {
    uint64_t size = 0;
    int64_t time = 0;
    if (!source_stamp(png, size, time))
        return false;
    std::FILE *file = open_file(bc7_path(png), "rb");
    if (!file)
        return false;
    Bc7Header header = {};
    bool ok = std::fread(&header, sizeof(header), 1, file) == 1 && std::memcmp(header.magic, "ZBC7", 4) == 0 &&
              header.source_size == size && header.source_time == time && header.width % 4 == 0 &&
              header.height % 4 == 0 && header.width > 0 && header.height > 0 && header.width <= 16384 &&
              header.height <= 16384;
    if (ok) {
        blocks.resize(static_cast<size_t>(header.width) * header.height);
        ok = std::fread(blocks.data(), 1, blocks.size(), file) == blocks.size();
        w = static_cast<int>(header.width);
        h = static_cast<int>(header.height);
    }
    std::fclose(file);
    if (!ok)
        blocks.clear();
    return ok;
}

/* A picture read ahead on a thread of its own (ui_art_preload), taken by its first use. */
struct Preload {
    std::mutex mutex;
    std::string path;
    std::thread thread;
    Decoded decoded; /* written by the thread, read once it is joined */
    std::vector<uint8_t> blocks; /* or the compressed copy, when there is one */
    int blocks_w = 0, blocks_h = 0;
    std::atomic<bool> done{false};
    ~Preload() {
        if (thread.joinable())
            thread.join();
        if (decoded.pixels)
            stbi_image_free(decoded.pixels);
    }
};
Preload &preload() {
    static Preload p;
    return p;
}

Decoded take_preloaded(const std::string &path) {
    Preload &p = preload();
    std::lock_guard<std::mutex> lock(p.mutex);
    if (p.path != path)
        return {};
    if (p.thread.joinable())
        p.thread.join();
    Decoded d = p.decoded;
    p.decoded = {};
    p.blocks.clear();
    p.blocks.shrink_to_fit();
    p.path.clear();
    return d;
}

/* The compressed copy read ahead, when there is one. */
bool take_preloaded_bc7(const std::string &path, std::vector<uint8_t> &blocks, int &w, int &h) {
    Preload &p = preload();
    std::lock_guard<std::mutex> lock(p.mutex);
    if (p.path != path)
        return false;
    if (p.thread.joinable())
        p.thread.join();
    if (p.blocks.empty())
        return false;
    blocks.swap(p.blocks);
    w = p.blocks_w;
    h = p.blocks_h;
    p.blocks.clear();
    p.path.clear();
    return true;
}

bool read_picture(const std::string &path, const Crop &crop, std::vector<unsigned char> &out, int &w, int &h) {
    Decoded d = take_preloaded(path);
    if (!d.pixels)
        d = decode(path);
    unsigned char *pixels = d.pixels;
    const int sw = d.w, sh = d.h;
    if (!pixels)
        return false;
    const int step = crop.step;
    const int left = std::min(crop.x, sw), top = std::min(crop.y, sh);
    w = std::min(crop.w, sw - left) / step;
    h = std::min(crop.h, sh - top) / step;
    if (w <= 0 || h <= 0) {
        stbi_image_free(pixels);
        return false;
    }
    out.assign(static_cast<size_t>(w) * static_cast<size_t>(h) * 4, 0);
    const int area = step * step;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            unsigned sum[4] = {0, 0, 0, 0};
            for (int dy = 0; dy < step; dy++) {
                const unsigned char *p =
                    pixels + (static_cast<size_t>(top + y * step + dy) * sw + left + x * step) * 4;
                for (int dx = 0; dx < step; dx++, p += 4)
                    for (int c = 0; c < 4; c++)
                        sum[c] += p[c];
            }
            unsigned char *q = out.data() + (static_cast<size_t>(y) * w + x) * 4;
            const unsigned a = sum[3] / area;
            for (int c = 0; c < 3; c++)
                q[c] = static_cast<unsigned char>(sum[c] / area * a / 255);
            q[3] = static_cast<unsigned char>(a);
        }
    stbi_image_free(pixels);
    return true;
}

struct ArtData {
    Rml::Geometry geometry;
};

class ArtDecorator : public Rml::Decorator {
  public:
    explicit ArtDecorator(int slot) : slot_(slot) {
        if (slot_ >= 0 && slot_ < kArtSlots)
            g_slot_decorators[slot_] = this;
        sync_slot();
    }

    ~ArtDecorator() override {
        if (slot_ >= 0 && slot_ < kArtSlots && g_slot_decorators[slot_] == this)
            g_slot_decorators[slot_] = nullptr;
    }

    void release_texture() const {
        texture_ = {};
        texture_loaded_ = false;
        loaded_ = {};
    }

    Rml::DecoratorDataHandle GenerateElementData(Rml::Element *element, Rml::BoxArea) const override {
        sync_slot();
        Rml::RenderManager *render = element->GetRenderManager();
        const Rml::Vector2f size = element->GetBox().GetSize(Rml::BoxArea::Border);
        if (!render || width_ < 4 || height_ < 4 || size.x <= 0 || size.y <= 0)
            return INVALID_DECORATORDATAHANDLE;
        /* The picture is drawn wider than 16:9 (launcher_art.h). Its middle 16:9 part fills the height
         * with its left edge at shift of the width, as the design shows it; what is left of that part is
         * not shown, what is right of it fills a wider window. A window wider still makes the picture
         * grow until it reaches the right edge, cut evenly at the top and bottom. */
        const float W = size.x, H = size.y;
        const float sw = static_cast<float>(width_), sh = static_cast<float>(height_);
        const float anchor = std::max(0.0f, (sw - sh * 16.0f / 9.0f) / 2.0f); /* in the picture's pixels */
        const float x0 = keep_ > 0.0f ? std::min(shift_ * W, W - keep_ * H) : shift_ * W;
        const float scale = std::max(H / sh, (W - x0) / (sw - anchor)); /* window pixels per picture pixel */
        const float y0 = (H - sh * scale) / 2.0f;
        float x1 = std::min(W, x0 + (sw - anchor) * scale);
        if (x1 <= x0)
            return INVALID_DECORATORDATAHANDLE;
        /* Left of the 16:9 part the picture goes on into the fade toward the list, so that it has no edge
         * there: from where the fade starts, or from the picture's own edge, which then fades in. */
        const float xl = std::min(x0, std::max({x0 - anchor * scale, kFadeFrom * W, 0.0f}));
        const float edge_fade = std::max(1.0f, kEdgeFade * W);
        /* The picture is read at about the window's size, keeping at least one 4x4 block. */
        Crop need;
        const int max_step = std::max(1, std::min(width_, height_) / 4);
        need.step = std::clamp(static_cast<int>(1.0f / scale), 1, max_step);
        /* The whole picture, so that a window of another shape never needs another reading: while
         * its size changes, the texture there is only placed and scaled anew. */
        need.w = width_ / need.step / 4 * 4 * need.step; /* whole blocks of 4 (ui_art_compress) */
        need.h = height_ / need.step / 4 * 4 * need.step;
        if (need.w <= 0 || need.h <= 0)
            return INVALID_DECORATORDATAHANDLE;
        const bool fits = texture_loaded_ && loaded_.holds(need);
        if (texture_loaded_ && !fits && g_hold) {
            /* While the window's size changes the texture there is drawn, scaled by the graphics card
             * and cut where it ends; the exact one is read once the size settles. */
            x1 = std::min(x1, x0 + (static_cast<float>(loaded_.x + loaded_.w) - anchor) * scale);
        } else if (!fits) {
            loaded_ = need;
            const std::string path = path_;
            std::shared_ptr<Pixels> kept = std::make_shared<Pixels>();
            g_kept = kept;
            std::weak_ptr<Pixels> weak = kept;
            texture_ = render->MakeCallbackTexture([path, need, weak](const Rml::CallbackTextureInterface &out) {
                std::shared_ptr<Pixels> p = weak.lock();
                Pixels own;
                Pixels &px = p ? *p : own;
                /* At the picture's own size the compressed copy is used, when the graphics card takes it. */
                if (px.rgba.empty() && px.blocks.empty() && need.step == 1 && need.x == 0 && need.y == 0 &&
                    zui_takes_bc7()) {
                    int bw = 0, bh = 0;
                    if ((take_preloaded_bc7(path, px.blocks, bw, bh) || read_bc7(path, px.blocks, bw, bh)) &&
                        (bw != need.w || bh != need.h))
                        px.blocks.clear();
                    px.w = need.w;
                    px.h = need.h;
                }
                if (!px.blocks.empty()) {
                    zui_next_texture_bc7(px.blocks.data(), px.w, px.h);
                    return out.GenerateTexture({}, {px.w, px.h});
                }
                if (px.rgba.empty() && !read_picture(path, need, px.rgba, px.w, px.h))
                    return false;
                return out.GenerateTexture({reinterpret_cast<const Rml::byte *>(px.rgba.data()), px.rgba.size()},
                                           {px.w, px.h});
            });
            texture_loaded_ = true;
        }
        /* The texture's corners in the picture's pixels. */
        const float tu0 = static_cast<float>(loaded_.x), tv0 = static_cast<float>(loaded_.y);
        const float tw = static_cast<float>(loaded_.w / loaded_.step * loaded_.step);
        const float th = static_cast<float>(loaded_.h / loaded_.step * loaded_.step);
        if (tw <= 0.0f || th <= 0.0f)
            return INVALID_DECORATORDATAHANDLE;
        Rml::ElementDocument *document = element->GetOwnerDocument();
        const float rem = document ? document->GetComputedValues().font_size() : 16.0f;
        const float opacity = element->GetComputedValues().opacity();
        /* Columns and rows: even steps, and the points where the fades start and end, so that the
         * linear blend of the corners' colours follows the fades. */
        std::vector<float> xs, ys;
        const int kSteps = 24;
        for (int i = 0; i <= kSteps; i++)
            xs.push_back(xl + (x1 - xl) * static_cast<float>(i) / kSteps);
        for (const float x : {kFadeFrom * W, kFadeTo * W, xl + edge_fade})
            if (x > xl && x < x1)
                xs.push_back(x);
        for (int i = 0; i <= kSteps; i++)
            ys.push_back(H * static_cast<float>(i) / kSteps);
        for (const float y : {H - kBottomClear * rem, H - kBottomWhole * H})
            if (y > 0 && y < H)
                ys.push_back(y);
        std::sort(xs.begin(), xs.end());
        std::sort(ys.begin(), ys.end());
        const float bottom_span = std::max(1.0f, kBottomWhole * H - kBottomClear * rem);
        Rml::Mesh mesh;
        for (const float y : ys)
            for (const float x : xs) {
                const float across = clamp01((x / W - kFadeFrom) / (kFadeTo - kFadeFrom));
                const float up = clamp01((H - y - kBottomClear * rem) / bottom_span);
                /* The picture's own left edge, where it has no more to the left, fades in too. */
                const float in = xl > kFadeFrom * W + 0.5f ? clamp01((x - xl) / edge_fade) : 1.0f;
                const float a = across * in * up * opacity;
                Rml::Vertex v;
                v.position = {x, y};
                v.tex_coord = {clamp01((anchor + (x - x0) / scale - tu0) / tw),
                               clamp01(((y - y0) / scale - tv0) / th)};
                const auto light = static_cast<Rml::byte>(std::lround(255.0f * a * kBrightness));
                v.colour = Rml::ColourbPremultiplied(light, light, light, static_cast<Rml::byte>(std::lround(255.0f * a)));
                mesh.vertices.push_back(v);
            }
        const int columns = static_cast<int>(xs.size());
        for (int r = 0; r + 1 < static_cast<int>(ys.size()); r++)
            for (int c = 0; c + 1 < columns; c++) {
                const int i = r * columns + c;
                for (const int k : {i, i + 1, i + columns, i + 1, i + columns + 1, i + columns})
                    mesh.indices.push_back(k);
            }
        return reinterpret_cast<Rml::DecoratorDataHandle>(new ArtData{render->MakeGeometry(std::move(mesh))});
    }

    void ReleaseElementData(Rml::DecoratorDataHandle data) const override {
        delete reinterpret_cast<ArtData *>(data);
    }

    void RenderElement(Rml::Element *element, Rml::DecoratorDataHandle data) const override {
        reinterpret_cast<ArtData *>(data)->geometry.Render(element->GetAbsoluteOffset(Rml::BoxArea::Border),
                                                          texture_);
    }

  private:
    void sync_slot() const {
        if (slot_ < 0 || slot_ >= kArtSlots)
            return;
        const ArtSlot &s = g_slots[slot_];
        if (s.version == version_)
            return;
        version_ = s.version;
        path_ = s.path;
        shift_ = s.shift;
        keep_ = s.keep;
        width_ = height_ = 0;
        release_texture();
        if (path_.empty())
            return;
        int channels = 0;
        if (std::FILE *file = open_file(path_, "rb")) {
            if (!stbi_info_from_file(file, &width_, &height_, &channels))
                width_ = height_ = 0;
            std::fclose(file);
        }
    }

    int slot_ = -1;
    mutable uint64_t version_ = 0;
    mutable std::string path_;
    mutable float shift_ = 0.0f, keep_ = 0.0f;
    mutable int width_ = 0, height_ = 0;
    mutable Rml::CallbackTexture texture_;
    mutable bool texture_loaded_ = false;
    mutable Crop loaded_;
};

class ArtInstancer : public Rml::DecoratorInstancer {
  public:
    ArtInstancer() {
        number_ = RegisterProperty("number", "0").AddParser("number").GetId();
        RegisterShorthand("decorator", "number", Rml::ShorthandType::FallThrough);
    }
    Rml::SharedPtr<Rml::Decorator> InstanceDecorator(const Rml::String &, const Rml::PropertyDictionary &properties,
                                                     const Rml::DecoratorInstancerInterface &) override {
        const Rml::Property *prop = properties.GetProperty(number_);
        const int slot = prop ? prop->Get<int>() : 0;
        if (slot < 0 || slot >= kArtSlots || g_slots[slot].path.empty())
            return nullptr;
        return Rml::MakeShared<ArtDecorator>(slot);
    }

  private:
    Rml::PropertyId number_;
};

} // namespace

void ui_art_register() {
    static std::unique_ptr<ArtInstancer> instancer;
    instancer = std::make_unique<ArtInstancer>();
    Rml::Factory::RegisterDecoratorInstancer("zohar-art", instancer.get());
}

void ui_art_preload(const std::string &path) {
    Preload &p = preload();
    std::lock_guard<std::mutex> lock(p.mutex);
    if (p.thread.joinable())
        p.thread.join();
    if (p.decoded.pixels)
        stbi_image_free(p.decoded.pixels);
    p.decoded = {};
    p.blocks.clear();
    p.path = path;
    p.done.store(false);
    p.thread = std::thread([path, use_bc7 = zui_takes_bc7()]() {
        Preload &q = preload();
        if (!use_bc7 || !read_bc7(path, q.blocks, q.blocks_w, q.blocks_h))
            q.decoded = decode(path);
        q.done.store(true);
    });
}

void ui_art_hold(bool hold) {
    g_hold = hold;
}

void ui_art_drop() {
    g_kept.reset();
}

bool ui_art_ready() {
    return preload().done.load();
}

int ui_art_set(const std::string &path, float shift, float keep) {
    const int slot = g_next_slot;
    g_next_slot = (g_next_slot + 1) % kArtSlots;
    g_slots[slot].path = path;
    g_slots[slot].shift = shift;
    g_slots[slot].keep = keep;
    g_slots[slot].version++;
    return slot;
}

void ui_art_keep(int keep_a, int keep_b) {
    for (int i = 0; i < kArtSlots; i++) {
        if (i != keep_a && i != keep_b && g_slot_decorators[i])
            g_slot_decorators[i]->release_texture();
    }
}

bool ui_art_compress(const std::string &path) {
    std::vector<uint8_t> blocks;
    int w = 0, h = 0;
    if (read_bc7(path, blocks, w, h))
        return true;
    uint64_t size = 0;
    int64_t time = 0;
    if (!source_stamp(path, size, time))
        return false;
    Decoded d = decode(path);
    if (!d.pixels)
        return false;
    bc7_encode_opaque(d.pixels, d.w, d.h, blocks);
    Bc7Header header = {};
    std::memcpy(header.magic, "ZBC7", 4);
    header.width = static_cast<uint32_t>(d.w / 4 * 4);
    header.height = static_cast<uint32_t>(d.h / 4 * 4);
    header.source_size = size;
    header.source_time = time;
    stbi_image_free(d.pixels);
    const std::string target = bc7_path(path), part = target + ".part";
    std::FILE *file = open_file(part, "wb");
    if (!file)
        return false;
    bool ok = std::fwrite(&header, sizeof(header), 1, file) == 1 &&
              std::fwrite(blocks.data(), 1, blocks.size(), file) == blocks.size();
    ok = std::fclose(file) == 0 && ok;
    std::error_code ec;
    if (ok)
        std::filesystem::rename(fs_path(part), fs_path(target), ec);
    if (!ok || ec)
        std::filesystem::remove(fs_path(part), ec);
    return ok && !ec;
}

bool ui_art_compressed(const std::string &path) {
    std::vector<uint8_t> blocks;
    int w = 0, h = 0;
    return read_bc7(path, blocks, w, h);
}
