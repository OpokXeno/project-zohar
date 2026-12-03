#ifndef INCLUDE_OV01_BATTLE_INIT_H
#define INCLUDE_OV01_BATTLE_INIT_H

#include "shared.h"
#include "main/sef.h"

typedef struct Actor Actor;
typedef struct BattleUnit BattleUnit;
typedef struct BattleWork BattleWork;
struct CalcUnitParam;

/* Hides the actor: unit_cmd.c sets and clears it on the motion actor and tests it on the
 * work record (unitCmdSet, unitTelIn). main/act_1.h defines it for the field actor. */
#ifndef ACTOR_FLAG_HIDDEN
#define ACTOR_FLAG_HIDDEN 0x8
#endif

/* Bits of BattleWork.flags, the flags word of a unit's work record that every OV01 file reads. */
enum ActorFlag {
    /* unitCmdSet sets it when it queues a command whose selector is nonzero
     * (ori 0x2 at 0x00a01d5c); unitCmdFree clears it (and 0x00a01e08). */
    ACTOR_FLAG_CMD_PENDING = 0x2,
    /* The enemy-controlled bit: unitLoad picks sefSetupEnemy on it, and
     * unitActupdate recomputes the ground height only when it is set. */
    ACTOR_FLAG_ENEMY = 0x40,
    /* Set by unitCmdDead (0x00a0307c, 0x00a03270) and unitCmdEscape; unitLiveNumGet
     * skips it as not alive, unitCmdDeadSet refuses to set it again and unitCmdWake
     * clears it. calcDeadUnitNum counts it, calcBackLineChk skips it. */
    ACTOR_FLAG_DEAD = 0x80,
    /* unitCmdGuard sets it (ori 0x800 at 0x00a02764) and unitCmdDef tests it
     * to skip its follow-up motion 0x1C (andi at 0x00a02fac). */
    ACTOR_FLAG_GUARD = 0x800
};

/*
 * A battle unit: an object task of obj.c (ObjectTaskNode in ov01/obj.h) whose work slot
 * is the battle work record and which keeps its actors in the rest of the task slot.
 * The motion actor, the weapon actors (one per weapon slot, indexed `slot & 3`) and the
 * face actor are field actors made by ACT_create (Actor in main/act_1.h).
 */
struct BattleUnit {
    XglTaskPrefix task;      /* +0x00: the scheduler header (include/shared.h) */
    BattleWork *work;        /* +0x10: the unit's battle work record (ObjectTask.work) */
    Actor *x1_actor;         /* +0x14: the motion actor (ObjectTaskNode.owner) */
    ObjectTaskCallback exec; /* +0x18: objExec2's draw callback (ObjectTaskNode.exec) */
    Actor *weapon[4];        /* +0x1C: one actor per weapon slot (slot & 3) */
    Actor *subActor;         /* +0x2C: the face actor; unitRemoveActor disposes it first */
};

/*
 * The action record of an attack's playback: the acting unit, the action type (1
 * technique, 2 ether, 3 item), the technique id and the item id (type 3) or the weapon
 * slot (type 1). A runtime record: unit_cmd.c's unitJobTypeAtk and unitCmdItemSub build
 * it, with the same members (UnitJtaStep there).
 */
typedef struct ScenarioBatExec {
    BattleUnit *unit;
    int type;
    int tecId;
    int slotOrItemId;
} ScenarioBatExec;

/* The source record of scenarioSrcSet: the action and the number of destination records
 * it covers. */
typedef struct ScenarioStep {
    ScenarioBatExec exec;
    int stride;
} ScenarioStep;

/*
 * One destination record of an attack (UnitJtaDst in unit_cmd.c): the target, the
 * effect kind, the damage and hit words of calcHitDmg and the status changes the hit
 * makes. scenarioDstSet appends one, scenarioDstGet hands them out.
 */
typedef struct ScenarioDstEntry {
    BattleUnit *unit; /* the target */
    int kind;         /* the animation and effect kind (0xA: a miss) */
    int word08;       /* the damage; battleExec copies it into statUnit.hpBonus */
    int word0c;       /* the hit mode and side word */
    int ichigekiHit;  /* calcHitDmg's ichigekiHit */
    int hitIndex;     /* the hits played so far; zeroed after scenarioEffCall */
    int word18;       /* the status category the hit sets */
    int word1c;       /* the status bits the hit sets */
    int word20;       /* the status category the hit clears */
    int word24;       /* the status bits the hit clears */
} ScenarioDstEntry;

