#ifndef INCLUDE_OV01_MENU_H
#define INCLUDE_OV01_MENU_H

#include "ov01/obj_slot.h"
#include "ov01/obj.h"

/* Functions of src/ov01/menu.c that other files call. */

int x2_menuPanelRowAlloc(void);
int x2_menuPanelRowFree(int y);
void x2_menuStatPreObjCreate(void);
void x2_menuPanelRowsReset(void);

void x2_menuStockObjCreate(void);
void x2_menuStockDead(int slot);

/* Types and functions of src/ov01/menu.c that other files use. */

/*
 * The slide block of the menu cursor (+0x10..+0x8F of MenuCursor):
 * menuBoostObjCreate clears it with objStdInit, menuBoostObj steps
 * it with objHatoVec/objStdMove from the position towards the target.
 */
typedef union MenuCursorSlide {
    SlideBlock block;
    struct {
        float x; /* +0x00 */
        float y; /* +0x04 */
        float z; /* +0x08 */
        unsigned char unmodeled_0c[0x60 - 0x0C];
        float target_x; /* +0x60 */
        float target_y; /* +0x64 */
        float target_z; /* +0x68 */
    } pos;
} MenuCursorSlide;

/* A sliding menu object, an objSlotAlloc slot: the menu cursor (menuCursor),
 * the icon list (menuIconListObj) and the five path objects of pStockObj
 * (menu.c) and the stat records of menuStatRecords (menu.c) are built this way. From +0x94 on the fields depend
 * on the kind. */
typedef struct MenuObject MenuObject;

struct MenuObject {
    u32 slotFlags; /* +0x00: the slot flags (OV01_SLOT_*); decoFlagsSetAll hides the object with SKIP_DRAW */
    void (*update)(MenuObject *object); /* +0x04 */
    void (*draw)(MenuObject *object);   /* +0x08 */
    unsigned char unmodeled_0c[0x04];
    MenuCursorSlide slide; /* +0x10 */
    /* A one-member union: its stores are alias set 0, as in the original, where menuStatRecordsCreate stores
     * moving only after the unit pointer load; as a plain int, sched moves the store ahead of that load. */
    union {
        int moving; /* +0x90: 1 while the slide runs to the target */
    };
    union {
        struct {
            int visible; /* +0x94: menuBoostObjDraw draws the unit list when 1 */
        } cursor;
        struct {
            struct BattleUnit *unit; /* +0x94: the unit the record shows */
            float shown[3];          /* +0x98: the gauge values shown, eased towards the unit's by
                                      * menuStatObj */
        } stat;
        struct {
            int slot;  /* +0x94: its index in pStockObj (and actStockGet's table) */
            int index; /* +0x98: current point of stockPosTbl */
            int fade;  /* +0x9C: stepped by 4 up to 0x18 by menuStockObj */
            int shown; /* +0xA0 */
        } path;
    } kind;
};

typedef MenuObject MenuCursor;

extern MenuCursor *x2_menuCursor;
/* The icon list object (menuKeyGuideObjCreate). */
extern MenuObject *x2_menuIconListObj;
/* The stat records menuStatRecordsCreate made, one per slot of the unit table (0 for an empty slot). */
extern MenuObject *x2_menuStatRecords[4];

/* A path object of pStockObj. */
typedef MenuObject PathObject;
#define OBJ_PATH_COUNT 5
extern PathObject *x2_pStockObj[OBJ_PATH_COUNT];

/* The menu value panel object slotAlloc hands out. The two callbacks run each frame; slide.position is the screen
 * position; gauge holds the displayed value of each boost gauge (boostGaugeSelect index 0 and 1), slid toward its
 * target while counter is zero. */
struct MenuValuePanel;
typedef void (*MenuValuePanelCallback)(struct MenuValuePanel *panel);
struct MenuValuePanel {
    u32 slotFlags;                 /* +0x00 */
    MenuValuePanelCallback update; /* +0x04 */
    MenuValuePanelCallback draw;   /* +0x08 */
    unsigned char unmodeled_0c[0x4];
    SlideBlock slide; /* +0x10 */
    int counter;      /* +0x90 */
    float gauge[2];   /* +0x94 */
};
/* The value panel object menuBoostGaugeCreate makes. */
extern struct MenuValuePanel *x2_menuValuePanelObj;

/* Home position of the cursor, and the parked position menuBoostObjCreate and
 * menuBoostDispOff set. */
#define MENU_CURSOR_HOME_X 288.0f
#define MENU_CURSOR_HOME_Y 390.0f
#define MENU_CURSOR_PARKED_Y 454.0f

void x2_menuBoostObjCreate(void);

void x2_menuKeyGuideObjCreate(void);
void x2_menuBoostDispOff(void);

void x2_arrowRemove(void);

struct ArrowObject;
/* The arrow sprite object (arrowCreate makes it, arrowRemove releases it); 0 when none is shown. */
extern struct ArrowObject *x2_arrowObj;

struct BattleUnit;

/* Makes the object that shows amount at the unit (unit_cmd.c passes HP and EP magnitudes with their kind). */
void x2_objDmgNumCreate(struct BattleUnit *object, int amount, int kind, int sign);
/* Makes the arrow sprite at (x, y); the direction flag picks its texel order (arrowDraw). */
void x2_arrowCreate(int x, int y, int direction);
void x2_menuBoostDispOn(void);
void x2_menuStockStart(void);
void x2_menuStockNext(void);
void x2_menuStockBoost(void);
void x2_menuBoostGaugeCreate(void);
void x2_menuStatRecordsCreate(void);

#endif /* INCLUDE_OV01_MENU_H */
