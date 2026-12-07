#ifndef INCLUDE_MAIN_TEXTSTEPMEASURE_H
#define INCLUDE_MAIN_TEXTSTEPMEASURE_H

#include "main/textStep.h"

/* Measures a text with literal newline escapes: *maxWidth gets the widest line, *height and the result the line count. */
s32 x3_textMeasureLines(f32 *maxWidth, f32 *height, char *text);

/* Pixel width of a line of text. */
s32 x3_textLineWidth(char *text);

/* Starts the opening animation of a text step: clears the open timer and sets status bit 0x2. */
void x3_textStepBeginOpening(TextStep *textStep);

#endif /* INCLUDE_MAIN_TEXTSTEPMEASURE_H */
