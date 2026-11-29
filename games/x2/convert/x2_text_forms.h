/* Episode II's text for mods: the message libraries of the places and battles, the movie captions
 * and the program's text tables as rows of text tables (zgame.h, ZGameModding.text_export and
 * text_import; docs/x2/text.md).
 *
 *   text/scenes/<place>.csv     the texts of a place's message library (cf\en\sc1010.sbl is
 *                               scenes/sc1010.csv); id <place>:<entry>
 *   text/battles/<map>.csv      the texts of a battle's library (model\map\en\E2_xxx.sbl)
 *   text/captions/<movie>.csv   the captions of a story movie (movie\en\s020100.txt); id
 *                               <movie>:<caption>, from 1
 *   text/<group>.csv            a text table of the program (text\<unit>.en.txt); id the entry's key
 *
 * Which entries of a library are text is found from how the place's script uses them: an entry
 * that the script passes only to engine calls that take names (effects, music, movies, motions,
 * parts) is a name and no row; every other entry is a row. */
#ifndef ZOHAR_X2_TEXT_FORMS_H
#define ZOHAR_X2_TEXT_FORMS_H

#include "zohar/zgame.h"

#include "engine/zgc_game_text.h"

#include <cstddef>

namespace x2 {

/* The font the texts of the data are drawn with: the English release's, whose kana rows hold Latin
 * letters, or JIS X 0208 for the Japanese release (font1.us tells them apart). */
const zgc::GameTextFont &text_font(ZfsSystem *files);

int text_export(ZfsSystem *files, const char *const *paths, int path_count,
                void (*row)(void *user, const ZGameTextRow *row), void *user, char *error, size_t error_size);
int text_import(ZfsSystem *files, const ZGameTextRow *rows, int count,
                void (*file)(void *user, const char *key, const void *data, size_t size),
                void (*problem)(void *user, int row, const char *text), void *user, char *error, size_t error_size);

} // namespace x2

#endif
