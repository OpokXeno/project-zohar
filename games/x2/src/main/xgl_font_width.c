#include "common.h"
#include "main/xgl_font.h"
#include "main/xgl_font_width.h"

static int xglFontWidthSum;
static int *xglFontWidthValues;
static int xglFontWidthIndex;
extern int x2_xglFontWidthBase;
extern int x2_xglFontWidthReady;
extern const char x2_fontWidthPrefixText[];
extern char x2_xglFontWidthFormat[];
extern char x2_xglFontPropTag[];
extern char x2_xglFontWidthPlaceholder[];
extern char x2_xglFontWidthValueFormat[];
void x2_xglFontWidthMeasureTemplate(void);

/*
 * Starts a width-summing run over the value list `values`: the list is stored, the
 * running sum and index are reset, and the width of the bare template is measured once
 * (xglFontWidthMeasureTemplate). Returns 1 once the template width is known.
 */
int x2_xglFontWidthBegin(int *values) {
    int ready;

    ready = x2_xglFontWidthReady;
    xglFontWidthValues = values;
    xglFontWidthSum = 0;
    xglFontWidthIndex = 0;
    if (ready == 0) {
        x2_xglFontWidthMeasureTemplate();
        ready = 1;
        x2_xglFontWidthReady = 1;
    }
    return ready;
}

/*
 * Measures the template "<ruby prefix>$prop1;%s" with the value placeholder left literal;
 * every later item is measured against this base width.
 */
void x2_xglFontWidthMeasureTemplate(void) {
    char template_text[80];

    sprintf(template_text, x2_xglFontWidthFormat, x2_fontWidthPrefixText, x2_xglFontPropTag, x2_xglFontWidthPlaceholder);
    x2_xglFontWidthBase = x2_xglFontGetStringWidth(template_text);
}

/*
 * Formats the current list entry as "%d", substitutes it into the template, and adds the
 * width beyond the template base to the running sum; then advances the index.
 */
void x2_xglFontWidthAddValue(void) {
    char value_text[16];
    char item_text[80];
    int width;

    if (xglFontWidthValues != 0) {
        sprintf(value_text, x2_xglFontWidthValueFormat, xglFontWidthValues[xglFontWidthIndex]);
        sprintf(item_text, x2_xglFontWidthFormat, x2_fontWidthPrefixText, x2_xglFontPropTag, value_text);
        width = x2_xglFontGetStringWidth(item_text);
        xglFontWidthSum = xglFontWidthSum + (width - x2_xglFontWidthBase);
        xglFontWidthIndex = xglFontWidthIndex + 1;
    }
}

void x2_xglFontWidthReset(void) {
    xglFontWidthSum = 0;
}

/* Sum of the widths added since the last reset. */
int x2_xglFontWidthGetSum(void) {
    return xglFontWidthSum;
}

const char x2_fontWidthPrefixText[40] = "\013\031\002\r\002$xx0,30;$rubyz23,21;$rubyy-2;";

int x2_xglFontWidthBase = 0;

int x2_xglFontWidthReady = 0;

char x2_xglFontWidthFormat[8] = "%s%s%s";

char x2_xglFontPropTag[8] = "$prop1;";

char x2_xglFontWidthPlaceholder[8] = "%s";

char x2_xglFontWidthValueFormat[4] = "%d";
