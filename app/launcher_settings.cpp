#include "launcher_settings.h"

#include "ui_strings.h"

#include "zohar/zi.h"

#include <RmlUi/Core.h>

#include <algorithm>
#include <cmath>

namespace {

/* A chosen row dips for a moment (.is-pressed). */
const uint64_t kPressNs = 120000000ull;
/* What can change by itself (a gamepad that is connected, a setting of a running game) is read again
 * this often, when the launcher draws at all. */
const uint64_t kReadAgainNs = 500000000ull;
/* The room kept between the focused row and the list's edges, for the fades, in rem. */
const float kScrollRoom = 3.5f;
/* The widths of a value and of a binding, in rem (ui/launcher.rcss). */
const float kValueWidth = 17.0f, kBindWidth = 13.0f;

/* A row as the document has it. */
struct Shown {
    SettingsRow row;
    Rml::Element *element = nullptr, *name = nullptr;
    Rml::Element *value = nullptr; /* the value, or the keys of a binding */
    Rml::Element *pad = nullptr;   /* the gamepad buttons of a binding */
    std::string texts[3];          /* what those three say */
    bool enabled = false;
};

} // namespace

struct LauncherSettings {
    Rml::ElementDocument *document = nullptr;
    Rml::Element *tabs = nullptr, *list = nullptr, *box = nullptr, *pane = nullptr;
    SettingsRows rows;
    std::vector<Shown> shown;
    int category = 0;
    int focus = -1; /* the index in shown of the row with the focus */
    int link = SETTINGS_LINK_NONE;
    bool stale = true;
    uint64_t read_ns = 0;
    int pressed = -1;
    uint64_t pressed_until = 0;
    int listening = -1; /* the row that waits for a key or button */
    float scroll = 0.0f; /* of the list when its edges were last looked at */
    std::string pane_title, pane_text;
};

