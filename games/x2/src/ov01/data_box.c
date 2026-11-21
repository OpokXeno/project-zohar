#include "common.h"
#include "shared.h"
#include "ov01/data_box.h"
/* Category values as X1 names them. This overlay's dataBoxPtrGet answers only 1 to 4 (NULL for 0 and 10), so these
 * names are not confirmed here. */
#define ITEM_CATEGORY_ITEM 0
#define ITEM_CATEGORY_WEAPON 1
#define ITEM_CATEGORY_BULLET 2
#define ITEM_CATEGORY_ACCESSORY 3
#define ITEM_CATEGORY_EVENT 10 /* event items: names come from EvtItemTbl */
/* Each category keeps DATA_BOX_SLOTS quantities of at most DATA_BOX_QUANTITY_MAX. */
#define DATA_BOX_SLOTS 255
#define DATA_BOX_QUANTITY_MAX 99
/* The tables hold 256 quantities, ids 1 to 256 (the lists stop at 254 or 255). */
#define DATA_BOX_TABLE_SIZE 0x100

/* X1 box table names. This overlay's code reaches the tables through dataBoxPtrGet and uses none of these. */
extern u16 accBox[DATA_BOX_SLOTS];
extern u16 bltBox[DATA_BOX_SLOTS];
extern u16 evtBox[DATA_BOX_SLOTS];
extern u16 itmBox[DATA_BOX_SLOTS];
extern u16 wpnBox[DATA_BOX_SLOTS];
extern u16 x2_dataBoxQuantityTable1[DATA_BOX_TABLE_SIZE];
extern u16 x2_dataBoxQuantityTable2[DATA_BOX_TABLE_SIZE];
extern u16 x2_dataBoxQuantityTable3[DATA_BOX_TABLE_SIZE];
extern u16 x2_dataBoxQuantityTable4[DATA_BOX_TABLE_SIZE];

/* Zeroes the four quantity tables. ov01InitAll (ov01 choice_menu.c) calls it among its setup calls. */
void x2_dataBoxClearAll(void) {
    memset(x2_dataBoxQuantityTable1, 0, sizeof x2_dataBoxQuantityTable1);
    memset(x2_dataBoxQuantityTable2, 0, sizeof x2_dataBoxQuantityTable2);
    memset(x2_dataBoxQuantityTable3, 0, sizeof x2_dataBoxQuantityTable3);
    memset(x2_dataBoxQuantityTable4, 0, sizeof x2_dataBoxQuantityTable4);
}

/* Quantity table of a category: dataBoxQuantityTable1 for 1, dataBoxQuantityTable2 for 2, dataBoxQuantityTable3 for 3,
 * dataBoxQuantityTable4 for 4; NULL for any other value. */
u16 *x2_dataBoxPtrGet(int category) {
    switch (category) {
    case 1: return x2_dataBoxQuantityTable1;
    case 2: return x2_dataBoxQuantityTable2;
    case 3: return x2_dataBoxQuantityTable3;
    case 4: return x2_dataBoxQuantityTable4;
    }
    return 0;
}

extern int x2_slotRecordTable[0x100];

/* Id 0 (the lists scan from it) reached the halfword before the table, which in the original's memory was the
 * last quantity of the table before it; for category 1 that is the upper half of the last word of slotRecordTable. */
int x2_dataBoxChk(int category, int id) {
    if (id == 0) {
        switch (category) {
        case 1: return (unsigned short)((unsigned int)x2_slotRecordTable[0xFF] >> 16);
        case 2: return x2_dataBoxQuantityTable1[0xFF];
        case 3: return x2_dataBoxQuantityTable2[0xFF];
        case 4: return x2_dataBoxQuantityTable3[0xFF];
        }
    }
    return x2_dataBoxPtrGet(category)[id - 1];
}

int x2_dataBoxInc(int category, int id) {
    unsigned short *quantity;

    quantity = x2_dataBoxPtrGet(category) + id - 1;
    if (*quantity < DATA_BOX_QUANTITY_MAX) {
        *quantity += 1;
        return 1;
    }
    return 0;
}

int x2_dataBoxDec(int category, int id) {
    unsigned short *quantity;

    quantity = x2_dataBoxPtrGet(category) + id - 1;
    if (*quantity != 0) {
        *quantity -= 1;
        return 1;
    }
    return 0;
}

/* Per-category wrappers for categories 1 to 4: Chk, Inc and Dec act on the quantity of one id. The original tail-calls
 * each one and returns its value. calcItmEnableChk (ov01 calc.c) reads the value of dataBoxChkCategory1. */
int x2_dataBoxChkCategory1(int id) {
    return x2_dataBoxChk(1, id);
}

int x2_dataBoxIncCategory1(int id) {
    return x2_dataBoxInc(1, id);
}

int x2_dataBoxDecCategory1(int id) {
    return x2_dataBoxDec(1, id);
}

int x2_dataBoxChkCategory2(int id) {
    return x2_dataBoxChk(2, id);
}

int x2_dataBoxIncCategory2(int id) {
    return x2_dataBoxInc(2, id);
}

int x2_dataBoxDecCategory2(int id) {
    return x2_dataBoxDec(2, id);
}

int x2_dataBoxChkCategory3(int id) {
    return x2_dataBoxChk(3, id);
}

int x2_dataBoxIncCategory3(int id) {
    return x2_dataBoxInc(3, id);
}

int x2_dataBoxDecCategory3(int id) {
    return x2_dataBoxDec(3, id);
}

int x2_dataBoxChkCategory4(int id) {
    return x2_dataBoxChk(4, id);
}

int x2_dataBoxIncCategory4(int id) {
    return x2_dataBoxInc(4, id);
}

int x2_dataBoxDecCategory4(int id) {
    return x2_dataBoxDec(4, id);
}
