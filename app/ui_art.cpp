#include "ui_art.h"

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
#include <cstdio>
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

std::string g_path;
float g_shift = 0.0f, g_keep = 0.0f;
int g_number = 0;
bool g_hold = false; /* the window's size changes: no picture is read */

/* The pixels of the texture last made, kept for a moment: RmlUi asks for a texture again after it let
 * go of every texture (zui_trim), and they are not read again from the file then. */
struct Pixels {
    std::vector<unsigned char> rgba;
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

Decoded decode(const std::string &path) {
    Decoded d;
    std::FILE *file = nullptr;
#ifdef _WIN32
    std::wstring wide(path.size() + 1, L'\0');
    const int n = MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, wide.data(), static_cast<int>(wide.size()));
    file = n > 0 ? _wfopen(wide.c_str(), L"rb") : nullptr;
#else
    file = std::fopen(path.c_str(), "rb");
#endif
    if (!file)
        return d;
    int channels = 0;
    d.pixels = stbi_load_from_file(file, &d.w, &d.h, &channels, 4);
    std::fclose(file);
    return d;
}

/* A picture read ahead on a thread of its own (ui_art_preload), taken by its first use. */
struct Preload {
    std::mutex mutex;
    std::string path;
    std::thread thread;
    Decoded decoded; /* written by the thread, read once it is joined */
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
    p.path.clear();
    return d;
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
    ArtDecorator(std::string path, float shift, float keep) : path_(std::move(path)), shift_(shift), keep_(keep) {
        int channels = 0;
        std::FILE *file = nullptr;
#ifdef _WIN32
        std::wstring wide(path_.size() + 1, L'\0');
        if (MultiByteToWideChar(CP_UTF8, 0, path_.c_str(), -1, wide.data(), static_cast<int>(wide.size())) > 0)
            file = _wfopen(wide.c_str(), L"rb");
#else
        file = std::fopen(path_.c_str(), "rb");
#endif
        if (file) {
            if (!stbi_info_from_file(file, &width_, &height_, &channels))
                width_ = height_ = 0;
            std::fclose(file);
        }
    }

    Rml::DecoratorDataHandle GenerateElementData(Rml::Element *element, Rml::BoxArea) const override {
        Rml::RenderManager *render = element->GetRenderManager();
        const Rml::Vector2f size = element->GetBox().GetSize(Rml::BoxArea::Border);
        if (!render || width_ <= 0 || height_ <= 0 || size.x <= 0 || size.y <= 0)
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
        /* Only the part that shows is read, at about the window's size. */
        Crop need;
        need.step = std::max(1, static_cast<int>(1.0f / scale));
        need.x = std::max(0, static_cast<int>(anchor - (x0 - xl) / scale));
        need.y = std::max(0, static_cast<int>(-y0 / scale));
        need.w = std::min(width_ - need.x, static_cast<int>(std::ceil((x1 - xl) / scale)) + need.step);
        need.h = std::min(height_ - need.y, static_cast<int>(std::ceil(H / scale)) + need.step);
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
    std::string path_;
    float shift_, keep_;
    int width_ = 0, height_ = 0;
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
    Rml::SharedPtr<Rml::Decorator> InstanceDecorator(const Rml::String &, const Rml::PropertyDictionary &,
                                                     const Rml::DecoratorInstancerInterface &) override {
        if (g_path.empty())
            return nullptr;
        return Rml::MakeShared<ArtDecorator>(g_path, g_shift, g_keep);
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
    p.path = path;
    p.done.store(false);
    p.thread = std::thread([path]() {
        preload().decoded = decode(path);
        preload().done.store(true);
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
    g_path = path;
    g_shift = shift;
    g_keep = keep;
    return ++g_number;
}
