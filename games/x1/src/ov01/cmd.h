/*
 * TU-local declarations of src/ov01/cmd.c: the think machine that runs the enemies' AI
 * programs and the battle camera's scripts.
 */

#ifndef SRC_OV01_CMD_H
#define SRC_OV01_CMD_H

#include "shared.h"
#include "ov01/actor.h"
#include "ov01/battle_init.h"
#include "ov01/calc.h"
#include "ov01/cmd.h"
#include "ov01/obj.h"
#include "ov01/m_cam.h"
#include "ov01/unit_cmd.h"
#include "../main/sdv.h" /* the light block, the null positions and the map multiplier */

#include <stddef.h>

typedef struct ThinkMonsEntry ThinkMonsEntry; /* defined by src/ov01/entry_first_init.h */

/* Commands below this number dispatch through the command table. */
#define THINK_COMMAND_COUNT 0x63

/* Sizes of the process table and of a context's registers and stacks. */
#define THINK_PROCESS_COUNT 16
#define THINK_REGISTER_COUNT 64
#define THINK_RETURN_STACK_SIZE 16
#define THINK_VALUE_STACK_SIZE 32

/*
 * Commands a process may run before it waits or ends. A program that loops without a wait
 * would hold the frame forever. The limit is far above what any program of the game runs in
 * one frame.
 */
#define THINK_COMMAND_LIMIT 100000

/*
 * Register operands. 0x8000 marks a register operand in a program word (cmdNum tests it).
 * The low 14 bits index the context's registers, and 0x4000 makes the operand indirect: the
 * register holds an offset into the data and the operand is the halfword there.
 */
#define THINK_OPERAND_IS_REG 0x8000
#define THINK_REG_INDIRECT 0x4000
#define THINK_REG_INDEX_MASK 0x3FFF
#define THINK_VALUE_MASK 0x7FFF
#define THINK_REG_UNIT 0x8010           /* acting unit number (thinkUnitPtrGetReg) */
#define THINK_REG_COMMAND 0x8011        /* thinksetSub command */
#define THINK_REG_ARG 0x8012            /* thinksetSub argument, atkset/unit slot */
#define THINK_REG_TARGET 0x8013         /* thinksetSub target unit */
#define THINK_REG_ATTACKER 0x8014       /* attacking unit number (info->attacker) */
#define THINK_REG_ACCEPT 0x8018         /* nonzero when the script accepts an atktbl pair (cmdAtktblSearch) */
#define THINK_REG_LIVE_NUM_SIDE0 0x8019 /* unitLiveNumGet(0) result */
#define THINK_REG_LIVE_NUM_SIDE1 0x801A /* unitLiveNumGet(1) result */
#define THINK_REG_CAMERA_FLAG 0x801B    /* cameraFlagGet result */
/* Unit-number value of a register that stands for the acting unit (pThinkUnit). */
#define THINK_UNIT_SELF 0x7FFF

/*
 * Think data as the machine sees it: a block of little-endian halfwords whose references are
 * byte offsets from its start. The enemy programs run on the battle's copy of the map's think
 * file, the camera scripts on the camera part of the battle stage file. Every access goes
 * through the accessors of cmd.c, which add the base and refuse what lies outside size.
 */
typedef struct ThinkImage {
    unsigned char *bytes;
    int size;
} ThinkImage;

/*
 * A think execution context. Context 0 runs the enemy programs and context 1 the camera
 * scripts. The registers come first, then the return stack of GOSUB and the value stack of
 * RPUSH, each with its depth.
 */
typedef struct ThinkContext {
    short reg[THINK_REGISTER_COUNT];
    short returnStack[THINK_RETURN_STACK_SIZE];
    int returnDepth;
    short valueStack[THINK_VALUE_STACK_SIZE];
    int valueDepth;
} ThinkContext;

/*
 * One process of the process table: the data it runs (null while the slot is free), its
 * program counter as a byte offset into that data, and its context. waitActive is set while
 * a command waits. sortMode is the sort direction of ATKTBL_SORT and the counter or argument
 * of the wait commands.
 */
