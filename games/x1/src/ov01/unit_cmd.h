/*
 * TU-local declarations of ov01/tu002 (src/ov01/unit_cmd.c).
 */

#ifndef SRC_OV01_UNIT_CMD_H
#define SRC_OV01_UNIT_CMD_H

#include "shared.h"

/* calcUPGet's return type comes from its definer, ov01/tu004 calc.c. */
#include "ov01/calc.h"
/* BattleUnit (the unit record) lives in the owner header ov01/battle_init.h. */
#include "ov01/actor.h"
/* CmdEntry (the queued-command record) and unitCmdSet live in the owner header. */
#include "ov01/unit_cmd.h"

extern int x1_dataCidGet(int chara_id);

/* Defined in src/main/act_1.c on its own Actor spelling of the actor. */
extern void x1_ACT_dispose(Actor *x1_actor);

/* Its first parameter is already Actor-typed (src/main/act_2.c). */
extern void *x1_ACT_animGetData(Actor *x1_actor, unsigned int dataId);

/* Defined in a different translation unit (src/main/act_2.c);
 * its packed dataId argument matches ACT_animGetData's convention
 * (category << 8 | sub-id), the shape unitWpnMotSet builds before calling
 * it. */
extern void x1_ACT_setMotion(Actor *x1_actor, unsigned int dataId);

/* Defined in src/main/act_2.c on its own Actor spelling, declared the same
 * way in include/main/act_2.h; unitFaceMotSet tail-calls it
 * (j ACT_setMotion2 at 0x00a07270). */
extern void x1_ACT_setMotion2(Actor *x1_actor, int motionId, unsigned int flags);

/* Defined later in this TU; unitCmdAtkEnd, unitCmdDmg and unitCmdBtst call
 * it before its definition with a motion number. */
extern void x1_unitFaceMotSet(BattleUnit *unit, int motion);

/*
 * Bit 0x1000 of the motion actor's moveFlags (Actor.moveFlags, +0x6F0): the
 * move command has reached its target; the move handlers test it (see the
 * moveFlags member above).
 */
#define MOVE_FLAG_REACHED 0x1000


/*
 * unitCmdItem's worker: the item command (tecId the queued argument, target
 * the unit the item acts on, itmId the item, mode 3) applied to each target
 * that tgtFindNext hands out.
 */
extern void x1_unitCmdItemSub(BattleUnit *unit, TgtCmd *buf);

/* Defined in src/ov01/battle_init.c; unitCmdTgtSet's only other call into
 * that TU. */
extern void x1_cmdListCansel(BattleUnit *unit);

/* The three shorts after charaId are CalcUnitParam.weaponId[0..2]. */
extern void x1_sefSetupPlayer(short charaId, short, short, short);
extern void x1_sefSetupEnemy(short charaId);
/* Defined by ov01/tu005 data_unit_org_get.c: returns 0 or 1; charaId is the
 * dataUnitFileGet key. */
extern int x1_dataUnitFileLoad(BattleUnit *unit, int charaId);
extern void x1_dataSndSeRegLoad(BattleUnit *unit);

/* Defined in src/ov01/data_unit_org_get.c, declared there the
 * same way; unitCmdReadWait waits on the first and then calls the second. */
extern int x1_dataCdSync(void);
extern void x1_dataUnitFileLoad2Sub(BattleUnit *unit);

extern void x1_ACT_updateMotion(Actor *x1_actor);
extern float x1_UnduGet(float x, float z);

extern void x1_nmlModelSetTransparency(float transparency);
extern void x1_nmlModelSetToumei(int enabled);
extern void x1_nmlModelSetZwrite(int enabled);

extern void x1_unitCmdExec(BattleUnit *unit);
extern void x1_statEffProc(BattleUnit *unit);
/* Defined in src/ov01/battle_init.c; unitCmdBted calls it before the
 * declaration further down the .c file. */
extern void x1_statEffOff(BattleUnit *unit);
/* Defined in src/ov01/battle_init.c; unitCmdFadeIn calls it before the
 * declaration further down the .c file. */
extern void x1_statEffOn(BattleUnit *unit);

/*
 * Words of the battle work record (BattleWork, include/ov01/actor.h) that the
 * move and turn commands keep in its object transform (ObjectWorkTransform,
 * include/ov01/obj.h, work +0x90..+0x110) and that those headers do not name
 * for a unit yet. Each accessor names the word by its use here; they should
 * become named members of BattleWork.
 */
/* +0xB0: the turn destination, y the final yaw (unitCmdTurnSub). */
static inline Vector4 *unitWorkTurnDst(BattleWork *work) {
    return &work->transform.rotation;
}
/* +0xD0 and +0xD8: the path length unitCmdVASet stores twice; unitCmdJump
 * compares them for its arrival check (the transform's velocity x and z). */
static inline float *unitWorkPathLengthA(BattleWork *work) {
    return &work->transform.velocity.x;
}
static inline float *unitWorkPathLengthB(BattleWork *work) {
    return &work->transform.velocity.z;
}
/* +0xD4: unitCmdMoveChaJump2's hop length, the command distance over three
 * (the transform's velocity y). */
