/*
 * OV01 original TU 6: 0x00a1d348..0x00a22628 (136 functions)
 */
#include "common.h"
#include "ov01/actor.h"
#include "shared.h"
#include "ov01/calc.h"
#include "ov01/obj.h"
#include "cmd.h"

typedef union {
    unsigned char byteValue;
    short halfwordValue;
} CmdTecparaValue;

extern CmdTecparaValue *x1_cmdTecparaSub(CmdTecRecord *tecRecord, short category, short *valueType);

/* The TU-local statics are declared once in cmd.h; only pCamSetTop has no header copy. */
static short *pCamSetTop;
MessageTask *x1_pMsgObj = 0;

const char x1_cmdThinkProcessExecSubErrText[32] = "thinkProcessExecSub: err -> %d\n";
const char x1_cmdCamInitText[24] = "** camInit ** %X\n";
const char x1_cmdThinkInitText[24] = "** thinkInit ** %X\n";
const char x1_cmdThinkTurnStartText[32] = "** thinkTurnStart ** %X\n";
const char x1_cmdThinkTurnEndText[24] = "** thinkTurnEnd ** %X\n";
const char x1_cmdThinkAtkText[32] = "** think Atk (%d) ** %X\n";
const char x1_cmdThinkDmgText[32] = "** think Dmg (%d) ** %X\n";
const char x1_cmdRegErrText[16] = "** reg err %d\n";
extern const char x1_cmdGOSUBStackErrText[];
extern const char x1_cmdRETURNStackErrText[];
extern const char
    x1_cmdONGOErrText[]; /* "** ONGO err\n": cmdOngo (printf arg when the jump-table index is out of range) */
extern const char x1_cmdONGOSUBErrText[]; /* cmdOngosub printf arg when count < index (same check as cmdOngo) */
extern const char
    x1_cmdONGOSUBStackErrText[]; /* cmdOngosub printf arg when the return-address stack (ctx->returnDepth) is full */
extern const char x1_cmdRmath1ErrText[]; /* cmdRmath1 printf arg for an unrecognized opIndex */
extern const char x1_cmdRPUSHStackErrText[];
extern const char x1_cmdRPOPStackErrText[];
extern const char x1_cmdJpText2[];
extern const char x1_cmdJpText[];
extern const char x1_cmdRText[];
extern const char x1_cmdCOUNTERBOOSTCHRText[];
extern const char x1_cmdUnitNoErrText[];
extern const char
    x1_cmdCamCenterLengthErrText[]; /* "** camCenterLength err **\n": cmdCamCenterLength (printf arg when camMode < 0) */
extern float x1_MCamGetLengthActor(int selector);

void x1_thinkSysInit(void) {
    memset(processBuf, 0, sizeof(processBuf));
    memset(context, 0, sizeof(context));
}

void x1_thinkTopSet(int dataTop) {
    pDataTop = dataTop;
}

void x1_thinkContextSet(ThinkContext *context) {
    pContext = context;
}

int x1_thinkAdrGet(short offset) {
    /* The offset is rounded down to an even byte count before it is added. */
    return pDataTop + (unsigned int)offset / 2 * 2;
}

extern const char x1_cmdThinkProcessAddOverText[];

/*
 * thinkProcessAdd copies a new process record into the first free slot of
 * processBuf, clears its waitActive flag, and returns its slot number (1-16).
 * It returns 0 after printing an overflow message when every slot is in use.
 */
int x1_thinkProcessAdd(ThinkProcess *proc) {
    ThinkProcess *slot = processBuf;
    int i;

    for (i = 0; i < THINK_PROCESS_COUNT; i++) {
        if (slot->dataTop == 0) {
            proc->waitActive = 0;
            *slot = *proc;
            return i + 1;
        }
        slot++;
    }
    printf(x1_cmdThinkProcessAddOverText);
    return 0;
}

int x1_thinkProcessDel(int *slot) {
    if (*slot != 0) {
        *slot = 0;
        return 1;
    }
    return 0;
}

/*
 * thinkProcessChk returns whether AI process slot 1-16 (processBuf holds sixteen entries)
 * has a live entry
 * (dataTop nonzero); an out-of-range slot returns 0.
 */
int x1_thinkProcessChk(int slot) {
    ThinkProcess *proc;

    if ((unsigned int)(slot - 1) >= THINK_PROCESS_COUNT) {
        return 0;
    }
    proc = &processBuf[slot - 1];
    return proc->dataTop != 0;
}

int x1_thinkProcessKindChk(int kind) {
    ThinkProcess *proc = processBuf;
    int count = 0;
    int i;

    for (i = 0; i < THINK_PROCESS_COUNT; i++) {
        if (proc->dataTop != 0 && proc->kind == kind) {
            count++;
        }
        proc++;
    }
    return count;
}

int x1_thinkProcessExecSub(ThinkProcess *proc);

/* Runs every live process once. */
int x1_thinkProcessExec(void) {
    ThinkProcess *proc;
    int i;

    x1_dataVPadSet(0);
    proc = processBuf;
    for (i = 0; i < THINK_PROCESS_COUNT; i++) {
        if (proc->dataTop != 0) {
            x1_thinkProcessExecSub(proc);
        }
        proc++;
    }
    return 1;
}

extern int x1_thinkExecSub(ThinkProcess *proc);
extern const char x1_cmdThinkProcessExecSubErrText[];

/* Runs one process until its script returns a status other than 0. Status 1 deletes the process; statuses other than 2
 * are printed as errors. */
int x1_thinkProcessExecSub(ThinkProcess *proc) {
    int status;

    x1_thinkTopSet(proc->dataTop);
    x1_thinkContextSet(proc->context);
    do {
        status = x1_thinkExecSub(proc);
    } while (status == 0);
    if (status == 1) {
        x1_thinkProcessDel(&proc->dataTop);
    } else if (status != 2) {
        printf(x1_cmdThinkProcessExecSubErrText, status);
    }
    return 1;
}

/*
 * dataThinkAdrGet returns the AI script data base, which this TU keeps as an
 * int address (pThinkTop).
 */
extern int x1_dataThinkAdrGet(void);
extern void x1_monsSetNoSet(int monsSetNo);
extern void x1_mapNoSet(int mapNo);
static int msgPosX;
static int msgPosY;
extern const char x1_cmdMonsSetOverText[];

/*
 * thinkInit resets the AI work area and the command-output state, then
 * validates the monster-set number and selects the map for the battle.
 */
void x1_thinkInit(void) {
    int monsSetNo;
    int mapNo;

    x1_thinkSysInit();
    pThinkTop = x1_dataThinkAdrGet();
    x1_thinkTopSet(pThinkTop);
    pMonsSetTop = (MonsTblEntry *)x1_thinkAdrGet(*(short *)pThinkTop);
    cmdPutFlag = 0;
    msgPosX = 100;
    msgPosY = 240;
    x1_pMsgObj = 0;
    camMode = 0;
    persMode = 3;
    bankMode = 2;
    monsSetNo = x1_monsSetNoGet();
    if (monsSetNo >= x1_thinkMonsTblNumGet() || monsSetNo < 0) {
        printf(x1_cmdMonsSetOverText, monsSetNo);
        x1_monsSetNoSet(0);
    }
    mapNo = pMonsSetTop[x1_monsSetNoGet()].mapNo;
    if (mapNo == 0) {
        mapNo = x1_mapNoGet();
    }
    x1_mapNoSet(mapNo);
}

extern int x1_mapNoGet(void);
extern void *x1_dataMapCameraAdrGet(int mapNo);

/* Selects the current map's camera table and resets the table index. */
void x1_camInit(void) {
    pCamTop = (CamTopEntry *)x1_dataMapCameraAdrGet(x1_mapNoGet());
    x1_thinkTopSet((int)pCamTop);
    pCamSetTop = (short *)x1_thinkAdrGet(pCamTop->camTblOffset);
    camTblIdx = 0;
}

/* Counts the monster-set entries up to the first one with a zero script_offset. */
int x1_thinkMonsTblNumGet(void) {
    MonsTblEntry *entry = pMonsSetTop;
    int count = 0;

    if (entry->script_offset != 0) {
        do {
            entry++;
            count++;
        } while (entry->script_offset != 0);
    }
    return count;
}

ThinkMonsEntry *x1_thinkMonsTblGet(int monsSetNo) {
    x1_thinkTopSet(pThinkTop);
    return (ThinkMonsEntry *)x1_thinkAdrGet(pMonsSetTop[monsSetNo].script_offset);
}

static short *pCamSetTop;

/* Counts the camera-table entries up to the first zero entry. */
int x1_thinkCamTblNumGet(void) {
    short *entry = pCamSetTop;
    int count = 0;

    if (*entry != 0) {
        do {
            entry++;
            count++;
        } while (*entry != 0);
    }
    return count;
}

extern int x1_camExec(short scriptOffset);
extern int x1_cameraFlagGet(void);
extern const char x1_cmdCamInitText[];

/* Runs the camera init script when there is one; returns 1 when there is none. */
int x1_camInitExec(void) {
    short script = pCamTop->initScript;

    x1_thinkContextSet(&context[1]);
    if (script != 0) {
        x1_thinkRegSet(THINK_REG_CAMERA_FLAG, x1_cameraFlagGet() & 0xFFFF);
        printf(x1_cmdCamInitText, script);
        return x1_camExec(script);
    }
    return 1;
}

extern const char x1_cmdCamEventExecText[];

/*
 * camEventExec looks up the camera-event table entry for the current
 * camTblIdx and matches the record's type. On a hit it publishes the event's
 * unit operands as script registers, then runs the entry's camera script.
 * It returns 1 when no entry matches.
 */
int x1_camEventExec(ThinkCamEvent *event) {
    short idx;
    int script;

    x1_thinkTopSet((int)pCamTop);
    idx = pCamSetTop[camTblIdx];
    x1_thinkContextSet(&context[1]);
    if (idx != 0) {
        while (1) {
            short type = *(short *)x1_thinkAdrGet(idx);

            if (type == 0) {
                return 1;
            }
            if (type == event->type) {
                script = *(short *)x1_thinkAdrGet(idx + 2);
                break;
            }
            idx += 4;
        }
        {
            int t = event->type;

            switch (t) {
            case 2:
            case 3:
            case 6:
            case 7:
            case 8:
            case 9:
            case 10:
            case 11:
            case 12:
            case 20:
                x1_thinkRegSet(THINK_REG_UNIT, x1_unitNoGet(event->unit) & 0xFFFF);
                x1_thinkRegSet(THINK_REG_TARGET, x1_unitNoGet(event->target) & 0xFFFF);
                break;
            case 1:
            case 5:
            case 13:
            case 14:
            case 15:
            case 16:
            case 17:
            case 19:
            case 23:
            case 24:
            case 25: x1_thinkRegSet(THINK_REG_UNIT, x1_unitNoGet(event->unit) & 0xFFFF); break;
            }
        }
        x1_thinkRegSet(THINK_REG_ARG, event->operand.arg);
        x1_thinkRegSet(THINK_REG_LIVE_NUM_SIDE0, x1_unitLiveNumGet(0) & 0xFFFF);
        x1_thinkRegSet(THINK_REG_LIVE_NUM_SIDE1, x1_unitLiveNumGet(1) & 0xFFFF);
        x1_thinkRegSet(THINK_REG_CAMERA_FLAG, x1_cameraFlagGet() & 0xFFFF);
        printf(x1_cmdCamEventExecText, event->type, script);
        return x1_camExec(script);
    }
    return 1;
}

extern const char x1_cmdThinkInitText[];

/* Runs the monster set's init script when there is one; returns 1 when there is none. */
int x1_thinkInitExec(void) {
    short script = pMonsSetTop[x1_monsSetNoGet()].initScript;

    x1_thinkContextSet(context);
    if (script != 0) {
        printf(x1_cmdThinkInitText, script);
        return x1_thinkExec(script);
    }
    return 1;
}

/* Runs the monster set's turn-start script with unit as the active unit; returns 1 when there is none. */
int x1_thinkTurnStartExec(BattleUnit *unit) {
    short script = pMonsSetTop[x1_monsSetNoGet()].turnStartScript;

    x1_thinkContextSet(context);
    if (script != 0) {
        x1_thinkRegSet(THINK_REG_UNIT, x1_unitNoGet(unit) & 0xFFFF);
        x1_thinkRegSet(THINK_REG_LIVE_NUM_SIDE0, x1_unitLiveNumGet(0) & 0xFFFF);
        x1_thinkRegSet(THINK_REG_LIVE_NUM_SIDE1, x1_unitLiveNumGet(1) & 0xFFFF);
        printf(x1_cmdThinkTurnStartText, script);
        return x1_thinkExec(script);
    }
    return 1;
}

/* Runs the monster set's turn-end script with unit as the active unit; returns 1 when there is none. */
int x1_thinkTurnEndExec(BattleUnit *unit) {
    short script = pMonsSetTop[x1_monsSetNoGet()].turnEndScript;

    x1_thinkContextSet(context);
    if (script != 0) {
        x1_thinkRegSet(THINK_REG_UNIT, x1_unitNoGet(unit) & 0xFFFF);
        x1_thinkRegSet(THINK_REG_LIVE_NUM_SIDE0, x1_unitLiveNumGet(0) & 0xFFFF);
        x1_thinkRegSet(THINK_REG_LIVE_NUM_SIDE1, x1_unitLiveNumGet(1) & 0xFFFF);
        printf(x1_cmdThinkTurnEndText, script);
        return x1_thinkExec(script);
    }
    return 1;
}

