#include "common.h"
#include <stddef.h>
#include "shared.h"
#include "main/pad.h"
#include "ov01/data_obj_table.h"
#include "ov01/obj_slot.h"
#include "ov01/obj.h"
#include "ov01/gr_matrix.h"
#include "ov01/unit_cmd.h"
#include "ov01/battle_init.h"
#include "ov01/calc.h"
#include "ov01/choice_menu.h"
#include "ov01/data_record_get.h"
#include "ov01/unit_tbl.h"
#include "ov01/gr_gp_init.h"
#include "ov01/data_box.h"
#include "ov01/menu_panel.h"
#include "ov01/menu_tex_state.h"
#include "ov01/scene.h"
#include "ov01/effect_pos.h"
#include "main/se_bank_load.h"
#include "ov01/menu_wep_sp_panel.h"
#include "ov01/menu_unit_panel_open.h"
#include "ov01/menu_icon_list.h"
#include "ov01/menu_combo_panel.h"
#include "main/sef.h"

/* Uninitialized storage of this file, in address order (only this file names these labels). */
static int keyBuff[8];
static int keyBuffIdx;
static int menuWepSpPanelCursor;
static int menuWepSpPanelRowCount;
static int menuTargetListCursor;
static int padMode;
static short padData;

#define VIRTUAL_PAD_BIT_COUNT 14

/* Bits of DataObject.flags. */
enum DataFlag { DATA_FLAG_MATCHED = 0x1, DATA_FLAG_HIDDEN = 0x2 };

extern unsigned short x2_padConvTbl[];

/* Global block curMove: the cursor fields (0xA4-0xAC) and the mode word (0xB4)
 * share it; the block is 0xBC bytes, cleared by dataStateReset. units[] holds the selected entries,
 * entry[] their value words (entry[index] is the cursor's current value). */
struct DataState {
    /* 0x00 */ void *units[8];
    /* 0x20 */ unsigned char unmodeled_20[4];
    /* 0x24 */ int entry[32];
    /* 0xA4 */ int count;
    /* 0xA8 */ int index;
    /* 0xAC */ int prev_index;
    /* 0xB0 */ int entryMode;
    /* 0xB4 */ int mode;
    /* 0xB8 */ int prev_mode;
};

extern struct DataState x2_curMove;
extern struct DataObject *x2_dataObject;
void *x2_objEnCurCreate(f32 x, f32 y, f32 z);
void x2_objDispCurSubEn(struct DataObject *obj, GrPacket *packet);

/* Virtual pad reset: pad mode and pad data, then the two counter pairs (prototype in battle_init.h). */
void x2_dataVPadReset(void) {
    x2_dataVPadModeSet(0);
    x2_keyBuffClear();
    x2_menuWepSpPanelReset();
}

/* Clears the counters; manInput passes unit, it is not used. */
void x2_keyBuffClearUnit(BattleUnit *unit) {
    x2_keyBuffClear();
}

/* Word view of DataObject.flags whose store is alias set 0 (the union spelling of the bit set). */
typedef union DataFlagsView {
    int value;
    unsigned int bits;
} DataFlagsView;

struct DataKeyEntry;
int x2_keyBuffSet(BattleUnit *unit, unsigned short key);
int x2_keyBuffChk(BattleUnit *unit, struct DataKeyEntry **found);
int x2_keyCmdApGet(BattleUnit *unit, int key);

int x2_keyCmdGet(BattleUnit *unit) {
    struct DataKeyEntry *found;
    unsigned short pressed;
    int key;

    if (unit->stats->keyUnsigned - 1U < 10U) {
        if (unit->stats->keysSpent > 0 && (unit->stats->stockCount == 0 || (unit->flags & 0x800))) {
            x2_keyBuffClear();
            return DATA_KEY_CANCEL;
        }
    } else if (unit->stats->keysSpent > 0) {
        x2_keyBuffClear();
        return DATA_KEY_CANCEL;
    }
    pressed = x2_dataPadRead(1);
    if (pressed == 0) {
        return 0;
    }
    if (pressed == PAD_CROSS) {
        x2_keyBuffClear();
        return DATA_KEY_CANCEL;
    }
    if (x2_keyBuffSet(unit, pressed) == 0) {
        return DATA_KEY_NONE;
    }
    key = x2_keyBuffChk(unit, &found);
    if (key == DATA_KEY_NONE) {
        if (keyBuffIdx > 0) {
            keyBuffIdx--;
        }
        return DATA_KEY_NONE;
    }
    if (x2_keyCmdChk(unit, key, x2_tgtUnitGet()) != 0) {
        if (keyBuffIdx > 0) {
            keyBuffIdx--;
        }
        return DATA_KEY_NONE;
    }
    if (!(unit->stats->keyUnsigned - 1U < 10U && key - 1U < 2U)) {
        unit->stats->keysSpent++;
    }
    x2_unitLevelAdd(unit, -x2_keyCmdApGet(unit, key));
    return key;
}