/*
 * The camera event request of camEventExec (ThinkCamEvent in cmd.c, the same members):
 * the event type, an argument for the camera script and the units involved.
 */
typedef struct CamEvent {
    int type;
    int param;
    BattleUnit *unit;
    BattleUnit *target;
} CamEvent;

/*
 * Show (transWepIn) or hide (transWepOut) the weapon actor in the unit's
 * slot `slot & 3` by installing its fade draw callback.
 */
void x1_transWepIn(BattleUnit *unit, int slot);

void x1_transWepOut(BattleUnit *unit, int slot);

/*
 * manWorkGet's return type. Only the two fields menuKeyGuideObjDraw (src/
 * ov01/menu.c, ov01/tu009) consumes are evidenced there: unitTask at +0x10
 * and controlPhase at +0xc. This TU's own code only takes the record's
 * address (data still asm-owned; original ELF symbol name).
 */
typedef struct ManWork {
    int tgtSelect;                 /* +0x0: picks pTgtUnit2 (values 6, 7, 9, 10, 11) or
                                    * pTgtUnit in tgtUnitAdrGet */
    int field04;                   /* +0x4: cleared by battleInit */
    int selection;                 /* +0x8 */
    int controlPhase;              /* +0xc */
    BattleUnit *unitTask;          /* +0x10 */
    unsigned char unmodeled_14[4]; /* original named span continues to +0x18 */
} ManWork;

/*
 * A unit's effect objects (CalcUnitParam.effectUnit and statEffUnits) are effect
 * schedulers of sef.c made by sefCreateEffect2: the name UnitWork is the effect
 * scheduler record. Its flags bit 0x100 suppresses the status effect ticks of the unit.
 */
#define UnitWork SchedulerState

ManWork *x1_manWorkGet(void);

/* The battle control of battle_init.c that the entry sequence (entry_first_init.c) runs. */
void x1_battleInit(void);
/* One frame of the battle: returns 0 once the battle is over. */
int x1_battleMain(void);
/* The end of the battle: returns 0 once its messages and poses are done. */
int x1_battleAfter(void);
/* The result of the battle: 1 win, 2 loss, 3 escape. */
int x1_battleRetCodeGet(void);
void x1_battleRetCodeSet(int retCode);
/* The battle's parameters, kept in the field loop's encounter record. */
int x1_monsSetNoGet(void);
void x1_monsSetNoSet(int monsSetNo);
int x1_mapNoGet(void);
void x1_mapNoSet(int mapNo);
int x1_thinkNoGet(void);
void x1_thinkNoSet(int no);

/* Functions used by other translation units (ov01/tu003, battle_init.c). */
int x1_unitCmdListSet(BattleUnit *unit, int *command);
int x1_keyCmdApGet(BattleUnit *unit, int command);
void x1_decoEffCall(BattleUnit *unit, int type);

/*
 * The battle's gain record (monsGain, 0x58 bytes): the totals of the defeated monsters and
 * the list of items they left, num of them. monsGainSet appends to the list without a bound
 * and the readers walk num entries: the entries from the ninth on lie on the words behind
 * grp and item in the original's data segment, which x1_monsGainWord gives.
 */
typedef struct MonsGain {
    int exp;     /* +0x00 */
    int tp;      /* +0x04 */
    int ep;      /* +0x08 */
    int sp;      /* +0x0C */
    int money;   /* +0x10 */
    int grp[8];  /* +0x14 */
    int item[8]; /* +0x34 */
    int num;     /* +0x54 */
} MonsGain;

/* The word index of grp[0] and item[0] in the record. */
#define MONS_GAIN_GRP_WORD 5
#define MONS_GAIN_ITEM_WORD 13

MonsGain *x1_monsGainPtrGet(void);
/* The word at index (4 bytes each) of the record, past its end as the original's layout
 * holds it: word 22 is escapeFlag. Beyond the words the port models it gives 0. */
int x1_monsGainWord(int index);

/* The encounter and event flag bytes of the game loop state (GameLoopState.encount). */
u8 x1_cfEncountGet(void);
u8 x1_cfEventGet(void);

#endif /* INCLUDE_OV01_BATTLE_INIT_H */