namespace {

std::string encode(const std::string &text) {
    return Rml::StringUtilities::EncodeRml(text);
}

float rem(const LauncherSettings *s) {
    return s->document->GetComputedValues().font_size();
}

/* The accented letters of a heading as capitals: the style sheet's uppercase changes a to z alone. */
std::string accents_up(std::string text) {
    for (size_t i = 1; i < text.size(); i++) {
        const unsigned char lead = static_cast<unsigned char>(text[i - 1]), c = static_cast<unsigned char>(text[i]);
        if (lead == 0xC3 && c >= 0xA0 && c <= 0xBE && c != 0xB7) /* U+00E0 to U+00FE without the division sign */
            text[i] = static_cast<char>(c - 0x20);
    }
    return text;
}

/* The text cut to a width in pixels, with three dots when something is left out. */
std::string fitted(Rml::Element *element, std::string text, float width) {
    const auto fits = [&](const std::string &t) {
        return static_cast<float>(Rml::ElementUtilities::GetStringWidth(element, t)) <= width;
    };
    if (fits(text))
        return text;
    while (!text.empty()) {
        while (!text.empty() && (static_cast<unsigned char>(text.back()) & 0xC0) == 0x80)
            text.pop_back(); /* the later bytes of a letter */
        if (!text.empty())
            text.pop_back();
        while (!text.empty() && (text.back() == ' ' || text.back() == ','))
            text.pop_back();
        if (fits(text + "\xE2\x80\xA6"))
            break;
    }
    return text + "\xE2\x80\xA6";
}

/* Writes a text of a row where it changed. width: in rem, 0 for as long as it is. */
void write(LauncherSettings *s, Shown &shown, int which, Rml::Element *element, const std::string &text, float width,
           bool again) {
    if (!element || (!again && shown.texts[which] == text))
        return;
    shown.texts[which] = text;
    element->SetInnerRML(encode(width > 0.0f ? fitted(element, text, width * rem(s)) : text));
}

void write_pane(LauncherSettings *s) {
    std::string title, text;
    if (s->focus >= 0) {
        const SettingsRow &row = s->shown[static_cast<size_t>(s->focus)].row;
        text = settings_row_description(row);
        title = text.empty() ? "" : "\xC2\xAB " + settings_row_name(row) + " \xC2\xBB";
    }
    if (title == s->pane_title && text == s->pane_text)
        return;
    s->pane_title = title;
    s->pane_text = text;
    s->document->GetElementById("pane-title")->SetInnerRML(encode(title));
    s->document->GetElementById("pane-text")->SetInnerRML(encode(text));
    s->pane->SetClass("is-shown", !text.empty());
}

/* Brings every text and the greyed rows up to date. again: also the texts that are the same, because
 * the letters have another size. */
void write_rows(LauncherSettings *s, bool again) {
    for (int i = 0; i < s->tabs->GetNumChildren(); i++) {
        Rml::Element *label = s->tabs->GetChild(i)->GetLastChild();
        const std::string title = encode(settings_rows_category_title(i));
        if (label->GetInnerRML() != title)
            label->SetInnerRML(title);
    }
    for (size_t i = 0; i < s->shown.size(); i++) {
        Shown &r = s->shown[i];
        const std::string name = settings_row_name(r.row);
        write(s, r, 0, r.name, r.row.kind == SETTINGS_ROW_HEAD ? accents_up(name) : name, 0.0f, false);
        if (r.row.kind == SETTINGS_ROW_VALUE) {
            write(s, r, 1, r.value, settings_row_value(&s->rows, r.row), kValueWidth, again);
        } else if (r.row.kind == SETTINGS_ROW_BIND) {
            const bool waits = static_cast<int>(i) == s->listening;
            const std::string press = waits ? ui_text("launcher.options.press") : "";
            write(s, r, 1, r.value, waits ? press : settings_row_binding(&s->rows, r.row, true), kBindWidth, again);
            write(s, r, 2, r.pad, waits ? press : settings_row_binding(&s->rows, r.row, false), kBindWidth, again);
        } else if (r.row.kind == SETTINGS_ROW_BIND_HEAD) {
            write(s, r, 1, r.value, accents_up(ui_text("launcher.options.keyboard")), 0.0f, false);
            write(s, r, 2, r.pad, accents_up(ui_text("launcher.options.gamepad")), 0.0f, false);
        }
        const bool enabled = settings_row_enabled(&s->rows, r.row);
        if (enabled != r.enabled) {
            r.enabled = enabled;
            r.element->SetClass("disabled", !enabled && r.element->IsClassSet("row"));
        }
    }
    write_pane(s);
}

/* Scrolls the focused row into sight, clear of the faded edges. */
void scroll_to_focus(LauncherSettings *s) {
    if (s->focus < 0)
        return;
    s->document->UpdateDocument();
    Rml::Element *row = s->shown[static_cast<size_t>(s->focus)].element;
    const float room = kScrollRoom * rem(s), now = s->list->GetScrollTop(), height = s->list->GetClientHeight();
    const float top = row->GetAbsoluteOffset(Rml::BoxArea::Border).y -
                      s->list->GetAbsoluteOffset(Rml::BoxArea::Padding).y + now;
    const float bottom = top + row->GetOffsetHeight();
    if (top - room < now)
        s->list->SetScrollTop(std::max(0.0f, top - room));
    else if (bottom + room > now + height)
        s->list->SetScrollTop(std::min(bottom + room - height, s->list->GetScrollHeight() - height));
}

/* The edge with more behind it fades out. */
void mark_edges(LauncherSettings *s) {
    s->scroll = s->list->GetScrollTop();
    s->box->SetClass("more-above", s->scroll > 2.0f);
    s->box->SetClass("more-below", s->scroll + s->list->GetClientHeight() < s->list->GetScrollHeight() - 2.0f);
}

void set_focus(LauncherSettings *s, int index) {
    s->focus = index;
    if (index >= 0)
        s->shown[static_cast<size_t>(index)].element->Focus();
    write_pane(s);
}

void focus_step(LauncherSettings *s, int step) {
    const int count = static_cast<int>(s->shown.size());
    for (int i = s->focus + step; i >= 0 && i < count; i += step) {
        if (s->shown[static_cast<size_t>(i)].enabled) {
            set_focus(s, i);
            scroll_to_focus(s);
            return;
        }
    }
}

const char *row_markup(const SettingsRow &row) {
    switch (row.kind) {
    case SETTINGS_ROW_VALUE:
        return "<div class=\"rim\"/><div class=\"plate\"/><span class=\"row-name\"/><div class=\"value\">"
               "<span class=\"arrow arrow-left\">\xE2\x97\x80</span><span class=\"value-text\"/><span class=\"arrow arrow-right\">\xE2\x96\xB6</span></div>";
    case SETTINGS_ROW_BIND:
        return "<div class=\"rim\"/><div class=\"plate\"/><span class=\"row-name\"/><span class=\"bind-cell\"/>"
               "<span class=\"bind-cell\"/>";
    case SETTINGS_ROW_LINK: return "<div class=\"rim\"/><div class=\"plate\"/><span class=\"row-name\"/>";
    case SETTINGS_ROW_BIND_HEAD:
        return "<span class=\"row-name\"/><span class=\"bind-cell\"/><span class=\"bind-cell\"/>";
    default: return "";
    }
}

void build_rows(LauncherSettings *s) {
    s->shown.clear();
    while (s->list->GetNumChildren() > 0)
        s->list->RemoveChild(s->list->GetChild(0));
    for (const SettingsRow &row : settings_rows_list(&s->rows, s->category)) {
        Rml::ElementPtr made = s->document->CreateElement("div");
        const bool chosen = row.kind == SETTINGS_ROW_VALUE || row.kind == SETTINGS_ROW_BIND || row.kind == SETTINGS_ROW_LINK;
        made->SetClassNames(chosen                                ? "row"
                            : row.kind == SETTINGS_ROW_HEAD      ? "rows-head"
                            : row.kind == SETTINGS_ROW_BIND_HEAD ? "bind-head"
                                                                 : "about");
        made->SetInnerRML(row_markup(row));
        Shown r;
        r.row = row;
        r.enabled = true;
        r.element = s->list->AppendChild(std::move(made));
        if (chosen)
            r.name = r.element->GetChild(2);
        else if (row.kind != SETTINGS_ROW_BIND_HEAD)
            r.name = r.element;
        if (row.kind == SETTINGS_ROW_VALUE) {
            r.value = r.element->GetChild(3)->GetChild(1);
        } else if (row.kind == SETTINGS_ROW_BIND || row.kind == SETTINGS_ROW_BIND_HEAD) {
            const int first = row.kind == SETTINGS_ROW_BIND ? 3 : 1;
            r.value = r.element->GetChild(first);
            r.pad = r.element->GetChild(first + 1);
        }
        s->shown.push_back(std::move(r));
    }
}

void press(LauncherSettings *s, int index, uint64_t until) {
    if (s->pressed >= 0 && s->pressed < static_cast<int>(s->shown.size()))
        s->shown[static_cast<size_t>(s->pressed)].element->SetClass("is-pressed", false);
    s->pressed = index;
    s->pressed_until = until;
    if (index >= 0)
        s->shown[static_cast<size_t>(index)].element->SetClass("is-pressed", true);
}

void listen(LauncherSettings *s, int index) {
    if (s->listening >= 0)
        s->shown[static_cast<size_t>(s->listening)].element->SetClass("is-listening", false);
    s->listening = index;
    if (index >= 0)
        s->shown[static_cast<size_t>(index)].element->SetClass("is-listening", true);
    s->stale = true;
}

void choose(LauncherSettings *s) {
    if (s->focus < 0)
        return;
    const SettingsRow &row = s->shown[static_cast<size_t>(s->focus)].row;
    press(s, s->focus, zp_time_ns() + kPressNs);
    if (row.kind == SETTINGS_ROW_BIND) {
        if (input_capture_begin_either(s->rows.input, row.control, row.program, zp_time_ns()) == Z_OK)
            listen(s, s->focus);
    } else if (row.link != SETTINGS_LINK_NONE) {
        s->link = row.link;
    }
}

void step_value(LauncherSettings *s, int direction) {
    if (s->focus < 0)
        return;
    const int link = settings_row_step(&s->rows, s->shown[static_cast<size_t>(s->focus)].row, direction);
    if (link != SETTINGS_LINK_NONE)
        s->link = link;
    s->stale = true;
}

/* The ancestor of an element, or itself, that has the class. */
Rml::Element *with_class(Rml::Element *element, const char *name) {
    while (element && !element->IsClassSet(name))
        element = element->GetParentNode();
    return element;
}

std::string owner_name(const LauncherSettings *s, const InputOwner &owner) {
    for (const Shown &r : s->shown)
        if (r.row.kind == SETTINGS_ROW_BIND &&
            (owner.program ? r.row.program == owner.id : r.row.program.empty() && r.row.control == owner.control))
            return settings_row_name(r.row);
    return "?";
}

} // namespace

