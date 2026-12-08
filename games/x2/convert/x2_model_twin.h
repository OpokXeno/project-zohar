/* The model twin of Episode II. The builder is shared with Episode III and lives in
 * engine/zgc_pxy_twin.h, which describes the twin and its content key: this header gives its
 * names to the converter of Episode II. */
#ifndef ZOHAR_X2_MODEL_TWIN_H
#define ZOHAR_X2_MODEL_TWIN_H

#include "engine/zgc_pxy_twin.h"
#include "x2_pxy.h"

namespace x2 {

using zgc::build_model_twin;
using zgc::kPxyTextureAreaBlock;
using zgc::pxy_content_key;

} // namespace x2

#endif
