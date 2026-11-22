/* More tester panels of Episode II's debug overlay, as Episode I has them (x1_debug_tester2.c):
 *
 *   x2.story_flags  one flag field of the save image with its value and the scripts that name it, Set and Clear, the copy of
 *                   all flags that can be kept and put back, and the table of the flags the running scripts use
 *   x2.sound_test   a sound effect of a bank at a note, music by name, and Stop (the sound probe's actions)
 *   x2.text_check   every entry of the game text tables with its control codes written out
 * Panels read; the actions (x2.flag, x2.flags_copy, x2.sound_effect, x2.sound_music, x2.sound_stop) change. */
#include "x2_debug_tester2.h"

#include "x2_debug_actions.h"
#include "x2_debug_content.h"
#include "x2_debug_data.h"
#include "x2_script_flags.h"
#define X2_TEXT_KEYS
#include "x2_text.h"
#include "main/game_data.h"
#include "main/xgl_flags.h"

#include "zohar/zdbg.h"
#include "zohar/zdbg_content.h"
#include "zohar/zstr.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define FLAG_AREA_BITS (0x100 * 8)
#define TEXT_SIZE 256
#define COLOR_DIM 0xff909090u

static const char *text(const char *key) {
    return zstr_get(key);
}

static void request(const char *format, ...) ZOHAR_PRINTF(1, 2);
static void request(const char *format, ...) {
    char line[160];
    va_list args;

    va_start(args, format);
    vsnprintf(line, sizeof(line), format, args);
    va_end(args);
    zdbg_action_request(line);
}

static void format1(char *out, size_t size, const char *key, const char *a) {
    const char *args[1] = {a};

    x2_debug_format(out, size, 0, key, args, 1);
}

static void format2(char *out, size_t size, const char *key, const char *a, const char *b) {
    const char *args[2] = {a, b};

    x2_debug_format(out, size, 0, key, args, 2);
}

static void gate_line(void) {
    const char *wait = x2_debug_gate_wait_reason();

    if (wait)
        zdbg_text_colored(0xff40c0ffu, "%s", text(wait));
    else
        zdbg_text_colored(0xff60e060u, "%s", text("x2.debug.gate.ready"));
    zdbg_tooltip(text("x2.debug.gate.help"));
}

/* ---- Story flags ---- */

static int sFlagBit, sFlagCount = 1, sFlagValue = 1;
static bool sOnlySet;

