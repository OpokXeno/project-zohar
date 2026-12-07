#ifndef INCLUDE_GAME_ASSERT_H
#define INCLUDE_GAME_ASSERT_H

/* The game's assert. On a false expression it calls assertFailed with the expression's text, the original source
   file ("<name>.euc.c") and the original line; the file and line are passed explicitly because they are the
   original's, not this file's. */
void x3_assertFailed(const char *message, const char *file, int line);

/* The reported text is the expression as written. assert(!"message") is the original's "never reached" form. */
#define ASSERT(expr, file, line) ((expr) ? (void)0 : x3_assertFailed(#expr, file, line))

/* The reported text is the original's spelling of the expression (its variable names differ from ours). */
#define ASSERT_TEXT(expr, text, file, line) ((expr) ? (void)0 : x3_assertFailed(text, file, line))

#endif /* INCLUDE_GAME_ASSERT_H */
