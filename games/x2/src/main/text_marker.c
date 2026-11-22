#include "common.h"
#include "ov01/data_record_get.h"
#include "main/battle_result.h"
#include "main/text_marker.h"
#include "main/choice_menu.h"
#include "main/gr_screen.h"
#include "ov01/gr_gp_init.h"
#include "ov01/menu_panel.h"
#include "ov01/menu_tex_state.h"
#include "main/xgl_cd_arena.h"
#include "x2_text.h"
#include "x2_frame.h"

extern unsigned char x2_textMarkerFound;

/* The ANALYZE panel: its position and open state, then the stats of the analysed enemy. */
typedef struct AnalyzePanel {
    int x;
    int y;
    unsigned char tick;
    unsigned char state;
    unsigned char unmodeled_0a[2];
    AnalyzeStats stats; /* +0x0C */
} AnalyzePanel;

/* The ANALYZE panel block; the 52-byte struct is followed by padding up to the pointer table. */
static AnalyzePanel analyzePanel;
/* Page-marker positions recorded by textMarkerScan (16 entries). */
static unsigned char *textMarkerPtrs[16];

#define PAGE_MARKER_LEAD 0xA1
#define PAGE_MARKER_TRAIL 0xFC
#define PAGE_MARKER_FILLER 7
/* Order key (ot) of the ANALYZE text, not a colour. */
#define FONT_ORDER_DEFAULT 0xFFFFF0
#define BOX_OPEN_STEPS 4       /* opening box: tick 0..4 scales the size */
#define CHOICE_VALUE_UNIT 0x10 /* ChoiceMenu.flags: values carry a unit mark */
#define CHOICE_ITEM_DIMMED 2   /* ChoiceMenu.itemFlags bit 1: dims the item (textDrawSegment flag 2 halves its alpha) */
#define TEXT_PAGE_WAIT_TICKS 20     /* a page without markers stays up this many ticks */
#define TEXT_LINE_HEIGHT_DEFAULT 24 /* the line advance at the start of every line */
#define TEXT_LINE_HEIGHT_ICON 27    /* control codes 6..8 raise the line to at least this */
#define TEXT_LINE_HEIGHT_SPRITE 34  /* control codes 9..15 raise the line to at least this */
#define TEXT_FONT_ZOOM 16           /* xglFontZoom while a text string is drawn */
#define CHOICE_ROW_HEIGHT 24        /* one row of a choice menu list, in pixels */
#define ANALYZE_PANEL_WIDTH 256     /* the ANALYZE box at its full size */
#define ANALYZE_PANEL_HEIGHT 192

/* The state byte shared by the text entries, the text block and the choice menus: 0 free, 1 open, 2 opening, 3
 * closing (removed for an entry). */
enum TextState { TEXT_STATE_FREE = 0, TEXT_STATE_OPEN = 1, TEXT_STATE_OPENING = 2, TEXT_STATE_CLOSING = 3 };

/* Cuts text at its page-th 0xA1 0xFC page marker: every marker before it becomes two 0x07 bytes and every
 * marker position is recorded for textMarkerRestore. */
void x2_textMarkerScan(unsigned char *text, unsigned char page) {
    int found;

    if (text == 0 || page == 0) {
        return;
    }
    found = 0;
    while (*text != 0) {
        if (text[0] == PAGE_MARKER_LEAD && text[1] == PAGE_MARKER_TRAIL) {
            found++;
            textMarkerPtrs[x2_textMarkerFound] = text;
            x2_textMarkerFound++;
            if (found == page) {
                *text = 0;
                break;
            }
            text[0] = PAGE_MARKER_FILLER;
            text[1] = PAGE_MARKER_FILLER;
            text += 2;
        } else {
            if ((signed char)text[0] < 0) {
                text++;
            }
            text++;
        }
    }
}

/* Writes the 0xA1 0xFC page marker back at every position textMarkerScan recorded, then clears the count. */
void x2_textMarkerRestore(void) {
    int markerIndex;

    markerIndex = 0;
    if (x2_textMarkerFound != 0) {
        do {
            textMarkerPtrs[markerIndex][0] = PAGE_MARKER_LEAD;
            textMarkerPtrs[markerIndex][1] = PAGE_MARKER_TRAIL;
            markerIndex++;
        } while (markerIndex < x2_textMarkerFound);
    }
    x2_textMarkerFound = 0;
}

/* Counts the page markers before the terminating zero: the walk of textMarkerScan without its writes. */
int x2_textMarkerCount(unsigned char *text) {
    int markerCount;

    if (text == 0) {
        return 0;
    }
    markerCount = 0;
    while (*text != 0) {
        if (text[0] == PAGE_MARKER_LEAD && text[1] == PAGE_MARKER_TRAIL) {
            markerCount++;
            text += 2;
        } else {
            if ((signed char)text[0] < 0) {
                text++;
            }
            text++;
        }
    }
    return markerCount;
}

