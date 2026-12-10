#include "ui_plate.h"

#include <RmlUi/Core.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <utility>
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

/* The edge of a list fades into the background: the body's background is painted over it, full at the edge
 * and nothing at the other end. The colours are those of the body in ui/launcher.rcss: #090e24, and over it
 * radial-gradient(closest-side, #00000000 35%, #010208b3 130%). flat: the window over a game, which has the
 * first colour alone. */
class EdgeDecorator : public Rml::Decorator {
  public:
    EdgeDecorator(bool above, bool flat) : above_(above), flat_(flat) {}

    Rml::DecoratorDataHandle GenerateElementData(Rml::Element *, Rml::BoxArea) const override {
        return reinterpret_cast<Rml::DecoratorDataHandle>(new Data);
    }
    void ReleaseElementData(Rml::DecoratorDataHandle data) const override { delete reinterpret_cast<Data *>(data); }

    void RenderElement(Rml::Element *element, Rml::DecoratorDataHandle handle) const override {
        Data *data = reinterpret_cast<Data *>(handle);
        const Rml::Vector2f at = element->GetAbsoluteOffset(Rml::BoxArea::Border);
        const Rml::Vector2f size = element->GetBox().GetSize(Rml::BoxArea::Border);
        const Rml::Vector2f window(element->GetContext()->GetDimensions());
        Rml::RenderManager *render = element->GetRenderManager();
        if (!render || window.x <= 0 || window.y <= 0)
            return;
        /* The colours depend on the place in the window. */
        if (at != data->at || size != data->size || window != data->window) {
            data->at = at;
            data->size = size;
            data->window = window;
            data->geometry = render->MakeGeometry(mesh(at, size, window));
        }
        data->geometry.Render(at);
    }

  private:
    struct Data {
        Rml::Vector2f at, size, window;
        Rml::Geometry geometry;
    };

    Rml::Mesh mesh(Rml::Vector2f at, Rml::Vector2f size, Rml::Vector2f window) const {
        const int columns = 32, rows = 6;
        Rml::Mesh mesh;
        for (int y = 0; y <= rows; y++) {
            for (int x = 0; x <= columns; x++) {
                const Rml::Vector2f part(static_cast<float>(x) / columns, static_cast<float>(y) / rows);
                const Rml::Vector2f p(part.x * size.x, part.y * size.y);
                const float dx = (at.x + p.x) / window.x * 2.0f - 1.0f, dy = (at.y + p.y) / window.y * 2.0f - 1.0f;
                const float dark = flat_ ? 0.0f :
                    std::clamp((std::sqrt(dx * dx + dy * dy) - 0.35f) / 0.95f, 0.0f, 1.0f) * (0xb3 / 255.0f);
                const float cover = above_ ? 1.0f - part.y : part.y;
                const auto channel = [&](int base, int edge) {
                    const float c = static_cast<float>(base) + static_cast<float>(edge - base) * dark;
                    return static_cast<Rml::byte>(c * cover + 0.5f);
                };
                Rml::Vertex v;
                v.position = p;
                v.colour = Rml::ColourbPremultiplied(channel(0x09, 0x01), channel(0x0e, 0x02), channel(0x24, 0x08),
                                                     static_cast<Rml::byte>(cover * 255.0f + 0.5f));
                v.tex_coord = {0, 0};
                mesh.vertices.push_back(v);
                if (x == columns || y == rows)
                    continue;
                const int i = y * (columns + 1) + x, below = i + columns + 1;
                for (int corner : {i, i + 1, below, i + 1, below + 1, below})
                    mesh.indices.push_back(corner);
            }
        }
        return mesh;
    }

    bool above_, flat_;
};

class EdgeInstancer : public Rml::DecoratorInstancer {
  public:
    EdgeInstancer(bool above, bool flat) : above_(above), flat_(flat) {}
    Rml::SharedPtr<Rml::Decorator> InstanceDecorator(const Rml::String &, const Rml::PropertyDictionary &,
                                                     const Rml::DecoratorInstancerInterface &) override {
        return Rml::MakeShared<EdgeDecorator>(above_, flat_);
    }

  private:
    bool above_, flat_;
};