int x2_keyCmdChk(BattleUnit *unit, int key, void *tgt) {
    int keyEntry;
    int budget;

    if (unit->stats->keyUnsigned - 1U < 10U && key - 1U < 2U) {
        int pairEntry;
        int second;

        if (key == 1) {
            pairEntry = x2_tableKeyEntryGet(unit, 3, tgt);
            if (x2_battleEffectApplies(unit, pairEntry, tgt) != 0) {
                return 0;
            }
            pairEntry = x2_tableKeyEntryGet(unit, 4, tgt);
            return x2_battleEffectApplies(unit, pairEntry, tgt) == 0;
        }
        pairEntry = x2_tableKeyEntryGet(unit, 6, tgt);
        if (x2_battleEffectApplies(unit, pairEntry, tgt) != 0) {
            return 0;
        }
        pairEntry = x2_tableKeyEntryGet(unit, 5, tgt);
        return x2_battleEffectApplies(unit, pairEntry, tgt) == 0;
    }
    keyEntry = x2_tableKeyEntryGet(unit, key, tgt);
    if (keyEntry == 0) {
        return 2;
    }
    if (unit->stats->keyUnsigned - 1U < 10U) {
        budget = unit->stats->stockCount;
        if (budget < x2_keyCmdApGet(unit, key)) {
            return 1;
        }
    }
    if (x2_battleEffectApplies(unit, keyEntry, tgt) == 0) {
        return 1;
    }
    if (x2_calcStatGet(unit, 2, 0x200) != 0 && key - 1U < 10U) {
        return 1;
    }
    return 0;
}

/* One 12-byte entry of the key table at keyCmdTblCha: a zero used word ends the table. */
struct DataKeyEntry {
    unsigned short *keys;
    int value;
    int key;
};

extern struct DataKeyEntry x2_keyCmdTblCha[];

int x2_keyCmdApGet(BattleUnit *unit, int key) {
    int index;
    int keyValue = 0;
    struct DataKeyEntry *keyTable;

    if (key == 0 || key == DATA_KEY_NONE || key == DATA_KEY_CANCEL) {
        return 0;
    }
    if (key < 11 && unit->stats->keyUnsigned - 1U < 10U) {
        keyTable = x2_keyCmdTblCha;
        for (index = 0; keyTable[index].keys != 0; index++) {
            if (keyTable[index].key != key) {
                continue;
            }
            keyValue = keyTable[index].value;
            break;
        }
    }
    return keyValue;
}

/* Clears the counter pair keyBuffIdx / keyBuff. */
void x2_keyBuffClear(void) {
    keyBuffIdx = 0;
    keyBuff[0] = 0;
}

extern unsigned short x2_keyItemTblCha[];
extern unsigned short x2_keyItemTblAgws[];

/* Appends a key to the registry keyBuff when it is listed in the table chosen by table_select. */
int x2_keyBuffSet(BattleUnit *unit, unsigned short key) {
    int index;
    unsigned short *keyList;
    int registered;

    keyList = (unit->stats->keyUnsigned - 11U < 5U) ? x2_keyItemTblAgws : x2_keyItemTblCha;
    index = 0;
    while (keyList[index] != 0) {
        if (key == keyList[index]) {
            break;
        }
        index++;
    }
    if (keyList[index] == 0) {
        return 0;
    }
    registered = keyBuffIdx;
    if (registered < 8) {
        keyBuff[registered] = key;
        keyBuffIdx = registered + 1;
        return 1;
    }
    return 0;
}

extern struct DataKeyEntry x2_keyCmdTblAgws[];

/* Finds the key table entry whose key list equals the registry keyBuff; returns its key, 21 when none, 0 when the
 * registry is empty. */
int x2_keyBuffChk(BattleUnit *unit, struct DataKeyEntry **found) {
    struct DataKeyEntry *keyTable;
    unsigned short *entryKeys;
    int index;
    unsigned short keyCount;
    int matchedCount;

    if (keyBuffIdx == 0) {
        return 0;
    }
    if (unit->stats->keyUnsigned - 11U < 5U) {
        keyTable = x2_keyCmdTblAgws;
    } else {
        keyTable = x2_keyCmdTblCha;
    }
    for (index = 0; keyTable[index].keys != 0; index++) {
        entryKeys = keyTable[index].keys;
        keyCount = *entryKeys++;
        if (keyBuffIdx != keyCount) {
            continue;
        }
        for (matchedCount = 0; matchedCount < keyCount; matchedCount++) {
            if (keyBuff[matchedCount] != entryKeys[matchedCount]) {
                break;
            }
        }
        if (matchedCount == keyCount) {
            *found = &keyTable[index];
            return (*found)->key;
        }
    }
    return DATA_KEY_NONE;
}

void x2_dataVPadModeSet(int mode) {
    padMode = mode;
    padData = 0;
}

void x2_dataVPadSet(int virtualPad) {
    unsigned short result = 0;
    int shift = 0;
    const unsigned short *entry = x2_padConvTbl;
    virtualPad &= 0xFFFF;
    /* Original entry at 0x00A1D2A0 enters the body before testing the
     * loop count; keep the table pointer advance and 16-bit mask. */
    do {
        if ((virtualPad >> shift) & 1) {
            result |= *entry;
        }
        shift++;
        entry++;
    } while (shift < VIRTUAL_PAD_BIT_COUNT);
    padData = result;
}

