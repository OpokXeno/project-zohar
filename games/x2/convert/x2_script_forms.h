/* Episode II's scripts as editable forms (zgame.h, ZGameModding.export_forms and import_forms).
 *
 * A script image starts with "SB  " (the scripts of the places, cf\scNNNN.sb, and the battles' think
 * scripts, model\map\E2_*.bin). Its form is "<path>.edit/script.txt": a listing of its header
 * values, global table, names, engine calls and code, with labels for every code position and
 * engine calls by owner and method. A message library starts with "SBL " (cf\en\scNNNN.sbl,
 * model\map\en\E2_*.sbl) and holds the texts the scripts show; its form is "<path>.edit/text.txt",
 * one quoted text per entry. An import assembles the listing into the file in the layout the
 * game's files have, so that an unedited listing gives the same bytes. docs/x2/script-machine.md
 * describes the syntax. */
#ifndef ZOHAR_X2_SCRIPT_FORMS_H
#define ZOHAR_X2_SCRIPT_FORMS_H

#include "zohar/zfs.h"
#include "zohar/zgame.h"

#include <cstdint>
#include <string>
#include <vector>

namespace x2 {

bool is_script_image(const void *data, size_t size);
bool is_message_library(const void *data, size_t size);

/* The listing of an image, and the image of a listing. library, when not null, gives the texts of
 * the image's message library for the comments of the listing. False with the reason (for a
 * listing, the errors one per line, "line 12: ..."). */
bool image_to_text(const uint8_t *data, size_t size, const std::string &title, const std::vector<uint8_t> *library,
                   std::string &text, std::string &error);
bool image_from_text(const std::string &text, std::vector<uint8_t> &out, std::string &error);
bool library_to_text(const uint8_t *data, size_t size, const std::string &title, std::string &text, std::string &error);
bool library_from_text(const std::string &text, std::vector<uint8_t> &out, std::string &error);

/* The hooks' work for these files, with their signatures. */
int script_export_forms(ZfsSystem *files, const char *path, const void *data, size_t size,
                        void (*form)(void *user, const char *name, const void *data, size_t size), void *user,
                        char *error, size_t error_size);
int script_import_forms(ZfsSystem *files, const char *path, const void *data, size_t size, const ZGameFormFile *forms,
                        int count, void (*replace)(void *user, const void *data, size_t size), void *user, char *error,
                        size_t error_size);

/* The strings of a message library for ZGameModding.script_strings and script_replace: one per entry,
 * in the scope "library", numbered by the entry. An image holds no strings (Z_ERROR_FORMAT). */
int script_strings(const char *path, const void *data, size_t size,
                   void (*string)(void *user, const ZGameScriptString *s), void *user, char *error, size_t error_size);
int script_replace(const char *path, const void *data, size_t size, const char *scope, int number, const void *text,
                   size_t text_size, const uint32_t *expect_hash,
                   void (*out)(void *user, const void *data, size_t size), void *user, char *error, size_t error_size);

} // namespace x2

#endif
