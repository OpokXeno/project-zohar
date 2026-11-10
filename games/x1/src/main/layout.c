#include "common.h"
#include "layout.h"
#include "main/jni.h"

/* UnduDataGetHeader keys: locator group n of the map's .id data is list 0x200 + n, and the flag looks the locator up by
 * index. */
#define LAYOUT_UNDU_LOCATOR_GROUP_BASE 0x200
#define LAYOUT_UNDU_BY_INDEX 0x8000

/* Byte offsets inside a unit / character peer object. */
#define LAYOUT_PEER_POSITION_OFFSET 16
#define LAYOUT_UNIT_PEER_ROTATION_OFFSET 32
#define LAYOUT_CHR_PEER_ROTATION_OFFSET 80

static int defaultLayout;

int x1_layoutManagerId;

/*
 * Copies the layout entry for unit_id into a Unit object: the peer's position
 * and yaw, then the px/py/pz/ry fields (ry in degrees).
 */
void x1_LAYOUT_mapID_setUnit(u8 *layout, int locator_group, int unit_id) {
    LayoutHeader *header;
    JavaField *field;
    u8 *peer;
    float *position;
    float *rotation;

    header = x1_UnduDataGetHeader(locator_group + LAYOUT_UNDU_LOCATOR_GROUP_BASE, unit_id + LAYOUT_UNDU_BY_INDEX);
    if (header == 0)
        return;

    field = x1_lookupClassField(x1_classJava_xeno_Unit, x1_loadConstString("peer", -1), 0);
    peer = *(u8 **)(layout + field->offset);
    position = (float *)(peer + LAYOUT_PEER_POSITION_OFFSET);
    rotation = (float *)(peer + LAYOUT_UNIT_PEER_ROTATION_OFFSET);
    position[0] = header->locator.x;
    position[1] = header->locator.y;
    position[2] = header->locator.z;
    rotation[1] = header->locator.w;

    field = x1_lookupClassField(x1_classJava_xeno_Unit, x1_loadConstString("px", -1), 0);
    *(float *)(layout + field->offset) = position[0];
    field = x1_lookupClassField(x1_classJava_xeno_Unit, x1_loadConstString("py", -1), 0);
    *(float *)(layout + field->offset) = position[1];
    field = x1_lookupClassField(x1_classJava_xeno_Unit, x1_loadConstString("pz", -1), 0);
    *(float *)(layout + field->offset) = position[2];
    field = x1_lookupClassField(x1_classJava_xeno_Unit, x1_loadConstString("ry", -1), 0);
    *(float *)(layout + field->offset) = rotation[1] / 3.1415927f * 180.0f;
}

/*
 * Copies the layout entry for unit_id into a Chr object: the peer's position
 * and yaw (also set at peer+2532), then the px/py/pz/ry fields (ry in degrees).
 * Sets flag 0x1000 in the peer at +1232.
 */
void x1_LAYOUT_mapID_setChr(u8 *layout, int locator_group, int unit_id) {
    LayoutHeader *header;
    JavaField *field;
    u8 *peer;
    float *position;
    float *rotation;
    float angle;

    header = x1_UnduDataGetHeader(locator_group + LAYOUT_UNDU_LOCATOR_GROUP_BASE, unit_id + LAYOUT_UNDU_BY_INDEX);
    if (header == 0)
        return;

    field = x1_lookupClassField(x1_classJava_xeno_Chr, x1_loadConstString("peer", -1), 0);
    peer = *(u8 **)(layout + field->offset);
    position = (float *)(peer + LAYOUT_PEER_POSITION_OFFSET);
    rotation = (float *)(peer + LAYOUT_CHR_PEER_ROTATION_OFFSET);
    position[0] = header->locator.x;
    *(u16 *)(peer + 1232) |= 0x1000;
    position[1] = header->locator.y;
    position[2] = header->locator.z;
    angle = header->locator.w;
    rotation[1] = angle;
    *(float *)(peer + 2532) = angle;

    field = x1_lookupClassField(x1_classJava_xeno_Chr, x1_loadConstString("px", -1), 0);
    *(float *)(layout + field->offset) = position[0];
    field = x1_lookupClassField(x1_classJava_xeno_Chr, x1_loadConstString("py", -1), 0);
    *(float *)(layout + field->offset) = position[1];
    field = x1_lookupClassField(x1_classJava_xeno_Chr, x1_loadConstString("pz", -1), 0);
    *(float *)(layout + field->offset) = position[2];
    field = x1_lookupClassField(x1_classJava_xeno_Chr, x1_loadConstString("ry", -1), 0);
    *(float *)(layout + field->offset) = rotation[1] / 3.1415927f * 180.0f;
}

/*
 * Copies the layout entry for unit_id into an Effect object: the peer's position
 * and yaw when the peer exists, then the px/py/pz/ry fields (ry in degrees).
 */
void x1_LAYOUT_mapID_setEffect(u8 *layout, int locator_group, int unit_id) {
    LayoutHeader *header;
    JavaField *field;
    LayoutEffectPeer *peer;

    header = x1_UnduDataGetHeader(locator_group + LAYOUT_UNDU_LOCATOR_GROUP_BASE, unit_id + LAYOUT_UNDU_BY_INDEX);
    if (header == 0)
        return;

    field = x1_lookupClassField(x1_classJava_xeno_Effect, x1_loadConstString("peer", -1), 0);
    peer = *(LayoutEffectPeer **)(layout + field->offset);
    if (peer != 0) {
        peer->position[0] = header->locator.x;
        peer->position[1] = header->locator.y;
        peer->position[2] = header->locator.z;
        peer->rotation_y = header->locator.w;
    }

    field = x1_lookupClassField(x1_classJava_xeno_Effect, x1_loadConstString("px", -1), 0);
    *(float *)(layout + field->offset) = header->locator.x;
    field = x1_lookupClassField(x1_classJava_xeno_Effect, x1_loadConstString("py", -1), 0);
    *(float *)(layout + field->offset) = header->locator.y;
    field = x1_lookupClassField(x1_classJava_xeno_Effect, x1_loadConstString("pz", -1), 0);
    *(float *)(layout + field->offset) = header->locator.z;
    field = x1_lookupClassField(x1_classJava_xeno_Effect, x1_loadConstString("ry", -1), 0);
    *(float *)(layout + field->offset) = header->locator.w / 3.1415927f * 180.0f;
}

/*
 * Native for Layout.set(Object, int): applies the layout entry for unit_id to
 * the target when it is a Chr, Unit or Effect; other classes are ignored.
 */
void x1_Java_xeno_util_Layout_set__Ljava_lang_Object_I(JThread *thread, LayoutSetArgs *arguments) {
    int unit_id;
    LayoutMapIdObject *map;
    u8 *target;

    unit_id = arguments->unit_id;
    map = arguments->map;
    target = arguments->target;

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

/* Native for Layout.getManager(int): stores the id and returns the static defaultLayout object. */
void x1_Java_xeno_util_Layout_getManager__I(JThread *thread, int *id, void **result) {
    int *manager = &defaultLayout;

    *manager = (int)x1_classJava_xeno_util_Layout->classPointer;
    x1_layoutManagerId = *id;
    *result = manager;
}
