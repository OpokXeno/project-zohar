/* zconv glyphs: new or redrawn glyphs of a font for a translation's override folder. */
#ifndef ZCONV_GLYPHS_H
#define ZCONV_GLYPHS_H

/* Runs "zconv glyphs ..." and "zconv glyphcells ...". Returns the exit status, or -1 when the
 * arguments are not one of these commands, so that the usage is shown. */
int zconv_glyphs(int argc, char **argv);
/* The lines of the usage text. */
extern const char zconv_glyphs_usage[];

#endif
