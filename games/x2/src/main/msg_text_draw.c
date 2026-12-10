#include "common.h"
#include "main/gr_screen.h"
#include "main/xgl_packet_scratch.h"
#include "main/talk_script.h"
#include "main/gs_make_tex0.h"
#include "main/msg_text_draw.h"
#include "main/effect_request.h"
#include "main/msg_slot_core.h"
#include "main/msg_slot_center.h"
#include "main/xgl_font.h"
#include "main/xgl_font_width.h"
#include "x2_text.h"
#include "x2_symbols.h"

#define TEXT_XBOX_BYTES 2048 /* the longest text measured with the Xbox names of the buttons */

/* Text layout constants shared by the sell, list and talk-box drawers. */
#define DEBT_CAPTION_WIDTH 0xA5 /* width of the "remaining debt" caption; the digits start after it */
#define DEBT_DIGIT_PITCH 15     /* px between the amount's text units */
#define LIST_ROW_HEIGHT 0x1E    /* height of one list row */
#define LIST_FIRST_ROW_OFFSET 8 /* first row below the layout's first row y */
#define LIST_TEXT_INSET 0x20    /* x of the row text inside the box */
#define LIST_COLOR_NORMAL 0xC0C0C0
#define LIST_COLOR_SELECTED 0x50509C
#define TEXT_ORDER_BIAS 7 /* added to the box order value for its text draws */
#define FONT_ZOOM_DEFAULT 0x12
#define FONT_ZOOM_BUTTON 0xE
#define FONT_COLOR_HEADING 0x73960A /* colour of the shadowed heading text */
#define FONT_COLOR_ENABLED 0x828282 /* Sell/Close label colour when active */
#define FONT_COLOR_DISABLED 0x4B4B4B
#define FONT_COLOR_ACCENT_SHADOW 0x202050
#define FONT_COLOR_WHITE 0xFFFFFF
#define FONT_Z_FRONT 0x7FFFFFFF /* largest z: drawn in front */
#define SELL_BUTTON_Y 0x15B     /* y of the Sell and Close labels */
#define SELL_BUTTON_SELL_X 0xB9
#define SELL_BUTTON_CLOSE_X 0x11D
#define SELL_PANEL_DEBT_Y_ITEMS 0x25 /* debt line y (relative to the box) when the item grid is shown */
#define SELL_PANEL_DEBT_Y_EMPTY 0x57 /* debt line y when the list is empty */
#define SELL_EMPTY_NOTICE_X 0x7A
#define SELL_EMPTY_NOTICE_Y 0x3B
#define SELL_ROW_NAME_X 10 /* column offsets of a shop row, relative to its x */
#define SELL_ROW_PRICE_X 0xBE
#define SELL_ROW_COUNT_X 0x122
#define SELL_LIST_SLOTS 40 /* item slots of a sell list */
#define ASCII_ZERO '0'
#define TEXT_LINE_HEIGHT 30 /* height of one text line in textBoxMeasure */
#define TEXT_BOX_PAD_Y 2
#define TEXT_BOX_PAD_X 0x20
#define TEXT_ROWS_MARGIN 0x20      /* inset of the rows from the layout edge */
#define SELL_ROWS_MARGIN 0x48      /* inset of the sell list rows (room for the header) */
#define ACQUIRED_TEXT_INSET 0x20   /* offset of the acquired-item text inside its block */
#define ACQUIRED_COUNT_MIN_SHOWN 2 /* the count suffix is printed from this count on */
#define FRONT_TEXT_Y_OFFSET 8
#define FONT_INT_ROW_COUNT 10 /* decimal strings printed by fontPrintIntRow */
#define FONT_INT_ROW_Y_OFFSET 8
#define SCISSOR_TALK_TOP 0x21 /* talk box scissor: inset from the box top and bottom */
#define SCISSOR_TALK_BOTTOM 0x20
#define SCISSOR_SELL_TOP 0x4B /* sell box scissor inset */
#define SCISSOR_SELL_BOTTOM 0x1E
#define ENTRY_SEP_FIRST_X 0x22 /* x offsets of the two separator marks of an entry */
#define ENTRY_SEP_SECOND_X 0x52
#define ENTRY_X_INSET 6 /* x/y of the entry digits inside the box (kinds 1 and 2) */
#define ENTRY_Y_INSET 5
#define DIGIT_ROW_Y_INSET 0x20 /* y of the digit row inside the box (kind 0) */
#define FADE_IN_END 8          /* phases 0-7 fade in, 8-11 hold, 12-19 fade out */
#define FADE_HOLD_END 12
#define FADE_OUT_END 20
#define FADE_STEP 0.125f /* blend fraction per phase step */

/* Where the box drawers build their formatted text: the start of the scratchpad in the original, shared by every
 * drawer of this file (drawEntryCells copies its single characters to the same place). */
#define MSG_TEXT_SCRATCH_SIZE 0x400
static char msgTextScratch[MSG_TEXT_SCRATCH_SIZE];
#define SCRATCH_TEXT msgTextScratch

int x2_listSlotFirstRowY(const MsgSlot *slot);
int x2_pixelsToRows(int value);
void x2_sellBoxScissorCallback(FontDrawCursor *cursor, void *argument);

/* Returns the x that centres the digits of value (15 px each) inside the box. */
int x2_debtBoxCenterX(MsgSlot *box, int value) {
    int text_w = DEBT_CAPTION_WIDTH;

    do {
        text_w += DEBT_DIGIT_PITCH;
        value = ZGS_DOUBLE(value * 0.1);
    } while ((value < 0 ? -value : value) > 0);
    text_w += DEBT_DIGIT_PITCH;
    return box->x + (box->extent_x >> 1) - (text_w >> 1);
}

extern unsigned char x2_fmtThreeStrings[];
extern const unsigned char x2_fontStylePrefix[];
extern unsigned char x2_fontPropTag[];
extern unsigned char x2_sellMoneyFormat[];

/* Prints the "remaining debt" caption, then the amount one text unit at a time, 15 px apart. */
void x2_drawRemainingDebt(int x, int y, int color, int amount) {
    char amount_text[0x20];
    char unit[3];
    int unit_len;
    const char *p;
    int digit_x;

    memset(amount_text, 0, sizeof(amount_text));
    if (x2_sellLabelTextOff == 0) {
        sprintf(SCRATCH_TEXT, x2_fmtThreeStrings, x2_fontStylePrefix, x2_fontPropTag,
                x2_text(X2_TEXT_MAIN_SELL_REMAINING_DEBT_TEXT));
    }
    x2_xglFontPrint(x, y, color, SCRATCH_TEXT);
    digit_x = x + DEBT_CAPTION_WIDTH;
    memset(unit, 0, sizeof(unit));
    sprintf(amount_text, x2_sellMoneyFormat, amount);
    p = amount_text;
    for (;;) {
        memset(unit, 0, sizeof(unit));
        p = x2_xglFontCopyTextUnit(unit, p, &unit_len);
        if (unit_len <= 0) {
            break;
        }
        x2_xglFontPrint(digit_x, y, color, unit);
        digit_x += DEBT_DIGIT_PITCH;
    }
}

