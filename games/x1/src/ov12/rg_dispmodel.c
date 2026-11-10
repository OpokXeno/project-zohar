/*
 * OV12 original TU 78: 0x00a44f08..0x00a45120 (10 functions)
 */
#include "common.h"
#include "shared.h"
#include "ov12/rg_dispmodel.h"
#include "ov12/assert_prog.h"
#include "ov12/rg_heap.h"
#include "ov12/xrg_rand_int.h"

const char x1_dispModelAssertNotNil[] = "pDispModel != NIL";
const char x1_dispModelSourcePath[] = "../rg_dispmodel.euc.c";

/* Sets the default methods, mode, transparency and blight, and resets the local matrix to identity. */
void x1_InitRgDispModel(RgDispModel *pDispModel) {
    if (pDispModel == 0) {
        x1_assert_prog(x1_dispModelAssertNotNil, x1_dispModelSourcePath, 18);
    }

    pDispModel->dispMethod = 0;
    pDispModel->destructMethod = 0;
    pDispModel->mode = 0;
    pDispModel->transparent = 1.0f;
    pDispModel->blight = 1.0f;
    x1_XrgUnitMatrix(pDispModel->local);
}

/* Runs the destruct method if one is set, then frees the model from the RG heap. */
void x1_DisposeRgDispModel(RgDispModel *pDispModel) {
    if (pDispModel == 0) {
        x1_assert_prog(x1_dispModelAssertNotNil, x1_dispModelSourcePath, 30);
    }

    if (pDispModel->destructMethod != 0) {
        pDispModel->destructMethod(pDispModel);
    }
    x1_RgHeapFree(x1_InstanceOfRgHeap(), pDispModel, x1_dispModelSourcePath, 33);
}

/* Calls the display method unless the model has the hidden mode bit set. */
void x1_RgDispModelDisplay(RgDispModel *pDispModel) {
    if (pDispModel == 0) {
        x1_assert_prog(x1_dispModelAssertNotNil, x1_dispModelSourcePath, 41);
    }

    if (pDispModel->dispMethod != 0 && !(pDispModel->mode & RG_DISP_MODEL_MODE_HIDDEN)) {
        pDispModel->dispMethod(pDispModel);
    }
}

void x1_RgDispModelSetMode(RgDispModel *pDispModel, int mode) {
    if (pDispModel != 0) {
        pDispModel->mode |= mode;
    }
}

void x1_RgDispModelResetMode(RgDispModel *pDispModel, int mode) {
    if (pDispModel != 0) {
        pDispModel->mode &= ~mode;
    }
}

void x1_RgDispModelSetLocal(RgDispModel *pDispModel, const RgMatrix source) {
    if (pDispModel != 0) {
        x1_XrgCopyMatrix(pDispModel->local, source);
    }
}

void x1_RgDispModelGetLocal(RgDispModel *pDispModel, RgMatrix destination) {
    if (pDispModel != 0)
        x1_XrgCopyMatrix(destination, pDispModel->local);
}

void x1_RgDispModelSetTransparent(RgDispModel *pDispModel, float transparent) {
    if (pDispModel != 0) {
        pDispModel->transparent = transparent;
    }
}

void x1_RgDispModelSetBlight(RgDispModel *pDispModel, float blight) {
    if (pDispModel != 0) {
        pDispModel->blight = blight;
    }
}

float x1_RgDispModelGetTransparent(RgDispModel *pDispModel) {
    float transparent;

    transparent = 0.0f;
    if (pDispModel != 0) {
        transparent = pDispModel->transparent;
    }
    return transparent;
}