/* Runs the attack script of unit's attack table with unit as the active unit; returns 1 when there is none. */
int x1_thinkUnitAtkExec(BattleUnit *unit) {
    AtkTblEntry *atkTbl = *(AtkTblEntry **)((char *)x1_calcUPGet(unit) + CALC_UNIT_PARAM_ATK_TBL_OFF);
    short script = atkTbl->script_offset;

    x1_thinkContextSet(context);
    if (script != 0) {
        pThinkUnit = unit;
        x1_thinkRegSet(THINK_REG_UNIT, x1_unitNoGet(unit) & 0xFFFF);
        x1_thinkRegSet(THINK_REG_COMMAND, 1);
        x1_thinkRegSet(THINK_REG_ARG, 0);
        x1_thinkRegSet(THINK_REG_TARGET, 0);
        x1_thinkRegSet(THINK_REG_LIVE_NUM_SIDE0, x1_unitLiveNumGet(0) & 0xFFFF);
        x1_thinkRegSet(THINK_REG_LIVE_NUM_SIDE1, x1_unitLiveNumGet(1) & 0xFFFF);
        printf(x1_cmdThinkAtkText, x1_unitNoGet(unit), script);
        return x1_thinkExec(script);
    }
    return 1;
}

/* Runs the damage script of unit's attack table, publishing info's attacker and reg fields as script registers; returns
 * 1 when there is none. */
int x1_thinkUnitDmgExec(BattleUnit *unit, UnitDmgInfo *info) {
    AtkTblEntry *atkTbl = *(AtkTblEntry **)((char *)x1_calcUPGet(unit) + CALC_UNIT_PARAM_ATK_TBL_OFF);
    short script = atkTbl->dmgScript;

    x1_thinkContextSet(context);
    if (script != 0) {
        pThinkUnit = unit;
        x1_thinkRegSet(THINK_REG_UNIT, x1_unitNoGet(unit) & 0xFFFF);
        x1_thinkRegSet(THINK_REG_ATTACKER, x1_unitNoGet(info->attacker) & 0xFFFF);
        x1_thinkRegSet(0x8015, info->reg8015);
        x1_thinkRegSet(0x8016, info->reg8016);
        x1_thinkRegSet(0x8017, info->reg8017);
        x1_thinkRegSet(THINK_REG_LIVE_NUM_SIDE0, x1_unitLiveNumGet(0) & 0xFFFF);
        x1_thinkRegSet(THINK_REG_LIVE_NUM_SIDE1, x1_unitLiveNumGet(1) & 0xFFFF);
        printf(x1_cmdThinkDmgText, x1_unitNoGet(unit), script);
        return x1_thinkExec(script);
    }
    return 1;
}

extern int x1_thinkProcessAdd(ThinkProcess *proc);

/* Queues a process that runs scriptOffset in the current data and context. Always returns 1. */
int x1_thinkExec(short scriptOffset) {
    ThinkProcess proc;

    proc.dataTop = pThinkTop;
    proc.pc = scriptOffset;
    proc.context = pContext;
    proc.kind = 0;
    x1_thinkProcessAdd(&proc);
    return 1;
}

/* Queues a camera process for scriptOffset while the camera flag is set. Always returns 1. */
int x1_camExec(short scriptOffset) {
    ThinkProcess proc;

    if (x1_cameraFlagGet() != 0) {
        proc.dataTop = (int)pCamTop;
        proc.pc = scriptOffset;
        proc.context = pContext;
        proc.kind = 1;
        x1_thinkProcessAdd(&proc);
    }
    return 1;
}

/* Returns 1 when no process of kind 0 is live. */
int x1_thinkExecChk(void) {
    return x1_thinkProcessKindChk(0) == 0;
}

static int (*cmdTbl[THINK_COMMAND_COUNT])(ThinkProcess *proc, int cmd);
extern const char x1_cmdErrText[];
extern void x1_debugThinkPrint(short cmd, short pc, short newPc);

/*
 * thinkExecSub runs one script command of a process. Command numbers from 0
 * to 0x62 dispatch through cmdTbl; the handler returns 2 to wait, which rewinds
 * the program counter and sets waitActive. Any other result clears waitActive
 * and, when cmdPutFlag is 1, prints the executed command.
 */
int x1_thinkExecSub(ThinkProcess *proc) {
    int command;
    short startPc;
    int result;

    command = *(short *)x1_thinkAdrGet(proc->pc);
    if ((unsigned int)command < THINK_COMMAND_COUNT) {
        startPc = proc->pc;
        proc->pc += 2;
        result = cmdTbl[command](proc, command);
        if (result == 2) {
            proc->pc = startPc;
            proc->waitActive = 1;
        } else {
            if (cmdPutFlag == 1) {
                x1_debugThinkPrint(command, startPc, proc->pc);
            }
            proc->waitActive = 0;
        }
    } else {
        printf(x1_cmdErrText);
        result = 1;
    }
    return result;
}

/*
 * Returns 1 when operand has the register flag; otherwise prints an error and returns 0.
 * pc (the operand's script position) is not used.
 */
int x1_regChk(int operand, int pc) {
    unsigned short reg = operand;

    if (!(reg & THINK_OPERAND_IS_REG)) {
        printf(x1_cmdRegErrText, reg);
        return 0;
    }
    return 1;
}

short x1_thinkRegNo(short pc) {
    short *reg_address = (short *)x1_thinkAdrGet(pc);
    short reg = *reg_address;

    x1_regChk(reg & 0xFFFF, pc);
    return reg;
}

/*
 * Script VM register operand, as thinkRegNo reads it from the script and
 * thinkRegGet/thinkRegSet decode it:
 *   bit 15 (0x8000, tested by cmdNum)  the script operand names a register
 *                                      rather than a literal
 *   bit 14  THINK_REG_INDIRECT      the register holds a script offset; the
 *                                   halfword at that offset is the real operand
 *   bits 0-13 THINK_REG_INDEX_MASK  index into the context's register file
 * The register file is the array of halfwords at the start of the think
 * context (pContext); each register holds a 15-bit value (THINK_VALUE_MASK)
 * that thinkValSet sign-extends from bit 14.
 */
#define THINK_REG_INDIRECT 0x4000
#define THINK_REG_INDEX_MASK 0x3FFF
#define THINK_VALUE_MASK 0x7FFF
/* Unit-number sentinel in a script register: the acting unit (pThinkUnit). */
#define THINK_UNIT_SELF 0x7FFF

/* Keeps the low 15 bits of value, sign-extended from bit 14. */
int x1_thinkValSet(int value) {
    value &= THINK_VALUE_MASK;

    if (value & 0x4000) {
        value |= ~THINK_VALUE_MASK;
    }
    return value;
}

/* Returns the value of a register operand, following a script offset when THINK_REG_INDIRECT is set. */
short x1_thinkRegGet(int regIndex) {
    unsigned short reg = regIndex;
    short *value_address = (short *)pContext + (reg & THINK_REG_INDEX_MASK);
    unsigned int value = (unsigned int)(int)*value_address;

    if (reg & THINK_REG_INDIRECT) {
        value_address = (short *)x1_thinkAdrGet(value);
        value = (unsigned int)(int)*value_address;
    }
    value = (unsigned int)x1_thinkValSet((short)value);
    return (short)value;
}

/* Stores value in a register operand, writing through a script offset when THINK_REG_INDIRECT is set. */
void x1_thinkRegSet(int regOperand, int value) {
    unsigned short regIndex = regOperand;
    unsigned short operand = regIndex;
    unsigned short regValue = value & THINK_VALUE_MASK;
    short *slot;

    regIndex &= THINK_REG_INDEX_MASK;

    if (operand & THINK_REG_INDIRECT) {
        short *indirect = (short *)pContext + regIndex;

        slot = (short *)x1_thinkAdrGet(*indirect);
        *slot = regValue;
    } else {
        slot = (short *)pContext + regIndex;
        *slot = regValue;
    }
}

short x1_cmdReg(short pc) {
    unsigned short *reg_address = (unsigned short *)x1_thinkAdrGet(pc);
    unsigned short reg = *reg_address;

    x1_regChk(reg, pc);
    return x1_thinkRegGet(reg);
}

/* Reads the operand at pc: a register reference (bit 0x8000) goes through cmdReg, otherwise the literal is returned. */
short x1_cmdNum(short pc) {
    short *value_address = (short *)x1_thinkAdrGet(pc);
    short value = *value_address;

    /* Bit 0x8000 marks a register operand; anything else is a literal. */
    if (value & THINK_OPERAND_IS_REG) {
        return x1_cmdReg(pc);
    }
    /*
     * thinkValSet is defined returning int: a short definition adds sll/sra
     * after its `or` in every spelling, while cmdNum passes the value on
     * unextended, so the result is taken as the short the callers store (same
     * idiom as regChk in thinkRegNo).
     */
    return ((short (*)(int))x1_thinkValSet)(value);
}

int x1_cmdExit(void) {
    return 1;
}

int x1_cmdGo(ThinkProcess *proc) {
    proc->pc = x1_cmdNum(proc->pc);
    return 0;
}

/* Pushes the return address and jumps to the operand; fails when the return stack is full. */
int x1_cmdGosub(ThinkProcess *proc) {
    ThinkContext *ctx = pContext;

    if (ctx->returnDepth < THINK_RETURN_STACK_SIZE) {
        ctx->returnStack[ctx->returnDepth++] = proc->pc + 2;
    } else {
        printf(x1_cmdGOSUBStackErrText);
        return 1;
    }
    proc->pc = x1_cmdNum(proc->pc);
    return 0;
}

/* Pops a return address into the script counter; fails when the return stack is empty. */
int x1_cmdReturn(ThinkProcess *proc) {
    ThinkContext *ctx = pContext;

    if (ctx->returnDepth > 0) {
        proc->pc = ctx->returnStack[--ctx->returnDepth];
    } else {
        printf(x1_cmdRETURNStackErrText);
        return 1;
    }
    return 0;
}

/*
 * Conditional branch: compares the left and right operands by relation (0 ==, 1 !=, 2 >,
 * 3 >=, 4 <, 5 <=) and jumps to the following operand when it holds, otherwise skips it.
 */
int x1_cmdBra(ThinkProcess *proc) {
    int left;
    int relation;
    int right;
    int comparison;
    int branch;

    left = x1_cmdNum(proc->pc);
    proc->pc += 2;

    relation = x1_cmdNum(proc->pc);
    proc->pc += 2;

    right = x1_cmdNum(proc->pc);
    proc->pc += 2;

    branch = 0;

    switch (relation) {
    case 0:
        if (left == right) {
            branch = 1;
        }
        break;
    case 1:
        if (left != right) {
            branch = 1;
        }
        break;
    case 2:
        comparison = right < left;
        if (comparison) {
            branch = 1;
        }
        break;
    case 3:
        if (left >= right) {
            branch = 1;
        }
        break;
    case 4:
        comparison = left < right;
        if (comparison) {
            branch = 1;
        }
        break;
    case 5:
        comparison = right < left;
        branch = !comparison;
        break;
    }

    if (branch == 1) {
        proc->pc = x1_cmdNum(proc->pc);
    } else {
        proc->pc += 2;
    }
    return 0;
}

const char x1_cmdJpText[8] = "@";
const char x1_cmdRText[16] = "R%02d = %d\n";
const char x1_cmdCOUNTERBOOSTCHRText[32] = "** COUNTER BOOST CHR=%d\n";
const char x1_cmdUnitNoErrText[24] = "** unit No err -> %d\n";

/* Jumps to entry index of the address table after count; fails when index is greater than count. */
int x1_cmdOngo(ThinkProcess *proc) {
    int index = x1_cmdNum(proc->pc);
    int count;

    proc->pc += 2;
    count = x1_cmdNum(proc->pc);
    proc->pc += 2;

    if (count < index) {
        printf(x1_cmdONGOErrText);
        return 1;
    }
    proc->pc = x1_cmdNum(proc->pc + index * 2);
    return 0;
}

/* Like cmdOngo, but pushes the address after the table first; fails when the index is out of range or the return stack
 * is full. */
int x1_cmdOngosub(ThinkProcess *proc) {
    int index = x1_cmdNum(proc->pc);
    int count;
    ThinkContext *ctx;

    proc->pc += 2;
    count = x1_cmdNum(proc->pc);
    proc->pc += 2;

    if (count < index) {
        printf(x1_cmdONGOSUBErrText);
        return 1;
    }

    ctx = pContext;
    if (ctx->returnDepth < THINK_RETURN_STACK_SIZE) {
        ctx->returnStack[ctx->returnDepth++] = proc->pc + count * 2;
    } else {
        printf(x1_cmdONGOSUBStackErrText);
        return 1;
    }

    proc->pc = x1_cmdNum(proc->pc + index * 2);
    return 0;
}

int x1_cmdRset(ThinkProcess *proc) {
    int regNo = x1_thinkRegNo(proc->pc);
    int value;

    proc->pc += 2;
    value = x1_cmdNum(proc->pc) & 0xFFFF;
    proc->pc += 2;
    x1_thinkRegSet(regNo & 0xFFFF, value);
    return 0;
}

/* Operation codes of cmdRmath1 (the halfword before the operand). */
enum Rmath1Op {
    RMATH1_INCREMENT = 8,   /* Register + 1 */
    RMATH1_DECREMENT = 9,   /* Register - 1 */
    RMATH1_COMPLEMENT = 18, /* Bitwise NOT of the register */
    RMATH1_NEGATE = 19      /* Two's complement negation */
};

