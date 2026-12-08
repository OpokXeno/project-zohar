#include "launcher_settings.h"

#include "launcher_list.h"
#include "ui_strings.h"

#include "zohar/zi.h"

#include <RmlUi/Core.h>

#include <algorithm>

namespace {

/* What can change by itself (a gamepad that is connected, a setting of a running game) is read again
 * this often, when the launcher draws at all. */
const uint64_t kReadAgainNs = 500000000ull;
/* The widths of a value and of a binding, in rem (ui/launcher.rcss). */
const float kValueWidth = 17.0f, kBindWidth = 13.0f, kItemWidth = 34.0f;

/* Where Back goes from a page. */
struct Place {
    SettingsPage page;
    int focus = -1;
    float scroll = 0.0f;
};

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
    LauncherList list;
    Rml::Element *tabs = nullptr, *pane = nullptr;
    SettingsRows rows;
    std::vector<Shown> shown;
    SettingsPage page;
    std::vector<Place> before; /* the pages it was opened from */
    int focus = -1; /* the index in shown of the row with the focus */
    int link = SETTINGS_LINK_NONE;
    SettingsRow link_row;
    bool stale = true;
    uint64_t read_ns = 0;
    int pressed = -1;
    uint64_t pressed_until = 0;
    int listening = -1; /* the row that waits for a key or button */
    std::string pane_title, pane_text;
};

namespace {

/* Writes a text of a row where it changed. width: in rem, 0 for as long as it is. */
void write(LauncherSettings *s, Shown &shown, int which, Rml::Element *element, const std::string &text, float width,
           bool again) {
    if (!element || (!again && shown.texts[which] == text))
        return;
    shown.texts[which] = text;
    element->SetInnerRML(launcher_encode(width > 0.0f ? launcher_fitted(element, text, width * launcher_rem(s->document)) : text));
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
    s->document->GetElementById("pane-title")->SetInnerRML(launcher_encode(title));
    s->document->GetElementById("pane-text")->SetInnerRML(launcher_encode(text));
    s->pane->SetClass("is-shown", !text.empty());
}

/* Brings every text and the greyed rows up to date. again: also the texts that are the same, because
 * the letters have another size. */
void write_rows(LauncherSettings *s, bool again) {
    for (int i = 0; i < s->tabs->GetNumChildren(); i++) {
        Rml::Element *label = s->tabs->GetChild(i)->GetLastChild();
        const std::string title = launcher_encode(settings_rows_category_title(i));
        if (label->GetInnerRML() != title)
            label->SetInnerRML(title);
    }
    for (size_t i = 0; i < s->shown.size(); i++) {
        Shown &r = s->shown[i];
        const std::string name = settings_row_name(r.row);
        write(s, r, 0, r.name, r.row.kind == SETTINGS_ROW_HEAD ? launcher_accents_up(name) : name, 0.0f, false);
        if (r.row.kind == SETTINGS_ROW_VALUE) {
            write(s, r, 1, r.value, settings_row_value(&s->rows, r.row), kValueWidth, again);
        } else if (r.row.kind == SETTINGS_ROW_ITEM) {
            write(s, r, 1, r.value, settings_row_value(&s->rows, r.row), kItemWidth, again);
        } else if (r.row.kind == SETTINGS_ROW_BIND) {
            const bool waits = static_cast<int>(i) == s->listening;
            const std::string press = waits ? ui_text("launcher.options.press") : "";
            write(s, r, 1, r.value, waits ? press : settings_row_binding(&s->rows, r.row, true), kBindWidth, again);
            write(s, r, 2, r.pad, waits ? press : settings_row_binding(&s->rows, r.row, false), kBindWidth, again);
        } else if (r.row.kind == SETTINGS_ROW_BIND_HEAD) {
            write(s, r, 1, r.value, launcher_accents_up(ui_text("launcher.options.keyboard")), 0.0f, false);
            write(s, r, 2, r.pad, launcher_accents_up(ui_text("launcher.options.gamepad")), 0.0f, false);
        }
        const bool enabled = settings_row_enabled(&s->rows, r.row);
        if (enabled != r.enabled) {
            r.enabled = enabled;
            r.element->SetClass("disabled", !enabled && r.element->IsClassSet("row"));
        }
    }
    write_pane(s);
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
            launcher_list_reveal(s->list, s->shown[static_cast<size_t>(i)].element);
            return;
        }
    }
}

