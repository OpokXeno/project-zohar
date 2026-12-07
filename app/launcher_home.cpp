#include "launcher_home.h"

#include "ui_strings.h"
#include "zohar/zi.h"
#include "zohar/zlog.h"
#include "zohar/zui.h"

#include <RmlUi/Core.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <system_error>

namespace {

enum Move { MOVE_NONE = 0, MOVE_UP, MOVE_DOWN, MOVE_LEFT, MOVE_RIGHT, MOVE_SELECT };

/* A held direction repeats like a held key: first after 0.4 s, then every 0.12 s. */
const uint64_t kRepeatFirstNs = 400000000ull, kRepeatNextNs = 120000000ull;
/* A chosen menu entry dips for a moment (.is-pressed). */
const uint64_t kPressNs = 120000000ull;
/* The left stick counts as a direction past half its travel. */
const int kStickPress = 16384;

int source_code(const char *text) {
    ZiBinding b = {};
    return zi_source_parse(text, &b) == Z_OK ? b.code : -1;
}

struct Codes {
    int up, down, left, right, enter, keypad_enter, space;
    int pad_up, pad_down, pad_left, pad_right, pad_south;
    int axis_x, axis_y;
};

Codes read_codes() {
    Codes c = {};
    c.up = source_code("key:Up");
    c.down = source_code("key:Down");
    c.left = source_code("key:Left");
    c.right = source_code("key:Right");
    c.enter = source_code("key:Return");
    c.keypad_enter = source_code("key:KeypadEnter");
    c.space = source_code("key:Space");
    c.pad_up = source_code("pad:dpup");
    c.pad_down = source_code("pad:dpdown");
    c.pad_left = source_code("pad:dpleft");
    c.pad_right = source_code("pad:dpright");
    c.pad_south = source_code("pad:south");
    c.axis_x = source_code("axis:leftx+");
    c.axis_y = source_code("axis:lefty+");
    return c;
}

/* The fonts of ui/launcher.rcss: file, family, weight. Questrial also gives the symbols. */
struct FontFile {
    const char *file, *family;
    int weight;
    bool fallback;
};
const FontFile kFonts[] = {
    {"Orbitron-Bold.ttf", "Orbitron", 700, false},
    {"Orbitron-Black.ttf", "Orbitron", 900, false},
    {"Questrial-Regular.ttf", "Questrial", 400, true},
    {"SairaSemiCondensed-Medium.ttf", "Saira", 500, false},
    {"SairaSemiCondensed-SemiBold.ttf", "Saira", 600, false},
    {"SairaSemiCondensed-Bold.ttf", "Saira", 700, false},
};

const char *const kMenuIds[] = {"play", "settings", "mods", "quit"};
const HomeAction kMenuActions[] = {HOME_PLAY, HOME_SETTINGS, HOME_MODS, HOME_QUIT};

} // namespace

struct LauncherHome;

namespace {

/* The pointer: pointing at a menu entry focuses it, a click chooses it; a click on an episode
 * selects it. */
class PointerListener : public Rml::EventListener {
  public:
    explicit PointerListener(LauncherHome *home) : home_(home) {}
    void ProcessEvent(Rml::Event &event) override;

  private:
    LauncherHome *home_;
};

} // namespace

struct LauncherHome {
    Zui *ui = nullptr;
    Rml::Context *context = nullptr;
    Rml::ElementDocument *document = nullptr;
    PointerListener *listener = nullptr;
    int log = 0;
    Codes codes = {};
    std::string art_folder; /* the player's own art, beside the program */

    std::vector<HomeEpisode> episodes;
    int selected = 0;
    std::string status, texts_language;
    HomeAction action = HOME_NONE;

    Move held = MOVE_NONE; /* a held key or button, repeated */
    uint64_t repeat_ns = 0;
    Move stick = MOVE_NONE;
    int stick_x = 0, stick_y = 0;
    Rml::Element *pressed = nullptr;
    uint64_t pressed_until = 0;
    int pad_family = -1; /* the last gamepad used, -1 the keyboard */
};

