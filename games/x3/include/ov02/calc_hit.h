/* header_harvest: hand-maintained (the battle session types shared by the hit calculation, the command, target and
 * action files). */
#ifndef INCLUDE_OV02_CALC_HIT_H
#define INCLUDE_OV02_CALC_HIT_H

#include "shared.h"
#include "ov02/robo.h"
#include "ov02/unit_tbl.h"

/* A command record (BattleCombatant.command). */
typedef struct CombatCommand {
    u8 unmodeled_00[4];
    u16 readyFlags; /* +0x04: not sure; tested by vpadMenuBuild and battleEntryEquip; ITEM_NOT_SELLABLE */
    union {         /* +0x06 */
        struct {
            u8 flags; /* +0x06: BATTLE_SLOT_* (ov02/battle_data_records.h) */
            s8 kind;  /* +0x07 */
        };
        u16 flagsHalfword; /* both bytes, read together by combatSessionCanChain */
    };
    union { /* +0x08 */
        struct {
            s8 handlerKind; /* +0x08: 0 and 1 take the two attack values, 2 is a slot action */
            s8 actionKind;  /* +0x09 */
        };
        struct {
            u8 unk_08;
            u8 classFlags; /* +0x09: bits 1, 2, 4 and 8; for an item ITEM_RESTORES_* */
        };
        u16 kindHalfword; /* both bytes, tested together by calcHitDmgItem */
    };
    u16 moveFlags; /* +0x0A */
    u8 element;    /* +0x0C */
    u8 power;      /* +0x0D */
    u8 unk_0E;     /* +0x0E: the high nibble plus one divides the result */
    s8 unk_0F;     /* +0x0F */
    s16 unk_10;    /* +0x10 */
    s8 baseCost;   /* +0x12 */
    u8 unk_13;
    s8 chance;                            /* +0x14 */
    s8 statRow;                           /* +0x15 */
    s32 statMask __attribute__((packed)); /* +0x16 */
    s16 eventId;                          /* +0x1A */
    s8 soundCode; /* +0x1C: 0x62 plays the default voice instead of a record (battleActorHandleCommand) */
    s8 code;      /* +0x1D: the command code passed to unitSetMotionPhase */
    u8 unk_1E;    /* +0x1E: the low nibble is a slot number, 0 for none */
    u8 unk_1F;
    union { /* +0x20 */
        s8 values[4];
        UnalignedU32 price __attribute__((packed)); /* a category 0 item (main/tu177 itemDataGet): its price */
    };
    union {             /* +0x24: read signed and unsigned */
        u16 actionMask; /* a category 0 item: the stats it raises (ITEM_RAISES_*, ov02/battle_data_records.h) */
        s16 statBits;
    };
    s16 templateId; /* +0x26 */
} CombatCommand;

/* A command of a unit: what thinkDispatch and the command list take and what the queues of ov02/mons_session keep. */
typedef struct BattleCommand {
    s32 kind;               /* the command kind, the dispatch index of the unit command it becomes */
    CombatCommand *command; /* its CombatCommand, resolved by thinkDispatch */
    s32 commandValue;       /* kind 15 keeps its number here instead of a record */
    s32 argument;           /* the entry number of the record */
    s32 targetIndex;        /* a unit index chosen by a target pick, -1 for none */
    BattleUnit *target;     /* the BattleUnit thinkDispatch resolves from targetIndex */
    s32 unk_10;
} BattleCommand;

/* The unit that acts and its command. */
typedef struct BattleCombatant {
    BattleUnit *unit;           /* +0x00 */
    s32 commandKind;            /* +0x04 */
    CombatCommand *command;     /* +0x08 */
    s32 commandId;              /* +0x0C */
    DoublewordVector4 position; /* +0x10 */
    float facing;               /* +0x20 */
    u8 unmodeled_24[0xC];
} BattleCombatant;