static inline float *unitWorkHopLength(BattleWork *work) {
    return &work->transform.velocity.y;
}
/* +0xE0: the turn target, x and z the point to face and y the yaw step
 * (unitCmdTurn, unitCmdTurnSubInit, unitCmdTurnSub). */
static inline Vector4 *unitWorkTurnTarget(BattleWork *work) {
    return &work->transform.acceleration;
}
/* +0xF0: three floats unitCmdRun and unitCmdJump save cmdTarget's y and z in
 * around a stand or attack phase. */
static inline float *unitWorkSavedTarget(BattleWork *work) {
    return &work->transform.target.x;
}
/* +0x100: the interpolation request unitSetInterp sets and unitMotSetEx hands
 * to the motion as flag 1 and clears. */
static inline int *unitWorkInterp(BattleWork *work) {
    return (int *)&work->transform.unmodeled_70[0];
}

/* The command handlers of unitCmdTbl and their helpers, defined in this TU. */
int x1_unitCmdTurn(BattleUnit *unit);
int x1_unitCmdTurnSub(BattleUnit *unit, int mode);
int x1_unitCmdRec(BattleUnit *unit);
int x1_unitCmdStat(BattleUnit *unit);
int x1_unitCmdMoveChaNorm(BattleUnit *unit);
int x1_unitCmdMoveChaRun(BattleUnit *unit);
int x1_unitCmdMoveChaJump(BattleUnit *unit);
int x1_unitCmdMoveChaHover(BattleUnit *unit);
int x1_unitCmdMoveChaWarp(BattleUnit *unit);
int x1_unitCmdMoveChaJump2(BattleUnit *unit);
int x1_unitCmdMoveChaHover2(BattleUnit *unit);
int x1_unitCmdMoveChaFloat(BattleUnit *unit);
int x1_unitCmdMoveChaHover3(BattleUnit *unit);
int x1_unitCmdMovePosNorm(BattleUnit *unit);
int x1_unitCmdMovePosRun(BattleUnit *unit);
int x1_unitCmdMovePosJump(BattleUnit *unit);
int x1_unitCmdMovePosHover(BattleUnit *unit);
int x1_unitCmdMovePosWarp(BattleUnit *unit);
int x1_unitCmdMovePosHover2(BattleUnit *unit);
int x1_unitCmdMovePosFloat(BattleUnit *unit);
int x1_unitCmdMovePosHover3(BattleUnit *unit);

/* UnitWork.flags (include/ov01/battle_init.h) bit that suppresses status-effect ticks for the unit. */
#define UNIT_WORK_STATUS_BLOCKED 0x100u
extern void x1_unitClipSet(BattleUnit *unit);

/*
 * obj.c (src/ov01/obj.c, ov01/tu001) owns the unit's ObjectCommandQueue and
 * its accessors: objCmdTailGet and objCmdPtrGet return
 * &queue->entries[queue->readIndex] and [writeIndex], objCmdNext advances the
 * queue. This TU's unitCmdTailGet/unitCmdPtrGet/unitCmdNext are plain
 * forwarders to them. The queue entries are CmdEntry records.
 */
extern CmdEntry *x1_objCmdTailGet(ObjectTask *task);
extern CmdEntry *x1_objCmdPtrGet(ObjectTask *task);
extern int x1_objCmdNext(ObjectTask *task);
extern CmdEntry *x1_objCmdPush(ObjectTask *task);

extern int x1_unitCmdStand(BattleUnit *unit);

/*
 * unitCmdMove's own siblings; forward-declared for the
 * calls unitCmdMove makes before their definitions appear later in the file.
 */
extern float x1_unitCmdDirSet(BattleUnit *unit);
extern void x1_unitCmdDstSet(BattleUnit *unit, int, int);
extern void x1_unitCmdVASet(BattleUnit *unit, int, int);
extern int x1_unitCmdJump(BattleUnit *unit, int, int, int);
extern int x1_unitCmdHover(BattleUnit *unit, int, int);
extern int x1_unitCmdFloat(BattleUnit *unit, int, int);
extern int x1_unitCmdWarp(BattleUnit *unit, int, int);
extern int x1_unitCmdMoveNext(BattleUnit *unit, int);

/*
 * unitCmdMoveChaRun/unitCmdMovePosRun's own sibling;
 * forward-declared for the calls they make to it before its definition
 * appears later in the file.
 */
extern int x1_unitCmdRun(BattleUnit *unit, int, int);

/*
 * unitCmdWarp's own siblings, defined later in this TU; forward-declared for
 * the calls it makes before their definitions appear in the file.
 */
extern int x1_unitTelIn(BattleUnit *unit);
extern int x1_unitTelOut(BattleUnit *unit);
extern void x1_unitMotStandSet(BattleUnit *unit);

/* Defined in src/ov01/data_unit_org_get.c; unitCmdDstSet reads the x and z
 * of the position it returns. */