unsigned short x2_dataPadRead(int port) {
    unsigned short value;

    value = 0;
    if (padMode == 0) {
        switch (port) {
        case 0: value = x2_PadData[0].directionHeld; break;
        case 1: value = x2_PadData[0].directionPressed; break;
        case 2: value = x2_PadData[0].directionRepeated; break;
        }
    } else {
        value = padData;
    }
    return value;
}

/* Clears the command panel cursor (menuWepSpPanelCursor) and its row count (menuWepSpPanelRowCount). */
void x2_menuWepSpPanelReset(void) {
    menuWepSpPanelCursor = 0;
    menuWepSpPanelRowCount = 0;
}

extern struct DataSlotRow x2_dataSlotRowsA[];
extern struct DataSlotRow x2_dataSlotRowsB[];

/* Row of table A when the unit's table_select is 1 to 10, else of table B. */
struct DataSlotRow *x2_dataSlotRowGet(BattleUnit *unit, int index) {
    if (unit->stats->keyUnsigned - 1U < 10U) {
        return &x2_dataSlotRowsA[index];
    }
    return &x2_dataSlotRowsB[index];
}

/* Pad-driven counter update of the slot rows; returns a slot key, 21 or 0. */
int x2_menuWepSpPanelUpdate(BattleUnit *unit) {
    int columnPad;
    int rowPad;
    struct DataSlotRow *slotRow;
    int slotKey;

    columnPad = x2_dataPadRead(1);
    rowPad = x2_dataPadRead(2);
    if ((columnPad & PAD_RIGHT) != 0) {
        x2_seVoiceStartDefault(SE_CURSOR_MOVE);
        if (menuWepSpPanelCursor <= 0) {
            menuWepSpPanelCursor += 1;
        } else {
            menuWepSpPanelCursor = 0;
        }
        menuWepSpPanelRowCount = 0;
    } else if (columnPad & PAD_LEFT) {
        x2_seVoiceStartDefault(SE_CURSOR_MOVE);
        if (menuWepSpPanelCursor > 0) {
            menuWepSpPanelCursor -= 1;
        } else {
            menuWepSpPanelCursor = 1;
        }
        menuWepSpPanelRowCount = 0;
    }
    slotRow = x2_dataSlotRowGet(unit, menuWepSpPanelCursor);
    if (rowPad & PAD_UP) {
        x2_seVoiceStartDefault(SE_CURSOR_MOVE);
        if (menuWepSpPanelRowCount > 0) {
            menuWepSpPanelRowCount -= 1;
        } else {
            menuWepSpPanelRowCount = slotRow->count - 1;
        }
    } else if (rowPad & PAD_DOWN) {
        x2_seVoiceStartDefault(SE_CURSOR_MOVE);
        if (menuWepSpPanelRowCount < slotRow->count - 1) {
            menuWepSpPanelRowCount += 1;
        } else {
            menuWepSpPanelRowCount = 0;
        }
    }
    if (!(columnPad & PAD_CIRCLE)) {
        return 0;
    }
    slotKey = slotRow->slot[menuWepSpPanelRowCount];
    if (x2_dataSlotKeyTest(unit, slotKey) == 0) {
        x2_seVoiceStartDefault(SE_REFUSE);
        return DATA_KEY_NONE;
    }
    x2_seVoiceStartDefault(SE_CONFIRM);
    return slotKey;
}

/* Key test of the slot menu: keys 11 to 19 each pick one check; key 11 always passes. */
int x2_dataSlotKeyTest(BattleUnit *unit, int key) {
    int scratch[28];
    int count;
    int i;

    switch (key) {
    case 12:
        count = 0;
        for (i = 1; i < 60; i++) {
            if (x2_slotCodeTest(unit, i) != 0) {
                count++;
            }
        }
        return count > 0;
    case 13:
        count = 0;
        for (i = 1; i < 41; i++) {
            if (x2_dataBoxChkCategory1(i) > 0) {
                UsableItemRecord *box = x2_usableItemRecordGet(i);
                if (box->flags & 0x4000) {
                    count++;
                }
            }
        }
        return count > 0;
    case 16:
        if (x2_battleMaskWordsUnmatched(unit, 0) > 0) {
            return 1;
        }
        break;
    case 17:
        if (x2_calcKeyBandRecords(unit, scratch) > 0) {
            return 1;
        }
        break;
    case 14:
        if (x2_calcKeyPairRecords(unit, scratch + 8) > 0) {
            return 1;
        }
        break;
    case 19:
        if (x2_slotFlagCollect(unit, scratch) > 0) {
            return 1;
        }
        break;
    case 11: return 1;
    case 18:
        if (x2_calcCfEventKeyTest(unit) != 0) {
            return 1;
        }
        break;
    case 15:
        if (x2_effectPosCountFree(unit) > 0) {
            if (x2_manWorkGet()->moveCmd == 0) {
                return 1;
            }
        }
        break;
    default: break;
    }
    return 0;
}

int x2_menuWepSpPanelCursorGet(void) {
    return menuWepSpPanelCursor;
}

