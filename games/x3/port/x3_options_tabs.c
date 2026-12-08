/* The tabs of the game's options page (x3_options_tabs.h). */
#include "x3_options_tabs.h"

#include "x3_frame.h"
#include "x3_module.h"
#include "x3_text.h"
#include "main/fontQueue.h"
#include "main/fontSprite.h"
#include "main/fontWidth.h"
#include "main/helpLine.h"
#include "main/keyGuide.h"
#include "main/menuStatusWindows.h"
#include "main/padStatus.h"
#include "main/sound_driver.h"
#include "main/xglFontEscape.h"
#include "main/xgl_pad.h"

#include "zohar/zcfg.h"
#include "zohar/zsettings_page.h"

#include <stdio.h>
#include <string.h>

#define TAB_OPTIONS 64
#define TAB_ROWS 10
#define TAB_CHOICES 64
#define TAB_CHOICE_ROWS 8
#define TAB_TEXT 96
#define TAB_HELP 1536
#define TAB_HELP_LINES 3
/* The widest line of a help: a wider text makes the help line scroll. */
#define TAB_HELP_WIDTH 0x1D0
/* The width of the row of names. */
#define TAB_BAR_WIDTH 0x1A0
/* The list of a program tab: its left edge, the width of its name column, its whole width and the height of a row. */
#define TAB_LIST_X 0x20
#define TAB_NAME_WIDTH 0x110
#define TAB_LIST_WIDTH 0x1C0
#define TAB_ROW_HEIGHT 22
/* The colours of the game's option list: a text, the text under the cursor, the cursor's bar, a window and its
 * frame, the lines between the rows and the arrows beside a value. */
#define TAB_COLOR_BAR (((u64)0x40 << 24) | 0xE3FF5F)
#define TAB_COLOR_WINDOW 0x73221E1D
#define TAB_COLOR_FRAME 0x73312A29
#define TAB_COLOR_LINE 0x73423732
#define TAB_COLOR_ARROW 0x80562E2D
/* The system sounds: cursor move, decide, buzzer/reject and cancel. */
#define TAB_SOUND_MOVE 1
#define TAB_SOUND_CONFIRM 2
#define TAB_SOUND_BUZZER 3
#define TAB_SOUND_CANCEL 8

static int tab;
static ZcfgOption *tab_options[TAB_OPTIONS];
static int tab_count;
static int tab_cursor;
static char tab_label[TAB_OPTIONS][TAB_TEXT];
static char tab_value[TAB_OPTIONS][TAB_TEXT];
/* The choice-picker popup for the option under the cursor. */
static int choice_open;
static ZcfgOption *choice_option;
static int choice_values[TAB_CHOICES];
static char choice_text[TAB_CHOICES][TAB_TEXT];
static int choice_count;
static int choice_cursor;
static int choice_width;
/* The help of the row under the cursor in lines, the page of it that the help line shows, and the two buffers the
 * shown page alternates between: the help line takes a new text only at a new address. */
static char tab_help[TAB_HELP];
static char tab_help_shown[2][TAB_HELP];
static int tab_help_buffer;
static int tab_help_pages;
static int tab_help_page;
static int tab_help_widening;
/* The host's key guide, which names the square button while the help has more than one page. */
static X3OptionsTabsGuide tab_guide;
static int tab_guide_more;

/* The program's settings the tabs show. */
static ZcfgRegistry *tab_registry(void) {
    const ZGameRunArgs *session = x3_session();

    return session != 0 ? session->config : 0;
}

static void text_grey(void) {
    x3_xglFontSetColor(0x62, 0x62, 0x62);
}

static void text_chosen(void) {
    x3_xglFontSetColor(0x5D, 0x7B, 0x76);
}

/* The width of a text in the font of the lists. */
static int text_width(const char *text) {
    return x3_xglFontGetFormattedWidth(text);
}

/* The width of the first length characters of a line of the help, as the help line measures its text. */
static int help_width(const char *line, int length) {
    char copy[256];

    if (length > (int)sizeof(copy) - 1) {
        length = (int)sizeof(copy) - 1;
    }
    memcpy(copy, line, (size_t)length);
    copy[length] = 0;
    return x3_xglFontGetMultilineWidth(copy);
}