namespace {

void set_text(Rml::ElementDocument *d, const char *id, const std::string &text) {
    if (Rml::Element *e = d->GetElementById(id)) {
        const Rml::String escaped = Rml::StringUtilities::EncodeRml(text);
        if (e->GetInnerRML() != escaped)
            e->SetInnerRML(escaped);
    }
}

/* 1rem is 1% of the width at 16:9, less when the window is taller. Font effects take whole pixels
 * only, so their sizes are worked out here as variables: --fx-0-6 is 0.6rem in pixels. */
void apply_scale(LauncherHome *h, int width, int height) {
    const float unit = std::min(static_cast<float>(width) / 100.0f, static_cast<float>(height) * 1.778f / 100.0f);
    h->document->SetProperty("font-size", Rml::CreateString("%.3fpx", static_cast<double>(unit)));
    const struct {
        const char *name;
        float rem;
    } kEffects[] = {{"--fx-0-15", 0.15f}, {"--fx-0-2", 0.2f}, {"--fx-0-3", 0.3f},
                    {"--fx-0-6", 0.6f},   {"--fx-0-9", 0.9f}, {"--fx-1-9", 1.9f}};
    for (const auto &e : kEffects)
        h->document->SetProperty(e.name,
                                 Rml::CreateString("%dpx", std::max(1, static_cast<int>(std::lround(e.rem * unit)))));
}

void show_art(LauncherHome *h) {
    bool exists = false;
    if (h->selected >= 0 && h->selected < static_cast<int>(h->episodes.size()) && !h->art_folder.empty()) {
        const std::string &id = h->episodes[static_cast<size_t>(h->selected)].id;
        std::error_code ec;
        exists = std::filesystem::is_regular_file(h->art_folder + id + ".png", ec);
        /* Paths in the style sheet are relative to the document, which is in ui/. */
        if (exists)
            h->document->GetElementById("art")->SetProperty("decorator",
                                                            "image(\"../art/" + id + ".png\" cover right top)");
    }
    h->document->SetClass("has-art", exists);
}

void mark_selected(LauncherHome *h) {
    Rml::Element *list = h->document->GetElementById("episodes");
    for (int i = 0; i < list->GetNumChildren(); i++)
        list->GetChild(i)->SetClass("is-selected", i == h->selected);
    show_art(h);
}

void select_step(LauncherHome *h, int step) {
    const int count = static_cast<int>(h->episodes.size());
    for (int next = h->selected + step; next >= 0 && next < count; next += step) {
        if (h->episodes[static_cast<size_t>(next)].selectable) {
            h->selected = next;
            mark_selected(h);
            return;
        }
    }
}

void choose(LauncherHome *h, Rml::Element *item) {
    for (int i = 0; i < 4; i++) {
        if (item && item->GetId() == kMenuIds[i]) {
            item->SetClass("is-pressed", true);
            h->pressed = item;
            h->pressed_until = zp_time_ns() + kPressNs;
            h->action = kMenuActions[i];
        }
    }
}

void press_key(Rml::Context *c, Rml::Input::KeyIdentifier key) {
    c->ProcessKeyDown(key, 0);
    c->ProcessKeyUp(key, 0);
}

void do_move(LauncherHome *h, Move move) {
    switch (move) {
    case MOVE_UP: select_step(h, -1); break;
    case MOVE_DOWN: select_step(h, 1); break;
    /* Left and right move the focus along the menu (nav: horizontal in the style sheet). */
    case MOVE_LEFT: press_key(h->context, Rml::Input::KI_LEFT); break;
    case MOVE_RIGHT: press_key(h->context, Rml::Input::KI_RIGHT); break;
    case MOVE_SELECT: choose(h, h->context->GetFocusElement()); break;
    case MOVE_NONE: break;
    }
}

void start_held(LauncherHome *h, Move move) {
    do_move(h, move);
    if (move == MOVE_SELECT)
        return;
    h->held = move;
    h->repeat_ns = zp_time_ns() + kRepeatFirstNs;
}

void stop_held(LauncherHome *h, Move move) {
    if (h->held == move)
        h->held = MOVE_NONE;
}

Move key_move(const Codes &c, int code) {
    if (code == c.up)
        return MOVE_UP;
    if (code == c.down)
        return MOVE_DOWN;
    if (code == c.left)
        return MOVE_LEFT;
    if (code == c.right)
        return MOVE_RIGHT;
    if (code == c.enter || code == c.keypad_enter || code == c.space)
        return MOVE_SELECT;
    return MOVE_NONE;
}

Move pad_move(const Codes &c, int code) {
    if (code == c.pad_up)
        return MOVE_UP;
    if (code == c.pad_down)
        return MOVE_DOWN;
    if (code == c.pad_left)
        return MOVE_LEFT;
    if (code == c.pad_right)
        return MOVE_RIGHT;
    if (code == c.pad_south)
        return MOVE_SELECT;
    return MOVE_NONE;
}

/* The name of the choosing button in the bar, for the device used last. */
const char *select_key(int family) {
    switch (family) {
    case -1: return "Enter";
    case ZP_GAMEPAD_SHAPES: return "\xE2\x9C\x95"; /* the cross */
    case ZP_GAMEPAD_NINTENDO: return "B";
    default: return "A";
    }
}

void PointerListener::ProcessEvent(Rml::Event &event) {
    Rml::Element *target = event.GetTargetElement();
    while (target && !target->IsClassSet("menu-item") && !target->IsClassSet("episode"))
        target = target->GetParentNode();
    if (!target)
        return;
    if (target->IsClassSet("menu-item")) {
        if (event.GetId() == Rml::EventId::Mouseover)
            target->Focus();
        else if (event.GetId() == Rml::EventId::Click)
            choose(home_, target);
        return;
    }
    if (event.GetId() != Rml::EventId::Click)
        return;
    Rml::Element *list = target->GetParentNode();
    for (int i = 0; list && i < list->GetNumChildren(); i++) {
        if (list->GetChild(i) == target && home_->episodes[static_cast<size_t>(i)].selectable) {
            home_->selected = i;
            mark_selected(home_);
        }
    }
}

void rebuild_list(LauncherHome *h) {
    Rml::Element *list = h->document->GetElementById("episodes");
    while (list->GetNumChildren() > 0)
        list->RemoveChild(list->GetChild(0));
    for (const HomeEpisode &e : h->episodes) {
        Rml::ElementPtr item = h->document->CreateElement("div");
        item->SetClass("episode", true);
        item->SetClass("disabled", !e.selectable);
        item->SetInnerRML("<div class=\"rim\"/><div class=\"plate\"/><span class=\"episode-title\">" +
                          Rml::StringUtilities::EncodeRml(e.title) + "</span><span class=\"episode-sub\">" +
                          Rml::StringUtilities::EncodeRml(e.state) + "</span>");
        list->AppendChild(std::move(item));
    }
}

} // namespace