int x2_menuWepSpPanelRowCountGet(void) {
    return menuWepSpPanelRowCount;
}

void x2_menuTargetListCursorReset(void) {
    menuTargetListCursor = 0;
}

int x2_menuTargetListUpdate(BattleUnit *unit) {
    int targets[8];
    int targetCount;
    int rowPad;

    x2_dataPadRead(1);
    rowPad = x2_dataPadRead(2);
    targetCount = x2_battleMaskWordsUnmatched(unit, targets);
    if (rowPad & PAD_UP) {
        x2_seVoiceStartDefault(SE_CURSOR_MOVE);
        if (menuTargetListCursor > 0) {
            menuTargetListCursor = menuTargetListCursor - 1;
        } else {
            menuTargetListCursor = targetCount - 1;
        }
    } else if (rowPad & PAD_DOWN) {
        x2_seVoiceStartDefault(SE_CURSOR_MOVE);
        if (menuTargetListCursor < targetCount - 1) {
            menuTargetListCursor = menuTargetListCursor + 1;
        } else {
            menuTargetListCursor = 0;
        }
    }
    return targets[menuTargetListCursor];
}

int x2_menuTargetListCursorGet(void) {
    return menuTargetListCursor;
}

/* Clears the DataState block and the object pointer. */
void x2_dataStateReset(void) {
    memset(&x2_curMove, 0, sizeof(x2_curMove));
    x2_dataObject = 0;
}

/* Creates the object at the origin and keeps it in dataObject. */
void x2_objEnCurCreateAtOrigin(void) {
    void *result;

    result = x2_objEnCurCreate(0.0f, 0.0f, 0.0f);
    x2_dataObject = result;
}

void *x2_objEnCurCreate(f32 x, f32 y, f32 z) {
    struct DataObject *obj;
    DataObjectPose *pose;

    obj = x2_dataObjAlloc();
    if (obj == 0) {
        return 0;
    }
    ((DataFlagsView *)&obj->flags)->bits = 0;
    x2_objCmdClear(&obj->lookup);
    obj->selectedIndex = 0;
    memset(&obj->id, 0, sizeof(*obj) - offsetof(struct DataObject, id));
    obj->update = x2_objCur;
    obj->draw = x2_objCurDraw;
    pose = &obj->pose;
    x2_objStdInit(&pose->block);
    pose->block.position.x = x;
    pose->block.position.y = y;
    pose->block.position.z = z;
    ((DataFlagsView *)&obj->flags)->bits |= DATA_FLAG_HIDDEN;
    return obj;
}

/* Frees the object and clears its pointer when present. */
void x2_objCurRemove(void) {
    if (x2_dataObject != 0) {
        x2_dataObjRelease(x2_dataObject);
        x2_dataObject = 0;
    }
}

/* One entry of the object's lookup block. kind 1 keeps an index, kinds 2 and 3 keep the object it names. */
struct DataLookupEntry {
    /* 0x00 */ int kind;
    /* 0x04 */ unsigned char unmodeled_04[4];
    /* 0x08 */ union {
        int index;
        BattleUnit *target;
    } ref;
};

void x2_dataObjGetPosition(BattleUnit *obj, Vector4 *out);

void x2_objCur(struct DataObject *obj) {
    struct DataLookupEntry *cur;
    struct DataLookup *lookup = &obj->lookup;
    SlideBlock *pos;
    int flags;
    BattleUnit *target;

    cur = x2_objCmdPtrGet(lookup);
    if (cur == 0) {
        return;
    }
    pos = &obj->pose.block;
    switch (cur->kind) {
    case 1:
        x2_objHatoVec(pos, 2);
        if (x2_objStdMove(pos) != 0) {
            obj->selectedIndex = cur->ref.index;
            obj->flags &= ~DATA_FLAG_MATCHED;
            x2_objCmdNext(lookup);
        }
        break;
    case 2:
    case 3:
        flags = obj->flags;
        target = cur->ref.target;
        if ((flags & DATA_FLAG_HIDDEN) == 0 && (target->flags & 0x20000) == 0) {
            x2_dataObjGetPosition(target, &obj->pose.block.position);
            flags = obj->flags;
        }
        obj->flags = flags & ~DATA_FLAG_MATCHED;
        break;
    case 0:
    default: x2_objCmdNext(&obj->lookup); break;
    }
}

/* Draw callback (+0x08) of objEnCurCreate: sends a GS packet unless the object is hidden (flag 0x2). */
void x2_objCurDraw(struct DataObject *obj) {
    GrPacket packet;

    if (!(obj->flags & DATA_FLAG_HIDDEN)) {
        x2_grGpInit(&packet);
        x2_menuTexFlush();
        x2_objDispCurSubEn(obj, &packet);
        x2_grPacketSend(&packet);
    }
}

/* Reads the position of the unit's actor. */
void x2_dataObjGetPosition(BattleUnit *obj, Vector4 *out) {
    Vector4 vec;
    f32 x;
    f32 y;
    f32 z;

    x2_sefActorMulLocalVector(obj->unit, 2, &vec, 1);
    x = vec.x;
    y = vec.y;
    z = vec.z;
    out->z = z;
    out->y = y;
    out->x = x;
}

