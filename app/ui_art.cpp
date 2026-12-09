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
#include <vector>

namespace {

/* The demo's treatment of the art layer (game-art-ep1 in its styles.css). */
const float kFadeFrom = 0.16f, kFadeTo = 0.50f; /* of the window's width */
const float kBottomClear = 4.0f;                /* rem from the bottom with nothing */
const float kBottomWhole = 0.30f;               /* of the height from the bottom, whole above */
const float kBrightness = 0.8f;

std::string g_path;
float g_shift = 0.0f;
int g_number = 0;

float clamp01(float v) {
    return std::min(1.0f, std::max(0.0f, v));
}

/* Reads the picture at its height divided by a whole number, no less than the height wanted, with
 * its colours premultiplied as RmlUi takes them. */
bool read_picture(const std::string &path, int wanted_height, std::vector<unsigned char> &out, int &w, int &h) {
    std::FILE *file = nullptr;
#ifdef _WIN32
    std::wstring wide(path.size() + 1, L'\0');
    const int n = MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, wide.data(), static_cast<int>(wide.size()));
    file = n > 0 ? _wfopen(wide.c_str(), L"rb") : nullptr;
#else
    file = std::fopen(path.c_str(), "rb");
#endif
    if (!file)
        return false;
    int sw = 0, sh = 0, channels = 0;
    unsigned char *pixels = stbi_load_from_file(file, &sw, &sh, &channels, 4);
    std::fclose(file);
    if (!pixels)
        return false;
    const int step = std::max(1, wanted_height > 0 ? sh / wanted_height : 1);
    w = sw / step;
    h = sh / step;
    out.assign(static_cast<size_t>(w) * static_cast<size_t>(h) * 4, 0);
    const int area = step * step;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            unsigned sum[4] = {0, 0, 0, 0};
            for (int dy = 0; dy < step; dy++) {
                const unsigned char *p = pixels + (static_cast<size_t>(y * step + dy) * sw + x * step) * 4;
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
    ArtDecorator(std::string path, float shift) : path_(std::move(path)), shift_(shift) {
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
        /* A texture of about the window's height: read again only when the height changes by much. */
        const int wanted = static_cast<int>(size.y);
        if (!texture_loaded_ || wanted < texture_height_ / 2 || wanted > texture_height_ * 3 / 2) {
            texture_height_ = std::max(1, wanted);
            const std::string path = path_;
            const int height = texture_height_;
            texture_ = render->MakeCallbackTexture([path, height](const Rml::CallbackTextureInterface &out) {
                std::vector<unsigned char> pixels;
                int w = 0, h = 0;
                if (!read_picture(path, height, pixels, w, h))
                    return false;
                return out.GenerateTexture({reinterpret_cast<const Rml::byte *>(pixels.data()), pixels.size()},
                                           {w, h});
            });
            texture_loaded_ = true;
        }
        Rml::ElementDocument *document = element->GetOwnerDocument();
        const float rem = document ? document->GetComputedValues().font_size() : 16.0f;
        const float W = size.x, H = size.y;
        const float opacity = element->GetComputedValues().opacity();
        /* The picture fills the height; its left edge is at shift of the width; it is cut at the right. */
        const float picture_w = H * static_cast<float>(width_) / static_cast<float>(height_);
        const float x0 = shift_ * W, x1 = std::min(W, x0 + picture_w);
        if (x1 <= x0)
            return INVALID_DECORATORDATAHANDLE;
        /* Columns and rows: even steps, and the points where the fades start and end, so that the
         * linear blend of the corners' colours follows the fades. */
        std::vector<float> xs, ys;
        const int kSteps = 24;
        for (int i = 0; i <= kSteps; i++)
            xs.push_back(x0 + (x1 - x0) * static_cast<float>(i) / kSteps);
        for (const float x : {kFadeFrom * W, kFadeTo * W})
            if (x > x0 && x < x1)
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
                const float a = across * up * opacity;
                Rml::Vertex v;
                v.position = {x, y};
                v.tex_coord = {(x - x0) / picture_w, y / H};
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
    float shift_;
    int width_ = 0, height_ = 0;
    mutable Rml::CallbackTexture texture_;
    mutable bool texture_loaded_ = false;
    mutable int texture_height_ = 0;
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
        return Rml::MakeShared<ArtDecorator>(g_path, g_shift);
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

int ui_art_set(const std::string &path, float shift) {
    g_path = path;
    g_shift = shift;
    return ++g_number;
}
