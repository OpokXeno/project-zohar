/* Episode I's text for mods: the dialogue of the script volumes and the program's text tables as
 * rows of text tables (zgame.h, ZGameModding.text_export and text_import; docs/x1/translations.md).
 *
 *   text/scenes/<volume>.csv   the texts that a scene's script shows, one table per script volume
 *                              (data\scene\ST0210.evt is scenes/ST0210.csv); id <class>:<constant>
 *   text/<group>.csv           a text table of the program (text\<unit>.en.txt); id the entry's key
 *
 * Which string constants of a script are shown is found from how the scripts use them: a constant
 * that reaches the text argument of a native that draws it (Window.print, Menu.addItem,
 * Menu.addQuery), directly, through the scripts' own methods, fields, locals, arrays or the
 * StringBuffer that joins texts, is shown; names of files, motions, methods and the debug output of
 * System.println are not. */
#ifndef ZOHAR_X1_TEXT_FORMS_H
#define ZOHAR_X1_TEXT_FORMS_H

#include "engine/zgc_game_text.h"

#include "zohar/zgame.h"

#include <cstddef>

namespace x1 {

/* The readable form of the game's fonts (zgc_game_text.h), for the other hooks that hold text. */
const zgc::GameTextFont &game_text_font();

int text_export(ZfsSystem *files, const char *const *paths, int path_count,
                void (*row)(void *user, const ZGameTextRow *row), void *user, char *error, size_t error_size);
int text_import(ZfsSystem *files, const ZGameTextRow *rows, int count,
                void (*file)(void *user, const char *key, const void *data, size_t size),
                void (*problem)(void *user, int row, const char *text), void *user, char *error, size_t error_size);

} // namespace x1

#endif