/* Applies the unary operation selected by the Rmath1Op operand to a register and stores the result back into it. */
int x1_cmdRmath1(ThinkProcess *proc) {
    int opIndex = *(short *)x1_thinkAdrGet(proc->pc - 2);
    int regNo = x1_thinkRegNo(proc->pc) & 0xFFFF;
    int regValue;
    unsigned short masked;
    short result;

    proc->pc += 2;
    regValue = x1_thinkRegGet(regNo);

    switch (opIndex) {
    case RMATH1_INCREMENT: result = regValue + 1; break;
    case RMATH1_DECREMENT: result = regValue - 1; break;
    case RMATH1_COMPLEMENT:
        masked = regValue & 0xFFFF;
        result = ~masked;
        break;
    case RMATH1_NEGATE:
        masked = regValue & 0xFFFF;
        result = ~masked + 1;
        break;
    default: printf(x1_cmdRmath1ErrText); return 1;
    }

    x1_thinkRegSet(regNo, result & 0xFFFF);
    return 0;
}

extern int x1_rnd(int max);
extern const char x1_cmdRmath2ErrText[];

/*
 * cmdRmath2 applies a two-operand arithmetic opcode to a script register: the
 * register's value and the following numeric operand are combined, truncated
 * to a halfword, and written back. Opcode 20 takes a random value below the
 * operand. Other opcodes print cmdRmath2ErrText and return 1.
 */
int x1_cmdRmath2(ThinkProcess *proc) {
    short op = *(short *)x1_thinkAdrGet(proc->pc - 2);
    int regNo = x1_thinkRegNo(proc->pc) & 0xFFFF;
    int n;
    int v;

    proc->pc += 2;
    n = x1_cmdNum(proc->pc);
    proc->pc += 2;
    v = x1_thinkRegGet(regNo);
    switch (op) {
    case 10: n = (short)(v + n); break;
    case 11: n = (short)(v - n); break;
    case 12: n = (short)(v * n); break;
    case 13: n = (short)(v / n); break;
    case 14: n = (short)(v % n); break;
    case 15: n = (short)(v & n); break;
    case 16: n = (short)(v | n); break;
    case 17: n = (short)(v ^ n); break;
    case 20: n = (short)(x1_rnd(n)); break;
    default: printf(x1_cmdRmath2ErrText); return 1;
    }
    x1_thinkRegSet(regNo, n & 0xFFFF);
    return 0;
}

int x1_cmdRpush(ThinkProcess *proc) {
    int value = x1_cmdNum(proc->pc);
    ThinkContext *ctx = pContext;

    proc->pc += 2;
    if (ctx->valueDepth < THINK_VALUE_STACK_SIZE) {
        ctx->valueStack[ctx->valueDepth++] = value;
    } else {
        printf(x1_cmdRPUSHStackErrText);
        return 1;
    }
    return 0;
}

int x1_cmdRpop(ThinkProcess *proc) {
    int regNo = x1_thinkRegNo(proc->pc);
    ThinkContext *ctx = pContext;
    short value;

    proc->pc += 2;
    if (ctx->valueDepth > 0) {
        value = ctx->valueStack[--ctx->valueDepth];
    } else {
        printf(x1_cmdRPOPStackErrText);
        return 1;
    }
    x1_thinkRegSet(regNo & 0xFFFF, value & 0xFFFF);
    return 0;
}

int x1_cmdTblget(ThinkProcess *proc) {
    int regNo = x1_thinkRegNo(proc->pc);
    int base;
    int index;
    unsigned short value;

    proc->pc += 2;
    base = x1_cmdNum(proc->pc);
    proc->pc += 2;
    index = base + x1_cmdNum(proc->pc) * 2;
    proc->pc += 2;
    value = *(unsigned short *)x1_thinkAdrGet(index);
    x1_thinkRegSet(regNo & 0xFFFF, (int)value);
    return 0;
}

/*
 * TBLSET <register> <table> <entry>: store the register's value into one
 * halfword of a script table. regOperand keeps the register-addressing flags
 * thinkRegGet decodes; tableOffset is the table's script byte offset and
 * entry its decoded halfword index.
 */
int x1_cmdTblset(ThinkProcess *proc) {
    int regOperand = x1_thinkRegNo(proc->pc);
    int tableOffset;
    int entry;
    int value;
    short *slot;

    proc->pc += 2;
    tableOffset = x1_cmdNum(proc->pc);
    proc->pc += 2;
    entry = x1_cmdNum(proc->pc);
    proc->pc += 2;
    value = x1_thinkRegGet(regOperand & 0xFFFF);
    slot = (short *)x1_thinkAdrGet(tableOffset + entry * 2);
    *slot = value;
    return 0;
}

int x1_cmdRput(ThinkProcess *proc) {
    int regNo = x1_thinkRegNo(proc->pc);
    int reg;

    proc->pc += 2;
    if (regNo & THINK_REG_INDIRECT) {
        printf(x1_cmdJpText);
    }
    /* regNo's low 16 bits, kept in its own register separately from the raw
     * value the indirect-addressing test above reads. */
    reg = 0xFFFF;
    reg = regNo & reg;
    printf(x1_cmdRText, reg & THINK_REG_INDEX_MASK, x1_thinkRegGet(reg));
    return 0;
}

/* Prints the null-terminated string at the program counter and skips it, including its padding to an even length. */
int x1_cmdPrint(ThinkProcess *proc) {
    short len = 0;
    char *text = (char *)x1_thinkAdrGet(proc->pc);

    printf(x1_cmdJpText2, text);
    while (text[len++] != 0) {
    }
    if (len & 1) {
        len++;
    }
    proc->pc += len;
    return 0;
}

extern const char x1_cmdMemDumpText[];
extern const char x1_cmdJpText3[];
extern const char x1_cmdJpText4[];
extern const char x1_cmdJpText5[];
extern const char x1_cmdJpText6[];
extern const char x1_cmdJpText7[];

/*
 * cmdMemdump prints count halfwords of script memory starting at addr, eight
 * per line, framed by a header and a footer.
 */
int x1_cmdMemdump(ThinkProcess *proc) {
    int i;
    int count;
    int addr;

    i = 0;
    addr = x1_cmdNum(proc->pc);
    proc->pc += 2;
    count = x1_cmdNum(proc->pc);
    proc->pc += 2;
    printf(x1_cmdMemDumpText);
    printf(x1_cmdJpText3, addr);
    for (; i < count; i++) {
        printf(x1_cmdJpText4, *(short *)x1_thinkAdrGet(addr + i * 2));
        if (i % 8 == 7) {
            printf(x1_cmdJpText5, addr + i * 2 + 2);
        }
    }
    printf(x1_cmdJpText6);
    printf(x1_cmdJpText7);
    return 0;
}

int x1_cmdCmdputon(void) {
    cmdPutFlag = 1;
    return 0;
}

int x1_cmdCmdputoff(void) {
    cmdPutFlag = 0;
    return 0;
}

/* Reads the next script number into *dst and advances the program counter past it. */
static inline void cmdNumStore(ThinkProcess *proc, int *dst) {
    *dst = x1_cmdNum(proc->pc);
    proc->pc += 2;
}

/* cmdMsgPos sets the message window position from two script numbers. */
int x1_cmdMsgPos(ThinkProcess *proc) {
    cmdNumStore(proc, &msgPosX);
    cmdNumStore(proc, &msgPosY);
    return 0;
}

void x1_battleMsgPut(int textId, int speaker, int target, int frames);
void x1_battleMsgPut2(int textId, int speaker, int target);

/*
 * cmdMsg displays the string at the program counter at the current message
 * position. A nonzero script number selects the timed battleMsgPut form.
 * The string is padded to an even length before the number that follows.
 */
int x1_cmdMsg(ThinkProcess *proc) {
    int len = 0;
    char *str = (char *)x1_thinkAdrGet(proc->pc);
    int n;

    do {
    } while (str[len++] != 0);
    len += len & 1;
    proc->pc = (unsigned short)proc->pc + len;
    n = x1_cmdNum(proc->pc);
    proc->pc = (unsigned short)proc->pc + 2;
    if (n != 0) {
        x1_battleMsgPut(msgPosX, msgPosY, (int)str, n);
    } else {
        x1_battleMsgPut2(msgPosX, msgPosY, (int)str);
    }
    return 0;
}

int x1_battleMsgEndChk(void) {
    return x1_pMsgObj == 0;
}

/*
 * Argument record of eBattleWinOpen2 (its parameter type is not declared). battleMsgPut passes
 * no icon graphic (NULL) and a priority of 0x138.
 */
struct BattleMsgOpen2Params {
    int textId;                 /* +0x00 */
    int speaker;                /* +0x04 */
    int flags;                  /* +0x08 */
    int priority;               /* +0x0C */
    int target;                 /* +0x10 */
    unsigned char *iconGraphic; /* +0x14 */
};
extern void x1_eBattleWinOpen2(struct BattleMsgOpen2Params *params);
extern MessageTask *x1_objEntryPure(void (*callback)(MessageTask *));

/* Opens a timed battle message window for frames frames and records its task in pMsgObj. */
void x1_battleMsgPut(int textId, int speaker, int target, int frames) {
    struct BattleMsgOpen2Params params;
    MessageTask *task;

    task = x1_objEntryPure(x1_msgObj);
    task->remaining_frames = frames;
    params.textId = textId;
    params.speaker = speaker;
    params.flags = 0x00FFFFFD;
    params.target = target;
    params.priority = 0x138;
    params.iconGraphic = 0;
    x1_eBattleWinOpen2(&params);
    x1_pMsgObj = task;
}

/* Message task step: counts remaining_frames down, redrawing the window until it reaches zero, then closes it and frees
 * the task. */
void x1_msgObj(MessageTask *task) {
    task->remaining_frames--;
    if (task->remaining_frames != 0) {
        x1_eBattleWinMain2();
    } else {
        x1_eBattleWinClose2();
        x1_objRemovePure(&task->task);
        x1_pMsgObj = 0;
    }
}

/*
 * Argument record of eBattleWinOpen4 (its parameter type is not declared). battleMsgPut2 fills
 * textId, speaker and target from its parameters; flags is always 0x00FFFFFD and priority
 * is always zero.
 */
struct BattleMsgOpenParams {
    int textId;
    int speaker;
    int flags;
    int priority;
    int target;
};
extern void x1_eBattleWinOpen4(struct BattleMsgOpenParams *params);

/* Opens a battle message window with no timer; msgObj2 closes it once eBattleWinPageCheck4 returns nonzero. */
void x1_battleMsgPut2(int textId, int speaker, int target) {
    struct BattleMsgOpenParams params;
    MessageTask *task;

    task = x1_objEntryPure(x1_msgObj2);
    params.textId = textId;
    params.speaker = speaker;
    params.flags = 0x00FFFFFD;
    params.target = target;
    params.priority = 0;
    x1_eBattleWinOpen4(&params);
    x1_pMsgObj = task;
}

/* Message task step for battleMsgPut2: closes the window and frees the task once eBattleWinPageCheck4 returns nonzero,
 * otherwise redraws it. */
void x1_msgObj2(MessageTask *task) {
    if (x1_eBattleWinPageCheck4() != 0) {
        x1_eBattleWinClose4();
        x1_objRemovePure(&task->task);
        x1_pMsgObj = 0;
    } else {
        x1_eBattleWinMain4();
    }
}

/* Runs cmdThinksetSub, then sends command 8 to the acting unit. */
int x1_cmdThinkset(ThinkProcess *proc) {
    int result;
    int commandList[8];

    result = x1_cmdThinksetSub(proc);
    commandList[0] = 8;
    x1_unitCmdListSet(pThinkUnit, commandList);
    return result;
}

void x1_cmdThinkset2(ThinkProcess *proc) {
    x1_cmdThinksetSub(proc);
}

extern const char x1_cmdTHINKSETErrTgtText[];
extern const char x1_cmdThinkSetErrNormText[];
extern const char x1_cmdThinkSetEtherLOSTText[];
extern const char x1_cmdThinkSetErrEtherText[];
extern const char x1_cmdTHINKSETErrCmdText[];

/* The technique id of an ether record, at +6, as cmdThinksetSub reads it. */
typedef struct EtherRecord {
    unsigned char unmodeled_00[6];
    short tecId;
} EtherRecord;

extern EtherRecord *x1_dataEthGet(int id);

/*
 * cmdThinksetSub applies one script-selected unit setting from the three
 * script registers THINK_REG_COMMAND, THINK_REG_ARG and THINK_REG_TARGET
 * (the target unit). It builds the command list for unitCmdListSet on the acting unit.
 * An unknown command prints cmdTHINKSETErrCmdText and does nothing.
 */
