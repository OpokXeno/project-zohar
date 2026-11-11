#include "common.h"
#include "shared.h"
#include "data.h"
#include "main/data.h"
#include "main/sdv.h"

extern u16 x1_accBox[DATA_BOX_SLOTS];
extern u16 x1_bltBox[DATA_BOX_SLOTS];
extern u16 x1_evtBox[DATA_BOX_SLOTS];
extern u16 x1_itmBox[DATA_BOX_SLOTS];
extern u16 x1_wpnBox[DATA_BOX_SLOTS];
/* Returns the quantity table of an item category, or 0 for an unknown category. */
u16 *x1_dataBoxPtrGet(int category) {
    switch (category) {
    case ITEM_CATEGORY_ITEM: return x1_itmBox;
    case ITEM_CATEGORY_WEAPON: return x1_wpnBox;
    case ITEM_CATEGORY_BULLET: return x1_bltBox;
    case ITEM_CATEGORY_ACCESSORY: return x1_accBox;
    case ITEM_CATEGORY_EVENT: return x1_evtBox;
    default: return 0;
    }
}

/*
 * The quantity cell of item `id` (1-based) of a category, or null when the category is unknown or the
 * id is outside 1 to DATA_BOX_SLOTS. The original indexed the table with whatever the caller (a
 * script, for the Runtime item natives) passed. The save block holds 256 cells per box and the game
 * uses 255, so a bad id would have changed the neighbouring box.
 */
static u16 *dataBoxCell(int category, int id) {
    u16 *box = x1_dataBoxPtrGet(category);

    if (box == 0 || id < 1 || id > DATA_BOX_SLOTS) {
        return 0;
    }
    return &box[id - 1];
}

/* Returns the quantity of item `id` (1-based) in the category's table, 0 for an item that does not exist. */
int x1_dataBoxChk(int category, int id) {
    u16 *quantity = dataBoxCell(category, id);

    return quantity != 0 ? *quantity : 0;
}

/* Adds one to the quantity of item `id` unless it is at DATA_BOX_QUANTITY_MAX; returns 1 when added. */
int x1_dataBoxInc(int category, int id) {
    u16 *quantity = dataBoxCell(category, id);

    if (quantity != 0 && *quantity < DATA_BOX_QUANTITY_MAX) {
        *quantity += 1;
        return 1;
    }
    return 0;
}

/* Removes one from the quantity of item `id` when it is nonzero; returns 1 when removed. */
int x1_dataBoxDec(int category, int id) {
    u16 *quantity = dataBoxCell(category, id);

    if (quantity != 0 && *quantity != 0) {
        *quantity -= 1;
        return 1;
    }
    return 0;
}

int x1_dataItmBoxChk(int id) {
    return x1_dataBoxChk(ITEM_CATEGORY_ITEM, id);
}

int x1_dataItmBoxInc(int id) {
    return x1_dataBoxInc(ITEM_CATEGORY_ITEM, id);
}

void x1_dataItmBoxDec(int id) {
    x1_dataBoxDec(ITEM_CATEGORY_ITEM, id);
}

int x1_dataWpnBoxChk(int weapon_id) {
    return x1_dataBoxChk(ITEM_CATEGORY_WEAPON, weapon_id);
}

void x1_dataWpnBoxInc(int weapon_id) {
    x1_dataBoxInc(ITEM_CATEGORY_WEAPON, weapon_id);
}

void x1_dataWpnBoxDec(int weapon_id) {
    x1_dataBoxDec(ITEM_CATEGORY_WEAPON, weapon_id);
}

int x1_dataBltBoxChk(int bullet_id) {
    return x1_dataBoxChk(ITEM_CATEGORY_BULLET, bullet_id);
}

void x1_dataBltBoxInc(int bullet_id) {
    x1_dataBoxInc(ITEM_CATEGORY_BULLET, bullet_id);
}

void x1_dataBltBoxDec(int bullet_id) {
    x1_dataBoxDec(ITEM_CATEGORY_BULLET, bullet_id);
}

int x1_dataAccBoxChk(int accessory_id) {
    return x1_dataBoxChk(ITEM_CATEGORY_ACCESSORY, accessory_id);
}

int x1_dataAccBoxInc(int accessory_id) {
    return x1_dataBoxInc(ITEM_CATEGORY_ACCESSORY, accessory_id);
}

void x1_dataAccBoxDec(int accessory_id) {
    x1_dataBoxDec(ITEM_CATEGORY_ACCESSORY, accessory_id);
}

int x1_dataEvtBoxChk(int event_id) {
    return x1_dataBoxChk(ITEM_CATEGORY_EVENT, event_id);
}

int x1_dataEvtBoxInc(int event_id) {
    return x1_dataBoxInc(ITEM_CATEGORY_EVENT, event_id);
}

void x1_dataEvtBoxDec(int event_id) {
    x1_dataBoxDec(ITEM_CATEGORY_EVENT, event_id);
}

int x1_dataMoneyBoxChk(void) {
    return x1_moneyBox;
}

/* Adds `amount` to the money box, clamping it to MONEY_BOX_MAX at the limit; returns 0 when the limit is reached. */
int x1_dataMoneyBoxInc(int amount) {
    x1_moneyBox += amount;
    if (x1_moneyBox >= MONEY_BOX_LIMIT) {
        x1_moneyBox = MONEY_BOX_MAX;
        return 0;
    }

    return 1;
}

/* Subtracts `amount` from the money box when it holds enough; returns 1 when done, 0 otherwise. */
int x1_dataMoneyBoxDec(int amount) {
    if (x1_moneyBox < amount) {
        return 0;
    }

    x1_moneyBox -= amount;
    return 1;
}
