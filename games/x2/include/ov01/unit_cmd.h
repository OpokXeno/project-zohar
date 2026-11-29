#ifndef INCLUDE_OV01_UNIT_CMD_H
#define INCLUDE_OV01_UNIT_CMD_H

#include "shared.h"
#include "x2_sb_ref.h"
#include "ov01/obj_slot.h"
#include "ov01/obj.h"
#include "ov01/data_record_get.h"

/* Functions of src/ov01/unit_cmd.c that other files call. */

/* Bits of XenoActor.drawFlags (+0xBC): unbound (set before unitUnbind, cleared before unitBindSetup), hidden, and
 * the fade flag set while a fade runs. */
#define ACTOR_STATE_UNBOUND 0x1
#define ACTOR_STATE_HIDDEN 0x4
#define ACTOR_STATE_FADING 0x10000
/* Default progress step of a fade (per frame, unit_fade.c and mons_slot_fade.c). */
#define FADE_DEFAULT_STEP 0.1f

typedef struct ObjectTask ObjectTask;
void x2_unitInit(void);

struct BattleUnit;

struct DataEntry;
struct DataSlot;

/* Binds the unit's actors to the file buffers of its data slot (unitBind, the scene load steps). */
int x2_unitBindActors(struct BattleUnit *unit, struct DataSlot *slot);

/* Attaches a new child actor to the unit from the files of the model entry. */
int x2_unitAttachChild(struct BattleUnit *unit, struct DataEntry *entry, int index);

/* The unit object of OV01 (unit_cmd.c and the callers that reach it): its types and unit command prototypes. */

/* A unit has three child units (and three slot flags, one per child); the command table has 40 handlers. */
#define UNIT_CHILD_COUNT 3
#define UNIT_COMMAND_COUNT 40

/* Command-table indices (unitCommandTable in src/ov01/unit_cmd.c) that the unit move and mode handlers store as step
 * status. */
enum {
    UNIT_CMD_MODE_DISPATCH = 0x0A,
    UNIT_CMD_JUMP_EFFECT = 0x0B,      /* unitCmdEva: sets phase UNIT_CMD_MOVE_CHA_JUMP and effect 0xB */
    UNIT_CMD_HOVER_EFFECT = 0x0C,     /* unitCmdDef: sets phase UNIT_CMD_MOVE_CHA_HOVER and effect 0xC */
    UNIT_CMD_CODE_WAIT = 0x0E,        /* unitCmdMot */
    UNIT_CMD_MOVE_CHA = 0x10,         /* unitCmdMoveCha */
    UNIT_CMD_MOVE_POS = 0x11,         /* unitCmdMovePos */
    UNIT_CMD_PHASE_0E_WAIT = 0x12,    /* unitCmdPhase0EWait */
    UNIT_CMD_POSE_ARRIVE = 0x14,      /* unitCmdPoseArrive */
    UNIT_CMD_POSE_ARRIVE_WAIT = 0x15, /* unitCmdPoseArriveWait */
    UNIT_CMD_MOVE_CHA_RUN = 0x16,
    UNIT_CMD_MOVE_POS_JUMP = 0x17,
    UNIT_CMD_MOVE_CHA_JUMP = 0x18,  /* phase number 24 (jump), set with unitSetPhase */
    UNIT_CMD_MOVE_CHA_HOVER = 0x19, /* phase number 25 (hover), set with unitSetPhase */
    UNIT_CMD_MOVE_POS_HOVER = 0x1A,
    UNIT_CMD_MODE_RAMP = 0x1B,
    UNIT_CMD_MOVE_RATIO = 0x1C,
    UNIT_CMD_MOVE_RAMP = 0x1D,     /* unitCmdMoveRamp */
    UNIT_CMD_FINISH = 0x1E,        /* unitCmdFinish */
    UNIT_CMD_PHASE_2C_WAIT = 0x1F, /* unitCmdBted */
    UNIT_CMD_CLEAR_ACTIVE = 0x20,
    UNIT_CMD_PHASE_2B_WAIT = 0x21,
    UNIT_CMD_DEACTIVATE = 0x22,     /* unitCmdStat: clears UNIT_FLAG_ACTIVE */
    UNIT_CMD_TURN_AIM = 0x23,       /* unitCmdTurn */
    UNIT_CMD_STREAM_PLAY = 0x24,    /* unitCmdStreamPlay */
    UNIT_CMD_FINISH_REFRESH = 0x26, /* unitCmdFinishRefresh */
    UNIT_CMD_MODE_START = 0x27
};