u8 *x2_fontColorTag(int color);
u8 *x2_fontZoomTag(int zoom);
extern const unsigned char x2_fmtSevenStrings[];
extern const unsigned char x2_fontShadowTagA[];
extern const unsigned char x2_fontShadowTagB[];

/* Draws the string text with a colour tag, a zoom tag and two shadow tags. */
void x2_drawShadowedText(int x, int y, int z, const void *text) {
    int text_y;
    char *color_tag;
    char *zoom_tag;

    text_y = y + 10;
    color_tag = x2_fontColorTag(FONT_COLOR_HEADING);
    zoom_tag = x2_fontZoomTag(FONT_ZOOM_DEFAULT);
    sprintf(SCRATCH_TEXT, x2_fmtSevenStrings, x2_fontStylePrefix, color_tag, zoom_tag, x2_fontPropTag, x2_fontShadowTagA,
            (const char *)text, x2_fontShadowTagB);
    x2_xglFontPrint(x, text_y, z, SCRATCH_TEXT);
}

extern unsigned char x2_fontXOffsetFmt[];
extern unsigned char x2_fmtDecimal[];

/* Prints fmt through the font printf with ten decimal strings (one per entry of values) as its arguments, 8 px below y.
 */
void x2_fontPrintIntRow(int x, int y, int color, char *fmt, int *values) {
    char text[FONT_INT_ROW_COUNT][15];
    FontPrintArgument args[FONT_INT_ROW_COUNT + 1];
    int i;

    memset(args, 0, sizeof(args));
    args[0].text = fmt;
    for (i = 0; i < FONT_INT_ROW_COUNT; i++) {
        sprintf(text[i], x2_fmtDecimal, values[i]);
        args[i + 1].text = text[i];
    }
    x2_xglFontPrintf(x, y + FONT_INT_ROW_Y_OFFSET, color, args);
    x2_xglFontPrint(0, 0, 0, x2_fontXOffsetFmt);
}

/* Counts the lines of the entry text (a line ends at '\n' or at the terminator). */
int x2_textLineCount(MsgSlot *entry) {
    char *p;
    char c;
    int count;

    p = entry->u.text.start;
    count = 0;
    while (*p != 0) {
        count++;
        while ((c = *p) != 0 && c != '\n') {
            p++;
        }
        if (*p == '\n') {
            p++;
        }
    }
    return count;
}

/* Returns the start of line `lines` of text (or its end when the text has fewer lines). */
const char *x2_textSkipLines(const char *text, int lines) {
    int count;

    count = 0;
    while (count < lines && *text != 0) {
        count++;
        while (*text != 0 && *text != '\n') {
            text++;
        }
        if (count >= lines) {
            break;
        }
        if (*text == '\n') {
            text++;
        }
    }
    return text;
}

/* Counts the lines of text that start before end (a line ends at '\n' or at the terminator). */
int x2_textCountLinesBefore(const char *text, const char *end) {
    int count = 0;

    while (*text != 0 && text < end) {
        count++;
        while (*text != 0 && *text != '\n' && text < end) {
            text++;
        }
        if (*text == '\n') {
            text++;
        }
    }
    return count;
}

/* Measures the text from text up to end: *width gets the pixel width of the last line (plus TEXT_BOX_PAD_X), *height
 * the height of all lines (TEXT_LINE_HEIGHT per line + TEXT_BOX_PAD_Y). */
void x2_textBoxMeasure(int *width, int *height, const char *text, int *font, const char *end) {
    char line[0xDC];
    const char *line_start;
    int line_count;

    x2_xglFontWidthBegin(font);
    line_count = 1;
    line_start = text;
    if (*text != 0 && text < end) {
        do {
            if (*text == '\n') {
                line_start = text;
                line_count++;
                x2_xglFontWidthReset();
            }
            if (x2_textIsValueEscape(text++)) {
                x2_xglFontWidthAddValue();
            }
        } while (*text != 0 && text < end);
    }
    *height = line_count * TEXT_LINE_HEIGHT + TEXT_BOX_PAD_Y;
    memset(line, 0, sizeof(line));
    line[0] = 0;
    strcat(line, x2_fontStylePrefix);
    strcat(line, x2_fontPropTag);
    strncat(line, line_start, end - line_start + 1);
    *width = x2_xglFontGetStringWidth(line) + x2_xglFontWidthGetSum() + TEXT_BOX_PAD_X;
}

/* PORT: how many pixels narrower the Xbox names of the buttons (x2_symbols.h) make the last line of
 * text up to end, measured as textBoxMeasure measures it. The talk window is wrapped and measured
 * with the console's names, so the round buttons placed in a line and the page cursor after the
 * text move left by it to stay beside the words drawn. 0 with the console's set. */
int x2_textBoxXboxNarrowing(const char *text, int *font, const char *end) {
    static char shownText[TEXT_XBOX_BYTES];
    size_t length = strlen(text);
    size_t shown = 0;
    int width, xbox_width, height;

    if ((!x2_symbols_xbox() && strstr(text, "analog controller") == 0) || end < text || length >= sizeof(shownText))
        return 0;
    x2_textBoxMeasure(&width, &height, text, font, end);
    if (x2_symbols_xbox()) {
        x2_symbols_words_shown(text, length, (size_t)(end - text) + 1, shownText, sizeof(shownText), &shown);
    } else {
        x2_symbols_controller_words_shown(text, length, (size_t)(end - text) + 1, shownText, sizeof(shownText), &shown);
    }
    if (shown == 0)
        return 0;
    x2_textBoxMeasure(&xbox_width, &height, shownText, font, shownText + shown - 1);
    return width - xbox_width;
}

/* Returns the text after a leading "[...]" tag, or text itself when it does not start with '['. */
const char *x2_textSkipBracketTag(const char *text) {
    const char *p = text;
    char open = '[';

    if (*p != open) {
        return p;
    }
    {
        char close = ']';

        do {
            p++;
        } while (*p != close);
    }
    return p + 1;
}

/* Returns the text after an opening bracket '[' (the tag body), or 0 when text does not start with one. */
const char *x2_textTagBody(const char *text) {
    if (*text == '[') {
        return text + 1;
    }
    return 0;
}

