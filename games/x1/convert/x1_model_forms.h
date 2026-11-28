/* Episode I's models as glTF, the editable form of a model file (zgame.h, ZGameModding.export_forms
 * and import_forms; engine/zgc_model_gltf.h for the file). A model is a .lex file, a model member of a
 * scene archive, a battle stage file or a background container, or a model chunk of an effect file.
 * See docs/x1/conversion.md, "Models as glTF". */
#ifndef ZOHAR_X1_MODEL_FORMS_H
#define ZOHAR_X1_MODEL_FORMS_H

#include "engine/zgc_model_gltf.h"
#include "zohar/zfs.h"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace x1 {

/* Writes the glTF of the model that path's bytes hold, if they hold one, into forms. files is the
 * game's files with the render pack, from which the model's twin comes (it is built from the bytes
 * when the pack has none, and then names no pictures). Returns the number of files written, 0 when
 * the bytes hold no model, or a negative ZError with the reason. */
int export_model_forms(ZfsSystem *files, const std::string &path, const uint8_t *data, size_t size,
                       std::vector<zgc::FormFile> &forms, std::string &error);

struct ModelFormsImport {
    bool replaced = false;      /* bytes replace the path's */
    std::vector<uint8_t> bytes; /* the path's bytes with the bounds of the edited model grown */
    std::vector<std::pair<std::string, std::vector<uint8_t>>> entries; /* the twin and its path entry */
    std::vector<std::string> notes;
};
/* A model's twins as an import builds them, for checks: the twin the game draws for the model and
 * the twin built from its form. */
struct ModelFormTwins {
    std::string form;
    zgc::ModelTwin original, imported;
    std::vector<uint32_t> rebuilt;
};

/* Builds the twin of an edited model from the model forms among forms (Z_ERROR_UNSUPPORTED when there
 * are none). An unedited file gives no entries. rebuild_all and twins are for checks
 * (zgc::read_model_gltf). */
int import_model_forms(ZfsSystem *files, const std::string &path, const uint8_t *data, size_t size,
                       const std::vector<zgc::FormFile> &forms, ModelFormsImport &out, std::string &error,
                       bool rebuild_all = false, std::vector<ModelFormTwins> *twins = nullptr);

} // namespace x1

#endif
