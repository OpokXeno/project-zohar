/* zconv glyphcells: cells of a font in the form of a glyph patch. */
#ifndef ZCONV_GLYPHS_H
#define ZCONV_GLYPHS_H

/* Runs "zconv glyphcells ...". Returns the exit status, or -1 when the arguments are not that
 * command, so that the usage is shown. */
int zconv_glyphs(int argc, char **argv);
/* The lines of the usage text. */
extern const char zconv_glyphs_usage[];

#endif
