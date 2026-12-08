/* Episode III's models as glTF, the editable form of a model (zgame.h, ZGameModding.export_forms and
 * import_forms, engine/zgc_model_gltf.h for the file). The models are those the render pack's builder
 * gives twins (x3_pxy.h): a loose model file (.pxy) and the second model it names, and the models of
 * the section "pxy" of a container file (.chr, .wpn, .map, .bin). The form of a model is named by its
 * offset: from the start of a model file, or from the start of the section in a container.
 *
 * The import builds the twins of the edited models and gives them as entries under the content keys
 * of the models' bytes, which the game finds them by (x3_model_twin.h). It does not rewrite the
 * model's bytes, since a container is packed and the converter writes no packed container: the
 * bounds the game culls by stay those of the original model, and an import that moves vertices out
 * of them says so in a note. */
#ifndef ZOHAR_X3_MODEL_FORMS_H
#define ZOHAR_X3_MODEL_FORMS_H

#include "engine/zgc_model_gltf.h"
#include "zohar/zfs.h"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace x3 {

/* Writes the glTF of each model that path's bytes hold into forms. files is the game's files with the
 * render packs, from which a model's twin and pictures come (the twin is built from the bytes when
 * the packs have none). Returns the number of files written, 0 when the bytes hold no model, or a
 * negative ZError with the reason. */
int export_model_forms(ZfsSystem *files, const std::string &path, const uint8_t *data, size_t size,
                       std::vector<zgc::FormFile> &forms, std::string &error);

struct ModelFormsImport {
    std::vector<std::pair<std::string, std::vector<uint8_t>>> entries; /* the twins under their models' keys */
    std::vector<std::string> notes;
};

/* Builds the twins of edited models from the model forms among forms (Z_ERROR_UNSUPPORTED when there
 * are none). An unedited model gives no entry. */
int import_model_forms(ZfsSystem *files, const std::string &path, const uint8_t *data, size_t size,
                       const std::vector<zgc::FormFile> &forms, ModelFormsImport &out, std::string &error);

} // namespace x3

#endif
