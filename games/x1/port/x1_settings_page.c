/* The program's settings in the game's own options screen (x1_settings_page.h). */
#include "x1_settings_page.h"

#include "x1_frame.h"
#include "zohar/zgame.h"
#include "zohar/zsettings.h"
#include "zohar/zstr.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* The help bar holds two lines of about this many characters. */
#define HELP_LINE 54
/* A float range is crossed in this many steps, a volume moves this many percent a step. */
#define FLOAT_STEPS 20
#define VOLUME_STEP 5
#define PENDING_MAX 32

typedef struct Tab {
    const char *name;
    const char *group;
} Tab;

static const Tab tabs[X1_SETTINGS_TAB_COUNT] = {
    {"Game", NULL}, {"Display", "display"}, {"Graphics", "graphics"}, {"Audio", "audio"}, {"Gameplay", "game"},
};

/* A change not yet in the settings. The game's threads and the main turn never run at the same
 * time. */
typedef struct Pending {
    ZcfgOption *option;
    int value;
    float number;
} Pending;

static Pending pending[PENDING_MAX];
static int pending_count;

static ZcfgRegistry *registry(void) {
    const ZGameRunArgs *session = x1_frame_session();
    return session ? session->config : NULL;
}

static Pending *pending_of(const ZcfgOption *o) {
    for (int i = 0; i < pending_count; i++) {
        if (pending[i].option == o)
            return &pending[i];
    }
    return NULL;
}

static int int_value(const ZcfgOption *o) {
    const Pending *p = pending_of(o);
    if (p)
        return p->value;
    return zcfg_type(o) == ZCFG_BOOL ? (zcfg_get_bool(o) ? 1 : 0) : zcfg_get_int(o);
}

static float float_value(const ZcfgOption *o) {
    const Pending *p = pending_of(o);
    return p ? p->number : zcfg_get_float(o);
}

/* Copies text without the bytes the game's font reads as codes: # selects a glyph by number, a
 * backslash and bytes outside printable ASCII are no letters of the font. */
static void plain(char *out, size_t size, const char *text) {
    size_t n = 0;

    if (size == 0)
        return;
    for (; text && *text && n + 1 < size; text++) {
        unsigned char c = (unsigned char)*text;
        if (c == '\n' || (c >= 0x20 && c < 0x7f && c != '#' && c != '\\'))
            out[n++] = (char)c;
    }
    out[n] = '\0';
}

static const char *english(const char *key) {
    return zstr_known(key) ? zstr_english(key) : NULL;
}

const char *x1_settings_tab_name(int tab) {
    return tab >= 0 && tab < X1_SETTINGS_TAB_COUNT ? tabs[tab].name : "";
}

/* An option of the tab's category that the screen can set: not text, and in gameplay only the
 * program's own sections, not the games' options. */
static int on_tab(const ZcfgOption *o, const char *group) {
    char section[128];

    if (strcmp(zsettings_group(o, section, sizeof(section)), group) != 0)
        return 0;
    if (!zsettings_listed(o) || zcfg_type(o) == ZCFG_STRING)
        return 0;
    if (!strcmp(group, "game") && strcmp(section, "speed") != 0 && strcmp(section, "saves") != 0)
        return 0;
    return 1;
}

int x1_settings_rows(int tab, ZcfgOption **rows, int max) {
    ZcfgRegistry *r = registry();
    int count = 0;

    if (!r || tab <= X1_SETTINGS_TAB_GAME || tab >= X1_SETTINGS_TAB_COUNT)
        return 0;
    for (int i = 0; i < zcfg_count(r) && count < max; i++) {
        ZcfgOption *o = zcfg_at(r, i);
        int at;

        if (!on_tab(o, tabs[tab].group))
            continue;
        if (zsettings_dependent(o) && !zsettings_enabled(r, o))
            continue;
        /* By rank, options of the same rank in the registry's order. */
        at = count;
        while (at > 0 && zsettings_rank(rows[at - 1]) > zsettings_rank(o)) {
            rows[at] = rows[at - 1];
            at--;
        }
        rows[at] = o;
        count++;
    }
    return count;
}

void x1_settings_label(const ZcfgOption *o, char *text, size_t size) {
    char key[160];
    const char *label;

    snprintf(key, sizeof(key), "settings.%s.label", zcfg_key(o));
    label = english(key);
    plain(text, size, label ? label : zcfg_key(o));
}

void x1_settings_value(const ZcfgOption *o, char *text, size_t size) {
    char key[192];
    double min = 0, max = 0;

    switch (zcfg_type(o)) {
    case ZCFG_BOOL: plain(text, size, int_value(o) ? "On" : "Off"); return;
    case ZCFG_ENUM: {
        const char *name = zcfg_enum_name(o, int_value(o));
        const char *shown;

        snprintf(key, sizeof(key), "settings.%s.choice.%s", zcfg_key(o), name ? name : "");
        shown = english(key);
        plain(text, size, shown ? shown : name ? name : "?");
        /* Capitalised as the game's own values are. */
        if (text[0] >= 'a' && text[0] <= 'z')
            text[0] = (char)(text[0] - 'a' + 'A');
        return;
    }
    case ZCFG_INT:
        /* A volume reads as a percentage. */
        snprintf(text, size, strncmp(zcfg_key(o), "audio.volume.", 13) == 0 ? "%d%%" : "%d", int_value(o));
        return;
    case ZCFG_FLOAT:
        zcfg_range(o, &min, &max);
        snprintf(text, size, "%.2f", (double)float_value(o));
        return;
    default: plain(text, size, zcfg_get_string(o)); return;
    }
}