extern Vector4 *x1_dataPosTblGet(int index);

/* unitCmdDstSet's own sibling; forward-declared for the
 * call it makes before its own definition appears later in the file. */
extern float x1_unitColiGet(BattleUnit *unit, BattleUnit *targetUnit);

/*
 * dataMtdRead/dataDefWpnGet are defined in src/ov01/battle_init.c (ov01/tu003)
 * on its own BattleUnit *; unitMtdProc is this TU's own caller.
 * transWepIn/transWepOut are declared by include/ov01/battle_init.h.
 */
extern int x1_dataMtdRead(BattleUnit *unit, int trigger);
extern int x1_dataDefWpnGet(BattleUnit *unit);

/*
 * The action request unitCmdAtk and unitCmdEther build and hand to
 * unitCmdAtkSub, which forwards it to unitJobTypeAtk: the rules' own command
 * record (TgtCmd, include/ov01/calc.h), tecId the technique dataTecGet
 * resolves, mode 1 for an attack and 2 for an ether.
 */
typedef TgtCmd UnitActRequest;


/* Defined in src/ov01/data_unit_org_get.c (ov01/tu005); the TU-local view
 * here only needs the pointer, whose bytes unitCmdAtk reads as unsigned
 * shorts. */
extern void *x1_dataSpecDataGet(int cid, int specialId);

extern void x1_unitCmdAtkSub(BattleUnit *unit, UnitActRequest *request);

/* Defined in src/main/sef.c, src/ov01/snd.c and src/ov01/obj.c. */
extern void x1_sefReleaseID(int effectId);
extern void x1_sefDeleteEffect2(SchedulerState *scheduler);
extern void x1_sefDeleteEffectWait(int characterId);
extern int x1_sndSeRegRemove(int id);
extern void x1_objRemove(ObjectTask *task);

/* Defined in src/ov01/data_unit_org_get.c (ov01/tu005). */
extern void x1_dataUnitInitSet(BattleUnit *unit, int charaId);


/* Defined in src/ov01/data_unit_org_get.c (ov01/tu005) as a WpnRecord
 * pointer; this TU reads only the byte at its +0x10. */
extern unsigned char *x1_dataWpnGet(int index);

/*
 * dataTecGet's record (src/ov01/data_unit_org_get.c, opaque there) as far as
 * unitCmdAtkSub reads it: the signed job type at +4 picks one of
 * unitJobTypeAtk's eight job kinds ("** JobType err" otherwise).
 */
typedef struct TecJobView {
    unsigned char unmodeled_00[4];
    signed char jobType; /* +0x04 */
} TecJobView;

extern void x1_scenarioBatInit(void);
extern TecJobView *x1_dataTecGet(int tecId);
extern int x1_unitJobTypeAtk(BattleUnit *unit, UnitActRequest *request, TecJobView *tec);

/*
 * unitCmdExec dispatches the queued command's selector through this table of
 * command handlers (lui/lw %lo(unitCmdTbl) indexed by selector << 2, jalr,
 * 0x00a01dc8..0x00a01dd4); a zero return advances Actor.runFrameCounter.
 */
static int (*unitCmdTbl[49])(BattleUnit *unit);

/* Defined in src/ov01/debug_entry.c; it reads its second
 * argument as the command selector (daddu $22,$5 at 0x00a2e530). */
extern void x1_debugCmdPrint(BattleUnit *unit, int selector);

/* Defined in src/ov01/snd.c; unitCmdWake passes its own unit
 * as the first argument (daddu $4,$16,$0 at 0x00a06a54). */
extern void x1_sndSeTransPlay(BattleUnit *unit, int, int);

/* Defined later in this TU; unitCmdMot calls it before its definition. */
extern void x1_unitMtdProc(BattleUnit *unit);

/*
 * One row of unitCmdPosAdj's root-motion tables (adjTblPl at 0x00a3d050,
 * 0xA0 bytes = 8 rows; adjTblEn at 0x00a3d0f0, 0x348 bytes = 42 rows; both
 * end at a zero charaId): the row stride is 0x14 (addiu $16,$16,0x14 at
 * 0x00a0498c) and the four curve pointers at +4..+0x10 are the per-frame
 * float tables the data names <unit>F1/F5/B1/B5 (chaosF1, kosmosB5, ...),
 * picked by step motion 0xD, 0xF/0x11, 0x12 and 0x14/0x16.
 */
typedef struct UnitPosAdj {
    int charaId;   /* +0x00: compared with CalcUnitParam.charaId */
    float *front1; /* +0x04 */
    float *front5; /* +0x08 */
    float *back1;  /* +0x0C */
    float *back5;  /* +0x10 */
} UnitPosAdj;

extern UnitPosAdj x1_adjTblPl[];
extern UnitPosAdj x1_adjTblEn[];



/* Defined in src/ov01/snd.c (ov01/tu013), declared the same way by
 * src/ov01/battle_init.c and src/ov01/menu.c. */
extern int x1_sndSysSePlay(int soundId);

#endif /* SRC_OV01_UNIT_CMD_H */
