#ifndef EVT_ITEM_PRIVATE_H
#define EVT_ITEM_PRIVATE_H

#include "shared.h"

/*
 * Only the window's first halfword is evidenced here: both callbacks compare it
 * against 2 to decide that the window has finished (lhu 0x0 at 0x002c662c in
 * taskItemGet), so the state word is named and the rest of the window is not
 * modelled.
 */
typedef struct ItemGetWindow {
    unsigned short state;
} ItemGetWindow;

typedef struct EventItemTask EventItemTask;

struct MapUnitRecord;

/*
 * The record of an item-get task, in a 0x80-byte slot of the task pool: the task header,
 * then the task's own members. CreateEvtItemGetTask fills `category` and `item_name` and
 * clears `window_created`. The callbacks build the window once and keep it in `window`.
 * taskItemGet selects the ItemBoxTbl row by `item_no` and copies its count, chance and money,
 * and runs the owner unit's itemget method when the window closes. The two words after
 * the header are only cleared.
 */
struct EventItemTask {
    XglTaskPrefix task;
    unsigned int zero_word_10;
    unsigned int zero_word_14;
    const char *item_name;
    struct MapUnitRecord *owner_unit;
    ItemGetWindow *window;
    signed char category;
    short item_no;
    signed char count;
    unsigned char chance;
    int money;
    signed char window_created;
};

_Static_assert(sizeof(EventItemTask) <= 0x80, "an item-get task fits a task slot");

extern void *x1_createItemGetWin(const char *message);
char *x1_dataEvtItmNameGet(int index);

#endif
