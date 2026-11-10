#ifndef LAYOUT_RECOVERY_PRIVATE_H
#define LAYOUT_RECOVERY_PRIVATE_H

#include "shared.h"
#include "main/act_1.h"
#include "main/exm_2.h"
#include "main/jni.h"
#include "main/sef.h"
#include "main/string_utf_get_hash.h"
#include "main/toolkit.h"
#include "main/Undulate.h"
#include "x1_script_mem.h"

/*
 * The xeno/util/Layout object that Layout.getManager returns: the class word and the
 * locator group that Layout.set reads back from the object (the loads at
 * 0x2f712c, 0x2f7164 and 0x2f719c of the original).
 *
 * The original kept the two words as static data (0x004DC6B0 and 0x004DC6B4). Scripts hold
 * the object's reference, so the port keeps the record in the game's range.
 */
typedef struct LayoutManager {
    zref class_ref;    /* +0x0 */
    int locator_group; /* +0x4 */
} LayoutManager;

_Static_assert(sizeof(LayoutManager) == 8, "the two words of the original");

/* The locator group of the last Layout.getManager call: the second word of the original's
 * record under its own name. */
extern int x1_layoutManagerId;

void x1_LAYOUT_mapID_setUnit(SceneObject unit_object, int locator_group, int unit_id);
void x1_LAYOUT_mapID_setChr(SceneObject chr_object, int locator_group, int unit_id);
void x1_LAYOUT_mapID_setEffect(SceneObject effect_object, int locator_group, int unit_id);

#endif