/* Appends words of text to out while they fit in the lines left. */
static void wrap(char *out, size_t size, const char *text, int *column, int *line) {
    size_t n = strlen(out);

    while (*text && *line < 2) {
        const char *end = text;
        size_t length;

        while (*end == ' ')
            end++;
        if (*end == '\n') {
            text = end + 1;
            if (*column > 0 && *line + 1 < 2 && n + 1 < size) {
                out[n++] = '\n';
                (*line)++;
                *column = 0;
            } else if (*column > 0) {
                (*line)++;
            }
            continue;
        }
        while (*end && *end != ' ' && *end != '\n')
            end++;
        while (*text == ' ')
            text++;
        length = (size_t)(end - text);
        if (length == 0)
            break;
        if (*column + (*column > 0) + (int)length > HELP_LINE) {
            if (*line + 1 >= 2 || n + 1 >= size)
                break;
            out[n++] = '\n';
            (*line)++;
            *column = 0;
        }
        if (n + length + (*column > 0) + 1 > size)
            break;
        if (*column > 0)
            out[n++] = ' ', (*column)++;
        memcpy(out + n, text, length);
        n += length;
        *column += (int)length;
        text = end;
    }
    out[n] = '\0';
}

void x1_settings_help(const ZcfgOption *o, char *text, size_t size) {
    char key[160];
    char words[1024];
    const char *note = NULL;
    const char *description;
    int column = 0, line = 0;

    if (size == 0)
        return;
    text[0] = '\0';
    switch (zcfg_apply(o)) {
    case ZCFG_APPLY_RESTART: note = english("settings.note.restart"); break;
    case ZCFG_APPLY_NEXT_SCENE: note = english("settings.note.next_scene"); break;
    default: break;
    }
    if (note) {
        plain(words, sizeof(words), note);
        wrap(text, size, words, &column, &line);
    }
    snprintf(key, sizeof(key), "settings.%s", zcfg_key(o));
    description = english(key);
    if (description) {
        plain(words, sizeof(words), description);
        wrap(text, size, words, &column, &line);
    }
}

static void keep(ZcfgOption *o, int value, float number) {
    Pending *p = pending_of(o);

    if (!p) {
        if (pending_count >= PENDING_MAX)
            return;
        p = &pending[pending_count++];
        p->option = o;
    }
    p->value = value;
    p->number = number;
}

int x1_settings_step(ZcfgOption *o, int direction) {
    double min = 0, max = 0;

    direction = direction < 0 ? -1 : 1;
    switch (zcfg_type(o)) {
    case ZCFG_BOOL: keep(o, !int_value(o), 0.0f); return 1;
    case ZCFG_ENUM: {
        int value = int_value(o);
        int next = value + direction;

        while (next >= 0 && zcfg_enum_name(o, next) && zsettings_choice_hidden(o, next))
            next += direction;
        if (next < 0 || !zcfg_enum_name(o, next))
            return 0;
        keep(o, next, 0.0f);
        return 1;
    }
    case ZCFG_INT: {
        int value = int_value(o);
        int step = strncmp(zcfg_key(o), "audio.volume.", 13) == 0 ? VOLUME_STEP : 1;
        int next;

        zcfg_range(o, &min, &max);
        next = value + direction * step;
        if (next < (int)min)
            next = (int)min;
        if (next > (int)max)
            next = (int)max;
        if (next == value)
            return 0;
        keep(o, next, 0.0f);
        return 1;
    }
    case ZCFG_FLOAT: {
        float value = float_value(o);
        float step;
        float next;

        zcfg_range(o, &min, &max);
        step = isfinite(min) && isfinite(max) && max > min ? (float)((max - min) / FLOAT_STEPS) : 0.1f;
        next = value + (float)direction * step;
        /* Whole steps of the range, so that the ends are reached. */
        if (isfinite(min) && step > 0.0f)
            next = (float)min + roundf((next - (float)min) / step) * step;
        if (isfinite(min) && next < (float)min)
            next = (float)min;
        if (isfinite(max) && next > (float)max)
            next = (float)max;
        if (next == value)
            return 0;
        keep(o, 0, next);
        return 1;
    }
    default: return 0;
    }
}

void x1_settings_main_turn(void) {
    for (int i = 0; i < pending_count; i++) {
        Pending *p = &pending[i];

        switch (zcfg_type(p->option)) {
        case ZCFG_BOOL: zcfg_set_bool(p->option, p->value != 0); break;
        case ZCFG_ENUM:
        case ZCFG_INT: zcfg_set_int(p->option, p->value); break;
        case ZCFG_FLOAT: zcfg_set_float(p->option, p->number); break;
        default: break;
        }
    }
    pending_count = 0;
}
