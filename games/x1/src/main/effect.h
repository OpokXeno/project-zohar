/*
 * Declarations of src/main/effect.c: the natives of xeno/Effect.
 */
#ifndef SRC_MAIN_EFFECT_H
#define SRC_MAIN_EFFECT_H

#include "shared.h"
#include "main/act_1.h"
#include "main/exm_2.h"
#include "main/find_native_method.h"
#include "main/fx_screen_mask.h"
#include "main/jni.h"
#include "main/sef.h"
#include "main/spline.h"
#include "main/string_utf_get_hash.h"
#include "main/toolkit.h"
#include "x1_script_mem.h"

/* Field-name string constants, byte-identical in the original binary:
   effectIdName "id", effectArgsName "args", effectPeerName "peer", effectPositionXName "px",
   effectPositionYName "py", effectPositionZName "pz", effectRotationXName "rx", effectRotationYName "ry",
   effectRotationZName "rz". */
extern char x1_effectIdName[];
extern char x1_effectArgsName[];
extern char x1_effectPeerName[];
extern char x1_effectPositionXName[];
extern char x1_effectPositionYName[];
extern char x1_effectPositionZName[];
extern char x1_effectRotationXName[];
extern char x1_effectRotationYName[];
extern char x1_effectRotationZName[];

#endif /* SRC_MAIN_EFFECT_H */