#include "main/pad.h"
#include "main/font_obj.h"
#include "main/menu_draw.h"
#include "main/pt_member.h"
#include "main/text_window.h"
#include "main/xgl_font.h"
#include "main/xgl_tick.h"

/* A choice menu as the draw reads it (main/choice_menu.h). */
typedef ChoiceMenuRecord ChoiceMenu;

extern TextWindow textWindow;

/* Advances one text entry: state 2 ticks in, state 1 pages through its text, state 3 ticks out. */
void x2_textEntryUpdate(TextEntry *entry) {
    unsigned char state;
    int markerCount;

    if (entry == 0) {
        return;
    }
    state = entry->state;
    switch (state) {
    case TEXT_STATE_OPENING:
        entry->tick++;
        if (entry->tick >= BOX_OPEN_STEPS) {
            entry->tick = 0;
            entry->state = TEXT_STATE_OPEN;
        }
        break;
    case TEXT_STATE_CLOSING:
        entry->tick--;
        if (entry->tick == 0) {
            entry->state = TEXT_STATE_FREE;
        }
        break;
    case TEXT_STATE_OPEN:
        if (entry->pages == 0) {
            break;
        }
        if (entry->count != 0) {
            markerCount = x2_textMarkerCount(entry->pages[entry->page]);
            if (markerCount < entry->count) {
                if (entry->pages[entry->page + 1] != 0) {
                    entry->count = state;
                    entry->page++;
                } else {
                    entry->count = markerCount;
                    entry->atLastPage = state;
                }
            }
        } else {
            entry->tick++;
            if (entry->tick >= TEXT_PAGE_WAIT_TICKS) {
                entry->page++;
                if (entry->pages[entry->page] == 0) {
                    entry->page = 0;
                }
                entry->tick = 0;
            }
        }
        break;
    }
}

extern unsigned char x2_textLineHeight;

/* A pair of words per control code, read by the draw calls of codes 9..15 and 16..29. */
typedef struct TextDrawPair {
    int first;
    int second;
} TextDrawPair;

TextDrawPair x2_textCodeUv9[7] = {{.first = 440, .second = 130}, {.first = 464, .second = 130},
                               {.first = 488, .second = 130}, {.first = 440, .second = 172},
                               {.first = 464, .second = 172}, {.first = 488, .second = 172},
                               {.first = 440, .second = 214}};
TextDrawPair x2_textCodeUv16[15] = {
    {.first = 632, .second = 172}, {.first = 668, .second = 172}, {.first = 668, .second = 155},
    {.first = 704, .second = 155}, {.first = 632, .second = 104}, {.first = 668, .second = 104},
    {.first = 704, .second = 104}, {.first = 632, .second = 121}, {.first = 668, .second = 121},
    {.first = 704, .second = 121}, {.first = 632, .second = 138}, {.first = 668, .second = 138},
    {.first = 704, .second = 138}, {.first = 632, .second = 155}, {.first = 0, .second = 0}};