LauncherSettings *launcher_settings_create(Rml::ElementDocument *document, const SettingsRows &rows) {
    LauncherSettings *s = new LauncherSettings;
    s->document = document;
    s->rows = rows;
    s->tabs = document->GetElementById("categories");
    s->list = document->GetElementById("rows");
    s->box = document->GetElementById("rows-box");
    s->pane = document->GetElementById("pane");
    for (int i = 0; settings_rows_category(i); i++) {
        Rml::ElementPtr tab = document->CreateElement("div");
        tab->SetClass("category", true);
        tab->SetInnerRML("<div class=\"halo\"/><div class=\"fill\"/><span/>");
        s->tabs->AppendChild(std::move(tab));
    }
    return s;
}

void launcher_settings_destroy(LauncherSettings *s) {
    if (s && s->rows.input)
        input_capture_cancel(s->rows.input);
    delete s;
}

void launcher_settings_show(LauncherSettings *s, int category) {
    if (!settings_rows_category(category))
        return;
    s->category = category;
    s->pressed = s->listening = s->focus = -1;
    for (int i = 0; i < s->tabs->GetNumChildren(); i++)
        s->tabs->GetChild(i)->SetClass("is-current", i == category);
    build_rows(s);
    /* Laid out once before the focus, so that the plate fades in and the widths are known. */
    s->document->UpdateDocument();
    write_rows(s, true);
    s->list->SetScrollTop(0.0f);
    focus_step(s, 1);
    mark_edges(s);
}

