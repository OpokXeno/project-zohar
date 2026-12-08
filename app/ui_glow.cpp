/* The picture RmlUi's own glow() makes with no outline, made in a small part of its time. RmlUi blurs
 * every letter of a font again for each new text size, and while a window is resized the text has a new
 * size every few pixels: with glow() such a frame took up to 0.3 s, and the window followed the pointer
 * in jerks. Here each pass adds whole weighted rows, which the compiler turns into vector code, and
 * leaves out the empty rows around the letter. */
#include "ui_glow.h"

#include <RmlUi/Core.h>
#include <RmlUi/Core/FontEffect.h>
#include <RmlUi/Core/FontEffectInstancer.h>
#include <RmlUi/Core/FontGlyph.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>

namespace {

/* The most blur, in pixels: more than the style sheet asks for on an 8K display. */
const int kMostBlur = 256;

class Glow : public Rml::FontEffect {
  public:
    Glow(int blur, Rml::Vector2i offset) : blur_(std::clamp(blur, 0, kMostBlur)), offset_(offset) {
        SetLayer(Layer::Back);
        /* Falls by the same part with each pixel, at the rate of glow(), and adds up to 1. */
        const float deviation = blur_ == 0 ? 1.0f : 0.4f * static_cast<float>(blur_);
        float sum = 0.0f;
        for (int i = -blur_; i <= blur_; i++) {
            weights_.push_back(std::exp(-std::fabs(static_cast<float>(i)) / (std::sqrt(2.0f) * deviation)));
            sum += weights_.back();
        }
        for (float &weight : weights_)
            weight /= sum;
    }

    bool HasUniqueTexture() const override { return true; }

    bool GetGlyphMetrics(Rml::Vector2i &origin, Rml::Vector2i &dimensions, const Rml::FontGlyph &) const override {
        if (dimensions.x <= 0 || dimensions.y <= 0)
            return false;
        origin += offset_ - Rml::Vector2i(blur_);
        dimensions += Rml::Vector2i(2 * blur_);
        return true;
    }

    void GenerateGlyphTexture(Rml::byte *out, Rml::Vector2i size, int stride,
                              const Rml::FontGlyph &glyph) const override {
        const int letter_w = glyph.bitmap_dimensions.x, letter_h = glyph.bitmap_dimensions.y;
        if (!glyph.bitmap_data || size.x < letter_w + 2 * blur_)
            return;
        const bool coloured = glyph.color_format == Rml::ColorFormat::RGBA8;
        const size_t width = static_cast<size_t>(size.x);
        /* Along the rows: the letter's row added once for each weight, a pixel further each time. */
        std::vector<float> rows(width * static_cast<size_t>(letter_h), 0.0f), source(static_cast<size_t>(letter_w));
        for (int y = 0; y < letter_h; y++) {
            for (int x = 0; x < letter_w; x++) {
                const int at = y * letter_w + x;
                source[static_cast<size_t>(x)] = glyph.bitmap_data[coloured ? at * 4 + 3 : at];
            }
            float *row = &rows[static_cast<size_t>(y) * width];
            for (size_t k = 0; k < weights_.size(); k++)
                add_row(row + k, source.data(), weights_[k], letter_w);
            for (size_t x = 0; x < width; x++)
                row[x] = std::floor(std::min(row[x], 255.0f));
        }
        /* Down the columns: the rows of the letter that each row of the picture is in reach of. */
        std::vector<float> sum(width);
        for (int y = 0; y < size.y; y++) {
            std::fill(sum.begin(), sum.end(), 0.0f);
            for (int from = std::max(0, y - 2 * blur_); from <= std::min(letter_h - 1, y); from++)
                add_row(sum.data(), &rows[static_cast<size_t>(from) * width], weights_[static_cast<size_t>(y - from)],
                        size.x);
            Rml::byte *pixel = out + y * stride;
            for (size_t x = 0; x < width; x++, pixel += 4)
                pixel[0] = pixel[1] = pixel[2] = pixel[3] = static_cast<Rml::byte>(std::min(sum[x], 255.0f));
        }
    }

  private:
    static void add_row(float *__restrict to, const float *__restrict from, float weight, int count) {
        for (int i = 0; i < count; i++)
            to[i] += from[i] * weight;
    }

    int blur_;
    Rml::Vector2i offset_;
    std::vector<float> weights_; /* from -blur_ to blur_, the same both ways */
};

class GlowInstancer : public Rml::FontEffectInstancer {
  public:
    GlowInstancer() {
        blur_ = RegisterProperty("blur", "0px", true).AddParser("length").GetId();
        x_ = RegisterProperty("offset-x", "0px", true).AddParser("length").GetId();
        y_ = RegisterProperty("offset-y", "0px", true).AddParser("length").GetId();
        colour_ = RegisterProperty("color", "white", false).AddParser("color").GetId();
        RegisterShorthand("font-effect", "blur, offset-x, offset-y, color", Rml::ShorthandType::FallThrough);
    }

    Rml::SharedPtr<Rml::FontEffect> InstanceFontEffect(const Rml::String &,
                                                       const Rml::PropertyDictionary &properties) override {
        const auto pixels = [&properties](Rml::PropertyId id) { return properties.GetProperty(id)->Get<int>(); };
        auto glow = Rml::MakeShared<Glow>(pixels(blur_), Rml::Vector2i(pixels(x_), pixels(y_)));
        glow->SetColour(properties.GetProperty(colour_)->Get<Rml::Colourb>());
        return glow;
    }

  private:
    Rml::PropertyId blur_, x_, y_, colour_;
};

} // namespace

void ui_glow_register() {
    /* Made anew each time RmlUi starts: what they register refers to parts of it that end with it. */
    static std::unique_ptr<GlowInstancer> glow;
    glow = std::make_unique<GlowInstancer>();
    Rml::Factory::RegisterFontEffectInstancer("zohar-glow", glow.get());
}
