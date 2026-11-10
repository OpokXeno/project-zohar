#ifndef INCLUDE_OV01_UNIT_CMD_H
#define INCLUDE_OV01_UNIT_CMD_H

#include "ov01/calc.h"

/*
 * The queued-command record unitCmdSet (src/ov01/unit_cmd.c) copies into the
 * unit's command queue, five of them per unit in the work record that
 * src/ov01/obj.c keeps (ObjectCommandEntry there, the same 0x14 bytes);
 * calc.c's calcTurnStart builds one too. The words are 32 bits wide because
 * the queue entries are: a word that names a unit (the target of TGTSET)
 * holds a unit reference from x1_unitRefGet, never an address.
 */
typedef struct CmdEntry CmdEntry;

struct CmdEntry {
    int selector; /* +0x00: the command, unitCmdTbl's index */
    union {
        int argument; /* +0x04: technique id, motion, position index */
        float x;      /* +0x04: a MOVEPOS command's raw x coordinate (unitCmdDstSet mode 2) */
    };
    int extra; /* +0x08: TGTSET's target as a unit reference, MOT's frame count */
    union {
        int itmId; /* +0x0C: unitCmdTgtSet copies it into TgtCmd.itmId */
        float z;   /* +0x0C: a MOVEPOS command's raw z coordinate */
    };
    int mode; /* +0x10: unitCmdTgtSet's TgtCmd.mode (3 = item) */
};

_Static_assert(sizeof(CmdEntry) == 0x14, "CmdEntry is a command queue entry");

/*
 * Unit references for 32-bit command words. Every unit unitCreate makes in a
 * battle gets a reference that stays valid until unitInit starts the next
 * battle, also after the unit is removed, as the original's task address did.
 * 0 is no unit.
 */
int x1_unitRefGet(BattleUnit *unit);
BattleUnit *x1_unitRefUnit(int ref);

/* Functions and data used by other translation units. */
void x1_unitCmdSet(BattleUnit *unit, CmdEntry *cmd);
void x1_unitCmdClear(BattleUnit *unit);
void x1_unitMotSet(BattleUnit *unit, int motion);
void x1_unitWpnMotSet(BattleUnit *unit, int weaponIndex, int animGroup, int motion);
void x1_unitInit(void);
int x1_unitTblGet(int side, BattleUnit ***table);
int x1_unitTblSet(int side, BattleUnit *unit);
BattleUnit *x1_unitPtrGet(int index);
CmdEntry *x1_unitCmdPtrGet(BattleUnit *unit);
CmdEntry *x1_unitCmdTailGet(BattleUnit *unit);
int x1_unitCmdNext(BattleUnit *unit);
void x1_unitCmdExec(BattleUnit *unit);
int x1_unitMotGet(BattleUnit *unit);
void x1_unitMotStandSet(BattleUnit *unit);
int x1_unitCmdDeadSet(BattleUnit *unit);
void x1_unitCmdAtkEnd(BattleUnit *unit);

/*
 * A unit's per-frame function, the scheduler callback of its object task
 * (objEntry, src/ov01/obj.c): unitPlFunc for the party, unitEnFunc for
 * enemies. The scheduler does not read the result.
 */
typedef int (*UnitTaskFunc)(XglTaskPrefix *task);

int x1_unitPlFunc(XglTaskPrefix *task);
int x1_unitEnFunc(XglTaskPrefix *task);
/* Creates a unit on side 0 (party) or 1 (enemies) from the placement record pl
 * (pl[0] character id, pl[1] position id). */
BattleUnit *x1_unitCreate(s16 *pl, int side, UnitTaskFunc func);
BattleUnit *x1_unitPlCreate(s16 *pl);
BattleUnit *x1_unitEnCreate(s16 *pl);

#endif /* INCLUDE_OV01_UNIT_CMD_H */
