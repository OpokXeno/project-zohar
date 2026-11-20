#ifndef INCLUDE_MAIN_XGL_FONT_WIDTH_H
#define INCLUDE_MAIN_XGL_FONT_WIDTH_H

/* Functions of src/main/xgl_font_width.c that other files call: the width of a text whose value
 * placeholders are replaced by the numbers of a list (the box measurer textBoxMeasure drives them). */

int x2_xglFontWidthBegin(int *values);
void x2_xglFontWidthReset(void);
void x2_xglFontWidthAddValue(void);
int x2_xglFontWidthGetSum(void);

#endif /* INCLUDE_MAIN_XGL_FONT_WIDTH_H */
