/* Layout assertions, compiled as C: the public headers must be valid C17 and the
 * structures that cross a file or device boundary must keep their sizes.
 * Structures of the ported game code join this file as they are ported. */
#include "zohar/zbase.h"
#include "zohar/zcfg.h"
#include "zohar/zd.h"
#include "zohar/zdbg.h"
#include "zohar/zfs.h"
#include "zohar/zlog.h"
#include "zohar/zp.h"
#include "zohar/zr_effects.h"
#include "zohar/zr_gpu.h"

#include <stddef.h>

_Static_assert(sizeof(ZrGpuVertex) == 32, "the vertex layout is fixed by the pipeline's attribute offsets");
_Static_assert(offsetof(ZrGpuVertex, u) == 16, "vertex texture coordinates");
_Static_assert(offsetof(ZrGpuVertex, r) == 24, "vertex color");
_Static_assert(offsetof(ZrGpuVertex, fog) == 28, "vertex fog");
_Static_assert(sizeof(ZrGpuMotion) == 12, "the motion layout is fixed by the pipeline's attribute");
_Static_assert(sizeof(ZrGpuSurface) == 44 && offsetof(ZrGpuSurface, world) == 12 &&
                   offsetof(ZrGpuSurface, normal) == 24 && offsetof(ZrGpuSurface, base_color) == 32 &&
                   offsetof(ZrGpuSurface, id) == 36,
               "the surface layout is fixed by the pipeline's attributes and the card's stage");
_Static_assert(sizeof(ZrGpuUiVertex) == 20, "the overlay vertex matches the interface library's vertex");
_Static_assert(offsetof(ZrGpuUiVertex, color) == 16, "overlay vertex color");
_Static_assert(ZD_SECTOR_SIZE == 2048, "disc sector size");
_Static_assert(ZPK_CHUNK_SIZE == 262144, "pack chunk size is part of the container format");
_Static_assert(sizeof(float) == 4 && sizeof(int) == 4 && sizeof(short) == 2, "basic type sizes of the game code");

int main(void) {
    return 0;
}
