/* The debug option of the port and the helpers the debug files share (x3_debug_tools.h). */
#include "x3_debug_tools.h"

#include "x3_boot.h"
#include "x3_debug_data.h"
#include "x3_options.h"
#include "main/partyRoster.h"
#include "main/xgl_cd.h"

#include "zohar/zstr.h"

#include <stdio.h>

/* Weak references: a program that links only some of the game's libraries (the tests) has no font code or field
 * loop, and the switches then do nothing. */
__attribute__((weak)) void x3_xglFontDebugPrintEnable(int enable);
__attribute__((weak)) void x3_gameLoopDebugPadUpdate(void);

/* The play time the menus show stops at 99:59:59 (playTimeBoxDraw). */
#define PLAY_TIME_SHOWN_MAX (99u * 3600u + 59u * 60u + 59u)

static int enabled;

int x3_debug_tools_enabled(void) {
    return enabled;
}

void x3_debug_tools_set_enabled(int on) {
    enabled = on != 0;
    if (x3_xglFontDebugPrintEnable)
        x3_xglFontDebugPrintEnable(enabled);
}

int x3_debug_tools_read_option(void) {
    if (!x3_option(X3_OPTION_DEBUG_MENUS))
        return 0;
    x3_debug_tools_set_enabled(1);
    return 1;
}

void x3_debug_tools_field_frame(void) {
    if (enabled && x3_gameLoopDebugPadUpdate)
        x3_gameLoopDebugPadUpdate();
}

/* ---- Text ---- */

void x3_debug_format(char *text, size_t size, int english, const char *key, const char *const *args, int count) {
    const char *source = english ? zstr_english(key) : zstr_get(key);
    size_t used = 0;

    if (size == 0)
        return;
    if (!source)
        source = key;
    while (*source && used + 1 < size) {
        if (source[0] == '{' && source[1] >= '1' && source[1] <= '9' && source[2] == '}' && source[1] - '1' < count) {
            const char *arg = args[source[1] - '1'] ? args[source[1] - '1'] : "";

            while (*arg && used + 1 < size)
                text[used++] = *arg++;
            source += 3;
        } else if ((source[0] == '{' && source[1] == '{') || (source[0] == '}' && source[1] == '}')) {
            text[used++] = source[0];
            source += 2;
        } else {
            text[used++] = *source++;
        }
    }
    text[used] = 0;
}

int x3_debug_in_game(void) {
    return x3_boot_in_game();
}

void x3_debug_party_text(char *out, size_t size, int english) {
    const int count = x3_battleCurrentRosterEntryCountGet();
    const int leader = x3_battleCurrentRosterCursorEntryIdGet();
    size_t used = 0;
    int i;

    if (size == 0)
        return;
    out[0] = 0;
    for (i = 0; i < count; i++) {
        const int id = x3_battleCurrentRosterEntryIdGet(i);
        char name[48];
        int wrote;

        /* The member's id and, when the battle data is loaded, the name its unit record gives. */
        x3_debug_member_name(id, name, sizeof(name));
        wrote = snprintf(out + used, size - used, "%s%d%s%s%s", used ? ", " : "", id, name[0] ? " " : "", name,
                         id == leader ? "*" : "");
        if (wrote < 0 || (size_t)wrote >= size - used) {
            out[size - 1] = 0;
            break;
        }
        used += (size_t)wrote;
    }
    if (!out[0])
        x3_debug_format(out, size, english, "x3.debug.where.no_party", 0, 0);
}

void x3_debug_play_time_text(char *out, size_t size) {
    XglClock now;
    unsigned int seconds;

    if (!x3_debug_in_game()) {
        snprintf(out, size, "-");
        return;
    }
    /* What the main menu shows (mainMenu.c, saveScreen.c): the clock now less the start of the game, which the pause
     * moves forward. */
    x3_xglClockReadBcd(&now);
    seconds = x3_xglClockDayTime2UInt(&now) - (unsigned int)x3_gSaveGameHeader.startTime;
    if (seconds > PLAY_TIME_SHOWN_MAX)
        seconds = PLAY_TIME_SHOWN_MAX;
    snprintf(out, size, "%u:%02u:%02u", seconds / 3600, seconds / 60 % 60, seconds % 60);
}