void x2_objDispCurSubEn(struct DataObject *obj, GrPacket *packet) {
    int x;
    int y;
    int spriteStyle;

    if (x2_grBBCalc(&obj->pose.transform, &x, &y)) {
        x -= 23;
        y -= 38;
        spriteStyle = 72;
        if (obj->kind != 0) {
            spriteStyle = (obj->kind == 1) ? 164 : 118;
        }
        x2_dataObjSpriteTexState(packet);
        x2_grOpenSpr(packet);
        x2_menuStatSprite(packet, x, y, 46, 38, spriteStyle, 186);
        x2_grCloseSpr();
    }
}

/* Shows the target status (clearing the hidden flag first), then binds the unit panel and icon list
 * unless the target byte has bit 0x8 set. */
void x2_dataTargetShow(BattleUnit *unit, unsigned char *targetFlags) {
    x2_dataObject->flags &= ~DATA_FLAG_HIDDEN;
    x2_menuTgtStatusShow();
    if (unit == 0) {
        return;
    }
    if (targetFlags != 0 && (targetFlags[0] & 8)) {
        return;
    }
    x2_menuUnitPanelBind(unit);
    x2_menuComboPanelShow(unit);
    x2_menuIconListShow(unit);
}

void x2_curMove2Pos(struct DataObject *target, struct DataState *cursor);

void x2_dataTargetHide(void) {
    BattleUnit *unit;

    x2_dataObject->flags |= DATA_FLAG_HIDDEN;
    x2_curMove2Pos(x2_dataObject, &x2_curMove);
    x2_menuTgtStatusHide();
    x2_menuUnitPanelArmTimer();
    x2_menuComboPanelArmTick();
    unit = x2_tgtUnitGet();
    if ((unit == 0) || (unit->stats->hitZoneCount <= 0)) {
        x2_menuIconListClose();
    }
}

/* Clears the hidden flag 0x2. */
void x2_dataObjShow(void) {
    x2_dataObject->flags &= ~DATA_FLAG_HIDDEN;
}

/* Sets the hidden flag 0x2. */
void x2_dataObjHide(void) {
    x2_dataObject->flags |= DATA_FLAG_HIDDEN;
}

/* Sets flag 0x1 on the target when the lookup for key is nonzero. */
void x2_curCmdSet(struct DataObject *target, void *key) {
    x2_objCmdClear(&target->lookup);
    if (x2_dataLookupAppend(&target->lookup, key)->command != 0) {
        target->flags |= DATA_FLAG_MATCHED;
    }
}

void x2_curMove2Pos(struct DataObject *target, struct DataState *cursor) {
    DataObjectPose *pose;
    BattleUnit *unitEntry;
    /* The key is copied whole into a lookup item (the item is wider than in the original: the rest is zero). */
    union {
        struct DataLookupItem item;
        int words[8];
    } matchKey = {0};
    int entryValue;
    int *effectPos;

    pose = &target->pose;
    if (cursor->entryMode == 0) {
        unitEntry = cursor->units[cursor->index];
        entryValue = unitEntry->stats->posIndex;
        x2_dataObjGetPosition(unitEntry, &pose->block.goal);
        pose->transform.offset.y = 0;
    } else {
        entryValue = cursor->entry[cursor->index];
        effectPos = x2_effectPosGet(entryValue);
        pose->block.goal.x = (float)effectPos[0] / 100.0f;
        pose->block.goal.y = (float)effectPos[1] / 100.0f;
        pose->block.goal.z = (float)effectPos[2] / 100.0f;
        pose->transform.offset.y = 0;
    }
    if ((target->flags & DATA_FLAG_HIDDEN) != 0) {
        pose->block.position.x = pose->block.goal.x;
        pose->block.position.y = pose->block.goal.y;
        pose->block.position.z = pose->block.goal.z;
    }
    matchKey.words[0] = 1;
    matchKey.words[2] = entryValue;
    x2_curCmdSet(target, &matchKey);
}

/* Cursor move: next or prev pad bits step the index, wrapping at count, with
 * sound SE_CURSOR_MOVE; the target is re-applied when its entry changed. Returns the new index. */
int x2_curSel(struct DataObject *target, struct DataState *cursor, int next_mask, int prev_mask) {
    int forward_index;
    int backward_index;

    cursor->prev_index = cursor->index;
    if (x2_dataPadRead(1) & next_mask) {
        x2_seVoiceStartDefault(SE_CURSOR_MOVE);
        forward_index = cursor->index + 1;
        cursor->index = forward_index;
        if (forward_index >= cursor->count) {
            cursor->index = 0;
        }
    } else if (x2_dataPadRead(1) & prev_mask) {
        x2_seVoiceStartDefault(SE_CURSOR_MOVE);
        backward_index = cursor->index - 1;
        cursor->index = backward_index;
        if (backward_index < 0) {
            cursor->index = cursor->count - 1;
        }
    }
    if (target->selectedIndex != cursor->entry[cursor->index]) {
        x2_curMove2Pos(target, cursor);
    }
    return cursor->index;
}

