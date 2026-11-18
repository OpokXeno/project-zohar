#include "common.h"
#include "shared.h"
#include "tslider_create.h"
#include "main/tslider_create.h"
#include "main/step_loop.h"

/* Slider defaults (TSLIDER_create). */
#define TSLIDER_DEFAULT_DIGITS 4
#define TSLIDER_DEFAULT_MAX 100
#define TSLIDER_DEFAULT_WIDTH 0x60
#define TSLIDER_DEFAULT_HEIGHT 0x28
#define TSLIDER_DEFAULT_X 48.0f
#define TSLIDER_DEFAULT_Y 64.0f
/* Text-mode option bit: full-width digits, drawn 20 pixels wide instead of 10. */
#define TSLIDER_OPTION_FULLWIDTH 2
#define HALFWIDTH_CHAR_WIDTH 10
#define FULLWIDTH_CHAR_WIDTH 20
/* Value change of one pad step: the repeat step and the fine step. */
#define TSLIDER_STEP_COARSE 10
#define TSLIDER_STEP_FINE 1
/* Value reported when the slider is cancelled. */
#define TSLIDER_CANCELLED (-1)

/* EUC-JP lead byte of a JIS X 0208 character. Inside markup, such a byte and the
 * byte after it are copied as a pair. */
#define EUC_FIRST_JIS_LEAD 161

/* What createItemGetWin prints behind its text: wait for the button, then close. The
 * original kept this literal in a pool with the script folder of the development host,
 * which nothing read. */
static const char itemWindowCloseCommand[] = "/[waitkey(0);close()]";

/* Creates a slider component in the requested slot and sets its default geometry,
 * value range and state. Returns 0 when no component could be created. */
TComponent *x1_TSLIDER_create(int requestedSlot) {
    TComponent *window;

    window = x1_TWSYS_createComponent(requestedSlot, TCOMP_KIND_SLIDER);
    if (window != 0) {
        /* The place of the value in the record: 0x58 in the original. */
        window->valueOffset = offsetof(TComponent, value);
        window->max_digits = TSLIDER_DEFAULT_DIGITS;
        window->max_value = TSLIDER_DEFAULT_MAX;
        window->flags = TCOMP_FLAG_ACTIVE | TCOMP_FLAG_RUN | TCOMP_FLAG_OPEN;
        window->state = TCOMP_STATE_OPENING;
        window->pixelWidth = TSLIDER_DEFAULT_WIDTH;
        window->pixelHeight = TSLIDER_DEFAULT_HEIGHT;
        window->x = TSLIDER_DEFAULT_X;
        window->y = TSLIDER_DEFAULT_Y;
        window->min_value = 0;
        window->value = 0;
        window->brightness = 0.0f;
        window->options = 0;
    }
    return window;
}

/* Clamps the value to the slider's range and sets the pixel width from the digit count. */
void x1_TSLIDER_init(TComponent *slider) {
    int value = slider->value;
    int digitWidth;

    if (value < slider->min_value) {
        slider->value = slider->min_value;
        value = slider->min_value;
    }
    if (slider->max_value < value) {
        slider->value = slider->max_value;
    }
    digitWidth = (slider->options & TSLIDER_OPTION_FULLWIDTH) ? FULLWIDTH_CHAR_WIDTH : HALFWIDTH_CHAR_WIDTH;
    slider->pixelWidth = slider->max_digits * digitWidth + 0x10;
}

/* Advances the slider state machine once per frame: the open and close transitions
 * and the pad handling in the input state. */
void x1_TSLIDER_updateDefault(TComponent *slider) {
    /* Entering a state arms its wait. The state logic runs on a later frame. */
    if ((slider->flags & TCOMP_FLAG_WAIT) == 0) {
        switch (slider->state) {
        case TCOMP_STATE_OPENING:
        case TCOMP_STATE_INPUT:
        case TCOMP_STATE_DONE:
            slider->waitFrames = 0;
            slider->flags |= TCOMP_FLAG_WAIT;
            break;
        case TCOMP_STATE_CLOSING:
            slider->waitFrames = TCOMP_CLOSE_FRAMES;
            slider->flags |= TCOMP_FLAG_WAIT;
            break;
        }
        return;
    }
    if ((slider->flags & TCOMP_FLAG_RUN) == 0) {
        return;
    }
    switch (slider->state) {
    case TCOMP_STATE_DONE:
        slider->state = TCOMP_STATE_CLOSING;
        slider->flags &= ~TCOMP_FLAG_WAIT;
        break;
    case TCOMP_STATE_INPUT:
        x1_TSLIDER_decide(slider, x1_StepPad(0));
        slider->waitFrames = (slider->waitFrames + 1) & 0xFF;
        x1_TSLIDER_move(slider, x1_StepPad(0));
        break;
    case TCOMP_STATE_CLOSING:
        slider->waitFrames--;
        if (slider->waitFrames < 0) {
            slider->flags &= ~(TCOMP_FLAG_ACTIVE | TCOMP_FLAG_OPEN);
        }
        break;
    case TCOMP_STATE_OPENING:
        slider->waitFrames++;
        if (slider->waitFrames >= TCOMP_OPEN_FRAMES) {
            slider->state = TCOMP_STATE_INPUT;
            slider->flags &= ~TCOMP_FLAG_WAIT;
        }
        break;
    }
}

