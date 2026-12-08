#ifndef INCLUDE_MAIN_TEXTSTEPROWS_H
#define INCLUDE_MAIN_TEXTSTEPROWS_H

#include "main/textStep.h"

/* Measures the last line of a text range into rectOut (four floats). Returns 0 when the scan meets the end first. */
s32 x3_textStepMeasureLine(f32 *rectOut, char *textStart, char *textEnd, char *extraTextEnd, TextStep *textStep);

/* The midpoint of the (x, y) and (z, w) corners of rect. */
void x3_rectCentre(f32 *center, const f32 *rect);

/* Moves the text step to row newRows. */
void x3_textStepSetRows(TextStep *textStep, s32 newRows);

#endif /* INCLUDE_MAIN_TEXTSTEPROWS_H */