typedef struct BattleUnit BattleUnit;

struct FadeTask;

typedef struct StatBlock StatBlock;

/* The unit of StatBlock.source, and the value to store for a unit. */
#define STAT_SOURCE(stats) ((BattleUnit *)x2_sb_deref((stats)->source))
#define STAT_SOURCE_OF(unit) x2_sb_ref(unit)

/* Unit keys (StatBlock.key): 1..10 party members, 11..15 the large units (DATA_UNIT_HEAP_LARGE from data_file_load.c),
 * 16..140 the other data ids; keys from UNIT_KEY_COUNT up are gattai codes. A range test subtracts the first key
 * and compares the unsigned difference with the count. */
#define UNIT_KEY_PARTY_FIRST 1
#define UNIT_KEY_PARTY_COUNT 10
#define UNIT_KEY_LARGE_FIRST 11
#define UNIT_KEY_LARGE_COUNT 5
#define UNIT_KEY_OTHER_FIRST 16
#define UNIT_KEY_COUNT 141

/*
 * The 0x108-byte battle block of a unit (its BattleUnit points at it through +0x144). The same
 * record fills the entry pools battleEntryPoolA and battleEntryPoolB and the slot table
 * battleSlotTable: calcPara2OrgSub copies hp and ep of a unit into its slot, calcCopyParaMake
 * copies a whole slot into a unit. Only the members the functions of this file touch are named.
 */
