/* Episode III's text for mods: the texts of the place and battle scripts, the system messages, the
 * Database and the other menu files, the narrations, the captions, the puzzle game and the program's
 * text tables as rows of text tables (zgame.h, ZGameModding.text_export and text_import,
 * docs/x3/text.md). In the order of the export, with the id of a row:
 *
 *   text/scenes/<place>.csv         the strings of a place script that its code shows
 *                                   (cf\us\1010.sb is scenes/1010.csv), id <place>:<string>
 *   text/battles/<script>.csv       the same for a battle script (bat\us\HOS_B01.sb), id
 *                                   <script>:<string>
 *   text/menus/menutext.csv         the system messages, mnu\us\menutext.txd, id menutext:<n>
 *   text/database/<file>.csv        the Database, mnu\us\DBC.bin, DBC2.bin and njDBcommon.bin
 *   text/menus/<file>.csv           the other menu containers (njBtlText.bin, SegmentFileData.bin,
 *                                   njDataText.bin, MVtext.bin), id <file>:<block>:<n> for the n-th
 *                                   text of a text table and <file>:<block>:<record>.<word> for a
 *                                   text word of a record. The text tables mnu\us\synopsis.txd,
 *                                   devchk.txd and discchg.txd, id <file>:<n>
 *   text/narration/<file>.csv       the narrations of the Data menu, mnu\pse\us\EP1.mes and
 *                                   EP2.mes, id <file>:<message>
 *   text/captions/<folder>/<name>.csv  the captions of a scene (evt\us), a movie (mov\us) or a battle
 *                                   (mov\us\bat), captions/evt/s000100.csv, id <name>:<line> with
 *                                   the n-th timed line of the file from 1
 *   text/puzzle/Message.csv         the puzzle game, mg1\us\Message.Dat, id Message:<n>
 *   text/menus.csv, text/puzzle.csv the program's text tables (text\main.en.txt, text\ov04.en.txt),
 *                                   id the entry's key
 *
 * Which strings of a script are text is found from how its code uses them. A string that the code
 * passes to a native that shows it (talk.Msg, extalk.Msg, bat.msgOpen and the others of
 * kTextArguments), directly or through a table of globals, is a row. The debug labels and the names
 * of events, voices and effects are not. Files are written again with everything that is not text
 * as it was: the code of a script, the records of a container, the offsets of a table only moved
 * where a text changed length. */
#ifndef ZOHAR_X3_TEXT_FORMS_H
#define ZOHAR_X3_TEXT_FORMS_H

#include "zohar/zgame.h"

#include <cstddef>
#include <string>

namespace x3 {

/* The readable form of bytes in the encoding of Episode III's font, and back (docs/x3/text.md,
 * "Characters"): ASCII, the symbol pairs the font accepts (x3_xglFontIsTextureGlyphCode) and the single
 * bytes of code page 1252 as their characters, control codes and other bytes as tags in the form of
 * engine/zgc_game_text.h. crlf: the text's line break is the font's CR LF (the system messages and the
 * narrations), a lone LF is then a tag. Decoding gives a character only where encoding it gives the
 * same bytes again. encode_text names the reason of a refusal in error. */
std::string decode_text(const std::string &bytes, bool crlf);
bool encode_text(const std::string &text, bool crlf, std::string &bytes, std::string &error);

int text_export(ZfsSystem *files, const char *const *paths, int path_count,
                void (*row)(void *user, const ZGameTextRow *row), void *user, char *error, size_t error_size);
int text_import(ZfsSystem *files, const ZGameTextRow *rows, int count,
                void (*file)(void *user, const char *key, const void *data, size_t size),
                void (*problem)(void *user, int row, const char *text), void *user, char *error, size_t error_size);

} // namespace x3

#endif
