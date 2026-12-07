#include "x3_model_twin.h"

#include <cstdio>
#include <cstring>

namespace x3 {

bool build_model_twin(const uint8_t *data, size_t size, ModelTwinResult &out, std::string &error) {
    out.unknown_format = 0;
    out.twin.clear();
    if (!out.model.parse(data, size)) {
        error = out.model.error();
        return false;
    }
    out.unknown_format = unknown_vertex_format(out.model);
    if (out.unknown_format) {
        char text[96];
        std::snprintf(text, sizeof(text), "a material has the vertex-format bits 0x%x, which no program reads",
                      out.unknown_format);
        error = text;
        return false;
    }
    zgc::ModelTwin twin;
    if (!zgc::build_model_twin(out.model, data, twin, error) || !zgc::write_model_twin(twin, out.twin, error))
        return false;
    std::memcpy(out.key, twin.content_key, sizeof(out.key));
    return true;
}

} // namespace x3