/* Sets the mode word: values below 2 are stored as given, otherwise the
 * flags choose 0 or 1. */
void x2_curSelGrpSet(u32 value, int flags) {
    struct DataState *state = &x2_curMove;

    if (value < 2U) {
        state->mode = value;
        return;
    }
    if (!(flags & 4)) {
        if (flags & 1) {
            state->mode = 0U;
            return;
        }
        state->mode = 1U;
        return;
    }
    state->mode = 0U;
}

int x2_curSelGrpGet(void) {
    return x2_curMove.mode;
}

/* Pad test for curTgtProcInit: the first argument is the dataObject pointer the caller passes, unused here.
 * Pressing either mask bit flips curMove.mode between 0 and 1 and returns 1. */
int x2_curGrpSel(struct DataObject *obj, struct DataState *state, int next_mask, int toggle_mask) {
    int pad = x2_dataPadRead(1);

    if ((pad & next_mask) || (pad & toggle_mask)) {
        if (state->mode == 0) {
            state->mode = 1;
        } else {
            state->mode = 0;
        }
        return 1;
    }
    return 0;
}

int x2_curEnProcInit(BattleUnit **selected, int side) {
    struct DataState *state = &x2_curMove;
    void **entries;
    void **unitSlot;
    BattleUnit *entry;
    StatBlock *stats;
    int remaining;
    int unitCount;
    int found;

    state->index = 0;
    state->count = 0;
    /* The slots are walked as void *: the loads then reload after the units store, as in the original. */
    unitCount = x2_unitTblGet(side, (BattleUnit ***)&entries);
    if (unitCount > 0) {
        for (unitSlot = entries, remaining = unitCount; remaining != 0; remaining--, unitSlot++) {
            entry = *(BattleUnit **)unitSlot;
            if (entry == 0) {
                continue;
            }
            if ((entry->flags & 4) != 0) {
                continue;
            }
            stats = entry->stats;
            if ((stats->flags & 0x4000) != 0) {
                continue;
            }
            if (*selected == entry) {
                state->index = state->count;
            }
            state->units[state->count] = *unitSlot;
            state->entry[state->count] = ((BattleUnit *)*unitSlot)->stats->posIndex;
            state->count++;
        }
    }
    found = 0;
    if (state->count != 0) {
        state->prev_mode = 1;
        *selected = state->units[state->index];
        found = 1;
    }
    return found;
}

enum DataMatchKind { DATA_MATCH_VALUE = 2, DATA_MATCH_SLOT = 3 };

struct DataMatchKey {
    enum DataMatchKind kind;
    unsigned char unmodeled_04[4];
    /* The matched value: a unit pointer. Written through the union (alias set 0) so the store keeps its place. */
    union {
        void *pointer;
    } payload;
    unsigned char unmodeled_10[32]; /* the key is copied whole into a lookup item, so it is as large as one */
};

int x2_curEnProc(BattleUnit **out) {
    struct DataObject *target = x2_dataObject;
    struct DataMatchKey key = {0};
    int changed;
    BattleUnit *selected;
    int matched;
    int kind;

    x2_curMove.entryMode = 0;
    x2_curSel(target, &x2_curMove, PAD_RIGHT, PAD_LEFT);
    changed = x2_curMove.prev_index != x2_curMove.index;
    selected = x2_curMove.units[x2_curMove.index];
    matched = target->flags & DATA_FLAG_MATCHED;
    *out = selected;
    if (!matched) {
        key.kind = DATA_MATCH_VALUE;
        key.payload.pointer = selected;
        x2_curCmdSet(target, &key);
    }
    kind = x2_unitIsInFacingArc(x2_manWorkGet()->current, *out);
    if (kind != 1) {
        kind = 0;
    }
    target->kind = kind;
    return changed;
}

int x2_curPosProcInit(struct BattleUnit *obj) {
    struct DataObject *target = x2_dataObject;
    struct DataState *state = &x2_curMove;
    int *countSlot;
    int i;
    int result;

    state->index = 0;
    state->count = 0;
    countSlot = &state->count;
    for (i = 0; i < x2_effectPosGetCount(); i++) {
        if (x2_effectPosIsFree(obj, i)) {
            if (i == target->selectedIndex) {
                state->index = state->count;
            }
            state->entry[(*countSlot)++] = i;
        }
    }
    result = state->count != 0;
    target->kind = 2;
    return result;
}

/* Steps the cursor (next mask 0x2000, prev mask 0x8000), stores the selected entry in *out and returns
 * whether the index changed. The key block for curCmdSet holds 1 at word 0 and the entry at word 2;
 * the frame reserves 0x20 bytes for it. The unit manInput passes is not used. */
int x2_curPosProc(BattleUnit *unit, int *out) {
    struct DataObject *target = x2_dataObject;
    union {
        struct DataLookupItem item;
        int words[8];
    } matchKey = {0}; /* copied whole into a lookup item, which is wider than in the original */
    int changed;

    x2_curMove.entryMode = 1;
    x2_curSel(target, &x2_curMove, PAD_RIGHT, PAD_LEFT);
    changed = x2_curMove.prev_index != x2_curMove.index;
    *out = x2_curMove.entry[x2_curMove.index];
    if (!(target->flags & DATA_FLAG_MATCHED)) {
        matchKey.words[0] = 1;
        matchKey.words[2] = *out;
        x2_curCmdSet(target, &matchKey);
    }
    return changed;
}