struct StatBlock {
    unsigned char unmodeled_00[0x2]; /* +0x00..+0x01 */
    /* +0x02: the HP cap, read unaligned (calcHp clamps HP to it; battleEntryLoad starts HP at it) */
    UnalignedS32 maxHp UNALIGNED_MEMBER;
    short maxEp;           /* +0x06: EP cap read by calcEp */
    short physAttack;      /* +0x08: physical attack, calcAtkPhy */
    short physDefence;     /* +0x0a: physical defence, calcDefPhy */
    short magAttack;       /* +0x0c: magic attack, calcAtkMag */
    short magDefence;      /* +0x0e: magic defence, calcDefMag */
    signed char hitRate;   /* +0x10: base of calcHitParaGet */
    signed char evadeRate; /* +0x11: base of calcEvadeRate */
    union {
        unsigned char counter12; /* bumped by calcSkillInit, capped at 15 */
        signed char valueBias;   /* the speed: the same byte as the bias calcWct subtracts from waitWeight */
    }; /* +0x12 */
    signed char expLevel; /* +0x13: the unit experience table entry (dataPlUnitInit); calcLvUp steps it up,
                             unitGrowthStep divides by 100 - expLevel */
    signed char state;    /* +0x14: at 4 or more the pose turn is damped */
    signed char
        subState; /* +0x15: the move kind the move dispatchers switch on; compared with 4 by unitSetPhase for phase 5 */
    signed char
        counterBoostChance;  /* +0x16: the counter Boost chance, a percent actLevelChanceRoll rolls, capped at 100 */
    signed char inflictBase; /* +0x17: chance base read by calcStatInflictRate; calcCopyParaMake fills it */
    signed char defaultHeightZone; /* +0x18: the unit's normal height zone, unitStateFlagGet's fallback code */
    unsigned char unmodeled_19[0x1A - 0x19]; /* +0x19 */
    short slidePercent;                      /* +0x1A: signed percent unitDefArea divides by 100 */
    unsigned short flags; /* +0x1C: the command handlers read the sequence bits 0x80 and 0x2000; low two bits pick the
                             modeGuard byte, bits 0x10, 0x20, 0x40, 0x800 and 0x4000 are tested */
    short sequenceIndex;  /* +0x1E: the low half of the effect key */
    signed char breakZones[4]; /* +0x20: the break zone sequence; nonzero for each live row calcHitRowGate walks */
    signed char attributeReaction[8];     /* +0x24: the reaction to each attribute bit, read by calcDmg's status loop */
    signed char attributeReactionRoll[8]; /* +0x2C: percent rolled for each attribute bit by calcDmg */
    signed char effectCode[4]; /* +0x34: four effect codes, zero when empty (calcSkillEquipOrg writes them) */
    union {
        /* +0x38: the status resistances of rows 1 and 2, one signed byte per status bit (calcStatResist) */
        signed char statResist[2][16];
        struct {
            unsigned char unmodeled_38[0x52 - 0x38];
            unsigned short altMask[5]; /* +0x52: only [3] and [4] (at 0x58 and 0x5A) are masks, used by
                                          calcStatProtectSet/Reset; [0] to [2] lie in the row 2 resistances */
        };
    };
    int hp;                                  /* +0x5C: HP (calcHp); calcPara2OrgSub copies it into the slot */
    short ep;                                /* +0x60: EP read by calcEp; calcPara2OrgSub copies it into the slot */
    union {
        short key; /* the unit's key: below 16 a party slot (calcTrg2PE's side split), 16 to 140 pool B; 0 marks a free
                      pool entry */
        unsigned short
            keyUnsigned; /* the same halfword as the unsigned value the data panels range-test (battle_init.c) */
    }; /* +0x62 */
    short waitWeight;       /* +0x64: the wait weight calcWct scales */
    short waitCounter;      /* +0x66: the wait counter, calcWct's value, lowered by calcWctDec */
    short unitValueSaved;   /* +0x68: the value unitValueReset saves */
    short posIndex;         /* +0x6A: the effectPosGet row of the unit */
    float facing;           /* +0x6C: the unit's facing angle, read by unitIsInFacingArc */
    signed char breakState; /* +0x70: the Break state: 0 normal, 1 Break, 2 Down, 3 Air */
    signed char stockCount; /* +0x71: the Stock count, 0..3 (unitLevelAdd), compared with a record's required level */
    unsigned char effectFlag72; /* +0x72: set to 4 by calcSkillInit */
    union {
        unsigned char dirty;   /* cleared by calcTurnEnd */
        signed char keysSpent; /* the same byte as the counter of keys the data panels spend (battle_init.c) */
    }; /* +0x73 */
    union {
        short pairFirst[3]; /* +0x74: first halfword of each pair (ShortPair.first), cleared by battleEntryActivate */
        unsigned short pairFirstUnsigned[3]; /* the same halfwords as the unsigned kinds unitBindActors range-tests */
    };
    unsigned short pairSecond[3]; /* +0x7A: the second halfword of each pair dataPlUnitInit loads next to pairFirst */
    short counterGauge;   /* +0x80: the counter gauge, percent 0..100 (unitPercentAdd), rolled by calcStatusHitRoll */
    short esEnergy;       /* +0x82: the E.S. energy, capped at esEnergyMax (unitCurrentAdd) */
    short esEnergyMax;    /* +0x84 */
    short equipId[4];     /* +0x86: four equipment ids, zero when empty (calcAccEquipOrg writes them) */
    short linkedSlots[2]; /* +0x8E: slots 11 to 15 only (battleSlotLinkedSlotSet); [0] is the slot calcCopyParaMake
                             reads, [1] the sub pilot id (0..0xA, configSubPilot) */
    unsigned short activeMask[4];   /* +0x92: one value per row; set bits are active statuses */
    unsigned char turnCount[4][16]; /* +0x9a: per row and status bit, turns left */
    signed char hitZoneKind[8]; /* +0xDA: the zone kinds hit this turn, unitEntryKindAdd's table, ANDed with breakZones
                                   by calcHitRowGate */
    signed char
        hitZoneMark[8]; /* +0xE2: the zones marked this turn, written by calcHitRowGate, read by unitEntriesAllMarked */
    int hitZoneCount;   /* +0xEC: the zones hit this turn, at most 8 */
    int comboMask;      /* +0xF0: status mask of the current combo (calcComboUpdate) */
    int comboHits;      /* +0xF4: hit count of the current combo, capped at 99 */
    int spawnArgC;      /* +0xF8: the spawn record's spawnArgC (scene_load.c), unitCreate arg 4 */
    int spawnArgD;      /* +0xFC: the spawn record's spawnArgD (scene_load.c), unitCreate arg 5 */
    int source;         /* +0x100: the unit whose effect sum monsGainSet adds; unitFaceTarget's target argument. The
                           block is part of the save image, made of 32-bit words: the unit is kept as its
                           reference number (x2_sb_ref.h, STAT_SOURCE below), where the original kept its address */
    short sourceAction; /* +0x104: the action index of source (unitJobTypeAtk) */
    short handle;       /* +0x106: passed to handleFree by unitCmdRelease */
};

