/*
 * OV12 original TU 2: 0x00a01ff8..0x00a024f8 (15 functions)
 */
#include "common.h"
#include "shared.h"
#include "ov12/assert_prog.h"
#include "ov12/rg_char.h"
#include "ov12/rg_charmgr.h"
#include "ov12/rg_heap.h"
#include "ov12/xrg_rand_int.h"

/* Defined here: the source file name and the assertion text of this file. */
const char x1_charSourcePath[] = "../rg_char.euc.c";
const char x1_charAssertCharNotNil[] = "pChar != NIL";

static void _nonControlMethod(RgChar *pChar) {}

static void _nonDispMethod(RgChar *pChar) {}

/* Builds the local matrix from the negated facing, the up reference and the position. */
void x1_RgCalcLocalForChar(RgMatrix dest_matrix, RgVector position, RgVector facing, RgVector up_ref) {
    RgVector neg_facing;

    x1_XrgCopyVector(neg_facing, facing);
    x1_XrgNegateVector(neg_facing, neg_facing);
    x1_XrgCalcMatrixYtoZ(dest_matrix, neg_facing, up_ref);
    x1_XrgCopyVectorXYZ(&dest_matrix[12], position);
}

/* Allocates a character of the given size, initializes it as type and registers it with the manager. */
RgChar *x1_RgCharAlloc(unsigned int size, int type) {
    RgChar *pChar;

    pChar = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), size, x1_charSourcePath, 49);
    x1_InitRgChar(pChar, type);
    pChar->mgr = x1_InstanceOfRgCharMgr();
    x1_RgCharMgrEntry(x1_InstanceOfRgCharMgr(), pChar);
    return pChar;
}

/* Frees a character; a manager-owned character is only marked deleted for the manager to release. */
void x1_RgCharFree(RgChar *pChar) {
    if (pChar == 0) {
        x1_assert_prog(x1_charAssertCharNotNil, x1_charSourcePath, 59);
    }

    if (pChar->mgr != 0) {
        /*
         * A manager-owned character is not freed here: mark it deleted and
         * let the manager's own garbage collection destroy and release it.
         */
        pChar->freedType = pChar->type;
        pChar->type = RG_CHAR_TYPE_DELETED;
        return;
    }

    if (pChar->destructMethod != 0) {
        pChar->destructMethod(pChar);
    }
    x1_RgHeapFree(x1_InstanceOfRgHeap(), pChar, x1_charSourcePath, 76);
}

/* Sets the type and the default methods of a character and clears its manager. */
void x1_InitRgChar(RgChar *pChar, int type) {
    if (pChar == 0) {
        x1_assert_prog(x1_charAssertCharNotNil, x1_charSourcePath, 86);
    }
    pChar->type = type;
    pChar->destructMethod = 0;
    pChar->controlMethod = _nonControlMethod;
    pChar->dispMethod = _nonDispMethod;
    pChar->passTimeMethod = 0;
    pChar->mgr = 0;
}

int x1_RgCharGetType(RgChar *pChar) {
    if (pChar == 0) {
        x1_assert_prog(x1_charAssertCharNotNil, x1_charSourcePath, 104);
    }
    return pChar->type;
}

void x1_RgCharSetType(RgChar *pChar, int type) {
    if (pChar == 0) {
        x1_assert_prog(x1_charAssertCharNotNil, x1_charSourcePath, 114);
    }
    pChar->type = type;
}

void x1_RgCharControlMethod(RgChar *pChar, RgCharControlFunc controlMethod) {
    if (pChar == 0) {
        x1_assert_prog(x1_charAssertCharNotNil, x1_charSourcePath, 125);
    }
    pChar->controlMethod = controlMethod;
}

void x1_RgCharDispMethod(RgChar *pChar, RgCharDispFunc dispMethod) {
    if (pChar == 0) {
        x1_assert_prog(x1_charAssertCharNotNil, x1_charSourcePath, 133);
    }
    pChar->dispMethod = dispMethod;
}

void x1_RgCharDestructMethod(RgChar *pChar, RgCharDestructFunc destructMethod) {
    if (pChar == 0) {
        x1_assert_prog(x1_charAssertCharNotNil, x1_charSourcePath, 141);
    }
    pChar->destructMethod = destructMethod;
}

void x1_RgCharPassTimeMethod(RgChar *pChar, RgCharPassTimeFunc passTimeMethod) {
    if (pChar == 0) {
        x1_assert_prog(x1_charAssertCharNotNil, x1_charSourcePath, 149);
    }
    pChar->passTimeMethod = passTimeMethod;
}

/* Calls the control method of a character that is not deleted. */
void x1_RgCharControl(RgChar *pChar) {
    if (pChar == 0) {
        x1_assert_prog(x1_charAssertCharNotNil, x1_charSourcePath, 158);
    }
    if (pChar->type != RG_CHAR_TYPE_DELETED) {
        if (pChar->controlMethod != 0) {
            pChar->controlMethod(pChar);
        }
    }
}

/* Calls the pass-time method of a character that is not deleted. */
void x1_RgCharPassTime(RgChar *pChar, float deltaTime) {
    if (pChar == 0) {
        x1_assert_prog(x1_charAssertCharNotNil, x1_charSourcePath, 168);
    }
    if (pChar->type != RG_CHAR_TYPE_DELETED) {
        if (pChar->passTimeMethod != 0) {
            pChar->passTimeMethod(pChar, deltaTime);
        }
    }
}

/* Calls the display method of a character that is not deleted. */
void x1_RgCharDisp(RgChar *pChar) {
    if (pChar == 0) {
        x1_assert_prog(x1_charAssertCharNotNil, x1_charSourcePath, 184);
    }
    if (pChar->type != RG_CHAR_TYPE_DELETED) {
        if (pChar->dispMethod != 0) {
            pChar->dispMethod(pChar);
        }
    }
}