typedef struct ThinkProcess {
    const ThinkImage *image;
    short pc;
    ThinkContext *context;
    int waitActive;
    int kind;
    int sortMode;
} ThinkProcess;

/* A command handler: runs the command whose opcode was just read and returns 0 to go on, 1
 * to end the process or 2 to wait. */
typedef int (*ThinkCommandHandler)(ThinkProcess *proc);

/*
 * One entry of the monster set table of a think file, ten bytes. The table ends at a
 * script_offset of 0.
 */
typedef struct MonsTblEntry {
    short script_offset;   /* +0x00: the spawn list */
    short mapNo;           /* +0x02: battle stage, 0 keeps the current one */
    short initScript;      /* +0x04: thinkInitExec */
    short turnStartScript; /* +0x06: thinkTurnStartExec */
    short turnEndScript;   /* +0x08: thinkTurnEndExec */
} MonsTblEntry;
_Static_assert(sizeof(MonsTblEntry) == 10, "monster set entries are ten bytes in the file");

/* One entry of a spawn list, eight bytes. The list ends at a charaId of 0. */
typedef struct ThinkSpawnEntry {
    short charaId;       /* +0x00 */
    short posId;         /* +0x02 */
    short script_offset; /* +0x04: thinkUnitAtkExec */
    short dmgScript;     /* +0x06: thinkUnitDmgExec */
} ThinkSpawnEntry;
_Static_assert(sizeof(ThinkSpawnEntry) == 8, "spawn entries are eight bytes in the file");

/* The head of the camera data of a battle stage: the offset of its table of event tables and
 * its initialization script. */
typedef struct CamTopEntry {
    short camTblOffset; /* +0x00 */
    short initScript;   /* +0x02: camInitExec */
} CamTopEntry;

/*
 * The battle message task. objEntryPure hands out a node of the object task pool and
 * battleMsgPut keeps the remaining frame count in it. msgObj counts it down once per frame.
 */
typedef struct MessageTask {
    ObjectTask task;
    int remaining_frames;
} MessageTask;

/* The object task pool's slots are 0x80 bytes (src/ov01/obj.h). */
#define CMD_OBJECT_TASK_BYTES 0x80
_Static_assert(sizeof(MessageTask) <= CMD_OBJECT_TASK_BYTES, "the message task fits a task slot");

void x1_msgObj(MessageTask *task);
void x1_msgObj2(MessageTask *task);
extern MessageTask *x1_pMsgObj;

/* The object task pool (src/ov01/obj.c): a node whose scheduler callback is callback. */
ObjectTask *x1_objEntryPure(int (*callback)(XglTaskPrefix *task));

/*
 * thinkUnitDmgExec's second argument: the other unit involved, then three values the
 * damage script finds in registers 0x8015 to 0x8017 (scenarioBatEnd is the only caller).
 */
typedef struct UnitDmgInfo {
    BattleUnit *attacker;
    unsigned short reg8015;
    unsigned short reg8016;
    unsigned short reg8017;
} UnitDmgInfo;

/*
 * The camera event request camEventExec matches against the stage's event tables: the event
 * type, an argument the camera script finds in register 0x8012, and the units involved.
 */
typedef struct ThinkCamEvent {
    int type;
    union {
        int param;          /* cmdThinkCamEvent stores the program operand */
        unsigned short arg; /* camEventExec reads its low halfword */
    } operand;
    BattleUnit *unit;
    BattleUnit *target;
} ThinkCamEvent;
#define CAM_EVENT_THINK 0x19
int x1_camEventExec(ThinkCamEvent *event);

/* The technique record of data_unit_org_get.c as far as this file reads it: the target
 * flags at +0x00 that calcTrg2PE takes. TECPARA_GET reads further fields by offset. */
typedef struct CmdTecRecord {
    unsigned char attr; /* +0x00 */
} CmdTecRecord;
extern CmdTecRecord *x1_dataTecGet(int tecId);
int x1_cmdTecpara(CmdTecRecord *tecRecord, int category);