const char *row_markup(const SettingsRow &row) {
    switch (row.kind) {
    case SETTINGS_ROW_VALUE: return LAUNCHER_ROW_START LAUNCHER_ROW_VALUE;
    case SETTINGS_ROW_BIND: return LAUNCHER_ROW_START "<span class=\"bind-cell\"/><span class=\"bind-cell\"/>";
    case SETTINGS_ROW_LINK: return LAUNCHER_ROW_START;
    case SETTINGS_ROW_ITEM: return LAUNCHER_ROW_START "<div class=\"value\"><span class=\"item-text\"/></div>";
    case SETTINGS_ROW_BIND_HEAD:
        return "<span class=\"row-name\"/><span class=\"bind-cell\"/><span class=\"bind-cell\"/>";
    default: return "";
    }
}

void build_rows(LauncherSettings *s) {
    s->shown.clear();
    while (s->list.rows->GetNumChildren() > 0)
        s->list.rows->RemoveChild(s->list.rows->GetChild(0));
    for (const SettingsRow &row : settings_rows_page(&s->rows, s->page)) {
        Rml::ElementPtr made = s->document->CreateElement("div");
        const bool chosen = row.kind == SETTINGS_ROW_VALUE || row.kind == SETTINGS_ROW_BIND ||
                            row.kind == SETTINGS_ROW_LINK || row.kind == SETTINGS_ROW_ITEM;
        made->SetClassNames(chosen                                ? "row"
                            : row.kind == SETTINGS_ROW_HEAD      ? "rows-head"
                            : row.kind == SETTINGS_ROW_BIND_HEAD ? "bind-head"
                                                                 : "about");
        made->SetInnerRML(row_markup(row));
        Shown r;
        r.row = row;
        r.enabled = true;
        r.element = s->list.rows->AppendChild(std::move(made));
        if (chosen)
            r.name = r.element->GetChild(2);
        else if (row.kind != SETTINGS_ROW_BIND_HEAD)
            r.name = r.element;
        if (row.kind == SETTINGS_ROW_VALUE) {
            r.value = r.element->GetChild(3)->GetChild(1);
        } else if (row.kind == SETTINGS_ROW_ITEM) {
            r.value = r.element->GetChild(3)->GetChild(0);
        } else if (row.kind == SETTINGS_ROW_BIND || row.kind == SETTINGS_ROW_BIND_HEAD) {
            const int first = row.kind == SETTINGS_ROW_BIND ? 3 : 1;
            r.value = r.element->GetChild(first);
            r.pad = r.element->GetChild(first + 1);
        }
        s->shown.push_back(std::move(r));
    }
}

/* Builds the rows of the page and puts the focus on the first one that can be chosen from index focus on,
 * else on the last one before it. */
void show_page(LauncherSettings *s, int focus, float scroll) {
    s->pressed = s->listening = s->focus = -1;
    build_rows(s);
    /* Laid out once before the focus, so that the plate fades in and the widths are known. */
    s->document->UpdateDocument();
    write_rows(s, true);
    s->document->UpdateDocument();
    s->list.rows->SetScrollTop(scroll);
    s->focus = std::clamp(focus, 0, static_cast<int>(s->shown.size())) - 1;
    const int before = s->focus;
    focus_step(s, 1);
    if (s->focus == before) {
        s->focus = static_cast<int>(s->shown.size());
        focus_step(s, -1);
        if (s->focus == static_cast<int>(s->shown.size()))
            s->focus = -1;
    }
    launcher_list_mark_edges(s->list);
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
    if (row.page != SETTINGS_PAGE_CATEGORY) {
        SettingsPage page;
        page.kind = row.page;
        launcher_settings_open(s, page);
        return;
    }
    press(s, s->focus, zp_time_ns() + kRowPressNs);
    if (row.kind == SETTINGS_ROW_BIND) {
        if (input_capture_begin_either(s->rows.input, row.control, row.program, zp_time_ns()) == Z_OK)
            listen(s, s->focus);
    } else if (row.link != SETTINGS_LINK_NONE) {
        s->link = row.link;
        s->link_row = row;
    }
}