int x1_cmdThinksetSub(ThinkProcess *proc) {
    int list[8];
    int cmd = x1_thinkRegGet(THINK_REG_COMMAND);
    int arg = x1_thinkRegGet(THINK_REG_ARG);
    int tgt = x1_thinkRegGet(THINK_REG_TARGET);
    BattleUnit *unit = x1_unitPtrGet(tgt);
    short id;

    if (unit == 0) {
        printf(x1_cmdTHINKSETErrTgtText, tgt);
        unit = x1_unitPtrGet(0);
    }
    /* Each case builds the command list for one setting command number. */
    switch (cmd) {
    case 1: {
        short tec = x1_calcUPGet(pThinkUnit)->normalTechniqueId[arg];

        if (tec != 0) {
            list[0] = 1;
            list[1] = tec;
            list[2] = (int)unit;
            list[3] = -1;
            x1_unitCmdListSet(pThinkUnit, list);
        } else {
            printf(x1_cmdThinkSetErrNormText, arg);
        }
    } break;
    case 2:
        if (x1_calcStatGet(pThinkUnit, 1, 0x1000) != 0) {
            printf(x1_cmdThinkSetEtherLOSTText, arg);
        } else {
            id = ((short *)((char *)x1_calcUPGet(pThinkUnit) + 0x8E))[arg];
            if (id != 0) {
                int tec = x1_dataEthGet(id)->tecId;

                list[0] = 2;
                list[1] = tec;
                list[2] = (int)unit;
                list[3] = id;
                x1_unitCmdListSet(pThinkUnit, list);
            } else {
                printf(x1_cmdThinkSetErrEtherText, arg);
            }
        }
        break;
    case 3:
        list[0] = 3;
        list[1] = 0;
        list[2] = (int)unit;
        list[3] = arg;
        x1_unitCmdListSet(pThinkUnit, list);
        break;
    case 4:
        list[0] = 4;
        x1_unitCmdListSet(pThinkUnit, list);
        break;
    case 6:
        if ((unsigned short)(arg - 10) < 0x1A) {
            list[0] = 6;
            list[1] = -arg;
            x1_unitCmdListSet(pThinkUnit, list);
        }
        break;
    case 7:
        list[0] = 0xD;
        list[1] = arg;
        list[2] = 0;
        x1_unitCmdListSet(pThinkUnit, list);
        break;
    case 8:
        list[0] = 0x2E;
        x1_unitCmdListSet(pThinkUnit, list);
        break;
    default: printf(x1_cmdTHINKSETErrCmdText, cmd);
    case 0: break;
    }
    return 0;
}

/* Returns the unit named by register reg; THINK_UNIT_SELF stands for the acting unit. */
BattleUnit *x1_thinkUnitPtrGetReg(int reg) {
    int unitNo = x1_thinkRegGet(reg & 0xFFFF);

    if (unitNo == THINK_UNIT_SELF) {
        unitNo = x1_unitNoGet(pThinkUnit);
    }
    return x1_unitPtrGet(unitNo);
}

extern int x1_calcBoostChk(BattleUnit *unit, int mode);

/* Boosts the unit in THINK_REG_UNIT when calcBoostChk allows it. */
int x1_cmdCounterBoost(void) {
    BattleUnit *unit = x1_thinkUnitPtrGetReg(THINK_REG_UNIT);

    if (x1_calcBoostChk(unit, 0) != 0) {
        x1_calcBoost(unit, 0);
        printf(x1_cmdCOUNTERBOOSTCHRText, x1_calcUPGet(unit)->charaId);
    }
    return 0;
}

int x1_cmdStatChk(ThinkProcess *proc) {
    int regNo = x1_thinkRegNo(proc->pc);
    int mask;
    int unitNo;

    proc->pc += 2;
    mask = x1_cmdNum(proc->pc);
    proc->pc += 2;
    unitNo = x1_cmdNum(proc->pc);
    proc->pc += 2;
    x1_thinkRegSet(regNo & 0xFFFF, (x1_unitPtrGet(unitNo)->work->flags & mask) != 0);
    return 0;
}

int x1_cmdLineChk(ThinkProcess *proc) {
    int regNo = x1_thinkRegNo(proc->pc);
    int unitNo;

    proc->pc += 2;
    unitNo = x1_cmdNum(proc->pc);

    proc->pc += 2;
    x1_thinkRegSet(regNo & 0xFFFF, x1_calcLineChk(x1_unitPtrGet(unitNo)) != 0);
    return 0;
}

int x1_cmdUnitparaGet(ThinkProcess *proc) {
    int regNo = x1_thinkRegNo(proc->pc);
    int category;
    int unitNo;

    proc->pc += 2;
    category = x1_cmdNum(proc->pc);
    proc->pc += 2;
    unitNo = x1_cmdNum(proc->pc);
    proc->pc += 2;
    x1_thinkRegSet(regNo & 0xFFFF, x1_cmdUnitpara(x1_unitPtrGet(unitNo), category, 0, 0) & 0xFFFF);
    return 0;
}

int x1_cmdUnitparaSet(ThinkProcess *proc) {
    int regNo = x1_thinkRegNo(proc->pc);
    int category;
    int unitNo;
    BattleUnit *unit;

    proc->pc += 2;
    category = x1_cmdNum(proc->pc);
    proc->pc += 2;
    unitNo = x1_cmdNum(proc->pc);
    proc->pc += 2;
    unit = x1_unitPtrGet(unitNo);
    x1_cmdUnitpara(unit, category, x1_thinkRegGet(regNo & 0xFFFF) & THINK_VALUE_MASK, 1);
    return 0;
}

typedef union {
    signed char byteValue;
    short halfwordValue;
} CmdUnitParaValue;

extern CmdUnitParaValue *x1_cmdUnitparaSub(BattleUnit *unit, short category, short *valueType);

int x1_cmdUnitpara(BattleUnit *unit, int category, int value, int mode) {
    short truncValue = value;
    short valueType;
    CmdUnitParaValue *unitParaValue = x1_cmdUnitparaSub(unit, category, &valueType);
    int result;

    if (valueType == 1) {
        result = unitParaValue->byteValue;
        if (mode == 1) {
            unitParaValue->byteValue = truncValue;
        }
    } else {
        result = unitParaValue->halfwordValue;
        if (mode == 1) {
            unitParaValue->halfwordValue = truncValue;
        }
    }
    return result;
}

extern const char x1_cmdUNITPARAErrText[];

/*
 * cmdUnitparaSub locates one unit parameter inside the calcUPGet record of a
 * unit. It returns the field's address and stores its width in *size (1 or
 * 2 bytes) for the caller. Category 0 to 26 selects the field; any other
 * category prints cmdUNITPARAErrText and returns 0.
 */
CmdUnitParaValue *x1_cmdUnitparaSub(BattleUnit *unit, short category, short *size) {
    short c = category;
    char *base = (char *)x1_calcUPGet(unit);
    char *p;

    /* Field offset and width in bytes for each category. */
    switch (c) {
    case 0:
        p = base + 0x0;
        *size = 2;
        break;
    case 1:
        p = base + 0x2;
        *size = 2;
        break;
    case 2:
        p = base + 0x4;
        *size = 2;
        break;
    case 3:
        p = base + 0x6;
        *size = 2;
        break;
    case 4:
        p = base + 0x8;
        *size = 2;
        break;
    case 5:
        p = base + 0xa;
        *size = 2;
        break;
    case 6:
        p = base + 0xc;
        *size = 1;
        break;
    case 7:
        p = base + 0xd;
        *size = 1;
        break;
    case 8:
        p = base + 0xe;
        *size = 1;
        break;
    case 9:
        p = base + 0xf;
        *size = 1;
        break;
    case 10:
        p = base + 0x10;
        *size = 2;
        break;
    case 11:
        p = base + 0x12;
        *size = 2;
        break;
    case 12:
        p = base + 0x14;
        *size = 1;
        break;
    case 13:
        p = base + 0x15;
        *size = 1;
        break;
    case 14:
        p = base + 0x16;
        *size = 1;
        break;
    case 15:
        p = base + 0x17;
        *size = 1;
        break;
    case 16:
        p = base + 0x18;
        *size = 2;
        break;
    case 17:
        p = base + 0x1a;
        *size = 2;
        break;
    case 18:
        p = base + 0x1c;
        *size = 2;
        break;
    case 19:
        p = base + 0x1e;
        *size = 2;
        break;
    case 20:
        p = base + 0x34;
        *size = 2;
        break;
    case 21:
        p = base + 0x36;
        *size = 2;
        break;
    case 22:
        p = base + 0x38;
        *size = 2;
        break;
    case 23:
        p = base + 0x44;
        *size = 2;
        break;
    case 24:
        p = base + 0x3a;
        *size = 1;
        break;
    case 25:
        p = base + 0x20;
        *size = 1;
        break;
    case 26:
        p = base + 0x3c;
        *size = 1;
        break;
    default: printf(x1_cmdUNITPARAErrText, c); return 0;
    }
    return (CmdUnitParaValue *)p;
}

/* Returns the number of units on side and stores the unit table in *table. */
extern int x1_unitTblGet(int side, BattleUnit ***table);

/* Writes the unit numbers of the living units on a side to script memory from outStart, and stores their count in the
 * register. */
int x1_cmdUnittbl(ThinkProcess *proc) {
    int regNo;
    int outStart;
    int adr;
    int side;
    BattleUnit **table;
    int i = 0;
    int count;
    short successCount = 0;

    regNo = x1_thinkRegNo(proc->pc);
    proc->pc += 2;
    outStart = x1_cmdNum(proc->pc);
    proc->pc += 2;
    side = x1_cmdNum(proc->pc);
    proc->pc += 2;

    count = x1_unitTblGet(side, &table);

    if (count > 0) {
        adr = outStart;
        for (; i < count; i++) {
            if (table[i] != 0 && !(table[i]->work->flags & ACTOR_FLAG_DEAD)) {
                *(short *)x1_thinkAdrGet(adr) = x1_unitNoGet(table[i]);
                adr += 2;
                successCount++;
            }
        }
    }

    x1_thinkRegSet(regNo & 0xFFFF, successCount & 0xFFFF);
    return 0;
}

static short posTbl[36];
extern BattleUnit *x1_unitEnCreate(short *pl);

/*
 * cmdUnitCreate creates a unit from the script's record at adr. It gathers
 * the ids in [start, hi] that no live unit occupies (posId, sign ignored),
 * picks one at random for the new unit, and queues two commands on it: 0x2A
 * with the sync value, then unitCmdCode with a random argument below 8. The
 * result is the new unit's slot number, or -1 when no id is free or the unit
 * cannot be created.
 */
int x1_cmdUnitCreate(ThinkProcess *proc) {
    int list[8];
    BattleUnit **tbl;
    int regNo;
    short adr;
    int lo;
    int x1_start;
    int unitCmdCode;
    int hi;
    int n;
    int i;
    int found;
    int cnt;
    BattleUnit *unit;
    int val;
    int idx;
    short *wp;

    cnt = 0;
    regNo = x1_thinkRegNo(proc->pc);
    proc->pc += 2;
    adr = x1_cmdNum(proc->pc);
    proc->pc += 2;
    x1_start = x1_cmdNum(proc->pc);
    unitCmdCode = 0x25;
    proc->pc += 2;
    hi = x1_cmdNum(proc->pc);
    proc->pc += 2;
    /* Collect the ids in [start, hi] that no live unit occupies. */
    n = x1_unitTblGet(1, &tbl);
    lo = x1_start;
    if (lo <= hi) {
        wp = posTbl;
        do {
            found = 0;
            for (i = 0; i < n; i++) {
                if (tbl[i] != 0) {
                    if ((x1_calcUPGet(tbl[i])->posId < 0) ? (-x1_calcUPGet(tbl[i])->posId == lo)
                                                       : (x1_calcUPGet(tbl[i])->posId == lo)) {
                        found = 1;
                        break;
                    }
                }
            }
            if (!found) {
                *wp++ = lo;
                cnt++;
            }
            lo++;
        } while (lo <= hi);
    }
    if (cnt > 0) {
        short *pl = (short *)x1_thinkAdrGet(adr);

        idx = x1_rnd(cnt - 1);
        pl[1] = posTbl[idx];
        lo = x1_dataCdSync();
        unit = x1_unitEnCreate(pl);
        if (unit != 0) {
            list[0] = 0x2A;
            list[1] = lo;
            x1_unitCmdListSet(unit, list);
            list[0] = unitCmdCode;
            list[1] = x1_rnd(8);
            x1_unitCmdListSet(unit, list);
            val = (short)x1_unitNoGet(unit);
        } else {
            val = -1;
        }
    } else {
        val = -1;
    }
    x1_thinkRegSet(regNo & 0xFFFF, val & 0xFFFF);
    return 0;
}

/*
 * Queues a 0x2B command (distance from posId, target number) and a 0x25
 * command on the unit in THINK_REG_UNIT; stores 1 when a unit exists.
 * Returns int although the result is always 0: with a void return the 0x25
 * command value stays in $2 across the call instead of $3.
 */
int x1_cmdUnitChange(ThinkProcess *proc) {
    int regNo = x1_thinkRegNo(proc->pc);
    int targetNo;
    BattleUnit *unit;
    int changed;
    int distance;
    int commandList[8];

    proc->pc += 2;
    targetNo = x1_cmdNum(proc->pc);
    proc->pc += 2;
    unit = x1_thinkUnitPtrGetReg(THINK_REG_UNIT);
    changed = 0;
    if (unit != 0) {
        commandList[0] = 0x2B;
        if (x1_calcUPGet(unit)->posId < 0) {
            distance = -x1_calcUPGet(unit)->posId;
        } else {
            distance = x1_calcUPGet(unit)->posId;
        }
        commandList[1] = distance;
        commandList[2] = targetNo;
        x1_unitCmdListSet(unit, commandList);
        commandList[0] = 0x25;
        commandList[1] = 0;
        x1_unitCmdListSet(unit, commandList);
        changed = 1;
    }
    x1_thinkRegSet(regNo & 0xFFFF, changed);
    return 0;
}