const char *x2_appendColoredRun(char *dst, const char *src, int color);
void x2_sellFormatRow(char *dst, int x, char *name, int price, int count, int color);
void x2_textCopyChars(unsigned char *dest, const unsigned char *src, int count);

/* Draws the box's text one line per row, the selected line in the highlight colour. */
void x2_msgWindowDrawLineList(MsgSlot *box) {
    char line[0x70];
    int index;
    int row_y;
    int line_y;
    int selected;
    const char *text;

    index = 0;
    text = box->u.list.text;
    row_y = x2_listSlotFirstRowY(box);
    if (text == 0) {
        return;
    }
    x2_xglFontPrintExtFunc(box->z + 1, x2_talkBoxScissorCallback, box);
    selected = x2_pixelsToRows(box->u.list.sweep_value);
    x2_xglFontPrint(0, 0, 0, x2_fontStylePrefix);
    x2_xglFontPrint(0, 0, 0, x2_fontPropTag);
    if (*text != 0) {
        line_y = row_y + LIST_FIRST_ROW_OFFSET;
        do {
            if (index != selected) {
                text = x2_appendColoredRun(line, text, LIST_COLOR_NORMAL);
            } else {
                text = x2_appendColoredRun(line, text, LIST_COLOR_SELECTED);
            }
            x2_xglFontPrint(box->x + LIST_TEXT_INSET, line_y, box->z + TEXT_ORDER_BIAS, line);
            line_y += LIST_ROW_HEIGHT;
            index++;
            if (*text == 0) {
                break;
            }
            text = x2_textSkipLineBreak(text);
        } while (*text != 0);
    }
    x2_xglFontPrintExtFunc(0, x2_talkBoxScissorCallback, (void *)1);
    x2_xglFontFlush();
}

void x2_drawSellCloseButtons(MsgSlot *widget);
void x2_drawSellItemList(MsgSlot *list);
void x2_sellDrawEmptyNotice(MsgSlot *pos);

/* Draws the sale window's sell panel: the action labels, the remaining debt, then the item grid when flag is set or the
 * empty notice. */
void x2_drawSellPanel(MsgSlot *widget) {
    MsgSlotList *state;
    int *value_ref;
    int debt_x;

    state = &widget->u.list;
    value_ref = state->debt;
    x2_xglFontPrintExtFunc(0, x2_sellBoxScissorCallback, (void *)1);
    if (state->item_count != 0) {
        x2_drawSellCloseButtons(widget);
        if (value_ref != 0) {
            debt_x = x2_debtBoxCenterX(widget, *value_ref);
            x2_drawRemainingDebt(debt_x, widget->y + SELL_PANEL_DEBT_Y_ITEMS, widget->z + TEXT_ORDER_BIAS, *value_ref);
        }
        x2_xglFontFlush();
        x2_drawSellItemList(widget);
        return;
    }
    x2_drawSellCloseButtons(widget);
    if (value_ref != 0) {
        debt_x = x2_debtBoxCenterX(widget, *value_ref);
        x2_drawRemainingDebt(debt_x, widget->y + SELL_PANEL_DEBT_Y_EMPTY, widget->z + TEXT_ORDER_BIAS, *value_ref);
    }
    x2_sellDrawEmptyNotice(widget);
    x2_xglFontFlush();
}

/* Scales an integer by a float constant and rounds to nearest. */
int x2_pixelsToRows(int value) {
    float rows = (float)value * 0.0333f;

    return ZGS_DOUBLE(rows + 0.5);
}

int x2_sellItemFirstRowY(const MsgSlot *slot);
int x2_sellCursorFilledRank(int value, int *slots);

/* Draws the shop rows (name, price, count) of the sell list, highlighting the row under the cursor. */
void x2_drawSellItemList(MsgSlot *list) {
    MsgSlotList *state = &list->u.list;
    int row_y = x2_sellItemFirstRowY(list);
    char **names = state->list_source;
    int *prices = state->item_costs;
    int *counts = state->counts;
    char row_text[0x70];
    int selected;
    int i;

    if (names != 0 && prices != 0 && counts != 0) {
        x2_xglFontPrintExtFunc(list->z + 1, x2_sellBoxScissorCallback, list);
        selected = x2_sellCursorFilledRank(state->sweep_value, counts);
        x2_xglFontPrint(0, 0, 0, x2_fontStylePrefix);
        row_y += LIST_FIRST_ROW_OFFSET;
        x2_xglFontPrint(0, 0, 0, x2_fontPropTag);
        for (i = 0; i < SELL_LIST_SLOTS; i++) {
            if (names[i] != 0 && counts[i] != 0) {
                x2_sellFormatRow(row_text, list->x + LIST_TEXT_INSET, names[i], prices[i], counts[i],
                              i != selected ? LIST_COLOR_NORMAL : LIST_COLOR_SELECTED);
                x2_xglFontPrint(0, row_y, list->z + TEXT_ORDER_BIAS, row_text);
                row_y += LIST_ROW_HEIGHT;
            }
        }
        x2_xglFontFlush();
        x2_xglFontPrintExtFunc(0, x2_sellBoxScissorCallback, (void *)1);
    }
}

/* Returns how many of the SELL_LIST_SLOTS slots are walked before the rounded scaled value runs out of filled slots. */
int x2_sellCursorFilledRank(int value, int *slots) {
    int *end = slots + SELL_LIST_SLOTS;
    float rows = (float)value * 0.0333f;
    int remaining = ZGS_DOUBLE(rows + 0.5);
    int count;

    for (count = 0; slots < end; count++, slots++) {
        if (*slots != 0 && --remaining < 0) {
            break;
        }
    }
    return count;
}

extern unsigned char x2_fmtString[];
extern unsigned char x2_sellActionSell[];
extern unsigned char x2_sellActionClose[];

