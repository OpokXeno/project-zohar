/* header_harvest: hand-maintained (X3 express integration; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_MAIN_ASSERT_FAIL_H
#define INCLUDE_MAIN_ASSERT_FAIL_H

/* Failed assertion: ignores its arguments and exits through assertExit (no message is printed). */
void x3_assertFailed(const char *message, const char *file, int line);
/* Failed assertion with a printf-style message: like assertFailed, it ignores its arguments and exits. */
void x3_assertFailedWithFormat(const char *condition, const char *file, int line, const char *format, ...);
/* Debug log and condition warning with a source position: both do nothing in the retail program. */
void x3_debugLogSourcePosition(const char *file, int line, const char *format, ...);
void x3_assertWarnFormatted(const char *condition, const char *file, int line, const char *format, ...);
/* The exit path of the reporters. */
void x3_assertExit(void);
void x3_errorFatal(const char *format, ...);

#endif /* INCLUDE_MAIN_ASSERT_FAIL_H */