static void draw_story_flags(void *user) {
    char value[TEXT_SIZE], line[TEXT_SIZE * 4], number[32], second[32];
    int calls, fields, i, shown = 0;
    (void)user;

    gate_line();
    if (!x2_debug_in_game()) {
        zdbg_text_state(ZDBG_STATE_INACTIVE, "%s", text("x2.debug.where.outside"));
        return;
    }
    calls = x2_script_flags_scan();
    snprintf(number, sizeof(number), "%d", calls);
    snprintf(second, sizeof(second), "%d", x2_script_flags_images());
    format2(line, sizeof(line), "x2.debug.flags.index", number, second);
    zdbg_text_wrapped("%s", line);
    snprintf(number, sizeof(number), "%d", x2_script_flags_computed());
    format1(line, sizeof(line), "x2.debug.flags.computed", number);
    zdbg_text_colored(COLOR_DIM, "%s", line);
    zdbg_separator();
    /* One flag field. */
    zdbg_input_int(text("x2.debug.flags.bit"), &sFlagBit);
    zdbg_input_int(text("x2.debug.flags.count"), &sFlagCount);
    sFlagCount = sFlagCount < 1 ? 1 : sFlagCount > 31 ? 31 : sFlagCount;
    sFlagBit = sFlagBit < 0 ? 0 : sFlagBit > FLAG_AREA_BITS - sFlagCount ? FLAG_AREA_BITS - sFlagCount : sFlagBit;
    snprintf(number, sizeof(number), "%d", x2_xglFlagsGet(sFlagBit, sFlagCount));
    format1(line, sizeof(line), "x2.debug.flags.value_now", number);
    zdbg_text("%s", line);
    if (x2_script_flags_text(sFlagBit, sFlagCount, value, sizeof(value)) > 0)
        format1(line, sizeof(line), "x2.debug.flags.scripts", value);
    else
        snprintf(line, sizeof(line), "%s", text("x2.debug.flags.no_scripts"));
    zdbg_text_wrapped("%s", line);
    zdbg_input_int(text("x2.debug.flags.new_value"), &sFlagValue);
    snprintf(line, sizeof(line), "x2.flag offset=%d count=%d value=%d", sFlagBit, sFlagCount, sFlagValue);
    if (zdbg_button(text("x2.debug.flags.set")))
        request("%s", line);
    zdbg_tooltip(line);
    zdbg_same_line();
    snprintf(line, sizeof(line), "x2.flag offset=%d count=%d value=0", sFlagBit, sFlagCount);
    if (zdbg_button(text("x2.debug.flags.clear")))
        request("%s", line);
    zdbg_tooltip(line);
    zdbg_badge(text("x2.debug.attention"), ZDBG_STATE_WARNING);
    zdbg_text_wrapped("%s", text("x2.debug.flags.warning"));
    if (zdbg_button(text("x2.debug.flags.keep")))
        request("x2.flags_copy keep=1");
    zdbg_tooltip(text("x2.debug.action.flags_copy.help"));
    zdbg_same_line();
    zdbg_begin_disabled(x2_debug_flags_copy_kept() ? 0 : text("x2.debug.flags.no_copy"));
    if (zdbg_button(text("x2.debug.flags.restore")))
        request("x2.flags_copy keep=0");
    zdbg_end_disabled();
    /* The fields the scripts name. */
    if (zdbg_collapsing_header(text("x2.debug.flags.used"), true)) {
        zdbg_checkbox(text("x2.debug.flags.only_set"), &sOnlySet);
        fields = calls;
        if (zdbg_begin_table("fields", 3, 240)) {
            zdbg_table_column(text("x2.debug.flags.field_column"));
            zdbg_table_column(text("x2.debug.flags.value_column"));
            zdbg_table_column(text("x2.debug.flags.scripts_column"));
            zdbg_table_headers();
            for (i = 0; i < fields && shown < 500; i++) {
                int image, position, bit, count, write, v;

                if (!x2_script_flags_get(i, &image, &position, &bit, &count, &write))
                    break;
                int again = 0, k;

                if (bit < 0 || bit + count > FLAG_AREA_BITS || count < 1 || count > 31)
                    continue;
                /* Several scripts name the same field: it is listed once, with all of them. */
                for (k = 0; k < i && !again; k++) {
                    int other_image, other_position, other_bit, other_count, other_write;

                    again = x2_script_flags_get(k, &other_image, &other_position, &other_bit, &other_count, &other_write) &&
                            other_bit == bit && other_count == count;
                }
                if (again)
                    continue;
                v = x2_xglFlagsGet(bit, count);
                if (sOnlySet && v == 0)
                    continue;
                zdbg_push_id(i);
                zdbg_table_next_row();
                zdbg_table_next_column();
                if (count == 1)
                    snprintf(value, sizeof(value), "%d", bit);
                else
                    snprintf(value, sizeof(value), "%d+%d", bit, count);
                if (zdbg_selectable(value, bit == sFlagBit)) {
                    sFlagBit = bit;
                    sFlagCount = count;
                }
                zdbg_table_next_column();
                zdbg_text("%d", v);
                zdbg_table_next_column();
                x2_script_flags_text(bit, count, value, sizeof(value));
                zdbg_text("%s", value);
                zdbg_pop_id();
                shown++;
            }
            zdbg_end_table();
        }
    }
}

/* ---- Sound test ---- */

static char sBank[48] = "";
static char sMusic[48] = "";
static int sSlot = 3, sNote = 1, sBankChoice, sMusicChoice;