/* Draws the Sell and Close action labels at y SELL_BUTTON_Y; the Sell colour is bright when flag is set. */
void x2_drawSellCloseButtons(MsgSlot *widget) {
    MsgSlotList *state;
    int z_order;
    char *zoom_tag;
    char *color_tag;
    char *text_end;

    state = &widget->u.list;
    z_order = widget->z + TEXT_ORDER_BIAS;
    sprintf(SCRATCH_TEXT, x2_fmtString, x2_fontStylePrefix);
    zoom_tag = x2_fontZoomTag(FONT_ZOOM_BUTTON);
    strcat(SCRATCH_TEXT, zoom_tag);
    strcat(SCRATCH_TEXT, x2_fontPropTag);
    text_end = strchr(SCRATCH_TEXT, 0);
    if (state->item_count != 0) {
        color_tag = x2_fontColorTag(FONT_COLOR_ENABLED);
        strcat(SCRATCH_TEXT, color_tag);
    } else {
        color_tag = x2_fontColorTag(FONT_COLOR_DISABLED);
        strcat(SCRATCH_TEXT, color_tag);
    }
    if (x2_sellLabelTextOff == 0) {
        strcat(SCRATCH_TEXT, x2_sellActionSell);
    }
    x2_xglFontPrint(SELL_BUTTON_SELL_X, SELL_BUTTON_Y, z_order, SCRATCH_TEXT);
    *text_end = '\0';
    color_tag = x2_fontColorTag(FONT_COLOR_ENABLED);
    strcat(SCRATCH_TEXT, color_tag);
    if (x2_sellLabelTextOff == 0) {
        strcat(SCRATCH_TEXT, x2_sellActionClose);
    }
    x2_xglFontPrint(SELL_BUTTON_CLOSE_X, SELL_BUTTON_Y, z_order, SCRATCH_TEXT);
}

int x2_textRunLength(const char *text);

/* Appends the colour tag for `color` and the run of `src` up to its break to dst; returns the rest of src. */
const char *x2_appendColoredRun(char *dst, const char *src, int color) {
    int run_len;
    char *end;
    u8 *color_tag;

    run_len = x2_textRunLength(src);
    color_tag = x2_fontColorTag(color);
    sprintf(dst, x2_fmtString, color_tag);
    end = strchr(dst, '\0');
    memcpy(end, src, run_len);
    end[run_len] = '\0';
    return src + run_len;
}

/* Writes the style prefix, the $prop1 tag and the colour tag for `color` to dest, then the run of `text` up to its
 * break. */
const char *x2_appendStyledRun(char *dest, const char *text, int color) {
    int run_len;
    char *color_tag;
    char *end;

    run_len = x2_textRunLength(text);
    color_tag = x2_fontColorTag(color);
    sprintf(dest, x2_fmtThreeStrings, x2_fontStylePrefix, x2_fontPropTag, color_tag);
    end = strchr(dest, 0);
    memcpy(end, text, run_len);
    end[run_len] = '\0';
    return text + run_len;
}

extern unsigned char x2_sellCurrencySuffix[];
void x2_appendXAdvanceTag(char *dst, int advance_x);
void x2_appendNumberText(char *dst, int number);

/* Builds one shop row in dst: colour tag, name at x+10, price at x+0xBE, currency suffix, count at x+0x122. */
void x2_sellFormatRow(char *dst, int x, char *name, int price, int count, int color) {
    int name_x = x + SELL_ROW_NAME_X;
    int price_x = x + SELL_ROW_PRICE_X;
    int count_x = x + SELL_ROW_COUNT_X;

    dst[0] = '\0';
    sprintf(dst, x2_fmtString, x2_fontColorTag(color));
    x2_appendXAdvanceTag(dst, name_x);
    strcat(dst, name);
    x2_appendXAdvanceTag(dst, price_x);
    x2_appendNumberText(dst, price);
    strcat(dst, (const char *)x2_sellCurrencySuffix);
    x2_appendXAdvanceTag(dst, count_x);
    x2_appendNumberText(dst, count);
}

const char *x2_textFindRunEnd(const char *text);

int x2_textRunLength(const char *text) {
    return x2_textFindRunEnd(text) - text;
}

/* Returns the end of the run that starts at text: its first line break, or the NUL that ends it. */
const char *x2_textFindRunEnd(const char *text) {
    const char *end;

    end = text;
    while (!x2_textIsLineBreak(end)) {
        if (*end == 0) {
            break;
        }
        end++;
    }
    return end;
}

/* Draws the empty-list notice "No items to sell." at the position in pos (only when flag is zero). */
void x2_sellDrawEmptyNotice(MsgSlot *pos) {
    u8 *color_tag;

    color_tag = x2_fontColorTag(LIST_COLOR_SELECTED);
    sprintf(SCRATCH_TEXT, x2_fmtThreeStrings, x2_fontStylePrefix, x2_fontPropTag, color_tag);
    if (x2_sellLabelTextOff == 0) {
        strcat(SCRATCH_TEXT, (const char *)x2_text(X2_TEXT_MAIN_SELL_NO_ITEMS_TEXT));
    }
    x2_xglFontPrint(pos->x + SELL_EMPTY_NOTICE_X, pos->y + SELL_EMPTY_NOTICE_Y, pos->z, SCRATCH_TEXT);
}

/* Returns the width of the widest line of the entry's text (0 when it has no text). */
int x2_textMaxLineWidth(MsgSlot *entry) {
    char line[0x70];
    const char *text;
    const char *p;
    int max_width;
    int width;

    max_width = 0;
    text = entry->u.list.text;
    if (text != 0) {
        p = text;
        while (*p != 0) {
            p = x2_appendStyledRun(line, p, FONT_COLOR_WHITE);
            width = x2_xglFontGetStringWidth(line);
            if (width > max_width) {
                max_width = width;
            }
            if (*p == 0) {
                break;
            }
            p = x2_textSkipLineBreak(p);
        }
        return max_width;
    }
    return 0;
}

/* Counts the lines of a text: runs of characters separated by line breaks. */
int x2_textCountLinesOf(const char *text) {
    const char *p;
    int count;

    p = text;
    count = 0;
    while (*p != 0) {
        count++;
        p = x2_textFindRunEnd(p);
        if (*p == 0) {
            break;
        }
        p = x2_textSkipLineBreak(p);
    }
    return count;
}

int x2_sellCountFilledSlots(int *words) {
    int *end;
    int nonzero;
    int count;

    nonzero = 0;
    end = words + (SELL_LIST_SLOTS - 1);
    count = 0;
    if (words != 0) {
        if (end >= words) {
            do {
                if (*words != 0) {
                    nonzero = nonzero + 1;
                }
                words++;
            } while (end >= words);
        }
        count = nonzero;
    }
    return count;
}

int x2_sellCountFilled(int *words, int count) {
    int *end;
    int nonzero;

    end = words + count;
    nonzero = 0;
    if (words < end) {
        do {
            if (*words != 0) {
                nonzero = nonzero + 1;
            }
            words++;
        } while (words < end);
    }
    return nonzero;
}

void x2_timecodeDrawDigitRow(MsgSlot *box, int x, int y);
void x2_drawEntryDigits(MsgSlot *entry, int x, int y);

/* Draws the contents of a timecode slot for its mode (0: timecodeDrawDigitRow, 1-2: digits), then switches the font to
 * the scissor callback. */