LauncherHome *home_create(ZrGpuDevice *gpu, int width, int height, int log) {
    char folder[1024];
    if (zp_path(ZP_PATH_EXECUTABLE, folder, sizeof(folder)) != Z_OK)
        return nullptr;
    const std::string base = folder;
    Zui *ui = zui_create(gpu, width, height);
    if (!ui)
        return nullptr;
    for (const FontFile &f : kFonts) {
        const std::string path = base + "ui/fonts/" + f.file;
        if (zui_load_font(path.c_str(), f.family, f.weight, f.fallback) != Z_OK)
            zlog_write(log, ZLOG_WARN, "the font %s could not be loaded", path.c_str());
    }
    Rml::Context *context = static_cast<Rml::Context *>(zui_rml_context(ui));
    Rml::ElementDocument *document = context->LoadDocument(base + "ui/launcher.rml");
    if (!document) {
        zlog_write(log, ZLOG_WARN, "ui/launcher.rml could not be loaded: the launcher shows its pages only");
        zui_destroy(ui);
        return nullptr;
    }
    LauncherHome *h = new LauncherHome;
    h->ui = ui;
    h->context = context;
    h->document = document;
    h->log = log;
    h->codes = read_codes();
    h->art_folder = base + "art/";
    h->listener = new PointerListener(h);
    document->AddEventListener(Rml::EventId::Mouseover, h->listener);
    document->AddEventListener(Rml::EventId::Click, h->listener);
    set_text(document, "version", ZOHAR_VERSION);
    apply_scale(h, width, height);
    document->Show();
    home_reset_focus(h);
    return h;
}

void home_destroy(LauncherHome *h) {
    if (!h)
        return;
    h->document->RemoveEventListener(Rml::EventId::Mouseover, h->listener);
    h->document->RemoveEventListener(Rml::EventId::Click, h->listener);
    h->document->Close();
    zui_destroy(h->ui);
    delete h->listener;
    delete h;
}