/* One target of the command and what the command does to it. */
typedef struct CombatTarget {
    BattleUnit *unit; /* +0x00 */
    s32 outcome;      /* +0x04 */
    s32 result;       /* +0x08 */
    s32 flags;        /* +0x0C: the state in the low byte, the pair flag in the next one */
    s32 kindWord;     /* +0x10: the kind in the low byte, flags above it */
    s32 accumulated;  /* +0x14 */
    s32 stepCount;    /* +0x18 */
    s32 unk_1C;       /* +0x1C */
    s32 altResult;    /* +0x20 */
    u8 unmodeled_24[0x30 - 0x24];
    DoublewordVector4 position; /* +0x30 */
    float facing;               /* +0x40 */
    u8 unmodeled_44[0xC];
} CombatTarget;

/* The session at gBattleSessionState. */
typedef struct CombatSession {
    s32 phase; /* +0x000 */
    s32 count; /* +0x004 */
    u8 unmodeled_008[8];
    BattleCombatant attackers[8]; /* +0x010 */
    s32 targetCount;        /* +0x190 */
    u8 unmodeled_194[0xC];
    CombatTarget targets[8]; /* +0x1A0 */
    s32 total;               /* +0x420 */
    s32 hits;                /* +0x424 */
    s32 unk_428;             /* +0x428 */
    s32 unk_42C;             /* +0x42C */
} CombatSession;

void x3_battleEntryClearFlag2000(BattleUnit *unit);
void x3_battleRecordBlockClear(void);
CombatSession *x3_battleRecordBlockGet(void);
s32 x3_combatSessionTargetEvades(CombatSession *session);
s32 x3_combatSessionCanChain(CombatSession *session);
s32 x3_combatSessionCanCounter(CombatSession *session);
void x3_calcHit(BattleCombatant *attacker, CombatTarget *target);
void x3_calcHitItem(BattleCombatant *attacker, CombatTarget *target);
void x3_battleUnitSetValueByKind(BattleCombatant *attacker, CombatTarget *target);
s32 x3_calcHitRate(BattleCombatant *attacker, CombatTarget *target);
s32 x3_battleUnitPairFlagTest(BattleCombatant *attacker, CombatTarget *target);
void x3_calcHitDmg(BattleCombatant *attacker, CombatTarget *target);
void x3_calcHitDmgItem(BattleCombatant *attacker, CombatTarget *target);
void x3_battleUnitSetValueByKindSecondary(BattleCombatant *attacker, CombatTarget *target);
void x3_calcHitStateStep(BattleCombatant *attacker, CombatTarget *target);
s32 x3_calcAtk(BattleCombatant *attacker);
s32 x3_calcDef(BattleCombatant *attacker, CombatTarget *target);
s32 x3_calcDmg(BattleCombatant *attacker, CombatTarget *target);
s32 x3_calcTypeFlags(BattleCombatant *attacker, CombatTarget *target);
s8 x3_calcElementResist(BattleCombatant *attacker, CombatTarget *target);
s32 x3_flagsFirstSetBit(s32 bitField);
s32 x3_calcCritRoll(BattleCombatant *attacker, CombatTarget *target, s32 flags);
s32 x3_calcDrainAmount(BattleUnit *unit, s32 amount, s32 kind);
void x3_calcHpDmg(BattleCombatant *attacker, CombatTarget *target);
void x3_calcBoostGain(BattleCombatant *attacker, CombatTarget *target);
void x3_calcBreak(BattleUnit *unit, s32 amount);
s32 x3_unitIsBroken(BattleUnit *unit);
s32 x3_entryCostGet(BattleUnit *unit, CombatCommand *costEntry);
void x3_unitStatTurn(BattleUnit *unit);

/* Bits of the stat word (CombatCommand.statBits) that battleSlotApply applies, one per BattleStats field. */
#define SLOT_STAT_PHYS_ATTACK 0x10
#define SLOT_STAT_PHYS_DEFENCE 0x20
#define SLOT_STAT_HIT_RATE 0x40
#define SLOT_STAT_EVADE_RATE 0x80
#define SLOT_STAT_MAG_ATTACK 0x100
#define SLOT_STAT_MAG_DEFENCE 0x200
#define SLOT_STAT_AGILITY 0x400
#define SLOT_STAT_LUCK 0x800
#define SLOT_STAT_MAX_HP 0x1000
#define SLOT_STAT_MAX_EP 0x2000
#define SLOT_STAT_GAUGE_PERCENT 0x4000

#endif /* INCLUDE_OV02_CALC_HIT_H */