/* Draws one inline control code of a text line at (x, y) and returns how far the line advances. */
int x2_textDrawControlCode(int x, int y, int code) {
    GrPacket packet;
    int advance;

    advance = 0;
    x2_menuTexFlush();
    x2_grGpInit(&packet);
    switch (code) {
    case 1:
        advance = 20;
        x2_keyGideDisp(&packet, x + 1, y + 2, 1, 0);
        break;
    case 2:
        advance = 20;
        x2_keyGideDisp(&packet, x + 1, y + 2, 2, 0);
        break;
    case 3:
        advance = 20;
        x2_keyGideDisp(&packet, x + 1, y + 2, 0, 0);
        break;
    case 4:
        advance = 20;
        x2_keyGideDisp(&packet, x + 1, y + 2, 3, 0);
        break;
    case 5:
        advance = 29;
        x2_menuStepIconTexState(&packet);
        x2_grOpenSpr(&packet);
        x2_menuStatSprite(&packet, x + 1, y + 2, 27, 17, 464, 234);
        x2_grCloseSpr();
        break;
    case 6:
        advance = 26;
        x2_menuKeyDraw(&packet, x + 1, y - 2, 52, 1);
        if (x2_textLineHeight < TEXT_LINE_HEIGHT_ICON) {
            x2_textLineHeight = TEXT_LINE_HEIGHT_ICON;
        }
        break;
    case 7:
        advance = 26;
        x2_menuKeyDraw(&packet, x + 1, y - 2, 53, 1);
        if (x2_textLineHeight < TEXT_LINE_HEIGHT_ICON) {
            x2_textLineHeight = TEXT_LINE_HEIGHT_ICON;
        }
        break;
    case 8:
        advance = 26;
        x2_menuKeyDraw(&packet, x + 1, y - 2, 16, 1);
        if (x2_textLineHeight < TEXT_LINE_HEIGHT_ICON) {
            x2_textLineHeight = TEXT_LINE_HEIGHT_ICON;
        }
        break;
    case 9:
    case 10:
    case 11:
    case 12:
    case 13:
    case 14:
    case 15:
        advance = 26;
        x2_menuStepIconTexState(&packet);
        x2_grOpenSpr(&packet);
        x2_menuStatSprite(&packet, x + 1, y - 9, 24, 42, x2_textCodeUv9[code - 9].first, x2_textCodeUv9[code - 9].second);
        x2_grCloseSpr();
        if (x2_textLineHeight < TEXT_LINE_HEIGHT_SPRITE) {
            x2_textLineHeight = TEXT_LINE_HEIGHT_SPRITE;
        }
        break;
    case 16:
    case 17:
    case 18:
    case 19:
    case 20:
    case 21:
    case 22:
    case 23:
    case 24:
    case 25:
    case 26:
    case 27:
    case 28:
    case 29:
        advance = 38;
        x2_menuStatusIconsTexState(&packet);
        x2_grOpenSpr(&packet);
        x2_menuStatSprite(&packet, x + 1, y + 1, 36, 17, x2_textCodeUv16[code - 16].first, x2_textCodeUv16[code - 16].second);
        x2_grCloseSpr();
        break;
    }
    x2_grPacketSend(&packet);
    return advance;
}

/* Scans one line of text for its inline size codes: '&' + two digits 534..536 raises the line to 3 and 537..543
 * raises it to 10; the widest code adds to textLineHeight. Two-byte characters are skipped whole. The digits are
 * read as raw bytes, so a code number NN appears as 528 + NN in the comparisons below. */
void x2_textAddNextLineSize(unsigned char *text) {
    unsigned char extraHeight;
    unsigned char *cursor;
    int sizeCode;

    cursor = text;
    extraHeight = 0;
    while (*cursor != 0) {
        if ((signed char)*cursor < 0) {
            cursor++;
        } else if (*cursor == '\n') {
            break;
        } else if (*cursor == '&' && cursor[1] != 0 && cursor[2] != 0) {
            sizeCode = cursor[1] * 10 + cursor[2];
            if ((unsigned int)(sizeCode - 529) < 29) {
                if ((unsigned int)(sizeCode - 534) < 3) {
                    if (extraHeight < 3) {
                        extraHeight = 3;
                    }
                } else if ((unsigned int)(sizeCode - 537) < 7) {
                    if (extraHeight < 10) {
                        extraHeight = 10;
                    }
                }
                cursor += 2;
            }
        }
        cursor++;
    }
    x2_textLineHeight += extraHeight;
}

extern int x2_xglFontZoom;

/* Draws a text: one segment per line or per &NN control code. */
void x2_textDrawString(int x, int y, unsigned char *text) {
    unsigned char *cursor;
    unsigned char *nextOrCode;
    unsigned char *lineStart;
    int cursorX;
    int startX;
    int byteValue;
    unsigned char curChar;
    unsigned char curByte;
    int controlCode;

    startX = x;
    x2_xglFontZoom = TEXT_FONT_ZOOM;
    x2_textLineHeight = TEXT_LINE_HEIGHT_DEFAULT;
    cursorX = startX;
    lineStart = text;
    cursor = text;
    while ((curByte = *cursor) != 0) {
        byteValue = curByte;
        if ((signed char)byteValue < 0) {
            nextOrCode = cursor + 2;
        } else if ((curChar = byteValue) == '\n') {
            *cursor = 0;
            x2_textDrawSegment(cursorX, y, lineStart, 4);
            cursorX = startX;
            x2_xglFontGetMarkupWidth(lineStart);
            *cursor = curChar;
            lineStart = cursor + 1;
            nextOrCode = lineStart;
            x2_textAddNextLineSize(lineStart);
            y += x2_textLineHeight;
            x2_textLineHeight = TEXT_LINE_HEIGHT_DEFAULT;
        } else if (curChar == '&' && cursor[1] != 0 && cursor[2] != 0) {
            controlCode = (cursor[1] - '0') * 10 + (cursor[2] - '0');
            if (controlCode >= 1 && controlCode <= 29) {
                *cursor = 0;
                x2_textDrawSegment(cursorX, y, lineStart, 4);
                cursorX += x2_xglFontGetMarkupWidth(lineStart);
                *cursor = curChar;
                lineStart = cursor + 3;
                cursorX += x2_textDrawControlCode(cursorX, y, controlCode);
                nextOrCode = lineStart;
            } else {
                nextOrCode = cursor + 1;
            }
        } else {
            nextOrCode = cursor + 1;
        }
        cursor = nextOrCode;
    }
    curChar = byteValue;
    x2_textDrawSegment(cursorX, y, lineStart, 4);
}