void x2_timecodeDrawContents(MsgSlot *box) {
    MsgSlotTimecode *layout = &box->u.timecode;
    int x = x2_talkBoxContentX(box);
    int y = x2_talkBoxContentY(box);

    switch (layout->mode) {
    case TIMECODE_MODE_NUMBER: x2_timecodeDrawDigitRow(box, x, y); break;
    case TIMECODE_MODE_HMS:
    case TIMECODE_MODE_MSF: x2_drawEntryDigits(box, x, y); break;
    }
    x2_xglFontFlush();
    x2_xglFontPrintExtFunc(box->z + 1, x2_talkBoxScissorCallback, (void *)1);
}

void x2_talkBoxDrawDigit(int x, int y, int color, int digit, int variant);
void x2_talkBoxDrawRollingDigit(int x, int y, int color, int slot, MsgSlot *menu);

#define TALK_SCROLL_DIVISOR 20.0f

/* Draws the digit row of a talk box; the animated or highlighted cell is drawn through the accent path. */
void x2_timecodeDrawDigitRow(MsgSlot *box, int x, int y) {
    MsgSlotTimecode *state = &box->u.timecode;
    float step = (float)state->cursor_x / TALK_SCROLL_DIVISOR;
    int highlight = ZGS_DOUBLE(step + 0.5);
    int pos;
    int cell;
    int digit;

    x2_xglFontPrintExtFunc(box->z, x2_talkBoxScissorCallback, box);
    pos = state->digits;
    for (cell = 0; cell < state->digits; cell++) {
        digit = x2_decimalDigitAt(state->elapsed_frames, pos);
        if (box->flags & TIMECODE_FLAG_DIGIT_ROLL) {
            if (state->selected == pos) {
                x2_talkBoxDrawRollingDigit(x, y, box->z + TEXT_ORDER_BIAS, digit, box);
            } else {
                x2_talkBoxDrawDigit(x, y, box->z + TEXT_ORDER_BIAS, digit, 0);
            }
        } else if (highlight == cell && (box->flags & TIMECODE_FLAG_SELECT)) {
            x2_talkBoxDrawDigit(x, y, box->z + TEXT_ORDER_BIAS, digit, 1);
        } else {
            x2_talkBoxDrawDigit(x, y, box->z + TEXT_ORDER_BIAS, digit, 0);
        }
        x += TIMECODE_PHASE_PIXELS;
        pos--;
    }
    x2_xglFontPrintExtFunc(box->z, x2_talkBoxScissorCallback, (void *)1);
}

const unsigned char x2_fontXOffsetTag[16] = "$xx0,20;";
const unsigned char x2_fmtFourStrings[16] = "%s%s%s%s";
const unsigned char x2_fontGreyTag[16] = "$col808080;";
const unsigned char x2_fontHanCountFmt[16] = "$han1;%d";

void x2_talkBoxPrintDigitPlain(int x, int y, int color, const char *text);
void x2_talkBoxPrintDigitAccent(int x, int y, int color, const char *text);

/* Draws one decimal digit; variant selects the accent colour (talkBoxPrintDigitAccent) over the plain draw
 * (talkBoxPrintDigitPlain). */
void x2_talkBoxDrawDigit(int x, int y, int color, int digit, int variant) {
    char digit_str[2];
    char text_buf[16];

    digit_str[0] = (char)(digit + ASCII_ZERO);
    digit_str[1] = '\0';
    x2_textFormatHanTag(&text_buf[0], &digit_str[0]);
    if (variant != 0) {
        x2_talkBoxPrintDigitAccent(x, y, color, &text_buf[0]);
        return;
    }
    x2_talkBoxPrintDigitPlain(x, y, color, &text_buf[0]);
}

/* The text that follows the "no items" text in its table entry, 0x18 bytes in. */
#define x2_entryAccentGlyph ((const char *)x2_text(X2_TEXT_MAIN_SELL_NO_ITEMS_TEXT) + 0x18)

#define SLOT_SWING_STEP 20  /* px between two slots (TIMECODE_PHASE_PIXELS) */
#define SLOT_SWING_WRAP 200 /* 10 slots; the swing wraps by this */

/* Draws the accent label at a y that follows a cosine swing between two slots (20 px each, wrapping by 200). */
void x2_talkBoxDrawRollingDigit(int x, int y, int color, int slot, MsgSlot *menu) {
    MsgSlotTimecode *anim = &menu->u.timecode;
    int from = slot * SLOT_SWING_STEP;
    int to = anim->digit * SLOT_SWING_STEP;
    float amplitude;
    int mid;

    if (anim->span > 0 && from < to) {
        from += SLOT_SWING_WRAP;
    } else if (anim->span < 0 && to < from) {
        to += SLOT_SWING_WRAP;
    }
    mid = (from + to) >> 1;
    amplitude = (float)((from - to) >> 1);
    x2_talkBoxPrintDigitAccent(x, y - mid + (int)(amplitude * cosf((float)menu->u.timecode.roll_angle * 0.01745328f)),
                            color, x2_entryAccentGlyph);
}

void x2_formatEntryValue(char *buffer, MsgSlot *entry);
void x2_drawEntryCells(int x, int y, int color, int *buffer, int tag_color);
int x2_entryFadeColor(MsgSlot *entry);

#define ENTRY_DIGIT_ORDER 0x0FFFFFFF /* draw order of the digit cells */

/* Draws the entry's formatted value as digit cells at (x, y). */
void x2_drawEntryDigits(MsgSlot *entry, int x, int y) {
    int digits[4];
    int fade_color;

    x2_formatEntryValue((char *)&digits[0], entry);
    fade_color = x2_entryFadeColor(entry);
    x2_xglFontPrintExtFunc(entry->z + 1, x2_talkBoxScissorCallback, (void *)1);
    x2_drawEntryCells(x, y, ENTRY_DIGIT_ORDER, &digits[0], fade_color);
}

void x2_formatEntryDigits(char *buffer, MsgSlot *entry);
/* Font and format strings of the sell and talk boxes. */
const unsigned char x2_fontStylePrefix[40] = "\x0b"
                                          "\x19"
                                          "\x02"
                                          "\x0d"
                                          "\x02"
                                          "$xx0,30;$rubyz23,21;$rubyy-2;";
const unsigned char x2_fmtSevenStrings[16] = "%s%s%s%s%s%s%s";
const unsigned char x2_fontShadowTagA[24] = "$shadow+2,+1,000000;";
const unsigned char x2_fontShadowTagB[24] = "$shadow+1,+1,000000;";
const unsigned char x2_fmtSixDigits[16] = "%d%d%d%d%d%d";

int x2_formatEntryHms(char *buffer, MsgSlot *entry);
int x2_formatEntryMsf(char *buffer, MsgSlot *entry);

