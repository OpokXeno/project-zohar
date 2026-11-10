#include "common.h"
#include "layout.h"
#include "main/jni.h"

/*
 * The natives of xeno/util/Layout and the functions behind them. Every native receives the
 * calling script thread, the argument slots and the result slot (include/main/jni.h).
 *
 * The peers of the objects are engine records: an actor (position at +0x10, rotation at
 * +0x50, status flags at +0x4d0 and the target angle at +0x9e4 of the original), a map unit
 * (position at +0x10, rotation at +0x20) or an effect (position at +0x80, rotation at
 * +0x90). The original followed a null peer of a Chr or a Unit. Here such an object only
 * gets its fields set.
 */

/* UnduDataGetHeader keys: locator group n of the map's .id data is list 0x200 + n, and the flag looks the locator up by
 * index. */
#define LAYOUT_UNDU_LOCATOR_GROUP_BASE 0x200
#define LAYOUT_UNDU_BY_INDEX 0x8000

/* Actor.status_flags bit that Layout.set raises on a character it places. */
#define LAYOUT_ACTOR_PLACED 0x1000

/* The layout manager object, made on first use and again after the script memory was closed. */
static LayoutManager *defaultLayout;

int x1_layoutManagerId;

/*
 * Copies the layout entry for unit_id into a Unit object: the peer's position
 * and yaw, then the px/py/pz/ry fields (ry in degrees).
 */
void x1_LAYOUT_mapID_setUnit(SceneObject layout, int locator_group, int unit_id) {
    LayoutHeader *header;
    MapUnitRecord *peer;
    float yaw;

    header = x1_UnduDataGetHeader(locator_group + LAYOUT_UNDU_LOCATOR_GROUP_BASE, unit_id + LAYOUT_UNDU_BY_INDEX);
    if (header == 0)
        return;

    peer = x1_XTK_peer(layout, x1_classJava_xeno_Unit, "peer");
    yaw = header->locator.w;
    if (peer != 0) {
        peer->position.x = header->locator.x;
        peer->position.y = header->locator.y;
        peer->position.z = header->locator.z;
        peer->rotation.y = yaw;
    }

    x1_XTK_field(layout, x1_classJava_xeno_Unit, "px")->f = header->locator.x;
    x1_XTK_field(layout, x1_classJava_xeno_Unit, "py")->f = header->locator.y;
    x1_XTK_field(layout, x1_classJava_xeno_Unit, "pz")->f = header->locator.z;
    x1_XTK_field(layout, x1_classJava_xeno_Unit, "ry")->f = yaw / 3.1415927f * 180.0f;
}

/*
 * Copies the layout entry for unit_id into a Chr object: the peer's position
 * and yaw (also set as the actor's target angle), then the px/py/pz/ry fields
 * (ry in degrees). Sets flag 0x1000 in the actor's status flags.
 */
void x1_LAYOUT_mapID_setChr(SceneObject layout, int locator_group, int unit_id) {
    LayoutHeader *header;
    Actor *peer;
    float angle;

    header = x1_UnduDataGetHeader(locator_group + LAYOUT_UNDU_LOCATOR_GROUP_BASE, unit_id + LAYOUT_UNDU_BY_INDEX);
    if (header == 0)
        return;

    peer = x1_XTK_peer(layout, x1_classJava_xeno_Chr, "peer");
    angle = header->locator.w;
    if (peer != 0) {
        peer->position.x = header->locator.x;
        peer->status_flags |= LAYOUT_ACTOR_PLACED;
        peer->position.y = header->locator.y;
        peer->position.z = header->locator.z;
        peer->rotation.y = angle;
        peer->target_angle = angle;
    }

    x1_XTK_field(layout, x1_classJava_xeno_Chr, "px")->f = header->locator.x;
    x1_XTK_field(layout, x1_classJava_xeno_Chr, "py")->f = header->locator.y;
    x1_XTK_field(layout, x1_classJava_xeno_Chr, "pz")->f = header->locator.z;
    x1_XTK_field(layout, x1_classJava_xeno_Chr, "ry")->f = angle / 3.1415927f * 180.0f;
}

/*
 * Copies the layout entry for unit_id into an Effect object: the peer's position
 * and yaw when the peer exists, then the px/py/pz/ry fields (ry in degrees).
 */
void x1_LAYOUT_mapID_setEffect(SceneObject layout, int locator_group, int unit_id) {
    LayoutHeader *header;
    SchedulerState *peer;

    header = x1_UnduDataGetHeader(locator_group + LAYOUT_UNDU_LOCATOR_GROUP_BASE, unit_id + LAYOUT_UNDU_BY_INDEX);
    if (header == 0)
        return;

    peer = x1_XTK_peer(layout, x1_classJava_xeno_Effect, "peer");
    if (peer != 0) {
        peer->position.x = header->locator.x;
        peer->position.y = header->locator.y;
        peer->position.z = header->locator.z;
        peer->rotation.y = header->locator.w;
    }

    x1_XTK_field(layout, x1_classJava_xeno_Effect, "px")->f = header->locator.x;
    x1_XTK_field(layout, x1_classJava_xeno_Effect, "py")->f = header->locator.y;
    x1_XTK_field(layout, x1_classJava_xeno_Effect, "pz")->f = header->locator.z;
    x1_XTK_field(layout, x1_classJava_xeno_Effect, "ry")->f = header->locator.w / 3.1415927f * 180.0f;
}

/*
 * Native for Layout.set(Object, int): applies the layout entry for unit_id to
 * the target when it is a Chr, Unit or Effect. Other classes are ignored. The
 * locator group is read from the layout manager object that the method is
 * called on.
 */
void x1_Java_xeno_util_Layout_set__Ljava_lang_Object_I(JThread *thread, VMSlot *arguments, VMSlot *result) {
    LayoutManager *map = x1_JNI_objectFromRef(x1_slotRef(&arguments[0]), sizeof(LayoutManager));
    SceneObject target = x1_XTK_argObject(&arguments[1]);
    int unit_id = arguments[2].i;

    /* The original read through a null manager or target. */
    if (map == 0 || target == 0) {
        return;
    }
    if (x1_JNI_isInstanceOf(target, x1_classJava_xeno_Chr) == 1) {
        x1_LAYOUT_mapID_setChr(target, map->locator_group, unit_id);
        return;
    }
    if (x1_JNI_isInstanceOf(target, x1_classJava_xeno_Unit) == 1) {
        x1_LAYOUT_mapID_setUnit(target, map->locator_group, unit_id);
        return;
    }
    if (x1_JNI_isInstanceOf(target, x1_classJava_xeno_Effect) == 1) {
        x1_LAYOUT_mapID_setEffect(target, map->locator_group, unit_id);
        return;
    }
}

/* Native for Layout.getManager(int): stores the id in the layout manager object and returns it. */
void x1_Java_xeno_util_Layout_getManager__I(JThread *thread, VMSlot *arguments, VMSlot *result) {
    int id = arguments[0].i;

    if (defaultLayout == 0 || !x1_script_ptr_ok(defaultLayout, sizeof(LayoutManager))) {
        defaultLayout = x1_script_record_alloc(sizeof(LayoutManager), "x1 layout manager");
        if (defaultLayout == 0) {
            result[0].i = 0;
            return;
        }
    }
    defaultLayout->locator_group = id;
    x1_layoutManagerId = id;
    x1_slotSetRef(&result[0], x1_JNI_bindRecord(defaultLayout, x1_classJava_xeno_util_Layout));
}