/* The command queue item every handler of unitCommandTable receives (the queue copies its first 0x18 bytes; callers
 * build it as a 0x20-byte local). */
typedef struct Ov01Command {
    int command; /* +0x0: the table index unitRunCommands dispatches on; the move dispatchers store the command they run
                  */
    int state;   /* +0x4: zero until the one-shot start has run */
    union {
        struct {
            int code; /* +0x8: the key, id or motion code the command carries */
            union {
                int wait;          /* the wait flag of the mode commands */
                BattleUnit *owner; /* compared with the object by unitCmdPlayVoice */
            } arg;                 /* +0xC */
            BattleUnit *faceTarget; /* +0x10 */
        };
        /* The goal point of UNIT_CMD_TURN_AIM (cmdExecute): x, y, z in the words of code, arg and faceTarget in the
         * original. unitCmdDstSet reads x and z when poseIndex is set. */
        float point[3];
    };
    int poseIndex;          /* +0x14: the index unitPoseRamp takes (also the goal-key flag unit_cmd.c reads) */
    unsigned char unmodeled_18[0x8];
} Ov01Command;

/* BattleUnit.slotFlags bit set while the object's slot is in use (ObjSlot.flags in obj_slot.c). */
#define OV01_OBJECT_IN_USE 0x1

/* BattleUnit.flags bits: a unit that is defeated (the draws and the target pickers leave it out) and a unit in the
 * action stock. */
#define UNIT_FLAG_HIDDEN 0x2 /* set by unitSetBindFlags with ACTOR_STATE_HIDDEN on the unit's actors */
/* Set by unitCmdDeadSet when the unit is defeated; not the Down break state (StatBlock.breakState 2). */
#define UNIT_FLAG_DOWN 0x4
#define UNIT_FLAG_STOCKED 0x8
/* One of the enemy-side bits (unitEnCreate sets 0x60): the unit reports its hits and poses to the script
 * (unitScriptPairEventSend). */
#define UNIT_FLAG_SCRIPT_EVENTS 0x20
/* Set by attackHitsShow per attack: the unit's reaction to the hit is queued, and its hit panels are shown;
 * unitHitFlagsClear clears both. */
#define UNIT_FLAG_HIT_REACTED 0x100
#define UNIT_FLAG_HIT_PANELS 0x40000
/* Set by cmdExecute when it sends the unit to its target (UNIT_CMD_MOVE_CHA) or poses it in place
 * (UNIT_CMD_PHASE_0E_WAIT / UNIT_CMD_POSE_ARRIVE); the think end brings it back and clears UNIT_FLAGS_ACTION. */
#define UNIT_FLAG_MOVED_OUT 0x80
#define UNIT_FLAG_POSED_OUT 0x400
/* The flags the think end clears: UNIT_FLAG_MOVED_OUT, UNIT_FLAG_POSED_OUT, 0x800 and the phase flag 0x2000
 * (unitCmdSetPhase). */
#define UNIT_FLAGS_ACTION 0x2C80

struct BattleUnit {
    union {
        unsigned char unmodeled_00[4]; /* unit_tbl.c reads +0x8 as a doubleword through this name */
        u32 slotFlags; /* the slot word (OV01_OBJECT_IN_USE); menuStockObjDraw draws only units in use */
    }; /* +0x0 */
    void (*update)(BattleUnit *object); /* +0x4: unitUpdate (unitCreateSide) */
    void (*draw)(BattleUnit *object);   /* +0x8: unitDrawNone */
    u32 flags; /* +0xC: unitEnCreate ORs in 0x60 for an enemy-side unit, unitCreateSide clears it */
    struct DataLookup
        commandQueue;  /* +0x10: the command queue unitRunCommands walks; its flag word at +0x138 is the wait counter */
    intptr_t commandTarget; /* +0x13C: the command's target unit, kept as an integer as wide as a pointer like
                               CmdListBody.arg.target (cmd_exec.h); every reader casts it to BattleUnit * */
    int commandCode;   /* +0x140: the command's code */
    StatBlock *stats;  /* +0x144: the battle block (the unit command handlers' motion record is the same block) */
    unsigned char unmodeled_148[0x8];
    SlideBlock pose;        /* +0x150..+0x1D0: the unit pose, a slide block (obj.h) */
    struct XenoActor *unit; /* +0x1D0: the object's unit actor */
    unsigned char unmodeled_1d4[0x8];
    struct XenoActor *children[UNIT_CHILD_COUNT]; /* +0x1DC: the three child units */
    struct FadeTask *
        fade; /* +0x1E8: the running fade task, 0 when none runs; a fade keeps unitCmdRelease from releasing the unit */
};