unsigned int x1_TSLIDER_decide(TComponent *slider, const XglPadRecord *pad) {
    unsigned int taken = 0;

    if (pad->pressed & PAD_CIRCLE) {
        slider->state = TCOMP_STATE_DONE;
        slider->flags &= ~TCOMP_FLAG_WAIT;
        taken |= PAD_CIRCLE;
    }
    if (pad->pressed & PAD_CROSS) {
        slider->state = TCOMP_STATE_DONE;
        slider->flags &= ~TCOMP_FLAG_WAIT;
        slider->value = TSLIDER_CANCELLED;
        taken |= PAD_CROSS;
    }
    return taken;
}

/* The value steps of the directions, coarse to the sides and fine up and down. */
unsigned int x1_TSLIDER_move(TComponent *slider, const XglPadRecord *pad) {
    unsigned int taken = 0;

    if (pad->repeated & PAD_LEFT) {
        slider->waitFrames = 0;
        slider->value -= TSLIDER_STEP_COARSE;
        if (slider->value < slider->min_value) {
            slider->value = slider->min_value;
        }
        taken |= PAD_LEFT;
    } else if (pad->repeated & PAD_DOWN) {
        slider->waitFrames = 0;
        slider->value -= TSLIDER_STEP_FINE;
        if (slider->value < slider->min_value) {
            slider->value = slider->min_value;
        }
        taken |= PAD_DOWN;
    }
    if (pad->repeated & PAD_RIGHT) {
        slider->waitFrames = 0;
        slider->value += TSLIDER_STEP_COARSE;
        if (slider->max_value < slider->value) {
            slider->value = slider->max_value;
        }
        taken |= PAD_RIGHT;
    } else if (pad->repeated & PAD_UP) {
        slider->waitFrames = 0;
        slider->value += TSLIDER_STEP_FINE;
        if (slider->max_value < slider->value) {
            slider->value = slider->max_value;
        }
        taken |= PAD_UP;
    }
    return taken;
}

/* Draws the current value as full-width digits, indented by the digit cells it does not use. */
void x1_TSLIDER_drawDefault(TComponent *window) {
    unsigned char digitText[0x10];
    char fullWidthDigits[0x20];
    FontPrintArgument textArguments[1];
    unsigned char *digitsEnd;
    int x;
    int y;
    int brightness;
    int padding;

    if ((unsigned short)(window->state - TCOMP_STATE_OPENING) >= 2) {
        x = (int)window->x;
        y = (int)window->y;
        brightness = (int)window->brightness;
        digitsEnd = x1_STRING_int(digitText, window->value);
        *digitsEnd = 0;
        padding = (window->max_digits - (digitsEnd - digitText)) * FULLWIDTH_CHAR_WIDTH;
        if (padding < 0) {
            padding = 0;
        }
        x1_STRING_h2zEUC(fullWidthDigits, (const char *)digitText);
        /* The digits are the format of the print and it has no conversions. */
        textArguments[0].text = fullWidthDigits;
        x1_xglFontPrintf(x + padding + 0xA, y + 8, 0x01FFFFF0 - brightness, textArguments);
    }
}

/*
 * Appends the query texts to the menu's text block, one row per line, and records the
 * widest row. Items after an all-zero entry are added as menu items.
 */