/*
 * Builds the attack table at script offset outStart: for every one of the
 * unit's normal techniques, every eligible live target adds a (technique
 * slot, unit number) pair after entry 0, which finally receives the pair
 * count (also stored in the script register regNo). Eligible means: on the side
 * calcTrg2PE selects from the technique's target flags (unitTblGet's table),
 * not flagged dead, and accepted by calcAtkChk.
 */
int x1_cmdAtktbl(ThinkProcess *proc) {
    int regNo;
    short outStart;
    int tecCount;
    BattleUnit *unit;
    BattleUnit **table;
    short entry = 1;
    int slot;
    short tec;
    int targetCount;
    int i;

    regNo = x1_thinkRegNo(proc->pc);
    proc->pc += 2;
    outStart = x1_cmdNum(proc->pc);
    proc->pc += 2;
    tecCount = x1_cmdNum(proc->pc);
    proc->pc += 2;
    unit = x1_thinkUnitPtrGetReg(THINK_REG_UNIT);
    for (slot = 0; slot < tecCount; slot++) {
        tec = x1_calcUPGet(unit)->normalTechniqueId[slot];
        if (tec != 0) {
            targetCount = x1_unitTblGet(x1_calcTrg2PE(unit, x1_dataTecGet(tec)->attr), &table);
            for (i = 0; i < targetCount; i++) {
                if (table[i] != 0 && !(table[i]->work->flags & ACTOR_FLAG_DEAD)) {
                    if (x1_calcAtkChk(unit, table[i], tec)) {
                        *(short *)x1_thinkAdrGet(outStart + entry * 2) = slot;
                        entry++;
                        *(short *)x1_thinkAdrGet(outStart + entry * 2) = x1_unitNoGet(table[i]);
                        entry++;
                    }
                }
            }
        }
    }
    /* The table's entry count becomes its pair count, stored in entry 0. */
    entry = (entry - 1) / 2;
    x1_thinkRegSet(regNo & 0xFFFF, entry & 0xFFFF);
    *(short *)x1_thinkAdrGet(outStart) = entry;
    return 0;
}

extern const char x1_cmdATKSETOVERText[];

/*
 * cmdAtkset copies two halfwords of an attack-table entry into script
 * registers THINK_REG_ARG and THINK_REG_TARGET. The table starts with a count halfword at base;
 * entry idx is at base + idx * 4 (its index is sign-extended from 15 bits
 * before the scaling). An index at or past the count prints cmdATKSETOVERText and
 * uses entry 0.
 */
int x1_cmdAtkset(ThinkProcess *proc) {
    short base;
    int idx;
    short max;
    int off;

    base = x1_cmdNum(proc->pc);
    proc->pc += 2;
    idx = x1_cmdNum(proc->pc);
    proc->pc += 2;
    max = *(short *)x1_thinkAdrGet(base);
    if (idx >= max) {
        printf(x1_cmdATKSETOVERText, idx, max);
        idx = 0;
    }
    off = base + ((idx << 17) >> 15);
    x1_thinkRegSet(THINK_REG_ARG, *(unsigned short *)x1_thinkAdrGet(off + 2));
    x1_thinkRegSet(THINK_REG_TARGET, *(unsigned short *)x1_thinkAdrGet(off + 4));
    return 0;
}

void x1_cmdAtktblSort(ThinkProcess *proc) {
    proc->sortMode = 0;
    x1_cmdAtktblSortSub(proc);
}

void x1_cmdAtktblSortRev(ThinkProcess *proc) {
    proc->sortMode = 1;
    x1_cmdAtktblSortSub(proc);
}

/*
 * Sorts the (technique slot, unit number) pairs of the attack table at the
 * script offset of the first operand by the unit parameter the second operand
 * selects. cmdAtktblSort (sortMode 0) puts the largest value first;
 * cmdAtktblSortRev (sortMode 1) puts the smallest first. Each pass swaps pair j
 * into slot i whenever it beats the current best, reading and writing the table
 * through thinkAdrGet.
 */
int x1_cmdAtktblSortSub(ThinkProcess *proc) {
    short valueType;
    short tableStart;
    short category;
    int count;
    int best = 0; /* Read by a conditional move before any write, so the zero initializer stays. */
    int i;
    int j;
    int value;
    short jSlot;
    short iSlot;
    short jUnit;
    short iUnit;
    CmdUnitParaValue *unitParaValue;

    tableStart = x1_cmdNum(proc->pc);
    proc->pc += 2;
    category = x1_cmdNum(proc->pc);
    proc->pc += 2;
    count = *(short *)x1_thinkAdrGet(tableStart);
    tableStart += 2;
    for (i = 0; i < count - 1; i++) {
        for (j = i; j < count; j++) {
            unitParaValue =
                x1_cmdUnitparaSub(x1_unitPtrGet(*(short *)x1_thinkAdrGet(tableStart + j * 4 + 2)), category, &valueType);
            value = (valueType == 1) ? unitParaValue->byteValue : unitParaValue->halfwordValue;
            if (i == j) {
                best = value;
            }
            if ((proc->sortMode == 0 && best < value) || (proc->sortMode == 1 && value < best)) {
                /* Swap pair j into slot i, slot halves first. */
                jSlot = *(short *)x1_thinkAdrGet(tableStart + j * 4);
                iSlot = *(short *)x1_thinkAdrGet(tableStart + i * 4);
                *(short *)x1_thinkAdrGet(tableStart + j * 4) = iSlot;
                *(short *)x1_thinkAdrGet(tableStart + i * 4) = jSlot;
                jUnit = *(short *)x1_thinkAdrGet(tableStart + j * 4 + 2);
                iUnit = *(short *)x1_thinkAdrGet(tableStart + i * 4 + 2);
                *(short *)x1_thinkAdrGet(tableStart + j * 4 + 2) = iUnit;
                *(short *)x1_thinkAdrGet(tableStart + i * 4 + 2) = jUnit;
                best = value;
            }
        }
    }
    return 0;
}

/*
 * Runs the script at the third operand once per (technique slot, unit number)
 * pair of the attack table at the first operand, with the unit number in
 * register THINK_REG_UNIT and the technique slot in THINK_REG_ARG, and copies
 * every pair the script accepts (register THINK_REG_ACCEPT nonzero) into the
 * table at the second operand, whose entry 0 receives the
 * accepted pair count (also stored in the script register regNo). The process's
 * pc and both registers are restored afterwards.
 */
int x1_cmdAtktblSearch(ThinkProcess *proc) {
    int regNo;
    short srcTable;
    short outStart;
    short script;
    int savedUnitReg;
    int savedSlotReg;
    int count;
    short savedPc;
    short slot;
    short unitNo;
    int entry = 1;
    int i;

    regNo = x1_thinkRegNo(proc->pc);
    proc->pc += 2;
    srcTable = x1_cmdNum(proc->pc);
    proc->pc += 2;
    outStart = x1_cmdNum(proc->pc);
    proc->pc += 2;
    script = x1_cmdNum(proc->pc);
    proc->pc += 2;
    savedUnitReg = x1_thinkRegGet(THINK_REG_UNIT);
    savedSlotReg = x1_thinkRegGet(THINK_REG_ARG);
    count = *(short *)x1_thinkAdrGet(srcTable);
    srcTable += 2;
    savedPc = proc->pc;
    for (i = 0; i < count; i++) {
        slot = *(short *)x1_thinkAdrGet(srcTable + i * 4);
        unitNo = *(short *)x1_thinkAdrGet(srcTable + i * 4 + 2);
        x1_thinkRegSet(THINK_REG_UNIT, unitNo & 0xFFFF);
        x1_thinkRegSet(THINK_REG_ARG, slot & 0xFFFF);
        proc->pc = script;
        while (x1_thinkExecSub(proc) == 0) {
        }
        if (x1_thinkRegGet(THINK_REG_ACCEPT) != 0) {
            *(short *)x1_thinkAdrGet(outStart + entry * 2) = slot;
            entry++;
            *(short *)x1_thinkAdrGet(outStart + entry * 2) = unitNo;
            entry++;
        }
    }
    proc->pc = savedPc;
    x1_thinkRegSet(THINK_REG_ARG, savedSlotReg & 0xFFFF);
    x1_thinkRegSet(THINK_REG_UNIT, savedUnitReg & 0xFFFF);
    /* Entries after the count word come in pairs. */
    entry = (entry - 1) / 2;
    x1_thinkRegSet(regNo & 0xFFFF, entry & 0xFFFF);
    *(short *)x1_thinkAdrGet(outStart) = entry;
    return 0;
}

int x1_cmdTecparaGet(ThinkProcess *proc) {
    int regNo = x1_thinkRegNo(proc->pc);
    int category;
    int tecId;

    proc->pc += 2;
    category = x1_cmdNum(proc->pc);
    proc->pc += 2;
    tecId = x1_cmdNum(proc->pc);
    proc->pc += 2;
    x1_thinkRegSet(regNo & 0xFFFF, x1_cmdTecpara(x1_dataTecGet(tecId), category) & 0xFFFF);
    return 0;
}

int x1_cmdTecpara(CmdTecRecord *tecRecord, int category) {
    short valueType;
    CmdTecparaValue *valueAddress = x1_cmdTecparaSub(tecRecord, category, &valueType);

    if (valueType == 1) {
        return valueAddress->byteValue;
    }
    return valueAddress->halfwordValue;
}

extern const char x1_cmdTECPARAErrText[];

/*
 * cmdTecparaSub returns the address of one technique parameter inside a
 * technique record and stores its width in *valueType (1 byte or 2 bytes).
 * Categories 0 to 9 select the field; any other category prints cmdTECPARAErrText
 * and returns 0.
 */
CmdTecparaValue *x1_cmdTecparaSub(CmdTecRecord *tecRecord, short category, short *valueType) {
    switch (category) {
    case 0: *valueType = 1; break;
    case 1:
        tecRecord += 2;
        *valueType = 2;
        break;
    case 2:
        tecRecord += 4;
        *valueType = 1;
        break;
    case 3:
        tecRecord += 5;
        *valueType = 1;
        break;
    case 4:
        tecRecord += 12;
        *valueType = 1;
        break;
    case 5:
        tecRecord += 13;
        *valueType = 1;
        break;
    case 6:
        tecRecord += 14;
        *valueType = 2;
        break;
    case 7:
        tecRecord += 16;
        *valueType = 1;
        break;
    case 8:
        tecRecord += 17;
        *valueType = 1;
        break;
    case 9:
        tecRecord += 18;
        *valueType = 2;
        break;
    default: printf(x1_cmdTECPARAErrText, category); return 0;
    }
    return (CmdTecparaValue *)tecRecord;
}

int x1_cmdMonsSetNoGet(ThinkProcess *proc) {
    int regNo = x1_thinkRegNo(proc->pc);

    proc->pc += 2;
    x1_thinkRegSet(regNo & 0xFFFF, x1_monsSetNoGet() & 0xFFFF);
    return 0;
}

/* Stores the largest sizeClass among the units on side in the register. */
int x1_cmdPartySizeGet(ThinkProcess *proc) {
    int regNo;
    int side;
    BattleUnit **table;
    int i = 0;
    int count;
    int maxSize = 0;

    regNo = x1_thinkRegNo(proc->pc);
    proc->pc += 2;
    side = x1_cmdNum(proc->pc);
    proc->pc += 2;

    count = x1_unitTblGet(side, &table);
    for (; i < count; i++) {
        if (table[i] != 0 && maxSize < x1_calcUPGet(table[i])->sizeClass) {
            maxSize = x1_calcUPGet(table[i])->sizeClass;
        }
    }

    x1_thinkRegSet(regNo & 0xFFFF, maxSize & 0xFFFF);
    return 0;
}

/* Sets the ambient light from three script numbers, each scaled by 0.01. */
int x1_cmdLightAmb(ThinkProcess *proc) {
    Vector4 ambient;
    StudioLight *light;
    float red;
    float green;
    float blue;

    red = (float)x1_cmdNum(proc->pc);
    proc->pc += 2;
    ambient.x = red * 0.01f;
    green = (float)x1_cmdNum(proc->pc);
    proc->pc += 2;
    ambient.y = green * 0.01f;
    blue = (float)x1_cmdNum(proc->pc);
    proc->pc += 2;
    ambient.w = 1.0f;
    ambient.z = blue * 0.01f;
    x1_xglStudioGetLight(&light);
    x1_xglLightIntensityAmbient(light, &ambient);
    return 0;
}

/* Sets the color of light index from three script numbers, each scaled by 0.01. */
int x1_cmdLightCol(ThinkProcess *proc) {
    Vector4 color;
    StudioLight *light;
    int index;
    float red;
    float green;
    float blue;

    index = x1_cmdNum(proc->pc);
    proc->pc += 2;
    red = (float)x1_cmdNum(proc->pc);
    proc->pc += 2;
    color.x = red * 0.01f;
    green = (float)x1_cmdNum(proc->pc);
    proc->pc += 2;
    color.y = green * 0.01f;
    blue = (float)x1_cmdNum(proc->pc);
    proc->pc += 2;
    color.w = 1.0f;
    color.z = blue * 0.01f;
    x1_xglStudioGetLight(&light);
    x1_xglLightIntensityParallel(light, index, &color);
    return 0;
}