const char x2_choiceValueZoomText[16] = "$zoom8,16;";
const char x2_choiceItemZoomText[16] = "$zoom16;";
const char x2_analyzeLabelColorText[16] = "$colc0c0c0;";
const char x2_analyzeValueZoomText[24] = "$prop1;$zoom12,16;";
extern char x2_choiceValueFormat[];
extern char x2_fontPropOffText[];
extern char x2_fontPropOnText[];
extern char x2_choiceValueUnitText[];
extern char x2_analyzeTitleText[];
extern char x2_analyzeHpLabelText[];
extern char x2_analyzeWeakAttackLabelText[];
extern char x2_analyzeWeakAttributeLabelText[];
extern char x2_analyzeExpLabelText[];
extern char x2_analyzeSkillPointLabelText[];
extern char x2_analyzeClassPointLabelText[];
extern char x2_analyzeRareItemLabelText[];
extern char x2_analyzeHpFormat[];
extern char x2_analyzeUnknownText[];
extern char x2_analyzeSeparatorText[];
extern char x2_analyzeNumberFormat[];
extern char x2_analyzeNoneText[];
/* sprintf-like: formats one integer value into buffer. */
/* ov01: name of an item by kind (kind 2 and the others). */

/* PORT: where a box placed by its caller lies on a wider picture: a box in the left half of the original picture keeps
 * its distance to the left edge, one in the right half to the right edge, one across the middle stays in the middle. */
static int textBoxAnchor(int x, int width) {
    if (x + width <= ZR_GAME_WIDTH / 2) {
        return ZR_ANCHOR_LEFT;
    }
    return x >= ZR_GAME_WIDTH / 2 ? ZR_ANCHOR_RIGHT : ZR_ANCHOR_CENTRE;
}