void x1_TMENU_addQuery2(TMenu *menu, char **texts, int count) {
    unsigned char *out = (unsigned char *)menu->nextQueryId;
    int i;
    int row;
    int lines;
    int firstItem;
    int textWidth;
    int current;
    int lastByte;
    int windowWidth;
    unsigned char *lineStart;
    unsigned char *textBlockEnd;

    size_t rowTableOffset;

    if (menu->activeQueryId == 0) {
        menu->activeQueryId = (char *)out;
    }
    firstItem = -1;
    lines = 0;
    /* Copy each text, dropping [...] markup and splitting it at newlines. */
    for (i = 0; i < count; i++) {
        unsigned char *src = (unsigned char *)texts[i];

        if (((src[0] << 16) | (src[1] << 8) | src[2]) == 0) {
            *out++ = 0;
            *out++ = 0;
            menu->nextQueryId = (char *)out;
            firstItem = i + 1;
            break;
        }
        for (;;) {
            current = *src++;
            if (current == 0) {
                lineStart = (unsigned char *)menu->nextQueryId;
                if (menu->rowWidth < out - lineStart) {
                    menu->rowWidth = out - lineStart;
                }
                lastByte = out[-1];
                if (i == count - 1) {
                    if (lastByte != '\n') {
                        *out++ = 0;
                        *out++ = 0;
                        menu->nextQueryId = (char *)out;
                    } else {
                        out[-1] = 0;
                        *out++ = 0;
                        break;
                    }
                } else if (lastByte != '\n') {
                    *out++ = '\n';
                    menu->nextQueryId = (char *)out;
                } else {
                    break;
                }
                lines++;
                break;
            }
            if (current == '/') {
                if (*src == '[') {
                    int markupByte;
                    for (;;) {
                        markupByte = *src++;
                        if (markupByte >= EUC_FIRST_JIS_LEAD) {
                            *out++ = markupByte;
                            *out++ = *src++;
                            continue;
                        }
                        if (markupByte == ']') {
                            break;
                        }
                    }
                } else {
                    *out++ = current;
                }
            } else if (current == '\n') {
                int length = out - (unsigned char *)menu->nextQueryId;
                if (menu->rowWidth < length) {
                    menu->rowWidth = length;
                }
                *out++ = current;
                menu->nextQueryId = (char *)out;
                lines++;
            } else {
                *out++ = current;
                if (current >= EUC_FIRST_MULTIBYTE_LEAD) {
                    *out++ = *src++;
                }
            }
        }
    }
    /* Size the window from the widest row, then place one row pointer per line. */
    textBlockEnd = (unsigned char *)menu->nextQueryId;
    textWidth = menu->rowWidth * HALFWIDTH_CHAR_WIDTH;
    windowWidth = menu->activeQueryId == 0 ? textWidth + 56 : textWidth + 136;
    if (menu->width < windowWidth) {
        menu->width = windowWidth;
    }
    /* The row pointers follow the text in the menu's workspace, at the next place that is
     * aligned for a pointer (a multiple of four bytes in the original). */
    rowTableOffset = (size_t)(textBlockEnd - (unsigned char *)menu->queryText);
    rowTableOffset = (rowTableOffset + sizeof(char *) - 1) / sizeof(char *) * sizeof(char *);
    menu->queryLines = (char **)(menu->queryText + rowTableOffset);
    menu->nextQueryId = (char *)(menu->queryLines + lines);
    for (row = 0; row < lines; row++) {
        menu->queryLines[row] = menu->nextQueryId;
        *menu->nextQueryId = 0;
        menu->nextQueryId += menu->rowWidth + 32;
    }
    menu->queryLineCount = lines;
    menu->currentQueryLine = 0;
    menu->queryCharacterOffset = 0;
    menu->height += lines * TMENU_LINE_HEIGHT + TMENU_LINE_HEIGHT;
    if (firstItem > 0) {
        for (i = firstItem; i < count; i++) {
            x1_TMENU_addItem(menu, texts[i]);
        }
    }
}

void x1_TWIN_initCF(void *window) {
    TComponent *textWindow = window;

    textWindow->kindAndGroup = (textWindow->kindAndGroup & TCOMP_SLOT_MASK) | TCOMP_KIND_TEXT_FIELD;
    x1_TWIN_init2(window);
}

void x1_TWIN_initScene(TComponent *window) {
    window->layout_offset = TWIN_SCENE_LAYOUT_OFFSET;
    window->line_count = TWIN_LINE_COUNT;
    window->kindAndGroup = (window->kindAndGroup & TCOMP_SLOT_MASK) | TCOMP_KIND_TEXT_SCENE;
    x1_TWIN_init2(window);
    window->x = 0.0f;
    window->y = TWIN_SCENE_Y;
}

/* Creates a text window holding the text followed by the close command, and returns
 * its state field. */
void *x1_createItemGetWin(const char *text) {
    TComponent *window;
    int length;

    window = x1_TWIN_create2(-1);
    length = strlen(text);
    window->line_count = 2;
    window->layout_offset = length + 2;
    x1_TWIN_initCF(window);
    x1_MSG_print2(window, text, length);
    x1_MSG_print2(window, itemWindowCloseCommand, -1);
    return &window->state;
}