static void draw_sound_test(void *user) {
    static ZdbgChoice banks[1024], songs[256];
    const int bank_count = x2_debug_list(X2_DEBUG_LIST_BANKS, banks, 1024);
    const int song_count = x2_debug_list(X2_DEBUG_LIST_SONGS, songs, 256);
    char line[160];
    (void)user;

    zdbg_text_wrapped("%s", text("x2.debug.sound_test.intro"));
    for (int i = 0; i < bank_count; i++) {
        if (strcmp(banks[i].name, sBank) == 0)
            sBankChoice = i;
    }
    for (int i = 0; i < song_count; i++) {
        if (strcmp(songs[i].name, sMusic) == 0)
            sMusicChoice = i;
    }
    if (bank_count > 0 && zdbg_combo(text("x2.debug.sound_test.bank_list"), banks, bank_count, &sBankChoice))
        snprintf(sBank, sizeof(sBank), "%s", banks[sBankChoice].name);
    zdbg_input_text(text("x2.debug.sound_test.bank"), sBank, sizeof(sBank));
    zdbg_tooltip(text("x2.debug.action.sound_effect.help"));
    zdbg_input_int(text("x2.debug.sound_test.slot"), &sSlot);
    zdbg_input_int(text("x2.debug.sound_test.note"), &sNote);
    sSlot = sSlot < 1 ? 1 : sSlot > 21 ? 21 : sSlot;
    sNote = sNote < 0 ? 0 : sNote > 127 ? 127 : sNote;
    snprintf(line, sizeof(line), "x2.sound_effect bank=\"%s\" slot=%d note=%d", sBank, sSlot, sNote);
    if (zdbg_button(text("x2.debug.sound_test.play_effect")) && sBank[0])
        request("%s", line);
    zdbg_tooltip(line);
    zdbg_separator();
    if (song_count > 0 && zdbg_combo(text("x2.debug.sound_test.song_list"), songs, song_count, &sMusicChoice))
        snprintf(sMusic, sizeof(sMusic), "%s", songs[sMusicChoice].name);
    zdbg_input_text(text("x2.debug.sound_test.music"), sMusic, sizeof(sMusic));
    zdbg_tooltip(text("x2.debug.action.sound_music.help"));
    snprintf(line, sizeof(line), "x2.sound_music name=\"%s\"", sMusic);
    if (zdbg_button(text("x2.debug.sound_test.play_music")) && sMusic[0])
        request("%s", line);
    zdbg_tooltip(line);
    zdbg_same_line();
    if (zdbg_button(text("x2.debug.media.stop")))
        request("x2.sound_stop");
    zdbg_tooltip(text("x2.debug.action.sound_stop.help"));
}

/* ---- Text check ---- */

static char sFilter[48] = "";

/* The text of an entry with the bytes below 32 written as {N}, and the bytes above 126 as their hex. */
static void written_out(const char *source, char *out, size_t size) {
    size_t used = 0;

    for (; *source != 0 && used + 8 < size; source++) {
        unsigned char c = (unsigned char)*source;

        if (c < 32)
            used += (size_t)snprintf(out + used, size - used, "{%d}", c);
        else if (c > 126)
            used += (size_t)snprintf(out + used, size - used, "{x%02x}", c);
        else
            out[used++] = (char)c;
    }
    out[used] = 0;
}

static void draw_text_check(void *user) {
    char shown[TEXT_SIZE * 2];
    int id, rows = 0;
    (void)user;

    zdbg_text_wrapped("%s", text("x2.debug.text.intro"));
    zdbg_input_text(text("x2.debug.text.filter"), sFilter, sizeof(sFilter));
    if (!zdbg_begin_table("texts", 3, 360))
        return;
    zdbg_table_column(text("x2.debug.text.id_column"));
    zdbg_table_column(text("x2.debug.text.unit_column"));
    zdbg_table_column(text("x2.debug.text.shown_column"));
    zdbg_table_headers();
    for (id = 0; id < X2_TEXT_COUNT && rows < 4000; id++) {
        const char *string = x2_text((X2TextId)id);

        written_out(string, shown, sizeof(shown));
        if (sFilter[0] && strstr(shown, sFilter) == 0)
            continue;
        zdbg_table_next_row();
        zdbg_table_next_column();
        zdbg_text("%d", id);
        zdbg_table_next_column();
        zdbg_text("%d", (int)x2_text_keys[id].unit);
        zdbg_table_next_column();
        zdbg_text_wrapped("%s", shown);
        rows++;
    }
    zdbg_end_table();
    zdbg_text_colored(COLOR_DIM, "%d / %d", rows, X2_TEXT_COUNT);
}

/* ---- Registration ---- */

static void add_panel(const char *id, const char *title, const char *help, void (*draw)(void *), unsigned flags) {
    ZdbgPanelDesc desc = {0};

    desc.id = id;
    desc.title_key = title;
    desc.group = ZDBG_GROUP_TEST;
    desc.audience = ZDBG_FOR_TESTER;
    desc.help_key = help;
    desc.draw = draw;
    desc.flags = flags;
    zdbg_add_panel(&desc);
}

void x2_debug_tester2_register(void) {
    add_panel("x2.story_flags", "x2.debug.panel.story_flags", "x2.debug.panel.story_flags.help", draw_story_flags,
              ZDBG_CHANGES_GAME);
    add_panel("x2.sound_test", "x2.debug.panel.sound_test", "x2.debug.panel.sound_test.help", draw_sound_test,
              ZDBG_CHANGES_GAME);
    add_panel("x2.text_check", "x2.debug.panel.text_check", "x2.debug.panel.text_check.help", draw_text_check, 0);
}