void launcher_settings_move(LauncherSettings *s, HomeMove move) {
    launcher_settings_keep_focus(s);
    switch (move) {
    case MOVE_UP: focus_step(s, -1); break;
    case MOVE_DOWN: focus_step(s, 1); break;
    case MOVE_LEFT: step_value(s, -1); break;
    case MOVE_RIGHT: step_value(s, 1); break;
    case MOVE_SELECT: choose(s); break;
    case MOVE_RESET:
        if (s->focus >= 0)
            settings_row_reset(&s->rows, s->shown[static_cast<size_t>(s->focus)].row);
        s->stale = true;
        break;
    case MOVE_PREV:
    case MOVE_NEXT: launcher_settings_show(s, s->category + (move == MOVE_PREV ? -1 : 1)); break;
    default: break;
    }
}

void launcher_settings_pointer(LauncherSettings *s, Rml::Event &event) {
    Rml::Element *target = event.GetTargetElement();
    if (Rml::Element *tab = with_class(target, "category")) {
        for (int i = 0; event == Rml::EventId::Click && i < s->tabs->GetNumChildren(); i++)
            if (s->tabs->GetChild(i) == tab)
                launcher_settings_show(s, i);
        return;
    }
    Rml::Element *element = with_class(target, "row");
    int index = -1;
    for (size_t i = 0; element && i < s->shown.size(); i++)
        if (s->shown[i].element == element && s->shown[i].enabled)
            index = static_cast<int>(i);
    if (index < 0)
        return;
    /* Only a pointer that really moves takes the focus: a list that scrolls under it does not. */
    if (event == Rml::EventId::Mousemove || event == Rml::EventId::Mousedown) {
        if (index != s->focus)
            set_focus(s, index);
        if (event == Rml::EventId::Mousedown)
            press(s, index, zp_time_ns() + kPressNs);
    } else if (event == Rml::EventId::Click) {
        set_focus(s, index);
        if (Rml::Element *arrow = with_class(target, "arrow"))
            step_value(s, arrow->IsClassSet("arrow-left") ? -1 : 1);
        else
            choose(s);
    }
}