void home_resize(LauncherHome *h, int width, int height) {
    zui_resize(h->ui, width, height);
    apply_scale(h, width, height);
}

bool home_event(LauncherHome *h, const ZpEvent *event) {
    const Codes &c = h->codes;
    switch (event->type) {
    case ZP_EVENT_KEY_DOWN: {
        const Move move = key_move(c, event->a);
        if (move == MOVE_NONE)
            return false;
        h->pad_family = -1;
        /* The system repeats a held key itself. */
        do_move(h, move);
        return true;
    }
    case ZP_EVENT_GAMEPAD_BUTTON: {
        const Move move = pad_move(c, event->b);
        if (move == MOVE_NONE)
            return false;
        h->pad_family = zp_gamepad_family(event->a);
        if (event->c)
            start_held(h, move);
        else
            stop_held(h, move);
        return true;
    }
    case ZP_EVENT_GAMEPAD_AXIS: {
        if (event->b != c.axis_x && event->b != c.axis_y)
            return false;
        /* The stick's direction is the axis pushed furthest; only a change of direction acts. */
        (event->b == c.axis_x ? h->stick_x : h->stick_y) = event->c;
        const int x = h->stick_x, y = h->stick_y;
        Move now = MOVE_NONE;
        if (std::abs(x) > kStickPress || std::abs(y) > kStickPress)
            now = std::abs(x) > std::abs(y) ? (x < 0 ? MOVE_LEFT : MOVE_RIGHT) : (y < 0 ? MOVE_UP : MOVE_DOWN);
        if (now != h->stick) {
            stop_held(h, h->stick);
            h->stick = now;
            if (now != MOVE_NONE) {
                h->pad_family = zp_gamepad_family(event->a);
                start_held(h, now);
            }
        }
        return true;
    }
    case ZP_EVENT_MOUSE_MOVE:
    case ZP_EVENT_MOUSE_BUTTON:
    case ZP_EVENT_MOUSE_WHEEL: zui_event(h->ui, event); return true;
    default: return false;
    }
}

void home_update(LauncherHome *h, const std::vector<HomeEpisode> &episodes, const std::string &status) {
    bool layout = episodes.size() != h->episodes.size();
    for (size_t i = 0; !layout && i < episodes.size(); i++)
        layout = episodes[i].title != h->episodes[i].title || episodes[i].state != h->episodes[i].state ||
                 episodes[i].selectable != h->episodes[i].selectable || episodes[i].id != h->episodes[i].id;
    if (layout) {
        h->episodes = episodes;
        rebuild_list(h);
        if (h->selected >= static_cast<int>(episodes.size()) ||
            (h->selected >= 0 && !episodes[static_cast<size_t>(h->selected)].selectable)) {
            h->selected = -1;
            select_step(h, 1);
        }
        mark_selected(h);
    }
    set_text(h->document, "play-text", ui_text("launcher.play"));
    set_text(h->document, "settings-text", ui_text("launcher.settings"));
    set_text(h->document, "mods-text", ui_text("launcher.mods"));
    set_text(h->document, "quit-text", ui_text("launcher.quit"));
    set_text(h->document, "prompt-episode", ui_text("launcher.home.change_episode"));
    set_text(h->document, "prompt-select", ui_text("launcher.home.select"));
    set_text(h->document, "select-key", select_key(h->pad_family));
    set_text(h->document, "status", status);
}

int home_selected(const LauncherHome *h) {
    return h->selected;
}

HomeAction home_take_action(LauncherHome *h) {
    const HomeAction action = h->action;
    h->action = HOME_NONE;
    return action;
}

void home_reset_focus(LauncherHome *h) {
    if (Rml::Element *play = h->document->GetElementById("play"))
        play->Focus();
    h->held = MOVE_NONE;
    h->stick = MOVE_NONE;
}

const ZrGpuStyledList *home_build(LauncherHome *h) {
    const uint64_t now = zp_time_ns();
    if (h->held != MOVE_NONE && now >= h->repeat_ns) {
        do_move(h, h->held);
        h->repeat_ns = now + kRepeatNextNs;
    }
    if (h->pressed && now >= h->pressed_until) {
        h->pressed->SetClass("is-pressed", false);
        h->pressed = nullptr;
    }
    return zui_build(h->ui);
}
