/* The model twins of Episode III. A model (x3_pxy.h) becomes the twin the scene renderer reads with the
 * builder Episode II uses (engine/zgc_pxy_twin.h, model twin version 7):
 *   - the positions and normals of fixed-point batches are stored as the floats the vector unit made
 *     of them, and the normal of a batch without normals is (t, t, t), as the programs read it
 *   - each material keeps its vertex-format word (ModelTwinMaterial::vertex_format): bit 0x1 asks the
 *     Map program's depth offset, which the scene renderer must apply (zgc_pxy.h)
 *   - a model with a vertex-format bit that no program of the game is known to read gets no twin,
 *     counted and named in the converter's report
 *
 * The run time finds a twin by the content key of the model's bytes, computed as Episode II's
 * (zgc::pxy_content_key: the header from +0x10 to +0x80 and the mesh data, from the offset at +0x4C
 * to the mesh entries at +0x3C), games/x3/port/x3_models.c. The key does not depend on where the model
 * lies, so a model inside a container or an event pack is found like a loose one. */
#ifndef ZOHAR_X3_MODEL_TWIN_H
#define ZOHAR_X3_MODEL_TWIN_H

#include "engine/zgc_pxy_twin.h"
#include "x3_pxy.h"

#include <cstdint>
#include <string>
#include <vector>

namespace x3 {

/* What became of one model. */
struct ModelTwinResult {
    zgc::PxyFile model;          /* the parsed model, for the levels its materials ask of its textures */
    uint8_t key[16] = {};        /* the content key, the twin's name */
    std::vector<uint8_t> twin;   /* the twin's bytes */
    uint32_t unknown_format = 0; /* vertex-format bits no program is known to read, when that refused it */
};

/* Reads the model at data (size bytes from its start, at least the length its header states) and
 * builds its twin. False with error when the model cannot be read or has no twin. */
bool build_model_twin(const uint8_t *data, size_t size, ModelTwinResult &out, std::string &error);

} // namespace x3

#endif
