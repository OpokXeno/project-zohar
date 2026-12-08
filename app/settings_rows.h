/* The rows of the launcher's settings screen (launcher_settings.h): which settings each category shows
 * and in what order, the words of a row and of its value, and the steps that Left and Right take.
 * The layout is the design demo's. The settings are the registry's (zohar/zcfg.h) and the bindings
 * those of input_options.h, so a change here is the same change as on the in-game settings page.
 *
 * Nothing here draws. Main thread only. */
#ifndef ZOHAR_APP_SETTINGS_ROWS_H
#define ZOHAR_APP_SETTINGS_ROWS_H

#include "input_options.h"

#include "zohar/zcfg.h"

#include <string>
#include <utility>
#include <vector>

enum SettingsRowKind {
    SETTINGS_ROW_HEAD,      /* the title of a section */
    SETTINGS_ROW_VALUE,     /* a name and a value that Left and Right change */
    SETTINGS_ROW_BIND_HEAD, /* the heads of the two columns of bindings */
    SETTINGS_ROW_BIND,      /* a control with its keys and its gamepad buttons */
    SETTINGS_ROW_LINK,      /* opens another page */
    SETTINGS_ROW_TEXT       /* a line that cannot be chosen */
};

/* What a row asks of the launcher when it is chosen. */
enum SettingsLink {
    SETTINGS_LINK_NONE = 0,
    SETTINGS_LINK_FONT,     /* choose the font file */
    SETTINGS_LINK_DUMP,     /* choose the folder of the dumped images */
    SETTINGS_LINK_CONTROLS, /* the page with the rest of the controls' settings */
    SETTINGS_LINK_SAVES,    /* the page of the saves */
    SETTINGS_LINK_ABOUT     /* the page of the licenses */
};

struct SettingsRow {
    int kind = SETTINGS_ROW_VALUE;
    std::string name; /* the text key of a row without an option, or a text as it is (a game's label) */
    ZcfgOption *option = nullptr; /* a row of the registry */
    int tuning = -1;              /* INPUT_ of input_options.h, for any gamepad */
    bool profile = false;         /* the control profile for all games */
    int control = -1;             /* the control of the game of a binding, -1 for one of the program */
    std::string program;          /* the program control of a binding */
    int link = SETTINGS_LINK_NONE;
};

struct SettingsRows {
    ZcfgRegistry *registry = nullptr;
    InputRuntime *input = nullptr;                          /* may be null: no controls */
    std::vector<std::pair<std::string, std::string>> games; /* id and label */
    /* What the system has, read when a category is shown. The sound devices are read at the first change
     * of the device, because reading them starts the system's sound. */
    std::vector<std::string> resolutions; /* as video.exclusive_resolution has them */
    int displays = 0, primary_display = 0;
    std::vector<std::string> devices;
    bool devices_read = false;
};

/* The categories in their order: the ids, null past the last. */
const char *settings_rows_category(int index);
std::string settings_rows_category_title(int index);
/* The rows of a category. Reads the displays again. */
std::vector<SettingsRow> settings_rows_list(SettingsRows *s, int category);

/* The words in the interface language. */
std::string settings_row_name(const SettingsRow &row);
/* The text beside the list, only for the few settings that need one. */
std::string settings_row_description(const SettingsRow &row);
std::string settings_row_value(SettingsRows *s, const SettingsRow &row);
/* The keys, or the gamepad buttons, of a binding: a dash for none. */
std::string settings_row_binding(SettingsRows *s, const SettingsRow &row, bool keyboard);

/* Whether the row can be chosen: not a head, and not a setting that does nothing under the present
 * choice of another. */
bool settings_row_enabled(SettingsRows *s, const SettingsRow &row);
/* One step to the left (-1) or right (1). Stops at the ends. Returns a link when the step needs the
 * launcher (a file to choose), else SETTINGS_LINK_NONE. */
int settings_row_step(SettingsRows *s, const SettingsRow &row, int direction);
/* Back to the default, this row alone. */
void settings_row_reset(SettingsRows *s, const SettingsRow &row);

/* A key or button in a few letters, as on the device: "A", "LB", "D-pad up". */
std::string settings_source_text(const ZiBinding &b, int family);

#endif
