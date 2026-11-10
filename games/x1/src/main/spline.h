/* Declarations of src/main/spline.c: the natives of xeno/util/Spline. */
#ifndef SRC_MAIN_SPLINE_H
#define SRC_MAIN_SPLINE_H

#include "shared.h"
#include "main/find_native_method.h"
#include "main/init_vm.h"
#include "main/jni.h"
#include "main/spline.h"
#include "main/xheap.h"
#include "x1_script_mem.h"

/* Defined in src/main/spl.c, which names the record SplineState. */
extern void x1_SPL_init2(void *spline, int order, float *control_points, int point_count,
                         unsigned int component_count);

#endif /* SRC_MAIN_SPLINE_H */