/* Defined in unit_fade.c: the fade tasks of the unit; unitFadeOut is the sibling with the same unit argument. */
struct FadeTask *x2_unitFadeIn(BattleUnit *object);
struct FadeTask *x2_unitFadeTo(BattleUnit *object, int frames, int targetPercent);
struct FadeTask *x2_unitFadeOut(BattleUnit *object);

/* Unit creation and removal. */
BattleUnit *x2_unitPlCreate(int id);
BattleUnit *x2_unitEnCreate(int id);
void x2_unitRemove(BattleUnit *unit);

/* Unit state and command prototypes. */
void x2_unitUpdate(BattleUnit *object);
void x2_unitUnbind(BattleUnit *object);
int x2_unitCurrentPhase(BattleUnit *object);
void x2_unitSetPhase(BattleUnit *object, int phase);
void x2_unitSetTimedPhase(BattleUnit *object, int phase);
void x2_unitBindSetup(BattleUnit *object);
void x2_unitClearSnapshot(BattleUnit *object);
void x2_unitSetSelector(BattleUnit *object, int selector);
void x2_unitRefreshPhase(BattleUnit *object);
void x2_unitSetVectorZ(BattleUnit *object, float scaleZ);
int x2_unitIsDone(BattleUnit *object);
int x2_unitEffectKeyFree(BattleUnit *unit, int keyHigh, int keyLow);
void x2_unitLoadSnapshot(BattleUnit *object, int id);
void x2_unitSetAngleDegrees(BattleUnit *object, int degrees);
void x2_unitSetAngleRadians(BattleUnit *object, f32 angle);
int x2_unitGetAngleDegrees(BattleUnit *object);
void x2_unitFaceTarget(BattleUnit *object, int facesTarget, BattleUnit *target);
void x2_unitMoveKey(BattleUnit *object, int *keyHigh, int *keyLow);
void x2_unitCmdSet(BattleUnit *object, Ov01Command *command);
void x2_unitCmdClear(BattleUnit *object);
int x2_unitQueueIsEmpty(BattleUnit *object);

/* The unit pose, goal and move commands that other files call. */

void x2_objPosePublish(BattleUnit *object);
void x2_unitCmdVASet(BattleUnit *object, int mode, int unusedFlag);
int x2_unitCmdMoveCalc(BattleUnit *object);
int x2_objPoseHeadingUpdate(BattleUnit *object, int faceAway);
void x2_unitCmdMoveNext(BattleUnit *object, int action);
float x2_unitPoseRamp(int index, int reverse);
int x2_unitDeadSpecChk(BattleUnit *object);
void x2_unitCmdDstSet(BattleUnit *object, int cmdId, int mode);
void x2_unitSlotsClear(BattleUnit *object, int rowKey);
void x2_unitHitFlagsClear(BattleUnit *object);
int x2_unitCmdRun(BattleUnit *object, int cmdId, int flip);
/* The third argument is unused: unitCmdMoveChaJump and unitCmdMovePosJump pass the move flag as the sibling run and
 * hover calls do. */
int x2_unitCmdJump(BattleUnit *object, int phase, int unusedFlag);
int x2_unitCmdHover(BattleUnit *object, int cmdId, int flip);
float x2_unitDefArea(BattleUnit *object);
int x2_unitCmdDeadSet(BattleUnit *object);

/* Entries 34 to 38 of unitCommandTable. */
int x2_unitCmdStat(BattleUnit *object, Ov01Command *unusedStep);
int x2_unitCmdTurn(BattleUnit *object, Ov01Command *step);
int x2_unitCmdStreamPlay(BattleUnit *object, Ov01Command *unusedStep);
int x2_unitCmdRemove(BattleUnit *object, Ov01Command *unusedStep);
int x2_unitCmdFinishRefresh(BattleUnit *object, Ov01Command *unusedStep);

#endif /* INCLUDE_OV01_UNIT_CMD_H */