void launcher_settings_keep_focus(LauncherSettings *s) {
    if (s->focus >= 0) {
        Rml::Element *row = s->shown[static_cast<size_t>(s->focus)].element;
        if (!row->IsPseudoClassSet("focus"))
            row->Focus();
    }
}

void launcher_settings_refresh(LauncherSettings *s) {
    /* The widths follow from the size of the letters, which is known after a layout. */
    s->document->UpdateDocument();
    write_rows(s, true);
    scroll_to_focus(s);
    mark_edges(s);
}

void launcher_settings_update(LauncherSettings *s, uint64_t now_ns) {
    if (s->listening >= 0 && input_capture_update(s->rows.input, now_ns) != ZI_CAPTURE_WAITING)
        listen(s, -1);
    if (s->pressed >= 0 && now_ns >= s->pressed_until)
        press(s, -1, 0);
    if (s->stale || now_ns - s->read_ns >= kReadAgainNs) {
        s->stale = false;
        s->read_ns = now_ns;
        write_rows(s, false);
    }
    mark_edges(s);
}

bool launcher_settings_moving(const LauncherSettings *s) {
    return s->stale || s->pressed >= 0 || s->listening >= 0 || std::fabs(s->scroll - s->list->GetScrollTop()) > 0.01f;
}

bool launcher_settings_capturing(const LauncherSettings *s) {
    return s->listening >= 0;
}

bool launcher_settings_question(LauncherSettings *s, HomeDialog *dialog) {
    InputPending pending;
    if (!s->rows.input || !input_pending(s->rows.input, &pending))
        return false;
    InputOwner target;
    target.program = pending.program;
    target.id = pending.id;
    target.control = pending.control;
    std::string others;
    for (const InputOwner &owner : pending.others)
        others += (others.empty() ? "" : ", ") + owner_name(s, owner);
    const int family = input_profile_family(s->rows.input, ZI_PROFILE_GAMEPAD);
    dialog->title = owner_name(s, target);
    dialog->text = ui_format("input.conflict.question",
                             {settings_source_text(pending.source, family), others, owner_name(s, target)});
    dialog->buttons = {{INPUT_SWAP + 1, ui_text("input.conflict.swap")},
                       {INPUT_KEEP_BOTH + 1, ui_text("input.conflict.both")},
                       {INPUT_CANCEL + 1, ui_text("input.conflict.cancel")}};
    return true;
}

void launcher_settings_answer(LauncherSettings *s, int choice) {
    input_resolve(s->rows.input, choice == HOME_DIALOG_BACK ? INPUT_CANCEL : choice - 1);
    s->stale = true;
}

int launcher_settings_take_link(LauncherSettings *s) {
    const int link = s->link;
    s->link = SETTINGS_LINK_NONE;
    return link;
}