/* Formats the entry value into buffer according to the entry kind (0, 1 or 2). */
void x2_formatEntryValue(char *buffer, MsgSlot *entry) {
    switch (entry->u.timecode.mode) {
    case TIMECODE_MODE_NUMBER: x2_formatEntryDigits(buffer, entry); return;
    case TIMECODE_MODE_HMS: x2_formatEntryHms(buffer, entry); return;
    case TIMECODE_MODE_MSF: x2_formatEntryMsf(buffer, entry); break;
    }
}

/* Writes the entry value to buffer as digit_count decimal digits, with leading zeros and a terminator. */
void x2_formatEntryDigits(char *buffer, MsgSlot *entry) {
    int digits[10];
    int i;
    int count;
    long long place;

    memset(digits, 0, sizeof(digits));
    count = entry->u.timecode.digits;
    place = 1;
    for (i = count - 1; i >= 0; i--) {
        if (place != 0) {
            digits[i] = (int)(entry->u.timecode.elapsed_frames / place) % 10;
        } else {
            digits[i] = 0;
        }
        place *= 10;
    }
    for (i = 0; i < count; i++) {
        buffer[i] = digits[i] + '0';
    }
    buffer[count] = '\0';
}

extern const unsigned char x2_fmtSixDigits[];
extern unsigned char x2_entryFrameDigitCorrection[];

/* Formats the entry's frame count (30 per second) as the six digits hh:mm:ss. */
int x2_formatEntryHms(char *buffer, MsgSlot *entry) {
    char digit[6];
    int tens_h, tens_m, tens_s;
    int ones_h, ones_m, ones_s;
    float total, hours, minutes, seconds;

    total = entry->u.timecode.elapsed_frames;
    hours = (long long)total / FRAMES_PER_HOUR;
    total -= (long long)hours * FRAMES_PER_HOUR;
    minutes = (long long)total / FRAMES_PER_MINUTE;
    total -= (long long)minutes * FRAMES_PER_MINUTE;
    seconds = (long long)total / FRAMES_PER_SECOND;
    digit[0] = (int)ZGS_DOUBLE(hours * 0.1);
    tens_h = digit[0];
    hours -= tens_h * 10;
    ones_h = hours;
    digit[1] = ones_h;
    digit[2] = (int)ZGS_DOUBLE(minutes * 0.1);
    tens_m = digit[2];
    minutes -= tens_m * 10;
    ones_m = minutes;
    digit[3] = ones_m;
    digit[4] = (int)ZGS_DOUBLE(seconds * 0.1);
    tens_s = digit[4];
    seconds -= tens_s * 10;
    ones_s = seconds;
    digit[5] = ones_s;
    return sprintf(buffer, x2_fmtSixDigits, tens_h, (char)ones_h, tens_m, (char)ones_m, tens_s, (char)ones_s);
}

/* Formats the entry's frame count (30 per second) as the six digits mm:ss:ff, ff being hundredths. */
int x2_formatEntryMsf(char *buffer, MsgSlot *entry) {
    char digit[6];
    float total, hours, minutes, seconds, frames, rest;

    total = entry->u.timecode.elapsed_frames;
    hours = (long long)total / FRAMES_PER_HOUR;
    total -= (long long)hours * FRAMES_PER_HOUR;
    minutes = (long long)total / FRAMES_PER_MINUTE;
    total -= (long long)minutes * FRAMES_PER_MINUTE;
    seconds = (long long)total / FRAMES_PER_SECOND;
    rest = total - (long long)seconds * FRAMES_PER_SECOND;
    frames = (long long)ZGS_DOUBLE(rest * HUNDREDTHS_PER_FRAME);
    digit[0] = (int)ZGS_DOUBLE(minutes * 0.1);
    minutes -= digit[0] * 10;
    digit[1] = (int)minutes;
    digit[2] = (int)ZGS_DOUBLE(seconds * 0.1);
    seconds -= digit[2] * 10;
    digit[3] = (int)seconds;
    digit[4] = (int)ZGS_DOUBLE(frames * 0.1);
    frames -= digit[4] * 10;
    digit[5] = (int)frames - x2_entryFrameDigitCorrection[digit[4]];
    digit[5] = x2_xglClampInt(digit[5], 0, 9);
    return sprintf(buffer, x2_fmtSixDigits, digit[0], digit[1], digit[2], digit[3], digit[4], digit[5]);
}

extern unsigned char x2_fontHanTag[];
extern unsigned char x2_entrySeparatorMark[];

#define ENTRY_CELL_SHORT 0x13
#define ENTRY_CELL_LONG 0x1D
#define ENTRY_CHAR_BUFFER ((unsigned char *)msgTextScratch)

/* Draws the six single-character cells of an entry: two separator marks, then each char of buffer at alternating
 * 0x13/0x1D steps. */
void x2_drawEntryCells(int x, int y, int color, int *buffer, int tag_color) {
    const unsigned char *chars = (const unsigned char *)buffer;

    x2_xglFontPrint(0, 0, 0, x2_fontStylePrefix);
    x2_xglFontPrint(0, 0, 0, x2_fontZoomTag(FONT_ZOOM_DEFAULT));
    x2_xglFontPrint(0, 0, 0, x2_fontColorTag(tag_color));
    x2_xglFontPrint(0, 0, 0, x2_fontHanTag);
    x2_xglFontPrint(x + ENTRY_SEP_FIRST_X, y, color, x2_entrySeparatorMark);
    x2_xglFontPrint(x + ENTRY_SEP_SECOND_X, y, color, x2_entrySeparatorMark);
    x2_textCopyChars(ENTRY_CHAR_BUFFER, &chars[0], 1);
    x2_xglFontPrint(x, y, color, ENTRY_CHAR_BUFFER);
    x += ENTRY_CELL_SHORT;
    x2_textCopyChars(ENTRY_CHAR_BUFFER, &chars[1], 1);
    x2_xglFontPrint(x, y, color, ENTRY_CHAR_BUFFER);
    x += ENTRY_CELL_LONG;
    x2_textCopyChars(ENTRY_CHAR_BUFFER, &chars[2], 1);
    x2_xglFontPrint(x, y, color, ENTRY_CHAR_BUFFER);
    x += ENTRY_CELL_SHORT;
    x2_textCopyChars(ENTRY_CHAR_BUFFER, &chars[3], 1);
    x2_xglFontPrint(x, y, color, ENTRY_CHAR_BUFFER);
    x += ENTRY_CELL_LONG;
    x2_textCopyChars(ENTRY_CHAR_BUFFER, &chars[4], 1);
    x2_xglFontPrint(x, y, color, ENTRY_CHAR_BUFFER);
    x += ENTRY_CELL_SHORT;
    x2_textCopyChars(ENTRY_CHAR_BUFFER, &chars[5], 1);
    x2_xglFontPrint(x, y, color, ENTRY_CHAR_BUFFER);
}