/* ---- The glow around a box and the line and glow inside it ----
 *
 * RCSS has box-shadow for these, with two drawbacks: RmlUi paints an element's decorators over its inset
 * shadows, and it draws every shadow to a picture of its own first. Here they are meshes: rounded outlines
 * one inside the other, with the strength that a browser's blur has at that distance from the edge. */

const int kCorner = 8; /* pieces of each rounded corner */

/* The outline of a rounded box of size, grown by grow on every side, inwards when negative. */
void outline(Rml::Mesh &mesh, Rml::Vector2f at, Rml::Vector2f size, float radius, float grow,
             Rml::ColourbPremultiplied colour) {
    const float most = std::min(size.x, size.y) * 0.5f;
    grow = std::max(grow, -most);
    const float r = std::clamp(std::min(radius, most) + grow, 0.0f, most + std::max(grow, 0.0f));
    const float left = at.x - grow, top = at.y - grow;
    const float right = at.x + size.x + grow, bottom = at.y + size.y + grow;
    const Rml::Vector2f centres[4] = {
        {right - r, top + r}, {right - r, bottom - r}, {left + r, bottom - r}, {left + r, top + r}};
    for (int corner = 0; corner < 4; corner++) {
        for (int i = 0; i <= kCorner; i++) {
            const float angle = (static_cast<float>(corner - 1) + static_cast<float>(i) / kCorner) * 1.57079633f;
            Rml::Vertex v;
            v.position = centres[corner] + Rml::Vector2f(std::cos(angle), std::sin(angle)) * r;
            v.colour = colour;
            v.tex_coord = {0, 0};
            mesh.vertices.push_back(v);
        }
    }
}

/* Fills between the last two outlines of the mesh. */
void join(Rml::Mesh &mesh) {
    const int points = 4 * (kCorner + 1);
    const int b = static_cast<int>(mesh.vertices.size()) - points, a = b - points;
    for (int i = 0; i < points; i++) {
        const int next = (i + 1) % points;
        for (int corner : {a + i, a + next, b + i, a + next, b + next, b + i})
            mesh.indices.push_back(corner);
    }
}

/* The strength of a blurred edge at a distance from it: blur is the CSS one, twice the deviation. across:
 * the size of the box that casts it, which a thin one shows. */
float blurred(float distance, float blur, float across) {
    const float scale = std::max(blur, 0.01f) * 0.5f * 1.41421356f;
    return 0.5f * (std::erfc(distance / scale) - std::erfc((distance + across) / scale));
}

struct Halo {
    Rml::NumericValue line, blur;
    Rml::Colourb line_colour, glow_colour;
};

class HaloDecorator : public Rml::Decorator {
  public:
    HaloDecorator(bool inside, const Halo &halo) : inside_(inside), halo_(halo) {}

    Rml::DecoratorDataHandle GenerateElementData(Rml::Element *element, Rml::BoxArea) const override {
        Rml::RenderManager *render = element->GetRenderManager();
        if (!render)
            return INVALID_DECORATORDATAHANDLE;
        const Rml::ComputedValues &style = element->GetComputedValues();
        const float opacity = style.opacity();
        const float blur = element->ResolveNumericValue(halo_.blur, 0.0f);
        const float border = element->GetBox().GetEdge(Rml::BoxArea::Border, Rml::BoxEdge::Left);
        const auto glow = [&](float strength) {
            return halo_.glow_colour.ToPremultiplied(opacity * strength);
        };
        const int steps = 10;
        Rml::Mesh mesh;
        if (inside_) {
            const Rml::Vector2f at(border, border), size = element->GetBox().GetSize(Rml::BoxArea::Padding);
            const float radius = std::max(0.0f, style.border_top_left_radius() - border);
            const float most = std::min(size.x, size.y) * 0.5f, reach = std::min(blur * 1.5f, most);
            for (int i = 0; blur > 0.0f && i <= steps; i++) {
                const float d = reach * static_cast<float>(i) / steps;
                outline(mesh, at, size, radius, -d, glow(blurred(d, blur, 1e6f)));
                if (i > 0)
                    join(mesh);
            }
            const Rml::ColourbPremultiplied line = halo_.line_colour.ToPremultiplied(opacity);
            outline(mesh, at, size, radius, 0.0f, line);
            outline(mesh, at, size, radius, -element->ResolveNumericValue(halo_.line, 0.0f), line);
            join(mesh);
        } else {
            const Rml::Vector2f size = element->GetBox().GetSize(Rml::BoxArea::Border);
            for (int i = 0; i <= steps; i++) {
                const float d = blur * 1.5f * static_cast<float>(i) / steps;
                outline(mesh, {0, 0}, size, style.border_top_left_radius(), d,
                        glow(i == steps ? 0.0f : blurred(d, blur, std::min(size.x, size.y))));
                if (i > 0)
                    join(mesh);
            }
        }
        return reinterpret_cast<Rml::DecoratorDataHandle>(new Rml::Geometry(render->MakeGeometry(std::move(mesh))));
    }

