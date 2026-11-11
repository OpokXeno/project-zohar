/* zconv saves: the console's memory card saves and the port's save slots. */
#ifndef ZCONV_SAVES_H
#define ZCONV_SAVES_H

/* Runs "zconv saves ...". Returns the exit status, or -1 when the arguments are not a saves
 * command, so that the usage is shown. */
int zconv_saves(int argc, char **argv);
/* The lines of the usage text. */
extern const char zconv_saves_usage[];

#endif
