#include "ui_plate.h"

#include <RmlUi/Core.h>

#include <algorithm>
#include <vector>

/* The selected episode's name plate and its rim, as the design demo cuts them with clip-path (which
 * RmlUi lacks). Sizes are in rem, the document's font size, as in the demo:
 *
 *   plate  polygon(a r, 100% 0, 100% 100%, 0 100%)                       the top slopes up to the right
 *   rim    polygon(a 0, 100% 0, e+a r, e 100%, 0 100%)                   on a box e wider on the left
 *
 * with a = 1.4rem (the slant), r = 0.25rem (the rise of the top) and e = 0.45rem (the rim's width on
 * the slant). The rim's lower edge is the plate's top, so it thins out to nothing at the right. Each
 * is filled with the demo's horizontal gradient: the shape is cut into strips at the gradient's
 * stops, and the colours of the strips' corners blend linearly, which is the gradient exactly. */

namespace {

const float kSlant = 1.4f, kRise = 0.25f, kEdge = 0.45f;

struct Stop {
    float at;
    Rml::Colourb colour;
};

/* --plate and --plate-edge of the demo. */
const std::vector<Stop> kPlateStops = {{0.0f, {0x4a, 0x1c, 0xb0, 255}},
                                       {0.18f, {0x3c, 0x0b, 0x8e, 255}},
                                       {0.55f, {0x36, 0x10, 0x7a, 255}},
                                       {0.80f, {0x2a, 0x18, 0x68, 255}},
                                       {1.0f, {36, 29, 104, 0}}};
const std::vector<Stop> kRimStops = {{0.0f, {0x6a, 0x22, 0xe0, 255}},
                                     {0.50f, {0x5a, 0x14, 0xc9, 255}},
                                     {0.85f, {90, 20, 201, 179}},
                                     {1.0f, {90, 20, 201, 77}}};

using Polygon = std::vector<Rml::Vector2f>;

Rml::Colourb colour_at(const std::vector<Stop> &stops, float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    for (size_t i = 1; i < stops.size(); i++) {
        if (t <= stops[i].at) {
            const Stop &a = stops[i - 1], &b = stops[i];
            const float f = b.at > a.at ? (t - a.at) / (b.at - a.at) : 0.0f;
            auto mix = [f](Rml::byte x, Rml::byte y) {
                return static_cast<Rml::byte>(static_cast<float>(x) +
                                              (static_cast<float>(y) - static_cast<float>(x)) * f + 0.5f);
            };
            return {mix(a.colour.red, b.colour.red), mix(a.colour.green, b.colour.green),
                    mix(a.colour.blue, b.colour.blue), mix(a.colour.alpha, b.colour.alpha)};
        }
    }
    return stops.back().colour;
}

/* The part of a convex polygon with x0 <= x <= x1. */
Polygon clip_x(const Polygon &in, float x0, float x1) {
    Polygon out = in;
    for (int side = 0; side < 2; side++) {
        Polygon next;
        const float edge = side == 0 ? x0 : x1;
        auto inside = [&](const Rml::Vector2f &p) { return side == 0 ? p.x >= edge : p.x <= edge; };
        for (size_t i = 0; i < out.size(); i++) {
            const Rml::Vector2f &p = out[i], &q = out[(i + 1) % out.size()];
            if (inside(p))
                next.push_back(p);
            if (inside(p) != inside(q)) {
                const float f = (edge - p.x) / (q.x - p.x);
                next.push_back({edge, p.y + (q.y - p.y) * f});
            }
        }
        out = std::move(next);
        if (out.size() < 3)
            return {};
    }
    return out;
}

/* Adds convex pieces to the mesh, coloured by the gradient across width. */
void fill(Rml::Mesh &mesh, const std::vector<Polygon> &pieces, const std::vector<Stop> &stops, float width,
          float opacity) {
    for (const Polygon &piece : pieces) {
        for (size_t s = 1; s < stops.size(); s++) {
            const Polygon strip = clip_x(piece, stops[s - 1].at * width, stops[s].at * width);
            if (strip.empty())
                continue;
            const int first = static_cast<int>(mesh.vertices.size());
            for (const Rml::Vector2f &p : strip) {
                Rml::Vertex v;
                v.position = p;
                v.colour = colour_at(stops, width > 0 ? p.x / width : 0.0f).ToPremultiplied(opacity);
                v.tex_coord = {0, 0};
                mesh.vertices.push_back(v);
            }
            for (size_t i = 1; i + 1 < strip.size(); i++) {
                mesh.indices.push_back(first);
                mesh.indices.push_back(first + static_cast<int>(i));
                mesh.indices.push_back(first + static_cast<int>(i) + 1);
            }
        }
    }
}

class PlateDecorator : public Rml::Decorator {
  public:
    explicit PlateDecorator(bool rim) : rim_(rim) {}

    Rml::DecoratorDataHandle GenerateElementData(Rml::Element *element, Rml::BoxArea) const override {
        const Rml::Vector2f size = element->GetBox().GetSize(Rml::BoxArea::Border);
        Rml::ElementDocument *document = element->GetOwnerDocument();
        const float rem = document ? document->GetComputedValues().font_size() : 16.0f;
        const float a = kSlant * rem, r = kRise * rem, e = kEdge * rem, w = size.x, h = size.y;
        std::vector<Polygon> pieces;
        if (rim_) {
            pieces.push_back({{a, 0}, {w, 0}, {e + a, r}});         /* along the top, thinning out */
            pieces.push_back({{a, 0}, {e + a, r}, {e, h}, {0, h}}); /* along the slant */
        } else {
            pieces.push_back({{a, r}, {w, 0}, {w, h}, {0, h}});
        }
        Rml::Mesh mesh;
        fill(mesh, pieces, rim_ ? kRimStops : kPlateStops, w, element->GetComputedValues().opacity());
        Rml::RenderManager *render = element->GetRenderManager();
        if (!render)
            return INVALID_DECORATORDATAHANDLE;
        return reinterpret_cast<Rml::DecoratorDataHandle>(new Rml::Geometry(render->MakeGeometry(std::move(mesh))));
    }

    void ReleaseElementData(Rml::DecoratorDataHandle data) const override {
        delete reinterpret_cast<Rml::Geometry *>(data);
    }

    void RenderElement(Rml::Element *element, Rml::DecoratorDataHandle data) const override {
        reinterpret_cast<Rml::Geometry *>(data)->Render(element->GetAbsoluteOffset(Rml::BoxArea::Border));
    }

  private:
    bool rim_;
};

class PlateInstancer : public Rml::DecoratorInstancer {
  public:
    explicit PlateInstancer(bool rim) : rim_(rim) {}
    Rml::SharedPtr<Rml::Decorator> InstanceDecorator(const Rml::String &, const Rml::PropertyDictionary &,
                                                     const Rml::DecoratorInstancerInterface &) override {
        return Rml::MakeShared<PlateDecorator>(rim_);
    }

  private:
    bool rim_;
};

} // namespace

void ui_plate_register() {
    static PlateInstancer plate(false), rim(true);
    Rml::Factory::RegisterDecoratorInstancer("zohar-plate", &plate);
    Rml::Factory::RegisterDecoratorInstancer("zohar-plate-rim", &rim);
}