    void ReleaseElementData(Rml::DecoratorDataHandle data) const override {
        delete reinterpret_cast<Rml::Geometry *>(data);
    }

    void RenderElement(Rml::Element *element, Rml::DecoratorDataHandle data) const override {
        reinterpret_cast<Rml::Geometry *>(data)->Render(element->GetAbsoluteOffset(Rml::BoxArea::Border));
    }

  private:
    bool inside_;
    Halo halo_;
};

/* zohar-halo(BLUR COLOUR) around the box, zohar-inset(LINE COLOUR BLUR COLOUR) inside it. */
class HaloInstancer : public Rml::DecoratorInstancer {
  public:
    explicit HaloInstancer(bool inside) : inside_(inside) {
        if (inside) {
            line_ = RegisterProperty("line", "0px").AddParser("length").GetId();
            line_colour_ = RegisterProperty("line-colour", "transparent").AddParser("color").GetId();
        }
        blur_ = RegisterProperty("blur", "0px").AddParser("length").GetId();
        glow_colour_ = RegisterProperty("glow-colour", "transparent").AddParser("color").GetId();
        RegisterShorthand("decorator", inside ? "line, line-colour, blur, glow-colour" : "blur, glow-colour",
                          Rml::ShorthandType::FallThrough);
    }

    Rml::SharedPtr<Rml::Decorator> InstanceDecorator(const Rml::String &, const Rml::PropertyDictionary &properties,
                                                     const Rml::DecoratorInstancerInterface &) override {
        Halo halo;
        if (inside_) {
            halo.line = properties.GetProperty(line_)->GetNumericValue();
            halo.line_colour = properties.GetProperty(line_colour_)->Get<Rml::Colourb>();
        }
        halo.blur = properties.GetProperty(blur_)->GetNumericValue();
        halo.glow_colour = properties.GetProperty(glow_colour_)->Get<Rml::Colourb>();
        return Rml::MakeShared<HaloDecorator>(inside_, halo);
    }

  private:
    bool inside_;
    Rml::PropertyId line_ = Rml::PropertyId::Invalid, line_colour_ = Rml::PropertyId::Invalid;
    Rml::PropertyId blur_, glow_colour_;
};

} // namespace

void ui_plate_register() {
    /* Made anew each time RmlUi starts: what they register refers to parts of it that end with it. */
    static std::vector<std::unique_ptr<Rml::DecoratorInstancer>> made;
    made.clear();
    const auto add = [](const char *name, std::unique_ptr<Rml::DecoratorInstancer> instancer) {
        Rml::Factory::RegisterDecoratorInstancer(name, instancer.get());
        made.push_back(std::move(instancer));
    };
    add("zohar-plate", std::make_unique<PlateInstancer>(false));
    add("zohar-plate-rim", std::make_unique<PlateInstancer>(true));
    add("zohar-edge-above", std::make_unique<EdgeInstancer>(true, false));
    add("zohar-edge-below", std::make_unique<EdgeInstancer>(false, false));
    add("zohar-edge-above-flat", std::make_unique<EdgeInstancer>(true, true));
    add("zohar-edge-below-flat", std::make_unique<EdgeInstancer>(false, true));
    add("zohar-halo", std::make_unique<HaloInstancer>(false));
    add("zohar-inset", std::make_unique<HaloInstancer>(true));
}
