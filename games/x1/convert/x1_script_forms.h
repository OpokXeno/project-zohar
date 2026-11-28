/* Episode I's script volumes as editable forms (zgame.h, ZGameModding.export_forms and import_forms).
 *
 * A script volume (".evt") is an FL00 container of class files, little-endian, with a table of
 * groups and entries, the data of the entries in table order on 4-byte boundaries and a name table
 * after them. Its forms are one listing per class, "<volume>.edit/<class>.txt" with the class's
 * name as the path below the folder ("xeno/plan/Base.txt"). The listing is zgc_class_text.h's with
 * the dialect of the game's machine: the texts of a pool end with a counted zero byte and sipush
 * pushes its operand without its sign. An import assembles the listings of a volume, checks the
 * method and field references against the classes of the volume and of the two library volumes
 * data\system.evt and data\base.evt, and writes the volume again with the new classes. */
#ifndef ZOHAR_X1_SCRIPT_FORMS_H
#define ZOHAR_X1_SCRIPT_FORMS_H

#include "engine/zgc_class_text.h"
#include "zohar/zfs.h"
#include "zohar/zgame.h"

#include <cstdint>
#include <string>
#include <vector>

namespace x1 {

/* The machine's reading of class files (zgc_class_text.h). */
zgc::ClassDialect script_dialect();

bool is_script_volume(const std::string &path);

struct ScriptVolumeEntry {
    std::string group, name; /* "xeno/plan", "Base.class" */
    std::vector<uint8_t> bytes;
};

/* The entries of a volume in table order. False with the reason for a file that is no volume. */
bool script_volume_split(const uint8_t *data, size_t size, std::vector<ScriptVolumeEntry> &entries, std::string &error);
/* The volume original with the entries' bytes replaced by data (one per entry, in table order),
 * in the layout of the volumes (x1_script_volume.h, relayout). Byte for byte the original when data is
 * its own. */
bool script_volume_join(const uint8_t *original, size_t size, const std::vector<std::vector<uint8_t>> &data,
                        std::vector<uint8_t> &out, std::string &error);

/* The hooks' work for a script volume, with their signatures. */
int script_export_forms(ZfsSystem *files, const char *path, const void *data, size_t size,
                        void (*form)(void *user, const char *name, const void *data, size_t size), void *user,
                        char *error, size_t error_size);
int script_import_forms(ZfsSystem *files, const char *path, const void *data, size_t size, const ZGameFormFile *forms,
                        int count, void (*replace)(void *user, const void *data, size_t size), void *user, char *error,
                        size_t error_size);

} // namespace x1

#endif