/* Puts newlines in text so that no line of the help passes width pixels: at the last space that fits, or inside a
 * word longer than a line. */
static void help_wrap(char *text, int width) {
    char *line = text;
    char *space = 0;
    char *p;

    for (p = text; *p != 0; p++) {
        if (*p == '\n') {
            line = p + 1;
            space = 0;
            continue;
        }
        if (*p == ' ') {
            space = p;
        }
        if (p > line && help_width(line, (int)(p - line) + 1) > width) {
            if (space != 0 && space > line) {
                *space = '\n';
                p = space;
            } else {
                /* A word longer than a line breaks before this character. */
                if (strlen(text) >= TAB_HELP - 2) {
                    return;
                }
                memmove(p + 1, p, strlen(p) + 1);
                *p = '\n';
            }
            line = p + 1;
            space = 0;
        }
    }
}

static void guide_set(int more_help) {
    tab_guide_more = more_help;
    if (tab_guide != 0) {
        tab_guide(more_help);
    }
}

/* The page of the help that the help line shows, in the buffer other than the one it shows now. */
static void help_show(void) {
    const char *p = tab_help;
    char *out;
    int line = 0;
    int first = tab_help_page * TAB_HELP_LINES;
    int n = 0;

    tab_help_buffer ^= 1;
    out = tab_help_shown[tab_help_buffer];
    for (; *p != 0 && line < first + TAB_HELP_LINES; p++) {
        if (*p == '\n') {
            line++;
            if (line > first && line < first + TAB_HELP_LINES && n < TAB_HELP - 2) {
                out[n++] = '\r';
                out[n++] = '\n';
            }
            continue;
        }
        if (line >= first && n < TAB_HELP - 1) {
            out[n++] = *p;
        }
    }
    out[n] = 0;
    x3_helpLineSetText(out);
}

/* The help of the row under the cursor, from its first page. */
static void help_set(void) {
    const char *p;
    int lines = 1;

    tab_help[0] = 0;
    tab_help_widening = x3_frame_span_widening();
    if (tab_count > 0) {
        zsettings_page_help(tab_options[tab_cursor], tab_help, sizeof(tab_help) - 64);
        help_wrap(tab_help, TAB_HELP_WIDTH + tab_help_widening);
    }
    for (p = tab_help; *p != 0; p++) {
        if (*p == '\n') {
            lines++;
        }
    }
    tab_help_pages = (lines + TAB_HELP_LINES - 1) / TAB_HELP_LINES;
    tab_help_page = 0;
    help_show();
    if ((tab_help_pages > 1) != tab_guide_more) {
        guide_set(tab_help_pages > 1);
    }
}

/* A text as wide as room at most: without the words in brackets that explain a choice, then cut short with two
 * dots. */
static void fit_text(char *text, int room) {
    char *bracket;
    int n;

    if (text_width(text) <= room) {
        return;
    }
    bracket = strstr(text, " (");
    if (bracket != 0) {
        *bracket = 0;
    }
    if (text_width(text) <= room) {
        return;
    }
    n = (int)strlen(text);
    while (n > 0 && text_width(text) + text_width("..") > room) {
        text[--n] = 0;
    }
    strcat(text, "..");
}

/* The rows of the tab and their texts, as the settings hold them now with the changes not yet in them. The cursor
 * stays on its option while that is a row. */
static void rows_refresh(void) {
    ZcfgOption *at = tab_cursor < tab_count ? tab_options[tab_cursor] : 0;
    int i;

    tab_count = zsettings_page_rows(tab_registry(), tab, tab_options, TAB_OPTIONS);
    for (i = 0; i < tab_count; i++) {
        if (tab_options[i] == at) {
            tab_cursor = i;
            break;
        }
    }
    if (tab_cursor >= tab_count) {
        tab_cursor = tab_count > 0 ? tab_count - 1 : 0;
    }
    for (i = 0; i < tab_count; i++) {
        zsettings_page_label(tab_options[i], tab_label[i], TAB_TEXT - 4);
        zsettings_page_value(tab_options[i], tab_value[i], TAB_TEXT - 4);
        fit_text(tab_label[i], TAB_NAME_WIDTH - 0x18);
        fit_text(tab_value[i], TAB_LIST_WIDTH - TAB_NAME_WIDTH - 0x30);
    }
}