void step_value(LauncherSettings *s, int direction) {
    if (s->focus < 0)
        return;
    const SettingsRow &row = s->shown[static_cast<size_t>(s->focus)].row;
    const int link = settings_row_step(&s->rows, row, direction);
    if (link != SETTINGS_LINK_NONE) {
        s->link = link;
        s->link_row = row;
    }
    s->stale = true;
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
    s->list.document = document;
    s->list.rows = document->GetElementById("rows");
    s->list.box = document->GetElementById("rows-box");
    s->pane = document->GetElementById("pane");
    for (int i = 0; settings_rows_category(i); i++)
        launcher_add_tab(document, s->tabs);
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
    s->page = SettingsPage();
    s->page.category = category;
    s->before.clear();
    for (int i = 0; i < s->tabs->GetNumChildren(); i++)
        s->tabs->GetChild(i)->SetClass("is-current", i == category);
    show_page(s, 0, 0.0f);
}

void launcher_settings_open(LauncherSettings *s, const SettingsPage &page) {
    s->before.push_back({s->page, s->focus, s->list.rows->GetScrollTop()});
    const int category = s->page.category;
    s->page = page;
    s->page.category = category;
    show_page(s, 0, 0.0f);
}

bool launcher_settings_back(LauncherSettings *s) {
    if (s->before.empty())
        return false;
    const Place place = s->before.back();
    s->before.pop_back();
    s->page = place.page;
    show_page(s, place.focus, place.scroll);
    return true;
}

void launcher_settings_reload(LauncherSettings *s) {
    show_page(s, s->focus, s->list.rows->GetScrollTop());
}

void launcher_settings_returned(LauncherSettings *s) {
    if (s->page.kind == SETTINGS_PAGE_SAVES)
        launcher_settings_reload(s);
}

std::string launcher_settings_select_text(const LauncherSettings *s) {
    const int link = s->focus >= 0 ? s->shown[static_cast<size_t>(s->focus)].row.link : SETTINGS_LINK_NONE;
    return ui_text(link == SETTINGS_LINK_EXPORT     ? "launcher.saves.export"
                   : link == SETTINGS_LINK_LICENSES ? "launcher.setup.data_folder"
                                                    : "launcher.home.select");
}

std::string launcher_settings_reset_text(const LauncherSettings *s) {
    const bool defaults = s->page.kind != SETTINGS_PAGE_SAVES && s->page.kind != SETTINGS_PAGE_LICENSES;
    return defaults ? ui_text("launcher.options.default") : "";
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
    case MOVE_NEXT: launcher_settings_show(s, s->page.category + (move == MOVE_PREV ? -1 : 1)); break;
    default: break;
    }
}

void launcher_settings_pointer(LauncherSettings *s, Rml::Event &event) {
    Rml::Element *target = event.GetTargetElement();
    if (Rml::Element *tab = launcher_with_class(target, "category")) {
        for (int i = 0; event == Rml::EventId::Click && i < s->tabs->GetNumChildren(); i++)
            if (s->tabs->GetChild(i) == tab)
                launcher_settings_show(s, i);
        return;
    }
    Rml::Element *element = launcher_with_class(target, "row");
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
            press(s, index, zp_time_ns() + kRowPressNs);
    } else if (event == Rml::EventId::Click) {
        set_focus(s, index);
        if (Rml::Element *arrow = launcher_with_class(target, "arrow"))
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
    if (s->focus >= 0)
        launcher_list_reveal(s->list, s->shown[static_cast<size_t>(s->focus)].element);
    launcher_list_mark_edges(s->list);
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
    launcher_list_mark_edges(s->list);
}

bool launcher_settings_moving(const LauncherSettings *s) {
    return s->stale || s->pressed >= 0 || s->listening >= 0 || launcher_list_scrolled(s->list);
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

int launcher_settings_take_link(LauncherSettings *s, SettingsRow *row) {
    const int link = s->link;
    if (link != SETTINGS_LINK_NONE)
        *row = s->link_row;
    s->link = SETTINGS_LINK_NONE;
    return link;
}
