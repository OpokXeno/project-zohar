/* The effect file twin of Episode II. Its builder is shared with Episode III and lives in
 * engine/zgc_effect_twin.h: this header gives its names to the converter of Episode II. */
#ifndef ZOHAR_X2_EFFECT_TWIN_H
#define ZOHAR_X2_EFFECT_TWIN_H

#include "engine/zgc_effect_twin.h"

namespace x2 {

using zgc::build_effect_twin;
using zgc::effect_lookup_key;
using zgc::effect_lookup_name;
using zgc::effect_script_pairs;
using zgc::EffectPair;
using zgc::EffectTwinReport;
using zgc::is_effect_file;
using zgc::kEffectCommonAreaBlock;
using zgc::kEffectListAreaBlock;
using zgc::kTextureImageEffectName;
using zgc::kTextureImageEffectScript;

} // namespace x2

#endif
