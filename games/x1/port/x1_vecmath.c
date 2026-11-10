/* The register file of the vector unit and the entry to its resident microprogram. */
#include "x1_vecmath.h"

/* The port header of the game code renames printf, which the log header names in an attribute. */
#undef printf

#include "zohar/zlog.h"

/* Register 0 is the constant (0, 0, 0, 1). */
_Thread_local float x1_vu0_vf[32][4] = {{0.0f, 0.0f, 0.0f, 1.0f}};
_Thread_local uint32_t x1_vu0_vi[16];
_Thread_local float x1_vu0_acc[4];
_Thread_local float x1_vu0_q;
_Thread_local uint32_t x1_vu0_clip;
_Thread_local uint32_t x1_vu0_cmsar0;

void x1_vu0_micro_call(int address) {
    (void)address;
    zdbg_assert_fail(ZDBG_KIND_INVARIANT, __FILE__, __LINE__, "VU0 microprogram routine not ported");
}
