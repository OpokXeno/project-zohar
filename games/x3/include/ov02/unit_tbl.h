/* header_harvest: hand-maintained (X3 express integration; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_OV02_UNIT_TBL_H
#define INCLUDE_OV02_UNIT_TBL_H

/* The unit table types shared by the battle overlay (offsets measured with the compiler). */

#include "shared.h"
#include "main/sv_get_image_item.h"
#include "main/xenoActor.h"
#include "ov02/command_queue.h"
#include "ov02/unit_cmd_vanish.h"

/* BattleUnit.targetingFlags bits: a command of the unit is running; the unit's actors are hidden
 * (unitSetDrawFlagTree); the target pickers skip the unit. */
#define BATTLE_UNIT_COMMAND_ACTIVE 0x01
#define BATTLE_UNIT_HIDDEN 0x02
#define BATTLE_UNIT_UNTARGETABLE 0x8000

/* BattleUnit.children, the child actors. */
#define UNIT_CHILD_ACTOR_COUNT 4

/* BattleUnit.stepVectors. */
enum {
    BATTLE_UNIT_STEP_VELOCITY,     /* per frame */
    BATTLE_UNIT_STEP_ACCELERATION, /* cleared by unitSetupShortStep */
    BATTLE_UNIT_STEP_TARGET        /* destination */
};

typedef struct BattleUnit BattleUnit;
typedef struct BattleUnitCommand BattleUnitCommand;
struct CombatCommand;

/* The command queue item every handler of the unit command table receives. The port gives each meaning its own member
 * where the original kept one 32-bit word that held a pointer in some commands and a number in others: state and
 * combatCommand, code and codeUnit, wait and owner, faceTarget and faceFlags. The queue copies the whole item. */
struct BattleUnitCommand {
    int command; /* +0x0: the table index unitRunCommands dispatches on; the move dispatchers store the command they run
                  */
    int state;   /* +0x4: the motion code of unitCmdStartCode */
    struct CombatCommand *combatCommand; /* the record the slot commands read (unitCmdStartSlotCode and others) */
    int code;                            /* the key, id or motion code the command carries */
    BattleUnit *codeUnit;                /* the record's unit of unitCmdSlotMotionStep */
    int wait;                            /* the wait flag of the mode commands */
    BattleUnit *owner;                   /* compared with the object by unitCmdPlayVoice, the target of an item */
    BattleUnit *faceTarget;              /* the unit to face */
    int faceFlags;                       /* the packed kind and flag word of unitCmdSlotMotionStep */
    int poseIndex;                       /* the index unitPoseRamp takes (also the goal-key flag unit_cmd.c reads) */
};

/* Entries of BattleUnit.commandQueueStorage. */
#define BATTLE_UNIT_COMMAND_CAPACITY 32

/* A battle unit. It is also the slot of the unit side table (unit_side_table.c): the slot flags, the update and the draw
 * callback come first. */
struct BattleUnit {
    unsigned int slotFlags;              /* +0x00: BATTLE_SLOT_CLAIM and the skip bits (battle_slot.h) */
    s32 (*update)(BattleUnit *unit);     /* +0x04: unitTickCommandQueues (unitCreate) */
    void (*draw)(BattleUnit *unit);      /* +0x08: unitActorSetKey (unitCreate) */
    unsigned int targetingFlags;         /* +0x0C: BATTLE_UNIT_* */
    CommandQueue commandQueue;           /* +0x10: the command queue header */
    BattleUnitCommand commandQueueStorage[BATTLE_UNIT_COMMAND_CAPACITY]; /* the queue storage */
    struct BattleStats *stats;                          /* ov02/robo.h */
    struct XenoActor *motionActor;                      /* zero when the unit has no motion actor */
    struct XenoActor *children[UNIT_CHILD_ACTOR_COUNT]; /* the child actors */
    /* The short z move set up by unitSetupShortStep, indexed by BATTLE_UNIT_STEP_*. */
    AlignedVector4 stepVectors[3];
    struct FadeTask *fade; /* the running fade task, 0 when none runs */
};

void x3_unitInit(void);
int x3_unitLiveNumGet(int side);
int x3_unitCountCommandActive(int side);
s32 x3_unitPlNumGet(void);
s32 x3_unitEnNumGet(void);
int x3_unitTblRemove(BattleUnit *battleUnit);
int x3_unitTblSet(int side, BattleUnit *battleUnit);
BattleUnit *x3_unitTblEntryGet(int combinedUnitIndex);
int x3_unitTblGet(int side, BattleUnit ***sideUnitTable);

/* Child actors of a battle unit. */
#define UNIT_CHILD_COUNT 3

#endif
