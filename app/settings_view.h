/* The settings view: every option of the registry, placed in categories that follow what a player
 * looks for (display, graphics, sound, controls, gameplay, interface, mods, advanced) and in
 * sections within them, each option a row with its label and a widget chosen by its type, choices
 * and range. The keys and the settings file do not depend on the categories. Options that only act
 * under a choice of another are shown under it, and only while they act; the expert sections are
 * folded. A strip under the rows
 * holds the description of the option pointed at, and a search lists what it finds in every group. The launcher and the
 * in-game settings page draw this same view, so that both show the same options. Custom widgets
 * stand in where a type alone says too little: the remapping screen for the input options, the
 * list of displays and the list of languages.
 *
 * A change goes through the registry, which the running parts follow (display.h, input_options.h,
 * ui_strings.h), and the settings autosave writes it to the file at once. */
#ifndef ZOHAR_APP_SETTINGS_VIEW_H
#define ZOHAR_APP_SETTINGS_VIEW_H

#include "input_screen.h"

#include "zohar/zcfg.h"
#include "zohar/zp.h"

#include <cstdint>
#include <string>
#include <vector>

/* The widget of an option. */
enum SettingsWidget {
    SETTINGS_WIDGET_CHECKBOX = 0, /* bool */
    SETTINGS_WIDGET_COMBO,        /* enum: one of its choices */
    SETTINGS_WIDGET_SLIDER_INT,   /* int with a range of at most kSettingsSliderSpan steps */
    SETTINGS_WIDGET_INPUT_INT,    /* int with a wider range */
    SETTINGS_WIDGET_SLIDER_FLOAT, /* float with a range of at most kSettingsSliderSpan */
    SETTINGS_WIDGET_INPUT_FLOAT,  /* float with a wider range */
    SETTINGS_WIDGET_TEXT,         /* string */
    SETTINGS_WIDGET_LANGUAGE,     /* ui.language: the language files found */
    SETTINGS_WIDGET_DISPLAY,      /* video.display: the displays connected */
    SETTINGS_WIDGET_AUDIO_DEVICE, /* audio.device: the sound output devices the system has */
    SETTINGS_WIDGET_REMAPPING     /* input.*: edited by the remapping screen, not one by one */
};
const int kSettingsSliderSpan = 400;
SettingsWidget settings_widget_for(const ZcfgOption *o);

/* A section of a category: its options in the order shown, under a title. */
struct SettingsSection {
    std::string id;      /* "window", "quality", "advanced", "game.x1", "other.zz", or empty for none */
    std::string title;   /* in the chosen language, empty for none */
    bool folded = false; /* shown closed until opened: the expert options */
    std::vector<ZcfgOption *> options;
};

/* A category of options, in the order the view shows them. */
struct SettingsGroup {
    std::string id;         /* "display", "graphics", "audio", "input", "game", "ui", "mods", "advanced" */
    std::string title;      /* in the chosen language */
    bool remapping = false; /* drawn as the remapping screen */
    std::string note;       /* the key of a line under the options, or empty */
    std::vector<ZcfgOption *> options;
    std::vector<SettingsSection> sections; /* the same options by section (none for the remapping screen) */
};
/* The categories of the registry that hold options, in their order. Every option is in exactly one:
 * a game's options under Gameplay in a section of its name, its debugging tools under Advanced, and
 * the options of a namespace the view does not know under Advanced in a section of their own. */
std::vector<SettingsGroup> settings_groups(ZcfgRegistry *r);
/* The category of an option. */
const char *settings_group_for(const ZcfgOption *o);
/* The category a word names: a category's id, or a word of the namespaces (video, files, debug,
 * speed, saves, game.ID) as the command line took them before the categories. Empty for none. */
std::string settings_group_of_word(const std::string &word);
/* The name a game's section shows, "Episode I" for "x1"; the id until it is given. */
void settings_set_game_label(const std::string &id, const std::string &label);

/* The section of its category that an option is listed under (the title is the string
 * settings.section.NAME), or null for a category without sections or for a game's section. */
const char *settings_section_for(const ZcfgOption *o);
/* False for an option the view does not show: the settings file and the command line set it. */
bool settings_option_listed(const ZcfgOption *o);
/* False for an option that does nothing under the present choice of another, such as the detail
 * of the dynamic shadows while the shadows are the original's. The view shows it greyed. */
bool settings_option_enabled(ZcfgRegistry *r, const ZcfgOption *o);

/* The key of the note shown with an option whose change waits: for the next start, or the next
 * scene. Null for an option that applies at once. in_session: the view is the in-game page. */
const char *settings_apply_note(const ZcfgOption *o, bool in_session);

/* Writes the settings file whenever an option changes: changes are marked as they come and the
 * file is written at the next flush. Options registered later are followed from the next flush. */
struct SettingsAutosave;
SettingsAutosave *settings_autosave_start(ZcfgRegistry *r, const std::string &path);
/* Writes the file when something changed since the last write. Returns true when it wrote. */
bool settings_autosave_flush(SettingsAutosave *a);
/* Z_OK, the error of the last write, or Z_ERROR_NOT_FOUND before any. */
int settings_autosave_result(const SettingsAutosave *a);
int settings_autosave_writes(const SettingsAutosave *a);

struct SettingsView {
    ZcfgRegistry *registry = nullptr;
    InputRuntime *input = nullptr; /* the remapping screen's, may be null */
    InputScreen input_screen;
    SettingsAutosave *autosave = nullptr; /* its result is shown, may be null */
    bool in_session = false;
    std::string open;    /* group ids named at the start, comma separated: the first is the tab shown */
    std::string current; /* the category shown */
    /* The caller lists the categories (the launcher's bar) and sets current: the view draws no tabs. */
    bool outside_list = false;
    int draws = 0;
    char search[128] = "";
    std::vector<std::string> values_at_start; /* by option index, for the restart note */
    int strings_for = -1;                     /* the option count whose strings were added */
    /* The option the help strip describes, and what chose it: the row pointed at in this draw,
     * the row with the keyboard focus in this draw and in the one before. */
    ZcfgOption *help = nullptr, *pointed = nullptr, *focused = nullptr, *last_focused = nullptr;
};
void settings_view_init(SettingsView *v, ZcfgRegistry *r, InputRuntime *input, SettingsAutosave *autosave,
                        bool in_session);
/* Draws the view inside a window that the caller has begun. now_ns: zp_time_ns. */
void settings_view_draw(SettingsView *v, uint64_t now_ns);
/* Hands an event to the remapping screen's capture first (input_screen_route_event). */
bool settings_view_route_event(SettingsView *v, const ZpEvent *event);

#endif