/* Collects the units calcTgtUnitTbl returns that the mode selects (mode 0: metric below 16, mode 1:
 * metric 16 or more) into curMove.units and their levels into curMove.entry, then sets
 * curMove.index and *selected. Returns 1 when any unit was collected. */
int x2_curTgtProcInit(BattleUnit **selected, BattleUnit *target, int flags) {
    BattleUnit *units[12];
    struct DataState *state;
    struct DataObject *object;
    int collected;
    int mode;
    int unit_count;
    int i = 0;
    int result;
    int select;

    state = &x2_curMove;
    object = x2_dataObject;
    state->index = 0;
    if ((flags & 3) == 3) {
        x2_curGrpSel(object, state, PAD_UP, PAD_DOWN);
    }
    unit_count = x2_calcTgtUnitTbl(target, flags, units);
    collected = 0;
    if (unit_count > 0) {
        mode = state->mode;
        for (i = 0; i < unit_count; i++) {
            if ((state->mode == 0 && units[i]->stats->key < 16) || (state->mode == 1 && units[i]->stats->key >= 16)) {
                state->units[collected++] = units[i];
            }
        }
    }
    state->count = collected;
    for (i = 0; i < state->count; i++) {
        BattleUnit *unit = state->units[i];
        StatBlock *status = unit->stats;

        state->entry[i] = status->posIndex;
        if (state->prev_mode == state->mode) {
            if (*selected == unit) {
                state->index = i;
            }
        } else if (state->mode == 0 && target == unit) {
            state->index = i;
        }
    }
    result = 0;
    if (state->count != 0) {
        *selected = state->units[state->index];
        result = 1;
    }
    state->prev_mode = state->mode;
    if ((flags & 5) != 0) {
        object->kind = 2;
    } else {
        select = x2_unitIsInFacingArc(x2_manWorkGet()->current, *selected);
        if (select != 1) {
            select = 0;
        }
        object->kind = select;
    }
    return result;
}

int x2_curTgtProc(BattleUnit **out, int mode) {
    struct DataObject *target = x2_dataObject;
    struct DataState *state = &x2_curMove;
    struct DataMatchKey key = {0};
    int changed;
    BattleUnit *selectedValue;
    int flagged;
    int i;

    if (!(mode & 8)) {
        state->entryMode = 0;
        x2_curSel(target, state, PAD_RIGHT, PAD_LEFT);
        changed = state->prev_index != state->index;
        selectedValue = state->units[state->index];
        flagged = target->flags & DATA_FLAG_MATCHED;
        *out = selectedValue;
        if (!flagged) {
            key.kind = DATA_MATCH_VALUE;
            key.payload.pointer = selectedValue;
            x2_curCmdSet(target, &key);
        }
    } else {
        if (!(target->flags & DATA_FLAG_MATCHED)) {
            void **slot;

            for (i = 0; i < state->count; i++) {
                if (state->units[i] == target->id) {
                    if ((x2_ov01SceneFrameCount() & 3) == 0) {
                        i++;
                    }
                    break;
                }
            }
            if (i >= state->count) {
                i = 0;
            }
            slot = &state->units[i];
            key.kind = DATA_MATCH_SLOT;
            key.payload.pointer = *slot;
            x2_curCmdSet(target, &key);
            target->id = *slot;
        }
        changed = 0;
    }
    return changed;
}

void *x2_dataSelectedGet(unsigned char *target) {
    if (target[0] & 8) {
        return x2_dataObject->id;
    }
    return x2_curMove.units[x2_curMove.index];
}

void x2_dataDummySet(void) {}

/* Initialized overlay data of this file (the key lists, the key table, the pad and slot tables, curMove), in address
 * order. */
unsigned short x2_keyItemTblCha[] = {0x0080, 0x0010, 0x0020, 0x0000};

unsigned short x2_keyItemTblAgws[] = {0x0080, 0x0010, 0x0000, 0x0000};

unsigned short x2_keyComboSquare[] = {0x0001, 0x0080, 0x0000, 0x0000};

unsigned short x2_keyComboTriangle[] = {0x0001, 0x0010, 0x0000, 0x0000};

unsigned short x2_keyComboSquareSquare[] = {0x0002, 0x0080, 0x0080, 0x0000};

unsigned short x2_keyComboSquareTriangle[] = {0x0002, 0x0080, 0x0010, 0x0000};

unsigned short x2_keyComboTriangleTriangle[] = {0x0002, 0x0010, 0x0010, 0x0000};

unsigned short x2_keyComboTriangleSquare[] = {0x0002, 0x0010, 0x0080, 0x0000};

unsigned short x2_keyComboCircle[] = {0x0001, 0x0020, 0x0000, 0x0000};

unsigned short x2_keyComboCircleCircle[] = {0x0002, 0x0020, 0x0020, 0x0000};

