/* English labels for the original's developer tools (setting game.x1.debug.english).
 *
 * The debug menus, the script debug menu with its event tools and editors, the pause debug
 * pages and the test programs of the original print Japanese labels. The print functions of the
 * font, the debug cursor, the menu windows and the message windows pass each text they are
 * given through x1_debug_text, which gives the English text of a known label when the setting
 * is on and the text itself otherwise. The labels are found by their exact bytes, so the code
 * that passes them stays the original's. The English keeps every printf conversion, line break
 * and font control code of the original in the same order (tools/port/x1_debug_text_gen.py
 * checks each pair), so a call's arguments fit it unchanged. */
#ifndef X1_DEBUG_TEXT_H
#define X1_DEBUG_TEXT_H

#include <stdarg.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The English text of `original` when the setting is on and the text is a known label, else
 * `original` itself. A null pointer gives a null pointer. */
const char *x1_debug_text(const char *original);
/* The English text of a known label whatever the setting, or null. */
const char *x1_debug_text_lookup(const char *original);
/* Operand bytes of the font control code at `code` (0 for a byte of 32 or more), as the
 * font reads them. */
size_t x1_debug_text_operands(const unsigned char *code);
/* Number of known labels. */
size_t x1_debug_text_count(void);
/* vsprintf for the debug cursor's lines. With the setting off it is the C library's vsprintf
 * on the original's arguments. With it on the format and every %s argument go through
 * x1_debug_text and the result is cut at `size` bytes. */
int x1_debug_text_vsprintf(char *buffer, size_t size, const char *format, va_list arguments);

#ifdef __cplusplus
}
#endif

#endif