/* Opens the choice-picker popup for option at its current choice. */
static void choice_open_at(ZcfgOption *option) {
    int current = zsettings_page_current(option);
    int max_width = TAB_LIST_WIDTH;
    int i;

    choice_option = option;
    choice_count = zsettings_page_choices(option, choice_values, TAB_CHOICES);
    choice_cursor = 0;
    choice_width = TAB_LIST_WIDTH - TAB_NAME_WIDTH;
    for (i = 0; i < choice_count; i++) {
        int width;

        zsettings_page_choice_text(option, choice_values[i], choice_text[i], TAB_TEXT - 4);
        fit_text(choice_text[i], max_width - 0x22);
        width = text_width(choice_text[i]) + 0x22;
        if (width > choice_width) {
            choice_width = width;
        }
        if (choice_values[i] == current) {
            choice_cursor = i;
        }
    }
    if (choice_width > max_width) {
        choice_width = max_width;
    }
    choice_open = choice_count > 0;
}

/* Opens a tab. The game's options have a help of their own, which the host sets on the next frame; clearing the
 * help line here avoids a one-frame flash of the previous program tab's help. */
static void tab_open(int next) {
    tab = next;
    tab_cursor = 0;
    choice_open = 0;
    choice_option = 0;
    if (tab == 0) {
        x3_helpLineSetText(0);
        if (tab_guide_more) {
            guide_set(0);
        }
        return;
    }
    rows_refresh();
    help_set();
}

/* Moves a cursor of count rows one step, around the ends. */
static int cursor_move(int cursor, int count, int step) {
    if (count <= 0) {
        return 0;
    }
    return (cursor + step + count) % count;
}

/* One update of a program tab: 1 for the cancel button. The rows are read again each time, since a change waits for
 * the program's turn to be in the settings (zsettings_page_main_turn) and the program's own settings page changes
 * them as well. The help starts again for another option or when the wide-frame span changes. */
static int tab_step(void) {
    MenuPadStatus *pad = x3_menuPadStatusGet();
    ZcfgOption *at = tab_cursor < tab_count ? tab_options[tab_cursor] : 0;
    ZcfgOption *option;
    int step = 0;

    rows_refresh();
    if ((tab_cursor < tab_count ? tab_options[tab_cursor] : 0) != at ||
        tab_help_widening != x3_frame_span_widening()) {
        help_set();
    }
    if (choice_open && (tab_count <= 0 || tab_options[tab_cursor] != choice_option)) {
        choice_open = 0;
        choice_option = 0;
    }
    if (choice_open) {
        if (x3_menuPadCancelPressed()) {
            x3_seVoiceStartDefault(TAB_SOUND_CANCEL);
            choice_open = 0;
            choice_option = 0;
            return 0;
        }
        if (x3_menuPadConfirmPressed()) {
            if (choice_cursor < choice_count) {
                zsettings_page_set(choice_option, choice_values[choice_cursor]);
            }
            x3_seVoiceStartDefault(TAB_SOUND_CONFIRM);
            choice_open = 0;
            choice_option = 0;
            rows_refresh();
            help_set();
            return 0;
        }
        if (pad->repeated & PAD_UP) {
            step = -1;
        } else if (pad->repeated & PAD_DOWN) {
            step = 1;
        }
        if (step != 0 && choice_count > 1) {
            x3_seVoiceStartDefault(TAB_SOUND_MOVE);
            choice_cursor = cursor_move(choice_cursor, choice_count, step);
        }
        return 0;
    }
    if (x3_menuPadCancelPressed()) {
        return 1;
    }
    if (tab_count <= 0) {
        return 0;
    }
    option = tab_options[tab_cursor];
    if (pad->repeated & PAD_UP) {
        step = -1;
    } else if (pad->repeated & PAD_DOWN) {
        step = 1;
    }
    if (step != 0) {
        if (tab_count > 1) {
            x3_seVoiceStartDefault(TAB_SOUND_MOVE);
            tab_cursor = cursor_move(tab_cursor, tab_count, step);
            help_set();
        }
        return 0;
    }
    if (pad->repeated & (PAD_LEFT | PAD_RIGHT)) {
        if (zsettings_page_step(option, (pad->repeated & PAD_LEFT) != 0 ? -1 : 1)) {
            x3_seVoiceStartDefault(TAB_SOUND_MOVE);
            rows_refresh();
            help_set();
        } else {
            x3_seVoiceStartDefault(TAB_SOUND_BUZZER);
        }
        return 0;
    }
    if (x3_menuPadConfirmPressed()) {
        if (zsettings_page_choices(option, 0, 0) > 0) {
            choice_open_at(option);
            x3_seVoiceStartDefault(TAB_SOUND_CONFIRM);
        } else if (zcfg_type(option) == ZCFG_BOOL) {
            if (zsettings_page_step(option, 1)) {
                x3_seVoiceStartDefault(TAB_SOUND_MOVE);
                rows_refresh();
                help_set();
            }
        }
        return 0;
    }
    if ((pad->pressed & PAD_SQUARE) && tab_help_pages > 1) {
        x3_seVoiceStartDefault(TAB_SOUND_MOVE);
        tab_help_page = (tab_help_page + 1) % tab_help_pages;
        help_show();
    }
    return 0;
}

