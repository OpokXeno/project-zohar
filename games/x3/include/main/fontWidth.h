/* header_harvest: hand-maintained (owner header of main/tu156; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_MAIN_FONTWIDTH_H
#define INCLUDE_MAIN_FONTWIDTH_H

#include "shared.h"

/* Returns the pixel width of text drawn as a formatted string. */
s32 x3_xglFontGetFormattedWidth(const char *text);
/* Number of lines in text: each newline counts once. */
s32 x3_xglFontCountLines(const char *text);
/* Widest line of text in pixels times 15/16; lines end at a CR LF pair, a literal backslash-n does not end one. */
s32 x3_xglFontGetMultilineWidth(const char *text);

#endif /* INCLUDE_MAIN_FONTWIDTH_H */