/* Draws the text window, the text entries, the choice menus and the ANALYZE panel. */
void x2_textDrawAll(void) {
    char buffer[16];
    int slot;
    int needSeparator;
    TextEntry *entry;
    ChoiceMenu *menu;
    AnalyzePanel *panel;
    int x;
    int y;
    int width;
    int height;
    int top;
    int bottom;
    int i;
    int columnWidth;
    int style;
    int valueX;

    needSeparator = 0;
    x2_xglFontFlush();
    if (x2_xglCdArenaGetStart()) {
        x2_fontObjResetState();
        x2_menuDrawCell(0x2BE, 0x200, 0x1C0, 0x10000);
    }
    if (textWindow.fade > 0) {
        /* PORT: the strip slides in from the left edge and waits beyond it: at the left edge of a wider picture. */
        x2_frame_anchor_set(ZR_ANCHOR_LEFT);
        x2_fontObjResetState();
        x2_fontObjSetAlpha(0x40);
        if (textWindow.fade < 8) {
            x2_fontObjSetOpacity(textWindow.fade << 4);
        }
        x2_menuDrawCellSized(0x2BE, textWindow.track.current_pair.x, textWindow.track.current_pair.y, textWindow.width,
                          0x20, 0x10104);
        if (textWindow.text) {
            x2_textDrawSegment(0, 0, x2_text(X2_TEXT_MAIN_TEXT_BOX_INIT_TEXT), 0);
            x2_textDrawString(textWindow.track.current_pair.x + 12, textWindow.track.current_pair.y + 6, textWindow.text);
        }
        x2_fontObjResetColor();
        x2_fontObjResetOpacity();
        x2_xglFontFlush();
        x2_frame_anchor_set(ZR_ANCHOR_CENTRE);
    }

    for (slot = 0; slot < TEXT_ENTRY_POOL_SIZE; slot++) {
        if (textEntryPool[slot].state == TEXT_STATE_FREE) {
            continue;
        }
        entry = &textEntryPool[slot];
        if (entry->state == TEXT_STATE_OPEN) {
            x = entry->x;
            y = entry->y;
            width = entry->width;
            height = entry->height;
        } else {
            width = entry->width * entry->tick / BOX_OPEN_STEPS;
            height = entry->height * entry->tick / BOX_OPEN_STEPS;
            x = entry->x + ((entry->width - width) >> 1);
            y = entry->y + ((entry->height - height) >> 1);
            x2_fontObjSetOpacity(entry->tick << 5);
        }
        x2_frame_anchor_set(textBoxAnchor(entry->x, entry->width));
        x2_fontObjResetState();
        x2_menuDrawTitledWindow(x, y, width, height, entry->word_1c.title);
        x2_fontObjResetOpacity();
        x2_grSetScissor(x + 5, entry->word_1c.title == 0 ? y + 5 : y + 16, x + width + 26, y + height + 25);
        if (entry->pages && entry->pages[entry->page]) {
            if (entry->count) {
                x2_textMarkerScan(entry->pages[entry->page], entry->count);
            }
            x2_textDrawSegment(0, 0, x2_text(X2_TEXT_MAIN_TEXT_BOX_INIT_TEXT), 0);
            x2_textEncodeNewlines(entry->pages[entry->page]);
            x2_textDrawString(entry->x + 8, entry->y + (entry->word_1c.title == 0 ? 8 : 19), entry->pages[entry->page]);
            if (entry->count) {
                x2_textMarkerRestore();
            }
        }
        x2_xglFontFlush();
        x2_grResetScissor();
        x2_frame_anchor_set(ZR_ANCHOR_CENTRE);
    }

    for (slot = 0; slot < CHOICE_MENU_SLOTS; slot++) {
        if (choiceMenuSlots[slot].kind == TEXT_STATE_FREE) {
            continue;
        }
        menu = &choiceMenuSlots[slot];
        if (menu->kind == TEXT_STATE_OPEN) {
            x = menu->x;
            y = menu->y;
            width = menu->width;
            height = menu->height;
        } else {
            width = menu->width * menu->phase / BOX_OPEN_STEPS;
            height = menu->height * menu->phase / BOX_OPEN_STEPS;
            x = menu->x + ((menu->width - width) >> 1);
            y = menu->y + ((menu->height - height) >> 1);
            x2_fontObjSetOpacity(menu->phase << 5);
        }
        top = y + 5;
        x2_frame_anchor_set(textBoxAnchor(menu->x, menu->width));
        x2_fontObjResetState();
        x2_menuDrawTitledWindow(x, y, width, height, (char *)menu->style_value);
        x2_fontObjResetOpacity();
        if (menu->style_value) {
            top = y + 16;
        }
        x2_grSetScissor(x + 5, top, x + width + 26, y + height + 25);
        if (menu->items) {
            x2_textDrawSegment(0, 0, x2_text(X2_TEXT_MAIN_CHOICE_MENU_INIT_TEXT), 0);
            i = 0;
            x = menu->x + 24;
            y = menu->y + menu->track.current_pair.y + (menu->style_value == 0 ? 6 : 17);
            columnWidth = menu->width / (unsigned int)menu->cursor.unit_size;
            if (menu->cursor.capacity != 0) {
                bottom = top + height + 25;
                do {
                    if (top < y + 20 && y < bottom) {
                        /* bit 0: the cursor row; bit 1: a highlighted item */
                        style = (unsigned int)i == (unsigned int)menu->cursor.cursor;
                        if (menu->itemFlags) {
                            style = (menu->itemFlags[i] & CHOICE_ITEM_DIMMED) | ((unsigned int)i == (unsigned int)menu->cursor.cursor);
                        }
                        if (menu->items[i]) {
                            x2_textDrawSegment(x, y, menu->items[i], style);
                        }
                        if (menu->values) {
                            valueX = x + columnWidth + ((menu->flags & CHOICE_VALUE_UNIT) == 0 ? -48 : -68);
                            sprintf(buffer, x2_choiceValueFormat, menu->values[i]);
                            x2_textDrawSegment(0, 0, x2_fontPropOffText, 0);
                            x2_textDrawSegment(0, 0, x2_choiceValueZoomText, 0);
                            x2_textDrawSegment(valueX, y - 2, buffer, style);
                            x2_textDrawSegment(0, 0, x2_fontPropOnText, 0);
                            x2_textDrawSegment(0, 0, x2_choiceItemZoomText, 0);
                            if (menu->flags & CHOICE_VALUE_UNIT) {
                                x2_textDrawSegment(valueX + 28, y, x2_choiceValueUnitText, style);
                            }
                        }
                    }
                    if (i % (unsigned int)menu->cursor.unit_size == (unsigned int)menu->cursor.unit_size - 1) {
                        x = menu->x + 24;
                        y += CHOICE_ROW_HEIGHT;
                    } else {
                        x += columnWidth;
                    }
                    i++;
                } while ((unsigned int)i < menu->cursor.capacity);
            }
        }
        x2_xglFontFlush();
        x2_grResetScissor();
        x2_frame_anchor_set(ZR_ANCHOR_CENTRE);
    }

    panel = &analyzePanel;
    if (panel->state == TEXT_STATE_FREE) {
        return;
    }
    if (panel->state == TEXT_STATE_OPEN) {
        x = panel->x;
        width = ANALYZE_PANEL_WIDTH;
        y = panel->y;
        height = ANALYZE_PANEL_HEIGHT;
    } else {
        width = ANALYZE_PANEL_WIDTH * panel->tick / BOX_OPEN_STEPS;
        height = ANALYZE_PANEL_HEIGHT * panel->tick / BOX_OPEN_STEPS;
        x = panel->x + ((ANALYZE_PANEL_WIDTH - width) >> 1);
        y = panel->y + ((ANALYZE_PANEL_HEIGHT - height) >> 1);
        x2_fontObjSetOpacity(panel->tick << 5);
    }
    x2_fontObjResetState();
    x2_menuDrawTitledWindow(x, y, width, height, x2_analyzeTitleText);
    x2_fontObjResetOpacity();
    x2_grSetScissor(x + 5, y + 5, x + width + 26, y + height + 25);
    x = panel->x;
    y = panel->y;
    x2_textDrawSegment(0, 0, x2_text(X2_TEXT_MAIN_TEXT_BOX_INIT_TEXT), 0);
    x2_textDrawSegment(0, 0, x2_analyzeLabelColorText, 0);
    x2_textDrawSegment(x + 16, y + 16, x2_analyzeHpLabelText, 0);
    x2_textDrawSegment(x + 16, y + 40, x2_analyzeWeakAttackLabelText, 0);
    x2_textDrawSegment(x + 16, y + 64, x2_analyzeWeakAttributeLabelText, 0);
    x2_textDrawSegment(x + 16, y + 92, x2_analyzeExpLabelText, 0);
    x2_textDrawSegment(x + 16, y + 116, x2_analyzeSkillPointLabelText, 0);
    x2_textDrawSegment(x + 16, y + 140, x2_analyzeClassPointLabelText, 0);
    x2_textDrawSegment(x + 16, y + 164, x2_analyzeRareItemLabelText, 0);
    x2_textDrawSegment(x + 16, y + 188, x2_itemLabelText, 0);
    x2_textDrawSegment(0, 0, x2_analyzeValueZoomText, 0);

    if (panel->stats.hp >= 0) {
        sprintf(buffer, x2_analyzeHpFormat, panel->stats.hp);
        x2_textDrawSegment(x + 80, y + 16, buffer, 0);
    } else {
        x2_textDrawSegment(x + 80, y + 16, x2_analyzeUnknownText, 0);
    }
    x2_xglFontPrintDirectOT(FONT_ORDER_DEFAULT, x2_analyzeSeparatorText);
    if (panel->stats.maxHp >= 0) {
        sprintf(buffer, x2_analyzeNumberFormat, panel->stats.maxHp);
        x2_xglFontPrintDirectOT(FONT_ORDER_DEFAULT, buffer);
    } else {
        x2_xglFontPrintDirectOT(FONT_ORDER_DEFAULT, x2_analyzeUnknownText);
    }

    if (panel->stats.attackType != 0) {
        x2_textDrawSegment(x + 88, y + 40, x2_menuMainTxdEntry(panel->stats.attackType + 0x151), 0);
    }
    x2_textDrawSegment(x + 88, y + 64, x2_emptyLabelText, 0);
    for (i = 0; i < 8; i++) {
        if ((panel->stats.attributes >> i) & 1) {
            if (needSeparator == 1) {
                x2_xglFontPrintDirectOT(FONT_ORDER_DEFAULT, x2_analyzeSeparatorText);
            }
            needSeparator = 1;
            x2_xglFontPrintDirectOT(FONT_ORDER_DEFAULT, x2_menuMainTxdEntry(i + 0xF0));
        }
    }

    sprintf(buffer, x2_analyzeNumberFormat, panel->stats.exp);
    x2_textDrawSegment(x + 88, y + 92, buffer, 0);
    sprintf(buffer, x2_analyzeNumberFormat, panel->stats.skillPoints);
    x2_textDrawSegment(x + 88, y + 116, buffer, 0);
    sprintf(buffer, x2_analyzeNumberFormat, panel->stats.classPoints);
    x2_textDrawSegment(x + 88, y + 140, buffer, 0);

    if (panel->stats.rareItem > 0) {
        if (panel->stats.rareItemKind == 2) {
            x2_textDrawSegment(x + 88, y + 164, x2_itemTextGet(panel->stats.rareItem, 0), 0);
        } else {
            x2_textDrawSegment(x + 88, y + 164, x2_hitActionTextGet(panel->stats.rareItem, 0), 0);
        }
    } else if (panel->stats.rareItem < 0) {
        x2_textDrawSegment(x + 88, y + 164, x2_analyzeUnknownText, 0);
    } else {
        x2_textDrawSegment(x + 88, y + 164, x2_analyzeNoneText, 0);
    }
    if (panel->stats.item > 0) {
        if (panel->stats.itemKind == 2) {
            x2_textDrawSegment(x + 88, y + 188, x2_itemTextGet(panel->stats.item, 0), 0);
        } else {
            x2_textDrawSegment(x + 88, y + 188, x2_hitActionTextGet(panel->stats.item, 0), 0);
        }
    } else if (panel->stats.item < 0) {
        x2_textDrawSegment(x + 88, y + 188, x2_analyzeUnknownText, 0);
    } else {
        x2_textDrawSegment(x + 88, y + 188, x2_analyzeNoneText, 0);
    }
    x2_xglFontFlush();
    x2_grResetScissor();
}