void x3_options_tabs_open(X3OptionsTabsGuide guide) {
    tab_guide = guide;
    tab = 0;
    tab_cursor = 0;
    choice_open = 0;
    choice_option = 0;
    choice_count = 0;
    choice_cursor = 0;
    tab_help_widening = 0;
    guide_set(0);
}

int x3_options_tabs_current(void) {
    return tab;
}

int x3_options_tabs_update(void) {
    u32 pressed = x3_menuPadStatusGet()->pressed;

    if (!choice_open && (pressed & (PAD_L1 | PAD_R1))) {
        x3_seVoiceStartDefault(TAB_SOUND_MOVE);
        tab_open(cursor_move(tab, ZSETTINGS_PAGE_TAB_COUNT, (pressed & PAD_L1) != 0 ? -1 : 1));
        return X3_OPTIONS_TABS_CHANGED;
    }
    if (tab == 0) {
        return X3_OPTIONS_TABS_GAME;
    }
    return tab_step() ? X3_OPTIONS_TABS_CANCEL : X3_OPTIONS_TABS_PROGRAM;
}

void x3_options_tabs_guide_add(void) {
    x3_keyGuideAddEntry(PAD_R1, x3_text(X3_TEXT_MAIN_OPTIONS_TAB_KEY));
    x3_keyGuideAddEntry(PAD_L1, 0);
}

const char *x3_options_tabs_help_key(void) {
    return x3_text(X3_TEXT_MAIN_OPTIONS_HELP_KEY);
}

/* The middle of the name of tab index in the row of names. */
static int tab_center(int index) {
    return X3_OPTIONS_TABS_X + (TAB_BAR_WIDTH * (2 * index + 1)) / (2 * ZSETTINGS_PAGE_TAB_COUNT);
}

/* The open tab's name lies on a highlight bar and has the colour of the value under a cursor. */
void x3_options_tabs_draw(int y) {
    const char *name;
    int i;

    x3_fontQueueColorState(TAB_COLOR_BAR);
    x3_highlightBarDraw(CELL_GS_X(tab_center(tab) - 0x28), CELL_GS_Y(y), 0x50 << 4, 0x13 << 4);
    x3_xglFontPrintTitle();
    x3_xglFontPrintScaleEscape(0xF);
    x3_xglFontPrintShadowEffect(0, 0, 0);
    for (i = 0; i < ZSETTINGS_PAGE_TAB_COUNT; i++) {
        name = zsettings_page_tab_name(i);
        if (i == tab) {
            text_chosen();
        } else {
            text_grey();
        }
        x3_xglFontPrintIndexed(tab_center(i) - text_width(name) / 2, y, name);
    }
}