/* Sets the direction of light index from three script numbers, each scaled by 0.01. */
int x1_cmdLightDir(ThinkProcess *proc) {
    Vector4 direction;
    StudioLight *light;
    int index;
    float x;
    float y;
    float z;

    index = x1_cmdNum(proc->pc);
    proc->pc += 2;
    x = (float)x1_cmdNum(proc->pc);
    proc->pc += 2;
    direction.x = x * 0.01f;
    y = (float)x1_cmdNum(proc->pc);
    proc->pc += 2;
    direction.y = y * 0.01f;
    z = (float)x1_cmdNum(proc->pc);
    proc->pc += 2;
    direction.w = 1.0f;
    direction.z = z * 0.01f;
    x1_xglStudioGetLight(&light);
    x1_xglLightDirection(light, index, &direction);
    return 0;
}

static McamParams mcamView;
static McamParams mcamLookAt;
static McamParams mcamViewMove;
static McamParams mcamLookAtMove;

/* The camera parameter block the current camMode edits (see
 * cmdCamCamMode/cmdCamRefMode/cmdCamCamMoveMode/cmdCamRefMoveMode). */
McamParams *x1_mcamPtrGet(void) {
    McamParams *cam;

    switch (camMode) {
    case -1: cam = &mcamViewMove; break;
    case -2: cam = &mcamLookAtMove; break;
    case 0: cam = &mcamView; break;
    case 1: cam = &mcamLookAt; break;
    default: cam = 0; break;
    }
    return cam;
}

struct MpersParams;
static struct MpersParams mcamPers;
static struct MpersParams mcamPersMove;

struct MpersParams *x1_mpersPtrGet(void) {
    return persMode == -3 ? &mcamPersMove : persMode == 3 ? &mcamPers : 0;
}

struct MbankParams;
static struct MbankParams mcamBank;
static struct MbankParams mcamBankMove;

struct MbankParams *x1_mbankPtrGet(void) {
    return bankMode == -4 ? &mcamBankMove : bankMode == 2 ? &mcamBank : 0;
}

/* Applies params with MCamSet for camera modes 0 and above; negative (move) modes are skipped. */
void x1_myMCamSet(int mode, void *params) {
    if (mode >= 0) {
        x1_MCamSet(mode, params);
    }
}

/* Returns unitNo, or 0 after an error message when it is 8 or more. */
int x1_unitNoChk(int unitNo) {
    if (unitNo >= 8) {
        printf(x1_cmdUnitNoErrText, unitNo);
        unitNo = 0;
    }
    return unitNo;
}

int x1_cmdCamRefMode(void) {
    camMode = 1;
    return 0;
}

int x1_cmdCamCamMode(void) {
    camMode = 0;
    return 0;
}

int x1_cmdCamRefMoveMode(void) {
    camMode = -2;
    return 0;
}

int x1_cmdCamCamMoveMode(void) {
    camMode = -1;
    return 0;
}

int x1_cmdCamPersMode(void) {
    persMode = 3;
    return 0;
}

int x1_cmdCamBankMode(void) {
    bankMode = 2;
    return 0;
}

int x1_cmdCamPersMoveMode(void) {
    persMode = -3;
    return 0;
}

int x1_cmdCamBankMoveMode(void) {
    bankMode = -4;
    return 0;
}

extern const char x1_cmdCamLockErrText[];

/*
 * Partial view of McamParams used only by cmdCamLock. Its zero fields are pointer-typed,
 * which fixes the store order of the emitted code; the int fields of McamParams give a
 * different order.
 */
typedef struct {
    void *unitTrackMode; /* +0x00: mode selector, cleared by this function */
    int pad4[3];
    Vector4 lockPosition; /* +0x10 */
    unsigned char pad20[0x70 - 0x20];
    void *offsEnabled; /* +0x70: cleared by this function */
} McamLockView;

/*
 * cmdCamLock locks the camera on the current camera point: it copies the
 * point's coordinate into the lock position, clears the unit-track mode and
 * the offset flag, and applies the result with myMCamSet. camMode below zero
 * prints cmdCamLockErrText and does nothing.
 */
int x1_cmdCamLock(void) {
    Vector4 v;
    McamLockView *cam;

    if (camMode < 0) {
        printf(x1_cmdCamLockErrText, camMode);
        return 0;
    }
    /*
     * MCamGetCurrentCoord is called with only the output pointer set; the
     * second argument register is not loaded, so the callee is called
     * through the one-argument type.
     */
    ((Vector4 * (*)(Vector4 *)) x1_MCamGetCurrentCoord)(&v);
    cam = (McamLockView *)x1_mcamPtrGet();
    cam->lockPosition.x = v.x;
    cam->unitTrackMode = 0;
    cam->offsEnabled = 0;
    cam->lockPosition.y = v.y;
    cam->lockPosition.z = v.z;
    cam->lockPosition.w = 1.0f;
    x1_myMCamSet(camMode, cam);
    return 0;
}

/*
 * Copies the current camera point into the camera parameters and applies them. The w component
 * is set to 1.0 after x, y and z.
 */
int x1_cmdCamCopy(void) {
    Vector4 coord;
    McamParams *cam;
    int point;

    if (camMode == 1) {
        point = 0;
    } else if (camMode == 0) {
        point = 1;
    } else {
        printf(x1_cmdCamCopyErrText);
        return 0;
    }
    x1_MCamGetCurrentCoord(&coord, point);
    cam = x1_mcamPtrGet();
    cam->unitTrackMode = 0;
    cam->offsEnabled = 0;
    cam->lockPosition.x = coord.x;
    cam->lockPosition.y = coord.y;
    cam->lockPosition.z = coord.z;
    cam->lockPosition.w = 1.0f;
    x1_myMCamSet(camMode, cam);
    return 0;
}

/* Sets the camera lock position from three script numbers, scaled by 0.01, and applies it. */
int x1_cmdCamSetPos(ThinkProcess *proc) {
    McamParams *cam = x1_mcamPtrGet();
    float posZ;

    cam->unitTrackMode = 0;
    cam->lockPosition.x = (float)x1_cmdNum(proc->pc) * 0.01f;
    proc->pc += 2;
    cam->lockPosition.y = (float)x1_cmdNum(proc->pc) * 0.01f;
    proc->pc += 2;
    posZ = (float)x1_cmdNum(proc->pc);
    proc->pc += 2;
    cam->lockPosition.w = 1.0f;
    cam->offsEnabled = 0;
    cam->lockPosition.z = posZ * 0.01f;
    x1_myMCamSet(camMode, cam);
    return 0;
}

/* Tracks the actor of a unit (unitTrackMode 1) with a script actId and a 0.01-scaled offset, then applies it. */
int x1_cmdCamSetAct(ThinkProcess *proc) {
    int unitNo;
    McamParams *cam = x1_mcamPtrGet();
    BattleUnit *unit;
    int actId;
    float offsX;
    float offsY;
    float offsZ;

    unitNo = x1_unitNoChk(x1_cmdNum(proc->pc));

    cam->unitTrackMode = 1;

    unit = x1_unitPtrGet(unitNo);
    cam->targetBlock = unit->x1_actor;
    unit = x1_unitPtrGet(unitNo);
    cam->charaId = x1_calcUPGet(unit)->charaId;

    proc->pc += 2;
    actId = x1_cmdNum(proc->pc);
    proc->pc += 2;
    cam->offsEnabled = 1;
    cam->actId = actId;

    offsX = (float)x1_cmdNum(proc->pc);
    proc->pc += 2;
    cam->offset.x = offsX * 0.01f;

    offsY = (float)x1_cmdNum(proc->pc);
    proc->pc += 2;
    cam->offset.y = offsY * 0.01f;

    offsZ = (float)x1_cmdNum(proc->pc);
    proc->pc += 2;
    cam->offset.w = 1.0f;
    cam->offset.z = offsZ * 0.01f;

    x1_myMCamSet(camMode, cam);
    return 0;
}

/* Tracks two units (unitTrackMode 2), each with its actId, then applies an offset and a ratio. */
int x1_cmdCamSetAct2(ThinkProcess *proc) {
    McamParams *cam = x1_mcamPtrGet();
    int firstUnitNo;
    int secondUnitNo;
    BattleUnit *unit;
    float offsX;
    float offsY;
    float offsZ;
    float ratio;

    firstUnitNo = x1_unitNoChk(x1_cmdNum(proc->pc));
    cam->unitTrackMode = 2;
    unit = x1_unitPtrGet(firstUnitNo);
    cam->pairTarget[0].targetBlock = unit->x1_actor;
    unit = x1_unitPtrGet(firstUnitNo);
    cam->pairTarget[0].charaId = x1_calcUPGet(unit)->charaId;
    proc->pc += 2;
    cam->pairTarget[0].actId = x1_cmdNum(proc->pc);
    proc->pc += 2;

    secondUnitNo = x1_unitNoChk(x1_cmdNum(proc->pc));
    unit = x1_unitPtrGet(secondUnitNo);
    cam->pairTarget[1].targetBlock = unit->x1_actor;
    unit = x1_unitPtrGet(secondUnitNo);
    cam->pairTarget[1].charaId = x1_calcUPGet(unit)->charaId;
    proc->pc += 2;
    cam->pairTarget[1].actId = x1_cmdNum(proc->pc);
    proc->pc += 2;

    cam->offsEnabled = 1;
    offsX = (float)x1_cmdNum(proc->pc);
    proc->pc += 2;
    cam->offset.x = offsX * 0.01f;

    offsY = (float)x1_cmdNum(proc->pc);
    proc->pc += 2;
    cam->offset.y = offsY * 0.01f;

    offsZ = (float)x1_cmdNum(proc->pc);
    proc->pc += 2;
    cam->offset.w = 1.0f;
    cam->offset.z = offsZ * 0.01f;

    ratio = (float)x1_cmdNum(proc->pc);
    proc->pc += 2;
    cam->ratio = ratio * 0.01f;

    x1_myMCamSet(camMode, cam);
    return 0;
}

/*
 * Two-unit form of cmdCamSetAct. Each unit number has its own variable
 * (firstUnitNo, secondUnitNo): with a single shared unit-number variable the
 * allocator ranks it ahead of proc and cam for the callee-saved registers
 * $16..$18, which permutes all three registers and changes the bytes.
 */
int x1_cmdCamSetAct3(ThinkProcess *proc) {
    McamParams *cam = x1_mcamPtrGet();
    int firstUnitNo;
    int secondUnitNo;
    BattleUnit *unit;
    float offsX;
    float offsY;
    float offsZ;

    firstUnitNo = x1_unitNoChk(x1_cmdNum(proc->pc));
    cam->unitTrackMode = 3;
    unit = x1_unitPtrGet(firstUnitNo);
    cam->pairTarget[0].targetBlock = unit->x1_actor;
    unit = x1_unitPtrGet(firstUnitNo);
    cam->pairTarget[0].charaId = x1_calcUPGet(unit)->charaId;
    proc->pc += 2;
    cam->pairTarget[0].actId = x1_cmdNum(proc->pc);
    proc->pc += 2;

    secondUnitNo = x1_unitNoChk(x1_cmdNum(proc->pc));
    unit = x1_unitPtrGet(secondUnitNo);
    cam->pairTarget[1].targetBlock = unit->x1_actor;
    unit = x1_unitPtrGet(secondUnitNo);
    cam->pairTarget[1].charaId = x1_calcUPGet(unit)->charaId;
    proc->pc += 2;
    cam->pairTarget[1].actId = x1_cmdNum(proc->pc);
    proc->pc += 2;

    cam->offsEnabled = 1;
    offsX = (float)x1_cmdNum(proc->pc);
    proc->pc += 2;
    cam->offset.x = offsX * 0.01f;

    offsY = (float)x1_cmdNum(proc->pc);
    proc->pc += 2;
    cam->offset.y = offsY * 0.01f;

    offsZ = (float)x1_cmdNum(proc->pc);
    proc->pc += 2;
    cam->offset.w = 1.0f;
    cam->offset.z = offsZ * 0.01f;

    x1_myMCamSet(camMode, cam);
    return 0;
}

int x1_cmdCamOffsPos(ThinkProcess *proc) {
    McamParams *cam = x1_mcamPtrGet();
    float offsX;
    float offsY;
    float offsZ;

    cam->offsEnabled = 1;
    offsX = (float)x1_cmdNum(proc->pc);
    proc->pc += 2;
    cam->offset.x = offsX * 0.01f;
    offsY = (float)x1_cmdNum(proc->pc);
    proc->pc += 2;
    cam->offset.y = offsY * 0.01f;
    offsZ = (float)x1_cmdNum(proc->pc);
    proc->pc += 2;
    cam->offset.w = 1.0f;
    cam->offset.z = offsZ * 0.01f;
    x1_myMCamSet(camMode, cam);
    return 0;
}

int x1_cmdCamOffsAng(ThinkProcess *proc) {
    McamParams *cam = x1_mcamPtrGet();
    float offsX;
    float offsY;
    float offsZ;

    cam->offsEnabled = 2;
    offsX = (float)x1_cmdNum(proc->pc);
    cam->angleOffset.x = offsX * 0.01f;
    proc->pc += 2;
    offsY = (float)x1_cmdNum(proc->pc);
    proc->pc += 2;
    cam->angleOffset.y = (offsY / 180.0f) * 3.1415927f;
    offsZ = (float)x1_cmdNum(proc->pc);
    proc->pc += 2;
    cam->angleOffset.z = (offsZ / 180.0f) * 3.1415927f;
    x1_myMCamSet(camMode, cam);
    return 0;
}

/* Camera move record: a raw copy of one camera parameter block, followed by the script operands. */
typedef struct CamMoveBlk {
    long long raw[0x16];
} CamMoveBlk;