/* Colour of the entry: dimmed idle colour when the 0x800 flag is clear, else a fade of its colour with a half-blend,
 * stepped by phase (0-7 in, 8-11 hold, 12-19 out, then the blend). */
int x2_entryFadeColor(MsgSlot *entry) {
    MsgSlotTimecode *state = &entry->u.timecode;
    unsigned int color = state->highlight_color;
    int plain = state->highlight_color;
    int blended = x2_xglColorLerp(0, color, 0.5f);
    int phase;

    if ((entry->flags & TIMECODE_FLAG_BLINK) == 0) {
        return state->idle_color;
    }
    phase = state->blink_phase;
    if (phase < FADE_IN_END) {
        return x2_xglColorLerp((unsigned int)blended, color, phase * FADE_STEP);
    }
    if (phase < FADE_HOLD_END) {
        return plain;
    }
    if (phase < FADE_OUT_END) {
        return x2_xglColorLerp(color, (unsigned int)blended, (phase - FADE_HOLD_END) * FADE_STEP);
    }
    return blended;
}

/* X position of the box contents: centered on the width for the default mode, ENTRY_X_INSET for modes 1-2, else 0. */
int x2_talkBoxContentX(MsgSlot *box) {
    int result = 0;

    switch (box->u.timecode.mode) {
    case TIMECODE_MODE_NUMBER:
        result = box->x + (box->extent_x >> 1) - ((box->u.timecode.digits * TIMECODE_PHASE_PIXELS) >> 1);
        break;
    case TIMECODE_MODE_HMS:
    case TIMECODE_MODE_MSF: result = box->x + ENTRY_X_INSET; break;
    }
    return result;
}

/* Y position of the box contents for its mode: DIGIT_ROW_Y_INSET below y for the default, ENTRY_Y_INSET for modes 1-2,
 * else 0. */
int x2_talkBoxContentY(MsgSlot *box) {
    int result = 0;

    switch (box->u.timecode.mode) {
    case TIMECODE_MODE_NUMBER: result = box->y + DIGIT_ROW_Y_INSET; break;
    case TIMECODE_MODE_HMS:
    case TIMECODE_MODE_MSF: result = box->y + ENTRY_Y_INSET; break;
    }
    return result;
}

#define FONT_SCISSOR_MAX_Y 0x1C0
#define FONT_SCISSOR_WIDTH 0x200

/*
 * The scissor of the font draws that follow, set at its place among them: the columns 0..FONT_SCISSOR_WIDTH (the
 * whole width) and the rows top..bottom (x2_grScissorRecord).
 */
static void msgTextEmitFontScissor(FontDrawCursor *cursor, int top, int bottom) {
    (void)cursor;
    x2_grScissorRecord(0, FONT_SCISSOR_WIDTH, top, bottom);
}

/* Font draw callback: clips the following glyphs to the rows of the talk box, clamped to the screen; the argument 1
 * means the full screen. */
void x2_talkBoxScissorCallback(FontDrawCursor *cursor, void *argument) {
    MsgSlot *box = argument;
    int top;
    int bottom;

    if (box == (MsgSlot *)1) {
        top = 0;
        bottom = FONT_SCISSOR_MAX_Y;
    } else {
        top = box->y + SCISSOR_TALK_TOP;
        bottom = box->y + box->extent_y - SCISSOR_TALK_BOTTOM;
        if (top < 0)
            top = 0;
        if (bottom > FONT_SCISSOR_MAX_Y)
            bottom = FONT_SCISSOR_MAX_Y;
    }
    msgTextEmitFontScissor(cursor, top, bottom);
}

/* Same as talkBoxScissorCallback with the box body inset (SCISSOR_SELL_TOP, SCISSOR_SELL_BOTTOM). */
void x2_sellBoxScissorCallback(FontDrawCursor *cursor, void *argument) {
    MsgSlot *box = argument;
    int top;
    int bottom;

    if (box == (MsgSlot *)1) {
        top = 0;
        bottom = FONT_SCISSOR_MAX_Y;
    } else {
        top = box->y + SCISSOR_SELL_TOP;
        bottom = box->y + box->extent_y - SCISSOR_SELL_BOTTOM;
        if (top < 0)
            top = 0;
        if (bottom > FONT_SCISSOR_MAX_Y)
            bottom = FONT_SCISSOR_MAX_Y;
    }
    msgTextEmitFontScissor(cursor, top, bottom);
}

/* Returns the decimal digit of value at 1-based position pos from the right (pos 1 = ones). */
int x2_decimalDigitAt(x2_s64 value, int pos) {
    int divisor = 1;

    while (pos > 1) {
        divisor *= 10;
        pos--;
    }
    return value / divisor % 10;
}

char *x2_formatAcquiredText(char *buffer, char *name_text, u32 count);
void x2_fontPrintFront(int x, int y, char *text);

/* Draws the acquired-item message for block: a background packet, the text, then the background off. */
void x2_drawAcquiredText(MsgSlot *block) {
    char acquired_text[0x70];

    x2_formatAcquiredText(&acquired_text[0], block->u.item.name, block->u.item.count);
    x2_xglFontPrintExtFunc(block->z, x2_talkBoxScissorCallback, block);
    x2_fontPrintFront(block->x + ACQUIRED_TEXT_INSET, block->y + ACQUIRED_TEXT_INSET, &acquired_text[0]);
    x2_xglFontFlush();
    x2_xglFontPrintExtFunc(0, x2_talkBoxScissorCallback, (void *)1);
}

extern const unsigned char x2_fontGreyTag[];
extern const unsigned char x2_fontHanCountFmt[];
extern unsigned char x2_acquiredCountLead[];
extern unsigned char x2_acquiredTextEnd[];
/* Builds the acquired-item message in buffer: style prefix, name, an optional count suffix when count >= 2. Returns
 * buffer. */
char *x2_formatAcquiredText(char *buffer, char *name_text, u32 count) {
    char count_text[0x10];
    u8 *color_tag;

    strcpy(buffer, (const char *)x2_fontStylePrefix);
    strcat(buffer, (const char *)x2_fontPropTag);
    strcat(buffer, (const char *)x2_text(X2_TEXT_MAIN_SELL_ACQUIRED_TEXT));
    color_tag = x2_fontColorTag(LIST_COLOR_SELECTED);
    strcat(buffer, (const char *)color_tag);
    strcat(buffer, name_text);
    strcat(buffer, (const char *)x2_fontGreyTag);
    if (count >= ACQUIRED_COUNT_MIN_SHOWN) {
        sprintf(count_text, x2_fontHanCountFmt, count);
        strcat(buffer, (const char *)x2_acquiredCountLead);
        strcat(buffer, count_text);
    }
    return strcat(buffer, (const char *)x2_acquiredTextEnd);
}