/* Computes the geometry of the choice-picker popup overlaid on the value column. */
static void choice_popup_layout(int y, int first, int *out_x, int *out_y, int *out_w, int *out_h, int *out_rows,
                                int *out_pages) {
    int box_rows = choice_count < TAB_CHOICE_ROWS ? choice_count : TAB_CHOICE_ROWS;
    int choice_pages = (choice_count + TAB_CHOICE_ROWS - 1) / TAB_CHOICE_ROWS;
    int popup_w = choice_width;
    int popup_h = box_rows * TAB_ROW_HEIGHT + (choice_pages >= 2 ? 0x2B : 0x19);
    int popup_x = TAB_LIST_X + TAB_LIST_WIDTH - popup_w;
    int popup_y = y + (tab_cursor - first) * TAB_ROW_HEIGHT;
    int max_bottom = y + TAB_ROWS * TAB_ROW_HEIGHT + 0x19;

    if (popup_y + popup_h > max_bottom) {
        popup_y = max_bottom - popup_h;
    }
    if (popup_y < y) {
        popup_y = y;
    }
    *out_x = popup_x;
    *out_y = popup_y;
    *out_w = popup_w;
    *out_h = popup_h;
    *out_rows = box_rows;
    *out_pages = choice_pages;
}

/* Drawn as the game draws its own options (optionListDraw): a name column and a value column, the row under the
 * cursor on a highlight bar with the arrows beside its value, the number of the page under the list when the
 * tab has several, and the choice-picker popup overlaid on the value column when open. */