/* Clears the tick (+8) and the state byte (+9) of the text block. */
void x2_analyzePanelClear(void) {
    analyzePanel.state = TEXT_STATE_FREE;
    analyzePanel.tick = 0;
}

/* Starts the text block at (x, y): copies the analysis stats and opens it. */
void x2_analyzePanelStart(int x, int y, const AnalyzeStats *stats) {
    if (stats == 0) {
        return;
    }
    analyzePanel.x = x;
    analyzePanel.y = y;
    __builtin_memcpy(&analyzePanel.stats, stats, sizeof(AnalyzeStats));
    analyzePanel.state = TEXT_STATE_OPENING;
    analyzePanel.tick = 0;
}

/* Nonzero while the ANALYZE block is open or opening: states 0 and 3 are inactive. */
int x2_analyzePanelIsActive(void) {
    if (analyzePanel.state == TEXT_STATE_FREE || analyzePanel.state == TEXT_STATE_CLOSING) {
        return 0;
    }
    return 1;
}

/* Steps analyzePanel.state: 2 counts tick up to 4 and then becomes 1; 1 waits until PadData[0].pressed bits 0x60 are
 * set, then becomes 3 with tick 4; 3 counts tick down to 0 and then becomes 0. */
void x2_analyzePanelUpdate(void) {
    switch (analyzePanel.state) {
    case TEXT_STATE_OPENING:
        analyzePanel.tick++;
        if (analyzePanel.tick >= BOX_OPEN_STEPS) {
            analyzePanel.tick = 0;
            analyzePanel.state = TEXT_STATE_OPEN;
        }
        break;
    case TEXT_STATE_CLOSING:
        analyzePanel.tick--;
        if (analyzePanel.tick == 0) {
            analyzePanel.state = TEXT_STATE_FREE;
        }
        break;
    case TEXT_STATE_OPEN:
        if ((x2_PadData[0].pressed & 0x60) != 0) {
            analyzePanel.state = TEXT_STATE_CLOSING;
            analyzePanel.tick = BOX_OPEN_STEPS;
        }
        break;
    }
}

