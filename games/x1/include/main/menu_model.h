#ifndef INCLUDE_MAIN_MENU_MODEL_H
#define INCLUDE_MAIN_MENU_MODEL_H

#include "shared.h"
#include "main/act_1.h"
#include "main/menu_1.h"
#include "main/xgl_light.h"

/*
 * The menu's model actors are canonical Actor records (include/main/act_1.h):
 * MenuModelDrawTypeSet configures the draw-type hook in the actor's menu control,
 * MenuModelAlphaDraw reads the draw progress, and the actor's inUseId gates ACT_dispose
 * in ActorAndResourceDispose, which clears it afterward. MenuModelUnitActorSet also
 * extracts its top nibble as a type selector.
 */

/* Weapons a menu model unit can hold (one per MenuModelUnitOpen loop pass). */
#define MENU_MODEL_WEAPON_COUNT 3

/* The tasks of the menu model scheduler (MenuModelInit), one record each. */
#define MENU_MODEL_TASK_COUNT 32

typedef struct MenuModelResourceAccess MenuModelResourceAccess;
typedef struct MenuModelSubWindowAccess MenuModelSubWindowAccess;
typedef struct MenuModelUnit MenuModelUnit;

/*
 * The record of one menu model task: a unit (a character, an A.G.W.S. or a monster with
 * its face) or one of a unit's weapons. The original kept the record in the task's own
 * 0x80-byte slot, after the scheduler links, and the unit and weapon tasks shared one
 * layout (CreateInit resets both). With 64-bit pointers the record no longer fits a slot,
 * so it lives in a table of menu_model.c and the slot holds the task links and a pointer
 * to it. Callers keep a MenuModelUnit pointer as the handle of a model.
 */
struct MenuModelUnit {
    XglTaskPrefix *task;     /* the scheduler slot that runs the record, null while it is free */
    unsigned char taskPhase; /* forced to -1 by MenuModelUnitBreak once its pending request is cancelled */
    unsigned char active;    /* set to 1 once the actor is open; UmnProcurator* return while it is zero */
    /* Cleared whenever the ext functions below are (re)installed. The installed function
     * keeps its own state in it (MenuAgwsModelMain of menu_agws_para_set.c). */
    unsigned char extFuncFlag;
    /* A unit: the unit record of the model (weapon ids and mount bytes for the weapon
     * motions, the character menu's parameters), null for a monster. */
    MenuUnitOrg *org;
    union {
        unsigned short modelId;  /* a unit: the unit or monster id, the character number for characters */
        unsigned short weaponId; /* a weapon: the weapon id after MenuRWeaponCheck */
    };
    unsigned short resourceId;
    unsigned char weaponIndex;    /* a weapon: its slot in the unit */
    unsigned char resourceLoaded; /* a weapon: its own motion pack was loaded and is played */
    short characterId;            /* a weapon: the mount byte of its slot, the arm it is attached to */
    Actor *x1_actor;  /* the model, passed to MenuModelDrawTypeSet */
    Actor *actor2;    /* a unit: the face model, disposed with mode 1 by MenuModelUnitDispose */
    MenuModelResourceAccess *resource;  /* the files of the model, disposed with mode 0 */
    MenuModelResourceAccess *resource2; /* the files of actor2, disposed with mode 1 */
    int skipWeaponRegionCleanup;
    MenuModelUnit *owner;                         /* a weapon: the unit that holds it */
    MenuModelUnit *weapon[MENU_MODEL_WEAPON_COUNT]; /* a unit: one record per weapon slot */
    void (*extFunc1)(MenuModelUnit *unit, void *context); /* MenuModelExtFuncSet's second argument */
    void *extFunc2;                                       /* MenuModelExtFuncSet's third argument */
    MenuModelUnit **result;              /* the caller's handle, cleared when the record ends */
    MenuModelSubWindowAccess *subWindow; /* tested by MenuModelSubWindowMain/Break */
};

void x1_MenuModelMemorySet(int state);
void x1_MenuModelMemoryInit(void *base, int size);
void x1_MenuModelMenuMotionLoad(void);
void x1_MenuModelMain(void);
void x1_MenuModelAllBreak(void);
void *x1_MenuModelInit(void *pool);

/* Functions and data used by other translation units. */
void x1_MenuModelUnitBreak(MenuModelUnit *unit);
/* Creates a unit task for modelId and requests its model. When result is not null, *result
 * receives the unit and is cleared when the unit ends. */
void x1_MenuModelCreate(MenuModelUnit **result, int modelId);
/* The main menu's model handles, MenuModelCreate's result slots (defined in window_tex_load.c,
 * cleared when the main menu opens). */
extern MenuModelUnit *x1_MenuModelOut[4];
MenuModelUnit *x1_MenuModelWeaponCreate(MenuModelUnit *unit, MenuModelUnit **result, int weaponIndex);
void x1_MenuModelExtFuncSet(MenuModelUnit *unit, void (*extFunc1)(MenuModelUnit *, void *), void *extFunc2);
void x1_MenuModelUnitOpen(MenuModelUnit *unit, int drawType);
void x1_MenuModelControl2(MenuModelUnit *unit, int preset);

#endif /* INCLUDE_MAIN_MENU_MODEL_H */