void x3_options_tabs_list_draw(int y) {
    char page_text[16];
    FontRect rect;
    ScreenPoint arrow;
    int x = TAB_LIST_X;
    int first = tab_cursor / TAB_ROWS * TAB_ROWS;
    int pages = (tab_count + TAB_ROWS - 1) / TAB_ROWS;
    int count = tab_count - first;
    int choice_showing = choice_open && choice_count > 0;
    int popup_x = 0;
    int popup_y = 0;
    int popup_w = 0;
    int popup_h = 0;
    int popup_rows = 0;
    int popup_pages = 0;
    int row_y;
    int i;

    if (count > TAB_ROWS) {
        count = TAB_ROWS;
    }
    if (choice_showing) {
        choice_popup_layout(y, first, &popup_x, &popup_y, &popup_w, &popup_h, &popup_rows, &popup_pages);
    }
    rect.left = CELL_GS_X(x);
    rect.top = CELL_GS_Y(y);
    rect.right = CELL_GS_X(x + TAB_NAME_WIDTH);
    rect.bottom = CELL_GS_Y(y + count * TAB_ROW_HEIGHT + 0x19);
    x3_fontQueueColorState(TAB_COLOR_WINDOW);
    x3_xglFontDrawBoxBlend(&rect, 2, TAB_COLOR_FRAME, 1);
    rect.left = CELL_GS_X(x + TAB_NAME_WIDTH);
    rect.right = CELL_GS_X(x + TAB_LIST_WIDTH);
    x3_fontQueueColorState(TAB_COLOR_WINDOW);
    x3_xglFontDrawBoxBlend(&rect, 2, TAB_COLOR_FRAME, 1);
    rect.top = CELL_GS_Y(y + 0xF);
    x3_fontQueueColorState(TAB_COLOR_LINE);
    for (i = 0; i < count + 1; i++) {
        x3_fontQueueLine(CELL_GS_X(x + 2), rect.top, CELL_GS_X(x + TAB_NAME_WIDTH - 2), rect.top);
        x3_fontQueueLine(CELL_GS_X(x + TAB_NAME_WIDTH + 2), rect.top, CELL_GS_X(x + TAB_LIST_WIDTH - 2), rect.top);
        rect.top += TAB_ROW_HEIGHT << 4;
    }
    if (count > 0) {
        x3_fontQueueColorState(TAB_COLOR_BAR);
        x3_highlightBarDraw(CELL_GS_X(x + 2), CELL_GS_Y(y + 0xF + (tab_cursor - first) * TAB_ROW_HEIGHT),
                            (TAB_LIST_WIDTH - 4) << 4, TAB_ROW_HEIGHT << 4);
    }
    x3_xglFontPrintTitle();
    x3_xglFontPrintScaleEscape(0xF);
    x3_xglFontPrintShadowEffect(0, 0, 0);
    text_grey();
    for (i = 0; i < count; i++) {
        row_y = y + 0xF + i * TAB_ROW_HEIGHT;
        if (choice_showing && popup_x < x + TAB_NAME_WIDTH && row_y + TAB_ROW_HEIGHT > popup_y &&
            row_y < popup_y + popup_h) {
            continue;
        }
        x3_xglFontPrintIndexed(x + 0x11, row_y, tab_label[first + i]);
    }
    for (i = 0; i < count; i++) {
        row_y = y + 0xF + i * TAB_ROW_HEIGHT;
        if (choice_showing && row_y + TAB_ROW_HEIGHT > popup_y && row_y < popup_y + popup_h) {
            continue;
        }
        if (first + i == tab_cursor && !choice_showing) {
            x3_fontQueueColorState(TAB_COLOR_ARROW);
            arrow.x = CELL_GS_X(x + TAB_NAME_WIDTH - 3);
            arrow.y = CELL_GS_Y(row_y + 3);
            x3_fontDrawRotatedSpriteU143(&arrow, 3, 0x110, 0x110);
            arrow.x = CELL_GS_X(x + TAB_NAME_WIDTH + 0x15 + text_width(tab_value[first + i]));
            x3_fontDrawRotatedSpriteU143(&arrow, 1, 0x110, 0x110);
            text_chosen();
        } else {
            text_grey();
        }
        x3_xglFontPrintIndexed(x + TAB_NAME_WIDTH + 0x11, row_y, tab_value[first + i]);
    }
    if (pages >= 2 && !(choice_showing && y + count * TAB_ROW_HEIGHT + 0x1C < popup_y + popup_h)) {
        snprintf(page_text, sizeof(page_text), "%d/%d", first / TAB_ROWS + 1, pages);
        text_grey();
        x3_xglFontPrintIndexed(x + TAB_LIST_WIDTH - 0x10 - text_width(page_text), y + count * TAB_ROW_HEIGHT + 0x1C,
                               page_text);
    }
    if (choice_showing) {
        int choice_first = choice_cursor / TAB_CHOICE_ROWS * TAB_CHOICE_ROWS;
        int choice_visible = choice_count - choice_first;
        s32 saved_depth = x3_xglFontGetDepthIndex();

        if (choice_visible > TAB_CHOICE_ROWS) {
            choice_visible = TAB_CHOICE_ROWS;
        }
        x3_xglFontDepthIndexAdd(4);
        rect.left = CELL_GS_X(popup_x);
        rect.top = CELL_GS_Y(popup_y);
        rect.right = CELL_GS_X(popup_x + popup_w);
        rect.bottom = CELL_GS_Y(popup_y + popup_h);
        x3_fontQueueColorState(TAB_COLOR_WINDOW);
        x3_xglFontDrawBoxBlend(&rect, 2, TAB_COLOR_FRAME, 1);
        rect.top = CELL_GS_Y(popup_y + 0xF);
        x3_fontQueueColorState(TAB_COLOR_LINE);
        for (i = 0; i < popup_rows + 1; i++) {
            x3_fontQueueLine(CELL_GS_X(popup_x + 2), rect.top, CELL_GS_X(popup_x + popup_w - 2), rect.top);
            rect.top += TAB_ROW_HEIGHT << 4;
        }
        x3_fontQueueColorState(TAB_COLOR_BAR);
        x3_highlightBarDraw(CELL_GS_X(popup_x + 2),
                            CELL_GS_Y(popup_y + 0xF + (choice_cursor - choice_first) * TAB_ROW_HEIGHT),
                            (popup_w - 4) << 4, TAB_ROW_HEIGHT << 4);
        x3_xglFontPrintTitle();
        x3_xglFontPrintScaleEscape(0xF);
        x3_xglFontPrintShadowEffect(0, 0, 0);
        for (i = 0; i < choice_visible; i++) {
            if (choice_first + i == choice_cursor) {
                text_chosen();
            } else {
                text_grey();
            }
            x3_xglFontPrintIndexed(popup_x + 0x11, popup_y + 0xF + i * TAB_ROW_HEIGHT,
                                   choice_text[choice_first + i]);
        }
        if (popup_pages >= 2) {
            snprintf(page_text, sizeof(page_text), "%d/%d", choice_first / TAB_CHOICE_ROWS + 1, popup_pages);
            text_grey();
            x3_xglFontPrintIndexed(popup_x + popup_w - 0x10 - text_width(page_text),
                                   popup_y + 0xF + popup_rows * TAB_ROW_HEIGHT + 2, page_text);
        }
        x3_xglFontSetDepthIndex(saved_depth);
    }
}