/* Advances the text window, the text entries, the choice menus and the text block, then queues the text draw. */
void x2_textUpdate(void) {
    int i;

    if (textWindow.fade > 0) {
        x2_fontTrackEase(&textWindow.track);
        textWindow.fade--;
    }
    for (i = 0; i < TEXT_ENTRY_POOL_SIZE; i++) {
        if (textEntryPool[i].state != TEXT_STATE_FREE) {
            x2_textEntryUpdate(&textEntryPool[i]);
        }
    }
    for (i = 0; i < CHOICE_MENU_SLOTS; i++) {
        if (choiceMenuSlots[i].kind != TEXT_STATE_FREE) {
            x2_choiceMenuUpdate(i);
        }
    }
    x2_analyzePanelUpdate();
    x2_xglCallbackQueueAdd(x2_textDrawAll);
    x2_xglTickIncrement();
}

char x2_itemLabelText[8] = X2_TEXT_ARRAY(X2_TEXT_MAIN_ITEM_LABEL_TEXT);
char x2_etherLabelText[8] = X2_TEXT_ARRAY(X2_TEXT_MAIN_ETHER_LABEL_TEXT);
int x2_xglFontZoom = TEXT_FONT_ZOOM;
unsigned char x2_textMarkerFound = 0;
/* Two page-marker bytes and a zero, then textLineHeight (the byte at +3, not 8-aligned). */
unsigned char x2_pageMarkerText[3] = {PAGE_MARKER_LEAD, PAGE_MARKER_TRAIL, 0x00};
unsigned char x2_textLineHeight = TEXT_LINE_HEIGHT_DEFAULT;

/* .sdata strings of textDrawAll (choiceValueFormat..analyzeNoneText); the leading items stay scaffold. */
char x2_choiceValueFormat[8] = "%3d";
char x2_fontPropOffText[8] = "$prop0;";
char x2_fontPropOnText[8] = "$prop1;";
/* JP: ％
 * EN: % (the full-width percent sign) */