unsigned short x2_keyComboCircleCircleCircle[] = {0x0003, 0x0020, 0x0020, 0x0020};

unsigned short x2_keyComboCircleCircleCircleCircle[] = {0x0004, 0x0020, 0x0020, 0x0020, 0x0020, 0x0000, 0x0000, 0x0000};

unsigned short x2_keyComboSquareSquareCircle[] = {0x0003, 0x0080, 0x0080, 0x0020};

unsigned short x2_keyComboSquareSquareCircleCircle[] = {0x0004, 0x0080, 0x0080, 0x0020, 0x0020, 0x0000, 0x0000, 0x0000};

unsigned short x2_keyComboSquareSquareCircleCircleCircle[] = {0x0005, 0x0080, 0x0080, 0x0020,
                                                           0x0020, 0x0020, 0x0000, 0x0000};

unsigned short x2_keyComboSquareTriangleCircle[] = {0x0003, 0x0080, 0x0010, 0x0020};

unsigned short x2_keyComboSquareTriangleCircleCircle[] = {0x0004, 0x0080, 0x0010, 0x0020, 0x0020, 0x0000, 0x0000, 0x0000};

unsigned short x2_keyComboSquareTriangleCircleCircleCircle[] = {0x0005, 0x0080, 0x0010, 0x0020,
                                                             0x0020, 0x0020, 0x0000, 0x0000};

unsigned short x2_keyComboTriangleTriangleCircle[] = {0x0003, 0x0010, 0x0010, 0x0020};

unsigned short x2_keyComboTriangleTriangleCircleCircle[] = {0x0004, 0x0010, 0x0010, 0x0020,
                                                         0x0020, 0x0000, 0x0000, 0x0000};

unsigned short x2_keyComboTriangleTriangleCircleCircleCircle[] = {0x0005, 0x0010, 0x0010, 0x0020,
                                                               0x0020, 0x0020, 0x0000, 0x0000};

unsigned short x2_keyComboTriangleSquareCircle[] = {0x0003, 0x0010, 0x0080, 0x0020};

unsigned short x2_keyComboTriangleSquareCircleCircle[] = {0x0004, 0x0010, 0x0080, 0x0020, 0x0020, 0x0000, 0x0000, 0x0000};

unsigned short x2_keyComboTriangleSquareCircleCircleCircle[] = {0x0005, 0x0010, 0x0080, 0x0020,
                                                             0x0020, 0x0020, 0x0000, 0x0000};

struct DataKeyEntry x2_keyCmdTblCha[23] = {{x2_keyComboTriangleSquareCircleCircleCircle, 1, 10},
                                        {x2_keyComboTriangleSquareCircleCircle, 1, 9},
                                        {x2_keyComboTriangleSquareCircle, 1, 8},
                                        {x2_keyComboTriangleTriangleCircleCircleCircle, 1, 10},
                                        {x2_keyComboTriangleTriangleCircleCircle, 1, 9},
                                        {x2_keyComboTriangleTriangleCircle, 1, 8},
                                        {x2_keyComboSquareTriangleCircleCircleCircle, 1, 10},
                                        {x2_keyComboSquareTriangleCircleCircle, 1, 9},
                                        {x2_keyComboSquareTriangleCircle, 1, 8},
                                        {x2_keyComboSquareSquareCircleCircleCircle, 1, 10},
                                        {x2_keyComboSquareSquareCircleCircle, 1, 9},
                                        {x2_keyComboSquareSquareCircle, 1, 8},
                                        {x2_keyComboCircleCircleCircleCircle, 1, 10},
                                        {x2_keyComboCircleCircleCircle, 1, 9},
                                        {x2_keyComboCircleCircle, 1, 8},
                                        {x2_keyComboSquareSquare, 0, 3},
                                        {x2_keyComboSquareTriangle, 0, 4},
                                        {x2_keyComboTriangleTriangle, 0, 5},
                                        {x2_keyComboTriangleSquare, 0, 6},
                                        {x2_keyComboCircle, 0, 7},
                                        {x2_keyComboSquare, 0, 1},
                                        {x2_keyComboTriangle, 0, 2},
                                        {0, 0, 0}};

struct DataKeyEntry x2_keyCmdTblAgws[3] = {{x2_keyComboSquare, 0, 1}, {x2_keyComboTriangle, 0, 2}, {0, 0, 0}};

unsigned short x2_padConvTbl[] = {0x1000, 0x4000, 0x8000, 0x2000, 0x0010, 0x0040, 0x0080, 0x0020,
                               0x0004, 0x0001, 0x0008, 0x0002, 0x0800, 0x0100, 0x0000, 0x0000};

struct DataSlotRow x2_dataSlotRowsA[2] = {{5, {0xB, 0xC, 0xD, 0xE, 0xF}}, {3, {0x10, 0x12, 0x13, 0x0, 0x0}}};

struct DataSlotRow x2_dataSlotRowsB[2] = {{4, {0xB, 0xC, 0x11, 0xF, 0x0}}, {2, {0x10, 0x12, 0x0, 0x0, 0x0}}};

struct DataState x2_curMove = {0};

struct DataObject *x2_dataObject = 0;
