/* The model file of Episode II ("pxy"). Its reader is shared with Episode III and lives in
 * engine/zgc_pxy.h: this header gives its names to the converter of Episode II. */
#ifndef ZOHAR_X2_PXY_H
#define ZOHAR_X2_PXY_H

#include "engine/zgc_pxy.h"

namespace x2 {

using zgc::is_pxy;
using zgc::kPxyMaterialFaceVectors;
using zgc::kPxyMaterialMipmaps;
using zgc::kPxyMaterialMorph;
using zgc::kPxyMaterialNoFog;
using zgc::kPxyMaterialSecondTexture;
using zgc::kPxyMaterialTextured;
using zgc::kPxyMaterialUnlit;
using zgc::kPxyScrollNone;
using zgc::PxyBatch;
using zgc::PxyFile;
using zgc::PxyGeometry;
using zgc::PxyMaterial;
using zgc::PxyMesh;
using zgc::PxyPart;
using zgc::PxyTableMaterial;

} // namespace x2

#endif