char x2_choiceValueUnitText[8] = X2_TEXT_ARRAY(X2_TEXT_MAIN_CHOICE_VALUE_UNIT_TEXT);
char x2_analyzeTitleText[8] = X2_TEXT_ARRAY(X2_TEXT_MAIN_ANALYZE_TITLE_TEXT);
char x2_analyzeHpLabelText[8] = X2_TEXT_ARRAY(X2_TEXT_MAIN_ANALYZE_HP_LABEL_TEXT);
char x2_analyzeWeakAttackLabelText[8] = X2_TEXT_ARRAY(X2_TEXT_MAIN_ANALYZE_WEAK_ATTACK_LABEL_TEXT);
char x2_analyzeWeakAttributeLabelText[8] = X2_TEXT_ARRAY(X2_TEXT_MAIN_ANALYZE_WEAK_ATTRIBUTE_LABEL_TEXT);
char x2_analyzeExpLabelText[8] = X2_TEXT_ARRAY(X2_TEXT_MAIN_ANALYZE_EXP_LABEL_TEXT);
char x2_analyzeSkillPointLabelText[8] = X2_TEXT_ARRAY(X2_TEXT_MAIN_ANALYZE_SKILL_POINT_LABEL_TEXT);
char x2_analyzeClassPointLabelText[8] = X2_TEXT_ARRAY(X2_TEXT_MAIN_ANALYZE_CLASS_POINT_LABEL_TEXT);
char x2_analyzeRareItemLabelText[8] = X2_TEXT_ARRAY(X2_TEXT_MAIN_ANALYZE_RARE_ITEM_LABEL_TEXT);
char x2_analyzeHpFormat[8] = "%6d";
char x2_analyzeUnknownText[8] = X2_TEXT_ARRAY(X2_TEXT_MAIN_ANALYZE_UNKNOWN_TEXT);
char x2_analyzeSeparatorText[8] = "/";
char x2_analyzeNumberFormat[8] = "%d";
char x2_analyzeNoneText[8] = X2_TEXT_ARRAY(X2_TEXT_MAIN_ANALYZE_NONE_TEXT);

/* TEXT: cells of the tables of this file that x2_text_mount fills. */
static const X2TextCell x2_text_cells[] = {
    X2_TEXT_ARRAY_CELL(x2_itemLabelText, X2_TEXT_MAIN_ITEM_LABEL_TEXT),
    X2_TEXT_ARRAY_CELL(x2_etherLabelText, X2_TEXT_MAIN_ETHER_LABEL_TEXT),
    X2_TEXT_ARRAY_CELL(x2_choiceValueUnitText, X2_TEXT_MAIN_CHOICE_VALUE_UNIT_TEXT),
    X2_TEXT_ARRAY_CELL(x2_analyzeTitleText, X2_TEXT_MAIN_ANALYZE_TITLE_TEXT),
    X2_TEXT_ARRAY_CELL(x2_analyzeHpLabelText, X2_TEXT_MAIN_ANALYZE_HP_LABEL_TEXT),
    X2_TEXT_ARRAY_CELL(x2_analyzeWeakAttackLabelText, X2_TEXT_MAIN_ANALYZE_WEAK_ATTACK_LABEL_TEXT),
    X2_TEXT_ARRAY_CELL(x2_analyzeWeakAttributeLabelText, X2_TEXT_MAIN_ANALYZE_WEAK_ATTRIBUTE_LABEL_TEXT),
    X2_TEXT_ARRAY_CELL(x2_analyzeExpLabelText, X2_TEXT_MAIN_ANALYZE_EXP_LABEL_TEXT),
    X2_TEXT_ARRAY_CELL(x2_analyzeSkillPointLabelText, X2_TEXT_MAIN_ANALYZE_SKILL_POINT_LABEL_TEXT),
    X2_TEXT_ARRAY_CELL(x2_analyzeClassPointLabelText, X2_TEXT_MAIN_ANALYZE_CLASS_POINT_LABEL_TEXT),
    X2_TEXT_ARRAY_CELL(x2_analyzeRareItemLabelText, X2_TEXT_MAIN_ANALYZE_RARE_ITEM_LABEL_TEXT),
    X2_TEXT_ARRAY_CELL(x2_analyzeUnknownText, X2_TEXT_MAIN_ANALYZE_UNKNOWN_TEXT),
    X2_TEXT_ARRAY_CELL(x2_analyzeNoneText, X2_TEXT_MAIN_ANALYZE_NONE_TEXT),
};
X2_TEXT_CELLS(x2_text_cells)
