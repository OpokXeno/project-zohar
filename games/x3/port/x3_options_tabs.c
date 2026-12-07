/* The tabs of the game's options page (x3_options_tabs.h). */
#include "x3_options_tabs.h"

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
/* The system sound of a cursor move. */
#define TAB_SOUND_MOVE 1

static int tab;
static ZcfgOption *tab_options[TAB_OPTIONS];
static int tab_count;
static int tab_cursor;
static char tab_label[TAB_OPTIONS][TAB_TEXT];
static char tab_value[TAB_OPTIONS][TAB_TEXT];
/* The help of the row under the cursor in lines, the page of it that the help line shows, and the two buffers the
 * shown page alternates between: the help line takes a new text only at a new address. */
static char tab_help[TAB_HELP];
static char tab_help_shown[2][TAB_HELP];
static int tab_help_buffer;
static int tab_help_pages;
static int tab_help_page;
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
            if (line > first && line < first + TAB_HELP_LINES) {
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
    if (tab_count > 0) {
        zsettings_page_help(tab_options[tab_cursor], tab_help, sizeof(tab_help) - 64);
        help_wrap(tab_help, TAB_HELP_WIDTH);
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

/* Opens a tab. The game's options have a help of their own, which the host sets. */
static void tab_open(int next) {
    tab = next;
    tab_cursor = 0;
    if (tab == 0) {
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
 * them as well. The help starts again only for another option. */
static int tab_step(void) {
    MenuPadStatus *pad = x3_menuPadStatusGet();
    ZcfgOption *at = tab_cursor < tab_count ? tab_options[tab_cursor] : 0;
    ZcfgOption *option;
    int step = 0;

    rows_refresh();
    if ((tab_cursor < tab_count ? tab_options[tab_cursor] : 0) != at) {
        help_set();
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
        }
        return 0;
    }
    if (x3_menuPadConfirmPressed()) {
        if (zsettings_page_step(option, 1)) {
            x3_seVoiceStartDefault(TAB_SOUND_MOVE);
            rows_refresh();
            help_set();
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
    guide_set(0);
}

int x3_options_tabs_current(void) {
    return tab;
}

int x3_options_tabs_update(void) {
    u32 pressed = x3_menuPadStatusGet()->pressed;

    if (pressed & (PAD_L1 | PAD_R1)) {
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

/* Drawn as the game draws its own options (optionListDraw): a name column and a value column, the row under the
 * cursor on a highlight bar with the arrows beside its value, and the number of the page under the list when the
 * tab has several. */
void x3_options_tabs_list_draw(int y) {
    char page_text[16];
    FontRect rect;
    ScreenPoint arrow;
    int x = TAB_LIST_X;
    int first = tab_cursor / TAB_ROWS * TAB_ROWS;
    int pages = (tab_count + TAB_ROWS - 1) / TAB_ROWS;
    int count = tab_count - first;
    int row_y;
    int i;

    if (count > TAB_ROWS) {
        count = TAB_ROWS;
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
        x3_xglFontPrintIndexed(x + 0x11, y + 0xF + i * TAB_ROW_HEIGHT, tab_label[first + i]);
    }
    for (i = 0; i < count; i++) {
        row_y = y + 0xF + i * TAB_ROW_HEIGHT;
        if (first + i == tab_cursor) {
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
    if (pages >= 2) {
        snprintf(page_text, sizeof(page_text), "%d/%d", first / TAB_ROWS + 1, pages);
        text_grey();
        x3_xglFontPrintIndexed(x + TAB_LIST_WIDTH - 0x10 - text_width(page_text), y + count * TAB_ROW_HEIGHT + 0x1C,
                               page_text);
    }
}