/* The technique id of an ether record at +6, as cmdThinksetSub reads it. */
typedef struct EtherRecord {
    unsigned char unmodeled_00[6];
    short tecId;
} EtherRecord;
extern EtherRecord *x1_dataEthGet(int id);

/* ---- This file's functions that other functions of it call before their definition ---- */
short x1_thinkRegNo(short pc);
short x1_thinkRegGet(int regIndex);
void x1_thinkRegSet(int regIndex, int value);
short x1_cmdNum(short pc);
int x1_cmdThinksetSub(ThinkProcess *proc);
int x1_cmdAtktblSortSub(ThinkProcess *proc);
int x1_thinkProcessChk(int slot);
int x1_thinkProcessKindChk(int kind);
int x1_thinkProcessAdd(ThinkProcess *proc);
int x1_thinkProcessExecSub(ThinkProcess *proc);
int x1_thinkExecSub(ThinkProcess *proc);
int x1_thinkExec(short scriptOffset);
int x1_camExec(short scriptOffset);
int x1_thinkCamTblNumGet(void);
ThinkMonsEntry *x1_thinkMonsTblGet(int monsSetNo);
int x1_cmdUnitpara(BattleUnit *unit, int category, int value, int mode);
void *x1_cmdUnitparaSub(BattleUnit *unit, short category, short *size);
const unsigned char *x1_cmdTecparaSub(CmdTecRecord *tecRecord, short category, short *valueType);
void x1_myMCamSet(int mode, MCamPointParams *params);
MCamPointParams *x1_mcamPtrGet(void);
MCamPointParams *x1_mpersPtrGet(void);
MCamPointParams *x1_mbankPtrGet(void);
BattleUnit *x1_thinkUnitPtrGetReg(int reg);

/* ---- Functions of other files ---- */
/* battle_init.c */
extern int x1_unitNoGet(BattleUnit *unit);
extern BattleUnit *x1_unitPtrGet(int unitNo);
extern int x1_unitTblGet(int side, BattleUnit ***table);
extern int x1_unitLiveNumGet(int side);
extern int x1_monsSetNoGet(void);
extern void x1_monsSetNoSet(int monsSetNo);
extern int x1_mapNoGet(void);
extern void x1_mapNoSet(int mapNo);
extern int x1_cfEncountGet(void);
extern int x1_cfEventGet(void);
extern int x1_thinkNoGet(void);
extern int x1_rnd(int max);
/* calc.c */
extern int x1_calcLineChk(BattleUnit *unit);
extern int x1_calcTrg2PE(BattleUnit *unit, int trgFlags);
extern int x1_calcBoostChk(BattleUnit *unit, int mode);
/* unit_cmd.c */
extern BattleUnit *x1_unitEnCreate(short *pl);
/* entry_first_init.c */
extern int x1_cameraFlagGet(void);
/* data_unit_org_get.c */
extern void *x1_dataThinkAdrGet(void);
extern void *x1_dataMapCameraAdrGet(int mapNo);
extern void x1_dataVPadSet(int padMask);
extern void x1_dataVPadModeSet(int enable);
extern int x1_dataCdSync(void);
/* menu.c */
extern int x1_menuTimeGet(void);
/* debug_entry.c */
extern void x1_debugThinkPrint(short cmd, short pc, short newPc);
/* xgl_studio.c, xgl_light.c: the light block the studio keeps. */
#include "main/xgl_studio.h"
extern void x1_xglLightIntensityParallel(StudioLight *light, unsigned int index, const XglLightQuadword *color);
extern void x1_xglLightDirection(StudioLight *light, unsigned int index, const Vector4 *direction);
/* e_battle_win_open.c: the battle message windows. */
extern void x1_eBattleWinMain2(void);
extern void x1_eBattleWinClose2(void);
extern void x1_eBattleWinMain4(void);
extern int x1_eBattleWinPageCheck4(void);
extern void x1_eBattleWinClose4(void);

#endif /* SRC_OV01_CMD_H */