/* Pixel width of the acquired-item message for (name_text, count). */
int x2_acquiredTextWidth(char *name_text, int count) {
    char acquired_text[0x70];

    x2_formatAcquiredText(acquired_text, name_text, count);
    return x2_xglFontGetStringWidth(acquired_text);
}

/* Copies `count` bytes from src to dest and NUL-terminates dest. */
void x2_textCopyChars(unsigned char *dest, const unsigned char *src, int count) {
    unsigned char *out;
    const unsigned char *in;

    out = dest;
    in = src;
    if (count > 0) {
        do {
            *out = *in;
            in++;
            count--;
            out++;
        } while (count > 0);
    }
    *out = 0;
}

/* Flushes the font batch. */
void x2_flushFontBatch(void) {
    x2_xglFontFlush();
}

/* Rows of text below the slot origin: y minus the scroll position (u.text.scroll_y of a text slot, u.list.slide_pos of
 * a list slot), inset by the margin. */
int x2_textSlotFirstRowY(const MsgSlot *slot) {
    return slot->y - slot->u.text.scroll_y + TEXT_ROWS_MARGIN;
}

extern unsigned char x2_fmtXAdvance[];

/* Appends an x-advance tag "$ax<advance_x>;" to dst. */
void x2_appendXAdvanceTag(char *dst, int advance_x) {
    u8 tag[0x20];

    memset(&tag[0], 0, sizeof(tag));
    sprintf((char *)&tag[0], x2_fmtXAdvance, advance_x);
    strcat(dst, (const char *)&tag[0]);
}

/* Appends the decimal `number` to dst. */
void x2_appendNumberText(char *dst, int number) {
    u8 number_text[0x20];

    memset(&number_text[0], 0, sizeof(number_text));
    sprintf((char *)&number_text[0], x2_fmtDecimal, number);
    strcat(dst, (const char *)&number_text[0]);
}

int x2_listSlotFirstRowY(const MsgSlot *slot) {
    return slot->y - slot->u.list.slide_pos + TEXT_ROWS_MARGIN;
}

int x2_sellItemFirstRowY(const MsgSlot *slot) {
    return slot->y - slot->u.list.slide_pos + SELL_ROWS_MARGIN;
}

extern const unsigned char x2_fontXOffsetTag[];

void x2_talkBoxPrintDigitPlain(int x, int y, int color, const char *text) {
    sprintf(SCRATCH_TEXT, x2_fmtThreeStrings, x2_fontStylePrefix, x2_fontXOffsetTag, text);
    x2_xglFontPrint(x, y, color, SCRATCH_TEXT);
}

extern const unsigned char x2_fmtFourStrings[];

void x2_talkBoxPrintDigitAccent(int x, int y, int color, const char *text) {
    u8 *color_tag;

    color_tag = x2_fontColorTag(FONT_COLOR_ACCENT_SHADOW);
    sprintf(SCRATCH_TEXT, x2_fmtFourStrings, x2_fontStylePrefix, x2_fontXOffsetTag, color_tag, text);
    x2_xglFontPrint(x, y - 1, color, SCRATCH_TEXT);
}

/* Draws text at (x, y + 8) with the largest z, in front of the rest. */
void x2_fontPrintFront(int x, int y, char *text) {
    x2_xglFontPrint(x, y + FRONT_TEXT_Y_OFFSET, FONT_Z_FRONT, text);
}

const unsigned char x2_fmtColorTag[16] = "$col%06x;";
const unsigned char x2_fmtZoomTag[16] = "$zoom%d,%d;";

static unsigned char fontColorTagBuffer[24];

/* Returns the colour tag "$col%06x;" for `color`, formatted into a static buffer. */
u8 *x2_fontColorTag(int color) {
    sprintf((char *)fontColorTagBuffer, x2_fmtColorTag, color);
    return fontColorTagBuffer;
}

static unsigned char fontZoomTagBuffer[24];

/* Returns the zoom tag "$zoom%d,%d;" for `zoom`, formatted into a static buffer. */
u8 *x2_fontZoomTag(int zoom) {
    sprintf((char *)fontZoomTagBuffer, x2_fmtZoomTag, zoom, zoom);
    return fontZoomTagBuffer;
}

/* Digit-correction table of formatEntryMsf (.data), and the Sell label text offset (.sdata). */
unsigned char x2_entryFrameDigitCorrection[16] = {0, 0, 1, 2, 0, 2, 1, 2, 1, 0, 0, 0, 0, 0, 0, 0};

/* .sdata of this file (0x69DCD0-0x69DD48): its format strings and tags (data map review 2026-11-17). */
unsigned char x2_fmtThreeStrings[8] = "%s%s%s";

unsigned char x2_fontPropTag[8] = "$prop1;";

unsigned char x2_sellMoneyFormat[8] = "%dG";

unsigned char x2_fmtDecimal[8] = "%d";

unsigned char x2_fontXOffsetFmt[8] = "$xx1,4;";

unsigned char x2_fmtString[8] = "%s";

unsigned char x2_sellActionSell[8] = X2_TEXT_ARRAY(X2_TEXT_MAIN_SELL_ACTION_SELL);

unsigned char x2_sellActionClose[8] = X2_TEXT_ARRAY(X2_TEXT_MAIN_SELL_ACTION_CLOSE);

unsigned char x2_sellCurrencySuffix[8] = "G";

unsigned char x2_fmtXAdvance[8] = "$ax%d;";

unsigned char x2_fontHanTag[8] = "$han1;";

unsigned char x2_entrySeparatorMark[8] = ":";

/* JP:  ×
 * EN:  x  (the count prefix) */
unsigned char x2_acquiredCountLead[8] = X2_TEXT_ARRAY(X2_TEXT_MAIN_ACQUIRED_COUNT_LEAD);

unsigned char x2_acquiredTextEnd[8] = ".";

/* TEXT: cells of the tables of this file that x2_text_mount fills. */
static const X2TextCell x2_text_cells[] = {
    X2_TEXT_ARRAY_CELL(x2_sellActionSell, X2_TEXT_MAIN_SELL_ACTION_SELL),
    X2_TEXT_ARRAY_CELL(x2_sellActionClose, X2_TEXT_MAIN_SELL_ACTION_CLOSE),
    X2_TEXT_ARRAY_CELL(x2_acquiredCountLead, X2_TEXT_MAIN_ACQUIRED_COUNT_LEAD),
};
X2_TEXT_CELLS(x2_text_cells)