typedef struct CamMoveArg {
    CamMoveBlk blk;
    int a;
    int b;
    int c;
    short d;
} CamMoveArg;

void x1_MCamMove(int mode, CamMoveArg *arg);

/* Starts a camera move for kind (0 camera or look-at, 1 perspective, 2 bank) with the script operands; other kinds do
 * nothing. */
int x1_cmdCamMove(ThinkProcess *proc) {
    CamMoveArg arg;
    int kind;
    int mode;
    void *src;

    cmdNumStore(proc, &arg.a);
    cmdNumStore(proc, &arg.b);
    cmdNumStore(proc, &arg.c);
    arg.d = x1_cmdNum(proc->pc);
    proc->pc += 2;
    kind = x1_cmdNum(proc->pc);
    proc->pc += 2;
    if (kind == 0) {
        if ((unsigned int)(camMode + 1) < 2) {
            mode = 0;
            src = &mcamViewMove;
        } else {
            mode = 1;
            src = &mcamLookAtMove;
        }
    } else if (kind == 1) {
        mode = 3;
        src = &mcamPersMove;
    } else if (kind == 2) {
        mode = 2;
        src = &mcamBankMove;
    } else {
        return 0;
    }
    arg.blk = *(CamMoveBlk *)src;
    x1_MCamMove(mode, &arg);
    return 0;
}

/*
 * MCamShake takes five unsigned int arguments; no other declaration exists in this tree.
 * The first and fourth are stored as raw integers; the second, third and fifth are converted
 * from unsigned to float. cmdCamShake passes its five script-decoded values in order.
 */
extern void x1_MCamShake(unsigned int, unsigned int, unsigned int, unsigned int, unsigned int);

/* Runs MCamShake with the five script operands. */
int x1_cmdCamShake(ThinkProcess *proc) {
    int mode;
    int amplitude;
    int phaseStep;
    int holdFrames;
    int decayFrames;

    mode = x1_cmdNum(proc->pc);
    proc->pc += 2;
    amplitude = x1_cmdNum(proc->pc);
    proc->pc += 2;
    phaseStep = x1_cmdNum(proc->pc);
    proc->pc += 2;
    holdFrames = x1_cmdNum(proc->pc);
    proc->pc += 2;
    decayFrames = x1_cmdNum(proc->pc);
    proc->pc += 2;

    x1_MCamShake(mode, amplitude, phaseStep, holdFrames, decayFrames);
    return 0;
}

/* Stores the camera center length for camMode in the register, scaled by 100; errors when camMode is negative. */
int x1_cmdCamCenterLength(ThinkProcess *proc) {
    int regNo = x1_thinkRegNo(proc->pc);

    proc->pc += 2;
    if (camMode < 0) {
        printf(x1_cmdCamCenterLengthErrText);
        return 0;
    }
    x1_thinkRegSet(regNo & 0xFFFF, (int)(x1_MCamGetLengthActor(camMode) * 100.0f) & 0xFFFF);
    return 0;
}

/* Stores the y position of the unit's null point 13, scaled by 100, in the register. */
int x1_cmdCamUnitHeight(ThinkProcess *proc) {
    int regNo = x1_thinkRegNo(proc->pc);
    short unitNo;
    BattleUnit *unit;
    Vector4 pos;

    proc->pc += 2;
    unitNo = x1_unitNoChk(x1_cmdNum(proc->pc));
    proc->pc += 2;
    unit = x1_unitPtrGet(unitNo);
    x1_sefGetNullPosition(&pos, unit->x1_actor, 13, 0);
    x1_thinkRegSet(regNo & 0xFFFF, (int)(pos.y * 100.0f) & 0xFFFF);
    return 0;
}

/* Stores the camera x, y and z (scaled by 100) in three registers: the current camera point for camMode 0 and above,
 * otherwise the lock position. */
int x1_cmdCamCoordGet(ThinkProcess *proc) {
    McamParams *cam = x1_mcamPtrGet();
    int regX = x1_thinkRegNo(proc->pc);
    int regY;
    int regZ;
    Vector4 coord;

    proc->pc += 2;
    regY = x1_thinkRegNo(proc->pc);
    proc->pc += 2;
    regZ = x1_thinkRegNo(proc->pc);
    proc->pc += 2;
    if (camMode >= 0) {
        x1_MCamGetCurrentCoord(&coord, camMode);
    } else {
        coord.x = cam->lockPosition.x;
        coord.y = cam->lockPosition.y;
        coord.z = cam->lockPosition.z;
    }
    x1_thinkRegSet(regX & 0xFFFF, (int)(coord.x * 100.0f) & 0xFFFF);
    x1_thinkRegSet(regY & 0xFFFF, (int)(coord.y * 100.0f) & 0xFFFF);
    x1_thinkRegSet(regZ & 0xFFFF, (int)(coord.z * 100.0f) & 0xFFFF);
    return 0;
}

/*
 * mbankPtrGet (defined above in this TU) returns the bank parameter block
 * cmdCamBank fills in; only the member that function touches is modeled.
 */
typedef struct MbankParams {
    unsigned char unmodeled_0[0xA0];
    float angle; /* +0xA0: bank angle in radians */
    unsigned char unmodeled_a4[0x0C];
} MbankParams;

static MbankParams mcamBank;
static MbankParams mcamBankMove;

extern MbankParams *x1_mbankPtrGet(void);

/* Sets the bank angle from a script number in tenths of a degree, stored in radians. */
int x1_cmdCamBank(ThinkProcess *proc) {
    MbankParams *bank = x1_mbankPtrGet();
    float raw;
    float angle;

    raw = (float)x1_cmdNum(proc->pc);
    angle = ((raw * 0.1f) / 180.0f) * 3.1415927f;
    proc->pc += 2;
    bank->angle = angle;
    x1_myMCamSet(bankMode, bank);
    return 0;
}

/*
 * mpersPtrGet (defined above in this TU) returns the perspective parameter block
 * cmdCamPers fills in; only the member that function touches is modeled.
 */
typedef struct MpersParams {
    unsigned char unmodeled_0[0xA4];
    float value; /* +0xA4: tenths-scaled perspective value */
    unsigned char unmodeled_a8[0x08];
} MpersParams;

static MpersParams mcamPers;
static MpersParams mcamPersMove;

extern MpersParams *x1_mpersPtrGet(void);

int x1_cmdCamPers(ThinkProcess *proc) {
    MpersParams *pers;
    float value;

    pers = x1_mpersPtrGet();
    value = (float)x1_cmdNum(proc->pc) * 0.1f;
    proc->pc += 2;
    pers->value = value;
    x1_myMCamSet(persMode, pers);
    return 0;
}

int x1_cmdCamTblSet(ThinkProcess *proc) {
    int tblNo = x1_cmdNum(proc->pc);

    proc->pc += 2;
    if (tblNo < x1_thinkCamTblNumGet()) {
        camTblIdx = tblNo;
    }
    return 0;
}

/* Stops the camera move; passes true unless camMode is a view mode (-1 or 0). */
int x1_cmdCamMoveStop(void) {
    x1_MCamStopMove((unsigned int)(camMode + 1) >= 2);
    return 0;
}

/* Starts a new process at scriptOffset and stores its slot handle in the register. */
int x1_cmdEvent(ThinkProcess *proc) {
    int regNo = x1_thinkRegNo(proc->pc);
    ThinkProcess newProc;
    int scriptOffset;
    int handle;

    proc->pc += 2;
    scriptOffset = x1_cmdNum(proc->pc);
    proc->pc += 2;
    newProc.dataTop = pDataTop;
    newProc.pc = scriptOffset;
    newProc.context = pContext;
    handle = x1_thinkProcessAdd(&newProc);
    x1_thinkRegSet(regNo & 0xFFFF, handle & 0xFFFF);
    return 0;
}

/* Waits while the process in slot sortMode is still live. */
int x1_cmdWaitEvent(ThinkProcess *proc) {
    int result;

    if (proc->waitActive == 0) {
        proc->sortMode = x1_cmdNum(proc->pc);
        result = 2;
    } else if (x1_thinkProcessChk(proc->sortMode) != 0) {
        result = 2;
    } else {
        proc->pc += 2;
        result = 0;
    }
    return result;
}

/* Waits for the frame count kept in sortMode and advances when it runs out. */
int x1_cmdWaitCnt(ThinkProcess *proc) {
    int count;
    int result;

    if (!proc->waitActive) {
        proc->sortMode = x1_cmdNum(proc->pc);
        result = 2;
    } else {
        count = proc->sortMode - 1;
        proc->sortMode = count;
        if (count <= 0) {
            proc->pc += 2;
            result = 0;
        } else {
            result = 2;
        }
    }
    return result;
}

extern int x1_MCamIsMoving(int selector);

/* Waits while the camera move for the current camMode is in progress. */
int x1_cmdWaitCamMove(ThinkProcess *proc) {
    if (!proc->waitActive) {
        if ((unsigned int)(camMode + 1) < 2) {
            proc->sortMode = 0;
        } else {
            proc->sortMode = 1;
        }
        return 2;
    }
    return x1_MCamIsMoving(proc->sortMode) == 0 ? 0 : 2;
}

/* Waits while the message window (pMsgObj) is open. */
int x1_cmdWaitMsg(ThinkProcess *proc) {
    int result = 2;

    if (proc->waitActive) {
        result = x1_pMsgObj == 0;
        result = result ? 0 : 2;
    }
    return result;
}

int x1_cmdVPadEneble(void) {
    x1_dataVPadModeSet(1);
    return 0;
}

int x1_cmdVPadDisable(void) {
    x1_dataVPadModeSet(0);
    return 0;
}

int x1_cmdVPadSet(ThinkProcess *proc) {
    int padMask = x1_cmdNum(proc->pc) & 0xFFFF;

    proc->pc += 2;
    x1_dataVPadSet(padMask);
    return 0;
}

/* Sets the map multiplier from four script numbers, each scaled by 0.01. */
int x1_cmdMapMulSet(ThinkProcess *proc) {
    Vector4 mul;
    float rawX;
    float rawY;
    float rawZ;
    float rawW;

    rawX = (float)x1_cmdNum(proc->pc);
    proc->pc += 2;
    mul.x = rawX * 0.01f;
    rawY = (float)x1_cmdNum(proc->pc);
    proc->pc += 2;
    mul.y = rawY * 0.01f;
    rawZ = (float)x1_cmdNum(proc->pc);
    proc->pc += 2;
    mul.z = rawZ * 0.01f;
    rawW = (float)x1_cmdNum(proc->pc);
    proc->pc += 2;
    mul.w = rawW * 0.01f;
    x1_mapMulSet(&mul);
    return 0;
}

/* Stores the unit's HP as a percentage of its maximum HP in the register. */
int x1_cmdHpPerGet(ThinkProcess *proc) {
    int regNo = x1_thinkRegNo(proc->pc);
    int unitNo;
    BattleUnit *unit;
    CalcUnitParam *up;

    proc->pc += 2;
    unitNo = x1_cmdNum(proc->pc);
    proc->pc += 2;
    unit = x1_unitPtrGet(unitNo);
    up = x1_calcUPGet(unit);
    x1_thinkRegSet(regNo & 0xFFFF, ((int)(*(short *)((char *)up + CALC_UNIT_PARAM_HP_OFF) * 100) /
                                 *(short *)((char *)x1_calcUPGet(unit) + CALC_UNIT_PARAM_MAX_HP_OFF)) &
                                    0xFFFF);
    return 0;
}

int x1_cmdEventSlotGet(ThinkProcess *proc) {
    int regNo = x1_thinkRegNo(proc->pc);

    proc->pc += 2;
    x1_thinkRegSet(regNo & 0xFFFF, x1_menuTimeGet() & 0xFFFF);
    return 0;
}

/* Runs a CAM_EVENT_THINK camera event with param for the acting unit, then restores the process and think context. */
int x1_cmdThinkCamEvent(ThinkProcess *proc) {
    ThinkCamEvent event;
    ThinkProcess saved;
    short param;

    param = x1_cmdNum(proc->pc);
    proc->pc += 2;
    /* A block copy, not struct assignment: an assignment lets `sw $5,8($29)` float above it. */
    __builtin_memcpy(&saved, proc, sizeof(ThinkProcess));
    event.type = CAM_EVENT_THINK;
    event.unit = pThinkUnit;
    event.operand.param = param;
    event.target = 0;
    x1_camEventExec(&event);
    __builtin_memcpy(proc, &saved, sizeof(ThinkProcess));
    x1_thinkTopSet(pThinkTop);
    x1_thinkContextSet(context);
    return 0;
}

int x1_cmdCfEncountGet(ThinkProcess *proc) {
    int regNo = x1_thinkRegNo(proc->pc);

    proc->pc += 2;
    x1_thinkRegSet(regNo & 0xFFFF, x1_cfEncountGet() & 0xFFFF);
    return 0;
}

int x1_cmdCfEventGet(ThinkProcess *proc) {
    int regNo = x1_thinkRegNo(proc->pc);

    proc->pc += 2;
    x1_thinkRegSet(regNo & 0xFFFF, x1_cfEventGet() & 0xFFFF);
    return 0;
}

int x1_cmdThinkNoGet(ThinkProcess *proc) {
    int regNo = x1_thinkRegNo(proc->pc);

    proc->pc += 2;
    x1_thinkRegSet(regNo & 0xFFFF, x1_thinkNoGet() & 0xFFFF);
    return 0;
}

int x1_cmdStatGet(ThinkProcess *proc) {
    int regNo = x1_thinkRegNo(proc->pc);
    int category;
    int flag;
    int unitNo;
    BattleUnit *unit;
    int value;

    proc->pc += 2;
    category = x1_cmdNum(proc->pc);
    proc->pc += 2;
    flag = x1_cmdNum(proc->pc);
    proc->pc += 2;
    unitNo = x1_cmdNum(proc->pc);
    proc->pc += 2;
    unit = x1_unitPtrGet(unitNo);
    value = x1_calcStatGet(unit, category, flag);
    x1_thinkRegSet(regNo & 0xFFFF, value & 0xFFFF);
    return 0;
}

int x1_cmdStatSet(ThinkProcess *proc) {
    int regNo = x1_thinkRegNo(proc->pc);
    int category;
    int flag;
    int unitNo;
    BattleUnit *unit;
    int value;

    proc->pc += 2;
    category = x1_cmdNum(proc->pc);
    proc->pc += 2;
    flag = x1_cmdNum(proc->pc);
    proc->pc += 2;
    unitNo = x1_cmdNum(proc->pc);
    proc->pc += 2;
    unit = x1_unitPtrGet(unitNo);
    value = x1_calcStatSet(unit, category, flag, 0);
    x1_thinkRegSet(regNo & 0xFFFF, value & 0xFFFF);
    return 0;
}

/* Resets one status category's clamp for a unit, calling calcStatReset with a zero fourth argument. */
int x1_cmdStatReset(ThinkProcess *proc) {
    int category;
    int mask;
    int unitNo;

    category = x1_cmdNum(proc->pc);
    proc->pc += 2;
    mask = x1_cmdNum(proc->pc);
    proc->pc += 2;
    unitNo = x1_cmdNum(proc->pc);
    proc->pc += 2;
    x1_calcStatReset(x1_unitPtrGet(unitNo), category, mask, 0);
    return 0;
}

/* Sets the unit's dead-time value to the reciprocal of duration. */
int x1_cmdDeadTime(ThinkProcess *proc) {
    int unitNo;
    int duration;

    unitNo = x1_cmdNum(proc->pc);
    proc->pc += 2;
    duration = x1_cmdNum(proc->pc);
    proc->pc += 2;
    ((UnitDeadTimeBlock *)x1_unitPtrGet(unitNo)->x1_actor)->value = 1.0f / (float)duration;
    return 0;
}

static int (*cmdTbl[THINK_COMMAND_COUNT])(ThinkProcess *proc,
                                          int cmd) = {(int (*)(ThinkProcess *, int))x1_cmdExit,
                                                      (int (*)(ThinkProcess *, int))x1_cmdGo,
                                                      (int (*)(ThinkProcess *, int))x1_cmdGosub,
                                                      (int (*)(ThinkProcess *, int))x1_cmdReturn,
                                                      (int (*)(ThinkProcess *, int))x1_cmdBra,
                                                      (int (*)(ThinkProcess *, int))x1_cmdOngo,
                                                      (int (*)(ThinkProcess *, int))x1_cmdOngosub,
                                                      (int (*)(ThinkProcess *, int))x1_cmdRset,
                                                      (int (*)(ThinkProcess *, int))x1_cmdRmath1,
                                                      (int (*)(ThinkProcess *, int))x1_cmdRmath1,
                                                      (int (*)(ThinkProcess *, int))x1_cmdRmath2,
                                                      (int (*)(ThinkProcess *, int))x1_cmdRmath2,
                                                      (int (*)(ThinkProcess *, int))x1_cmdRmath2,
                                                      (int (*)(ThinkProcess *, int))x1_cmdRmath2,
                                                      (int (*)(ThinkProcess *, int))x1_cmdRmath2,
                                                      (int (*)(ThinkProcess *, int))x1_cmdRmath2,
                                                      (int (*)(ThinkProcess *, int))x1_cmdRmath2,
                                                      (int (*)(ThinkProcess *, int))x1_cmdRmath2,
                                                      (int (*)(ThinkProcess *, int))x1_cmdRmath1,
                                                      (int (*)(ThinkProcess *, int))x1_cmdRmath1,
                                                      (int (*)(ThinkProcess *, int))x1_cmdRmath2,
                                                      (int (*)(ThinkProcess *, int))x1_cmdRpush,
                                                      (int (*)(ThinkProcess *, int))x1_cmdRpop,
                                                      (int (*)(ThinkProcess *, int))x1_cmdTblget,
                                                      (int (*)(ThinkProcess *, int))x1_cmdTblset,
                                                      (int (*)(ThinkProcess *, int))x1_cmdRput,
                                                      (int (*)(ThinkProcess *, int))x1_cmdPrint,
                                                      (int (*)(ThinkProcess *, int))x1_cmdMemdump,
                                                      (int (*)(ThinkProcess *, int))x1_cmdCmdputon,
                                                      (int (*)(ThinkProcess *, int))x1_cmdCmdputoff,
                                                      0,
                                                      0,
                                                      (int (*)(ThinkProcess *, int))x1_cmdMsgPos,
                                                      (int (*)(ThinkProcess *, int))x1_cmdMsg,
                                                      (int (*)(ThinkProcess *, int))x1_cmdThinkset,
                                                      (int (*)(ThinkProcess *, int))x1_cmdThinkset2,
                                                      (int (*)(ThinkProcess *, int))x1_cmdCounterBoost,
                                                      (int (*)(ThinkProcess *, int))x1_cmdStatChk,
                                                      (int (*)(ThinkProcess *, int))x1_cmdLineChk,
                                                      (int (*)(ThinkProcess *, int))x1_cmdUnitparaGet,
                                                      (int (*)(ThinkProcess *, int))x1_cmdUnitparaSet,
                                                      (int (*)(ThinkProcess *, int))x1_cmdUnittbl,
                                                      (int (*)(ThinkProcess *, int))x1_cmdUnitCreate,
                                                      (int (*)(ThinkProcess *, int))x1_cmdUnitChange,
                                                      (int (*)(ThinkProcess *, int))x1_cmdAtktbl,
                                                      (int (*)(ThinkProcess *, int))x1_cmdAtkset,
                                                      (int (*)(ThinkProcess *, int))x1_cmdAtktblSort,
                                                      (int (*)(ThinkProcess *, int))x1_cmdAtktblSortRev,
                                                      (int (*)(ThinkProcess *, int))x1_cmdAtktblSearch,
                                                      (int (*)(ThinkProcess *, int))x1_cmdTecparaGet,
                                                      (int (*)(ThinkProcess *, int))x1_cmdMonsSetNoGet,
                                                      (int (*)(ThinkProcess *, int))x1_cmdPartySizeGet,
                                                      (int (*)(ThinkProcess *, int))x1_cmdLightAmb,
                                                      (int (*)(ThinkProcess *, int))x1_cmdLightCol,
                                                      (int (*)(ThinkProcess *, int))x1_cmdLightDir,
                                                      (int (*)(ThinkProcess *, int))x1_cmdCamRefMode,
                                                      (int (*)(ThinkProcess *, int))x1_cmdCamCamMode,
                                                      (int (*)(ThinkProcess *, int))x1_cmdCamPersMode,
                                                      (int (*)(ThinkProcess *, int))x1_cmdCamBankMode,
                                                      (int (*)(ThinkProcess *, int))x1_cmdCamRefMoveMode,
                                                      (int (*)(ThinkProcess *, int))x1_cmdCamCamMoveMode,
                                                      (int (*)(ThinkProcess *, int))x1_cmdCamPersMoveMode,
                                                      (int (*)(ThinkProcess *, int))x1_cmdCamBankMoveMode,
                                                      (int (*)(ThinkProcess *, int))x1_cmdCamLock,
                                                      (int (*)(ThinkProcess *, int))x1_cmdCamCopy,
                                                      (int (*)(ThinkProcess *, int))x1_cmdCamSetPos,
                                                      (int (*)(ThinkProcess *, int))x1_cmdCamSetAct,
                                                      (int (*)(ThinkProcess *, int))x1_cmdCamSetAct2,
                                                      (int (*)(ThinkProcess *, int))x1_cmdCamSetAct3,
                                                      (int (*)(ThinkProcess *, int))x1_cmdCamOffsPos,
                                                      (int (*)(ThinkProcess *, int))x1_cmdCamOffsAng,
                                                      (int (*)(ThinkProcess *, int))x1_cmdCamMove,
                                                      (int (*)(ThinkProcess *, int))x1_cmdCamShake,
                                                      (int (*)(ThinkProcess *, int))x1_cmdCamCenterLength,
                                                      (int (*)(ThinkProcess *, int))x1_cmdCamUnitHeight,
                                                      (int (*)(ThinkProcess *, int))x1_cmdCamCoordGet,
                                                      (int (*)(ThinkProcess *, int))x1_cmdCamBank,
                                                      (int (*)(ThinkProcess *, int))x1_cmdCamPers,
                                                      (int (*)(ThinkProcess *, int))x1_cmdCamTblSet,
                                                      (int (*)(ThinkProcess *, int))x1_cmdCamMoveStop,
                                                      (int (*)(ThinkProcess *, int))x1_cmdEvent,
                                                      (int (*)(ThinkProcess *, int))x1_cmdWaitEvent,
                                                      (int (*)(ThinkProcess *, int))x1_cmdWaitCnt,
                                                      (int (*)(ThinkProcess *, int))x1_cmdWaitCamMove,
                                                      (int (*)(ThinkProcess *, int))x1_cmdWaitMsg,
                                                      (int (*)(ThinkProcess *, int))x1_cmdVPadEneble,
                                                      (int (*)(ThinkProcess *, int))x1_cmdVPadDisable,
                                                      (int (*)(ThinkProcess *, int))x1_cmdVPadSet,
                                                      (int (*)(ThinkProcess *, int))x1_cmdMapMulSet,
                                                      (int (*)(ThinkProcess *, int))x1_cmdHpPerGet,
                                                      (int (*)(ThinkProcess *, int))x1_cmdEventSlotGet,
                                                      (int (*)(ThinkProcess *, int))x1_cmdThinkCamEvent,
                                                      (int (*)(ThinkProcess *, int))x1_cmdCfEncountGet,
                                                      (int (*)(ThinkProcess *, int))x1_cmdCfEventGet,
                                                      (int (*)(ThinkProcess *, int))x1_cmdThinkNoGet,
                                                      (int (*)(ThinkProcess *, int))x1_cmdStatGet,
                                                      (int (*)(ThinkProcess *, int))x1_cmdStatSet,
                                                      (int (*)(ThinkProcess *, int))x1_cmdStatReset,
                                                      (int (*)(ThinkProcess *, int))x1_cmdDeadTime};

const char x1_cmdThinkProcessAddOverText[24] = "thinkProcessAdd: over\n";

const char x1_cmdMonsSetOverText[24] = "** monsSet: over -> %d\n";

const char x1_cmdCamEventExecText[40] = "** camEventExec %d ** %X\n";

const char x1_cmdErrText[16] = "** cmd err %d\n";

const char x1_cmdGOSUBStackErrText[24] = "** GOSUB stack err\n";

const char x1_cmdRETURNStackErrText[32] = "** RETURN stack err\n";

const char x1_cmdONGOErrText[16] = "** ONGO err\n";

const char x1_cmdONGOSUBErrText[16] = "** ONGOSUB err\n";

const char x1_cmdONGOSUBStackErrText[24] = "** ONGOSUB stack err\n";

const char x1_cmdRmath1ErrText[16] = "** Rmath1 err\n";

const char x1_cmdRmath2ErrText[16] = "** Rmath2 err\n";

const char x1_cmdRPUSHStackErrText[24] = "** RPUSH stack err\n";

const char x1_cmdRPOPStackErrText[24] = "** RPOP stack err\n";

const char x1_cmdJpText2[8] = "%s\n";

const char x1_cmdMemDumpText[48] = "------------------ Mem Dump -----------------\n";

const char x1_cmdJpText3[8] = "%04X: ";

const char x1_cmdJpText4[8] = "%04X ";

const char x1_cmdJpText5[8] = "\n%04X: ";

const char x1_cmdJpText6[8] = "\n";

const char x1_cmdJpText7[48] = "---------------------------------------------\n";

const char x1_cmdTHINKSETErrTgtText[32] = "** THINKSET: err -> tgt %d\n";

const char x1_cmdThinkSetErrNormText[32] = "** ThinkSet: err -> norm %d\n";

const char x1_cmdThinkSetEtherLOSTText[32] = "** ThinkSet: ether LOST %d\n";

const char x1_cmdThinkSetErrEtherText[32] = "** ThinkSet: err -> ether %d\n";

const char x1_cmdTHINKSETErrCmdText[32] = "** THINKSET: err -> cmd %d\n";

const char x1_cmdUNITPARAErrText[24] = "** UNIT PARA err -> %d\n";

const char x1_cmdATKSETOVERText[32] = "** ATKSET OVER => %d/%d\n";

const char x1_cmdTECPARAErrText[32] = "** TEC PARA err -> %d\n";

const char x1_cmdCamLockErrText[24] = "** CamLock err **\n";

const char x1_cmdCamCopyErrText[24] = "** CamCopy err **\n";

const char x1_cmdCamCenterLengthErrText[32] = "** camCenterLength err **\n";

static int msgPosX;

static int msgPosY;

static McamParams mcamView;

static McamParams mcamLookAt;

static McamParams mcamViewMove;

static McamParams mcamLookAtMove;

static short posTbl[36];
